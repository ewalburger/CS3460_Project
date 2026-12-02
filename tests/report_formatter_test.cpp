#include "report_formatter.hpp"

#include <stdexcept>
#include <string>

#include <gtest/gtest.h>

namespace {

FlowRow make_row(const char* source_ip,
                 std::uint16_t source_port,
                 std::uint64_t packets,
                 std::uint64_t bytes,
                 TransportProtocol protocol = TransportProtocol::TCP) {
    FlowKey key{protocol, source_ip, source_port, "198.51.100.2", 80};
    return FlowRow{key, FlowStats{packets, bytes}};
}

}  // namespace

TEST(SortStrategyTest, SortsByPacketsAndBytesDescendingWithoutChangingInput) {
    const FlowSnapshot snapshot{
        make_row("192.0.2.1", 1, 4, 20),
        make_row("192.0.2.2", 2, 2, 90),
        make_row("192.0.2.3", 3, 3, 40)};
    const PacketCountSortStrategy packet_sort;
    const ByteCountSortStrategy byte_sort;

    const auto by_packets = packet_sort.sort(snapshot);
    const auto by_bytes = byte_sort.sort(snapshot);

    ASSERT_EQ(by_packets.size(), 3);
    EXPECT_EQ(by_packets[0].stats.packet_count, 4);
    EXPECT_EQ(by_packets[1].stats.packet_count, 3);
    EXPECT_EQ(by_packets[2].stats.packet_count, 2);
    EXPECT_EQ(by_bytes[0].stats.byte_count, 90);
    EXPECT_EQ(by_bytes[1].stats.byte_count, 40);
    EXPECT_EQ(by_bytes[2].stats.byte_count, 20);
    EXPECT_EQ(snapshot[0].stats.packet_count, 4);
}

TEST(ReportFormatterTest, AppliesRowLimitAndFormatsProtocolAndStatistics) {
    const FlowSnapshot snapshot{
        make_row("192.0.2.1", 1234, 1, 50, TransportProtocol::TCP),
        make_row("192.0.2.3", 3456, 3, 70, TransportProtocol::UDP),
        make_row("192.0.2.2", 2345, 2, 60, TransportProtocol::TCP)};
    const ReportConfiguration configuration{1, 2, SortCriterion::PACKETS};
    const PacketCountSortStrategy strategy;
    const ReportFormatter formatter;

    const std::string report = formatter.format(snapshot, configuration, strategy);

    EXPECT_NE(report.find("Interval: 1 s | Sort: packets"), std::string::npos);
    EXPECT_NE(report.find("Flows Stored: 3 | Showing: 2"), std::string::npos);
    EXPECT_NE(report.find("UDP  192.0.2.3:3456 -> 198.51.100.2:80    3    70"),
              std::string::npos);
    EXPECT_NE(report.find("TCP  192.0.2.2:2345 -> 198.51.100.2:80    2    60"),
              std::string::npos);
    EXPECT_EQ(report.find("192.0.2.1:1234"), std::string::npos);

    const ReportConfiguration one_row{1, 1, SortCriterion::PACKETS};
    const std::string one_row_report =
        formatter.format(snapshot, one_row, strategy);
    EXPECT_NE(one_row_report.find("Showing: 1"), std::string::npos);
    EXPECT_EQ(one_row_report.find("192.0.2.2:2345"), std::string::npos);

    const ReportConfiguration three_rows{1, 3, SortCriterion::PACKETS};
    const std::string three_row_report =
        formatter.format(snapshot, three_rows, strategy);
    EXPECT_NE(three_row_report.find("Showing: 3"), std::string::npos);
    EXPECT_NE(three_row_report.find("192.0.2.1:1234"), std::string::npos);
}

TEST(ReportFormatterTest, FormatsEmptySnapshotAndAllowsZeroRows) {
    const ReportFormatter formatter;
    const PacketCountSortStrategy strategy;
    const FlowSnapshot empty;
    const ReportConfiguration regular{1, 3, SortCriterion::PACKETS};
    EXPECT_NE(formatter.format(empty, regular, strategy).find("No flows captured."),
              std::string::npos);

    const FlowSnapshot snapshot{make_row("192.0.2.1", 1234, 1, 50)};
    const ReportConfiguration none{2, 0, SortCriterion::BYTES};
    const std::string report = formatter.format(snapshot, none, strategy);
    EXPECT_NE(report.find("Sort: bytes"), std::string::npos);
    EXPECT_NE(report.find("Flows Stored: 1 | Showing: 0"), std::string::npos);
    EXPECT_EQ(report.find("192.0.2.1:1234"), std::string::npos);
}

TEST(ReportConfigurationTest, RejectsInvalidIntervalAndNegativeRowLimit) {
    EXPECT_THROW((ReportConfiguration{0, 1, SortCriterion::PACKETS}),
                 std::invalid_argument);
    EXPECT_THROW((ReportConfiguration{3, 1, SortCriterion::PACKETS}),
                 std::invalid_argument);
    EXPECT_THROW((ReportConfiguration{1, -1, SortCriterion::PACKETS}),
                 std::invalid_argument);
}

