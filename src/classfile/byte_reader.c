/**
 * @file byte_reader.c
 * @brief Implementação do leitor sequencial de bytes em big-endian.
 */
#include "classfile/byte_reader.h"

void byte_reader_init(ByteReader *reader, const uint8_t *data, size_t size)
{
    reader->data = data;
    reader->size = size;
    reader->position = 0;
    reader->base = 0;
}

size_t byte_reader_remaining(const ByteReader *reader)
{
    return reader->size - reader->position;
}

size_t byte_reader_offset(const ByteReader *reader)
{
    return reader->base + reader->position;
}

bool byte_reader_read_u1(ByteReader *reader, uint8_t *value)
{
    if (byte_reader_remaining(reader) < 1) {
        return false;
    }
    *value = reader->data[reader->position];
    reader->position += 1;
    return true;
}

bool byte_reader_read_u2(ByteReader *reader, uint16_t *value)
{
    const uint8_t *bytes;
    if (byte_reader_remaining(reader) < 2) {
        return false;
    }
    bytes = reader->data + reader->position;
    *value = (uint16_t)(((uint16_t)bytes[0] << 8) | (uint16_t)bytes[1]);
    reader->position += 2;
    return true;
}

bool byte_reader_read_u4(ByteReader *reader, uint32_t *value)
{
    const uint8_t *bytes;
    if (byte_reader_remaining(reader) < 4) {
        return false;
    }
    bytes = reader->data + reader->position;
    *value = ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) |
           ((uint32_t)bytes[2] << 8) | (uint32_t)bytes[3];
    reader->position += 4;
    return true;
}

bool byte_reader_read_bytes(ByteReader *reader, size_t count, const uint8_t **value)
{
    if (byte_reader_remaining(reader) < count) {
        return false;
    }
    *value = reader->data + reader->position;
    reader->position += count;
    return true;
}

bool byte_reader_sub_reader(ByteReader *reader, size_t count, ByteReader *sub_reader)
{
    if (byte_reader_remaining(reader) < count) {
        return false;
    }
    sub_reader->data = reader->data + reader->position;
    sub_reader->size = count;
    sub_reader->position = 0;
    sub_reader->base = byte_reader_offset(reader);
    reader->position += count;
    return true;
}
