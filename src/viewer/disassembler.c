/**
 * @file disassembler.c
 * @brief Implementação da desmontagem do bytecode no estilo do jclasslib.
 */
#include <inttypes.h>

#include "bytecode/opcodes.h"
#include "viewer/disassembler.h"
#include "viewer/printer_internal.h"

/** @brief Escreve um operando que aponta para o pool: `#n <constante>`. */
static void print_cp_operand(FILE *output, const ClassFile *class_file, uint16_t index)
{
    fprintf(output, "#%u <", (unsigned)index);
    print_constant(output, class_file, index);
    fputc('>', output);
}

/**
 * @brief Escreve o destino de um desvio: `alvo (+deslocamento)`, com sinal explícito como
 *        no jclasslib.
 */
static void print_branch(FILE *output, uint32_t pc, int32_t offset)
{
    fprintf(output, "%" PRId64 " (%+" PRId32 ")", (int64_t)pc + offset, offset);
}

/** @brief Escreve os casos de um `tableswitch` ou `lookupswitch`. */
static void print_switch(FILE *output, const uint8_t *code, uint32_t pc, bool table,
                         int indent)
{
    uint32_t base = pc + 1 + ((4u - ((pc + 1) % 4u)) % 4u);
    int32_t default_offset = bytecode_read_s4(code + base);
    int32_t i;

    if (table) {
        int32_t low = bytecode_read_s4(code + base + 4);
        int32_t high = bytecode_read_s4(code + base + 8);
        const uint8_t *offsets = code + base + 12;
        fprintf(output, "%" PRId32 " to %" PRId32 "\n", low, high);
        for (i = 0; (int64_t)low + i <= high; i++) {
            print_indent(output, indent + 8);
            fprintf(output, "%11" PRId64 ":  ", (int64_t)low + i);
            print_branch(output, pc, bytecode_read_s4(offsets + 4 * (uint32_t)i));
            fputc('\n', output);
        }
    } else {
        int32_t npairs = bytecode_read_s4(code + base + 4);
        const uint8_t *pairs = code + base + 8;
        fprintf(output, "%" PRId32 "\n", npairs);
        for (i = 0; i < npairs; i++) {
            print_indent(output, indent + 8);
            fprintf(output, "%11" PRId32 ":  ", bytecode_read_s4(pairs + 8 * (uint32_t)i));
            print_branch(output, pc, bytecode_read_s4(pairs + 8 * (uint32_t)i + 4));
            fputc('\n', output);
        }
    }
    print_indent(output, indent + 8);
    fprintf(output, "%11s:  ", "default");
    print_branch(output, pc, default_offset);
}

/** @brief Escreve os operandos de uma instrução conforme o formato do opcode. */
static void print_operands(FILE *output, const ClassFile *class_file,
                           const uint8_t *code, uint32_t pc,
                           const OpcodeInfo *info, int indent)
{
    const uint8_t *operands = code + pc + 1;
    uint16_t index;
    switch (info->kind) {
    case OPERAND_S1:
        fprintf(output, "%d", operands[0] <= 0x7F ? (int)operands[0] : (int)operands[0] - 256);
        break;
    case OPERAND_S2:
        fprintf(output, "%d", (int)bytecode_read_s2(operands));
        break;
    case OPERAND_LOCAL:
        fprintf(output, "%u", (unsigned)operands[0]);
        break;
    case OPERAND_CP_U1:
        print_cp_operand(output, class_file, operands[0]);
        break;
    case OPERAND_CP_U2:
        index = (uint16_t)((operands[0] << 8) | operands[1]);
        print_cp_operand(output, class_file, index);
        break;
    case OPERAND_IINC:
        fprintf(output, "%u by %d", (unsigned)operands[0],
                operands[1] <= 0x7F ? (int)operands[1] : (int)operands[1] - 256);
        break;
    case OPERAND_BRANCH_S2:
        print_branch(output, pc, bytecode_read_s2(operands));
        break;
    case OPERAND_BRANCH_S4:
        print_branch(output, pc, bytecode_read_s4(operands));
        break;
    case OPERAND_NEWARRAY: {
        const char *type = opcode_newarray_type_name(operands[0]);
        fprintf(output, "%u (%s)", (unsigned)operands[0], type != NULL ? type : "tipo invalido");
        break;
    }
    case OPERAND_INVOKEINTERFACE:
        index = (uint16_t)((operands[0] << 8) | operands[1]);
        print_cp_operand(output, class_file, index);
        fprintf(output, " count %u", (unsigned)operands[2]);
        break;
    case OPERAND_INVOKEDYNAMIC:
        index = (uint16_t)((operands[0] << 8) | operands[1]);
        print_cp_operand(output, class_file, index);
        break;
    case OPERAND_MULTIANEWARRAY:
        index = (uint16_t)((operands[0] << 8) | operands[1]);
        print_cp_operand(output, class_file, index);
        fprintf(output, " dim %u", (unsigned)operands[2]);
        break;
    case OPERAND_TABLESWITCH:
        print_switch(output, code, pc, true, indent);
        break;
    case OPERAND_LOOKUPSWITCH:
        print_switch(output, code, pc, false, indent);
        break;
    case OPERAND_WIDE: {
        unsigned local = (unsigned)((operands[1] << 8) | operands[2]);
        fprintf(output, "%s ", opcode_info(operands[0])->mnemonic);
        if (operands[0] == OPCODE_IINC) {
            fprintf(output, "%u by %d", local, (int)bytecode_read_s2(operands + 3));
        } else {
            fprintf(output, "%u", local);
        }
        break;
    }
    case OPERAND_NONE:
    case OPERAND_INVALID:
        break;
    }
}

void disassemble_code(FILE *output, const ClassFile *class_file,
                      const CodeAttribute *code, int indent)
{
    uint32_t pc = 0;
    while (pc < code->code_length) {
        uint32_t length = bytecode_instruction_length(code->code, code->code_length, pc);
        const OpcodeInfo *info = opcode_info(code->code[pc]);
        print_indent(output, indent);
        if (length == 0) {
            fprintf(output, "%5u <instrucao invalida ou truncada: opcode 0x%02X>\n",
                    (unsigned)pc, (unsigned)code->code[pc]);
            return;
        }
        fprintf(output, "%5u %s", (unsigned)pc, info->mnemonic);
        if (info->kind != OPERAND_NONE) {
            fputc(' ', output);
            print_operands(output, class_file, code->code, pc, info, indent);
        }
        fputc('\n', output);
        pc += length;
    }
}
