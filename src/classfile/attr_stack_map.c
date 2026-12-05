/**
 * @file attr_stack_map.c
 * @brief Leitura do atributo StackMapTable.
 *
 * @details Os quadros, em qualquer uma de suas formas compactas, são normalizados
 * na estrutura #StackMapFrame.
 */
#include "classfile/attr_parsers.h"
#include "classfile/constant_pool.h"

/** @brief Lê um `verification_type_info` do StackMapTable. */
static ClassFileStatus parse_verification_type(ByteReader *reader, const ClassFile *class_file,
                                               VerificationTypeInfo *info,
                                               ClassFileError *error)
{
    if (!byte_reader_read_u1(reader, &info->tag)) {
        return attribute_too_short(reader, "StackMapTable", error);
    }
    if (info->tag > ITEM_Uninitialized) {
        return class_file_fail(error, CLASS_FILE_ERROR_BAD_ATTRIBUTE,
                               byte_reader_offset(reader) - 1,
                               "verification_type_info com tag invalida (%u)",
                               (unsigned)info->tag);
    }
    if (info->tag == ITEM_Object || info->tag == ITEM_Uninitialized) {
        if (!byte_reader_read_u2(reader, &info->value)) {
            return attribute_too_short(reader, "StackMapTable", error);
        }
        if (info->tag == ITEM_Object) {
            return attribute_check_index(class_file, reader, info->value, CONSTANT_Class, false,
                                         "StackMapTable Object", error);
        }
    }
    return CLASS_FILE_OK;
}

/**
 * @brief Lê um vetor de `verification_type_info` (gravado em @p types antes da leitura, para
 *        ser liberado mesmo com erro).
 */
static ClassFileStatus parse_verification_list(ByteReader *reader, const ClassFile *class_file,
                                               uint16_t count, VerificationTypeInfo **types,
                                               ClassFileError *error)
{
    uint16_t i;
    bool ok;
    *types = attribute_alloc_array(count, sizeof(VerificationTypeInfo), &ok);
    if (!ok) {
        return class_file_fail(error, CLASS_FILE_ERROR_MEMORY, byte_reader_offset(reader),
                               "sem memoria para StackMapTable");
    }
    for (i = 0; i < count; i++) {
        ClassFileStatus status = parse_verification_type(reader, class_file, &(*types)[i], error);
        if (status != CLASS_FILE_OK) {
            return status;
        }
    }
    return CLASS_FILE_OK;
}

/**
 * @brief Lê um quadro (`stack_map_frame`) e o normaliza em #StackMapFrame; a forma vem da
 *        faixa de `frame_type` (128–246 são reservados).
 */
static ClassFileStatus parse_stack_map_frame(ByteReader *reader, const ClassFile *class_file,
                                             StackMapFrame *frame, ClassFileError *error)
{
    uint8_t type;
    uint16_t count;
    ClassFileStatus status;

    if (!byte_reader_read_u1(reader, &type)) {
        return attribute_too_short(reader, "StackMapTable", error);
    }
    frame->frame_type = type;

    if (type <= 63) {
        frame->offset_delta = type;
        return CLASS_FILE_OK;
    }
    if (type <= 127) {
        frame->offset_delta = (uint16_t)(type - 64);
        frame->number_of_stack_items = 1;
        return parse_verification_list(reader, class_file, 1, &frame->stack, error);
    }
    if (type <= 246) {
        return class_file_fail(error, CLASS_FILE_ERROR_BAD_ATTRIBUTE,
                               byte_reader_offset(reader) - 1,
                               "frame_type reservado (%u) no StackMapTable", (unsigned)type);
    }
    if (!byte_reader_read_u2(reader, &frame->offset_delta)) {
        return attribute_too_short(reader, "StackMapTable", error);
    }
    if (type == 247) {
        frame->number_of_stack_items = 1;
        return parse_verification_list(reader, class_file, 1, &frame->stack, error);
    }
    if (type <= 251) {
        return CLASS_FILE_OK; /* chop ou same_frame_extended */
    }
    if (type <= 254) {
        frame->number_of_locals = (uint16_t)(type - 251);
        return parse_verification_list(reader, class_file, frame->number_of_locals,
                                       &frame->locals, error);
    }
    /* 255: full_frame */
    if (!byte_reader_read_u2(reader, &count)) {
        return attribute_too_short(reader, "StackMapTable", error);
    }
    status = parse_verification_list(reader, class_file, count, &frame->locals, error);
    frame->number_of_locals = (frame->locals != NULL) ? count : 0;
    if (status != CLASS_FILE_OK) {
        return status;
    }
    if (!byte_reader_read_u2(reader, &count)) {
        return attribute_too_short(reader, "StackMapTable", error);
    }
    status = parse_verification_list(reader, class_file, count, &frame->stack, error);
    frame->number_of_stack_items = (frame->stack != NULL) ? count : 0;
    return status;
}

ClassFileStatus attribute_parse_stack_map_table(ByteReader *reader, const ClassFile *class_file,
                                                AttributeInfo *attribute, ClassFileError *error)
{
    uint16_t count, i;
    bool ok;
    if (!byte_reader_read_u2(reader, &count)) {
        return attribute_too_short(reader, "StackMapTable", error);
    }
    attribute->info.stack_map_table.entries = attribute_alloc_array(count, sizeof(StackMapFrame),
                                                                    &ok);
    if (!ok) {
        return class_file_fail(error, CLASS_FILE_ERROR_MEMORY, byte_reader_offset(reader),
                               "sem memoria para StackMapTable");
    }
    attribute->info.stack_map_table.number_of_entries = count;
    for (i = 0; i < count; i++) {
        ClassFileStatus status = parse_stack_map_frame(
            reader, class_file, &attribute->info.stack_map_table.entries[i], error);
        if (status != CLASS_FILE_OK) {
            return status;
        }
    }
    return CLASS_FILE_OK;
}
