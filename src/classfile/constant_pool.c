/**
 * @file constant_pool.c
 * @brief Leitura e liberação do pool de constantes.
 *
 * @details As funções de consulta ficam em cp_query.c; cada consulta confere
 * o índice e a tag com constant_pool_check().
 */
#include <stdlib.h>
#include <string.h>

#include "classfile/constant_pool.h"
#include "common/mutf8.h"

/** @brief Lê o conteúdo de uma entrada `CONSTANT_Utf8`. */
static ClassFileStatus parse_utf8(ByteReader *reader, ConstantPoolEntry *entry, uint16_t index,
                                  ClassFileError *error)
{
    uint16_t length;
    const uint8_t *bytes;
    size_t start = byte_reader_offset(reader);

    if (!byte_reader_read_u2(reader, &length) ||
        !byte_reader_read_bytes(reader, length, &bytes)) {
        return class_file_fail(error, CLASS_FILE_ERROR_TRUNCATED, byte_reader_offset(reader),
                               "Utf8 #%u truncado", (unsigned)index);
    }
    if (!mutf8_is_valid(bytes, length)) {
        return class_file_fail(error, CLASS_FILE_ERROR_BAD_CONSTANT, start,
                               "Utf8 #%u nao e UTF-8 modificado valido", (unsigned)index);
    }
    entry->info.utf8.bytes = malloc((size_t)length + 1u);
    if (entry->info.utf8.bytes == NULL) {
        return class_file_fail(error, CLASS_FILE_ERROR_MEMORY, start, "sem memoria para Utf8 #%u",
                               (unsigned)index);
    }
    if (length > 0) {
        memcpy(entry->info.utf8.bytes, bytes, length);
    }
    entry->info.utf8.bytes[length] = '\0';
    entry->info.utf8.length = length;
    return CLASS_FILE_OK;
}

/** @brief Lê o conteúdo de uma entrada do pool conforme sua tag. */
static ClassFileStatus parse_entry(ByteReader *reader, ConstantPoolEntry *entry, uint16_t index,
                                   ClassFileError *error)
{
    bool ok;
    switch ((ConstantTag)entry->tag) {
    case CONSTANT_Utf8:
        return parse_utf8(reader, entry, index, error);
    case CONSTANT_Integer:
        ok = byte_reader_read_u4(reader, &entry->info.integer_bytes);
        break;
    case CONSTANT_Float:
        ok = byte_reader_read_u4(reader, &entry->info.float_bytes);
        break;
    case CONSTANT_Long:
    case CONSTANT_Double:
        ok = byte_reader_read_u4(reader, &entry->info.long_or_double.high_bytes) &&
             byte_reader_read_u4(reader, &entry->info.long_or_double.low_bytes);
        break;
    case CONSTANT_Class:
        ok = byte_reader_read_u2(reader, &entry->info.class_name_index);
        break;
    case CONSTANT_String:
        ok = byte_reader_read_u2(reader, &entry->info.string_index);
        break;
    case CONSTANT_Fieldref:
    case CONSTANT_Methodref:
    case CONSTANT_InterfaceMethodref:
        ok = byte_reader_read_u2(reader, &entry->info.member_ref.class_index) &&
             byte_reader_read_u2(reader, &entry->info.member_ref.name_and_type_index);
        break;
    case CONSTANT_NameAndType:
        ok = byte_reader_read_u2(reader, &entry->info.name_and_type.name_index) &&
             byte_reader_read_u2(reader, &entry->info.name_and_type.descriptor_index);
        break;
    case CONSTANT_MethodHandle:
        ok = byte_reader_read_u1(reader, &entry->info.method_handle.reference_kind) &&
             byte_reader_read_u2(reader, &entry->info.method_handle.reference_index);
        break;
    case CONSTANT_MethodType:
        ok = byte_reader_read_u2(reader, &entry->info.method_type_index);
        break;
    case CONSTANT_InvokeDynamic:
        ok = byte_reader_read_u2(reader,
                                 &entry->info.invoke_dynamic.bootstrap_method_attr_index) &&
             byte_reader_read_u2(reader, &entry->info.invoke_dynamic.name_and_type_index);
        break;
    default:
        return class_file_fail(error, CLASS_FILE_ERROR_BAD_CONSTANT, byte_reader_offset(reader) - 1,
                               "tag %u desconhecida na constante #%u",
                               (unsigned)entry->tag, (unsigned)index);
    }
    if (!ok) {
        return class_file_fail(error, CLASS_FILE_ERROR_TRUNCATED, byte_reader_offset(reader),
                               "constante #%u (%s) truncada", (unsigned)index,
                               constant_pool_tag_name((ConstantTag)entry->tag));
    }
    return CLASS_FILE_OK;
}

ClassFileStatus constant_pool_parse(ByteReader *reader, ClassFile *class_file,
                                    ClassFileError *error)
{
    uint16_t count;
    uint16_t i;

    if (!byte_reader_read_u2(reader, &count)) {
        return class_file_fail(error, CLASS_FILE_ERROR_TRUNCATED, byte_reader_offset(reader),
                               "constant_pool_count ausente");
    }
    if (count == 0) {
        return class_file_fail(error, CLASS_FILE_ERROR_BAD_CONSTANT, byte_reader_offset(reader) - 2,
                               "constant_pool_count nao pode ser 0");
    }
    class_file->constant_pool = calloc(count, sizeof(ConstantPoolEntry));
    if (class_file->constant_pool == NULL) {
        return class_file_fail(error, CLASS_FILE_ERROR_MEMORY, byte_reader_offset(reader),
                               "sem memoria para o pool de constantes");
    }
    class_file->constant_pool_count = count;

    for (i = 1; i < count; i++) {
        ConstantPoolEntry *entry = &class_file->constant_pool[i];
        ClassFileStatus status;
        if (!byte_reader_read_u1(reader, &entry->tag)) {
            return class_file_fail(error, CLASS_FILE_ERROR_TRUNCATED, byte_reader_offset(reader),
                                   "tag da constante #%u ausente", (unsigned)i);
        }
        status = parse_entry(reader, entry, i, error);
        if (status != CLASS_FILE_OK) {
            return status; /* a entrada parcial é liberada por constant_pool_free() */
        }
        if (entry->tag == CONSTANT_Long || entry->tag == CONSTANT_Double) {
            if (i + 1 >= count) {
                return class_file_fail(error, CLASS_FILE_ERROR_BAD_CONSTANT,
                                       byte_reader_offset(reader),
                                       "constante #%u (%s) ocupa 2 posicoes mas e a ultima",
                                       (unsigned)i,
                                       constant_pool_tag_name((ConstantTag)entry->tag));
            }
            i++; /* a próxima posição fica CONSTANT_Unusable */
        }
    }
    return CLASS_FILE_OK;
}

void constant_pool_free(ClassFile *class_file)
{
    uint16_t i;
    if (class_file->constant_pool == NULL) {
        return;
    }
    for (i = 1; i < class_file->constant_pool_count; i++) {
        if (class_file->constant_pool[i].tag == CONSTANT_Utf8) {
            free(class_file->constant_pool[i].info.utf8.bytes);
        }
    }
    free(class_file->constant_pool);
    class_file->constant_pool = NULL;
    class_file->constant_pool_count = 0;
}
