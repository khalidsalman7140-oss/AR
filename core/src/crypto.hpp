// ARAB 2 — التشفير: SHA-256 و PBKDF2 وأرقام عشوائية من نظام التشغيل
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include "platform.hpp"
#include "process.hpp"
namespace arab {
using std::string;
inline string sha256(const string& data) {
    static const uint32_t K[64] = {0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    uint32_t h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    string m = data; uint64_t bits = (uint64_t)m.size() * 8; m += char(0x80); while (m.size() % 64 != 56) m += char(0);
    for (int i = 7; i >= 0; --i) m += char(bits >> (8 * i));
    auto R = [](uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
    for (size_t o = 0; o < m.size(); o += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) w[i] = ((uint32_t)(unsigned char)m[o+4*i] << 24) | ((uint32_t)(unsigned char)m[o+4*i+1] << 16) | ((uint32_t)(unsigned char)m[o+4*i+2] << 8) | (unsigned char)m[o+4*i+3];
        for (int i = 16; i < 64; ++i) w[i] = w[i-16] + (R(w[i-15],7) ^ R(w[i-15],18) ^ (w[i-15] >> 3)) + w[i-7] + (R(w[i-2],17) ^ R(w[i-2],19) ^ (w[i-2] >> 10));
        uint32_t v[8]; std::copy(h, h + 8, v);
        for (int i = 0; i < 64; ++i) {
            uint32_t t1 = v[7] + (R(v[4],6) ^ R(v[4],11) ^ R(v[4],25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i];
            uint32_t t2 = (R(v[0],2) ^ R(v[0],13) ^ R(v[0],22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            for (int j = 7; j > 0; --j) v[j] = v[j-1]; v[4] += t1; v[0] = t1 + t2;
        }
        for (int i = 0; i < 8; ++i) h[i] += v[i];
    }
    char out[65]; for (int i = 0; i < 8; ++i) std::snprintf(out + 8 * i, 9, "%08x", h[i]); return out;
}
inline string rawHash(const string& data) { string h = sha256(data), r; for (size_t i = 0; i < h.size(); i += 2) r += (char)std::stoi(h.substr(i, 2), nullptr, 16); return r; }
inline string toHex(const string& s) { static const char* d = "0123456789abcdef"; string r; for (unsigned char c : s) { r += d[c >> 4]; r += d[c & 15]; } return r; }
inline string pbkdf2(const string& password, const string& salt, int iterations) {  // HMAC-SHA256، كتلة واحدة
    string key = password.size() > 64 ? rawHash(password) : password; key.resize(64, '\0');
    string inner = key, outer = key; for (auto& c : inner) c ^= 0x36; for (auto& c : outer) c ^= 0x5c;
    auto mac = [&](const string& m) { return rawHash(outer + rawHash(inner + m)); };
    string u = mac(salt + string("\0\0\0\1", 4)), t = u;
    for (int i = 1; i < iterations; ++i) { u = mac(u); for (size_t k = 0; k < t.size(); ++k) t[k] ^= u[k]; }
    return t;
}
inline string randomHex(size_t bytes) { string r(bytes, '\0'); os::randomBytes(reinterpret_cast<unsigned char*>(&r[0]), bytes); return toHex(r); }
inline bool sameSecret(const string& a, const string& b) { if (a.size() != b.size()) return false; unsigned char d = 0; for (size_t i = 0; i < a.size(); ++i) d |= a[i] ^ b[i]; return d == 0; }
}
