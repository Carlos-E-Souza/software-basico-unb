/**
 * @file printer.c
 * @brief Implementação do exibidor das estruturas de um `.class`.
 *
 * @details Este arquivo contém a função pública viewer_print_class() e as
 * seções General Information, Interfaces, Fields e Methods; as demais seções
 * ficam em print_constant_pool.c, print_attributes.c e print_stack_map.c, e
 * os auxiliares de linha (`Rotulo: valor`) em format.c.
 *
 * A saída segue a organização do visualizador jclasslib: informações
 * gerais, pool de constantes, interfaces, campos, métodos e atributos, com os
 * mesmos rótulos. Toda referência ao pool é escrita como
 * `cp_info #n <constante>`, isto é, com o índice do slot e a constante que ele
 * representa. Os textos fixos são escritos sem acentos para que a saída seja
 * legível em qualquer terminal, inclusive no Windows.
 */
#include <inttypes.h>

#include "viewer/printer_internal.h"
#include "viewer/viewer.h"

/** @brief Escreve a seção General Information. */
static void print_general_info(FILE *output, const ClassFile *class_file)
{
    print_section(output, "General Information", -1);
    print_label(output, 2, "Magic");
    fprintf(output, "0x%08" PRIX32 "\n", class_file->magic);
    print_number_line(output, 2, "Minor version", class_file->minor_version);
    print_label(output, 2, "Major version");
    fprintf(output, "%u [%s]\n", (unsigned)class_file->major_version,
            class_file_java_version_name(class_file->major_version));
    print_number_line(output, 2, "Constant pool count", class_file->constant_pool_count);
    print_flags_line(output, 2, class_file->access_flags, FLAGS_CLASS);
    print_ref_line(output, class_file, 2, "This class", class_file->this_class);
    print_ref_line(output, class_file, 2, "Super class", class_file->super_class);
    print_number_line(output, 2, "Interfaces count", class_file->interfaces_count);
    print_number_line(output, 2, "Fields count", class_file->fields_count);
    print_number_line(output, 2, "Methods count", class_file->methods_count);
    print_number_line(output, 2, "Attributes count", class_file->attributes_count);
}

/** @brief Escreve a seção Interfaces. */
static void print_interfaces(FILE *output, const ClassFile *class_file)
{
    uint16_t i;
    print_section(output, "Interfaces", class_file->interfaces_count);
    for (i = 0; i < class_file->interfaces_count; i++) {
        fprintf(output, "  [%u] Interface: ", (unsigned)i);
        print_cp_ref(output, class_file, class_file->interfaces[i]);
        fputc('\n', output);
    }
}

/** @brief Escreve a seção Fields ou Methods. */
static void print_members(FILE *output, const ClassFile *class_file, const char *title,
                          const MemberInfo *members, uint16_t count,
                          FlagContext context)
{
    uint16_t i;
    print_section(output, title, count);
    for (i = 0; i < count; i++) {
        const MemberInfo *member = &members[i];
        if (i > 0) {
            fputc('\n', output);
        }
        fprintf(output, "  [%u] ", (unsigned)i);
        print_constant(output, class_file, member->name_index);
        fputc('\n', output);
        print_ref_line(output, class_file, 8, "Name", member->name_index);
        print_ref_line(output, class_file, 8, "Descriptor", member->descriptor_index);
        print_flags_line(output, 8, member->access_flags, context);
        print_attributes(output, class_file, member->attributes, member->attributes_count, 8);
    }
}

void viewer_print_class(FILE *output, const ClassFile *class_file,
                        const char *source_name)
{
    fputs("==================================================================\n", output);
    fprintf(output, " Arquivo: %s\n", source_name != NULL ? source_name : "(memoria)");
    fputs("==================================================================\n", output);
    print_general_info(output, class_file);
    print_constant_pool(output, class_file);
    print_interfaces(output, class_file);
    print_members(output, class_file, "Fields", class_file->fields,
                  class_file->fields_count, FLAGS_FIELD);
    print_members(output, class_file, "Methods", class_file->methods,
                  class_file->methods_count, FLAGS_METHOD);
    print_section(output, "Attributes", class_file->attributes_count);
    print_attributes(output, class_file, class_file->attributes,
                     class_file->attributes_count, 2);
}
