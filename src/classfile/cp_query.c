/**
 * @file cp_query.c
 * @brief Consultas seguras ao pool de constantes (`constant_pool_check`,
 *        `constant_pool_tag`, `constant_pool_get_*`).
 *
 * @details Todas as funções aceitam qualquer índice: um índice fora dos
 * limites ou com tag diferente da esperada resulta em NULL/`false`.
 */
#include <string.h>

#include "classfile/constant_pool.h"

bool constant_pool_check(const ClassFile *class_file, uint16_t index, ConstantTag entry_tag)
{
    return index >= 1 && index < class_file->constant_pool_count &&
           class_file->constant_pool[index].tag == (uint8_t)entry_tag;
}

ConstantTag constant_pool_tag(const ClassFile *class_file, uint16_t index)
{
    if (index == 0 || index >= class_file->constant_pool_count) {
        return CONSTANT_Unusable;
    }
    return (ConstantTag)class_file->constant_pool[index].tag;
}

const char *constant_pool_tag_name(ConstantTag entry_tag)
{
    switch (entry_tag) {
    case CONSTANT_Unusable:           return "(inutilizavel)";
    case CONSTANT_Utf8:               return "Utf8";
    case CONSTANT_Integer:            return "Integer";
    case CONSTANT_Float:              return "Float";
    case CONSTANT_Long:               return "Long";
    case CONSTANT_Double:             return "Double";
    case CONSTANT_Class:              return "Class";
    case CONSTANT_String:             return "String";
    case CONSTANT_Fieldref:           return "Fieldref";
    case CONSTANT_Methodref:          return "Methodref";
    case CONSTANT_InterfaceMethodref: return "InterfaceMethodref";
    case CONSTANT_NameAndType:        return "NameAndType";
    case CONSTANT_MethodHandle:       return "MethodHandle";
    case CONSTANT_MethodType:         return "MethodType";
    case CONSTANT_InvokeDynamic:      return "InvokeDynamic";
    }
    return "Desconhecida";
}

const char *constant_pool_get_utf8(const ClassFile *class_file, uint16_t index)
{
    if (!constant_pool_check(class_file, index, CONSTANT_Utf8)) {
        return NULL;
    }
    return class_file->constant_pool[index].info.utf8.bytes;
}

const char *constant_pool_get_class_name(const ClassFile *class_file, uint16_t index)
{
    if (!constant_pool_check(class_file, index, CONSTANT_Class)) {
        return NULL;
    }
    return constant_pool_get_utf8(class_file,
                                  class_file->constant_pool[index].info.class_name_index);
}

const char *constant_pool_get_string(const ClassFile *class_file, uint16_t index)
{
    if (!constant_pool_check(class_file, index, CONSTANT_String)) {
        return NULL;
    }
    return constant_pool_get_utf8(class_file, class_file->constant_pool[index].info.string_index);
}

bool constant_pool_get_name_and_type(const ClassFile *class_file, uint16_t index,
                                     const char **name, const char **descriptor)
{
    const ConstantNameAndType *name_and_type;
    if (!constant_pool_check(class_file, index, CONSTANT_NameAndType)) {
        return false;
    }
    name_and_type = &class_file->constant_pool[index].info.name_and_type;
    *name = constant_pool_get_utf8(class_file, name_and_type->name_index);
    *descriptor = constant_pool_get_utf8(class_file, name_and_type->descriptor_index);
    return *name != NULL && *descriptor != NULL;
}

bool constant_pool_get_member_ref(const ClassFile *class_file, uint16_t index,
                                  const char **class_name, const char **name,
                                  const char **descriptor)
{
    ConstantTag entry_tag = constant_pool_tag(class_file, index);
    const ConstantMemberRef *member_ref;
    if (entry_tag != CONSTANT_Fieldref && entry_tag != CONSTANT_Methodref &&
        entry_tag != CONSTANT_InterfaceMethodref) {
        return false;
    }
    member_ref = &class_file->constant_pool[index].info.member_ref;
    *class_name = constant_pool_get_class_name(class_file, member_ref->class_index);
    return *class_name != NULL &&
           constant_pool_get_name_and_type(class_file, member_ref->name_and_type_index, name,
                                           descriptor);
}

bool constant_pool_get_int(const ClassFile *class_file, uint16_t index, int32_t *value)
{
    uint32_t bits;
    if (!constant_pool_check(class_file, index, CONSTANT_Integer)) {
        return false;
    }
    bits = class_file->constant_pool[index].info.integer_bytes;
    memcpy(value, &bits, sizeof bits); /* complemento de dois */
    return true;
}

bool constant_pool_get_float(const ClassFile *class_file, uint16_t index, float *value)
{
    uint32_t bits;
    if (!constant_pool_check(class_file, index, CONSTANT_Float)) {
        return false;
    }
    bits = class_file->constant_pool[index].info.float_bytes;
    memcpy(value, &bits, sizeof bits);
    return true;
}

bool constant_pool_get_long(const ClassFile *class_file, uint16_t index, int64_t *value)
{
    const ConstantLongOrDouble *constant;
    uint64_t bits;
    if (!constant_pool_check(class_file, index, CONSTANT_Long)) {
        return false;
    }
    constant = &class_file->constant_pool[index].info.long_or_double;
    bits = ((uint64_t)constant->high_bytes << 32) | (uint64_t)constant->low_bytes;
    memcpy(value, &bits, sizeof bits);
    return true;
}

bool constant_pool_get_double(const ClassFile *class_file, uint16_t index, double *value)
{
    const ConstantLongOrDouble *constant;
    uint64_t bits;
    if (!constant_pool_check(class_file, index, CONSTANT_Double)) {
        return false;
    }
    constant = &class_file->constant_pool[index].info.long_or_double;
    bits = ((uint64_t)constant->high_bytes << 32) | (uint64_t)constant->low_bytes;
    memcpy(value, &bits, sizeof bits);
    return true;
}
