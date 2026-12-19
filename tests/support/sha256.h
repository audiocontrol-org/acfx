#pragma once

// sha256.h: SHA-256 of a byte string, as lowercase hex (host-side test code, not core code).
//
// Models: FIPS 180-4 §6.2 SHA-256 over a whole in-memory message (padding, the 64-round
//   compression, big-endian length), for checking the A-type encoder's generated stamps
//   (kCardValuesSha256, kGainLawFitSha256) against the vendored files' bytes.
// Omits: streaming input, other SHA-2 widths, any use in core code.
// Reference: FIPS PUB 180-4 (constants §4.2.2, initial hash §5.3.3, computation §6.2.2); its
//   known-answer vectors are checked in tests/core/a-type-encoder-parameters-test.cpp.

#include <array>
#include <cstdint>
#include <string>

namespace acfx::test_support {

namespace sha256_detail {

inline constexpr std::array<std::uint32_t, 64> kRoundConstants = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

inline constexpr std::uint32_t rotateRight(std::uint32_t x, int n) noexcept {
    return (x >> n) | (x << (32 - n));
}

inline void compress(std::array<std::uint32_t, 8>& h, const unsigned char* block) noexcept {
    std::array<std::uint32_t, 64> w{};
    for (int t = 0; t < 16; ++t) {
        w[t] = (std::uint32_t{block[4 * t]} << 24) | (std::uint32_t{block[4 * t + 1]} << 16) |
               (std::uint32_t{block[4 * t + 2]} << 8) | std::uint32_t{block[4 * t + 3]};
    }
    for (int t = 16; t < 64; ++t) {
        const std::uint32_t s0 = rotateRight(w[t - 15], 7) ^ rotateRight(w[t - 15], 18) ^ (w[t - 15] >> 3);
        const std::uint32_t s1 = rotateRight(w[t - 2], 17) ^ rotateRight(w[t - 2], 19) ^ (w[t - 2] >> 10);
        w[t] = w[t - 16] + s0 + w[t - 7] + s1;
    }
    std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int t = 0; t < 64; ++t) {
        const std::uint32_t bigS1 = rotateRight(e, 6) ^ rotateRight(e, 11) ^ rotateRight(e, 25);
        const std::uint32_t choose = (e & f) ^ (~e & g);
        const std::uint32_t t1 = hh + bigS1 + choose + kRoundConstants[t] + w[t];
        const std::uint32_t bigS0 = rotateRight(a, 2) ^ rotateRight(a, 13) ^ rotateRight(a, 22);
        const std::uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
        const std::uint32_t t2 = bigS0 + majority;
        hh = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d;
    h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
}

}  // namespace sha256_detail

// SHA-256 of `message`'s bytes, as 64 lowercase hex characters.
inline std::string sha256Hex(const std::string& message) {
    std::array<std::uint32_t, 8> h = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                                      0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
    const auto* bytes = reinterpret_cast<const unsigned char*>(message.data());
    const std::size_t length = message.size();
    std::size_t offset = 0;
    for (; offset + 64 <= length; offset += 64) {
        sha256_detail::compress(h, bytes + offset);
    }
    // Padding: the remaining bytes, 0x80, zeros, then the bit length as a 64-bit big-endian word.
    std::array<unsigned char, 128> tail{};
    const std::size_t remaining = length - offset;
    for (std::size_t i = 0; i < remaining; ++i) tail[i] = bytes[offset + i];
    tail[remaining] = 0x80;
    const std::size_t tailBlocks = remaining + 1 + 8 <= 64 ? 1 : 2;
    const std::uint64_t bitLength = static_cast<std::uint64_t>(length) * 8u;
    for (int i = 0; i < 8; ++i) {
        tail[tailBlocks * 64 - 1 - static_cast<std::size_t>(i)] =
            static_cast<unsigned char>(bitLength >> (8 * i));
    }
    for (std::size_t block = 0; block < tailBlocks; ++block) {
        sha256_detail::compress(h, tail.data() + 64 * block);
    }
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (const std::uint32_t word : h) {
        for (int shift = 28; shift >= 0; shift -= 4) {
            out.push_back(kHex[(word >> shift) & 0xfu]);
        }
    }
    return out;
}

}  // namespace acfx::test_support
