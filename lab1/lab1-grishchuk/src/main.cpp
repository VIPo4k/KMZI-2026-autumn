#include "belt.hpp"
#include "gcm.hpp"
#include "gf8.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

int g_failed = 0;

void print_hex(const uint8_t* data, std::size_t n) {
    for (std::size_t i = 0; i < n; ++i) {
        std::printf("%02x", static_cast<unsigned>(data[i]));
    }
}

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
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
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

void check_hex(const char* name, const uint8_t* data, std::size_t n, const char* want) {
    if (is_hex(data, n, want)) {
        std::printf("  [OK] %s\n", name);
        return;
    }
    std::printf("  [FAIL] %s\n    got  ", name);
    print_hex(data, n);
    std::printf("\n    want %s\n", want);
    ++g_failed;
}

void from_hex(uint8_t* out, const char* hex, std::size_t n) {
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return 0;
    };
    for (std::size_t i = 0; i < n; ++i) {
        out[i] = static_cast<uint8_t>((nibble(hex[2 * i]) << 4) | nibble(hex[2 * i + 1]));
    }
}

uint8_t schoolbook(uint8_t a, uint8_t b, uint16_t poly) {
    uint8_t result = 0;
    const uint8_t modulus = static_cast<uint8_t>(poly);
    for (int i = 0; i < 8; ++i) {
        if ((b & 1u) != 0) {
            result ^= a;
        }
        const bool high = (a & 0x80u) != 0;
        a = static_cast<uint8_t>(a << 1);
        if (high) {
            a ^= modulus;
        }
        b = static_cast<uint8_t>(b >> 1);
    }
    return result;
}

void test_field() {
    std::printf("\n== GF(2^8), p(x)=0x14D ==\n");
    const Gf8 field;
    const uint8_t sum = Gf8::add(0x57, 0x83);
    check_hex("add(0x57, 0x83)", &sum, 1, "d4");

    int mul_fail = 0;
    int inv_fail = 0;
    for (int a = 0; a < 256; ++a) {
        const uint8_t ua = static_cast<uint8_t>(a);
        const uint8_t inv = field.inverse(ua);
        const uint8_t product = field.multiply(ua, inv);
        if (product != (a == 0 ? 0 : 1)) {
            ++inv_fail;
        }
        for (int b = 0; b < 256; ++b) {
            const uint8_t ub = static_cast<uint8_t>(b);
            if (field.multiply(ua, ub) != schoolbook(ua, ub, Gf8::kPoly)) {
                ++mul_fail;
            }
        }
    }
    check("умножение совпадает со schoolbook на 65536 парах", mul_fail == 0);
    check("0^(-1)=0 и a*a^(-1)=1 для остальных", inv_fail == 0);
    const uint8_t doubled = field.xtime(0x80);
    check_hex("xtime(0x80) редуцируется по 0x4D", &doubled, 1, "4d");
}

void test_belt() {
    std::printf("\n== BelT (СТБ 34.101.31) ==\n");

    uint8_t key[32];
    uint8_t plain[16];
    uint8_t want[16];
    from_hex(key, "E9DEE72C8F0C0FA62DDB49F46F73964706075316ED247A3739CBA38303A98BF6", 32);
    from_hex(plain, "B194BAC80A08F53B366D008E584A5DE4", 16);
    from_hex(want, "69CCA1C93557C9E3D66BC3E0FA88FA6E", 16);

    uint8_t cipher[16];
    uint8_t back[16];
    Belt stb(key);
    stb.encrypt_block(plain, cipher);
    // Вектор совпадает с bee2 beltBlockEncr (СТБ 34.101.31).
    check_hex("СТБ/bee2: зашифрование блока", cipher, 16, "69cca1c93557c9e3d66bc3e0fa88fa6e");
    check("СТБ/bee2: байты совпали с эталоном", std::memcmp(cipher, want, 16) == 0);
    stb.decrypt_block(cipher, back);
    check("СТБ: расшифрование возвращает блок", std::memcmp(back, plain, 16) == 0);

    uint8_t zero_key[32] = {};
    uint8_t ones_key[32];
    std::memset(ones_key, 0xFF, sizeof(ones_key));
    uint8_t block[16] = {};
    for (int i = 0; i < 16; ++i) {
        block[i] = static_cast<uint8_t>(i * 17);
    }

    Belt z(zero_key);
    z.encrypt_block(block, cipher);
    z.decrypt_block(cipher, back);
    check("ключ из нулей: round-trip", std::memcmp(back, block, 16) == 0);

    Belt o(ones_key);
    o.encrypt_block(block, cipher);
    o.decrypt_block(cipher, back);
    check("ключ из единиц: round-trip", std::memcmp(back, block, 16) == 0);
    check("ключ из единиц даёт иной шифртекст", !is_hex(cipher, 16, "69cca1c93557c9e3d66bc3e0fa88fa6e"));
}

void test_ct_masked_xor() {
    std::printf("\n== CT: маскированный XOR без таблиц ==\n");
    for (int x = 0; x < 256; x += 17) {
        for (int y = 0; y < 256; y += 19) {
            for (int m = 0; m < 256; m += 23) {
                const uint8_t got = BeltGcm::masked_xor(static_cast<uint8_t>(x),
                                                        static_cast<uint8_t>(y),
                                                        static_cast<uint8_t>(m));
                if (got != static_cast<uint8_t>(x ^ y)) {
                    check("masked_xor(x,y,m) == x^y", false);
                    return;
                }
            }
        }
    }
    check("masked_xor(x,y,m) == x^y на сетке", true);

    uint8_t a[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    uint8_t b[8] = {8, 7, 6, 5, 4, 3, 2, 1};
    uint8_t out[8];
    BeltGcm::masked_xor_buf(out, a, b, 8, 0xA5);
    bool ok = true;
    for (int i = 0; i < 8; ++i) {
        ok = ok && out[i] == static_cast<uint8_t>(a[i] ^ b[i]);
    }
    check("masked_xor_buf без табличной индексации", ok);
}

void test_gcm() {
    std::printf("\n== BelT-GCM ==\n");
    uint8_t key[32] = {};
    const uint8_t iv[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
    const uint8_t aad[3] = {'A', 'A', 'D'};
    const uint8_t plain[5] = {'h', 'e', 'l', 'l', 'o'};
    uint8_t cipher[5];
    uint8_t tag[16];
    uint8_t back[5];

    BeltGcm gcm(key);
    gcm.encrypt(iv, aad, sizeof(aad), plain, sizeof(plain), cipher, tag);
    const bool accepted = gcm.decrypt(iv, aad, sizeof(aad), cipher, sizeof(cipher), tag, back);
    check("GCM: тег принят", accepted);
    check("GCM: текст восстановлен", std::memcmp(back, plain, sizeof(plain)) == 0);

    uint8_t bad[16];
    std::memcpy(bad, tag, 16);
    bad[15] ^= 0x01;
    std::memset(back, 0xA5, sizeof(back));
    const bool rejected = !gcm.decrypt(iv, aad, sizeof(aad), cipher, sizeof(cipher), bad, back);
    check("испорченный тег отвергнут", rejected);
    bool wiped = true;
    for (uint8_t byte : back) {
        wiped = wiped && byte == 0;
    }
    check("при неверном теге открытый текст не выдаётся", wiped);

    uint8_t same[16] = {};
    uint8_t other[16] = {};
    check("сравнение тегов: равные", BeltGcm::tags_equal(same, other));
    other[0] = 0x01;
    check("сравнение тегов: отличие в первом байте", !BeltGcm::tags_equal(same, other));
    other[0] = 0x00;
    other[15] = 0x01;
    check("сравнение тегов: отличие в последнем байте", !BeltGcm::tags_equal(same, other));

    const uint8_t block_plain[16] = {0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
                                     0x88, 0x99, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};
    const uint8_t block_aad[4] = {0xFE, 0xED, 0xFA, 0xCE};
    uint8_t block_ct[16];
    uint8_t block_back[16];
    uint8_t block_tag[16];
    from_hex(key, "E9DEE72C8F0C0FA62DDB49F46F73964706075316ED247A3739CBA38303A98BF6", 32);
    BeltGcm full(key);
    full.encrypt(iv, block_aad, sizeof(block_aad), block_plain, sizeof(block_plain), block_ct, block_tag);
    check("полный блок: round-trip",
          full.decrypt(iv, block_aad, sizeof(block_aad), block_ct, sizeof(block_ct), block_tag, block_back) &&
              std::memcmp(block_back, block_plain, 16) == 0);
    std::printf("  GCM tag: ");
    print_hex(block_tag, 16);
    std::printf("\n");
}

}  // namespace

int main() {
    std::printf("ЛР1, вариант 2: BelT-GCM, p(x)=0x14D, CT masked XOR\n");
    test_field();
    test_belt();
    test_ct_masked_xor();
    test_gcm();
    std::printf("\n%s, ошибок: %d\n", g_failed == 0 ? "проверки пройдены" : "есть ошибки", g_failed);
    return g_failed == 0 ? 0 : 1;
}
