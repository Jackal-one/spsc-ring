// SPDX-License-Identifier: MIT

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgc/spsc_byte_queue.h>

#include <cstring>
#include <random>
#include <thread>
#include <type_traits>

using SPSCByteQueue = mgc::SPSCByteQueue<>;

TEST_CASE("constructor and type properties") {
    const SPSCByteQueue zero_q(0);
    CHECK(zero_q.capacity() == 1);
    CHECK(zero_q.empty());

    const SPSCByteQueue rounded_q(100);
    CHECK(rounded_q.capacity() == 128);

    static_assert(!std::is_copy_constructible<SPSCByteQueue>::value, "");
    static_assert(!std::is_copy_assignable<SPSCByteQueue>::value, "");
    static_assert(!std::is_move_constructible<SPSCByteQueue>::value, "");
    static_assert(!std::is_move_assignable<SPSCByteQueue>::value, "");
}

TEST_CASE("read write correctness") {
    constexpr size_t size = 64;
    SPSCByteQueue q(size);

    CHECK(q.capacity() == size);
    CHECK(q.empty());
    CHECK_FALSE(q.try_read([](const uint8_t*, size_t) -> size_t { return 0; }));
    CHECK_FALSE(q.try_write(size + 1, [](uint8_t*, size_t) {}));

    CHECK(q.try_write(size, [](uint8_t* dst, size_t len) {
        for (size_t i = 0; i < len; ++i) dst[i] = static_cast<uint8_t>(i);
    }));
    CHECK(q.size() == size);
    CHECK_FALSE(q.try_write(1, [](uint8_t*, size_t) {}));
    CHECK(q.try_read([](const uint8_t* src, size_t len) -> size_t {
        REQUIRE(len == 64);
        for (size_t i = 0; i < len; ++i) REQUIRE(src[i] == static_cast<uint8_t>(i));
        return len;
    }));
    CHECK(q.empty());

    CHECK(q.try_write(4, [](uint8_t* dst, size_t len) { std::memset(dst, 0xFF, len); }));
    CHECK(q.try_read([](const uint8_t* src, size_t) -> size_t {
        for (size_t i = 0; i < 4; ++i) REQUIRE(src[i] == 0xFF);
        return 4;
    }));
    CHECK(q.empty());
}

TEST_CASE("multi-message FIFO with wrap") {
    constexpr size_t size = 64;
    SPSCByteQueue q(size);

    CHECK(q.try_write(60, [](uint8_t* dst, size_t len) { std::memset(dst, 0xAA, len); }));
    CHECK(q.try_read([](const uint8_t* src, size_t) -> size_t {
        for (size_t i = 0; i < 60; ++i) REQUIRE(src[i] == 0xAA);
        return 60;
    }));
    CHECK(q.try_write(8, [](uint8_t* dst, size_t len) { std::memset(dst, 0xBB, len); }));
    CHECK(q.try_read([](const uint8_t* src, size_t) -> size_t {
        for (size_t i = 0; i < 8; ++i) REQUIRE(src[i] == 0xBB);
        return 8;
    }));

    constexpr size_t message_sizes[] = {1, 2, 4, 7, 31, 64, 50, 13, 3, 20};
    constexpr size_t num_messages = sizeof(message_sizes) / sizeof(message_sizes[0]);
    size_t write_idx = 0;
    size_t read_idx = 0;

    while (write_idx < num_messages) {
        const size_t msg_size = message_sizes[write_idx];
        const uint8_t fill = static_cast<uint8_t>(write_idx + 1);
        if (q.try_write(
                msg_size, [&](uint8_t* dst, size_t) { std::memset(dst, fill, msg_size); })) {
            ++write_idx;
        } else {
            const size_t expected_size = message_sizes[read_idx];
            const uint8_t expected_fill = static_cast<uint8_t>(read_idx + 1);
            REQUIRE(q.try_read([&](const uint8_t* src, size_t len) -> size_t {
                REQUIRE(len >= expected_size);
                for (size_t i = 0; i < expected_size; ++i) REQUIRE(src[i] == expected_fill);
                return expected_size;
            }));
            ++read_idx;
        }
    }

    while (read_idx < num_messages) {
        const size_t expected_size = message_sizes[read_idx];
        const uint8_t expected_fill = static_cast<uint8_t>(read_idx + 1);
        REQUIRE(q.try_read([&](const uint8_t* src, size_t len) -> size_t {
            REQUIRE(len >= expected_size);
            for (size_t i = 0; i < expected_size; ++i) REQUIRE(src[i] == expected_fill);
            return expected_size;
        }));
        ++read_idx;
    }

    CHECK(read_idx == num_messages);
    CHECK(q.empty());
}

TEST_CASE("concurrent producer consumer") {
    const uint32_t num_messages = 100'000;
    const size_t header_size = 2 * sizeof(uint32_t);
    SPSCByteQueue q(size_t{64} * 1024);

    std::thread producer([&] {
        std::mt19937 rng;
        std::uniform_int_distribution<uint32_t> size_dist(1, 1024);

        for (uint32_t seq = 0; seq < num_messages; ++seq) {
            const uint32_t payload_size = size_dist(rng);
            const size_t total_size = header_size + payload_size;

            q.write(total_size, [&](uint8_t* dst, size_t) {
                std::memcpy(dst, &payload_size, sizeof(payload_size));
                std::memcpy(dst + sizeof(payload_size), &seq, sizeof(seq));
                std::memset(dst + header_size, static_cast<int>(seq & 0xFF), payload_size);
            });
        }
    });

    std::mt19937 consumer_rng;
    std::uniform_int_distribution<uint32_t> size_dist(1, 1024);

    for (uint32_t expected_seq = 0; expected_seq < num_messages; ++expected_seq) {
        const uint32_t expected_payload_size = size_dist(consumer_rng);

        q.read([&](const uint8_t* src, size_t) -> size_t {
            uint32_t payload_size;
            std::memcpy(&payload_size, src, sizeof(payload_size));
            REQUIRE(payload_size == expected_payload_size);

            uint32_t seq;
            std::memcpy(&seq, src + sizeof(payload_size), sizeof(seq));
            REQUIRE(seq == expected_seq);

            for (uint32_t j = 0; j < payload_size; ++j)
                REQUIRE(src[header_size + j] == static_cast<uint8_t>(expected_seq & 0xFF));

            return header_size + payload_size;
        });
    }

    producer.join();
    CHECK(q.empty());
}
