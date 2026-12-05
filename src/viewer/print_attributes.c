/**
 * @file print_attributes.c
 * @brief Exibição dos atributos (`attribute_info`) e do atributo Code.
 *
 * @details Cada atributo é exibido com as informações genéricas (nome e
 * tamanho) seguidas do conteúdo específico do seu tipo, com os rótulos do
 * jclasslib.
 */
#include "classfile/constant_pool.h"
#include "viewer/disassembler.h"
#include "viewer/printer_internal.h"

/** @brief Quantidade máxima de bytes exibidos de um atributo desconhecido. */
#define RAW_DUMP_LIMIT 256

/**
 * @brief Escreve um atributo Code: limites, bytecode desmontado, tabela de exceções (`any`
 *        quando `catch_type` é 0) e atributos aninhados.
 */
static void print_code(FILE *output, const ClassFile *class_file, const CodeAttribute *code,
                       int indent)
{
    uint16_t i;
    print_number_line(output, indent, "Maximum stack size", code->max_stack);
    print_number_line(output, indent, "Maximum local variables", code->max_locals);
    print_number_line(output, indent, "Code length", code->code_length);
    print_indent(output, indent);
    fputs("Bytecode:\n", output);
    disassemble_code(output, class_file, code, indent + 2);

    print_indent(output, indent);
    fprintf(output, "Exception table (length = %u):\n", (unsigned)code->exception_table_length);
    if (code->exception_table_length > 0) {
        print_indent(output, indent + 2);
        fputs("Nr.  Start PC  End PC  Handler PC  Catch Type\n", output);
    }
    for (i = 0; i < code->exception_table_length; i++) {
        const ExceptionTableEntry *entry = &code->exception_table[i];
        print_indent(output, indent + 2);
        fprintf(output, "%3u  %8u  %6u  %10u  ", (unsigned)i, (unsigned)entry->start_pc,
                (unsigned)entry->end_pc, (unsigned)entry->handler_pc);
        if (entry->catch_type == 0) {
            fputs("cp_info #0 <any>\n", output);
        } else {
            print_cp_ref(output, class_file, entry->catch_type);
            fputc('\n', output);
        }
    }
    print_attributes(output, class_file, code->attributes, code->attributes_count, indent);
}

/**
 * @brief Escreve os bytes brutos de um atributo desconhecido em hexadecimal (16 por linha,
 *        até #RAW_DUMP_LIMIT bytes).
 */
static void print_raw(FILE *output, const AttributeInfo *attribute, int indent)
{
    uint32_t i, count = attribute->attribute_length;
    if (count > RAW_DUMP_LIMIT) {
        count = RAW_DUMP_LIMIT;
    }
    for (i = 0; i < count; i++) {
        if (i % 16 == 0) {
            if (i > 0) {
                fputc('\n', output);
            }
            print_indent(output, indent);
        }
        fprintf(output, "%02X ", (unsigned)attribute->info.raw_bytes[i]);
    }
    if (count > 0) {
        fputc('\n', output);
    }
    if (attribute->attribute_length > count) {
        print_indent(output, indent);
        fprintf(output, "... (%lu bytes omitidos)\n",
                (unsigned long)(attribute->attribute_length - count));
    }
}

/** @brief Escreve as tabelas LocalVariableTable e LocalVariableTypeTable. */
static void print_local_variables(FILE *output, const ClassFile *class_file,
                                  const AttributeInfo *attribute, int indent)
{
    uint16_t i;
    print_indent(output, indent);
    fprintf(output, "Nr.  Start PC  Length  Index  Name / %s\n",
            attribute->kind == ATTRIBUTE_LOCAL_VARIABLE_TABLE ? "Descriptor" : "Signature");
    for (i = 0; i < attribute->info.local_variables.local_variable_table_length; i++) {
        const LocalVariableEntry *entry = &attribute->info.local_variables.local_variable_table[i];
        print_indent(output, indent);
        fprintf(output, "%3u  %8u  %6u  %5u  ", (unsigned)i, (unsigned)entry->start_pc,
                (unsigned)entry->length, (unsigned)entry->index);
        print_cp_ref(output, class_file, entry->name_index);
        fputs("  ", output);
        print_cp_ref(output, class_file, entry->descriptor_index);
        fputc('\n', output);
    }
}

/** @brief Escreve o conteúdo específico de um atributo conforme seu tipo. */
static void print_attribute_body(FILE *output, const ClassFile *class_file,
                                 const AttributeInfo *attribute, int indent)
{
    uint16_t i, j;
    switch (attribute->kind) {
    case ATTRIBUTE_CONSTANT_VALUE:
        print_ref_line(output, class_file, indent, "Constant value index",
                       attribute->info.constantvalue_index);
        break;
    case ATTRIBUTE_CODE:
        print_code(output, class_file, attribute->info.code, indent);
        break;
    case ATTRIBUTE_STACK_MAP_TABLE:
        print_stack_map_table(output, class_file, attribute, indent);
        break;
    case ATTRIBUTE_EXCEPTIONS:
        print_indent(output, indent);
        fputs("Nr.  Exception\n", output);
        for (i = 0; i < attribute->info.exceptions.number_of_exceptions; i++) {
            print_indent(output, indent);
            fprintf(output, "%3u  ", (unsigned)i);
            print_cp_ref(output, class_file, attribute->info.exceptions.exception_index_table[i]);
            fputc('\n', output);
        }
        break;
    case ATTRIBUTE_INNER_CLASSES:
        for (i = 0; i < attribute->info.inner_classes.number_of_classes; i++) {
            const InnerClassEntry *entry = &attribute->info.inner_classes.classes[i];
            print_indent(output, indent);
            fprintf(output, "[%u]\n", (unsigned)i);
            print_ref_line(output, class_file, indent + 4, "Inner class",
                           entry->inner_class_info_index);
            print_ref_line(output, class_file, indent + 4, "Outer class",
                           entry->outer_class_info_index);
            print_ref_line(output, class_file, indent + 4, "Inner name", entry->inner_name_index);
            print_flags_line(output, indent + 4, entry->inner_class_access_flags,
                             FLAGS_INNER_CLASS);
        }
        break;
    case ATTRIBUTE_ENCLOSING_METHOD:
        print_ref_line(output, class_file, indent, "Class index",
                       attribute->info.enclosing_method.class_index);
        print_ref_line(output, class_file, indent, "Method index",
                       attribute->info.enclosing_method.method_index);
        break;
    case ATTRIBUTE_SIGNATURE:
        print_ref_line(output, class_file, indent, "Signature index",
                       attribute->info.signature_index);
        break;
    case ATTRIBUTE_SOURCE_FILE:
        print_ref_line(output, class_file, indent, "Source file name index",
                       attribute->info.sourcefile_index);
        break;
    case ATTRIBUTE_LINE_NUMBER_TABLE:
        print_indent(output, indent);
        fputs("Nr.  Start PC  Line Number\n", output);
        for (i = 0; i < attribute->info.line_numbers.line_number_table_length; i++) {
            const LineNumberEntry *entry = &attribute->info.line_numbers.line_number_table[i];
            print_indent(output, indent);
            fprintf(output, "%3u  %8u  %11u\n", (unsigned)i, (unsigned)entry->start_pc,
                    (unsigned)entry->line_number);
        }
        break;
    case ATTRIBUTE_LOCAL_VARIABLE_TABLE:
    case ATTRIBUTE_LOCAL_VARIABLE_TYPE_TABLE:
        print_local_variables(output, class_file, attribute, indent);
        break;
    case ATTRIBUTE_BOOTSTRAP_METHODS:
        for (i = 0; i < attribute->info.bootstrap.num_bootstrap_methods; i++) {
            const BootstrapMethod *bootstrap_method =
                &attribute->info.bootstrap.bootstrap_methods[i];
            print_indent(output, indent);
            fprintf(output, "[%u] ", (unsigned)i);
            print_cp_ref(output, class_file, bootstrap_method->bootstrap_method_ref);
            fputc('\n', output);
            print_indent(output, indent + 4);
            fputs("Method arguments:\n", output);
            for (j = 0; j < bootstrap_method->num_bootstrap_arguments; j++) {
                print_indent(output, indent + 6);
                print_cp_ref(output, class_file, bootstrap_method->bootstrap_arguments[j]);
                fputc('\n', output);
            }
        }
        break;
    case ATTRIBUTE_SYNTHETIC:
    case ATTRIBUTE_DEPRECATED:
        break;
    case ATTRIBUTE_UNKNOWN:
        print_raw(output, attribute, indent);
        break;
    }
}

void print_attributes(FILE *output, const ClassFile *class_file,
                      const AttributeInfo *attributes, uint16_t count,
                      int indent)
{
    uint16_t i;
    print_number_line(output, indent, "Attributes count", count);
    for (i = 0; i < count; i++) {
        const AttributeInfo *attribute = &attributes[i];
        print_indent(output, indent);
        fprintf(output, "[%u] %s\n", (unsigned)i,
                constant_pool_get_utf8(class_file, attribute->attribute_name_index));
        print_ref_line(output, class_file, indent + 4, "Attribute name index",
                       attribute->attribute_name_index);
        print_number_line(output, indent + 4, "Attribute length", attribute->attribute_length);
        print_attribute_body(output, class_file, attribute, indent + 4);
    }
}
