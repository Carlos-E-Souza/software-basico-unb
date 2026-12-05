/**
 * @file test_class_file.c
 * @brief Testes do leitor de `.class` com classes montadas byte a byte
 *        (classe mínima, versões, truncamento, pool, Code, atributo
 *        desconhecido e arquivo inexistente).
 *
 * @details As classes reais compiladas pelo javac são testadas em
 * test_class_file_fixtures.c.
 */
#include <stdlib.h>
#include <string.h>

#include "classfile/attributes.h"
#include "classfile/class_file.h"
#include "classfile/constant_pool.h"
#include "common/file_io.h"
#include "test.h"
#include "test_util.h"

/* ------------------------------------------------------------ auxiliares -- */

/**
 * @brief Monta uma classe com um método estático `m()V` cujo Code tem @p extra bytes a
 *        mais.
 */
static void build_class_with_code(ByteBuffer *buffer, uint32_t code_length, int extra)
{
    uint32_t i;
    byte_buffer_minimal_class_head(buffer, 2);
    byte_buffer_utf8(buffer, "m");   /* #6 */
    byte_buffer_utf8(buffer, "()V"); /* #7 */
    byte_buffer_u2(buffer, 0x0021);
    byte_buffer_u2(buffer, 2);
    byte_buffer_u2(buffer, 4);
    byte_buffer_u2(buffer, 0); /* interfaces */
    byte_buffer_u2(buffer, 0); /* fields */
    byte_buffer_u2(buffer, 1); /* methods */
    byte_buffer_u2(buffer, 0x0009);
    byte_buffer_u2(buffer, 6);
    byte_buffer_u2(buffer, 7);
    byte_buffer_u2(buffer, 1); /* attributes */
    byte_buffer_u2(buffer, 5); /* "Code" */
    byte_buffer_u4(buffer, 2 + 2 + 4 + code_length + 2 + 2 + (uint32_t)extra);
    byte_buffer_u2(buffer, 0); /* max_stack */
    byte_buffer_u2(buffer, 1); /* max_locals */
    byte_buffer_u4(buffer, code_length);
    for (i = 0; i < code_length; i++) {
        byte_buffer_u1(buffer, 0xB1); /* return */
    }
    byte_buffer_u2(buffer, 0); /* exception_table_length */
    byte_buffer_u2(buffer, 0); /* attributes_count */
    for (i = 0; i < (uint32_t)extra; i++) {
        byte_buffer_u1(buffer, 0);
    }
    byte_buffer_u2(buffer, 0); /* atributos da classe */
}

/* ------------------------------------------------- classes montadas à mão -- */

/** @brief Classe mínima válida é lida e as consultas ao pool funcionam. */
static void test_minimal_class(void)
{
    ByteBuffer buffer;
    ClassFile *class_file = NULL;
    ClassFileError error;
    byte_buffer_minimal_class_head(&buffer, 0);
    byte_buffer_minimal_class_tail(&buffer);
    ASSERT_EQ_INT(CLASS_FILE_OK, class_file_parse(buffer.data, buffer.size, &class_file, &error));
    if (class_file == NULL) {
        return;
    }
    ASSERT_EQ_INT(52, class_file->major_version);
    ASSERT_EQ_INT(6, class_file->constant_pool_count);
    ASSERT_EQ_STR("Min", constant_pool_get_class_name(class_file, class_file->this_class));
    ASSERT_EQ_STR("java/lang/Object", constant_pool_get_class_name(class_file,
                                                                   class_file->super_class));
    ASSERT_TRUE(constant_pool_get_class_name(class_file, 1) == NULL); /* #1 é Utf8, não Class */
    ASSERT_TRUE(constant_pool_get_utf8(class_file, 0) == NULL);
    ASSERT_TRUE(constant_pool_get_utf8(class_file, 6) == NULL);
    ASSERT_EQ_INT(0, class_file->methods_count);
    class_file_free(class_file);
}

/** @brief Número mágico errado e versões fora de 45–52 são rejeitados. */
static void test_magic_and_version(void)
{
    ByteBuffer buffer;
    uint16_t major;
    byte_buffer_minimal_class_head(&buffer, 0);
    byte_buffer_minimal_class_tail(&buffer);
    buffer.data[0] = 0xCB;
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_MAGIC, byte_buffer_parse_status(&buffer));
    buffer.data[0] = 0xCA;
    for (major = 43; major <= 54; major++) {
        ClassFileStatus expected = (major >= 45 && major <= 52) ? CLASS_FILE_OK
                                                         : CLASS_FILE_ERROR_UNSUPPORTED_VERSION;
        buffer.data[6] = (uint8_t)(major >> 8);
        buffer.data[7] = (uint8_t)(major & 0xFF);
        ASSERT_EQ_INT(expected, byte_buffer_parse_status(&buffer));
    }
}

/** @brief Todo prefixo de uma classe válida gera erro de truncamento; byte extra gera erro. */
static void test_truncation_and_trailing(void)
{
    ByteBuffer buffer;
    size_t full, length;
    int failures = 0;
    byte_buffer_minimal_class_head(&buffer, 0);
    byte_buffer_minimal_class_tail(&buffer);
    full = buffer.size;
    for (length = 0; length < full; length++) {
        buffer.size = length;
        if (byte_buffer_parse_status(&buffer) != CLASS_FILE_ERROR_TRUNCATED) {
            failures++;
        }
    }
    ASSERT_EQ_INT(0, failures);
    buffer.size = full;
    byte_buffer_u1(&buffer, 0x00);
    ASSERT_EQ_INT(CLASS_FILE_ERROR_TRAILING_BYTES, byte_buffer_parse_status(&buffer));
}

/**
 * @brief Pool: tag desconhecida, Long na última posição e MUTF-8 inválido são erros; índice
 *        para a 2ª metade de Long só é conferido na consulta.
 */
static void test_constant_pool_errors(void)
{
    ByteBuffer buffer;

    byte_buffer_minimal_class_head(&buffer, 1);
    byte_buffer_u1(&buffer, 2); /* tag inexistente */
    byte_buffer_u2(&buffer, 0);
    byte_buffer_minimal_class_tail(&buffer);
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_CONSTANT, byte_buffer_parse_status(&buffer));

    byte_buffer_minimal_class_head(&buffer, 1);
    byte_buffer_u1(&buffer, 5); /* Long como última entrada: falta a 2ª posição */
    byte_buffer_u4(&buffer, 0);
    byte_buffer_u4(&buffer, 1);
    byte_buffer_minimal_class_tail(&buffer);
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_CONSTANT, byte_buffer_parse_status(&buffer));

    byte_buffer_minimal_class_head(&buffer, 3);
    byte_buffer_u1(&buffer, 5); /* #6-#7 Long */
    byte_buffer_u4(&buffer, 0);
    byte_buffer_u4(&buffer, 1);
    byte_buffer_u1(&buffer, 8); /* #8 String -> #7 (inutilizável) */
    byte_buffer_u2(&buffer, 7);
    byte_buffer_minimal_class_tail(&buffer);
    ASSERT_EQ_INT(CLASS_FILE_OK, byte_buffer_parse_status(&buffer));

    byte_buffer_minimal_class_head(&buffer, 1);
    byte_buffer_u1(&buffer, 1); /* Utf8 com byte zero */
    byte_buffer_u2(&buffer, 2);
    byte_buffer_u1(&buffer, 'a');
    byte_buffer_u1(&buffer, 0x00);
    byte_buffer_minimal_class_tail(&buffer);
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_CONSTANT, byte_buffer_parse_status(&buffer));
}

/** @brief this_class apontando para Utf8 é rejeitado. */
static void test_bad_this_class(void)
{
    ByteBuffer buffer;
    byte_buffer_minimal_class_head(&buffer, 0);
    byte_buffer_u2(&buffer, 0x0021);
    byte_buffer_u2(&buffer, 1); /* #1 é Utf8 */
    byte_buffer_u2(&buffer, 4);
    byte_buffer_u2(&buffer, 0);
    byte_buffer_u2(&buffer, 0);
    byte_buffer_u2(&buffer, 0);
    byte_buffer_u2(&buffer, 0);
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_INDEX, byte_buffer_parse_status(&buffer));
}

/** @brief Atributo Code: válido, com bytes sobrando e com code_length 0. */
static void test_code_attribute(void)
{
    ByteBuffer buffer;
    ClassFile *class_file = NULL;

    build_class_with_code(&buffer, 1, 0);
    ASSERT_EQ_INT(CLASS_FILE_OK, class_file_parse(buffer.data, buffer.size, &class_file, NULL));
    if (class_file != NULL) {
        const CodeAttribute *code = find_method_code(&class_file->methods[0]);
        ASSERT_TRUE(code != NULL);
        if (code != NULL) {
            ASSERT_EQ_INT(1, code->code_length);
            ASSERT_EQ_INT(0xB1, code->code[0]);
            ASSERT_EQ_INT(1, code->max_locals);
        }
        class_file_free(class_file);
    }

    build_class_with_code(&buffer, 1, 1);
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_ATTRIBUTE, byte_buffer_parse_status(&buffer));

    build_class_with_code(&buffer, 0, 0);
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_ATTRIBUTE, byte_buffer_parse_status(&buffer));
}

/** @brief Atributo desconhecido é preservado como bytes brutos. */
static void test_unknown_attribute(void)
{
    ByteBuffer buffer;
    ClassFile *class_file = NULL;
    byte_buffer_minimal_class_head(&buffer, 1);
    byte_buffer_utf8(&buffer, "Custom"); /* #6 */
    byte_buffer_u2(&buffer, 0x0021);
    byte_buffer_u2(&buffer, 2);
    byte_buffer_u2(&buffer, 4);
    byte_buffer_u2(&buffer, 0);
    byte_buffer_u2(&buffer, 0);
    byte_buffer_u2(&buffer, 0);
    byte_buffer_u2(&buffer, 1); /* 1 atributo */
    byte_buffer_u2(&buffer, 6);
    byte_buffer_u4(&buffer, 3);
    byte_buffer_u1(&buffer, 0x0A);
    byte_buffer_u1(&buffer, 0x0B);
    byte_buffer_u1(&buffer, 0x0C);
    ASSERT_EQ_INT(CLASS_FILE_OK, class_file_parse(buffer.data, buffer.size, &class_file, NULL));
    if (class_file != NULL) {
        ASSERT_EQ_INT(1, class_file->attributes_count);
        ASSERT_EQ_INT(ATTRIBUTE_UNKNOWN, class_file->attributes[0].kind);
        ASSERT_EQ_INT(0x0C, class_file->attributes[0].info.raw_bytes[2]);
        class_file_free(class_file);
    }
}

/** @brief Arquivo inexistente gera CLASS_FILE_ERROR_IO com mensagem. */
static void test_missing_file(void)
{
    ClassFile *class_file = (ClassFile *)&class_file;
    ClassFileError error;
    ASSERT_EQ_INT(CLASS_FILE_ERROR_IO, class_file_load("nao/existe/X.class", &class_file, &error));
    ASSERT_TRUE(class_file == NULL);
    ASSERT_TRUE(strstr(error.message, "nao/existe/X.class") != NULL);
}

/** @brief Registra os testes desta suíte. */
void suite_class_file(void)
{
    RUN_TEST(test_minimal_class);
    RUN_TEST(test_magic_and_version);
    RUN_TEST(test_truncation_and_trailing);
    RUN_TEST(test_constant_pool_errors);
    RUN_TEST(test_bad_this_class);
    RUN_TEST(test_code_attribute);
    RUN_TEST(test_unknown_attribute);
    RUN_TEST(test_missing_file);
}
