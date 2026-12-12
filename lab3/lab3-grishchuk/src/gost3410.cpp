#include "gost3410.hpp"

#include "ct.hpp"

#include <windows.h>
#include <wincrypt.h>

namespace {

bool scalar_valid(const Mod& fn, const U256& d) {
    return !u256::is_zero(d) && u256::compare(d, fn.modulus()) < 0;
}

}

U256 Gost3410::hash_scalar(const Mod& fn, const uint8_t hash[32]) {
    U256 h;
    u256::from_bytes(h, hash, 32);
    h = fn.reduce(h);
    if (u256::is_zero(h)) {
        u256::set_word(h, 1);
    }
    return h;
}

bool Gost3410::random_scalar(const Mod& fn, U256& out) {
    HCRYPTPROV provider = 0;
    if (!CryptAcquireContextA(&provider, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) {
        return false;
    }
    uint8_t buf[32];
    bool found = false;
    for (int attempt = 0; attempt < 128 && !found; ++attempt) {
        if (CryptGenRandom(provider, sizeof(buf), buf) != TRUE) {
            break;
        }
        U256 v;
        u256::from_bytes(v, buf, sizeof(buf));
        if (scalar_valid(fn, v)) {
            out = v;
            found = true;
        }
    }
    CryptReleaseContext(provider, 0);
    return found;
}

bool Gost3410::public_key(const Curve& curve, const U256& d, PointAff& q) {
    if (!scalar_valid(curve.order(), d)) {
        return false;
    }
    const PointJac p = ct::secure_mul(curve, curve.generator(), d);
    q = ec_to_affine(curve, p);
    return !q.infinity && curve.on_curve(q);
}

bool Gost3410::generate_key(const Curve& curve, EcKeyPair& key) {
    if (!random_scalar(curve.order(), key.d)) {
        return false;
    }
    return public_key(curve, key.d, key.q);
}

bool Gost3410::ecdh_shared(const Curve& curve, const U256& d, const PointAff& peer, U256& shared_x) {
    if (!scalar_valid(curve.order(), d) || peer.infinity || !curve.on_curve(peer)) {
        return false;
    }
    const PointJac p = ec_from_affine(curve, peer.x, peer.y);
    const PointAff shared = ec_to_affine(curve, ct::secure_mul(curve, p, d));
    if (shared.infinity) {
        return false;
    }
    shared_x = shared.x;
    return true;
}

bool Gost3410::sign_with_k(const Curve& curve, const U256& d, const uint8_t hash[32], const U256& k,
                           U256& r, U256& s) {
    const Mod& fn = curve.order();
    if (!scalar_valid(fn, d) || !scalar_valid(fn, k)) {
        return false;
    }

    // C = k·G через Scalar Blinding (k' = k + ρ·q).
    const PointAff c = ec_to_affine(curve, ct::secure_mul(curve, curve.generator(), k));
    if (c.infinity) {
        return false;
    }
    r = fn.reduce(c.x);
    if (u256::is_zero(r)) {
        return false;
    }

    const U256 e = hash_scalar(fn, hash);
    // ГОСТ Р 34.10-2012 (theory): s = (r·d + k·e) mod q.
    const U256 rm = fn.to_mont(r);
    const U256 dm = fn.to_mont(d);
    const U256 km = fn.to_mont(k);
    const U256 em = fn.to_mont(e);
    s = fn.from_mont(fn.add(fn.mul(rm, dm), fn.mul(km, em)));
    return !u256::is_zero(s);
}

bool Gost3410::sign(const Curve& curve, const U256& d, const uint8_t hash[32], U256& r, U256& s) {
    for (int attempt = 0; attempt < 64; ++attempt) {
        U256 k;
        if (!random_scalar(curve.order(), k)) {
            return false;
        }
        if (sign_with_k(curve, d, hash, k, r, s)) {
            return true;
        }
    }
    return false;
}

bool Gost3410::verify(const Curve& curve, const PointAff& q, const uint8_t hash[32], const U256& r,
                      const U256& s) {
    const Mod& fn = curve.order();
    if (!scalar_valid(fn, r) || !scalar_valid(fn, s) || q.infinity || !curve.on_curve(q)) {
        return false;
    }

    const U256 e = hash_scalar(fn, hash);
    // v = e^{-1}; z1 = s·v; z2 = −r·v; C = z1·G + z2·Q.
    const U256 v = fn.from_mont(fn.inv(fn.to_mont(e)));
    const U256 z1 = fn.from_mont(fn.mul(fn.to_mont(s), fn.to_mont(v)));
    const U256 neg_r = fn.from_mont(fn.sub(fn.zero(), fn.to_mont(r)));
    const U256 z2 = fn.from_mont(fn.mul(fn.to_mont(neg_r), fn.to_mont(v)));

    const PointJac p1 = ct::secure_mul(curve, curve.generator(), z1);
    const PointJac p2 = ct::secure_mul(curve, ec_from_affine(curve, q.x, q.y), z2);
    const PointAff c = ec_to_affine(curve, ec_add(curve, p1, p2));
    if (c.infinity) {
        return false;
    }
    return u256::compare(fn.reduce(c.x), r) == 0;
}
