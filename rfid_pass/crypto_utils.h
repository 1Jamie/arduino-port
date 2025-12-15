#ifndef CRYPTO_UTILS_H
#define CRYPTO_UTILS_H

#include <Arduino.h>
#include <vector>
#include <string>
#include "secrets.h"
#include "mbedtls/sha1.h"

// --- Base32 Decoder ---
std::vector<uint8_t> base32_decode(String encoded) {
    const char *alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
    std::vector<uint8_t> output;
    int res_buffer = 0;
    int res_bits = 0;
    
    encoded.toUpperCase();
    
    for (char c : encoded) {
        const char *p = strchr(alphabet, c);
        if (p == NULL) continue;
        
        int val = p - alphabet;
        res_buffer = (res_buffer << 5) | val;
        res_bits += 5;
        
        while (res_bits >= 8) {
            res_bits -= 8;
            output.push_back((res_buffer >> res_bits) & 0xFF);
        }
    }
    return output;
}

// --- Key Derivation ---
// Python:
// seed = 0
// for b in uid: seed = (seed * 31 + b) & 0xFFFF
// for b in secret: seed = (seed * 31 + b) & 0xFFFF
// LCG: state = (state * 1103515245 + 12345) & 0x7FFFFFFF
std::vector<uint8_t> derive_key(byte *uid, byte uidSize, int length = 48) {
    // Config global is available due to inclusion order or external linkage
    // We assume config_storage.h is included before this in rfid_pass.ino
    // But crypto_utils is a header. Let's make sure it knows about Config.
    // For simplicity in Arduino, we rely on the main INO including things in order, 
    // OR we declare: extern ConfigData Config;
    
    extern ConfigData Config; 

    const char *master_secret = Config.master_secret.c_str();
    uint32_t seed = 0;
    
    for (int i = 0; i < uidSize; i++) {
        seed = (seed * 31 + uid[i]) & 0xFFFF;
    }
    
    size_t secret_len = strlen(master_secret);
    for (size_t i = 0; i < secret_len; i++) {
        seed = (seed * 31 + master_secret[i]) & 0xFFFF;
    }
    
    std::vector<uint8_t> key_stream(length);
    uint32_t state = seed;
    
    for (int i = 0; i < length; i++) {
        state = (state * 1103515245 + 12345) & 0x7FFFFFFF;
        key_stream[i] = (state >> 16) & 0xFF;
    }
    
    return key_stream;
}

// --- XOR Crypt ---
void xor_crypt(std::vector<uint8_t> &data, std::vector<uint8_t> &key_stream) {
    if (key_stream.empty()) return;
    for (size_t i = 0; i < data.size(); i++) {
        data[i] ^= key_stream[i % key_stream.size()];
    }
}

// --- TOTP Generation ---
// Using mbedtls for HMAC-SHA1
// Based on adafruit_hashlib implementation from python code adapted to C++

std::vector<uint8_t> hmac_sha1(const std::vector<uint8_t>& key, const std::vector<uint8_t>& msg) {
    // mbedtls HMAC SHA1
    mbedtls_sha1_context ctx;
    mbedtls_sha1_init(&ctx);

    // Block size 64
    uint8_t k_pad[64];
    uint8_t tk[20];
    const uint8_t *key_data = key.data();
    size_t key_len = key.size();

    if (key_len > 64) {
        mbedtls_sha1(key_data, key_len, tk);
        key_data = tk;
        key_len = 20;
    }

    memset(k_pad, 0, 64);
    memcpy(k_pad, key_data, key_len);

    uint8_t o_key_pad[64];
    uint8_t i_key_pad[64];

    for (int i = 0; i < 64; i++) {
        o_key_pad[i] = k_pad[i] ^ 0x5c;
        i_key_pad[i] = k_pad[i] ^ 0x36;
    }

    uint8_t inner_hash[20];
    mbedtls_sha1_starts(&ctx);
    mbedtls_sha1_update(&ctx, i_key_pad, 64);
    mbedtls_sha1_update(&ctx, msg.data(), msg.size());
    mbedtls_sha1_finish(&ctx, inner_hash);
    
    uint8_t outer_hash[20];
    mbedtls_sha1_starts(&ctx);
    mbedtls_sha1_update(&ctx, o_key_pad, 64);
    mbedtls_sha1_update(&ctx, inner_hash, 20);
    mbedtls_sha1_finish(&ctx, outer_hash);

    mbedtls_sha1_free(&ctx);

    std::vector<uint8_t> start_node;
    start_node.assign(outer_hash, outer_hash + 20);
    return start_node;
}

String generate_totp(String secret_base32) {
    // 1. Decode Secret
    std::vector<uint8_t> secret = base32_decode(secret_base32);
    
    // 2. Get Time Counter
    // Note: This requires NTP sync to be accurate!
    // For now we will assume system time is synced.
    time_t now;
    time(&now);
    
    unsigned long long counter = now / 30;
    
    // 3. Pack counter (Big Endian 8 bytes)
    std::vector<uint8_t> msg(8);
    for (int i = 7; i >= 0; i--) {
        msg[i] = counter & 0xFF;
        counter >>= 8;
    }
    
    // 4. HMAC
    std::vector<uint8_t> digest = hmac_sha1(secret, msg);
    
    // 5. Truncate
    int offset = digest[digest.size() - 1] & 0x0F;
    uint32_t code_int = ((digest[offset] & 0x7F) << 24) |
                        ((digest[offset + 1] & 0xFF) << 16) |
                        ((digest[offset + 2] & 0xFF) << 8) |
                        (digest[offset + 3] & 0xFF);
                        
    code_int %= 1000000;
    
    // 6. Format
    char code_str[7];
    snprintf(code_str, sizeof(code_str), "%06u", code_int);
    return String(code_str);
}

#endif
