#include "ct.hpp"
#include "gost3410.hpp"
#include "sha256.hpp"

#include <cstdio>
#include <cstring>
#include <string>

namespace {

int g_failed = 0;

std::string hash_hex(const uint8_t* data, std::size_t len) {
    uint8_t digest[Sha256::kDigestLen];
    Sha256::hash(data, len, digest);
    static const char* kDigits = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (uint8_t b : digest) {
        out.push_back(kDigits[b >> 4]);
        out.push_back(kDigits[b & 0x0F]);
    }
    return out;
}

std::string u320_hex(const U320& v) {
    static const char* kDigits = "0123456789abcdef";
    std::string out(80, '0');
    for (int limb = 4; limb >= 0; --limb) {
        uint64_t x = v.w[limb];
        for (int i = 15; i >= 0; --i) {
            out[static_cast<std::size_t>((4 - limb) * 16 + i)] = kDigits[x & 0xF];
            x >>= 4;
        }
    }
    return out;
}

void expect_true(const char* name, bool ok) {
    if (ok) {
        std::printf("  [OK]   %s\n", name);
    } else {
        std::printf("  [FAIL] %s\n", name);
        ++g_failed;
    }
}

void expect_hex(const char* name, const U256& got, const char* want) {
    const std::string g = u256::to_hex(got);
    if (g == want) {
        std::printf("  [OK]   %s\n", name);
    } else {
        std::printf("  [FAIL] %s\n         got  %s\n         want %s\n", name, g.c_str(), want);
        ++g_failed;
    }
}

void print_point(const char* label, const PointAff& p) {
    if (p.infinity) {
        std::printf("%s\n  infinity\n", label);
        return;
    }
    std::printf("%s\n  %s\n  %s\n", label, u256::to_hex(p.x).c_str(), u256::to_hex(p.y).c_str());
}

int run_demo() {
    std::printf("Лабораторная работа 3, вариант 2\n");
    std::printf("ГОСТ Р 34.10-2012, paramSetA, проективные Якоби, Scalar Blinding\n");
    std::printf("Хэш для демо: SHA-256(M) mod q (вместо Стрибога)\n");

    const Curve& curve = Curve::gost256a();
    const Mod& fp = curve.field();
    const Mod& fn = curve.order();

    std::printf("\n== SHA-256 и арифметика GF(p) ==\n");
    const uint8_t abc[] = {'a', 'b', 'c'};
    expect_true("SHA-256(abc)",
                hash_hex(abc, 3) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    expect_hex("2 + 3 = 5", fp.from_mont(fp.add(fp.from_small(2), fp.from_small(3))),
               "0000000000000000000000000000000000000000000000000000000000000005");
    expect_hex("7 * 8 = 56", fp.from_mont(fp.mul(fp.from_small(7), fp.from_small(8))),
               "0000000000000000000000000000000000000000000000000000000000000038");
    expect_hex("7 * 7^-1 = 1", fp.from_mont(fp.mul(fp.from_small(7), fp.inv(fp.from_small(7)))),
               "0000000000000000000000000000000000000000000000000000000000000001");

    std::printf("\n== Кривая paramSetA и скалярное умножение ==\n");
    const PointAff g = ec_to_affine(curve, curve.generator());
    expect_true("G лежит на кривой", curve.on_curve(g));
    expect_hex("G.x", g.x, "0000000000000000000000000000000000000000000000000000000000000001");
    expect_hex("G.y", g.y, "8d91e471e0989cda27df505a453f2b7635294f2ddf23e3b122acc99c9e9f1e14");

    U256 one;
    U256 two;
    u256::set_word(one, 1);
    u256::set_word(two, 2);
    const PointAff one_g = ec_to_affine(curve, ct::secure_mul(curve, curve.generator(), one));
    expect_true("1·G = G", ec_equal_affine(one_g, g));

    const PointAff two_g = ec_to_affine(curve, ct::secure_mul(curve, curve.generator(), two));
    expect_true("2G на кривой", curve.on_curve(two_g));
    expect_true("q · G = O",
                ec_to_affine(curve, ct::secure_mul(curve, curve.generator(), fn.modulus())).infinity);

    bool multiples_ok = true;
    PointJac acc = ec_infinity(curve);
    for (uint64_t k = 1; k <= 8; ++k) {
        U256 s;
        u256::set_word(s, k);
        acc = ec_add(curve, acc, curve.generator());
        multiples_ok =
            multiples_ok &&
            ec_equal_affine(ec_to_affine(curve, acc),
                            ec_to_affine(curve, ct::secure_mul(curve, curve.generator(), s)));
    }
    expect_true("1G..8G совпадают с последовательным сложением", multiples_ok);

    std::printf("\n== ECDH ==\n");
    U256 d1;
    U256 d2;
    u256::set_word(d1, 1);
    u256::set_word(d2, 2);
    PointAff q1;
    PointAff q2;
    U256 s1;
    U256 s2;
    const bool fixed_ecdh = Gost3410::public_key(curve, d1, q1) && Gost3410::public_key(curve, d2, q2) &&
                            Gost3410::ecdh_shared(curve, d1, q2, s1) &&
                            Gost3410::ecdh_shared(curve, d2, q1, s2);
    expect_true("dA=1, dB=2, общий секрет",
                fixed_ecdh && u256::compare(s1, s2) == 0 && u256::compare(s1, two_g.x) == 0);

    EcKeyPair alice;
    EcKeyPair bob;
    const bool keygen = Gost3410::generate_key(curve, alice) && Gost3410::generate_key(curve, bob);
    const bool both = keygen && Gost3410::ecdh_shared(curve, alice.d, bob.q, s1) &&
                      Gost3410::ecdh_shared(curve, bob.d, alice.q, s2);
    expect_true("случайные ключи, общий секрет совпал", both && u256::compare(s1, s2) == 0);
    print_point("Алиса, открытый ключ:", alice.q);
    print_point("Боб, открытый ключ:", bob.q);
    std::printf("Общий секрет (x):\n  %s\n", u256::to_hex(s1).c_str());

    std::printf("\n== ГОСТ Р 34.10-2012 ==\n");
    const char* msg = "KMZI-2026 lab3 variant 2";
    uint8_t hash[32];
    Sha256::hash(reinterpret_cast<const uint8_t*>(msg), std::strlen(msg), hash);
    std::printf("SHA-256(M):\n  ");
    for (uint8_t b : hash) {
        std::printf("%02x", b);
    }
    std::printf("\n");

    ct::reset_blind_trace();
    U256 r;
    U256 s;
    const bool signed_ok = Gost3410::sign(curve, alice.d, hash, r, s);
    expect_true("подпись сформирована", signed_ok);
    expect_true("подпись верна", signed_ok && Gost3410::verify(curve, alice.q, hash, r, s));

    const ct::BlindTrace& tr = ct::last_blind_trace();
    expect_true("Scalar Blinding использован в sign path", tr.used && tr.r != 0);
    if (tr.used) {
        std::printf("  blind: k' = k + r·q, r=%llu\n", static_cast<unsigned long long>(tr.r));
        std::printf("  k  = %s\n", u256::to_hex(tr.d).c_str());
        std::printf("  k' = %s\n", u320_hex(tr.d_blind).c_str());
        U320 plain;
        u320::from_u256(plain, tr.d);
        bool different = false;
        for (int i = 0; i < 5; ++i) {
            different = different || (plain.w[i] != tr.d_blind.w[i]);
        }
        expect_true("ослеплённый скаляр отличается от k", different);
    }

    U256 bad_s = s;
    bad_s.w[0] ^= 0xFF;
    expect_true("искажённый s отвергнут", signed_ok && !Gost3410::verify(curve, alice.q, hash, r, bad_s));
    uint8_t bad_hash[32];
    std::memcpy(bad_hash, hash, sizeof(hash));
    bad_hash[0] ^= 1;
    expect_true("искажённый хэш отвергнут",
                signed_ok && !Gost3410::verify(curve, alice.q, bad_hash, r, s));
    std::printf("r:\n  %s\ns:\n  %s\n", u256::to_hex(r).c_str(), u256::to_hex(s).c_str());

    U256 fixed_k;
    U256 fixed_r;
    U256 fixed_s;
    u256::set_word(fixed_k, 2);
    const bool fixed_sign = Gost3410::sign_with_k(curve, d1, hash, fixed_k, fixed_r, fixed_s);
    expect_true("фиксированная подпись (d=1,k=2) верна",
                fixed_sign && Gost3410::verify(curve, q1, hash, fixed_r, fixed_s));
    expect_true("r = x(2G) mod q", fixed_sign && u256::compare(fixed_r, fn.reduce(two_g.x)) == 0);

    std::printf("\n%s, провалов: %d\n", g_failed == 0 ? "Все проверки пройдены" : "Есть ошибки", g_failed);
    return g_failed == 0 ? 0 : 1;
}

}

int main() { return run_demo(); }
