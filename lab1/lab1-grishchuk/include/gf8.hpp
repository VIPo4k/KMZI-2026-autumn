#pragma once

#include <cstdint>

class Gf8 {
public:
    static constexpr uint16_t kPoly = 0x14D;

    explicit Gf8(uint16_t poly = kPoly);

    uint16_t polynomial() const { return poly_; }

    static uint8_t add(uint8_t a, uint8_t b) { return static_cast<uint8_t>(a ^ b); }

    uint8_t multiply(uint8_t a, uint8_t b) const;
    uint8_t inverse(uint8_t a) const;
    uint8_t xtime(uint8_t a) const;

    // Булева маска для CT XOR: m в GF(2^8) через умножение на случайный ненулевой элемент.
    uint8_t mask_byte(uint8_t seed) const;

private:
    uint16_t poly_;
};
