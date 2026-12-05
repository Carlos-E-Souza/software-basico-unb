/**
 * @file exec_float.c
 * @brief Aritmética de `float`/`double`, conversões entre tipos primitivos
 *        e comparações (`lcmp`, `fcmp*`, `dcmp*`).
 *
 * @details Os cálculos usam SSE2, logo cada operação é arredondada
 * para 32/64 bits como exige o Java. Conversões para inteiro seguem a
 * especificação: NaN vira 0 e valores fora da faixa saturam em MIN/MAX.
 */
#include <math.h>

#include "vm/frame.h"
#include "vm/interpreter.h"

/**
 * @brief `fadd`, `fsub`, `fmul`, `fdiv`, `frem`, `fneg` em precisão simples; `frem` usa
 *        `fmodf` (sinal do dividendo, como o Java).
 */
static void op_float_arith(Frame *frame)
{
    uint8_t opcode = frame_read_code_u1(frame, 0);
    float value1, value2, result;
    if (opcode == 0x76) {
        frame_push_float(frame, -frame_pop_float(frame));
        return;
    }
    value2 = frame_pop_float(frame);
    value1 = frame_pop_float(frame);
    switch (opcode) {
    case 0x62: result = value1 + value2; break;
    case 0x66: result = value1 - value2; break;
    case 0x6A: result = value1 * value2; break;
    case 0x6E: result = value1 / value2; break;
    default:   result = fmodf(value1, value2); break;
    }
    frame_push_float(frame, result);
}

/**
 * @brief `dadd`, `dsub`, `dmul`, `ddiv`, `drem`, `dneg` em precisão dupla; `drem` usa
 *        `fmod`.
 */
static void op_double_arith(Frame *frame)
{
    uint8_t opcode = frame_read_code_u1(frame, 0);
    double value1, value2, result;
    if (opcode == 0x77) {
        frame_push_double(frame, -frame_pop_double(frame));
        return;
    }
    value2 = frame_pop_double(frame);
    value1 = frame_pop_double(frame);
    switch (opcode) {
    case 0x63: result = value1 + value2; break;
    case 0x67: result = value1 - value2; break;
    case 0x6B: result = value1 * value2; break;
    case 0x6F: result = value1 / value2; break;
    default:   result = fmod(value1, value2); break;
    }
    frame_push_double(frame, result);
}

/**
 * @brief Converte `double` para `int` com as regras do Java: NaN → 0, satura nos limites,
 *        senão trunca.
 */
static int32_t double_to_int(double value)
{
    if (isnan(value)) {
        return 0;
    }
    if (value >= 2147483647.0) {
        return INT32_MAX;
    }
    if (value <= -2147483648.0) {
        return INT32_MIN;
    }
    return (int32_t)value;
}

/**
 * @brief Converte `double` para `long` com as regras do Java: NaN → 0, satura nos limites,
 *        senão trunca.
 */
static int64_t double_to_long(double value)
{
    if (isnan(value)) {
        return 0;
    }
    if (value >= 9223372036854775808.0) {
        return INT64_MAX;
    }
    if (value <= -9223372036854775808.0) {
        return INT64_MIN;
    }
    return (int64_t)value;
}

/**
 * @brief Conversões `i2l` ... `i2s` (0x85 a 0x93); `l2f` converte direto (sem passar por
 *        `double`) e `l2i` fica com os 32 bits baixos.
 */
static void op_convert(Frame *frame)
{
    uint8_t opcode = frame_read_code_u1(frame, 0);
    int32_t i;
    int64_t long_value;
    switch (opcode) {
    case 0x85: frame_push_long(frame, frame_pop_int(frame)); break;
    case 0x86: frame_push_float(frame, (float)frame_pop_int(frame)); break;
    case 0x87: frame_push_double(frame, (double)frame_pop_int(frame)); break;
    case 0x88:
        long_value = frame_pop_long(frame);
        frame_push(frame, (Slot)(uint64_t)long_value);
        break;
    case 0x89: frame_push_float(frame, (float)frame_pop_long(frame)); break;
    case 0x8A: frame_push_double(frame, (double)frame_pop_long(frame)); break;
    case 0x8B: frame_push_int(frame, double_to_int(frame_pop_float(frame))); break;
    case 0x8C: frame_push_long(frame, double_to_long(frame_pop_float(frame))); break;
    case 0x8D: frame_push_double(frame, (double)frame_pop_float(frame)); break;
    case 0x8E: frame_push_int(frame, double_to_int(frame_pop_double(frame))); break;
    case 0x8F: frame_push_long(frame, double_to_long(frame_pop_double(frame))); break;
    case 0x90: frame_push_float(frame, (float)frame_pop_double(frame)); break;
    case 0x91:
        i = (int32_t)((frame_pop(frame) & 0xFFu) ^ 0x80u) - 0x80;
        frame_push_int(frame, i);
        break;
    case 0x92: frame_push(frame, frame_pop(frame) & 0xFFFFu); break;
    default:
        i = (int32_t)((frame_pop(frame) & 0xFFFFu) ^ 0x8000u) - 0x8000;
        frame_push_int(frame, i);
        break;
    }
}

/**
 * @brief `lcmp`, `fcmpl`, `fcmpg`, `dcmpl`, `dcmpg`: empilha 1, 0 ou -1; com NaN, `*cmpl`
 *        dá -1 e `*cmpg` dá 1.
 */
static void op_compare(Frame *frame)
{
    uint8_t opcode = frame_read_code_u1(frame, 0);
    double value1, value2;
    if (opcode == 0x94) {
        int64_t long_value2 = frame_pop_long(frame);
        int64_t long_value1 = frame_pop_long(frame);
        frame_push_int(frame, (long_value1 > long_value2) - (long_value1 < long_value2));
        return;
    }
    if (opcode <= 0x96) {
        value2 = frame_pop_float(frame);
        value1 = frame_pop_float(frame);
    } else {
        value2 = frame_pop_double(frame);
        value1 = frame_pop_double(frame);
    }
    if (isnan(value1) || isnan(value2)) {
        frame_push_int(frame, (opcode == 0x95 || opcode == 0x97) ? -1 : 1);
    } else {
        frame_push_int(frame, (value1 > value2) - (value1 < value2));
    }
}

void exec_float_register(OpcodeHandler *table)
{
    int opcode;
    for (opcode = 0x62; opcode <= 0x77; opcode += 4) {
        table[opcode] = op_float_arith;
        table[opcode + 1] = op_double_arith;
    }
    for (opcode = 0x85; opcode <= 0x93; opcode++) {
        table[opcode] = op_convert;
    }
    for (opcode = 0x94; opcode <= 0x98; opcode++) {
        table[opcode] = op_compare;
    }
}
