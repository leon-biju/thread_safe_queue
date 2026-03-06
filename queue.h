//
// Created by leon on 3/6/26.
//

#ifndef THREAD_SAFE_QUEUE_QUEUE_H
#define THREAD_SAFE_QUEUE_QUEUE_H

#include <memory>

template<typename T>
class ThreadSafeQueue {
    std::mutex mutex_;
    std::unique_ptr<T[]> buffer_;

    std::size_t capacity_;
    std::size_t size_ = 0;
    std::size_t head_ = 0;
    std::size_t tail_ = 0;
    void regrow(const std::size_t new_capacity){
        //should we check if mutex is active?
        auto new_buffer = std::make_unique<T[]>(new_capacity);
        for (std::size_t i = 0; i < size_; i++) {
            new_buffer[i] = std::move(buffer_[(head_ + i) % capacity_]);
        }
        buffer_ = std::move(new_buffer);
        capacity_ = new_capacity;
        head_ = 0;
        tail_ = size_;
    }
public:
    explicit ThreadSafeQueue(const std::size_t capacity): buffer_ (std::make_unique<T[]>(capacity)), capacity_(capacity) {}
    ~ThreadSafeQueue() = default;
    [[nodiscard]] std::size_t size() {
        std::lock_guard<std::mutex> lock(mutex_);
        return size_;
    }
    [[nodiscard]] std::size_t capacity() {
        std::lock_guard<std::mutex> lock(mutex_);
        return capacity_;
    }
    [[nodiscard]] bool empty() {
        std::lock_guard<std::mutex> lock(mutex_);
        return size_ == 0;
    }

    void enqueue(const T item) {
        std::lock_guard<std::mutex> lock(mutex_);

        if (size_ == capacity_) {
            regrow(capacity_ * 2);
        }
        buffer_[tail_] = std::move(item);
        tail_ = (tail_ + 1) % capacity_;
        size_++;
    }

    std::optional<T> dequeue() {
        std::lock_guard<std::mutex> lock(mutex_);

        if (size_ == 0) {
            mutex_.unlock();
            return std::nullopt;
        }
        T item = std::move(buffer_[head_]);
        head_ = (head_ + 1) % capacity_;
        size_--;

        return item;
    }
};

#endif //THREAD_SAFE_QUEUE_QUEUE_H