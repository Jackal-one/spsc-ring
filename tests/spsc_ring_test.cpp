#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <spsc_ring/spsc_ring.h>

#include <cstring>
#include <random>
#include <thread>
#include <vector>

TEST_CASE("empty buffer state") {
    spsc_ring::SPSCRingBuffer ring(1024);
    CHECK(ring.capacity() == 1024);
    CHECK(ring.size() == 0);
    CHECK(ring.empty());
    CHECK_FALSE(ring.try_read([](std::span<const std::byte>) -> size_t { return 0; }));
}

TEST_CASE("write then read") {
    spsc_ring::SPSCRingBuffer ring(1024);
    uint32_t val_in = 0xDEADBEEF;
    uint32_t val_out = 0;

    CHECK(ring.try_write(sizeof(val_in),
        [&](std::span<std::byte> dst) { std::memcpy(dst.data(), &val_in, sizeof(val_in)); }));

    CHECK(ring.size() == sizeof(val_in));
    CHECK_FALSE(ring.empty());

    CHECK(ring.try_read([&](std::span<const std::byte> src) -> size_t {
        std::memcpy(&val_out, src.data(), sizeof(val_out));
        return sizeof(val_out);
    }));

    CHECK(val_out == 0xDEADBEEF);
    CHECK(ring.empty());
}

TEST_CASE("fill to capacity") {
    spsc_ring::SPSCRingBuffer ring(64);
    std::vector<std::byte> payload(64, std::byte{0xAB});

    CHECK(ring.try_write(
        64, [&](std::span<std::byte> dst) { std::memcpy(dst.data(), payload.data(), 64); }));

    CHECK_FALSE(ring.try_write(1, [](std::span<std::byte>) {}));

    CHECK(ring.try_read([](std::span<const std::byte> src) -> size_t { return src.size(); }));
    CHECK(ring.empty());
}

TEST_CASE("oversized write fails") {
    spsc_ring::SPSCRingBuffer ring(64);
    CHECK_FALSE(ring.try_write(65, [](std::span<std::byte>) {}));
}

TEST_CASE("capacity rounds to power of two") {
    spsc_ring::SPSCRingBuffer ring(100);
    CHECK(ring.capacity() == 128);
}

TEST_CASE("capacity 1") {
    spsc_ring::SPSCRingBuffer ring(1);
    CHECK(ring.capacity() == 1);

    CHECK(ring.try_write(1, [](std::span<std::byte> dst) { dst[0] = std::byte{42}; }));
    CHECK_FALSE(ring.try_write(1, [](std::span<std::byte>) {}));

    std::byte out{};
    CHECK(ring.try_read([&](std::span<const std::byte> src) -> size_t {
        out = src[0];
        return 1;
    }));
    CHECK(out == std::byte{42});
}

TEST_CASE("concurrent producer consumer") {
    constexpr size_t num_messages = 1'000'000;
    constexpr size_t size_bytes = sizeof(uint32_t);
    spsc_ring::SPSCRingBuffer ring(64 * 1024);

    std::thread producer([&] {
        std::mt19937 rng;
        std::uniform_int_distribution<uint32_t> dist(1, 1024);

        for (size_t i = 0; i < num_messages; ++i) {
            uint32_t payload_size = dist(rng);
            size_t total = size_bytes + payload_size;

            while (!ring.try_write(total, [&](std::span<std::byte> dst) {
                std::memcpy(dst.data(), &payload_size, size_bytes);
                std::memset(dst.data() + size_bytes, static_cast<int>(i & 0xFF), payload_size);
            })) {
            }
        }
    });

    size_t received = 0;

    while (received < num_messages) {
        while (ring.try_read([&](std::span<const std::byte> src) -> size_t {
            REQUIRE(src.size() >= size_bytes);
            uint32_t payload_size;
            std::memcpy(&payload_size, src.data(), size_bytes);
            REQUIRE(src.size() >= size_bytes + payload_size);
            for (size_t i = 0; i < payload_size; ++i)
                REQUIRE(src[size_bytes + i] == (std::byte)(received & 0xFF));
            ++received;
            return size_bytes + payload_size;
        }));
    }

    producer.join();
    CHECK(received == num_messages);
    CHECK(ring.empty());
}
