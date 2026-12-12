#include "ct.hpp"

#include <windows.h>
#include <wincrypt.h>

namespace {

ct::BlindTrace g_trace = {};

bool random_u64(uint64_t& out) {
    HCRYPTPROV provider = 0;
    if (!CryptAcquireContextA(&provider, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) {
        return false;
    }
    uint8_t buf[8];
    const BOOL ok = CryptGenRandom(provider, sizeof(buf), buf);
    CryptReleaseContext(provider, 0);
    if (ok != TRUE) {
        return false;
    }
    out = 0;
    for (int i = 0; i < 8; ++i) {
        out = (out << 8) | buf[i];
    }
    if (out == 0) {
        out = 1;
    }
    return true;
}

}

namespace ct {

void reset_blind_trace() {
    g_trace = {};
}

const BlindTrace& last_blind_trace() { return g_trace; }

bool blind_scalar(const Curve& curve, const U256& d, U320& out, uint64_t* r_out) {
    uint64_t r = 0;
    if (!random_u64(r)) {
        return false;
    }
    u320::add_mul_u64(out, d, curve.order().modulus(), r);
    if (r_out != nullptr) {
        *r_out = r;
    }
    return true;
}

PointJac mul_blinded(const Curve& curve, const PointJac& p, const U320& k) {
    PointJac r = ec_infinity(curve);
    const int nbits = u320::bit_length(k);
    for (int i = nbits - 1; i >= 0; --i) {
        r = ec_double(curve, r);
        if (u320::bit(k, i)) {
            r = ec_add(curve, r, p);
        }
    }
    return r;
}

PointJac secure_mul(const Curve& curve, const PointJac& p, const U256& d) {
    U320 dp;
    uint64_t r = 0;
    if (!blind_scalar(curve, d, dp, &r)) {
        U320 plain;
        u320::from_u256(plain, d);
        return mul_blinded(curve, p, plain);
    }

    g_trace.d = d;
    g_trace.d_blind = dp;
    g_trace.r = r;
    g_trace.used = true;

    return mul_blinded(curve, p, dp);
}

}
