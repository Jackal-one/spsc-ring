# spsc_queue

A high-performance, lock-free SPSC byte queue for C++20. Header-only, zero dependencies.

- **Zero-copy** — write and read directly into the buffer via lambda callbacks
- **Variable-size messages** — not limited to fixed-size elements
- **Header-only** — single file, drop into any project

## Usage

```cpp
#include <mgc/spsc_queue.h>

mgc::SPSCQueue<> q(1 * 1024 * 1024);

// Producer thread
q.write(4 + payload_len, [&](std::span<std::byte> dst) {
    std::memcpy(dst.data(), &payload_len, 4);
    std::memcpy(dst.data() + 4, payload_ptr, payload_len);
});

// Consumer thread
q.read([](std::span<const std::byte> src) -> size_t {
    uint32_t len;
    std::memcpy(&len, src.data(), 4);
    process(src.data() + 4, len);
    return 4 + len;
});
```

## Build

```cmake
add_subdirectory(spsc_queue)
target_link_libraries(your_target PRIVATE spsc_queue)
```

## License

MIT
