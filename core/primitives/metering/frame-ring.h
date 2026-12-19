// SPDX-License-Identifier: MIT
#pragma once

// Lock-free single-producer / single-consumer ring of small trivially-copyable
// frames (one meter frame per audio block). The audio thread calls push() only;
// the reader thread calls drain() only. push() never blocks or allocates: when
// the ring is full the frame is dropped and counted. Portable core: stdlib only.

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace acfx {

template <typename Frame, std::size_t Capacity>
class FrameRing {
public:
    static_assert(std::is_trivially_copyable_v<Frame>,
                  "FrameRing frames must be trivially copyable");
    static_assert(Capacity > 0 && (Capacity & (Capacity - 1)) == 0,
                  "FrameRing capacity must be a power of two");
    static_assert(std::atomic<std::size_t>::is_always_lock_free,
                  "FrameRing requires lock-free atomics on the audio path");

    // Audio thread. Returns false (and counts a drop) when the ring is full.
    bool push(const Frame& f) noexcept {
        const std::size_t w = write_.load(std::memory_order_relaxed);
        const std::size_t r = read_.load(std::memory_order_acquire);
        if (w - r >= Capacity) {
            dropped_.fetch_add(1, std::memory_order_relaxed);
            return false;
        }
        buffer_[w & (Capacity - 1)] = f;
        write_.store(w + 1, std::memory_order_release);
        return true;
    }

    // Reader thread. Calls fn(const Frame&) oldest first; returns the count.
    template <typename Fn>
    std::size_t drain(Fn&& fn) noexcept {
        std::size_t r = read_.load(std::memory_order_relaxed);
        const std::size_t w = write_.load(std::memory_order_acquire);
        const std::size_t count = w - r;
        for (; r != w; ++r) fn(buffer_[r & (Capacity - 1)]);
        read_.store(w, std::memory_order_release);
        return count;
    }

    std::uint64_t dropped() const noexcept {
        return dropped_.load(std::memory_order_relaxed);
    }

private:
    std::array<Frame, Capacity> buffer_{};
    std::atomic<std::size_t> write_{0};
    std::atomic<std::size_t> read_{0};
    std::atomic<std::uint64_t> dropped_{0};
};

}  // namespace acfx
