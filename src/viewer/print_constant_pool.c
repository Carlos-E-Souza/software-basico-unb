/**
 * @file print_constant_pool.c
 * @brief Pool de constantes no exibidor: a seção Constant Pool e a
 *        representação textual de cada constante (`cp_info #n <constante>`),
 *        usada por todas as seções e pelo disassembler.
 */
#include <inttypes.h>

#include "classfile/constant_pool.h"
#include "common/mutf8.h"
#include "common/number_format.h"
#include "viewer/printer_internal.h"

/** @brief Escreve um texto Utf8 do pool a partir do seu índice. */
static void print_utf8_at(FILE *output, const ClassFile *class_file, uint16_t index)
{
    const char *text = constant_pool_get_utf8(class_file, index);
    if (text == NULL) {
        fputs("invalido", output);
        return;
    }
    print_mutf8(output, text, class_file->constant_pool[index].info.utf8.length);
}

/** @brief Escreve `nome : descritor` de um NameAndType. */
static void print_name_and_type(FILE *output, const ClassFile *class_file,
                                uint16_t index)
{
    const ConstantNameAndType *name_and_type;
    if (!constant_pool_check(class_file, index, CONSTANT_NameAndType)) {
        fputs("invalido", output);
        return;
    }
    name_and_type = &class_file->constant_pool[index].info.name_and_type;
    print_utf8_at(output, class_file, name_and_type->name_index);
    fputs(" : ", output);
    print_utf8_at(output, class_file, name_and_type->descriptor_index);
}

/** @brief Escreve o nome de uma entrada Class; outra tag escreve "invalido". */
static void print_class_at(FILE *output, const ClassFile *class_file, uint16_t index)
{
    if (!constant_pool_check(class_file, index, CONSTANT_Class)) {
        fputs("invalido", output);
        return;
    }
    print_utf8_at(output, class_file, class_file->constant_pool[index].info.class_name_index);
}

/** @brief Nomes de `reference_kind` de MethodHandle, indexados de 1 a 9. */
static const char *const REFERENCE_KINDS[] = {
    "?", "REF_getField", "REF_getStatic", "REF_putField", "REF_putStatic",
    "REF_invokeVirtual", "REF_invokeStatic", "REF_invokeSpecial",
    "REF_newInvokeSpecial", "REF_invokeInterface"
};

/** @brief Retorna o nome de um `reference_kind` de MethodHandle (ex.: "REF_invokeStatic"). */
static const char *method_handle_kind_name(uint8_t kind)
{
    return REFERENCE_KINDS[(kind >= 1 && kind <= 9) ? kind : 0];
}

void print_constant(FILE *output, const ClassFile *class_file, uint16_t index)
{
    const ConstantPoolEntry *entry;
    char number[NUMBER_FORMAT_SIZE];

    if (constant_pool_tag(class_file, index) == CONSTANT_Unusable) {
        fputs("invalido", output);
        return;
    }
    entry = &class_file->constant_pool[index];
    switch ((ConstantTag)entry->tag) {
    case CONSTANT_Utf8:
        print_mutf8(output, entry->info.utf8.bytes, entry->info.utf8.length);
        break;
    case CONSTANT_Integer: {
        int32_t value = 0;
        constant_pool_get_int(class_file, index, &value);
        fprintf(output, "%" PRId32, value);
        break;
    }
    case CONSTANT_Float: {
        float value = 0;
        constant_pool_get_float(class_file, index, &value);
        java_format_float(number, sizeof number, value);
        fputs(number, output);
        break;
    }
    case CONSTANT_Long: {
        int64_t value = 0;
        constant_pool_get_long(class_file, index, &value);
        fprintf(output, "%" PRId64, value);
        break;
    }
    case CONSTANT_Double: {
        double value = 0;
        constant_pool_get_double(class_file, index, &value);
        java_format_double(number, sizeof number, value);
        fputs(number, output);
        break;
    }
    case CONSTANT_Class:
        print_utf8_at(output, class_file, entry->info.class_name_index);
        break;
    case CONSTANT_String:
        print_utf8_at(output, class_file, entry->info.string_index);
        break;
    case CONSTANT_Fieldref:
    case CONSTANT_Methodref:
    case CONSTANT_InterfaceMethodref:
        print_class_at(output, class_file, entry->info.member_ref.class_index);
        fputc('.', output);
        print_name_and_type(output, class_file, entry->info.member_ref.name_and_type_index);
        break;
    case CONSTANT_NameAndType:
        print_name_and_type(output, class_file, index);
        break;
    case CONSTANT_MethodHandle: {
        uint8_t kind = entry->info.method_handle.reference_kind;
        uint16_t reference_index = entry->info.method_handle.reference_index;
        ConstantTag ref_tag = constant_pool_tag(class_file, reference_index);
        fprintf(output, "%s ", method_handle_kind_name(kind));
        if (ref_tag == CONSTANT_Fieldref || ref_tag == CONSTANT_Methodref ||
            ref_tag == CONSTANT_InterfaceMethodref) {
            print_constant(output, class_file, reference_index); /* não volta a recursar */
        } else {
            fputs("invalido", output);
        }
        break;
    }
    case CONSTANT_MethodType:
        print_utf8_at(output, class_file, entry->info.method_type_index);
        break;
    case CONSTANT_InvokeDynamic:
        print_name_and_type(output, class_file, entry->info.invoke_dynamic.name_and_type_index);
        fprintf(output, ", BootstrapMethods #%u",
                (unsigned)entry->info.invoke_dynamic.bootstrap_method_attr_index);
        break;
    case CONSTANT_Unusable:
        break;
    }
}

void print_cp_ref(FILE *output, const ClassFile *class_file, uint16_t index)
{
    fprintf(output, "cp_info #%u", (unsigned)index);
    if (index != 0) {
        fputs(" <", output);
        print_constant(output, class_file, index);
        fputc('>', output);
    }
}

/** @brief Escreve os campos internos de uma entrada do pool. */
static void print_constant_details(FILE *output, const ClassFile *class_file, uint16_t i)
{
    const ConstantPoolEntry *entry = &class_file->constant_pool[i];
    const int indentation = 8;
    switch ((ConstantTag)entry->tag) {
    case CONSTANT_Utf8:
        print_number_line(output, indentation, "Length of byte array", entry->info.utf8.length);
        print_number_line(output, indentation, "Length of string",
                          (unsigned long)mutf8_to_utf16((const uint8_t *)entry->info.utf8.bytes,
                                                        entry->info.utf8.length, NULL));
        print_label(output, indentation, "String");
        print_constant(output, class_file, i);
        fputc('\n', output);
        break;
    case CONSTANT_Integer:
    case CONSTANT_Float:
        print_label(output, indentation, "Bytes");
        fprintf(output, "0x%08" PRIX32 "\n",
                entry->tag == CONSTANT_Integer ? entry->info.integer_bytes
                                               : entry->info.float_bytes);
        print_label(output, indentation, entry->tag == CONSTANT_Integer ? "Integer" : "Float");
        print_constant(output, class_file, i);
        fputc('\n', output);
        break;
    case CONSTANT_Long:
    case CONSTANT_Double:
        print_label(output, indentation, "High bytes");
        fprintf(output, "0x%08" PRIX32 "\n", entry->info.long_or_double.high_bytes);
        print_label(output, indentation, "Low bytes");
        fprintf(output, "0x%08" PRIX32 "\n", entry->info.long_or_double.low_bytes);
        print_label(output, indentation, entry->tag == CONSTANT_Long ? "Long" : "Double");
        print_constant(output, class_file, i);
        fputc('\n', output);
        break;
    case CONSTANT_Class:
        print_ref_line(output, class_file, indentation, "Class name", entry->info.class_name_index);
        break;
    case CONSTANT_String:
        print_ref_line(output, class_file, indentation, "String", entry->info.string_index);
        break;
    case CONSTANT_Fieldref:
    case CONSTANT_Methodref:
    case CONSTANT_InterfaceMethodref:
        print_ref_line(output, class_file, indentation, "Class name",
                       entry->info.member_ref.class_index);
        print_ref_line(output, class_file, indentation, "Name and type",
                       entry->info.member_ref.name_and_type_index);
        break;
    case CONSTANT_NameAndType:
        print_ref_line(output, class_file, indentation, "Name",
                       entry->info.name_and_type.name_index);
        print_ref_line(output, class_file, indentation, "Descriptor",
                       entry->info.name_and_type.descriptor_index);
        break;
    case CONSTANT_MethodHandle:
        print_label(output, indentation, "Reference kind");
        fprintf(output, "%u (%s)\n", (unsigned)entry->info.method_handle.reference_kind,
                method_handle_kind_name(entry->info.method_handle.reference_kind));
        print_ref_line(output, class_file, indentation, "Reference index",
                       entry->info.method_handle.reference_index);
        break;
    case CONSTANT_MethodType:
        print_ref_line(output, class_file, indentation, "Descriptor",
                       entry->info.method_type_index);
        break;
    case CONSTANT_InvokeDynamic:
        print_number_line(output, indentation, "Bootstrap method",
                          entry->info.invoke_dynamic.bootstrap_method_attr_index);
        print_ref_line(output, class_file, indentation, "Name and type",
                       entry->info.invoke_dynamic.name_and_type_index);
        break;
    case CONSTANT_Unusable:
        break;
    }
}

void print_constant_pool(FILE *output, const ClassFile *class_file)
{
    uint16_t i;
    print_section(output, "Constant Pool", class_file->constant_pool_count);
    for (i = 1; i < class_file->constant_pool_count; i++) {
        ConstantTag tag = (ConstantTag)class_file->constant_pool[i].tag;
        if (tag == CONSTANT_Unusable) {
            fprintf(output, "  [%u] (large numeric continued)\n", (unsigned)i);
        } else {
            fprintf(output, "  [%u] CONSTANT_%s_info\n", (unsigned)i, constant_pool_tag_name(tag));
        }
        print_constant_details(output, class_file, i);
    }
}
