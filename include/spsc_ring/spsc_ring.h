// SPDX-License-Identifier: MIT

#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>

#if defined(__GNUC__) || defined(__clang__)
#define SPSC_RING_LIKELY(x) __builtin_expect(!!(x), 1)
#define SPSC_RING_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define SPSC_RING_LIKELY(x) (x)
#define SPSC_RING_UNLIKELY(x) (x)
#endif

namespace spsc_ring
{

template <typename Allocator = std::allocator<std::byte>> class SPSCRingBuffer
{
public:
    explicit SPSCRingBuffer(size_t min_capacity, const Allocator& alloc = Allocator{})
        : capacity_(next_power_of_two(min_capacity)), mask_(capacity_ - 1),
          commit_threshold_(capacity_ / 20), alloc_(alloc),
          buffer_(std::allocator_traits<Allocator>::allocate(alloc_, 2 * capacity_))
    {
        std::memset(buffer_, 0, 2 * capacity_);
    }

    ~SPSCRingBuffer()
    {
        std::allocator_traits<Allocator>::deallocate(alloc_, buffer_, 2 * capacity_);
    }

    SPSCRingBuffer(const SPSCRingBuffer&) = delete;
    SPSCRingBuffer& operator=(const SPSCRingBuffer&) = delete;
    SPSCRingBuffer(SPSCRingBuffer&&) = delete;
    SPSCRingBuffer& operator=(SPSCRingBuffer&&) = delete;

    template <typename WriteFn> [[nodiscard]] bool try_write(size_t write_size, WriteFn&& fn)
    {
        const size_t head_pos = head_.load(std::memory_order_relaxed);

        if (SPSC_RING_UNLIKELY(capacity_ - (head_pos - tail_cache_) < write_size))
        {
            tail_cache_ = tail_.load(std::memory_order_acquire);
            if (capacity_ - (head_pos - tail_cache_) < write_size)
                return false;
        }

        fn(std::span<std::byte>(buffer_ + (head_pos & mask_), write_size));
        head_.store(head_pos + write_size, std::memory_order_release);
        return true;
    }

    template <typename ReadFn> [[nodiscard]] bool try_read(ReadFn&& fn)
    {
        const size_t tail_pos = tail_.load(std::memory_order_relaxed);

        if (tail_pos == head_cache_)
        {
            head_cache_ = head_.load(std::memory_order_acquire);
            if (tail_pos == head_cache_)
                return false;
        }

        const size_t avail = std::min(head_cache_ - tail_pos, capacity_ - (tail_pos & mask_));
        const size_t consumed = fn(std::span<const std::byte>(buffer_ + (tail_pos & mask_), avail));
        const size_t next_tail = tail_pos + consumed;
        tail_.store(next_tail, std::memory_order_relaxed);

        if (SPSC_RING_UNLIKELY(next_tail - tail_commit_ >= commit_threshold_))
        {
            tail_commit_ = next_tail;
            tail_.store(next_tail, std::memory_order_release);
        }

        return true;
    }

    [[nodiscard]] size_t size() const noexcept
    {
        return head_.load(std::memory_order_relaxed) - tail_.load(std::memory_order_relaxed);
    }

    [[nodiscard]] size_t capacity() const noexcept { return capacity_; }
    [[nodiscard]] bool empty() const noexcept { return size() == 0; }

private:
    static constexpr size_t next_power_of_two(size_t v) noexcept
    {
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
    const size_t commit_threshold_;
    Allocator alloc_;
    std::byte* const buffer_;

    alignas(64) std::atomic<size_t> head_{0};
    size_t tail_cache_{0};

    alignas(64) std::atomic<size_t> tail_{0};
    size_t head_cache_{0};
    size_t tail_commit_{0};
};

} // namespace spsc_ring
