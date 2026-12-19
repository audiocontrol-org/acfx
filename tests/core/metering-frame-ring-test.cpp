// SPDX-License-Identifier: MIT
// Lock-free single-producer frame ring for meter frames.

#include <doctest/doctest.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <thread>
#include <vector>

#include "primitives/metering/frame-ring.h"

namespace {
struct TestFrame {
    std::uint64_t seq;
};
}  // namespace

TEST_CASE("frame ring: frames come out in order") {
    acfx::FrameRing<TestFrame, 8> ring;
    for (std::uint64_t i = 1; i <= 3; ++i) CHECK(ring.push(TestFrame{i}));
    std::vector<std::uint64_t> got;
    const std::size_t n = ring.drain([&](const TestFrame& f) { got.push_back(f.seq); });
    CHECK(n == 3);
    REQUIRE(got.size() == 3);
    CHECK(got[0] == 1);
    CHECK(got[1] == 2);
    CHECK(got[2] == 3);
    CHECK(ring.dropped() == 0);
}

TEST_CASE("frame ring: a full ring drops and counts") {
    constexpr std::size_t kCap = 8;
    acfx::FrameRing<TestFrame, kCap> ring;
    for (std::uint64_t i = 0; i < kCap + 5; ++i) ring.push(TestFrame{i});
    std::vector<std::uint64_t> got;
    const std::size_t n = ring.drain([&](const TestFrame& f) { got.push_back(f.seq); });
    CHECK(n == kCap);
    CHECK(ring.dropped() == 5);
    REQUIRE(got.size() == kCap);
    for (std::uint64_t i = 0; i < kCap; ++i) CHECK(got[i] == i);
}

TEST_CASE("frame ring: drain on empty returns 0") {
    acfx::FrameRing<TestFrame, 8> ring;
    CHECK(ring.drain([](const TestFrame&) {}) == 0);
}

TEST_CASE("frame ring: a writer and a reader on two threads lose nothing below capacity") {
    constexpr std::uint64_t kTotal = 100000;
    acfx::FrameRing<TestFrame, 1024> ring;
    std::atomic<bool> done{false};
    std::uint64_t drained = 0;
    bool increasing = true;
    std::uint64_t last = 0;
    bool first = true;

    auto consume = [&](const TestFrame& f) {
        if (!first && f.seq <= last) increasing = false;
        first = false;
        last = f.seq;
        ++drained;
    };

    std::thread reader([&] {
        while (!done.load(std::memory_order_acquire)) ring.drain(consume);
        ring.drain(consume);
    });
    for (std::uint64_t i = 0; i < kTotal; ++i) ring.push(TestFrame{i});
    done.store(true, std::memory_order_release);
    reader.join();

    CHECK(increasing);
    CHECK(drained + ring.dropped() == kTotal);
}
