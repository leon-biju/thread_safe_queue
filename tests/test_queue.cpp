#include <gtest/gtest.h>
#include <thread>
#include <chrono>
#include <vector>
#include <atomic>
#include <optional>
#include "queue.h"

using namespace std::chrono_literals;

// ─────────────────────────────────────────────
// BASIC CORRECTNESS
// ─────────────────────────────────────────────

TEST(ThreadSafeQueue, EnqueueDequeueOrdering) {
    ThreadSafeQueue<int> q(8);
    q.enqueue(1);
    q.enqueue(2);
    q.enqueue(3);
    EXPECT_EQ(*q.dequeue(), 1);
    EXPECT_EQ(*q.dequeue(), 2);
    EXPECT_EQ(*q.dequeue(), 3);
}

TEST(ThreadSafeQueue, SizeTracking) {
    ThreadSafeQueue<int> q(8);
    EXPECT_EQ(q.size(), 0);
    q.enqueue(1);
    EXPECT_EQ(q.size(), 1);
    q.enqueue(2);
    EXPECT_EQ(q.size(), 2);
    q.dequeue();
    EXPECT_EQ(q.size(), 1);
}

TEST(ThreadSafeQueue, EmptyAndFull) {
    ThreadSafeQueue<int> q(2);
    EXPECT_TRUE(q.empty());
    q.enqueue(1);
    EXPECT_FALSE(q.empty());
    q.enqueue(2);
    // can't test full() directly without blocking, but size == capacity
    EXPECT_EQ(q.size(), q.capacity());
}

TEST(ThreadSafeQueue, WrapAround) {
    // Fill, drain halfway, fill again — exercises the ring buffer wrap
    ThreadSafeQueue<int> q(4);
    q.enqueue(1); q.enqueue(2); q.enqueue(3); q.enqueue(4);
    q.dequeue(); q.dequeue();             // head now at index 2
    q.enqueue(5); q.enqueue(6);           // tail wraps around
    EXPECT_EQ(*q.dequeue(), 3);
    EXPECT_EQ(*q.dequeue(), 4);
    EXPECT_EQ(*q.dequeue(), 5);
    EXPECT_EQ(*q.dequeue(), 6);
}

TEST(ThreadSafeQueue, MoveOnlyType) {
    // Verifies move semantics work — unique_ptr is move-only
    ThreadSafeQueue<std::unique_ptr<int>> q(4);
    q.enqueue(std::make_unique<int>(42));
    auto item = q.dequeue();
    ASSERT_TRUE(item.has_value());
    EXPECT_EQ(**item, 42);
}

TEST(ThreadSafeQueue, CapacityIsImmutable) {
    ThreadSafeQueue<int> q(16);
    EXPECT_EQ(q.capacity(), 16);
    q.enqueue(1);
    q.dequeue();
    EXPECT_EQ(q.capacity(), 16); // unchanged
}

// ─────────────────────────────────────────────
// CLOSE BEHAVIOUR
// ─────────────────────────────────────────────

TEST(ThreadSafeQueue, DequeueOnClosedEmptyReturnsNullopt) {
    ThreadSafeQueue<int> q(4);
    q.close();
    auto result = q.dequeue();
    EXPECT_FALSE(result.has_value());
}

TEST(ThreadSafeQueue, DequeueOnClosedNonEmptyDrainsFirst) {
    // close() should not discard items already in the queue
    ThreadSafeQueue<int> q(4);
    q.enqueue(10);
    q.enqueue(20);
    q.close();
    EXPECT_EQ(*q.dequeue(), 10);
    EXPECT_EQ(*q.dequeue(), 20);
    EXPECT_FALSE(q.dequeue().has_value()); // now empty and closed
}

TEST(ThreadSafeQueue, EnqueueOnClosedQueueFails) {
    ThreadSafeQueue<int> q(4);
    q.close();
    EXPECT_FALSE(q.enqueue(1));
}

TEST(ThreadSafeQueue, DoubleCloseIsIdempotent) {
    ThreadSafeQueue<int> q(4);
    EXPECT_NO_THROW(q.close());
    EXPECT_NO_THROW(q.close()); // second close should not throw or crash
}

// ─────────────────────────────────────────────
// BLOCKING BEHAVIOUR — the most important tests
// ─────────────────────────────────────────────

TEST(ThreadSafeQueue, ConsumerBlocksUntilItemAvailable) {
    ThreadSafeQueue<int> q(4);
    std::atomic<bool> consumer_received{false};

    std::thread consumer([&] {
        auto item = q.dequeue();         // should block here
        EXPECT_EQ(*item, 99);
        consumer_received.store(true);
    });

    std::this_thread::sleep_for(50ms);   // give consumer time to block
    EXPECT_FALSE(consumer_received.load()); // should still be blocking
    q.enqueue(99);
    consumer.join();
    EXPECT_TRUE(consumer_received.load());
}

TEST(ThreadSafeQueue, ProducerBlocksWhenFull) {
    ThreadSafeQueue<int> q(2);
    q.enqueue(1);
    q.enqueue(2); // now full

    std::atomic<bool> producer_unblocked{false};

    std::thread producer([&] {
        q.enqueue(3);                    // should block here
        producer_unblocked.store(true);
    });

    std::this_thread::sleep_for(50ms);
    EXPECT_FALSE(producer_unblocked.load()); // should still be blocking
    q.dequeue();                             // make room
    producer.join();
    EXPECT_TRUE(producer_unblocked.load());
}

TEST(ThreadSafeQueue, BlockedConsumerWakesOnClose) {
    ThreadSafeQueue<int> q(4);
    std::atomic<bool> consumer_returned{false};

    std::thread consumer([&] {
        auto item = q.dequeue();         // blocks on empty queue
        EXPECT_FALSE(item.has_value());  // should return nullopt on close
        consumer_returned.store(true);
    });

    std::this_thread::sleep_for(50ms);
    EXPECT_FALSE(consumer_returned.load());
    q.close();                           // should wake the consumer
    consumer.join();
    EXPECT_TRUE(consumer_returned.load());
}

TEST(ThreadSafeQueue, BlockedProducerWakesOnClose) {
    ThreadSafeQueue<int> q(1);
    q.enqueue(1); // full

    std::atomic<bool> producer_returned{false};

    std::thread producer([&] {
        EXPECT_FALSE(q.enqueue(2)); // blocks then returns false
        producer_returned.store(true);
    });

    std::this_thread::sleep_for(50ms);
    EXPECT_FALSE(producer_returned.load());
    q.close();
    producer.join();
    EXPECT_TRUE(producer_returned.load());
}


TEST(ThreadSafeQueue, MultipleBlockedConsumersAllWakeOnClose) {
    ThreadSafeQueue<int> q(4);
    constexpr int consumer_count = 8;
    std::atomic<int> woken{0};
    std::vector<std::thread> consumers;

    for (int i = 0; i < consumer_count; ++i) {
        consumers.emplace_back([&] {
            q.dequeue();                 // all block on empty queue
            woken.fetch_add(1);
        });
    }

    std::this_thread::sleep_for(50ms);
    EXPECT_EQ(woken.load(), 0);          // none should have woken yet
    q.close();

    for (auto& t : consumers) t.join();
    EXPECT_EQ(woken.load(), consumer_count); // all woken by close
}

// ─────────────────────────────────────────────
// CONCURRENT CORRECTNESS
// ─────────────────────────────────────────────

TEST(ThreadSafeQueue, SingleProducerSingleConsumer) {
    constexpr int total = 100'000;
    ThreadSafeQueue<int> q(256);
    std::atomic<int> consumed{0};

    std::thread producer([&] {
        for (int i = 0; i < total; ++i) q.enqueue(i);
        q.close();
    });

    std::thread consumer([&] {
        while (auto item = q.dequeue()) {
            consumed.fetch_add(1, std::memory_order_relaxed);
        }
    });

    producer.join();
    consumer.join();
    EXPECT_EQ(consumed.load(), total);
}

TEST(ThreadSafeQueue, MultiProducerSingleConsumer) {
    constexpr int total = 100'000;
    constexpr int producer_count = 4;
    constexpr int per_producer = total / producer_count;
    ThreadSafeQueue<int> q(256);
    std::atomic<int> consumed{0};
    std::atomic<int> producers_done{0};
    std::vector<std::thread> producers;

    for (int p = 0; p < producer_count; ++p) {
        producers.emplace_back([&] {
            for (int i = 0; i < per_producer; ++i) q.enqueue(i);
            if (producers_done.fetch_add(1) == producer_count - 1) {
                q.close(); // last producer closes
            }
        });
    }

    std::thread consumer([&] {
        while (auto item = q.dequeue()) {
            consumed.fetch_add(1, std::memory_order_relaxed);
        }
    });

    for (auto& t : producers) t.join();
    consumer.join();
    EXPECT_EQ(consumed.load(), total);
}

TEST(ThreadSafeQueue, SingleProducerMultiConsumer) {
    constexpr int total = 100'000;
    constexpr int consumer_count = 4;
    ThreadSafeQueue<int> q(256);
    std::atomic<int> consumed{0};

    std::thread producer([&] {
        for (int i = 0; i < total; ++i) q.enqueue(i);
        q.close();
    });

    std::vector<std::thread> consumers;
    for (int c = 0; c < consumer_count; ++c) {
        consumers.emplace_back([&] {
            while (auto item = q.dequeue()) {
                consumed.fetch_add(1, std::memory_order_relaxed);
            }
        });
    }

    producer.join();
    for (auto& t : consumers) t.join();
    EXPECT_EQ(consumed.load(), total);
}

TEST(ThreadSafeQueue, MultiProducerMultiConsumer) {
    constexpr int total = 100'000;
    constexpr int producer_count = 4;
    constexpr int consumer_count = 4;
    constexpr int per_producer = total / producer_count;
    ThreadSafeQueue<int> q(256);
    std::atomic<int> consumed{0};
    std::atomic<int> producers_done{0};

    std::vector<std::thread> producers;
    std::vector<std::thread> consumers;

    for (int p = 0; p < producer_count; ++p) {
        producers.emplace_back([&] {
            for (int i = 0; i < per_producer; ++i) q.enqueue(i);
            if (producers_done.fetch_add(1) == producer_count - 1) {
                q.close();
            }
        });
    }

    for (int c = 0; c < consumer_count; ++c) {
        consumers.emplace_back([&] {
            while (auto item = q.dequeue()) {
                consumed.fetch_add(1, std::memory_order_relaxed);
            }
        });
    }

    for (auto& t : producers) t.join();
    for (auto& t : consumers) t.join();
    EXPECT_EQ(consumed.load(), total);
}

// ─────────────────────────────────────────────
// STRESS TEST
// ─────────────────────────────────────────────

TEST(ThreadSafeQueue, StressTest) {
    constexpr int total = 1'000'000;
    constexpr int producer_count = 8;
    constexpr int consumer_count = 4;
    constexpr int per_producer = total / producer_count;
    ThreadSafeQueue<int> q(512);
    std::atomic<int> consumed{0};
    std::atomic<int> producers_done{0};

    std::vector<std::thread> producers;
    std::vector<std::thread> consumers;

    for (int p = 0; p < producer_count; ++p) {
        producers.emplace_back([&] {
            for (int i = 0; i < per_producer; ++i) q.enqueue(i);
            if (producers_done.fetch_add(1) == producer_count - 1) {
                q.close();
            }
        });
    }

    for (int c = 0; c < consumer_count; ++c) {
        consumers.emplace_back([&] {
            while (auto item = q.dequeue()) {
                consumed.fetch_add(1, std::memory_order_relaxed);
            }
        });
    }

    for (auto& t : producers) t.join();
    for (auto& t : consumers) t.join();
    EXPECT_EQ(consumed.load(), total);
}