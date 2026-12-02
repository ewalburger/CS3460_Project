#include "flow_aggregator.hpp"

#include <gtest/gtest.h>

namespace {

Packet make_packet(const char* source_ip,
                   std::uint16_t source_port,
                   const char* destination_ip,
                   std::uint16_t destination_port,
                   TransportProtocol protocol,
                   std::uint32_t bytes) {
    return Packet{source_ip, destination_ip, source_port, destination_port, protocol, bytes};
}

}  // namespace

TEST(FlowAggregatorTest, KeepsReverseDirectionsAsSeparateFlows) {
    FlowAggregator aggregator;
    aggregator.update(make_packet("192.0.2.1", 1234, "198.51.100.2", 80,
                                  TransportProtocol::TCP, 100));
    aggregator.update(make_packet("198.51.100.2", 80, "192.0.2.1", 1234,
                                  TransportProtocol::TCP, 120));

    const auto snapshot = aggregator.snapshot();

    ASSERT_EQ(snapshot.size(), 2);
    EXPECT_NE(snapshot[0].key.source_ip, snapshot[0].key.destination_ip);
    EXPECT_NE(snapshot[1].key.source_ip, snapshot[1].key.destination_ip);
}

TEST(FlowAggregatorTest, SeparatesProtocolsAndAccumulatesAcrossSnapshots) {
    FlowAggregator aggregator;
    const auto tcp = make_packet("192.0.2.1", 1234, "198.51.100.2", 80,
                                 TransportProtocol::TCP, 100);
    const auto udp = make_packet("192.0.2.1", 1234, "198.51.100.2", 80,
                                 TransportProtocol::UDP, 40);

    aggregator.update(tcp);
    const auto first_snapshot = aggregator.snapshot();
    aggregator.update(tcp);
    aggregator.update(udp);
    const auto second_snapshot = aggregator.snapshot();

    ASSERT_EQ(first_snapshot.size(), 1);
    EXPECT_EQ(first_snapshot[0].stats.packet_count, 1);
    EXPECT_EQ(first_snapshot[0].stats.byte_count, 100);
    ASSERT_EQ(second_snapshot.size(), 2);

    bool found_tcp = false;
    bool found_udp = false;
    for (const auto& row : second_snapshot) {
        if (row.key.protocol == TransportProtocol::TCP) {
            found_tcp = true;
            EXPECT_EQ(row.stats.packet_count, 2);
            EXPECT_EQ(row.stats.byte_count, 200);
        } else {
            found_udp = true;
            EXPECT_EQ(row.stats.packet_count, 1);
            EXPECT_EQ(row.stats.byte_count, 40);
        }
    }
    EXPECT_TRUE(found_tcp);
    EXPECT_TRUE(found_udp);
}

