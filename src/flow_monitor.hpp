#pragma once

#include <functional>
#include <memory>
#include <string>

#include "flow_aggregator.hpp"
#include "packet_queue.hpp"
#include "pcap_capture.hpp"
#include "report_configuration.hpp"
#include "report_formatter.hpp"
#include "sort_strategy.hpp"

class FlowMonitor {
public:
    using ReportSink = std::function<void(const std::string&)>;

    FlowMonitor(std::string interface_name, ReportConfiguration configuration);
    FlowMonitor(std::string interface_name,
                ReportConfiguration configuration,
                std::unique_ptr<CaptureSource> capture,
                ReportSink report_sink = {});
    ~FlowMonitor() = default;

    void run();

private:
    void reportFlows() const;

    std::string interface_name_;
    ReportConfiguration configuration_;
    std::unique_ptr<CaptureSource> capture_;
    PacketQueue packet_queue_;
    FlowAggregator aggregator_;
    ReportFormatter formatter_;
    std::unique_ptr<SortStrategy> sort_strategy_;
    ReportSink report_sink_;
};
