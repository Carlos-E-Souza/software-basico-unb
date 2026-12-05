/**
 * @file print_stack_map.c
 * @brief Exibição dos quadros do atributo StackMapTable.
 */
#include "viewer/printer_internal.h"

/** @brief Escreve um `verification_type_info` (ex.: `int`, `Object cp_info #5 <[[I>`). */
static void print_verification_type(FILE *output, const ClassFile *class_file,
                                    const VerificationTypeInfo *info)
{
    static const char *const names[] = {
        "top", "int", "float", "double", "long", "null", "uninitialized_this"
    };
    if (info->tag == ITEM_Object) {
        fputs("Object ", output);
        print_cp_ref(output, class_file, info->value);
    } else if (info->tag == ITEM_Uninitialized) {
        fprintf(output, "uninitialized(offset %u)", (unsigned)info->value);
    } else {
        fputs(names[info->tag], output);
    }
}

/** @brief Escreve uma lista de `verification_type_info` entre colchetes. */
static void print_verification_list(FILE *output, const ClassFile *class_file,
                                    const VerificationTypeInfo *items, uint16_t count)
{
    uint16_t i;
    fputs("[", output);
    for (i = 0; i < count; i++) {
        fputs(i > 0 ? ", " : "", output);
        print_verification_type(output, class_file, &items[i]);
    }
    fputs("]", output);
}

/** @brief Retorna o nome da forma de um quadro do StackMapTable. */
static const char *frame_type_name(uint8_t type)
{
    if (type <= 63) return "same";
    if (type <= 127) return "same_locals_1_stack_item";
    if (type == 247) return "same_locals_1_stack_item_extended";
    if (type >= 248 && type <= 250) return "chop";
    if (type == 251) return "same_frame_extended";
    if (type >= 252 && type <= 254) return "append";
    if (type == 255) return "full_frame";
    return "reservado";
}

void print_stack_map_table(FILE *output, const ClassFile *class_file,
                           const AttributeInfo *attribute, int indent)
{
    uint16_t i;
    uint32_t pc = 0;
    print_number_line(output, indent, "Number of entries",
                      attribute->info.stack_map_table.number_of_entries);
    for (i = 0; i < attribute->info.stack_map_table.number_of_entries; i++) {
        const StackMapFrame *stack_frame = &attribute->info.stack_map_table.entries[i];
        pc = (i == 0) ? stack_frame->offset_delta : pc + stack_frame->offset_delta + 1u;
        print_indent(output, indent);
        fprintf(output, "[%u] pc %lu: %s (frame_type = %u, offset_delta = %u)\n",
                (unsigned)i, (unsigned long)pc, frame_type_name(stack_frame->frame_type),
                (unsigned)stack_frame->frame_type, (unsigned)stack_frame->offset_delta);
        if (stack_frame->number_of_locals > 0 || stack_frame->frame_type == 255) {
            print_indent(output, indent + 4);
            fputs("locals = ", output);
            print_verification_list(output, class_file, stack_frame->locals,
                                    stack_frame->number_of_locals);
            fputc('\n', output);
        }
        if (stack_frame->number_of_stack_items > 0 || stack_frame->frame_type == 255) {
            print_indent(output, indent + 4);
            fputs("stack  = ", output);
            print_verification_list(output, class_file, stack_frame->stack,
                                    stack_frame->number_of_stack_items);
            fputc('\n', output);
        }
    }
}
