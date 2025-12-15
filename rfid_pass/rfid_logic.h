#ifndef RFID_LOGIC_H
#define RFID_LOGIC_H

#include <Arduino.h>
#include <MFRC522.h>
#include "crypto_utils.h"

extern MFRC522 mfrc522; // Defined in rfid_pass.ino

// Constants
const byte MAGIC_HEADER_PASS[4] = {'P', 'f', 'I', 'd'};
const byte MAGIC_HEADER_USER[4] = {'P', 'f', 'U', 's'};
const byte MAGIC_HEADER_MACRO[4] = {'P', 'f', 'M', 'c'};
const byte MAGIC_HEADER_TOTP[4] = {'P', 'f', '2', 'F'};

const byte CONTINUE_FLAG = 0xFF;
const byte END_FLAG = 0x00;

const int TYPE_UNKNOWN = 0;
const int TYPE_PASS = 1;
const int TYPE_USER = 2;
const int TYPE_MACRO = 3;
const int TYPE_TOTP = 4;

struct CardData {
    int type;
    String payload;
};

// --- Authentication ---
bool auth_sector(byte *uid, byte uidSize, int sector) {
    MFRC522::MIFARE_Key key;
    // Default Key: 0xFF...
    for (byte i = 0; i < 6; i++) key.keyByte[i] = 0xFF;
    
    // Trailer block for this sector
    int trailerBlock = sector * 4 + 3;
    
    MFRC522::StatusCode status;
    for (int i = 0; i < 3; i++) { // Retry 3 times
        status = mfrc522.PCD_Authenticate(
            MFRC522::PICC_CMD_MF_AUTH_KEY_A, 
            trailerBlock, 
            &key, 
            &(mfrc522.uid)
        );
        if (status == MFRC522::STATUS_OK) return true;
        delay(10); // Small delay before retry
    }
    
    if (status != MFRC522::STATUS_OK) {
        Serial.print("Auth failed: ");
        Serial.println(mfrc522.GetStatusCodeName(status));
        return false;
    }
    return true;
}

// --- Helpers ---
int get_sector_from_block(int block) {
    return block / 4;
}

int get_next_data_block(int current_block) {
    int next = current_block + 1;
    // Skip trailer blocks (3, 7, 11...)
    if ((next + 1) % 4 == 0) {
        next++; // Skip trailer
    }
    // Skip manufacturer block 0 if we wrap around? (Not implemented in python)
    return next;
}

// --- NTAG Specifics ---
bool write_ntag_page(byte page, byte *data) {
    // Data must be 4 bytes
    MFRC522::StatusCode status = mfrc522.MIFARE_Ultralight_Write(page, data, 4);
    return (status == MFRC522::STATUS_OK);
}

// --- Chained Write: Mifare ---
bool write_mifare_chained(byte *uid, byte uidSize, int start_block, std::vector<uint8_t> &encrypted_data) {
    int current_block = start_block;
    int current_sector = get_sector_from_block(current_block);
    
    // Auth first sector
    if (!auth_sector(uid, uidSize, current_sector)) return false;
    
    // Split into 15-byte chunks
    int total_len = encrypted_data.size();
    int chunks = (total_len + 14) / 15; // ceil division
    
    if (total_len == 0) chunks = 0; // Handle empty?

    for (int i = 0; i < chunks; i++) {
        int offset = i * 15;
        int remaining = total_len - offset;
        int chunk_size = (remaining > 15) ? 15 : remaining;
        bool is_last = (i == chunks - 1);
        
        byte block_data[16];
        memcpy(block_data, &encrypted_data[offset], chunk_size);
        
        // Pad with 0
        for (int k = chunk_size; k < 15; k++) block_data[k] = 0;
        
        // Flag
        if (is_last) {
            byte flag;
            if (chunk_size == 15) flag = END_FLAG; // 0x00
            else flag = chunk_size;
            block_data[15] = flag;
        } else {
            block_data[15] = CONTINUE_FLAG;
        }
        
        // Write
        MFRC522::StatusCode status = mfrc522.MIFARE_Write(current_block, block_data, 16);
        if (status != MFRC522::STATUS_OK) {
             mfrc522.PCD_StopCrypto1();
             return false;
        }
        
        if (!is_last) {
            int next_block = get_next_data_block(current_block);
            int next_sector = get_sector_from_block(next_block);
            
            if (next_sector != current_sector) {
                // Auth new sector
                 if (!auth_sector(uid, uidSize, next_sector)) return false;
                 current_sector = next_sector;
            }
            current_block = next_block;
            if (current_block >= 64) {
                 mfrc522.PCD_StopCrypto1();
                 return false;
            }
        }
    }
    mfrc522.PCD_StopCrypto1();
    return true;
}

// --- Chained Write: NTAG ---
bool write_ntag_chained(int start_page, std::vector<uint8_t> &encrypted_data) {
    int current_page = start_page;
    int total_len = encrypted_data.size();
    
    // Split into 3-byte chunks (4th byte is flag)
    int chunks = (total_len + 2) / 3;
    
    for (int i = 0; i < chunks; i++) {
        int offset = i * 3;
        int remaining = total_len - offset;
        int chunk_size = (remaining > 3) ? 3 : remaining;
        bool is_last = (i == chunks - 1);
        
        byte page_data[4];
        memcpy(page_data, &encrypted_data[offset], chunk_size);
        
        // Pad
        for(int k=chunk_size; k<3; k++) page_data[k] = 0;
        
        // Flag
        if (is_last) {
            if (chunk_size == 3) page_data[3] = END_FLAG;
            else page_data[3] = chunk_size;
        } else {
            page_data[3] = CONTINUE_FLAG;
        }
        
        if (!write_ntag_page(current_page, page_data)) return false;
        
        if (!is_last) {
            current_page++;
            if (current_page > 134) return false;
        }
    }
    return true;
}

// --- Read NTAG ---
std::vector<uint8_t> read_ntag_chained(int start_page) {
    std::vector<uint8_t> raw_encrypted;
    int current_page = start_page;
    bool done = false;
    
    while (!done) {
        byte buffer[18]; // MFRC522 reads 4 pages (16 bytes) + 2 crc always
        byte size = sizeof(buffer);
        
        MFRC522::StatusCode status;
        for (int retry = 0; retry < 3; retry++) {
            byte retry_size = size; // Reset size on retry
            status = mfrc522.MIFARE_Read(current_page, buffer, &retry_size);
            if (status == MFRC522::STATUS_OK) break;
            delay(5);
        }
        
        if (status != MFRC522::STATUS_OK) break;
        
        // We only care about the first 4 bytes (the page we asked for)
        // Wait, MIFARE_Read on NTAG returns 16 bytes (4 pages).
        // CircuitPython code reads stride 1.
        // If we read page P, we get P, P+1, P+2, P+3.
        // We only process P here for the chaining logic.
        
        byte *page_data = buffer; // First 4 bytes
        byte flag = page_data[3];
        byte chunk_len = 3;
        
        if (flag == CONTINUE_FLAG) {
            chunk_len = 3;
        } else if (flag == END_FLAG) {
            chunk_len = 3;
            done = true;
        } else {
            // flag is length (1 or 2)
            chunk_len = flag;
            done = true;
        }
        
        for(int i=0; i<chunk_len; i++) raw_encrypted.push_back(page_data[i]);
        
        current_page++;
        if (current_page > 134) break;
    }
    return raw_encrypted;
}

// --- Read Mifare ---
std::vector<uint8_t> read_mifare_chained(byte *uid, byte uidSize, int start_block) {
    std::vector<uint8_t> raw_encrypted;
    int current_block = start_block;
    int current_sector = get_sector_from_block(current_block);
    bool done = false;
    
    if (!auth_sector(uid, uidSize, current_sector)) return raw_encrypted;
    
    while (!done) {
        byte buffer[18];
        byte size = sizeof(buffer);
        
        MFRC522::StatusCode status;
        for (int retry = 0; retry < 3; retry++) {
            byte retry_size = size; // Reset size on retry
            status = mfrc522.MIFARE_Read(current_block, buffer, &retry_size);
            if (status == MFRC522::STATUS_OK) break;
            delay(5);
        }
        
        if (status != MFRC522::STATUS_OK) break;
        
        byte flag = buffer[15];
        byte chunk_len = 15;
        
        if (flag == CONTINUE_FLAG) {
            chunk_len = 15;
        } else if (flag == END_FLAG) {
            chunk_len = 15;
            done = true;
        } else {
            chunk_len = flag;
            done = true;
        }
        
        for(int i=0; i<chunk_len; i++) raw_encrypted.push_back(buffer[i]);
        
        if (!done) {
             int next_block = get_next_data_block(current_block);
             int next_sector = get_sector_from_block(next_block);
             
             if (next_sector != current_sector) {
                 if (!auth_sector(uid, uidSize, next_sector)) break;
                 current_sector = next_sector;
             }
             current_block = next_block;
        }
    }
    mfrc522.PCD_StopCrypto1();
    return raw_encrypted;
}

// --- Main Read Logic ---
CardData read_card(byte *uid, byte uidSize, byte piccType) {
    CardData result;
    result.type = TYPE_UNKNOWN;
    
    std::vector<uint8_t> encrypted_payload;
    
    // Detect Logic: 
    // We read the full chained payload, decrypt, and THEN check the header.
    // The previous redundant check here was causing double-authentication issues.
    bool isNTAG = (piccType == MFRC522::PICC_TYPE_MIFARE_UL);
    
    // (Redundant block removed)
    
    // Check Header & Determine Type
    // Wait... Header is encrypted too?
    // In code.py: "Magic Header ... encrypted data"
    // No, logic is: derive KEY -> Decrypt -> Check Header?
    // Let's check code.py.
    
    /* 
       code.py:
       raw = read_chained(...)
       key = derive_key(uid)
       plain = xor_crypt(raw, key)
       if plain.startswith(MAGIC_HEADER_PASS): ...
    */
    
    // So we read everything first, then decrypt.
    if (isNTAG) {
        encrypted_payload = read_ntag_chained(4); // Start page 4
    } else {
        encrypted_payload = read_mifare_chained(uid, uidSize, 4); // Start block 4
    }
    
    if (encrypted_payload.empty()) return result;
    
    // Decrypt
    std::vector<uint8_t> key = derive_key(uid, uidSize, encrypted_payload.size());
    xor_crypt(encrypted_payload, key);
    
    // Check Header
    if (encrypted_payload.size() < 4) return result;
    
    if (memcmp(encrypted_payload.data(), MAGIC_HEADER_PASS, 4) == 0) result.type = TYPE_PASS;
    else if (memcmp(encrypted_payload.data(), MAGIC_HEADER_USER, 4) == 0) result.type = TYPE_USER;
    else if (memcmp(encrypted_payload.data(), MAGIC_HEADER_MACRO, 4) == 0) result.type = TYPE_MACRO;
    else if (memcmp(encrypted_payload.data(), MAGIC_HEADER_TOTP, 4) == 0) result.type = TYPE_TOTP;
    else return result;
    
    // Extract Payload (Skip 4 bytes header)
    std::string s(encrypted_payload.begin() + 4, encrypted_payload.end());
    result.payload = String(s.c_str());
    
    return result;
}

// --- Main Write Logic ---
bool write_card(byte *uid, byte uidSize, byte piccType, int type, String payload) {
    // 1. Prepare Data: Header + Payload
    std::vector<uint8_t> data;
    
    const byte *header;
    if (type == TYPE_PASS) header = MAGIC_HEADER_PASS;
    else if (type == TYPE_USER) header = MAGIC_HEADER_USER;
    else if (type == TYPE_MACRO) header = MAGIC_HEADER_MACRO;
    else if (type == TYPE_TOTP) header = MAGIC_HEADER_TOTP;
    else return false;
    
    for(int i=0; i<4; i++) data.push_back(header[i]);
    for(unsigned int i=0; i<payload.length(); i++) data.push_back(payload[i]);
    
    // 2. Encrypt
    std::vector<uint8_t> key = derive_key(uid, uidSize, data.size());
    xor_crypt(data, key);
    
    // 3. Write
    bool isNTAG = (piccType == MFRC522::PICC_TYPE_MIFARE_UL);
    if (isNTAG) {
        return write_ntag_chained(4, data);
    } else {
        return write_mifare_chained(uid, uidSize, 4, data);
    }
}

#endif
