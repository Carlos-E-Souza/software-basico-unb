/**
 * @file native_text.c
 * @brief Conversão de valores para texto: utilitários de texto UTF-16,
 *        escrita em UTF-8, `String.valueOf(x)` e `append(x)` de
 *        `StringBuilder` (Java 6/8) e `StringBuffer` (Java 2).
 */
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

#include "common/number_format.h"
#include "vm/frame.h"
#include "vm/heap.h"
#include "vm/interpreter.h"
#include "vm/natives.h"

Text *natives_this_text(const Slot *args)
{
    return &((Object *)(uintptr_t)args[0])->as.text;
}

void natives_text_append(Vm *vm, Text *text, const uint16_t *chars, int32_t length)
{
    uint16_t *grown;
    if (length <= 0) {
        return;
    }
    if (text->length > INT32_MAX - length) {
        vm_fatal(vm, "memoria insuficiente para o texto");
        return;
    }
    grown = realloc(text->chars, (size_t)(text->length + length) * sizeof(uint16_t));
    if (grown == NULL) {
        vm_fatal(vm, "memoria insuficiente para o texto");
        return;
    }
    memcpy(grown + text->length, chars, (size_t)length * sizeof(uint16_t));
    text->chars = grown;
    text->length += length;
}

void natives_write_utf16(FILE *output, const uint16_t *chars, int32_t length)
{
    int32_t i;
    for (i = 0; i < length; i++) {
        uint32_t code_point = chars[i];
        if (code_point >= 0xD800u && code_point <= 0xDBFFu && i + 1 < length &&
            chars[i + 1] >= 0xDC00u && chars[i + 1] <= 0xDFFFu) {
            code_point = 0x10000u + ((code_point - 0xD800u) << 10) + (chars[i + 1] - 0xDC00u);
            i++;
        }
        if (code_point < 0x80u) {
            fputc((int)code_point, output);
        } else if (code_point < 0x800u) {
            fputc((int)(0xC0u | (code_point >> 6)), output);
            fputc((int)(0x80u | (code_point & 0x3Fu)), output);
        } else if (code_point < 0x10000u) {
            fputc((int)(0xE0u | (code_point >> 12)), output);
            fputc((int)(0x80u | ((code_point >> 6) & 0x3Fu)), output);
            fputc((int)(0x80u | (code_point & 0x3Fu)), output);
        } else {
            fputc((int)(0xF0u | (code_point >> 18)), output);
            fputc((int)(0x80u | ((code_point >> 12) & 0x3Fu)), output);
            fputc((int)(0x80u | ((code_point >> 6) & 0x3Fu)), output);
            fputc((int)(0x80u | (code_point & 0x3Fu)), output);
        }
    }
}

/**
 * @brief Converte uma referência para `String` (`String.valueOf(Object)`): `null` → "null",
 *        `char[]` → o texto, `String` → ela mesma, demais → `toString()` virtual.
 */
static Object *ref_to_string(Vm *vm, const char *type, Object *object)
{
    Slot result[2];
    if (object == NULL) {
        return heap_new_string_utf8(vm, "null");
    }
    if (type[0] == '[' && type[1] == 'C' && object->kind == OBJECT_ARRAY &&
        strcmp(object->as.array.type, "[C") == 0) {
        return heap_new_string(vm, object->as.array.data, object->as.array.length);
    }
    if (natives_is_string(object)) {
        return object;
    }
    if (!interpreter_call_virtual(vm, object, "toString", "()Ljava/lang/String;", result)) {
        return NULL;
    }
    object = (Object *)(uintptr_t)result[0];
    return object != NULL ? object : heap_new_string_utf8(vm, "null");
}

Object *natives_to_string(Vm *vm, const char *type, const Slot *value)
{
    char buffer[NUMBER_FORMAT_SIZE];
    uint16_t unit;
    float float_value;
    double double_value;
    int64_t bits;
    switch (type[0]) {
    case 'L':
    case '[':
        return ref_to_string(vm, type, (Object *)(uintptr_t)value[0]);
    case 'C':
        unit = (uint16_t)value[0];
        return heap_new_string(vm, &unit, 1);
    case 'Z':
        return heap_new_string_utf8(vm, value[0] != 0 ? "true" : "false");
    case 'J':
        sprintf(buffer, "%" PRId64, slots_to_long(value[0], value[1]));
        break;
    case 'F':
        memcpy(&float_value, &value[0], sizeof float_value);
        java_format_float(buffer, sizeof buffer, float_value);
        break;
    case 'D':
        bits = slots_to_long(value[0], value[1]);
        memcpy(&double_value, &bits, sizeof double_value);
        java_format_double(buffer, sizeof buffer, double_value);
        break;
    default: /* I, B, S */
        sprintf(buffer, "%ld", (long)slot_to_int(value[0]));
        break;
    }
    return heap_new_string_utf8(vm, buffer);
}

/** @brief `String.valueOf(x)` (estático) para todos os tipos. */
static void string_value_of(Vm *vm, const char *descriptor, const Slot *args, Slot *result)
{
    result[0] = (Slot)(uintptr_t)natives_to_string(vm, descriptor + 1, args);
}

/** @brief `append(x)` de `StringBuilder`/`StringBuffer` para todos os tipos. */
static void builder_append(Vm *vm, const char *descriptor, const Slot *args, Slot *result)
{
    Text *self = natives_this_text(args);
    const Object *text = natives_to_string(vm, descriptor + 1, args + 1);
    if (text == NULL) {
        return;
    }
    natives_text_append(vm, self, text->as.text.chars, text->as.text.length);
    result[0] = args[0];
}

/** @brief Gera as linhas `append` e `valueOf` para um tipo de parâmetro. */
#define TEXT_TYPE_ENTRIES(type)                                                          \
    {"java/lang/StringBuilder", "append", "(" type ")Ljava/lang/StringBuilder;", builder_append}, \
    {"java/lang/StringBuffer", "append", "(" type ")Ljava/lang/StringBuffer;", builder_append},   \
    {"java/lang/String", "valueOf", "(" type ")Ljava/lang/String;", string_value_of}

const NativeEntry native_text_methods[] = {
    TEXT_TYPE_ENTRIES("I"),
    TEXT_TYPE_ENTRIES("J"),
    TEXT_TYPE_ENTRIES("F"),
    TEXT_TYPE_ENTRIES("D"),
    TEXT_TYPE_ENTRIES("C"),
    TEXT_TYPE_ENTRIES("Z"),
    TEXT_TYPE_ENTRIES("[C"),
    TEXT_TYPE_ENTRIES("Ljava/lang/Object;"),
    {"java/lang/StringBuilder", "append", "(Ljava/lang/String;)Ljava/lang/StringBuilder;", builder_append},
    {"java/lang/StringBuffer", "append", "(Ljava/lang/String;)Ljava/lang/StringBuffer;", builder_append},
    {"java/lang/StringBuilder", "append", "(Ljava/lang/CharSequence;)Ljava/lang/StringBuilder;", builder_append},
    {NULL, NULL, NULL, NULL}
};
