/**
 * @file attr_metadata.c
 * @brief Leitura dos atributos informativos do `.class` (metadados que não
 *        são o corpo do método) e dos atributos desconhecidos.
 *
 * @details ConstantValue, EnclosingMethod, Signature e SourceFile contêm apenas
 * índices para o pool; Exceptions, InnerClasses, LineNumberTable,
 * LocalVariableTable, LocalVariableTypeTable e BootstrapMethods começam com a
 * quantidade de entradas, seguida de entradas de tamanho fixo. Atributos não
 * reconhecidos são copiados como bytes brutos.
 */
#include <stdlib.h>
#include <string.h>

#include "classfile/attr_parsers.h"
#include "classfile/constant_pool.h"

ClassFileStatus attribute_parse_constant_value(ByteReader *reader, const ClassFile *class_file,
                                               AttributeInfo *attribute, ClassFileError *error)
{
    ConstantTag tag;
    if (!byte_reader_read_u2(reader, &attribute->info.constantvalue_index)) {
        return attribute_too_short(reader, "ConstantValue", error);
    }
    tag = constant_pool_tag(class_file, attribute->info.constantvalue_index);
    if (tag != CONSTANT_Integer && tag != CONSTANT_Float && tag != CONSTANT_Long &&
        tag != CONSTANT_Double && tag != CONSTANT_String) {
        return class_file_fail(error, CLASS_FILE_ERROR_BAD_INDEX, byte_reader_offset(reader),
                               "ConstantValue aponta para #%u (%s), que nao e constante",
                               (unsigned)attribute->info.constantvalue_index,
                               constant_pool_tag_name(tag));
    }
    return CLASS_FILE_OK;
}

ClassFileStatus attribute_parse_enclosing_method(ByteReader *reader, const ClassFile *class_file,
                                                 AttributeInfo *attribute, ClassFileError *error)
{
    ClassFileStatus status;
    if (!byte_reader_read_u2(reader, &attribute->info.enclosing_method.class_index) ||
        !byte_reader_read_u2(reader, &attribute->info.enclosing_method.method_index)) {
        return attribute_too_short(reader, "EnclosingMethod", error);
    }
    status = attribute_check_index(class_file, reader, attribute->info.enclosing_method.class_index,
                                   CONSTANT_Class, false, "EnclosingMethod.class", error);
    if (status != CLASS_FILE_OK) {
        return status;
    }
    return attribute_check_index(class_file, reader, attribute->info.enclosing_method.method_index,
                                 CONSTANT_NameAndType, true, "EnclosingMethod.method", error);
}

ClassFileStatus attribute_parse_utf8_index(ByteReader *reader, const ClassFile *class_file,
                                           const char *what, uint16_t *index,
                                           ClassFileError *error)
{
    if (!byte_reader_read_u2(reader, index)) {
        return attribute_too_short(reader, what, error);
    }
    return attribute_check_index(class_file, reader, *index, CONSTANT_Utf8, false, what, error);
}

ClassFileStatus attribute_parse_unknown(ByteReader *reader, AttributeInfo *attribute,
                                        ClassFileError *error)
{
    const uint8_t *bytes;
    if (attribute->attribute_length == 0) {
        return CLASS_FILE_OK;
    }
    if (!byte_reader_read_bytes(reader, attribute->attribute_length, &bytes)) {
        return attribute_too_short(reader, "desconhecido", error);
    }
    attribute->info.raw_bytes = malloc(attribute->attribute_length);
    if (attribute->info.raw_bytes == NULL) {
        return class_file_fail(error, CLASS_FILE_ERROR_MEMORY, byte_reader_offset(reader),
                               "sem memoria para atributo");
    }
    memcpy(attribute->info.raw_bytes, bytes, attribute->attribute_length);
    return CLASS_FILE_OK;
}

ClassFileStatus attribute_parse_index_list(ByteReader *reader, const ClassFile *class_file,
                                           ConstantTag tag, const char *what,
                                           uint16_t *count, uint16_t **indexes,
                                           ClassFileError *error)
{
    uint16_t index_count, i;
    bool ok;
    if (!byte_reader_read_u2(reader, &index_count)) {
        return attribute_too_short(reader, what, error);
    }
    *indexes = attribute_alloc_array(index_count, sizeof(uint16_t), &ok);
    if (!ok) {
        return class_file_fail(error, CLASS_FILE_ERROR_MEMORY, byte_reader_offset(reader),
                               "sem memoria para %s", what);
    }
    *count = index_count;
    for (i = 0; i < index_count; i++) {
        ClassFileStatus status;
        if (!byte_reader_read_u2(reader, &(*indexes)[i])) {
            return attribute_too_short(reader, what, error);
        }
        status = attribute_check_index(class_file, reader, (*indexes)[i], tag, false, what, error);
        if (status != CLASS_FILE_OK) {
            return status;
        }
    }
    return CLASS_FILE_OK;
}

ClassFileStatus attribute_parse_inner_classes(ByteReader *reader, const ClassFile *class_file,
                                              AttributeInfo *attribute, ClassFileError *error)
{
    uint16_t count, i;
    bool ok;
    if (!byte_reader_read_u2(reader, &count)) {
        return attribute_too_short(reader, "InnerClasses", error);
    }
    attribute->info.inner_classes.classes = attribute_alloc_array(count, sizeof(InnerClassEntry),
                                                                  &ok);
    if (!ok) {
        return class_file_fail(error, CLASS_FILE_ERROR_MEMORY, byte_reader_offset(reader),
                               "sem memoria para InnerClasses");
    }
    attribute->info.inner_classes.number_of_classes = count;
    for (i = 0; i < count; i++) {
        InnerClassEntry *entry = &attribute->info.inner_classes.classes[i];
        ClassFileStatus status;
        if (!byte_reader_read_u2(reader, &entry->inner_class_info_index) ||
            !byte_reader_read_u2(reader, &entry->outer_class_info_index) ||
            !byte_reader_read_u2(reader, &entry->inner_name_index) ||
            !byte_reader_read_u2(reader, &entry->inner_class_access_flags)) {
            return attribute_too_short(reader, "InnerClasses", error);
        }
        status = attribute_check_index(class_file, reader, entry->inner_class_info_index,
                                       CONSTANT_Class,
                                       false, "InnerClasses.inner_class", error);
        if (status == CLASS_FILE_OK) {
            status = attribute_check_index(class_file, reader, entry->outer_class_info_index,
                                           CONSTANT_Class,
                                           true, "InnerClasses.outer_class", error);
        }
        if (status == CLASS_FILE_OK) {
            status = attribute_check_index(class_file, reader, entry->inner_name_index,
                                           CONSTANT_Utf8, true,
                                           "InnerClasses.inner_name", error);
        }
        if (status != CLASS_FILE_OK) {
            return status;
        }
    }
    return CLASS_FILE_OK;
}

ClassFileStatus attribute_parse_line_numbers(ByteReader *reader, AttributeInfo *attribute,
                                             ClassFileError *error)
{
    uint16_t count, i;
    bool ok;
    if (!byte_reader_read_u2(reader, &count)) {
        return attribute_too_short(reader, "LineNumberTable", error);
    }
    attribute->info.line_numbers.line_number_table =
        attribute_alloc_array(count, sizeof(LineNumberEntry), &ok);
    if (!ok) {
        return class_file_fail(error, CLASS_FILE_ERROR_MEMORY, byte_reader_offset(reader),
                               "sem memoria para LineNumberTable");
    }
    attribute->info.line_numbers.line_number_table_length = count;
    for (i = 0; i < count; i++) {
        LineNumberEntry *entry = &attribute->info.line_numbers.line_number_table[i];
        if (!byte_reader_read_u2(reader, &entry->start_pc) ||
            !byte_reader_read_u2(reader, &entry->line_number)) {
            return attribute_too_short(reader, "LineNumberTable", error);
        }
    }
    return CLASS_FILE_OK;
}

ClassFileStatus attribute_parse_local_variables(ByteReader *reader, const ClassFile *class_file,
                                                AttributeInfo *attribute, ClassFileError *error)
{
    uint16_t count, i;
    bool ok;
    if (!byte_reader_read_u2(reader, &count)) {
        return attribute_too_short(reader, "LocalVariableTable", error);
    }
    attribute->info.local_variables.local_variable_table =
        attribute_alloc_array(count, sizeof(LocalVariableEntry), &ok);
    if (!ok) {
        return class_file_fail(error, CLASS_FILE_ERROR_MEMORY, byte_reader_offset(reader),
                               "sem memoria para LocalVariableTable");
    }
    attribute->info.local_variables.local_variable_table_length = count;
    for (i = 0; i < count; i++) {
        LocalVariableEntry *entry = &attribute->info.local_variables.local_variable_table[i];
        ClassFileStatus status;
        if (!byte_reader_read_u2(reader, &entry->start_pc) ||
            !byte_reader_read_u2(reader, &entry->length) ||
            !byte_reader_read_u2(reader, &entry->name_index) ||
            !byte_reader_read_u2(reader, &entry->descriptor_index) ||
            !byte_reader_read_u2(reader, &entry->index)) {
            return attribute_too_short(reader, "LocalVariableTable", error);
        }
        status = attribute_check_index(class_file, reader, entry->name_index, CONSTANT_Utf8, false,
                                       "LocalVariableTable.name", error);
        if (status == CLASS_FILE_OK) {
            status = attribute_check_index(class_file, reader, entry->descriptor_index,
                                           CONSTANT_Utf8, false,
                                           "LocalVariableTable.descriptor", error);
        }
        if (status != CLASS_FILE_OK) {
            return status;
        }
    }
    return CLASS_FILE_OK;
}

ClassFileStatus attribute_parse_bootstrap_methods(ByteReader *reader, const ClassFile *class_file,
                                                  AttributeInfo *attribute, ClassFileError *error)
{
    uint16_t count, i, j;
    bool ok;
    if (!byte_reader_read_u2(reader, &count)) {
        return attribute_too_short(reader, "BootstrapMethods", error);
    }
    attribute->info.bootstrap.bootstrap_methods =
        attribute_alloc_array(count, sizeof(BootstrapMethod), &ok);
    if (!ok) {
        return class_file_fail(error, CLASS_FILE_ERROR_MEMORY, byte_reader_offset(reader),
                               "sem memoria para BootstrapMethods");
    }
    attribute->info.bootstrap.num_bootstrap_methods = count;
    for (i = 0; i < count; i++) {
        BootstrapMethod *bootstrap_method = &attribute->info.bootstrap.bootstrap_methods[i];
        uint16_t argc;
        ClassFileStatus status;
        if (!byte_reader_read_u2(reader, &bootstrap_method->bootstrap_method_ref) ||
            !byte_reader_read_u2(reader, &argc)) {
            return attribute_too_short(reader, "BootstrapMethods", error);
        }
        status = attribute_check_index(class_file, reader, bootstrap_method->bootstrap_method_ref,
                                       CONSTANT_MethodHandle,
                                       false, "BootstrapMethods.bootstrap_method_ref", error);
        if (status != CLASS_FILE_OK) {
            return status;
        }
        bootstrap_method->bootstrap_arguments = attribute_alloc_array(argc, sizeof(uint16_t), &ok);
        if (!ok) {
            return class_file_fail(error, CLASS_FILE_ERROR_MEMORY, byte_reader_offset(reader),
                                   "sem memoria para BootstrapMethods");
        }
        bootstrap_method->num_bootstrap_arguments = argc;
        for (j = 0; j < argc; j++) {
            if (!byte_reader_read_u2(reader, &bootstrap_method->bootstrap_arguments[j])) {
                return attribute_too_short(reader, "BootstrapMethods", error);
            }
            if (constant_pool_tag(class_file,
                                  bootstrap_method->bootstrap_arguments[j]) == CONSTANT_Unusable) {
                return class_file_fail(error, CLASS_FILE_ERROR_BAD_INDEX,
                                       byte_reader_offset(reader) - 2,
                                       "argumento de bootstrap #%u invalido",
                                       (unsigned)bootstrap_method->bootstrap_arguments[j]);
            }
        }
    }
    return CLASS_FILE_OK;
}
