/**
 * @file exec_int.c
 * @brief Aritmética e lógica de `int` e `long`.
 *
 * @details Toda conta é feita em `uint32_t`/`uint64_t`: o *wrap-around* do
 * Java (complemento de dois) sai naturalmente e não há comportamento
 * indefinido de *overflow* com sinal. Casos especiais tratados à mão:
 * divisão por zero (`ArithmeticException`), `MIN / -1` e `MIN % -1`,
 * máscara do deslocamento (`0x1F`/`0x3F`) e deslocamento aritmético de
 * negativos (que em C depende da implementação).
 */
#include "vm/frame.h"
#include "vm/interpreter.h"

/** @brief Menor `int` em bits sem sinal. */
#define INT_MIN_BITS 0x80000000u
/** @brief Menor `long` em bits sem sinal. */
#define LONG_MIN_BITS 0x8000000000000000ull

/** @brief Lança `ArithmeticException: / by zero`. */
static void throw_div_by_zero(Frame *frame)
{
    vm_throw_new(frame->vm, "java/lang/ArithmeticException", "/ by zero");
}

/** @brief Deslocamento aritmético à direita de 32 bits (preenche com o sinal). */
static uint32_t shift_right_int(uint32_t value, unsigned distance)
{
    return (value & INT_MIN_BITS) ? ~(~value >> distance) : value >> distance;
}

/** @brief Deslocamento aritmético à direita de 64 bits (preenche com o sinal). */
static uint64_t shift_right_long(uint64_t value, unsigned distance)
{
    return (value & LONG_MIN_BITS) ? ~(~value >> distance) : value >> distance;
}

/**
 * @brief `iadd` ... `ixor` em `uint32_t` (sem UB): divisão por zero lança
 *        `ArithmeticException`, `MIN / -1 = MIN`, `MIN % -1 = 0` e deslocamentos usam
 *        `value2 & 0x1F`.
 */
static void op_int_arith(Frame *frame)
{
    uint8_t opcode = frame_read_code_u1(frame, 0);
    uint32_t value1, value2, result;
    if (opcode == 0x74) {
        frame_push(frame, 0u - frame_pop(frame));
        return;
    }
    value2 = frame_pop(frame);
    value1 = frame_pop(frame);
    if ((opcode == 0x6C || opcode == 0x70) && value2 == 0) {
        throw_div_by_zero(frame);
        return;
    }
    switch (opcode) {
    case 0x60: result = value1 + value2; break;
    case 0x64: result = value1 - value2; break;
    case 0x68: result = value1 * value2; break;
    case 0x6C:
        result = (value1 == INT_MIN_BITS && value2 == 0xFFFFFFFFu)
                ? value1 : (uint32_t)(slot_to_int(value1) / slot_to_int(value2));
        break;
    case 0x70:
        result = (value2 == 0xFFFFFFFFu)
                ? 0u : (uint32_t)(slot_to_int(value1) % slot_to_int(value2));
        break;
    case 0x78: result = value1 << (value2 & 0x1Fu); break;
    case 0x7A: result = shift_right_int(value1, value2 & 0x1Fu); break;
    case 0x7C: result = value1 >> (value2 & 0x1Fu); break;
    case 0x7E: result = value1 & value2; break;
    case 0x80: result = value1 | value2; break;
    default:   result = value1 ^ value2; break;
    }
    frame_push(frame, result);
}

/**
 * @brief `ladd` ... `lxor` como op_int_arith(), em `uint64_t`; a quantidade dos
 *        deslocamentos é um `int` mascarado com `0x3F`.
 */
static void op_long_arith(Frame *frame)
{
    uint8_t opcode = frame_read_code_u1(frame, 0);
    uint64_t value1, value2, result;
    if (opcode == 0x75) {
        result = 0u - (uint64_t)frame_pop_long(frame);
        frame_push_long(frame, slots_to_long((Slot)(result >> 32), (Slot)result));
        return;
    }
    if (opcode == 0x79 || opcode == 0x7B || opcode == 0x7D) {
        unsigned distance = frame_pop(frame) & 0x3Fu;
        value1 = (uint64_t)frame_pop_long(frame);
        result = opcode == 0x79   ? value1 << distance
                 : opcode == 0x7B ? shift_right_long(value1, distance)
                                  : value1 >> distance;
        frame_push_long(frame, slots_to_long((Slot)(result >> 32), (Slot)result));
        return;
    }
    value2 = (uint64_t)frame_pop_long(frame);
    value1 = (uint64_t)frame_pop_long(frame);
    if ((opcode == 0x6D || opcode == 0x71) && value2 == 0) {
        throw_div_by_zero(frame);
        return;
    }
    switch (opcode) {
    case 0x61: result = value1 + value2; break;
    case 0x65: result = value1 - value2; break;
    case 0x69: result = value1 * value2; break;
    case 0x6D:
        result = (value1 == LONG_MIN_BITS && value2 == ~0ull)
                ? value1 : (uint64_t)(slots_to_long((Slot)(value1 >> 32), (Slot)value1) /
                                      slots_to_long((Slot)(value2 >> 32), (Slot)value2));
        break;
    case 0x71:
        result = (value2 == ~0ull)
                ? 0u : (uint64_t)(slots_to_long((Slot)(value1 >> 32), (Slot)value1) %
                                  slots_to_long((Slot)(value2 >> 32), (Slot)value2));
        break;
    case 0x7F: result = value1 & value2; break;
    case 0x81: result = value1 | value2; break;
    default:   result = value1 ^ value2; break;
    }
    frame_push_long(frame, slots_to_long((Slot)(result >> 32), (Slot)result));
}

void exec_int_register(OpcodeHandler *table)
{
    int opcode;
    for (opcode = 0x60; opcode <= 0x83; opcode++) {
        if (opcode <= 0x77 && (opcode & 3) >= 2) {
            continue; /* fadd/dadd ... fneg/dneg ficam em exec_float.c */
        }
        table[opcode] = (opcode & 1) ? op_long_arith : op_int_arith;
    }
}
