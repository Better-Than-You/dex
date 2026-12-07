// Lock-free SPSC ring buffer demo. Same idea as src/provider/SpscRingBuffer.hpp.
// Build: g++ -std=c++20 -O2 -pthread demo/ring_demo.cpp -o /tmp/ring_demo
#include <atomic>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <mutex>
#include <thread>
using namespace std::chrono_literals;

template <class T, std::size_t N>
class Ring {
    static_assert((N & (N - 1)) == 0, "N must be power of two");
public:
    // Only the PRODUCER thread calls push. It is the only writer of head_.
    bool push(const T& v) {
        auto h = head_.load(std::memory_order_relaxed);   // my own index
        auto t = tail_.load(std::memory_order_acquire);   // peek at consumer
        if (h - t == N) return false;                     // full: drop, never wait
        buf_[h & (N - 1)] = v;                            // 1) write the plate
        head_.store(h + 1, std::memory_order_release);    // 2) THEN publish it
        return true;
    }
    // Only the CONSUMER thread calls pop. It is the only writer of tail_.
    bool pop(T& out) {
        auto t = tail_.load(std::memory_order_relaxed);   // my own index
        auto h = head_.load(std::memory_order_acquire);   // peek at producer
        if (h == t) return false;                         // empty
        out = buf_[t & (N - 1)];                          // 1) take the plate
        tail_.store(t + 1, std::memory_order_release);    // 2) THEN free the slot
        return true;
    }
    std::size_t head() const { return head_.load(std::memory_order_acquire); }
    std::size_t tail() const { return tail_.load(std::memory_order_acquire); }
private:
    std::array<T, N> buf_{};
    std::atomic<std::size_t> head_{0};  // grows forever; slot = head & (N-1)
    std::atomic<std::size_t> tail_{0};
};

constexpr std::size_t N = 8;
Ring<int, N> ring;
std::mutex printMu;  // ONLY for tidy printing. The ring itself has no lock.

void draw(const char* who, const char* what) {
    std::lock_guard<std::mutex> g(printMu);
    auto h = ring.head(), t = ring.tail();
    std::printf("%-8s %-12s [", who, what);
    for (std::size_t i = 0; i < N; ++i) {
        bool used = false;
        for (std::size_t c = t; c < h; ++c) used |= ((c & (N - 1)) == i);
        std::printf("%s", used ? "#" : ".");
    }
    std::printf("]  head=%-3zu tail=%-3zu used=%zu\n", h, t, h - t);
}

int main() {
    std::printf("slots 0..7 -> [........]  # = full, . = empty\n");
    std::printf("producer is FAST (40 ms), consumer is SLOW (110 ms)\n\n");

    std::thread producer([] {
        for (int i = 1; i <= 24; ++i) {
            bool ok = ring.push(i);
            draw("MIC", ok ? "push" : "FULL-drop");
            std::this_thread::sleep_for(40ms);
        }
    });
    std::thread consumer([] {
        std::this_thread::sleep_for(100ms);
        int v, got = 0;
        while (got < 12) {
            if (ring.pop(v)) { ++got; draw("ASR", "pop"); }
            std::this_thread::sleep_for(110ms);
        }
    });
    producer.join();
    consumer.join();
}
