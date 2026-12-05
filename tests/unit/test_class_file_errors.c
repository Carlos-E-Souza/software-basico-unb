/**
 * @file test_class_file_errors.c
 * @brief Testes das validações estruturais do leitor que não são cobertas
 *        por test_class_file.c: super_class, interfaces, índices de
 *        campos; pool com referências cruzadas inválidas é aceito e exibido.
 *
 * @details As validações de atributos estão em test_attribute_errors.c.
 * Todas as classes são montadas byte a byte sobre a classe mínima
 * de test_util.h, cujo pool é: #1 Utf8 "Min", #2 Class #1,
 * #3 Utf8 "java/lang/Object", #4 Class #3, #5 Utf8 "Code".
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "classfile/attributes.h"
#include "classfile/class_file.h"
#include "classfile/constant_pool.h"
#include "viewer/viewer.h"
#include "test.h"
#include "test_util.h"

/** @brief Classe mínima com super_class e uma lista de interfaces escolhidas. */
static void build_class_header(ByteBuffer *buffer, uint16_t super, const uint16_t *interfaces,
                               uint16_t count)
{
    uint16_t i;
    byte_buffer_minimal_class_head(buffer, 0);
    byte_buffer_u2(buffer, 0x0021);
    byte_buffer_u2(buffer, 2); /* this_class */
    byte_buffer_u2(buffer, super);
    byte_buffer_u2(buffer, count);
    for (i = 0; i < count; i++) {
        byte_buffer_u2(buffer, interfaces[i]);
    }
    byte_buffer_u2(buffer, 0); /* fields */
    byte_buffer_u2(buffer, 0); /* methods */
    byte_buffer_u2(buffer, 0); /* attributes */
}

/* ----------------------------------------------------------------- testes -- */

/**
 * @brief super_class 0 é aceito (caso de java/lang/Object); se não for 0, precisa ser
 *        Class.
 */
static void test_super_class(void)
{
    ByteBuffer buffer;
    ClassFile *class_file = NULL;

    build_class_header(&buffer, 0, NULL, 0);
    ASSERT_EQ_INT(CLASS_FILE_OK, class_file_parse(buffer.data, buffer.size, &class_file, NULL));
    if (class_file != NULL) {
        ASSERT_EQ_INT(0, class_file->super_class);
        class_file_free(class_file);
    }

    build_class_header(&buffer, 3, NULL, 0); /* #3 é Utf8 */
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_INDEX, byte_buffer_parse_status(&buffer));

    build_class_header(&buffer, 99, NULL, 0); /* fora do pool */
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_INDEX, byte_buffer_parse_status(&buffer));
}

/** @brief Cada interface precisa apontar para uma constante Class válida. */
static void test_interfaces(void)
{
    static const uint16_t ok[] = {4, 2};
    static const uint16_t utf8[] = {4, 1};
    static const uint16_t zero[] = {0};
    static const uint16_t interface_indexes[] = {6};
    ByteBuffer buffer;
    ClassFile *class_file = NULL;

    build_class_header(&buffer, 4, ok, 2);
    ASSERT_EQ_INT(CLASS_FILE_OK, class_file_parse(buffer.data, buffer.size, &class_file, NULL));
    if (class_file != NULL) {
        ASSERT_EQ_INT(2, class_file->interfaces_count);
        ASSERT_EQ_STR("Min", constant_pool_get_class_name(class_file, class_file->interfaces[1]));
        class_file_free(class_file);
    }

    build_class_header(&buffer, 4, utf8, 2);
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_INDEX, byte_buffer_parse_status(&buffer));
    build_class_header(&buffer, 4, zero, 1);
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_INDEX, byte_buffer_parse_status(&buffer));
    build_class_header(&buffer, 4, interface_indexes, 1); /* = constant_pool_count */
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_INDEX, byte_buffer_parse_status(&buffer));
}

/** @brief Nome e descritor de campos precisam ser Utf8. */
static void test_member_indexes(void)
{
    ByteBuffer buffer;

    byte_buffer_field_class(&buffer, 1, 3, NULL, 0, 0);
    ASSERT_EQ_INT(CLASS_FILE_OK, byte_buffer_parse_status(&buffer));

    byte_buffer_field_class(&buffer, 2, 3, NULL, 0, 0); /* nome é Class */
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_INDEX, byte_buffer_parse_status(&buffer));

    byte_buffer_field_class(&buffer, 1, 0, NULL, 0, 0); /* descritor 0 */
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_INDEX, byte_buffer_parse_status(&buffer));

    byte_buffer_field_class(&buffer, 1, 7, NULL, 0, 0); /* descritor é Integer */
    ASSERT_EQ_INT(CLASS_FILE_ERROR_BAD_INDEX, byte_buffer_parse_status(&buffer));
}

/**
 * @brief Monta uma classe com #6 NameAndType(1, 3) e
 *        #7 Methodref(@p class_index, @p name_and_type_index).
 */
static void build_methodref_class(ByteBuffer *buffer, uint16_t class_index,
                                  uint16_t name_and_type_index)
{
    byte_buffer_minimal_class_head(buffer, 2);
    byte_buffer_u1(buffer, 12); /* #6 NameAndType */
    byte_buffer_u2(buffer, 1);
    byte_buffer_u2(buffer, 3);
    byte_buffer_u1(buffer, 10); /* #7 Methodref */
    byte_buffer_u2(buffer, class_index);
    byte_buffer_u2(buffer, name_and_type_index);
    byte_buffer_minimal_class_tail(buffer);
}

/**
 * @brief Monta uma classe com #6 NameAndType, #7 Fieldref, #8 Methodref e #9
 *        MethodHandle(@p kind, @p reference_index).
 */
static void build_method_handle_class(ByteBuffer *buffer, uint8_t kind, uint16_t reference_index)
{
    byte_buffer_minimal_class_head(buffer, 4);
    byte_buffer_u1(buffer, 12); /* #6 NameAndType */
    byte_buffer_u2(buffer, 1);
    byte_buffer_u2(buffer, 3);
    byte_buffer_u1(buffer, 9); /* #7 Fieldref */
    byte_buffer_u2(buffer, 4);
    byte_buffer_u2(buffer, 6);
    byte_buffer_u1(buffer, 10); /* #8 Methodref */
    byte_buffer_u2(buffer, 4);
    byte_buffer_u2(buffer, 6);
    byte_buffer_u1(buffer, 15); /* #9 MethodHandle */
    byte_buffer_u1(buffer, kind);
    byte_buffer_u2(buffer, reference_index);
    byte_buffer_minimal_class_tail(buffer);
}

/**
 * @brief Faz o parse de @p buffer, que deve ser aceito, e exibe a classe; sem crash, o exibidor
 *        tratou as referências inválidas.
 */
static void parse_and_print(const ByteBuffer *buffer)
{
    ClassFile *class_file = NULL;
    FILE *output = tmpfile();

    ASSERT_EQ_INT(CLASS_FILE_OK, class_file_parse(buffer->data, buffer->size, &class_file, NULL));
    ASSERT_TRUE(output != NULL);
    if (class_file != NULL && output != NULL) {
        viewer_print_class(output, class_file, "x");
    }
    if (output != NULL) {
        fclose(output);
    }
    class_file_free(class_file);
}

/** @brief Pool com referência cruzada de tipo errado é carregado e o exibidor não quebra. */
static void test_pool_bad_reference_is_loaded(void)
{
    ByteBuffer buffer;

    build_methodref_class(&buffer, 4, 4); /* NameAndType é Class */
    ASSERT_EQ_INT(CLASS_FILE_OK, byte_buffer_parse_status(&buffer));
    parse_and_print(&buffer);

    build_methodref_class(&buffer, 1, 0); /* classe é Utf8, NameAndType é #0 */
    parse_and_print(&buffer);

    build_method_handle_class(&buffer, 10, 7); /* reference_kind fora da faixa */
    parse_and_print(&buffer);
    build_method_handle_class(&buffer, 1, 8); /* Fieldref esperado, Methodref dado */
    parse_and_print(&buffer);

    build_methodref_class(&buffer, 7, 6); /* classe é o próprio Methodref */
    parse_and_print(&buffer);
    build_method_handle_class(&buffer, 5, 9); /* MethodHandle aponta para si mesmo */
    parse_and_print(&buffer);
}

/** @brief Registra os testes desta suíte. */
void suite_class_file_errors(void)
{
    RUN_TEST(test_super_class);
    RUN_TEST(test_interfaces);
    RUN_TEST(test_member_indexes);
    RUN_TEST(test_pool_bad_reference_is_loaded);
}
