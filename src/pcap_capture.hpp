#pragma once

#include <csignal>
#include <memory>
#include <string>

#include "packet_info.hpp"
#include "packet_queue.hpp"
#include "packet_parser.hpp"
#include <pcap/pcap.h>

void handle_sigint(int signal);
bool capture_stop_requested();
void reset_capture_stop_request();

class CaptureSource {
public:
    virtual ~CaptureSource() = default;

    virtual void open(const std::string& interface_name) = 0;
    virtual void capturePackets(PacketQueue& packets) = 0;
    virtual void stop() = 0;
};

class PcapCapture final : public CaptureSource {
public:
    PcapCapture() = default;
    ~PcapCapture() override = default;

    void open(const std::string& interface_name) override;
    void capturePackets(PacketQueue& packets) override;
    void stop() override;

private:
    using PcapHandle = std::unique_ptr<pcap_t, decltype(&pcap_close)>;
    PcapHandle handle_{nullptr, &pcap_close};
    PacketParser parser_;
};