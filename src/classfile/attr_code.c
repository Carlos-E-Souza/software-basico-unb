/**
 * @file attr_code.c
 * @brief Leitura do atributo Code.
 */
#include <stdlib.h>
#include <string.h>

#include "classfile/attr_parsers.h"
#include "classfile/attributes.h"

ClassFileStatus attribute_parse_code(ByteReader *reader, const ClassFile *class_file,
                                     unsigned depth, AttributeInfo *attribute,
                                     ClassFileError *error)
{
    CodeAttribute *code;
    const uint8_t *bytes;
    uint16_t length;
    uint16_t i;
    bool ok;

    code = calloc(1, sizeof *code);
    if (code == NULL) {
        return class_file_fail(error, CLASS_FILE_ERROR_MEMORY, byte_reader_offset(reader),
                               "sem memoria para Code");
    }
    attribute->info.code = code;

    if (!byte_reader_read_u2(reader, &code->max_stack) || !byte_reader_read_u2(reader,
                                                                               &code->max_locals) ||
        !byte_reader_read_u4(reader, &code->code_length)) {
        return attribute_too_short(reader, "Code", error);
    }
    if (code->code_length == 0 || code->code_length > 65535u) {
        return class_file_fail(error, CLASS_FILE_ERROR_BAD_ATTRIBUTE,
                               byte_reader_offset(reader) - 4,
                               "code_length invalido (%lu)", (unsigned long)code->code_length);
    }
    if (!byte_reader_read_bytes(reader, code->code_length, &bytes)) {
        return attribute_too_short(reader, "Code (bytecode)", error);
    }
    code->code = malloc(code->code_length);
    if (code->code == NULL) {
        return class_file_fail(error, CLASS_FILE_ERROR_MEMORY, byte_reader_offset(reader),
                               "sem memoria para bytecode");
    }
    memcpy(code->code, bytes, code->code_length);

    if (!byte_reader_read_u2(reader, &length)) {
        return attribute_too_short(reader, "Code (exception_table_length)", error);
    }
    code->exception_table = attribute_alloc_array(length, sizeof(ExceptionTableEntry), &ok);
    if (!ok) {
        return class_file_fail(error, CLASS_FILE_ERROR_MEMORY, byte_reader_offset(reader),
                               "sem memoria para exception_table");
    }
    code->exception_table_length = length;
    for (i = 0; i < length; i++) {
        ExceptionTableEntry *entry = &code->exception_table[i];
        ClassFileStatus status;
        if (!byte_reader_read_u2(reader, &entry->start_pc) ||
            !byte_reader_read_u2(reader, &entry->end_pc) ||
            !byte_reader_read_u2(reader, &entry->handler_pc) ||
            !byte_reader_read_u2(reader, &entry->catch_type)) {
            return attribute_too_short(reader, "Code (exception_table)", error);
        }
        if (entry->start_pc >= entry->end_pc || entry->end_pc > code->code_length ||
            entry->handler_pc >= code->code_length) {
            return class_file_fail(error, CLASS_FILE_ERROR_BAD_ATTRIBUTE,
                                   byte_reader_offset(reader) - 8,
                                   "entrada %u da exception_table fora do codigo", (unsigned)i);
        }
        status = attribute_check_index(class_file, reader, entry->catch_type, CONSTANT_Class, true,
                                       "exception_table.catch_type", error);
        if (status != CLASS_FILE_OK) {
            return status;
        }
    }
    return attributes_parse(reader, class_file, depth + 1, &code->attributes_count,
                            &code->attributes, error);
}
