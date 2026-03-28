// SPSC queue benchmark: throughput & round-trip latency.
//
// Usage: spsc_bench cpu_producer cpu_consumer

#include <pthread.h>
#include <cmath>
#include <iostream>
#include <numeric>
#include <thread>

#include <spsc_ring/spsc_ring.h>
#include <boost/lockfree/spsc_queue.hpp>
#include "third_party/atomic_queue/atomic_queue.h"
#include "third_party/dro/spsc-queue.hpp"
#include "third_party/folly/ProducerConsumerQueue.h"
#include "third_party/moodycamel/readerwriterqueue.h"
#include "third_party/rigtorp/SPSCQueue.h"

struct Params {
    int cpus[2] = {};
    size_t capacity;
    size_t iterations;
    size_t runs;
};

static void set_thread_cpu(const int cpu) {
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(cpu, &set);
    if (pthread_setaffinity_np(pthread_self(), sizeof(set), &set) == -1) {
        perror("failed to set thread affinity");
        exit(1);
    }
}

template <typename T>
struct DroAdapter {
    static constexpr const char* name() { return "dro"; }
    dro::SPSCQueue<T> q;
    explicit DroAdapter(const size_t cap) : q(cap) {}
    void push(const T v) { q.emplace(v); }
    T pop() {
        T v;
        q.pop(v);
        return v;
    }
};

template <typename T>
struct RigtorpAdapter {
    static constexpr const char* name() { return "rigtorp"; }
    rigtorp::SPSCQueue<T> q;
    explicit RigtorpAdapter(const size_t cap) : q(cap) {}
    void push(const T v) { q.emplace(v); }
    T pop() {
        while (!q.front());
        const auto v = *q.front();
        q.pop();
        return v;
    }
};

template <typename T>
struct BoostAdapter {
    static constexpr const char* name() { return "boost"; }
    boost::lockfree::spsc_queue<T> q;
    explicit BoostAdapter(const size_t cap) : q(cap) {}
    void push(const T v) { while (!q.push(v)); }
    T pop() {
        T v;
        while (q.pop(&v, 1) != 1);
        return v;
    }
};

template <typename T>
struct FollyAdapter {
    static constexpr const char* name() { return "folly"; }
    folly::ProducerConsumerQueue<T> q;
    explicit FollyAdapter(const size_t cap) : q(cap) {}
    void push(const T v) { while (!q.write(v)); }
    T pop() {
        T v;
        while (!q.read(v));
        return v;
    }
};

template <typename T>
struct MoodycamelAdapter {
    static constexpr const char* name() { return "moodycamel"; }
    moodycamel::ReaderWriterQueue<T> q;
    explicit MoodycamelAdapter(const size_t cap) : q(cap) {}
    void push(const T v) { while (!q.try_enqueue(v)); }
    T pop() {
        T v;
        while (!q.try_dequeue(v));
        return v;
    }
};

template <typename T>
struct AtomicQueueAdapter {
    static constexpr const char* name() { return "atomic_queue"; }
    atomic_queue::AtomicQueueB2<T> q;
    explicit AtomicQueueAdapter(const size_t cap) : q(cap) {}
    void push(const T v) { q.push(v); }
    T pop() { return q.pop(); }
};

template <typename T>
struct SpscRingAdapter {
    static constexpr const char* name() { return "spsc_ring"; }
    spsc_ring::SPSCRingBuffer<> q;
    explicit SpscRingAdapter(const size_t cap) : q(cap * sizeof(T)) {}
    void push(const T v) {
        q.write(sizeof(T), [&](std::span<std::byte> b) { new (b.data()) T(v); });
    }
    T pop() {
        T v;
        q.read([&](std::span<const std::byte> b) {
            v = *reinterpret_cast<const T*>(b.data());
            return sizeof(T);
        });
        return v;
    }
};

struct Stats {
    size_t median, mean, min, max;
    double stddev_pct;
};

static Stats compute_stats(std::vector<size_t>& v) {
    std::sort(v.begin(), v.end());
    const auto n = v.size();
    const double mean = std::accumulate(v.begin(), v.end(), 0.0) / n;
    const auto sq_diff = [mean](const size_t x) {
        const double d = x - mean;
        return d * d;
    };
    const double var = std::transform_reduce(v.begin(), v.end(), 0.0, std::plus{}, sq_diff) / n;
    const double sd = std::sqrt(var);
    return {
        .median = v[n / 2],
        .mean = static_cast<size_t>(mean),
        .min = v.front(),
        .max = v.back(),
        .stddev_pct = mean > 0 ? sd / mean * 100.0 : 0.0,
    };
}

static void print_stats(
    const char* queue, const size_t msg_bytes, const char* metric, const Stats& s) {
    std::printf("%s|%zu|%s|%zu|%zu|%zu|%zu|%.1f\n", queue, msg_bytes, metric, s.median, s.mean,
        s.min, s.max, s.stddev_pct);
}

struct Throughput {
    static constexpr const char* metric = "throughput";

    template <typename Queue, typename Msg>
    static size_t run(const Params& p) {
        Queue q(p.capacity);
        std::atomic<bool> ready{false}, done{false};

        auto consumer = std::thread([&] {
            set_thread_cpu(p.cpus[0]);
            ready.store(true, std::memory_order_release);
            for (size_t i = 0; i < p.iterations; ++i)
                if (q.pop() != Msg(i)) throw std::runtime_error("invalid data");
            done.store(true, std::memory_order_release);
        });

        set_thread_cpu(p.cpus[1]);
        while (!ready.load(std::memory_order_acquire));

        const auto t0 = std::chrono::steady_clock::now();
        for (size_t i = 0; i < p.iterations; ++i) q.push(Msg(i));

        while (!done.load(std::memory_order_acquire));
        const auto t1 = std::chrono::steady_clock::now();
        consumer.join();

        return p.iterations * 1'000'000 /
               std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count();
    }
};

struct RoundTrip {
    static constexpr const char* metric = "rtt";

    template <typename Queue, typename Msg>
    static size_t run(const Params& p) {
        Queue q1(p.capacity), q2(p.capacity);
        std::atomic<bool> ready{false}, done{false};

        auto responder = std::thread([&] {
            set_thread_cpu(p.cpus[0]);
            ready.store(true, std::memory_order_release);
            for (size_t i = 0; i < p.iterations; ++i) q2.push(q1.pop());
            done.store(true, std::memory_order_release);
        });

        set_thread_cpu(p.cpus[1]);
        while (!ready.load(std::memory_order_acquire));

        const auto t0 = std::chrono::steady_clock::now();
        for (size_t i = 0; i < p.iterations; ++i) {
            q1.push(Msg(i));
            q2.pop();
        }

        while (!done.load(std::memory_order_acquire));
        const auto t1 = std::chrono::steady_clock::now();
        responder.join();

        return std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count() / p.iterations;
    }
};

template <typename Bench, typename Queue, typename T>
void run_bench(const Params& params) {
    std::vector<size_t> v(params.runs);
    for (auto& x : v) x = Bench::template run<Queue, T>(params);
    print_stats(Queue::name(), sizeof(T), Bench::metric, compute_stats(v));
}

template <typename Bench, typename T>
void bench(const Params& params) {
    run_bench<Bench, DroAdapter<T>, T>(params);
    run_bench<Bench, RigtorpAdapter<T>, T>(params);
    run_bench<Bench, BoostAdapter<T>, T>(params);
    run_bench<Bench, FollyAdapter<T>, T>(params);
    run_bench<Bench, MoodycamelAdapter<T>, T>(params);
    run_bench<Bench, AtomicQueueAdapter<T>, T>(params);
    run_bench<Bench, SpscRingAdapter<T>, T>(params);
}

int main(int argc, char* argv[]) {
    if (argc < 3) {
        return 1;
    }

    Params params = {};
    params.cpus[0] = std::stoi(argv[1]);
    params.cpus[1] = std::stoi(argv[2]);

    params.runs = 3;
    params.capacity = 65536;
    params.iterations = 10'000'000;
    bench<Throughput, uint32_t>(params);

    params.runs = 11;
    params.capacity = 64;
    params.iterations = 1'000'000;
    bench<RoundTrip, uint32_t>(params);

    return 0;
}
