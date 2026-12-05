/**
 * @file attributes.c
 * @brief Leitura genérica de atributos: cabeçalho, sub-leitor, despacho por
 *        tipo e os utilitários (erro, validação de índice, alocação) usados
 *        por todos os leitores de atributo.
 *
 * @details Cada tipo de atributo tem sua função `attribute_parse_*` (distribuídas
 * nos arquivos `attr_*.c`, veja attr_parsers.h), que lê o conteúdo a partir
 * de um sub-leitor limitado a `attribute_length` bytes. Se o conteúdo for
 * menor que o declarado, a leitura falha no sub-leitor e o erro é
 * #CLASS_FILE_ERROR_BAD_ATTRIBUTE; se sobrarem bytes, também.
 */
#include <stdlib.h>
#include <string.h>

#include "classfile/attr_parsers.h"
#include "classfile/attributes.h"
#include "classfile/constant_pool.h"

ClassFileStatus attribute_too_short(const ByteReader *reader, const char *what,
                                    ClassFileError *error)
{
    return class_file_fail(error, CLASS_FILE_ERROR_BAD_ATTRIBUTE, byte_reader_offset(reader),
                           "atributo %s menor que attribute_length indica", what);
}

ClassFileStatus attribute_check_index(const ClassFile *class_file, const ByteReader *reader,
                                      uint16_t index, ConstantTag tag, bool allow_zero,
                                      const char *what, ClassFileError *error)
{
    if ((allow_zero && index == 0) || constant_pool_check(class_file, index, tag)) {
        return CLASS_FILE_OK;
    }
    return class_file_fail(error, CLASS_FILE_ERROR_BAD_INDEX, byte_reader_offset(reader),
                           "%s: indice #%u deveria ser %s", what, (unsigned)index,
                           constant_pool_tag_name(tag));
}

void *attribute_alloc_array(size_t count, size_t size, bool *ok)
{
    void *array;
    if (count == 0) {
        *ok = true;
        return NULL;
    }
    array = calloc(count, size);
    *ok = (array != NULL);
    return array;
}

/** @brief Associação entre nome e tipo de atributo. */
typedef struct AttributeName {
    const char *name;   /**< Nome na especificação. */
    AttributeKind kind; /**< Tipo correspondente. */
} AttributeName;

/** @brief Tabela dos atributos reconhecidos. */
static const AttributeName ATTRIBUTE_NAMES[] = {
    {"ConstantValue", ATTRIBUTE_CONSTANT_VALUE},
    {"Code", ATTRIBUTE_CODE},
    {"StackMapTable", ATTRIBUTE_STACK_MAP_TABLE},
    {"Exceptions", ATTRIBUTE_EXCEPTIONS},
    {"InnerClasses", ATTRIBUTE_INNER_CLASSES},
    {"EnclosingMethod", ATTRIBUTE_ENCLOSING_METHOD},
    {"Synthetic", ATTRIBUTE_SYNTHETIC},
    {"Signature", ATTRIBUTE_SIGNATURE},
    {"SourceFile", ATTRIBUTE_SOURCE_FILE},
    {"LineNumberTable", ATTRIBUTE_LINE_NUMBER_TABLE},
    {"LocalVariableTable", ATTRIBUTE_LOCAL_VARIABLE_TABLE},
    {"LocalVariableTypeTable", ATTRIBUTE_LOCAL_VARIABLE_TYPE_TABLE},
    {"Deprecated", ATTRIBUTE_DEPRECATED},
    {"BootstrapMethods", ATTRIBUTE_BOOTSTRAP_METHODS},
};

/** @brief Converte o nome de um atributo no tipo correspondente. */
static AttributeKind attribute_kind_from_name(const char *name)
{
    size_t i;
    for (i = 0; i < sizeof ATTRIBUTE_NAMES / sizeof ATTRIBUTE_NAMES[0]; i++) {
        if (strcmp(ATTRIBUTE_NAMES[i].name, name) == 0) {
            return ATTRIBUTE_NAMES[i].kind;
        }
    }
    return ATTRIBUTE_UNKNOWN;
}

const AttributeInfo *attribute_find(const AttributeInfo *attributes,
                                    uint16_t count, AttributeKind kind)
{
    uint16_t i;
    for (i = 0; i < count; i++) {
        if (attributes[i].kind == kind) {
            return &attributes[i];
        }
    }
    return NULL;
}

/** @brief Interpreta o conteúdo de um atributo conforme seu tipo. */
static ClassFileStatus parse_attribute_body(ByteReader *reader, const ClassFile *class_file,
                                            unsigned depth, AttributeInfo *attribute,
                                            ClassFileError *error)
{
    switch (attribute->kind) {
    case ATTRIBUTE_CONSTANT_VALUE:
        return attribute_parse_constant_value(reader, class_file, attribute, error);
    case ATTRIBUTE_CODE:
        return attribute_parse_code(reader, class_file, depth, attribute, error);
    case ATTRIBUTE_STACK_MAP_TABLE:
        return attribute_parse_stack_map_table(reader, class_file, attribute, error);
    case ATTRIBUTE_EXCEPTIONS:
        return attribute_parse_index_list(reader, class_file, CONSTANT_Class, "Exceptions",
                                          &attribute->info.exceptions.number_of_exceptions,
                                          &attribute->info.exceptions.exception_index_table, error);
    case ATTRIBUTE_INNER_CLASSES:
        return attribute_parse_inner_classes(reader, class_file, attribute, error);
    case ATTRIBUTE_ENCLOSING_METHOD:
        return attribute_parse_enclosing_method(reader, class_file, attribute, error);
    case ATTRIBUTE_SIGNATURE:
        return attribute_parse_utf8_index(reader, class_file, "Signature",
                                          &attribute->info.signature_index, error);
    case ATTRIBUTE_SOURCE_FILE:
        return attribute_parse_utf8_index(reader, class_file, "SourceFile",
                                          &attribute->info.sourcefile_index, error);
    case ATTRIBUTE_LINE_NUMBER_TABLE:
        return attribute_parse_line_numbers(reader, attribute, error);
    case ATTRIBUTE_LOCAL_VARIABLE_TABLE:
    case ATTRIBUTE_LOCAL_VARIABLE_TYPE_TABLE:
        return attribute_parse_local_variables(reader, class_file, attribute, error);
    case ATTRIBUTE_BOOTSTRAP_METHODS:
        return attribute_parse_bootstrap_methods(reader, class_file, attribute, error);
    case ATTRIBUTE_SYNTHETIC:
    case ATTRIBUTE_DEPRECATED:
        return CLASS_FILE_OK;
    case ATTRIBUTE_UNKNOWN:
        break;
    }
    return attribute_parse_unknown(reader, attribute, error);
}

/** @brief Lê um atributo completo (cabeçalho + conteúdo). */
static ClassFileStatus parse_attribute(ByteReader *reader, const ClassFile *class_file,
                                       unsigned depth, AttributeInfo *attribute,
                                       ClassFileError *error)
{
    ByteReader sub_reader;
    const char *name;
    ClassFileStatus status;

    if (!byte_reader_read_u2(reader, &attribute->attribute_name_index) ||
        !byte_reader_read_u4(reader, &attribute->attribute_length)) {
        return class_file_fail(error, CLASS_FILE_ERROR_TRUNCATED, byte_reader_offset(reader),
                               "cabecalho de atributo truncado");
    }
    name = constant_pool_get_utf8(class_file, attribute->attribute_name_index);
    if (name == NULL) {
        return class_file_fail(error, CLASS_FILE_ERROR_BAD_INDEX, byte_reader_offset(reader) - 6,
                               "attribute_name_index #%u nao e Utf8",
                               (unsigned)attribute->attribute_name_index);
    }
    if (!byte_reader_sub_reader(reader, attribute->attribute_length, &sub_reader)) {
        return class_file_fail(error, CLASS_FILE_ERROR_TRUNCATED, byte_reader_offset(reader),
                               "atributo %s truncado (%lu bytes declarados, %lu disponiveis)",
                               name, (unsigned long)attribute->attribute_length,
                               (unsigned long)byte_reader_remaining(reader));
    }
    attribute->kind = attribute_kind_from_name(name);
    if (attribute->kind == ATTRIBUTE_CODE && depth > 0) {
        attribute->kind = ATTRIBUTE_UNKNOWN; /* Code dentro de Code não é válido */
    }
    status = parse_attribute_body(&sub_reader, class_file, depth, attribute, error);
    if (status != CLASS_FILE_OK) {
        return status;
    }
    if (byte_reader_remaining(&sub_reader) != 0) {
        return class_file_fail(error, CLASS_FILE_ERROR_BAD_ATTRIBUTE,
                               byte_reader_offset(&sub_reader),
                               "atributo %s tem %lu byte(s) alem do conteudo", name,
                               (unsigned long)byte_reader_remaining(&sub_reader));
    }
    return CLASS_FILE_OK;
}

ClassFileStatus attributes_parse(ByteReader *reader, const ClassFile *class_file,
                                 unsigned depth, uint16_t *count,
                                 AttributeInfo **attributes, ClassFileError *error)
{
    uint16_t attribute_count, i;
    bool ok;

    *count = 0;
    *attributes = NULL;
    if (!byte_reader_read_u2(reader, &attribute_count)) {
        return class_file_fail(error, CLASS_FILE_ERROR_TRUNCATED, byte_reader_offset(reader),
                               "attributes_count ausente");
    }
    *attributes = attribute_alloc_array(attribute_count, sizeof(AttributeInfo), &ok);
    if (!ok) {
        return class_file_fail(error, CLASS_FILE_ERROR_MEMORY, byte_reader_offset(reader),
                               "sem memoria para atributos");
    }
    *count = attribute_count;
    for (i = 0; i < attribute_count; i++) {
        ClassFileStatus status = parse_attribute(reader, class_file, depth, &(*attributes)[i],
                                                 error);
        if (status != CLASS_FILE_OK) {
            return status;
        }
    }
    return CLASS_FILE_OK;
}
