#include "packet_parser.hpp"

#include <cstdint>
#include <vector>

#include <gtest/gtest.h>

namespace {

std::vector<std::uint8_t> make_packet(std::uint8_t protocol) {
    std::vector<std::uint8_t> bytes(14 + 20 + 20);
    bytes[12] = 0x08;
    bytes[13] = 0x00;

    const std::size_t ip = 14;
    bytes[ip] = 0x45;
    bytes[ip + 9] = protocol;
    bytes[ip + 12] = 192;
    bytes[ip + 13] = 0;
    bytes[ip + 14] = 2;
    bytes[ip + 15] = 1;
    bytes[ip + 16] = 198;
    bytes[ip + 17] = 51;
    bytes[ip + 18] = 100;
    bytes[ip + 19] = 2;

    const std::size_t transport = ip + 20;
    bytes[transport] = 0x12;
    bytes[transport + 1] = 0x34;
    bytes[transport + 2] = 0x00;
    bytes[transport + 3] = 0x50;
    return bytes;
}

}  // namespace

TEST(PacketParserTest, ParsesTcpPacketFields) {
    const auto bytes = make_packet(6);
    const PacketParser parser;

    const auto packet = parser.parse(bytes.data(), bytes.size(), 60);

    ASSERT_TRUE(packet.has_value());
    EXPECT_EQ(packet->source_ip, "192.0.2.1");
    EXPECT_EQ(packet->destination_ip, "198.51.100.2");
    EXPECT_EQ(packet->source_port, 0x1234);
    EXPECT_EQ(packet->destination_port, 80);
    EXPECT_EQ(packet->protocol, TransportProtocol::TCP);
    EXPECT_EQ(packet->wire_bytes, 60);
}

TEST(PacketParserTest, ParsesUdpPacketFields) {
    const auto bytes = make_packet(17);
    const PacketParser parser;

    const auto packet = parser.parse(bytes.data(), bytes.size(), 42);

    ASSERT_TRUE(packet.has_value());
    EXPECT_EQ(packet->protocol, TransportProtocol::UDP);
    EXPECT_EQ(packet->source_port, 0x1234);
    EXPECT_EQ(packet->destination_port, 80);
    EXPECT_EQ(packet->wire_bytes, 42);
}

TEST(PacketParserTest, RejectsTruncatedAndUnsupportedPackets) {
    const PacketParser parser;
    const auto tcp = make_packet(6);
    EXPECT_FALSE(parser.parse(tcp.data(), 13, 60).has_value());
    EXPECT_FALSE(parser.parse(tcp.data(), tcp.size() - 1, 60).has_value());

    const auto unsupported = make_packet(1);
    EXPECT_FALSE(parser.parse(unsupported.data(), unsupported.size(), 60).has_value());

    auto later_fragment = make_packet(6);
    later_fragment[14 + 6] = 0;
    later_fragment[14 + 7] = 1;
    EXPECT_FALSE(parser.parse(later_fragment.data(), later_fragment.size(), 60).has_value());
}

