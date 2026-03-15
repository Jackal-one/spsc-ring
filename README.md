# spsc_ring

A high-performance, lock-free SPSC byte ring buffer for C++20. Header-only, zero dependencies.

- **Zero-copy** — write and read directly into the buffer via lambda callbacks
- **Variable-size messages** — not limited to fixed-size elements
- **Header-only** — single file, drop into any project

## Usage

```cpp
#include <spsc_ring/spsc_ring.h>

spsc_ring::SPSCRingBuffer<> ring(2 * 1024 * 1024);

struct Message { uint64_t ts; uint32_t id; };
Message msg{42, 1};

// Producer thread
ring.try_write(sizeof(msg), [&](std::span<std::byte> dst) {
    std::memcpy(dst.data(), &msg, sizeof(msg));
});

// Consumer thread
ring.try_read([](std::span<const std::byte> src) -> size_t {
    Message msg;
    std::memcpy(&msg, src.data(), sizeof(Message));
    // process msg...
    return sizeof(Message);
});
```

## Build

```cmake
add_subdirectory(spsc_ring)
target_link_libraries(your_target PRIVATE spsc_ring)
```

## License

MIT
