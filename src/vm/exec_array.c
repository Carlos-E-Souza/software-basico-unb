/**
 * @file exec_array.c
 * @brief Arrays: `newarray`, `anewarray`, `multianewarray`, `arraylength`,
 *        `*aload` e `*astore` de todos os tipos.
 *
 * @details Cada array guarda os elementos com o tamanho real do tipo
 * (`byte`/`boolean` = 1 byte, `char`/`short` = 2, `int`/`float`/referência
 * = 4, `long`/`double` = 8). O acesso confere `null` e os limites do
 * índice.
 */
#include <stdio.h>
#include <string.h>

#include "classfile/constant_pool.h"
#include "vm/frame.h"
#include "vm/heap.h"
#include "vm/interpreter.h"

/** @brief Tamanho máximo do descritor de um array criado por `anewarray`. */
#define ARRAY_TYPE_SIZE 512
/** @brief Tipos dos elementos das famílias `*aload`/`*astore`, na ordem dos opcodes. */
static const char ACCESS_TYPES[] = "IJFDABCS";

/**
 * @brief Lança `NegativeArraySizeException` (sem mensagem, como o Java 8) se o tamanho for
 *        negativo.
 */
static bool check_length(Frame *frame, int32_t length)
{
    if (length >= 0) {
        return true;
    }
    vm_throw_new(frame->vm, "java/lang/NegativeArraySizeException", NULL);
    return false;
}

/** @brief `newarray`: array de tipo primitivo. */
static void op_newarray(Frame *frame)
{
    static const char *const TYPES[] = {"[Z", "[C", "[F", "[D", "[B", "[S", "[I", "[J"};
    uint8_t atype = frame_read_code_u1(frame, 1);
    int32_t length = frame_pop_int(frame);
    const Object *array;
    if (!check_length(frame, length)) {
        return;
    }
    array = heap_new_array(frame->vm, TYPES[atype - 4], length);
    if (array != NULL) {
        frame_push_ref(frame, array);
    }
}

/** @brief `anewarray`: array de referências. */
static void op_anewarray(Frame *frame)
{
    const char *name = constant_pool_get_class_name(frame->class_ref->class_file,
                                                    frame_read_code_u2(frame, 1));
    char type[ARRAY_TYPE_SIZE];
    int32_t length = frame_pop_int(frame);
    const Object *array;
    int written = name[0] == '[' ? snprintf(type, sizeof type, "[%s", name)
                       : snprintf(type, sizeof type, "[L%s;", name);
    if (written < 0 || (size_t)written >= sizeof type) {
        vm_fatal(frame->vm, "tipo de array muito longo");
        return;
    }
    if (!check_length(frame, length)) {
        return;
    }
    array = heap_new_array(frame->vm, type, length);
    if (array != NULL) {
        frame_push_ref(frame, array);
    }
}

/** @brief Cria recursivamente um array multidimensional (array de arrays). */
static Object *new_multidimensional_array(Frame *frame, const char *type, const int32_t *lengths,
                                          int dimensions)
{
    Object *array = heap_new_array(frame->vm, type, lengths[0]);
    int32_t i;
    if (array == NULL || dimensions == 1) {
        return array;
    }
    for (i = 0; i < lengths[0]; i++) {
        Object *element = new_multidimensional_array(frame, type + 1, lengths + 1, dimensions - 1);
        if (element == NULL) {
            return NULL;
        }
        ((Object **)array->as.array.data)[i] = element;
    }
    return array;
}

/** @brief `multianewarray`: array com várias dimensões. */
static void op_multianewarray(Frame *frame)
{
    const char *type = constant_pool_get_class_name(frame->class_ref->class_file,
                                                    frame_read_code_u2(frame, 1));
    int dimensions = frame_read_code_u1(frame, 3);
    int32_t lengths[255];
    const Object *array;
    int i;
    for (i = dimensions - 1; i >= 0; i--) {
        lengths[i] = frame_pop_int(frame);
    }
    for (i = 0; i < dimensions; i++) {
        if (!check_length(frame, lengths[i])) {
            return;
        }
    }
    array = new_multidimensional_array(frame, type, lengths, dimensions);
    if (array != NULL) {
        frame_push_ref(frame, array);
    }
}

/** @brief `arraylength`: tamanho do array do topo. */
static void op_arraylength(Frame *frame)
{
    const Object *array = frame_pop_ref(frame);
    if (frame->vm->fatal) {
        return;
    }
    if (array == NULL) {
        vm_throw_new(frame->vm, "java/lang/NullPointerException", NULL);
    } else {
        frame_push_int(frame, array->as.array.length);
    }
}

/** @brief Valida referência e índice de um acesso a array. */
static uint8_t *element_address(Frame *frame, Object *array, int32_t index)
{
    if (frame->vm->fatal) {
        return NULL;
    }
    if (array == NULL) {
        vm_throw_new(frame->vm, "java/lang/NullPointerException", NULL);
        return NULL;
    }
    if (index < 0 || index >= array->as.array.length) {
        char message[16];
        sprintf(message, "%ld", (long)index);
        vm_throw_new(frame->vm, "java/lang/ArrayIndexOutOfBoundsException", message);
        return NULL;
    }
    return (uint8_t *)array->as.array.data + (size_t)index * array->as.array.element_size;
}

/**
 * @brief `iaload` ... `saload`: `byte`/`short` com extensão de sinal, `char` sem sinal,
 *        `long`/`double` em 2 slots.
 */
static void op_aload(Frame *frame)
{
    char type = ACCESS_TYPES[frame_read_code_u1(frame, 0) - 0x2E];
    int32_t index = frame_pop_int(frame);
    const uint8_t *element = element_address(frame, frame_pop_ref(frame), index);
    uint16_t value16;
    uint32_t value32;
    uint64_t value64;
    if (element == NULL) {
        return;
    }
    switch (type) {
    case 'B': frame_push_int(frame, (int32_t)(element[0] ^ 0x80u) - 0x80); break;
    case 'C':
    case 'S':
        memcpy(&value16, element, 2);
        frame_push_int(frame,
                       type == 'C' ? (int32_t)value16 : (int32_t)(value16 ^ 0x8000u) - 0x8000);
        break;
    case 'J':
    case 'D':
        memcpy(&value64, element, 8);
        frame_push(frame, (Slot)(value64 >> 32));
        frame_push(frame, (Slot)value64);
        break;
    default:
        memcpy(&value32, element, 4);
        frame_push(frame, value32);
        break;
    }
}

/**
 * @brief `iastore`, `lastore`, `fastore`, `dastore`, `aastore`, `bastore`, `castore`,
 *        `sastore`.
 */
static void op_astore(Frame *frame)
{
    char type = ACCESS_TYPES[frame_read_code_u1(frame, 0) - 0x4F];
    uint64_t value;
    int32_t index;
    uint8_t *element;
    uint16_t value16;
    uint32_t value32;
    if (type == 'J' || type == 'D') {
        Slot low_slot = frame_pop(frame);
        value = ((uint64_t)frame_pop(frame) << 32) | low_slot;
    } else if (type == 'A') {
        value = (uintptr_t)frame_pop_ref(frame);
    } else {
        value = frame_pop(frame);
    }
    index = frame_pop_int(frame);
    element = element_address(frame, frame_pop_ref(frame), index);
    if (element == NULL) {
        return;
    }
    switch (type) {
    case 'B': element[0] = (uint8_t)value; break;
    case 'C':
    case 'S': value16 = (uint16_t)value; memcpy(element, &value16, 2); break;
    case 'J':
    case 'D': memcpy(element, &value, 8); break;
    default:  value32 = (uint32_t)value; memcpy(element, &value32, 4); break;
    }
}

void exec_array_register(OpcodeHandler *table)
{
    int opcode;
    for (opcode = 0x2E; opcode <= 0x35; opcode++) table[opcode] = op_aload;
    for (opcode = 0x4F; opcode <= 0x56; opcode++) table[opcode] = op_astore;
    table[0xBC] = op_newarray;
    table[0xBD] = op_anewarray;
    table[0xBE] = op_arraylength;
    table[0xC5] = op_multianewarray;
}
