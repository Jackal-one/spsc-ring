# spsc_byte_queue

A high-performance, lock-free SPSC byte queue for C++14. Header-only, zero dependencies.

- **Zero-copy** — write and read directly into the buffer via lambda callbacks
- **Variable-size messages** — not limited to fixed-size elements
- **Header-only** — single file, drop into any project

## Usage

```cpp
#include <mgc/spsc_byte_queue.h>

mgc::SPSCByteQueue<> q(1 * 1024 * 1024);

// Producer thread
q.write(4 + payload_len, [&](uint8_t* dst, size_t) {
    std::memcpy(dst, &payload_len, 4);
    std::memcpy(dst + 4, payload_ptr, payload_len);
});

// Consumer thread
q.read([](const uint8_t* src, size_t available) -> size_t {
    uint32_t len;
    std::memcpy(&len, src, 4);
    process(src + 4, len);
    return 4 + len;
});
```

## API

- `SPSCByteQueue<Allocator>(size_t min_capacity)`

  Construct a queue with at least `min_capacity` bytes. Actual capacity is rounded up to the next power of two.

- `bool try_write(size_t write_size, WriteFn fn)`

  Try to write `write_size` bytes. Calls `fn(uint8_t* dst, size_t len)` on success. Returns `false` if not enough space.

- `bool try_read(ReadFn fn)`

  Try to read. Calls `fn(const uint8_t* src, size_t available)` on success. `fn` must return the number of bytes consumed. Returns `false` if empty.

- `void write(size_t write_size, WriteFn fn)`

  Write `write_size` bytes. Blocks until space is available, then calls `fn(uint8_t* dst, size_t len)`. Requires `write_size <= capacity()`.

- `void read(ReadFn fn)`

  Read. Blocks until data is available, then calls `fn(const uint8_t* src, size_t available)`. `fn` must return the number of bytes consumed.

- `size_t size()`

  Returns the number of bytes in the queue. Approximate value under concurrent access.

- `bool empty()`

  Returns `true` if the queue is empty. Approximate value under concurrent access.

- `size_t capacity()`

  Returns the actual capacity in bytes.

## Build

```cmake
add_subdirectory(spsc_byte_queue)
target_link_libraries(your_target PRIVATE spsc_byte_queue)
```

## License

MIT
