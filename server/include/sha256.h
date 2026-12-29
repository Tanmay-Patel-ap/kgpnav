#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace crypto_detail {

inline uint32_t rotr(uint32_t x, uint32_t n) {
    return (x >> n) | (x << (32 - n));
}

inline std::string bytes_to_hex(const uint8_t* data, size_t len) {
    static const char hex[] = "0123456789abcdef";
    std::string out(len * 2, '0');
    for (size_t i = 0; i < len; ++i) {
        out[i * 2] = hex[(data[i] >> 4) & 0x0F];
        out[i * 2 + 1] = hex[data[i] & 0x0F];
    }
    return out;
}

inline std::array<uint8_t, 32> sha256_raw(const uint8_t* data, size_t len) {
    static constexpr uint32_t K[64] = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
        0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
        0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
        0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
        0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
        0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
        0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
        0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
    };

    uint32_t h[8] = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
    };

    auto compress = [&](const uint8_t* block) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            w[i] = (uint32_t(block[i * 4]) << 24) |
                   (uint32_t(block[i * 4 + 1]) << 16) |
                   (uint32_t(block[i * 4 + 2]) << 8) |
                   uint32_t(block[i * 4 + 3]);
        }
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
        uint32_t e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t t1 = hh + S1 + ch + K[i] + w[i];
            uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + maj;
            hh = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
        h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    };

    size_t offset = 0;
    while (offset + 64 <= len) {
        compress(data + offset);
        offset += 64;
    }

    uint8_t tail[128] = {};
    size_t rem = len - offset;
    if (rem > 0) std::memcpy(tail, data + offset, rem);
    tail[rem] = 0x80;
    size_t pad_len = (rem < 56) ? 64 : 128;
    uint64_t bit_len = uint64_t(len) * 8ULL;
    for (int i = 0; i < 8; ++i) {
        tail[pad_len - 1 - i] = uint8_t((bit_len >> (i * 8)) & 0xFF);
    }
    compress(tail);
    if (pad_len == 128) compress(tail + 64);

    std::array<uint8_t, 32> digest{};
    for (int i = 0; i < 8; ++i) {
        digest[i * 4] = uint8_t((h[i] >> 24) & 0xFF);
        digest[i * 4 + 1] = uint8_t((h[i] >> 16) & 0xFF);
        digest[i * 4 + 2] = uint8_t((h[i] >> 8) & 0xFF);
        digest[i * 4 + 3] = uint8_t(h[i] & 0xFF);
    }
    return digest;
}

inline std::array<uint8_t, 32> hmac_sha256_raw(
    const uint8_t* key, size_t key_len,
    const uint8_t* msg, size_t msg_len)
{
    uint8_t k_block[64] = {};
    if (key_len > 64) {
        auto kh = sha256_raw(key, key_len);
        std::memcpy(k_block, kh.data(), 32);
    } else if (key_len > 0) {
        std::memcpy(k_block, key, key_len);
    }

    uint8_t stack_inner[128];
    std::vector<uint8_t> heap_inner;
    uint8_t* inner = stack_inner;
    if (64 + msg_len > sizeof(stack_inner)) {
        heap_inner.resize(64 + msg_len);
        inner = heap_inner.data();
    }
    uint8_t outer[64 + 32];
    for (int i = 0; i < 64; ++i) {
        inner[i] = uint8_t(k_block[i] ^ 0x36);
        outer[i] = uint8_t(k_block[i] ^ 0x5c);
    }
    if (msg_len > 0) std::memcpy(inner + 64, msg, msg_len);
    auto ih = sha256_raw(inner, 64 + msg_len);
    std::memcpy(outer + 64, ih.data(), 32);
    return sha256_raw(outer, sizeof(outer));
}

}

inline std::string sha256_hex(const std::string& input) {
    auto d = crypto_detail::sha256_raw(
        reinterpret_cast<const uint8_t*>(input.data()), input.size());
    return crypto_detail::bytes_to_hex(d.data(), d.size());
}

inline std::string pbkdf2_sha256_hex(
    const std::string& password,
    const std::string& salt,
    int iterations = 100000)
{
    if (iterations < 1) iterations = 1;
    std::vector<uint8_t> salt_block(salt.size() + 4);
    if (!salt.empty()) std::memcpy(salt_block.data(), salt.data(), salt.size());
    salt_block[salt.size() + 3] = 1;

    const auto* pwd = reinterpret_cast<const uint8_t*>(password.data());
    uint8_t k_block[64] = {};
    if (password.size() > 64) {
        auto kh = crypto_detail::sha256_raw(pwd, password.size());
        std::memcpy(k_block, kh.data(), 32);
    } else if (!password.empty()) {
        std::memcpy(k_block, pwd, password.size());
    }
    uint8_t inner[64 + 32];
    uint8_t outer[64 + 32];
    for (int i = 0; i < 64; ++i) {
        inner[i] = uint8_t(k_block[i] ^ 0x36);
        outer[i] = uint8_t(k_block[i] ^ 0x5c);
    }

    auto u = crypto_detail::hmac_sha256_raw(pwd, password.size(), salt_block.data(), salt_block.size());
    auto t = u;
    for (int i = 1; i < iterations; ++i) {
        std::memcpy(inner + 64, u.data(), 32);
        auto ih = crypto_detail::sha256_raw(inner, sizeof(inner));
        std::memcpy(outer + 64, ih.data(), 32);
        u = crypto_detail::sha256_raw(outer, sizeof(outer));
        for (size_t j = 0; j < 32; ++j) t[j] ^= u[j];
    }
    return crypto_detail::bytes_to_hex(t.data(), t.size());
}

inline bool constantTimeEqual(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    uint8_t diff = 0;
    for (size_t i = 0; i < a.size(); ++i) diff |= uint8_t(a[i] ^ b[i]);
    return diff == 0;
}

inline std::string legacy_rolling_hash_hex(const std::string& input) {
    uint64_t h = 0x6a09e667bb67ae85ULL;
    for (size_t i = 0; i < input.size(); ++i) h = h * 31 + uint8_t(input[i]);
    static const char hex[] = "0123456789abcdef";
    std::string out(64, '0');
    for (int i = 0; i < 16; ++i) {
        out[i * 4] = hex[(h >> 60) & 0xF];
        h <<= 4;
    }
    return out;
}
