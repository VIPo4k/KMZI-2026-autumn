#pragma once

#include <cstddef>
#include <cstdint>

// SHA-384 (FIPS 180-4). Hash и основа MGF1 в OAEP.
// Состояние и блок фиксированы: 64 + 128 байт, без аллокаций в куче.
class Sha384 {
public:
    static constexpr int kDigestLen = 48;

    Sha384();

    void update(const uint8_t* data, std::size_t len);
    void final(uint8_t out[kDigestLen]);

    static void hash(const uint8_t* data, std::size_t len, uint8_t out[kDigestLen]);

private:
    uint64_t h_[8];
    uint8_t block_[128];
    std::size_t block_len_;
    uint64_t total_len_;

    void compress(const uint8_t block[128]);
};
