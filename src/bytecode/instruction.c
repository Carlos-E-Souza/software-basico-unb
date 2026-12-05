/**
 * @file instruction.c
 * @brief Decodificação de instruções: leitura de operandos com sinal e
 *        cálculo do tamanho de cada instrução no bytecode.
 *
 * @details Usa a tabela de opcodes.c (opcode_info()) para obter o formato dos
 * operandos; `tableswitch`, `lookupswitch` e `wide` têm tamanho variável e
 * são tratados à parte.
 */
#include <stdbool.h>

#include "bytecode/opcodes.h"

int16_t bytecode_read_s2(const uint8_t *bytes)
{
    uint16_t unsigned_value = (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
    return (unsigned_value <= 0x7FFFu) ? (int16_t)unsigned_value
                                       : (int16_t)(-(int32_t)(0x10000u - unsigned_value));
}

int32_t bytecode_read_s4(const uint8_t *bytes)
{
    uint32_t unsigned_value = ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) |
                              ((uint32_t)bytes[2] << 8) | (uint32_t)bytes[3];
    return (unsigned_value <= 0x7FFFFFFFu)
               ? (int32_t)unsigned_value
               : (int32_t)(-(int64_t)(0x100000000ull - unsigned_value));
}

/**
 * @brief Calcula o tamanho de `tableswitch`/`lookupswitch` (operandos alinhados em múltiplo
 *        de 4; exige `low <= high` e `npairs >= 0`).
 */
static uint32_t switch_length(const uint8_t *code, uint32_t code_length,
                              uint32_t pc, bool table)
{
    uint32_t base = pc + 1 + ((4u - ((pc + 1) % 4u)) % 4u);
    uint64_t total;
    if ((uint64_t)base + 12u > code_length) {
        return 0;
    }
    if (table) {
        int32_t low = bytecode_read_s4(code + base + 4);
        int32_t high = bytecode_read_s4(code + base + 8);
        if (low > high) {
            return 0;
        }
        total = (uint64_t)(base - pc) + 12u + 4u * ((uint64_t)((int64_t)high - low) + 1u);
    } else {
        int32_t npairs = bytecode_read_s4(code + base + 4);
        if (npairs < 0) {
            return 0;
        }
        total = (uint64_t)(base - pc) + 8u + 8u * (uint64_t)npairs;
    }
    if ((uint64_t)pc + total > code_length) {
        return 0;
    }
    return (uint32_t)total;
}

uint32_t bytecode_instruction_length(const uint8_t *code, uint32_t code_length,
                                     uint32_t pc)
{
    uint32_t length;
    uint8_t next;
    if (pc >= code_length) {
        return 0;
    }
    switch (opcode_info(code[pc])->kind) {
    case OPERAND_NONE:            length = 1; break;
    case OPERAND_S1:
    case OPERAND_LOCAL:
    case OPERAND_CP_U1:
    case OPERAND_NEWARRAY:        length = 2; break;
    case OPERAND_S2:
    case OPERAND_CP_U2:
    case OPERAND_IINC:
    case OPERAND_BRANCH_S2:       length = 3; break;
    case OPERAND_MULTIANEWARRAY:  length = 4; break;
    case OPERAND_INVOKEINTERFACE:
    case OPERAND_INVOKEDYNAMIC:
    case OPERAND_BRANCH_S4:       length = 5; break;
    case OPERAND_TABLESWITCH:
        return switch_length(code, code_length, pc, true);
    case OPERAND_LOOKUPSWITCH:
        return switch_length(code, code_length, pc, false);
    case OPERAND_WIDE:
        if (pc + 1 >= code_length) {
            return 0;
        }
        next = code[pc + 1];
        if (next == OPCODE_IINC) {
            length = 6;
        } else if (opcode_info(next)->kind == OPERAND_LOCAL) {
            length = 4;
        } else {
            return 0;
        }
        break;
    case OPERAND_INVALID:
    default:
        return 0;
    }
    return ((uint64_t)pc + length <= code_length) ? length : 0;
}
