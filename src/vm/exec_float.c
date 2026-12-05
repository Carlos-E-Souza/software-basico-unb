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
    uint8_t opcode = frame_u1(frame, 0);
    float a, b, r;
    if (opcode == 0x76) {
        frame_push_float(frame, -frame_pop_float(frame));
        return;
    }
    b = frame_pop_float(frame);
    a = frame_pop_float(frame);
    switch (opcode) {
    case 0x62: r = a + b; break;
    case 0x66: r = a - b; break;
    case 0x6A: r = a * b; break;
    case 0x6E: r = a / b; break;
    default:   r = fmodf(a, b); break;
    }
    frame_push_float(frame, r);
}

/**
 * @brief `dadd`, `dsub`, `dmul`, `ddiv`, `drem`, `dneg` em precisão dupla; `drem` usa
 *        `fmod`.
 */
static void op_double_arith(Frame *frame)
{
    uint8_t opcode = frame_u1(frame, 0);
    double a, b, r;
    if (opcode == 0x77) {
        frame_push_double(frame, -frame_pop_double(frame));
        return;
    }
    b = frame_pop_double(frame);
    a = frame_pop_double(frame);
    switch (opcode) {
    case 0x63: r = a + b; break;
    case 0x67: r = a - b; break;
    case 0x6B: r = a * b; break;
    case 0x6F: r = a / b; break;
    default:   r = fmod(a, b); break;
    }
    frame_push_double(frame, r);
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
    uint8_t opcode = frame_u1(frame, 0);
    int32_t i;
    int64_t l;
    switch (opcode) {
    case 0x85: frame_push_long(frame, frame_pop_int(frame)); break;
    case 0x86: frame_push_float(frame, (float)frame_pop_int(frame)); break;
    case 0x87: frame_push_double(frame, (double)frame_pop_int(frame)); break;
    case 0x88:
        l = frame_pop_long(frame);
        frame_push(frame, (Slot)(uint64_t)l);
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
    uint8_t opcode = frame_u1(frame, 0);
    double a, b;
    if (opcode == 0x94) {
        int64_t lb = frame_pop_long(frame);
        int64_t la = frame_pop_long(frame);
        frame_push_int(frame, (la > lb) - (la < lb));
        return;
    }
    if (opcode <= 0x96) {
        b = frame_pop_float(frame);
        a = frame_pop_float(frame);
    } else {
        b = frame_pop_double(frame);
        a = frame_pop_double(frame);
    }
    if (isnan(a) || isnan(b)) {
        frame_push_int(frame, (opcode == 0x95 || opcode == 0x97) ? -1 : 1);
    } else {
        frame_push_int(frame, (a > b) - (a < b));
    }
}

void exec_float_register(OpcodeHandler *table)
{
    int op;
    for (op = 0x62; op <= 0x77; op += 4) {
        table[op] = op_float_arith;
        table[op + 1] = op_double_arith;
    }
    for (op = 0x85; op <= 0x93; op++) {
        table[op] = op_convert;
    }
    for (op = 0x94; op <= 0x98; op++) {
        table[op] = op_compare;
    }
}
