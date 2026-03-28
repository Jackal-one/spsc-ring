#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <spsc_ring/spsc_ring.h>

#include <cstring>
#include <random>
#include <thread>
#include <type_traits>

using SPSCRing = spsc_ring::SPSCRingBuffer<>;

TEST_CASE("constructor and type properties") {
    const SPSCRing zero_ring(0);
    CHECK(zero_ring.capacity() == 0);
    CHECK(zero_ring.empty());

    const SPSCRing rounded_ring(100);
    CHECK(rounded_ring.capacity() == 128);

    static_assert(!std::is_copy_constructible_v<SPSCRing>);
    static_assert(!std::is_copy_assignable_v<SPSCRing>);
    static_assert(!std::is_move_constructible_v<SPSCRing>);
    static_assert(!std::is_move_assignable_v<SPSCRing>);
}

TEST_CASE("read write correctness") {
    constexpr size_t size = 64;
    SPSCRing ring(size);

    CHECK(ring.capacity() == size);
    CHECK(ring.empty());
    CHECK_FALSE(ring.try_read([](std::span<const std::byte>) -> size_t { return 0; }));
    CHECK_FALSE(ring.try_write(size + 1, [](std::span<std::byte>) {}));

    CHECK(ring.try_write(size, [](std::span<std::byte> dst) {
        for (size_t i = 0; i < dst.size(); ++i) dst[i] = static_cast<std::byte>(i);
    }));
    CHECK(ring.size() == size);
    CHECK_FALSE(ring.try_write(1, [](std::span<std::byte>) {}));
    CHECK(ring.try_read([](std::span<const std::byte> src) -> size_t {
        REQUIRE(src.size() == 64);
        for (size_t i = 0; i < src.size(); ++i) REQUIRE(src[i] == static_cast<std::byte>(i));
        return src.size();
    }));
    CHECK(ring.empty());

    CHECK(ring.try_write(
        4, [](std::span<std::byte> dst) { std::memset(dst.data(), 0xFF, dst.size()); }));
    CHECK(ring.try_read([](std::span<const std::byte> src) -> size_t {
        for (size_t i = 0; i < 4; ++i) REQUIRE(src[i] == std::byte{0xFF});
        return 4;
    }));
    CHECK(ring.empty());
}

TEST_CASE("multi-message FIFO with wrap") {
    constexpr size_t size = 64;
    SPSCRing ring(size);

    CHECK(ring.try_write(
        60, [](std::span<std::byte> dst) { std::memset(dst.data(), 0xAA, dst.size()); }));
    CHECK(ring.try_read([](std::span<const std::byte> src) -> size_t {
        for (size_t i = 0; i < 60; ++i) REQUIRE(src[i] == std::byte{0xAA});
        return 60;
    }));
    CHECK(ring.try_write(
        8, [](std::span<std::byte> dst) { std::memset(dst.data(), 0xBB, dst.size()); }));
    CHECK(ring.try_read([](std::span<const std::byte> src) -> size_t {
        for (size_t i = 0; i < 8; ++i) REQUIRE(src[i] == std::byte{0xBB});
        return 8;
    }));

    constexpr size_t message_sizes[] = {1, 2, 4, 7, 31, 64, 50, 13, 3, 20};
    constexpr size_t num_messages = sizeof(message_sizes) / sizeof(message_sizes[0]);
    size_t write_idx = 0;
    size_t read_idx = 0;

    while (write_idx < num_messages) {
        const size_t msg_size = message_sizes[write_idx];
        const auto fill = static_cast<std::byte>(write_idx + 1);
        if (ring.try_write(msg_size, [&](std::span<std::byte> dst) {
            std::memset(dst.data(), static_cast<int>(fill), msg_size);
        })) {
            ++write_idx;
        } else {
            const size_t expected_size = message_sizes[read_idx];
            const auto expected_fill = static_cast<std::byte>(read_idx + 1);
            REQUIRE(ring.try_read([&](std::span<const std::byte> src) -> size_t {
                REQUIRE(src.size() >= expected_size);
                for (size_t i = 0; i < expected_size; ++i) REQUIRE(src[i] == expected_fill);
                return expected_size;
            }));
            ++read_idx;
        }
    }

    while (read_idx < num_messages) {
        const size_t expected_size = message_sizes[read_idx];
        const auto expected_fill = static_cast<std::byte>(read_idx + 1);
        REQUIRE(ring.try_read([&](std::span<const std::byte> src) -> size_t {
            REQUIRE(src.size() >= expected_size);
            for (size_t i = 0; i < expected_size; ++i) REQUIRE(src[i] == expected_fill);
            return expected_size;
        }));
        ++read_idx;
    }

    CHECK(read_idx == num_messages);
    CHECK(ring.empty());
}

TEST_CASE("concurrent producer consumer") {
    constexpr uint32_t num_messages = 100'000;
    constexpr size_t header_size = 2 * sizeof(uint32_t);
    SPSCRing ring(64 * 1024);

    std::thread producer([&] {
        std::mt19937 rng;
        std::uniform_int_distribution<uint32_t> size_dist(1, 1024);

        for (uint32_t seq = 0; seq < num_messages; ++seq) {
            const uint32_t payload_size = size_dist(rng);
            const size_t total_size = header_size + payload_size;

            ring.write(total_size, [&](std::span<std::byte> dst) {
                std::memcpy(dst.data(), &payload_size, sizeof(payload_size));
                std::memcpy(dst.data() + sizeof(payload_size), &seq, sizeof(seq));
                std::memset(dst.data() + header_size, static_cast<int>(seq & 0xFF), payload_size);
            });
        }
    });

    std::mt19937 consumer_rng;
    std::uniform_int_distribution<uint32_t> size_dist(1, 1024);

    for (uint32_t expected_seq = 0; expected_seq < num_messages; ++expected_seq) {
        const uint32_t expected_payload_size = size_dist(consumer_rng);

        ring.read([&](std::span<const std::byte> src) -> size_t {
            uint32_t payload_size;
            std::memcpy(&payload_size, src.data(), sizeof(payload_size));
            REQUIRE(payload_size == expected_payload_size);

            uint32_t seq;
            std::memcpy(&seq, src.data() + sizeof(payload_size), sizeof(seq));
            REQUIRE(seq == expected_seq);

            for (uint32_t j = 0; j < payload_size; ++j)
                REQUIRE(src[header_size + j] == static_cast<std::byte>(expected_seq & 0xFF));

            return header_size + payload_size;
        });
    }

    producer.join();
    CHECK(ring.empty());
}
