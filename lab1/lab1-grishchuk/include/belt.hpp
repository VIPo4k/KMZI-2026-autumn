#pragma once

#include <cstdint>

class Belt {
public:
    static constexpr int kBlock = 16;
    static constexpr int kKey = 32;
    static constexpr int kRounds = 8;

    explicit Belt(const uint8_t key[kKey]);

    void encrypt_block(const uint8_t in[kBlock], uint8_t out[kBlock]) const;
    void decrypt_block(const uint8_t in[kBlock], uint8_t out[kBlock]) const;

private:
    uint32_t key_[8]{};

    static uint32_t load_le(const uint8_t* p);
    static void store_le(uint8_t* p, uint32_t w);
};
