// SPDX-License-Identifier: MIT

#pragma once

#include <atomic>
#include <cstddef>
#include <cstring>
#include <memory>
#include <span>
#include <vector>

#if defined(__GNUC__) || defined(__clang__)
#define SPSC_RING_LIKELY(x) __builtin_expect(!!(x), 1)
#define SPSC_RING_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define SPSC_RING_LIKELY(x) (x)
#define SPSC_RING_UNLIKELY(x) (x)
#endif

namespace spsc_ring {

template <typename Allocator = std::allocator<std::byte>>
class alignas(64) SPSCRingBuffer {
public:
    explicit SPSCRingBuffer(size_t min_capacity, const Allocator& alloc = Allocator{})
        : capacity_(next_power_of_two(min_capacity)),
          mask_(capacity_ - 1),
          buffer_(2 * capacity_, std::byte{0}, alloc) {}

    SPSCRingBuffer(const SPSCRingBuffer&) = delete;
    SPSCRingBuffer& operator=(const SPSCRingBuffer&) = delete;
    SPSCRingBuffer(SPSCRingBuffer&&) = delete;
    SPSCRingBuffer& operator=(SPSCRingBuffer&&) = delete;

    template <typename WriteFn>
    [[nodiscard]] bool try_write(size_t write_size, WriteFn&& fn) {
        const size_t head_pos = head_.load(std::memory_order_relaxed);

        if (SPSC_RING_UNLIKELY(capacity_ - (head_pos - tail_cache_) < write_size)) {
            tail_cache_ = tail_.load(std::memory_order_acquire);
            if (capacity_ - (head_pos - tail_cache_) < write_size) return false;
        }

        fn(std::span<std::byte>(buffer_.data() + (head_pos & mask_), write_size));
        head_.store(head_pos + write_size, std::memory_order_release);
        return true;
    }

    template <typename ReadFn>
    [[nodiscard]] bool try_read(ReadFn&& fn) {
        const size_t tail_pos = tail_.load(std::memory_order_relaxed);

        if (tail_pos == head_cache_) {
            head_cache_ = head_.load(std::memory_order_acquire);
            if (tail_pos == head_cache_) return false;
        }

        const size_t read = fn(std::span<const std::byte>(
            buffer_.data() + (tail_pos & mask_), head_cache_ - tail_pos));
        tail_.store(tail_pos + read, std::memory_order_release);
        return true;
    }

    template <typename WriteFn>
    void write(size_t write_size, WriteFn&& fn) {
        const size_t head_pos = head_.load(std::memory_order_relaxed);

        if (SPSC_RING_UNLIKELY(capacity_ - (head_pos - tail_cache_) < write_size)) {
            tail_cache_ = tail_.load(std::memory_order_acquire);
            while (capacity_ - (head_pos - tail_cache_) < write_size)
                tail_cache_ = tail_.load(std::memory_order_acquire);
        }

        fn(std::span<std::byte>(buffer_.data() + (head_pos & mask_), write_size));
        head_.store(head_pos + write_size, std::memory_order_release);
    }

    template <typename ReadFn>
    void read(ReadFn&& fn) {
        const size_t tail_pos = tail_.load(std::memory_order_relaxed);

        if (tail_pos == head_cache_) {
            head_cache_ = head_.load(std::memory_order_acquire);
            while (tail_pos == head_cache_) head_cache_ = head_.load(std::memory_order_acquire);
        }

        const size_t read = fn(std::span<const std::byte>(
            buffer_.data() + (tail_pos & mask_), head_cache_ - tail_pos));
        tail_.store(tail_pos + read, std::memory_order_release);
    }

    [[nodiscard]] size_t size() const noexcept {
        return head_.load(std::memory_order_relaxed) - tail_.load(std::memory_order_relaxed);
    }

    [[nodiscard]] size_t capacity() const noexcept { return capacity_; }
    [[nodiscard]] bool empty() const noexcept { return size() == 0; }

private:
    static constexpr size_t next_power_of_two(size_t v) noexcept {
        --v;
        v |= v >> 1;
        v |= v >> 2;
        v |= v >> 4;
        v |= v >> 8;
        v |= v >> 16;
        v |= v >> 32;
        return v + 1;
    }

    const size_t capacity_;
    const size_t mask_;
    std::vector<std::byte, Allocator> buffer_;

    alignas(64) std::atomic<size_t> head_{0};
    size_t tail_cache_{0};
    alignas(64) std::atomic<size_t> tail_{0};
    size_t head_cache_{0};
};

}  // namespace spsc_ring
