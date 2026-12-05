/**
 * @file mutf8.c
 * @brief Implementação da validação e decodificação de MUTF-8.
 */
#include "common/mutf8.h"

/** @brief Indica se um byte é de continuação (`10xxxxxx`). */
static bool is_continuation(uint8_t byte)
{
    return (byte & 0xC0u) == 0x80u;
}

bool mutf8_is_valid(const uint8_t *bytes, size_t length)
{
    size_t i = 0;
    while (i < length) {
        uint8_t byte_value = bytes[i];
        if (byte_value >= 0x01u && byte_value <= 0x7Fu) {
            i += 1;
        } else if ((byte_value & 0xE0u) == 0xC0u) {
            if (i + 1 >= length || !is_continuation(bytes[i + 1])) {
                return false;
            }
            i += 2;
        } else if ((byte_value & 0xF0u) == 0xE0u) {
            if (i + 2 >= length || !is_continuation(bytes[i + 1]) ||
                !is_continuation(bytes[i + 2])) {
                return false;
            }
            i += 3;
        } else {
            return false; /* 0x00, continuação solta ou 0xF0-0xFF */
        }
    }
    return true;
}

size_t mutf8_to_utf16(const uint8_t *bytes, size_t length, uint16_t *utf16)
{
    size_t i = 0;
    size_t count = 0;
    while (i < length) {
        uint8_t byte_value = bytes[i];
        uint16_t unit;
        if (byte_value < 0x80u) {
            unit = byte_value;
            i += 1;
        } else if ((byte_value & 0xE0u) == 0xC0u && i + 1 < length) {
            unit = (uint16_t)(((byte_value & 0x1Fu) << 6) | (bytes[i + 1] & 0x3Fu));
            i += 2;
        } else if (i + 2 < length) {
            unit = (uint16_t)(((byte_value & 0x0Fu) << 12) |
                              ((bytes[i + 1] & 0x3Fu) << 6) |
                              (bytes[i + 2] & 0x3Fu));
            i += 3;
        } else {
            break; /* entrada inválida: interrompe com segurança */
        }
        if (utf16 != NULL) {
            utf16[count] = unit;
        }
        count++;
    }
    return count;
}
