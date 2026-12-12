#pragma once

#include "ec.hpp"

// Модуль 3. Scalar Blinding: d' = d + r·q перед скалярным умножением.
namespace ct {

struct BlindTrace {
    U256 d;
    U320 d_blind;
    uint64_t r;
    bool used;
};

void reset_blind_trace();
const BlindTrace& last_blind_trace();

// Ослепление скаляра: d' = d + r·q (r — 64-битный ненулевой).
bool blind_scalar(const Curve& curve, const U256& d, U320& out, uint64_t* r_out = nullptr);

// Double-and-Add по ослеплённому скаляру (утекает только d', не d).
PointJac mul_blinded(const Curve& curve, const PointJac& p, const U320& k);

// Обёртка: ослепить d и умножить. Фиксирует BlindTrace для демо.
PointJac secure_mul(const Curve& curve, const PointJac& p, const U256& d);

}
