/**
 * @file test_attribute_errors.c
 * @brief Testes das validações de atributos do leitor: tabela de exceções,
 *        code_length, ConstantValue, cabeçalhos de atributo, Code aninhado
 *        e StackMapTable.
 *
 * @details Todas as classes são montadas byte a byte sobre a classe mínima
 * de test_util.h, cujo pool é: #1 Utf8 "Min", #2 Class #1,
 * #3 Utf8 "java/lang/Object", #4 Class #3, #5 Utf8 "Code".
 */
#include <stdlib.h>
#include <string.h>

#include "classfile/attributes.h"
#include "classfile/class_file.h"
#include "classfile/constant_pool.h"
#include "test.h"
#include "test_util.h"

/* ------------------------------------------------------------ auxiliares -- */

/**
 * @brief Classe com um método `m()V` cujo Code tem bytecode, tabela de exceções e
 *        sub-atributos escolhidos; pool extra: #6 Utf8 "m", #7 Utf8 "()V", #8 Utf8
 *        "StackMapTable".
 */
static void build_code_class(ByteBuffer *buffer, const uint8_t *code, uint32_t code_length,
                             const uint16_t *exception_table, uint16_t exc_count,
                             const uint8_t *nested_attribute, size_t sub_size, uint16_t sub_count)
{
    uint16_t i;
    byte_buffer_minimal_class_head(buffer, 3);
    byte_buffer_utf8(buffer, "m");             /* #6 */
    byte_buffer_utf8(buffer, "()V");           /* #7 */
    byte_buffer_utf8(buffer, "StackMapTable"); /* #8 */
    byte_buffer_u2(buffer, 0x0021);
    byte_buffer_u2(buffer, 2);
    byte_buffer_u2(buffer, 4);
    byte_buffer_u2(buffer, 0);      /* interfaces */
    byte_buffer_u2(buffer, 0);      /* fields */
    byte_buffer_u2(buffer, 1);      /* methods */
    byte_buffer_u2(buffer, 0x0009); /* public static */
    byte_buffer_u2(buffer, 6);
    byte_buffer_u2(buffer, 7);
    byte_buffer_u2(buffer, 1); /* attributes */
    byte_buffer_u2(buffer, 5); /* "Code" */
    byte_buffer_u4(buffer, (uint32_t)(2 + 2 + 4 + code_length + 2 + 8u * exc_count + 2 + sub_size));
    byte_buffer_u2(buffer, 1); /* max_stack */
    byte_buffer_u2(buffer, 1); /* max_locals */
    byte_buffer_u4(buffer, code_length);
    byte_buffer_bytes(buffer, code, code_length);
    byte_buffer_u2(buffer, exc_count);
    for (i = 0; i < 4u * exc_count; i++) {
        byte_buffer_u2(buffer, exception_table[i]);
    }
    byte_buffer_u2(buffer, sub_count);
    byte_buffer_bytes(buffer, nested_attribute, sub_size);
    byte_buffer_u2(buffer, 0); /* atributos da classe */
}

/** @brief Bytecode usado nos testes do Code: nop, nop, return. */
static const uint8_t CODE3[] = {0x00, 0x00, 0xB1};

/* ----------------------------------------------------------------- testes -- */

/** @brief Entradas da tabela de exceções precisam estar dentro do bytecode. */
static void test_exception_table(void)
{
    static const struct {
        uint16_t entry[4]; /* start_pc, end_pc, handler_pc, catch_type */
        ClassFileStatus expected;
    } CASES[] = {
        {{0, 2, 2, 0}, CLASS_FILE_OK},                /* catch-all (finally) */
        {{0, 3, 2, 4}, CLASS_FILE_OK},                /* end_pc pode ser o fim do código */
        {{2, 2, 2, 0}, CLASS_FILE_ERROR_BAD_ATTRIBUTE}, /* intervalo vazio */
        {{2, 1, 2, 0}, CLASS_FILE_ERROR_BAD_ATTRIBUTE}, /* start_pc > end_pc */
        {{0, 4, 2, 0}, CLASS_FILE_ERROR_BAD_ATTRIBUTE}, /* end_pc além do código */
        {{0, 2, 3, 0}, CLASS_FILE_ERROR_BAD_ATTRIBUTE}, /* handler_pc fora do código */
        {{0, 2, 2, 1}, CLASS_FILE_ERROR_BAD_INDEX},     /* catch_type é Utf8 */
        {{0, 2, 2, 99}, CLASS_FILE_ERROR_BAD_INDEX},    /* catch_type fora do pool */
    };
    size_t i;
    for (i = 0; i < sizeof CASES / sizeof CASES[0]; i++) {
        ByteBuffer buffer;
        ClassFileStatus status;
        build_code_class(&buffer, CODE3, sizeof CODE3, CASES[i].entry, 1, NULL, 0, 0);
        status = byte_buffer_parse_status(&buffer);
        if (status != CASES[i].expected) {
            TEST_FAIL_("caso %u: esperado %s, obtido %s", (unsigned)i,
                       class_file_status_name(CASES[i].expected), class_file_status_name(status));
        }
    }
}

/** @brief code_length acima de 65535 é rejeitado antes de ler o bytecode. */
static void test_code_length_limit(void)
{
    ByteBuffer buffer;
    byte_buffer_minimal_class_head(&buffer, 2);
    byte_buffer_utf8(&buffer, "m");
    byte_buffer_utf8(&buffer, "()V");
    byte_buffer_u2(&buffer, 0x0021);
    byte_buffer_u2(&buffer, 2);
    byte_buffer_u2(&buffer, 4);
    byte_buffer_u2(&buffer, 0);
    byte_buffer_u2(&buffer, 0);
    byte_buffer_u2(&buffer, 1);
    byte_buffer_u2(&buffer, 0x0009);
    byte_buffer_u2(&buffer, 6);
    byte_buffer_u2(&buffer, 7);
    byte_buffer_u2(&buffer, 1);
    byte_buffer_u2(&buffer, 5);  /* "Code" */
    byte_buffer_u4(&buffer, 8);  /* só max_stack, max_locals e code_length */
    byte_buffer_u2(&buffer, 1);
    byte_buffer_u2(&buffer, 1);
    byte_buffer_u4(&buffer, 65536u);
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_ATTRIBUTE, byte_buffer_parse_status(&buffer));
}

/** @brief ConstantValue: válido, apontando para Utf8, curto demais e com bytes sobrando. */
static void test_constant_value(void)
{
    static const uint8_t VALID[] = {0, 6, 0, 0, 0, 2, 0, 7};
    static const uint8_t TO_UTF8[] = {0, 6, 0, 0, 0, 2, 0, 1};
    static const uint8_t SHORT[] = {0, 6, 0, 0, 0, 1, 0};
    static const uint8_t LONG[] = {0, 6, 0, 0, 0, 3, 0, 7, 0};
    ByteBuffer buffer;
    ClassFile *class_file = NULL;

    byte_buffer_field_class(&buffer, 1, 3, VALID, sizeof VALID, 1);
    ASSERT_EQ_INT(CLASS_FILE_OK, class_file_parse(buffer.data, buffer.size, &class_file, NULL));
    if (class_file != NULL) {
        const AttributeInfo *attribute = attribute_find(class_file->fields[0].attributes,
                                                        class_file->fields[0].attributes_count,
                                                        ATTRIBUTE_CONSTANT_VALUE);
        int32_t value = 0;
        ASSERT_TRUE(attribute != NULL &&
                    constant_pool_get_int(class_file, attribute->info.constantvalue_index,
                                          &value));
        ASSERT_EQ_INT(42, value);
        class_file_free(class_file);
    }

    byte_buffer_field_class(&buffer, 1, 3, TO_UTF8, sizeof TO_UTF8, 1);
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_INDEX, byte_buffer_parse_status(&buffer));
    byte_buffer_field_class(&buffer, 1, 3, SHORT, sizeof SHORT, 1);
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_ATTRIBUTE, byte_buffer_parse_status(&buffer));
    byte_buffer_field_class(&buffer, 1, 3, LONG, sizeof LONG, 1);
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_ATTRIBUTE, byte_buffer_parse_status(&buffer));
}

/** @brief attribute_name_index precisa ser Utf8; atributo maior que o arquivo é truncamento. */
static void test_attribute_header(void)
{
    static const uint8_t NAME_IS_CLASS[] = {0, 2, 0, 0, 0, 0};
    static const uint8_t NAME_ZERO[] = {0, 0, 0, 0, 0, 0};
    static const uint8_t TOO_LONG[] = {0, 6, 0, 0, 0, 50, 0, 7};
    ByteBuffer buffer;

    byte_buffer_field_class(&buffer, 1, 3, NAME_IS_CLASS, sizeof NAME_IS_CLASS, 1);
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_INDEX, byte_buffer_parse_status(&buffer));
    byte_buffer_field_class(&buffer, 1, 3, NAME_ZERO, sizeof NAME_ZERO, 1);
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_INDEX, byte_buffer_parse_status(&buffer));
    byte_buffer_field_class(&buffer, 1, 3, TOO_LONG, sizeof TOO_LONG, 1);
    ASSERT_EQ_INT(CLASS_FILE_ERROR_TRUNCATED, byte_buffer_parse_status(&buffer));
}

/** @brief Um atributo "Code" dentro de outro Code é tratado como desconhecido. */
static void test_nested_code(void)
{
    static const uint8_t SUB[] = {0, 5, 0, 0, 0, 2, 0xAB, 0xCD};
    ByteBuffer buffer;
    ClassFile *class_file = NULL;

    build_code_class(&buffer, CODE3, sizeof CODE3, NULL, 0, SUB, sizeof SUB, 1);
    ASSERT_EQ_INT(CLASS_FILE_OK, class_file_parse(buffer.data, buffer.size, &class_file, NULL));
    if (class_file != NULL) {
        const AttributeInfo *attribute = attribute_find(class_file->methods[0].attributes,
                                                        class_file->methods[0].attributes_count,
                                                        ATTRIBUTE_CODE);
        ASSERT_TRUE(attribute != NULL);
        if (attribute != NULL) {
            const CodeAttribute *code = attribute->info.code;
            ASSERT_EQ_INT(1, code->attributes_count);
            ASSERT_EQ_INT(ATTRIBUTE_UNKNOWN, code->attributes[0].kind);
            ASSERT_EQ_INT(0xCD, code->attributes[0].info.raw_bytes[1]);
        }
        class_file_free(class_file);
    }
}

/** @brief Monta um StackMapTable com o conteúdo bruto dado e retorna o status. */
static ClassFileStatus parse_stack_map(const uint8_t *body, size_t size, ClassFile **result)
{
    ByteBuffer buffer;
    uint8_t stack_map[64];
    ClassFile *class_file = NULL;
    ClassFileStatus status;
    stack_map[0] = 0; /* "StackMapTable" = #8 */
    stack_map[1] = 8;
    stack_map[2] = 0;
    stack_map[3] = 0;
    stack_map[4] = (uint8_t)(size >> 8);
    stack_map[5] = (uint8_t)(size & 0xFF);
    memcpy(stack_map + 6, body, size);
    build_code_class(&buffer, CODE3, sizeof CODE3, NULL, 0, stack_map, 6 + size, 1);
    status = class_file_parse(buffer.data, buffer.size, &class_file, NULL);
    if (result != NULL) {
        *result = class_file;
    } else {
        class_file_free(class_file);
    }
    return status;
}

/** @brief StackMapTable: formas válidas, frame_type reservado e verification_type inválido. */
static void test_stack_map_table(void)
{
    static const uint8_t SAME[] = {0, 2, 0, 251, 0, 0};          /* same + same_extended */
    static const uint8_t STACK_INT[] = {0, 1, 65, 1};             /* same_locals_1 (Integer) */
    static const uint8_t STACK_OBJ[] = {0, 1, 65, 7, 0, 4};       /* ... (Object #4) */
    static const uint8_t FULL[] = {0, 1, 255, 0, 1, 0, 1, 1, 0, 0}; /* full_frame */
    static const uint8_t RESERVED[] = {0, 1, 128};
    static const uint8_t BAD_ITEM[] = {0, 1, 64, 9};
    static const uint8_t OBJ_NOT_CLASS[] = {0, 1, 64, 7, 0, 1};
    static const uint8_t MISSING[] = {0, 2, 0};                  /* 2 quadros, só 1 */
    ClassFile *class_file = NULL;

    ASSERT_EQ_INT(CLASS_FILE_OK, parse_stack_map(SAME, sizeof SAME, &class_file));
    if (class_file != NULL) {
        const CodeAttribute *code = class_file->methods[0].attributes[0].info.code;
        const AttributeInfo *attribute = attribute_find(code->attributes, code->attributes_count,
                                                        ATTRIBUTE_STACK_MAP_TABLE);
        ASSERT_TRUE(attribute != NULL);
        if (attribute != NULL) {
            ASSERT_EQ_INT(2, attribute->info.stack_map_table.number_of_entries);
            ASSERT_EQ_INT(251, attribute->info.stack_map_table.entries[1].frame_type);
        }
        class_file_free(class_file);
    }
    ASSERT_EQ_INT(CLASS_FILE_OK, parse_stack_map(STACK_INT, sizeof STACK_INT, NULL));
    ASSERT_EQ_INT(CLASS_FILE_OK, parse_stack_map(STACK_OBJ, sizeof STACK_OBJ, NULL));
    ASSERT_EQ_INT(CLASS_FILE_OK, parse_stack_map(FULL, sizeof FULL, NULL));

    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_ATTRIBUTE, parse_stack_map(RESERVED, sizeof RESERVED, NULL));
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_ATTRIBUTE, parse_stack_map(BAD_ITEM, sizeof BAD_ITEM, NULL));
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_INDEX, parse_stack_map(OBJ_NOT_CLASS, sizeof OBJ_NOT_CLASS,
                                                              NULL));
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_ATTRIBUTE, parse_stack_map(MISSING, sizeof MISSING, NULL));
}

/** @brief Registra os testes desta suíte. */
void suite_attribute_errors(void)
{
    RUN_TEST(test_exception_table);
    RUN_TEST(test_code_length_limit);
    RUN_TEST(test_constant_value);
    RUN_TEST(test_attribute_header);
    RUN_TEST(test_nested_code);
    RUN_TEST(test_stack_map_table);
}
