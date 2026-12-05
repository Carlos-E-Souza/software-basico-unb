/**
 * @file class_file.c
 * @brief Leitura da estrutura principal `ClassFile`: cabeçalho, flags,
 *        interfaces, campos, métodos e atributos da classe.
 */
#include <stdlib.h>

#include "classfile/attributes.h"
#include "classfile/class_file.h"
#include "classfile/constant_pool.h"
#include "common/file_io.h"

const char *class_file_java_version_name(uint16_t major_version)
{
    switch (major_version) {
    case 45: return "Java 1.1";
    case 46: return "Java 1.2";
    case 47: return "Java 1.3";
    case 48: return "Java 1.4";
    case 49: return "Java 5";
    case 50: return "Java 6";
    case 51: return "Java 7";
    case 52: return "Java 8";
    default: return "desconhecida";
    }
}

/** @brief Lê e valida `magic`, `minor_version` e `major_version`. */
static ClassFileStatus parse_header(ByteReader *reader, ClassFile *class_file,
                                    ClassFileError *error)
{
    if (!byte_reader_read_u4(reader, &class_file->magic)) {
        return class_file_fail(error, CLASS_FILE_ERROR_TRUNCATED, byte_reader_offset(reader),
                               "arquivo menor que o numero magico");
    }
    if (class_file->magic != CLASS_FILE_MAGIC) {
        return class_file_fail(error, CLASS_FILE_ERROR_BAD_MAGIC, 0,
                               "numero magico 0x%08lX (esperado 0xCAFEBABE)",
                               (unsigned long)class_file->magic);
    }
    if (!byte_reader_read_u2(reader, &class_file->minor_version) ||
        !byte_reader_read_u2(reader, &class_file->major_version)) {
        return class_file_fail(error, CLASS_FILE_ERROR_TRUNCATED, byte_reader_offset(reader),
                               "versao do arquivo truncada");
    }
    if (class_file->major_version < CLASS_FILE_MIN_MAJOR ||
        class_file->major_version > CLASS_FILE_MAX_MAJOR) {
        return class_file_fail(error, CLASS_FILE_ERROR_UNSUPPORTED_VERSION, 6,
                               "versao %u.%u nao suportada (aceitas: %u a %u, Java 1.1 a 8)",
                               (unsigned)class_file->major_version,
                               (unsigned)class_file->minor_version,
                               (unsigned)CLASS_FILE_MIN_MAJOR, (unsigned)CLASS_FILE_MAX_MAJOR);
    }
    return CLASS_FILE_OK;
}

/** @brief Lê `access_flags`, `this_class`, `super_class` e as interfaces. */
static ClassFileStatus parse_class_info(ByteReader *reader, ClassFile *class_file,
                                        ClassFileError *error)
{
    uint16_t count, i;

    if (!byte_reader_read_u2(reader, &class_file->access_flags) ||
        !byte_reader_read_u2(reader, &class_file->this_class) ||
        !byte_reader_read_u2(reader, &class_file->super_class)) {
        return class_file_fail(error, CLASS_FILE_ERROR_TRUNCATED, byte_reader_offset(reader),
                               "access_flags/this_class/super_class truncados");
    }
    if (!constant_pool_check(class_file, class_file->this_class, CONSTANT_Class)) {
        return class_file_fail(error, CLASS_FILE_ERROR_BAD_INDEX, byte_reader_offset(reader) - 4,
                               "this_class #%u nao e Class", (unsigned)class_file->this_class);
    }
    if (class_file->super_class != 0 &&
        !constant_pool_check(class_file, class_file->super_class, CONSTANT_Class)) {
        return class_file_fail(error, CLASS_FILE_ERROR_BAD_INDEX, byte_reader_offset(reader) - 2,
                               "super_class #%u nao e Class", (unsigned)class_file->super_class);
    }

    if (!byte_reader_read_u2(reader, &count)) {
        return class_file_fail(error, CLASS_FILE_ERROR_TRUNCATED, byte_reader_offset(reader),
                               "interfaces_count ausente");
    }
    if (count > 0) {
        class_file->interfaces = calloc(count, sizeof(uint16_t));
        if (class_file->interfaces == NULL) {
            return class_file_fail(error, CLASS_FILE_ERROR_MEMORY, byte_reader_offset(reader),
                                   "sem memoria para interfaces");
        }
    }
    class_file->interfaces_count = count;
    for (i = 0; i < count; i++) {
        if (!byte_reader_read_u2(reader, &class_file->interfaces[i])) {
            return class_file_fail(error, CLASS_FILE_ERROR_TRUNCATED, byte_reader_offset(reader),
                                   "lista de interfaces truncada");
        }
        if (!constant_pool_check(class_file, class_file->interfaces[i], CONSTANT_Class)) {
            return class_file_fail(error, CLASS_FILE_ERROR_BAD_INDEX,
                                   byte_reader_offset(reader) - 2,
                                   "interface #%u nao e Class",
                                   (unsigned)class_file->interfaces[i]);
        }
    }
    return CLASS_FILE_OK;
}

/**
 * @brief Lê o vetor de campos ou de métodos (`field_info`/`method_info`), gravado em @p members
 *        antes da leitura para ser liberado mesmo com erro.
 */
static ClassFileStatus parse_members(ByteReader *reader, const ClassFile *class_file,
                                     const char *what, uint16_t *count,
                                     MemberInfo **members, ClassFileError *error)
{
    uint16_t member_count, i;

    if (!byte_reader_read_u2(reader, &member_count)) {
        return class_file_fail(error, CLASS_FILE_ERROR_TRUNCATED, byte_reader_offset(reader),
                               "quantidade de %ss ausente", what);
    }
    if (member_count > 0) {
        *members = calloc(member_count, sizeof(MemberInfo));
        if (*members == NULL) {
            return class_file_fail(error, CLASS_FILE_ERROR_MEMORY, byte_reader_offset(reader),
                                   "sem memoria para %ss", what);
        }
    }
    *count = member_count;
    for (i = 0; i < member_count; i++) {
        MemberInfo *member = &(*members)[i];
        ClassFileStatus status;
        if (!byte_reader_read_u2(reader, &member->access_flags) ||
            !byte_reader_read_u2(reader, &member->name_index) ||
            !byte_reader_read_u2(reader, &member->descriptor_index)) {
            return class_file_fail(error, CLASS_FILE_ERROR_TRUNCATED, byte_reader_offset(reader),
                                   "%s %u truncado", what, (unsigned)i);
        }
        if (!constant_pool_check(class_file, member->name_index, CONSTANT_Utf8) ||
            !constant_pool_check(class_file, member->descriptor_index, CONSTANT_Utf8)) {
            return class_file_fail(error, CLASS_FILE_ERROR_BAD_INDEX,
                                   byte_reader_offset(reader) - 4,
                                   "%s %u com nome/descritor que nao e Utf8", what,
                                   (unsigned)i);
        }
        status = attributes_parse(reader, class_file, 0, &member->attributes_count,
                                  &member->attributes, error);
        if (status != CLASS_FILE_OK) {
            return status;
        }
    }
    return CLASS_FILE_OK;
}

/** @brief Executa todas as etapas de leitura sobre uma estrutura já alocada. */
static ClassFileStatus parse_class_file_body(ByteReader *reader, ClassFile *class_file,
                                             ClassFileError *error)
{
    ClassFileStatus status;
    if ((status = parse_header(reader, class_file, error)) != CLASS_FILE_OK ||
        (status = constant_pool_parse(reader, class_file, error)) != CLASS_FILE_OK ||
        (status = parse_class_info(reader, class_file, error)) != CLASS_FILE_OK ||
        (status = parse_members(reader, class_file, "campo", &class_file->fields_count,
                                &class_file->fields, error)) != CLASS_FILE_OK ||
        (status = parse_members(reader, class_file, "metodo", &class_file->methods_count,
                                &class_file->methods, error)) != CLASS_FILE_OK ||
        (status = attributes_parse(reader, class_file, 0, &class_file->attributes_count,
                                   &class_file->attributes, error)) != CLASS_FILE_OK) {
        return status;
    }
    if (byte_reader_remaining(reader) != 0) {
        return class_file_fail(error, CLASS_FILE_ERROR_TRAILING_BYTES, byte_reader_offset(reader),
                               "%lu byte(s) extras apos o fim da classe",
                               (unsigned long)byte_reader_remaining(reader));
    }
    return CLASS_FILE_OK;
}

ClassFileStatus class_file_parse(const uint8_t *data, size_t size, ClassFile **result,
                                 ClassFileError *error)
{
    ByteReader reader;
    ClassFile *class_file;
    ClassFileStatus status;

    *result = NULL;
    if (error != NULL) {
        error->status = CLASS_FILE_OK;
        error->offset = 0;
        error->message[0] = '\0';
    }
    class_file = calloc(1, sizeof *class_file);
    if (class_file == NULL) {
        return class_file_fail(error, CLASS_FILE_ERROR_MEMORY, 0, "sem memoria para ClassFile");
    }
    byte_reader_init(&reader, data, size);
    status = parse_class_file_body(&reader, class_file, error);
    if (status != CLASS_FILE_OK) {
        class_file_free(class_file);
        return status;
    }
    *result = class_file;
    return CLASS_FILE_OK;
}

ClassFileStatus class_file_load(const char *path, ClassFile **result, ClassFileError *error)
{
    uint8_t *data;
    size_t size;
    ClassFileStatus status;

    *result = NULL;
    if (!file_read_all(path, &data, &size)) {
        return class_file_fail(error, CLASS_FILE_ERROR_IO, 0, "nao foi possivel ler '%s'", path);
    }
    status = class_file_parse(data, size, result, error);
    free(data);
    return status;
}

/** @brief Libera um vetor de campos ou métodos. */
static void members_free(MemberInfo *members, uint16_t count)
{
    uint16_t i;
    for (i = 0; i < count; i++) {
        attributes_free(members[i].attributes, members[i].attributes_count);
    }
    free(members);
}

void class_file_free(ClassFile *class_file)
{
    if (class_file == NULL) {
        return;
    }
    attributes_free(class_file->attributes, class_file->attributes_count);
    members_free(class_file->methods, class_file->methods_count);
    members_free(class_file->fields, class_file->fields_count);
    free(class_file->interfaces);
    constant_pool_free(class_file);
    free(class_file);
}
