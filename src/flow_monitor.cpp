#include "flow_monitor.hpp"

#include <chrono>
#include <condition_variable>
#include <csignal>
#include <exception>
#include <iostream>
#include <mutex>
#include <memory>
#include <stdexcept>
#include <thread>
#include <utility>

FlowMonitor::FlowMonitor(
    std::string interface_name, ReportConfiguration configuration)
    : FlowMonitor(std::move(interface_name),
                  std::move(configuration),
                  std::make_unique<PcapCapture>()) {}

FlowMonitor::FlowMonitor(
    std::string interface_name,
    ReportConfiguration configuration,
    std::unique_ptr<CaptureSource> capture,
    ReportSink report_sink)
    : interface_name_(std::move(interface_name)),
      configuration_(std::move(configuration)),
      capture_(std::move(capture)),
      report_sink_(std::move(report_sink)) {
    if (!capture_) {
        throw std::invalid_argument("Flow monitor requires a capture source.");
    }

    if (configuration_.sortCriterion() == SortCriterion::PACKETS) {
        sort_strategy_ = std::make_unique<PacketCountSortStrategy>();
    } else {
        sort_strategy_ = std::make_unique<ByteCountSortStrategy>();
    }

    if (!report_sink_) {
        report_sink_ = [](const std::string& report) {
            std::cout << "\nFlow Summary:\n" << report;
        };
    }
}

void FlowMonitor::reportFlows() const {
    const auto snapshot = aggregator_.snapshot();
    report_sink_(formatter_.format(snapshot, configuration_, *sort_strategy_));
}

void FlowMonitor::run() {
    reset_capture_stop_request();
    capture_->open(interface_name_);

    if (std::signal(SIGINT, handle_sigint) == SIG_ERR) {
        throw std::runtime_error("Unable to install SIGINT handler.");
    }

    std::cout << "Opened interface: " << interface_name_ << std::endl;
    std::exception_ptr capture_error;
    const auto report_interval =
        std::chrono::seconds(configuration_.interval());
    std::mutex report_mutex;
    std::condition_variable report_condition;
    bool stop_reporting = false;

    std::thread capture_thread([&] {
        try {
            capture_->capturePackets(packet_queue_);
        } catch (...) {
            capture_error = std::current_exception();
        }
        packet_queue_.close();
    });

    std::thread reporter_thread([&] {
        std::unique_lock<std::mutex> lock(report_mutex);
        while (!stop_reporting) {
            const auto deadline =
                std::chrono::steady_clock::now() + report_interval;
            report_condition.wait_until(lock, deadline, [&] {
                return stop_reporting || capture_stop_requested();
            });

            if (stop_reporting) {
                std::cout << "\nStopping flow reporting..." << std::endl;
                break;
            }

            if (capture_stop_requested()) {
                lock.unlock();
                capture_->stop();
                lock.lock();
                stop_reporting = true;
                std::cout << "\nStopping flow reporting..." << std::endl;
                break;
            }

            lock.unlock();
            reportFlows();
            lock.lock();
        }
    });

    std::thread update_thread([&] {
        while (const auto packet = packet_queue_.pop()) {
            aggregator_.update(*packet);
        }
    });

    capture_thread.join();
    update_thread.join();

    {
        std::lock_guard<std::mutex> lock(report_mutex);
        stop_reporting = true;
    }
    report_condition.notify_one();
    reporter_thread.join();

    if (capture_error) {
        std::rethrow_exception(capture_error);
    }

    reportFlows();
}
