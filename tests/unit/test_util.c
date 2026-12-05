/**
 * @file test_util.c
 * @brief Implementação dos utilitários de montagem de classes de teste.
 */
#include <string.h>

#include "classfile/attributes.h"
#include "test_util.h"

void byte_buffer_u1(ByteBuffer *buffer, uint8_t value)
{
    if (buffer->size < sizeof buffer->data) {
        buffer->data[buffer->size++] = value;
    }
}

void byte_buffer_u2(ByteBuffer *buffer, uint16_t value)
{
    byte_buffer_u1(buffer, (uint8_t)(value >> 8));
    byte_buffer_u1(buffer, (uint8_t)(value & 0xFF));
}

void byte_buffer_u4(ByteBuffer *buffer, uint32_t value)
{
    byte_buffer_u2(buffer, (uint16_t)(value >> 16));
    byte_buffer_u2(buffer, (uint16_t)(value & 0xFFFF));
}

void byte_buffer_utf8(ByteBuffer *buffer, const char *text)
{
    size_t i, length = strlen(text);
    byte_buffer_u1(buffer, 1);
    byte_buffer_u2(buffer, (uint16_t)length);
    for (i = 0; i < length; i++) {
        byte_buffer_u1(buffer, (uint8_t)text[i]);
    }
}

void byte_buffer_minimal_class_head(ByteBuffer *buffer, uint16_t extra_cp)
{
    buffer->size = 0;
    byte_buffer_u4(buffer, 0xCAFEBABEu);
    byte_buffer_u2(buffer, 0);   /* minor */
    byte_buffer_u2(buffer, 52);  /* major */
    byte_buffer_u2(buffer, (uint16_t)(6 + extra_cp));
    byte_buffer_utf8(buffer, "Min");               /* #1 */
    byte_buffer_u1(buffer, 7); byte_buffer_u2(buffer, 1);        /* #2 Class Min */
    byte_buffer_utf8(buffer, "java/lang/Object");  /* #3 */
    byte_buffer_u1(buffer, 7); byte_buffer_u2(buffer, 3);        /* #4 Class Object */
    byte_buffer_utf8(buffer, "Code");              /* #5 */
}

void byte_buffer_minimal_class_tail(ByteBuffer *buffer)
{
    byte_buffer_u2(buffer, 0x0021); /* ACC_PUBLIC | ACC_SUPER */
    byte_buffer_u2(buffer, 2);      /* this_class */
    byte_buffer_u2(buffer, 4);      /* super_class */
    byte_buffer_u2(buffer, 0);      /* interfaces */
    byte_buffer_u2(buffer, 0);      /* fields */
    byte_buffer_u2(buffer, 0);      /* methods */
    byte_buffer_u2(buffer, 0);      /* attributes */
}

void byte_buffer_class_with_code(ByteBuffer *buffer, const uint8_t *code, uint16_t length)
{
    uint16_t i;
    byte_buffer_minimal_class_head(buffer, 2);
    byte_buffer_utf8(buffer, "m");   /* #6 */
    byte_buffer_utf8(buffer, "()V"); /* #7 */
    byte_buffer_u2(buffer, 0x0021);
    byte_buffer_u2(buffer, 2);
    byte_buffer_u2(buffer, 4);
    byte_buffer_u2(buffer, 0);      /* interfaces */
    byte_buffer_u2(buffer, 0);      /* fields */
    byte_buffer_u2(buffer, 1);      /* methods */
    byte_buffer_u2(buffer, 0x0009); /* public static */
    byte_buffer_u2(buffer, 6);
    byte_buffer_u2(buffer, 7);
    byte_buffer_u2(buffer, 1);      /* attributes */
    byte_buffer_u2(buffer, 5);      /* "Code" */
    byte_buffer_u4(buffer, 2 + 2 + 4 + (uint32_t)length + 2 + 2);
    byte_buffer_u2(buffer, 2);      /* max_stack */
    byte_buffer_u2(buffer, 400);    /* max_locals */
    byte_buffer_u4(buffer, length);
    for (i = 0; i < length; i++) {
        byte_buffer_u1(buffer, code[i]);
    }
    byte_buffer_u2(buffer, 0);      /* exception_table_length */
    byte_buffer_u2(buffer, 0);      /* attributes_count */
    byte_buffer_u2(buffer, 0);      /* atributos da classe */
}

ClassFileStatus byte_buffer_parse_status(const ByteBuffer *buffer)
{
    ClassFile *class_file = NULL;
    ClassFileStatus status = class_file_parse(buffer->data, buffer->size, &class_file, NULL);
    class_file_free(class_file);
    return status;
}

void byte_buffer_bytes(ByteBuffer *buffer, const uint8_t *bytes, size_t length)
{
    size_t i;
    for (i = 0; i < length; i++) {
        byte_buffer_u1(buffer, bytes[i]);
    }
}

void byte_buffer_field_class(ByteBuffer *buffer, uint16_t name, uint16_t descriptor,
                             const uint8_t *attributes, size_t attrs_size,
                             uint16_t attrs_count)
{
    byte_buffer_minimal_class_head(buffer, 2);
    byte_buffer_utf8(buffer, "ConstantValue"); /* #6 */
    byte_buffer_u1(buffer, 3);                 /* #7 Integer */
    byte_buffer_u4(buffer, 42);
    byte_buffer_u2(buffer, 0x0021);
    byte_buffer_u2(buffer, 2);
    byte_buffer_u2(buffer, 4);
    byte_buffer_u2(buffer, 0);      /* interfaces */
    byte_buffer_u2(buffer, 1);      /* fields */
    byte_buffer_u2(buffer, 0x0018); /* static final */
    byte_buffer_u2(buffer, name);
    byte_buffer_u2(buffer, descriptor);
    byte_buffer_u2(buffer, attrs_count);
    byte_buffer_bytes(buffer, attributes, attrs_size);
    byte_buffer_u2(buffer, 0); /* methods */
    byte_buffer_u2(buffer, 0); /* atributos da classe */
}

const CodeAttribute *find_method_code(const MemberInfo *method)
{
    const AttributeInfo *attribute;
    if (method == NULL) {
        return NULL;
    }
    attribute = attribute_find(method->attributes, method->attributes_count, ATTRIBUTE_CODE);
    return attribute != NULL ? attribute->info.code : NULL;
}
