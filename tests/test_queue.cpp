#include <queue>
#include <gtest/gtest.h>

#include "queue.h"

TEST(ThreadSafeQueue, StartsEmpty) {
    ThreadSafeQueue<int> q(4);

    EXPECT_TRUE(q.empty());
    EXPECT_EQ(q.size(), 0);
    EXPECT_EQ(q.capacity(), 4);
}

TEST(ThreadSafeQueue, SingleEnqueueDequeue) {
    ThreadSafeQueue<int> q(4);

    q.enqueue(42);

    EXPECT_FALSE(q.empty());
    EXPECT_EQ(q.size(), 1);

    const int value = q.dequeue().value();
    EXPECT_EQ(value, 42);

    EXPECT_TRUE(q.empty());
    EXPECT_EQ(q.size(), 0);
}

TEST(ThreadSafeQueue, FIFOOrder) {
    ThreadSafeQueue<int> q(4);

    q.enqueue(1);
    q.enqueue(2);
    q.enqueue(3);

    EXPECT_EQ(q.dequeue(), 1);
    EXPECT_EQ(q.dequeue(), 2);
    EXPECT_EQ(q.dequeue(), 3);
}

TEST(ThreadSafeQueue, WrapAroundBehaviour) {
    ThreadSafeQueue<int> q(3);

    q.enqueue(1);
    q.enqueue(2);
    q.enqueue(3);

    EXPECT_EQ(q.dequeue(), 1);
    EXPECT_EQ(q.dequeue(), 2);

    q.enqueue(4);
    q.enqueue(5);

    EXPECT_EQ(q.dequeue(), 3);
    EXPECT_EQ(q.dequeue(), 4);
    EXPECT_EQ(q.dequeue(), 5);
}

TEST(ThreadSafeQueue, RegrowsWhenFull) {
    ThreadSafeQueue<int> q(2);

    q.enqueue(1);
    q.enqueue(2);
    q.enqueue(3);  // triggers regrow

    EXPECT_GE(q.capacity(), 3);

    EXPECT_EQ(q.dequeue(), 1);
    EXPECT_EQ(q.dequeue(), 2);
    EXPECT_EQ(q.dequeue(), 3);
}

TEST(ThreadSafeQueue, MultipleProducerSingleConsumer) {
    ThreadSafeQueue<int> q(4);

    constexpr int items = 1000;
    std::atomic<int> consumed = 0;

    std::thread producer1([&] {
        for (int i = 0; i < items; ++i) {
            q.enqueue(i);
        }
    });

    std::thread producer2([&] {
        for (int i = 0; i < items; ++i) {
            q.enqueue(i);
        }
    });

    std::thread consumer([&] {
        for (int i = 0; i < items * 2; ++i) {
            q.dequeue();
            ++consumed;
        }
    });

    producer1.join();
    producer2.join();
    consumer.join();

    EXPECT_EQ(consumed.load(), items * 2);
}