#ifndef THREAD_SAFE_QUEUE_QUEUE_H
#define THREAD_SAFE_QUEUE_QUEUE_H

#include <memory>
#include <condition_variable>

template<typename T>
class ThreadSafeQueue {
    mutable std::mutex mutex_;

    std::condition_variable not_empty_;
    std::condition_variable not_full_;

    std::unique_ptr<T[]> buffer_;

    std::size_t capacity_;
    std::size_t size_ = 0;
    std::size_t head_ = 0;
    std::size_t tail_ = 0;

    bool closed_ = false;


public:
    explicit ThreadSafeQueue(const std::size_t capacity): buffer_ (std::make_unique<T[]>(capacity)), capacity_(capacity) {}
    ~ThreadSafeQueue() = default;
    ThreadSafeQueue(const ThreadSafeQueue&) = delete;
    ThreadSafeQueue& operator=(const ThreadSafeQueue&) = delete;
    ThreadSafeQueue(ThreadSafeQueue&&) = delete;
    ThreadSafeQueue& operator=(ThreadSafeQueue&&) = delete;

    [[nodiscard]] std::size_t size() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return size_;
    }
    [[nodiscard]] std::size_t capacity() const { return capacity_; }
    [[nodiscard]] bool empty() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return size_ == 0;
    }

    //To be called by producer once no more enqueues
    void close() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (closed_) {
            return;
        }
        closed_ = true;
        not_empty_.notify_all();
        not_full_.notify_all();
    }

    bool enqueue(T item) {
        std::unique_lock<std::mutex> lock(mutex_);

        not_full_.wait(lock, [this]() {
            return size_ < capacity_ || closed_;
        });
        if (closed_) {
            return false;
        }
        buffer_[tail_] = std::move(item);
        tail_ = (tail_ + 1) % capacity_;
        size_++;

        lock.unlock();
        not_empty_.notify_one(); // only one item, so only one consumer needs to know
        return true;
    }

    std::optional<T> dequeue() {
        std::unique_lock<std::mutex> lock(mutex_);

        not_empty_.wait(lock, [this]() {
            return size_ > 0 || closed_;
        });

        if (size_ == 0) {
            return std::nullopt;
        }

        T item = std::move(buffer_[head_]);
        head_ = (head_ + 1) % capacity_;
        size_--;

        lock.unlock();
        not_full_.notify_one();

        return item;
    }
};

#endif //THREAD_SAFE_QUEUE_QUEUE_H