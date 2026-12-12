#include "gf8.hpp"

Gf8::Gf8(uint16_t poly) : poly_(poly) {}

uint8_t Gf8::multiply(uint8_t a, uint8_t b) const {
    uint8_t result = 0;
    for (int i = 0; i < 8; ++i) {
        const uint8_t take = static_cast<uint8_t>(0u - (b & 1u));
        result = static_cast<uint8_t>(result ^ (a & take));
        const uint8_t hi = static_cast<uint8_t>(0u - (a >> 7));
        a = static_cast<uint8_t>((a << 1) ^ (hi & static_cast<uint8_t>(poly_)));
        b = static_cast<uint8_t>(b >> 1);
    }
    return result;
}

uint8_t Gf8::xtime(uint8_t a) const {
    const uint8_t mask = static_cast<uint8_t>(0u - (a >> 7));
    return static_cast<uint8_t>((a << 1) ^ (mask & static_cast<uint8_t>(poly_)));
}

uint8_t Gf8::inverse(uint8_t a) const {
    if (a == 0) {
        return 0;
    }
    uint8_t result = 1;
    uint8_t base = a;
    unsigned exp = 254;
    while (exp > 0) {
        if ((exp & 1u) != 0) {
            result = multiply(result, base);
        }
        base = multiply(base, base);
        exp >>= 1;
    }
    return result;
}

uint8_t Gf8::mask_byte(uint8_t seed) const {
    const uint8_t nonzero = static_cast<uint8_t>(seed | 1u);
    return multiply(nonzero, static_cast<uint8_t>(0x5A ^ seed));
}
