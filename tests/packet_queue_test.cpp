#include "packet_queue.hpp"

#include <thread>

#include <gtest/gtest.h>

TEST(PacketQueueTest, PopsPacketsInOrderAndDrainsAfterClose) {
    PacketQueue queue;
    queue.push(Packet{"192.0.2.1", "198.51.100.2", 1, 2, TransportProtocol::TCP, 60});
    queue.push(Packet{"192.0.2.3", "198.51.100.4", 3, 4, TransportProtocol::UDP, 80});
    queue.close();

    const auto first = queue.pop();
    const auto second = queue.pop();
    const auto empty = queue.pop();

    ASSERT_TRUE(first.has_value());
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(first->source_port, 1);
    EXPECT_EQ(second->source_port, 3);
    EXPECT_FALSE(empty.has_value());
}

TEST(PacketQueueTest, CloseUnblocksWaitingConsumerAndRejectsLaterPushes) {
    PacketQueue queue;
    std::optional<Packet> result;
    std::thread consumer([&queue, &result] {
        result = queue.pop();
    });

    queue.close();
    consumer.join();
    queue.push(Packet{"192.0.2.1", "198.51.100.2", 1, 2, TransportProtocol::TCP, 60});

    EXPECT_FALSE(result.has_value());
    EXPECT_FALSE(queue.pop().has_value());
}

