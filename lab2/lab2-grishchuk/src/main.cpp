#include "oaep.hpp"
#include "rsa_core.hpp"
#include "rsa_math.hpp"
#include "sha384.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

int g_failed = 0;

void check(const char* name, bool ok) {
    if (ok) {
        std::printf("  [OK] %s\n", name);
        return;
    }
    std::printf("  [FAIL] %s\n", name);
    ++g_failed;
}

bool is_hex(const uint8_t* data, std::size_t n, const char* hex) {
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    };
    for (std::size_t i = 0; i < n; ++i) {
        const int hi = nibble(hex[2 * i]);
        const int lo = nibble(hex[2 * i + 1]);
        if (hi < 0 || lo < 0 || data[i] != static_cast<uint8_t>((hi << 4) | lo)) {
            return false;
        }
    }
    return true;
}

void check_u64(const char* name, const Bn& value, uint64_t expected) {
    check(name, value.fits_u64() && !value.is_zero() == (expected != 0) && value.as_u64() == expected);
}

bool same_bytes(const uint8_t* data, std::size_t n, const char* text) {
    return n == std::strlen(text) && std::memcmp(data, text, n) == 0;
}

void reference_mod_exp(Bn& result, const Bn& base, const Bn& exponent, const Bn& modulus) {
    result.set_u64(1);
    Bn reduced;
    Bn::mod(reduced, base, modulus);
    for (int i = exponent.bit_length() - 1; i >= 0; --i) {
        Bn square;
        Bn::mul(square, result, result);
        Bn::mod(result, square, modulus);
        if (exponent.bit(i)) {
            Bn product;
            Bn::mul(product, result, reduced);
            Bn::mod(result, product, modulus);
        }
    }
}

void test_sha384() {
    std::printf("\n== SHA-384 ==\n");
    uint8_t out[48];
    Sha384::hash(nullptr, 0, out);
    check("пустая строка",
          is_hex(out, 48,
                 "38b060a751ac96384cd9327eb1b1e36a21fdb71114be07434c0cc7bf63f6e1da"
                 "274edebfe76f65fbd51ad2f14898b95b"));
    const uint8_t abc[] = {'a', 'b', 'c'};
    Sha384::hash(abc, 3, out);
    check("abc",
          is_hex(out, 48,
                 "cb00753f45a35e8bb5a03d699ac65007272c32ab0eded1631a8b605a43ff5bed"
                 "8086072ba1e7cc2358baeca134c825a7"));
}

void test_math() {
    std::printf("\n== Арифметика / лестница Монтгомери ==\n");
    Bn left;
    Bn right;
    Bn quotient;
    Bn remainder;
    left.set_u64(1000);
    right.set_u64(7);
    Bn::divmod(quotient, remainder, left, right);
    check_u64("1000 / 7", quotient, 142);
    check_u64("1000 % 7", remainder, 6);

    Bn base;
    Bn exponent;
    Bn modulus;
    Bn out;
    Bn reference;
    base.set_u64(2);
    exponent.set_u64(10);
    modulus.set_u64(1000);
    check("2^10 mod 1000", RsaMath::mod_exp(out, base, exponent, modulus));
    check_u64("2^10 mod 1000 = 24", out, 24);

    base.set_u64(42);
    exponent.set_u64(7);
    modulus.set_u64(187);
    check("42^7 mod 187 (лестница)", RsaMath::mod_exp(out, base, exponent, modulus));
    check_u64("42^7 mod 187 = 15", out, 15);
    reference_mod_exp(reference, base, exponent, modulus);
    check("лестница = бинарный modexp", out.cmp(reference) == 0);

    base.set_u64(2);
    exponent.set_u64(100);
    modulus.set_u64(1000003);
    RsaMath::mod_exp(out, base, exponent, modulus);
    reference_mod_exp(reference, base, exponent, modulus);
    check("2^100 mod 1000003 лестница vs binary", out.cmp(reference) == 0);

    base.set_u64(3);
    exponent.set_u64(0xABCDEF);
    modulus.set_u64(10007);
    RsaMath::mod_exp(out, base, exponent, modulus);
    reference_mod_exp(reference, base, exponent, modulus);
    check("лестница vs binary (длинный exp)", out.cmp(reference) == 0);

    Bn value;
    value.set_u64(7);
    modulus.set_u64(80);
    check("обратный к 7 по модулю 80", RsaMath::mod_inverse(out, value, modulus));
    check_u64("7^(-1) mod 80 = 23", out, 23);

    Bn gcd;
    Bn x;
    Bn y;
    Bn eighty;
    eighty.set_u64(80);
    check("расширенный Евклид", RsaMath::extended_gcd(gcd, x, y, value, eighty));
    check_u64("gcd(7, 80) = 1", gcd, 1);
}

void test_small_rsa() {
    std::printf("\n== RSA-CRT: p=11, q=17, e=7 ==\n");
    RsaKey key;
    key.p.set_u64(11);
    key.q.set_u64(17);
    key.e.set_u64(7);
    Bn one;
    one.set_u64(1);
    Bn p1;
    Bn q1;
    Bn::sub(p1, key.p, one);
    Bn::sub(q1, key.q, one);
    Bn gcd;
    Bn ignore_x;
    Bn ignore_y;
    RsaMath::extended_gcd(gcd, ignore_x, ignore_y, p1, q1);
    Bn quotient;
    Bn remainder;
    Bn::divmod(quotient, remainder, p1, gcd);
    Bn lambda;
    Bn::mul(lambda, quotient, q1);
    check("d = e^(-1) mod lambda", RsaMath::mod_inverse(key.d, key.e, lambda));
    Bn::mul(key.n, key.p, key.q);
    Bn::mod(key.dp, key.d, p1);
    Bn::mod(key.dq, key.d, q1);
    check("qinv", RsaMath::mod_inverse(key.qinv, key.q, key.p));
    check_u64("n = 187", key.n, 187);
    check_u64("d = 23", key.d, 23);
    check_u64("dp = 3", key.dp, 3);
    check_u64("dq = 7", key.dq, 7);
    check_u64("qinv = 2", key.qinv, 2);

    Bn message;
    Bn cipher;
    Bn back;
    message.set_u64(42);
    check("шифрование 42", RsaCore::encrypt(cipher, message, key.e, key.n));
    check_u64("c = 15", cipher, 15);
    check("расшифрование Гарнера", RsaCore::decrypt(back, cipher, key));
    check_u64("снова 42", back, 42);

    message.set_u64(22);
    check("шифрование 22", RsaCore::encrypt(cipher, message, key.e, key.n));
    check("22 восстановлено", RsaCore::decrypt(back, cipher, key) && back.as_u64() == 22);
}

void test_miller_rabin() {
    std::printf("\n== Миллер–Рабин без раннего выхода ==\n");
    const uint64_t primes[] = {97, 101, 103, 409, 1223};
    const uint64_t composites[] = {91, 341, 561, 1001, 2047};
    Bn bases[5];
    const uint64_t witnesses[] = {2, 3, 5, 7, 11};
    for (int i = 0; i < 5; ++i) {
        bases[i].set_u64(witnesses[i]);
    }
    for (uint64_t prime : primes) {
        Bn number;
        number.set_u64(prime);
        check("простое признано", RsaMath::miller_rabin(number, bases, 5));
    }
    for (uint64_t composite : composites) {
        Bn number;
        number.set_u64(composite);
        check("составное отвергнуто", !RsaMath::miller_rabin(number, bases, 5));
    }
    Bn pseudo;
    pseudo.set_u64(2047);
    Bn only_two;
    only_two.set_u64(2);
    check("2047 проходит одну базу 2", RsaMath::miller_rabin(pseudo, &only_two, 1));
    check("2047 не проходит базы 2 и 3", !RsaMath::miller_rabin(pseudo, bases, 2));
}

void test_oaep() {
    std::printf("\n== OAEP-SHA384, k=256, hLen=48, max=%d ==\n", Oaep::kMaxMessage);
    check("max message = 158", Oaep::kMaxMessage == 158);
    const uint8_t message[] = {'K', 'M', 'Z', 'I', '-', '2'};
    uint8_t seed[Oaep::kHashLen];
    for (int i = 0; i < Oaep::kHashLen; ++i) {
        seed[i] = static_cast<uint8_t>(i);
    }
    uint8_t em[Oaep::kModulusBytes];
    check("сборка с фиксированным seed",
          Oaep::encode_with_seed(message, sizeof(message), nullptr, 0, seed, em));
    static const char* kExpected =
        "00dedd492c9573ac4209df9a9295292cb7c97dece27ccb1deeb8a8d09a35bad8"
        "f51a13cc004b7e69f756dfb4a45070ec1ddceaa6679b53657bfeb1e6b566c2d1"
        "ee329a9d6759479dfb6fb9f7cbbab7b36700b2e60318b419e614ac719423b5f1"
        "42352c482da40aad3b37f333c7afa81a92b7b54551f3009efa4bdb8937492c5a"
        "fca1b141c99159b4f0f819977a4e10eb5161edd4b1734717de4106f9c184a17a"
        "9b5ee61a4399dd755f322f5d707a581cc1403b4114304b97f6f794cacaa4cfcc"
        "f9df0c77bd0d8cfc9894985e611a69e354bff1cbb96f831cd965268fd13094a2"
        "42c8c5ff2e58ae79769f042597f8060c14ba3b80cb10e35ab176e1ceb02052ca";
    check("контрольный блок EM", is_hex(em, sizeof(em), kExpected));

    uint8_t back[Oaep::kMaxMessage];
    std::size_t back_len = 99;
    check("разбор", Oaep::decode(em, nullptr, 0, back, back_len));
    check("сообщение KMZI-2", back_len == sizeof(message) && std::memcmp(back, message, sizeof(message)) == 0);

    uint8_t bad[Oaep::kModulusBytes];
    std::memcpy(bad, em, sizeof(em));
    bad[0] ^= 0x01;
    check("битый первый байт отвергнут", !Oaep::decode(bad, nullptr, 0, back, back_len) && back_len == 0);
    std::memcpy(bad, em, sizeof(em));
    bad[40] ^= 0x5A;
    check("битый блок данных отвергнут", !Oaep::decode(bad, nullptr, 0, back, back_len));

    check("пустое сообщение", Oaep::encode_with_seed(nullptr, 0, nullptr, 0, seed, em));
    check("пустое разбирается", Oaep::decode(em, nullptr, 0, back, back_len) && back_len == 0);

    uint8_t full[Oaep::kMaxMessage];
    std::memset(full, 0xA5, sizeof(full));
    check("максимальная длина", Oaep::encode_with_seed(full, sizeof(full), nullptr, 0, seed, em));
    check("максимальная длина разбирается",
          Oaep::decode(em, nullptr, 0, back, back_len) && back_len == sizeof(full) &&
              std::memcmp(back, full, sizeof(full)) == 0);
    check("слишком длинное отвергнуто", !Oaep::encode_with_seed(full, sizeof(full) + 1, nullptr, 0, seed, em));

    const uint8_t label[] = {'l', 'a', 'b'};
    check("с меткой", Oaep::encode_with_seed(message, sizeof(message), label, sizeof(label), seed, em));
    check("верная метка", Oaep::decode(em, label, sizeof(label), back, back_len) && same_bytes(back, back_len, "KMZI-2"));
    check("чужая метка", !Oaep::decode(em, nullptr, 0, back, back_len));
}

void test_key() {
    std::printf("\n== Ключ RSA-%d ==\n", RsaMath::kModulusBits);
    RsaKey key;
    check("генерация", RsaMath::generate_key(key));
    check("длина модуля 2048 бит", key.n.bit_length() == RsaMath::kModulusBits);
    Bn product;
    Bn::mul(product, key.p, key.q);
    check("n = p * q", product.cmp(key.n) == 0);
    check("p и q по 1024 бит", key.p.bit_length() == RsaMath::kPrimeBits &&
                                   key.q.bit_length() == RsaMath::kPrimeBits);

    const uint8_t message[] = {'l', 'a', 'b', '2'};
    uint8_t em[Oaep::kModulusBytes];
    uint8_t seed[Oaep::kHashLen] = {};
    seed[0] = 1;
    check("OAEP", Oaep::encode_with_seed(message, sizeof(message), nullptr, 0, seed, em));
    Bn encoded;
    encoded.set_bytes_be(em, Oaep::kModulusBytes);
    Bn cipher;
    check("RSA-шифрование", RsaCore::encrypt(cipher, encoded, key.e, key.n));
    Bn decoded;
    check("RSA-CRT", RsaCore::decrypt(decoded, cipher, key));
    uint8_t raw[Oaep::kModulusBytes];
    decoded.to_bytes_be(raw, Oaep::kModulusBytes);
    uint8_t back[Oaep::kMaxMessage];
    std::size_t back_len = 0;
    check("сообщение восстановлено",
          Oaep::decode(raw, nullptr, 0, back, back_len) && same_bytes(back, back_len, "lab2"));
}

}

int main() {
    std::printf("ЛР2, вариант 2: RSA-2048, OAEP-SHA384, лестница Монтгомери, CRT Гарнера\n");
    test_sha384();
    test_math();
    test_small_rsa();
    test_miller_rabin();
    test_oaep();
    test_key();
    std::printf("\n%s, ошибок: %d\n", g_failed == 0 ? "проверки пройдены" : "есть ошибки", g_failed);
    return g_failed == 0 ? 0 : 1;
}
