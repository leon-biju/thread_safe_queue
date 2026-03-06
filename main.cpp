#include <iostream>
#include <print>
#include "queue.h"

int main() {
    auto queue = ThreadSafeQueue<std::string>(2);
    queue.enqueue("hello");
    queue.enqueue("world");
    queue.enqueue("world");
    std::println("cap={}", queue.capacity());
    return 0;
}