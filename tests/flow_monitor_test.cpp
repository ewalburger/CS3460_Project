#include "flow_monitor.hpp"
#include "network_interface_manager.hpp"

#include <array>
#include <chrono>
#include <csignal>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

namespace {

struct RawFrame {
    std::array<std::uint8_t, 54> bytes{};
    std::uint32_t wire_bytes{};
};

RawFrame make_tcp_frame(std::array<std::uint8_t, 4> source_ip,
                        std::array<std::uint8_t, 4> destination_ip,
                        std::uint16_t source_port,
                        std::uint16_t destination_port,
                        std::uint32_t wire_bytes) {
    RawFrame frame;
    frame.wire_bytes = wire_bytes;
    frame.bytes[12] = 0x08;
    frame.bytes[13] = 0x00;

    constexpr std::size_t ip_offset = 14;
    frame.bytes[ip_offset] = 0x45;
    frame.bytes[ip_offset + 9] = 6;
    for (std::size_t i = 0; i < source_ip.size(); ++i) {
        frame.bytes[ip_offset + 12 + i] = source_ip[i];
        frame.bytes[ip_offset + 16 + i] = destination_ip[i];
    }

    constexpr std::size_t transport_offset = ip_offset + 20;
    frame.bytes[transport_offset] = static_cast<std::uint8_t>(source_port >> 8);
    frame.bytes[transport_offset + 1] = static_cast<std::uint8_t>(source_port);
    frame.bytes[transport_offset + 2] =
        static_cast<std::uint8_t>(destination_port >> 8);
    frame.bytes[transport_offset + 3] =
        static_cast<std::uint8_t>(destination_port);
    return frame;
}

enum class CaptureBehavior {
    IMMEDIATE,
    WAIT_FOR_RELEASE,
    WAIT_FOR_STOP,
    RUN_FOR_DURATION
};

struct FakeCaptureState {
    mutable std::mutex mutex;
    std::condition_variable changed;
    std::string opened_interface;
    bool capture_started = false;
    bool capture_finished = false;
    bool stop_called = false;
    bool released = false;

    bool waitForStarted(std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lock(mutex);
        return changed.wait_for(lock, timeout, [this] { return capture_started; });
    }

    bool waitForFinished(std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lock(mutex);
        return changed.wait_for(lock, timeout, [this] { return capture_finished; });
    }

    bool isFinished() const {
        std::lock_guard<std::mutex> lock(mutex);
        return capture_finished;
    }

    bool wasStopped() const {
        std::lock_guard<std::mutex> lock(mutex);
        return stop_called;
    }

    std::string openedInterface() const {
        std::lock_guard<std::mutex> lock(mutex);
        return opened_interface;
    }

    void release() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            released = true;
        }
        changed.notify_all();
    }
};

class FakeCaptureSource final : public CaptureSource {
public:
    FakeCaptureSource(std::shared_ptr<FakeCaptureState> state,
                      CaptureBehavior behavior,
                      std::vector<RawFrame> frames = {},
                      std::chrono::milliseconds duration = {})
        : state_(std::move(state)),
          behavior_(behavior),
          frames_(std::move(frames)),
          duration_(duration) {}

    void open(const std::string& interface_name) override {
        {
            std::lock_guard<std::mutex> lock(state_->mutex);
            state_->opened_interface = interface_name;
        }
        state_->changed.notify_all();
    }

    void capturePackets(PacketQueue& packets) override {
        {
            std::lock_guard<std::mutex> lock(state_->mutex);
            state_->capture_started = true;
        }
        state_->changed.notify_all();

        for (const auto& frame : frames_) {
            const auto packet =
                parser_.parse(frame.bytes.data(), frame.bytes.size(), frame.wire_bytes);
            if (packet) {
                packets.push(*packet);
            }
        }

        std::unique_lock<std::mutex> lock(state_->mutex);
        if (behavior_ == CaptureBehavior::WAIT_FOR_RELEASE) {
            state_->changed.wait(lock, [this] {
                return state_->released || state_->stop_called;
            });
        } else if (behavior_ == CaptureBehavior::WAIT_FOR_STOP) {
            state_->changed.wait(lock, [this] {
                return state_->stop_called || state_->released;
            });
        } else if (behavior_ == CaptureBehavior::RUN_FOR_DURATION) {
            state_->changed.wait_for(lock, duration_, [this] {
                return state_->stop_called || state_->released;
            });
        }
        state_->capture_finished = true;
        lock.unlock();
        state_->changed.notify_all();
    }

    void stop() override {
        {
            std::lock_guard<std::mutex> lock(state_->mutex);
            state_->stop_called = true;
            state_->released = true;
        }
        state_->changed.notify_all();
    }

private:
    std::shared_ptr<FakeCaptureState> state_;
    CaptureBehavior behavior_;
    std::vector<RawFrame> frames_;
    std::chrono::milliseconds duration_;
    PacketParser parser_;
};

struct ReportRecord {
    std::string text;
    std::chrono::steady_clock::time_point time;
    bool capture_finished;
};

class ReportCollector {
public:
    void add(std::string text, bool capture_finished) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            reports_.push_back(
                {std::move(text), std::chrono::steady_clock::now(), capture_finished});
        }
        changed_.notify_all();
    }

    bool waitForCount(std::size_t count, std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lock(mutex_);
        return changed_.wait_for(lock, timeout, [this, count] {
            return reports_.size() >= count;
        });
    }

    std::vector<ReportRecord> reports() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return reports_;
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable changed_;
    std::vector<ReportRecord> reports_;
};

FlowMonitor::ReportSink make_report_sink(
    const std::shared_ptr<FakeCaptureState>& state,
    const std::shared_ptr<ReportCollector>& collector) {
    return [state, collector](const std::string& report) {
        collector->add(report, state->isFinished());
    };
}

std::vector<RawFrame> sample_frames() {
    return {
        make_tcp_frame({192, 0, 2, 1}, {198, 51, 100, 2}, 1234, 80, 60),
        make_tcp_frame({192, 0, 2, 1}, {198, 51, 100, 2}, 1234, 80, 70),
        make_tcp_frame({192, 0, 2, 1}, {198, 51, 100, 2}, 1234, 80, 80)};
}

}  // namespace

TEST(NetworkInterfaceManagerTest, ValidSelectionOpensAndInvalidSelectionsFail) {
    NetworkInterfaceManager interfaces({"fake0", "fake1"});
    const std::string selected = interfaces.selectInterface(2);
    auto state = std::make_shared<FakeCaptureState>();
    FlowMonitor monitor(
        selected,
        ReportConfiguration{1, 5, SortCriterion::PACKETS},
        std::make_unique<FakeCaptureSource>(state, CaptureBehavior::IMMEDIATE),
        make_report_sink(state, std::make_shared<ReportCollector>()));

    monitor.run();

    EXPECT_EQ(state->openedInterface(), "fake1");
    EXPECT_TRUE(state->isFinished());

    try {
        interfaces.selectInterface(0);
        FAIL() << "Expected selection zero to be rejected";
    } catch (const std::out_of_range& error) {
        EXPECT_STREQ(error.what(), "Invalid interface choice.");
    }
    try {
        interfaces.selectInterface(3);
        FAIL() << "Expected selection beyond the interface list to be rejected";
    } catch (const std::out_of_range& error) {
        EXPECT_STREQ(error.what(), "Invalid interface choice.");
    }
}

TEST(FlowMonitorTest, AggregatesPacketsBeforeCaptureCompletes) {
    auto state = std::make_shared<FakeCaptureState>();
    auto reports = std::make_shared<ReportCollector>();
    FlowMonitor monitor(
        "fake0",
        ReportConfiguration{1, 5, SortCriterion::PACKETS},
        std::make_unique<FakeCaptureSource>(
            state, CaptureBehavior::WAIT_FOR_RELEASE, sample_frames()),
        make_report_sink(state, reports));

    std::exception_ptr run_error;
    std::thread runner([&] {
        try {
            monitor.run();
        } catch (...) {
            run_error = std::current_exception();
        }
    });

    const bool reported_while_capturing =
        reports->waitForCount(1, std::chrono::milliseconds(2500));
    const auto first_report =
        reported_while_capturing ? reports->reports().front() : ReportRecord{};
    const bool capture_finished_before_release = state->isFinished();
    state->release();
    runner.join();

    ASSERT_TRUE(reported_while_capturing);
    ASSERT_FALSE(run_error);
    EXPECT_FALSE(capture_finished_before_release);
    EXPECT_FALSE(first_report.capture_finished);
    EXPECT_NE(first_report.text.find("3    210"), std::string::npos);
}

TEST(FlowMonitorTest, StopsCaptureAndJoinsWorkersAfterSigint) {
    auto state = std::make_shared<FakeCaptureState>();
    FlowMonitor monitor(
        "fake0",
        ReportConfiguration{1, 5, SortCriterion::PACKETS},
        std::make_unique<FakeCaptureSource>(
            state, CaptureBehavior::WAIT_FOR_STOP, sample_frames()),
        make_report_sink(state, std::make_shared<ReportCollector>()));

    std::exception_ptr run_error;
    std::thread runner([&] {
        try {
            monitor.run();
        } catch (...) {
            run_error = std::current_exception();
        }
    });

    const bool capture_started = state->waitForStarted(std::chrono::seconds(2));
    if (capture_started) {
        std::raise(SIGINT);
    }
    const bool capture_finished = state->waitForFinished(std::chrono::seconds(3));
    if (!capture_finished) {
        state->release();
    }
    runner.join();

    ASSERT_TRUE(capture_started);
    EXPECT_TRUE(capture_finished);
    EXPECT_TRUE(state->wasStopped());
    EXPECT_FALSE(run_error);
}

TEST(FlowMonitorTest, ReportsAtConfiguredIntervals) {
    auto state = std::make_shared<FakeCaptureState>();
    auto reports = std::make_shared<ReportCollector>();
    FlowMonitor monitor(
        "fake0",
        ReportConfiguration{1, 5, SortCriterion::PACKETS},
        std::make_unique<FakeCaptureSource>(
            state,
            CaptureBehavior::RUN_FOR_DURATION,
            std::vector<RawFrame>{},
            std::chrono::milliseconds(2800)),
        make_report_sink(state, reports));

    monitor.run();

    std::vector<ReportRecord> periodic_reports;
    for (const auto& report : reports->reports()) {
        if (!report.capture_finished) {
            periodic_reports.push_back(report);
        }
    }
    ASSERT_GE(periodic_reports.size(), 2);
    const auto interval = periodic_reports[1].time - periodic_reports[0].time;
    EXPECT_GE(interval, std::chrono::milliseconds(600));
    EXPECT_LE(interval, std::chrono::milliseconds(1600));
}
