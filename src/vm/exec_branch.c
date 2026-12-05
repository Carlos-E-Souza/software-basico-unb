/**
 * @file exec_branch.c
 * @brief Desvios condicionais e incondicionais, `tableswitch`,
 *        `lookupswitch`, `jsr`/`ret`/`jsr_w` e `*return`.
 *
 * @details Um desvio só altera `frame->next_pc`; o destino é relativo ao
 * início da instrução (`frame->pc`). Um destino fora do código é detectado
 * pelo laço na instrução seguinte (erro fatal).
 */
#include "bytecode/opcodes.h"
#include "vm/frame.h"
#include "vm/interpreter.h"

/** @brief Avalia uma das 6 condições de desvio (`eq`, `ne`, `lt`, `ge`, `gt`, `le`). */
static bool test_condition(int condition, int32_t value1, int32_t value2)
{
    switch (condition) {
    case 0:  return value1 == value2;
    case 1:  return value1 != value2;
    case 2:  return value1 < value2;
    case 3:  return value1 >= value2;
    case 4:  return value1 > value2;
    default: return value1 <= value2;
    }
}

/** @brief Desvia para `pc + deslocamento s2` (operando em `pc + 1`). */
static void branch_by_s2_offset(Frame *frame)
{
    frame->next_pc = frame->pc + (uint32_t)(int32_t)(int16_t)frame_read_code_u2(frame, 1);
}

/** @brief `ifeq` ... `ifle`: compara o `int` do topo com zero. */
static void op_if(Frame *frame)
{
    if (test_condition(frame_read_code_u1(frame, 0) - 0x99, frame_pop_int(frame), 0)) {
        branch_by_s2_offset(frame);
    }
}

/** @brief `if_icmpeq` ... `if_icmple`: compara dois `int`. */
static void op_if_icmp(Frame *frame)
{
    int32_t value2 = frame_pop_int(frame);
    int32_t value1 = frame_pop_int(frame);
    if (test_condition(frame_read_code_u1(frame, 0) - 0x9F, value1, value2)) {
        branch_by_s2_offset(frame);
    }
}

/** @brief `if_acmpeq`/`if_acmpne`: compara duas referências. */
static void op_if_acmp(Frame *frame)
{
    const Object *value2 = frame_pop_ref(frame);
    const Object *value1 = frame_pop_ref(frame);
    if ((value1 == value2) == (frame_read_code_u1(frame, 0) == 0xA5)) {
        branch_by_s2_offset(frame);
    }
}

/** @brief `ifnull`/`ifnonnull`: testa se a referência do topo é nula. */
static void op_ifnull(Frame *frame)
{
    const Object *reference = frame_pop_ref(frame);
    if ((reference == NULL) == (frame_read_code_u1(frame, 0) == 0xC6)) {
        branch_by_s2_offset(frame);
    }
}

/** @brief `goto` (s2) e `goto_w` (s4). */
static void op_goto(Frame *frame)
{
    if (frame_read_code_u1(frame, 0) == 0xA7) {
        branch_by_s2_offset(frame);
    } else {
        frame->next_pc =
            frame->pc + (uint32_t)bytecode_read_s4(frame->code_attr->code + frame->pc + 1);
    }
}

/** @brief `jsr` (s2) e `jsr_w` (s4): sub-rotina. */
static void op_jsr(Frame *frame)
{
    frame_push(frame, frame->next_pc);
    if (frame_read_code_u1(frame, 0) == 0xA8) {
        branch_by_s2_offset(frame);
    } else {
        frame->next_pc =
            frame->pc + (uint32_t)bytecode_read_s4(frame->code_attr->code + frame->pc + 1);
    }
}

/** @brief `ret`: volta ao `returnAddress` guardado em uma local. */
static void op_ret(Frame *frame)
{
    frame->next_pc = frame_load(frame, frame_read_code_u1(frame, 1));
}

/**
 * @brief `tableswitch` e `lookupswitch` (operandos a partir do primeiro múltiplo de 4; sem
 *        correspondência, usa `default`).
 */
static void op_switch(Frame *frame)
{
    const uint8_t *base = frame->code_attr->code + ((frame->pc + 4u) & ~3u);
    int32_t key = frame_pop_int(frame);
    int32_t offset = bytecode_read_s4(base);
    if (frame_read_code_u1(frame, 0) == 0xAA) {
        int32_t low = bytecode_read_s4(base + 4);
        int32_t high = bytecode_read_s4(base + 8);
        if (key >= low && key <= high) {
            offset = bytecode_read_s4(base + 12 + 4 * ((int64_t)key - low));
        }
    } else {
        int32_t npairs = bytecode_read_s4(base + 4);
        int32_t i;
        for (i = 0; i < npairs; i++) {
            if (bytecode_read_s4(base + 8 + 8 * i) == key) {
                offset = bytecode_read_s4(base + 12 + 8 * i);
                break;
            }
        }
    }
    frame->next_pc = frame->pc + (uint32_t)offset;
}

/** @brief `ireturn`, `lreturn`, `freturn`, `dreturn`, `areturn`, `return`. */
static void op_return(Frame *frame)
{
    uint8_t opcode = frame_read_code_u1(frame, 0);
    if (opcode == 0xAD || opcode == 0xAF) {
        frame->result[1] = frame_pop(frame);
        frame->result[0] = frame_pop(frame);
    } else if (opcode != 0xB1) {
        frame->result[0] = frame_pop(frame);
    }
    frame->returned = true;
}

void exec_branch_register(OpcodeHandler *table)
{
    int opcode;
    for (opcode = 0x99; opcode <= 0x9E; opcode++) table[opcode] = op_if;
    for (opcode = 0x9F; opcode <= 0xA4; opcode++) table[opcode] = op_if_icmp;
    table[0xA5] = table[0xA6] = op_if_acmp;
    table[0xA7] = table[0xC8] = op_goto;
    table[0xA8] = table[0xC9] = op_jsr;
    table[0xA9] = op_ret;
    table[0xAA] = table[0xAB] = op_switch;
    for (opcode = 0xAC; opcode <= 0xB1; opcode++) table[opcode] = op_return;
    table[0xC6] = table[0xC7] = op_ifnull;
}
