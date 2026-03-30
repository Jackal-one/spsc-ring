// SPDX-License-Identifier: MIT

#pragma once

#include <atomic>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

#if defined(__GNUC__) || defined(__clang__)
#define MGC_LIKELY(x) __builtin_expect(!!(x), 1)
#define MGC_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define MGC_LIKELY(x) (x)
#define MGC_UNLIKELY(x) (x)
#endif

#ifdef __has_cpp_attribute
#if __has_cpp_attribute(nodiscard)
#define MGC_NODISCARD [[nodiscard]]
#endif
#endif
#ifndef MGC_NODISCARD
#define MGC_NODISCARD
#endif

#if defined(_MSC_VER)
#define MGC_FORCE_INLINE __forceinline
#elif defined(__GNUC__) || defined(__clang__)
#define MGC_FORCE_INLINE inline __attribute__((always_inline))
#else
#define MGC_FORCE_INLINE inline
#endif

namespace mgc {
namespace detail {

static constexpr size_t kCacheLineSize = 64;

constexpr size_t next_power_of_two(size_t v) noexcept {
    if (v == 0) return 1;
    --v;
    v |= v >> 1;
    v |= v >> 2;
    v |= v >> 4;
    v |= v >> 8;
    v |= v >> 16;
    v |= v >> 32;
    return v + 1;
}

}  // namespace detail

template <typename Allocator = std::allocator<uint8_t>>
struct alignas(detail::kCacheLineSize) SPSCByteQueue {
    SPSCByteQueue(const SPSCByteQueue&) = delete;
    SPSCByteQueue& operator=(const SPSCByteQueue&) = delete;
    SPSCByteQueue(SPSCByteQueue&&) = delete;
    SPSCByteQueue& operator=(SPSCByteQueue&&) = delete;

    explicit SPSCByteQueue(size_t min_capacity, const Allocator& alloc = Allocator())
        : capacity_(detail::next_power_of_two(min_capacity)),
          mask_(capacity_ - 1),
          buffer_(2 * capacity_, 0, alloc) {}

    template <typename WriteFn>
    MGC_NODISCARD MGC_FORCE_INLINE bool try_write(
        size_t write_size, WriteFn&& fn) noexcept {
        const size_t head_pos = head_.load(std::memory_order_relaxed);

        if (MGC_UNLIKELY(capacity_ - (head_pos - tail_cache_) < write_size)) {
            tail_cache_ = tail_.load(std::memory_order_acquire);
            if (capacity_ - (head_pos - tail_cache_) < write_size) return false;
        }

        fn(buffer_.data() + (head_pos & mask_), write_size);
        head_.store(head_pos + write_size, std::memory_order_release);
        return true;
    }

    template <typename ReadFn>
    MGC_NODISCARD MGC_FORCE_INLINE bool try_read(ReadFn&& fn) noexcept {
        const size_t tail_pos = tail_.load(std::memory_order_relaxed);

        if (tail_pos == head_cache_) {
            head_cache_ = head_.load(std::memory_order_acquire);
            if (tail_pos == head_cache_) return false;
        }

        const size_t read = fn(static_cast<const uint8_t*>(buffer_.data()) + (tail_pos & mask_),
            head_cache_ - tail_pos);
        tail_.store(tail_pos + read, std::memory_order_release);
        return true;
    }

    template <typename WriteFn>
    MGC_FORCE_INLINE void write(size_t write_size, WriteFn&& fn) noexcept {
        assert(write_size <= capacity_);
        const size_t head_pos = head_.load(std::memory_order_relaxed);

        if (MGC_UNLIKELY(capacity_ - (head_pos - tail_cache_) < write_size)) {
            tail_cache_ = tail_.load(std::memory_order_acquire);
            while (capacity_ - (head_pos - tail_cache_) < write_size)
                tail_cache_ = tail_.load(std::memory_order_acquire);
        }

        fn(buffer_.data() + (head_pos & mask_), write_size);
        head_.store(head_pos + write_size, std::memory_order_release);
    }

    template <typename ReadFn>
    MGC_FORCE_INLINE void read(ReadFn&& fn) noexcept {
        const size_t tail_pos = tail_.load(std::memory_order_relaxed);

        if (tail_pos == head_cache_) {
            head_cache_ = head_.load(std::memory_order_acquire);
            while (tail_pos == head_cache_) head_cache_ = head_.load(std::memory_order_acquire);
        }

        const size_t read = fn(static_cast<const uint8_t*>(buffer_.data()) + (tail_pos & mask_),
            head_cache_ - tail_pos);
        tail_.store(tail_pos + read, std::memory_order_release);
    }

    MGC_NODISCARD size_t size() const noexcept {
        return head_.load(std::memory_order_relaxed) - tail_.load(std::memory_order_relaxed);
    }

    MGC_NODISCARD size_t capacity() const noexcept { return capacity_; }
    MGC_NODISCARD bool empty() const noexcept { return size() == 0; }

private:
    const size_t capacity_;
    const size_t mask_;
    std::vector<uint8_t, Allocator> buffer_;

    alignas(detail::kCacheLineSize) std::atomic<size_t> head_{0};
    size_t tail_cache_{0};
    alignas(detail::kCacheLineSize) std::atomic<size_t> tail_{0};
    size_t head_cache_{0};
};

static_assert(alignof(SPSCByteQueue<>) >= detail::kCacheLineSize, "");
static_assert(sizeof(SPSCByteQueue<>) % detail::kCacheLineSize == 0, "");

}  // namespace mgc

#undef MGC_LIKELY
#undef MGC_UNLIKELY
#undef MGC_NODISCARD
#undef MGC_FORCE_INLINE
