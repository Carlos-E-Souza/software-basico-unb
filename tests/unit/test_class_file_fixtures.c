/**
 * @file test_class_file_fixtures.c
 * @brief Testes do leitor de `.class` com classes reais compiladas pelo javac
 *        para Java 2, 6 e 8 (diretório de fixtures).
 */
#include <stdlib.h>
#include <string.h>

#include "classfile/attributes.h"
#include "classfile/class_file.h"
#include "classfile/constant_pool.h"
#include "common/file_io.h"
#include "test.h"
#include "test_util.h"

/** @brief Versões testadas: diretório dos fixtures e major esperado. */
static const struct {
    const char *directory;
    uint16_t major;
} VERSIONS[] = {{"java2", 46}, {"java6", 50}, {"java8", 52}};

/** @brief Quantidade de versões testadas. */
#define VERSION_COUNT (sizeof VERSIONS / sizeof VERSIONS[0])

/* ------------------------------------------------------------ auxiliares -- */

/** @brief Carrega um fixture; em caso de erro, registra a falha com a mensagem. */
static ClassFile *load_fixture(const char *version, const char *name)
{
    char path[256];
    ClassFile *class_file = NULL;
    ClassFileError error;
    sprintf(path, "%s/%s/%s.class", FIXTURES_DIR, version, name);
    if (class_file_load(path, &class_file, &error) != CLASS_FILE_OK) {
        TEST_FAIL_("falha ao ler %s: %s", path, error.message);
        return NULL;
    }
    return class_file;
}

/** @brief Procura um campo ou método pelo nome. */
static const MemberInfo *find_member(const ClassFile *class_file, const MemberInfo *members,
                                     uint16_t count, const char *name)
{
    uint16_t i;
    for (i = 0; i < count; i++) {
        const char *member_name = constant_pool_get_utf8(class_file, members[i].name_index);
        if (member_name != NULL && strcmp(member_name, name) == 0) {
            return &members[i];
        }
    }
    return NULL;
}

/**
 * @brief Indica se algum byte do bytecode é igual a @p opcode (aproximação suficiente para
 *        os fixtures).
 */
static int code_contains(const CodeAttribute *code, uint8_t opcode)
{
    uint32_t i;
    for (i = 0; code != NULL && i < code->code_length; i++) {
        if (code->code[i] == opcode) {
            return 1;
        }
    }
    return 0;
}
/* ------------------------------------------------- classes reais (javac) -- */

/** @brief Constantes numéricas e de texto (ConstantValue) em Java 2, 6 e 8. */
static void test_fixture_constants(void)
{
    static const char expected_text[] = "Ola \xC3\xA9\xE4\xB8\xAD\xC0\x80"
                                        "\xED\xA0\xBD\xED\xB8\x80!";
    size_t version;
    for (version = 0; version < VERSION_COUNT; version++) {
        ClassFile *class_file = load_fixture(VERSIONS[version].directory, "AllConstants");
        const MemberInfo *field;
        const AttributeInfo *constant_value;
        int32_t int_value = 0;
        int64_t long_value = 0;
        float float_value = 0;
        double double_value = 0;
        if (class_file == NULL) {
            continue;
        }
        ASSERT_EQ_INT(VERSIONS[version].major, class_file->major_version);
        ASSERT_EQ_STR("AllConstants", constant_pool_get_class_name(class_file,
                                                                   class_file->this_class));

        field = find_member(class_file, class_file->fields, class_file->fields_count, "BIG_INT");
        constant_value = field ? attribute_find(field->attributes, field->attributes_count,
                                                ATTRIBUTE_CONSTANT_VALUE) : NULL;
        ASSERT_TRUE(constant_value != NULL &&
                    constant_pool_get_int(class_file, constant_value->info.constantvalue_index,
                                          &int_value));
        ASSERT_EQ_INT(123456789, int_value);

        field = find_member(class_file, class_file->fields, class_file->fields_count, "BIG_LONG");
        constant_value = field ? attribute_find(field->attributes, field->attributes_count,
                                                ATTRIBUTE_CONSTANT_VALUE) : NULL;
        ASSERT_TRUE(constant_value != NULL &&
                    constant_pool_get_long(class_file, constant_value->info.constantvalue_index,
                                           &long_value));
        ASSERT_TRUE(long_value == 1234567890123LL);

        field = find_member(class_file, class_file->fields, class_file->fields_count,
                            "FLOAT_VALUE");
        constant_value = field ? attribute_find(field->attributes, field->attributes_count,
                                                ATTRIBUTE_CONSTANT_VALUE) : NULL;
        ASSERT_TRUE(constant_value != NULL &&
                    constant_pool_get_float(class_file, constant_value->info.constantvalue_index,
                                            &float_value));
        ASSERT_TRUE(float_value == 3.5f);

        field = find_member(class_file, class_file->fields, class_file->fields_count,
                            "DOUBLE_VALUE");
        constant_value = field ? attribute_find(field->attributes, field->attributes_count,
                                                ATTRIBUTE_CONSTANT_VALUE) : NULL;
        ASSERT_TRUE(constant_value != NULL &&
                    constant_pool_get_double(class_file, constant_value->info.constantvalue_index,
                                             &double_value));
        ASSERT_TRUE(double_value == 2.718281828);

        field = find_member(class_file, class_file->fields, class_file->fields_count, "TEXT");
        constant_value = field ? attribute_find(field->attributes, field->attributes_count,
                                                ATTRIBUTE_CONSTANT_VALUE) : NULL;
        ASSERT_TRUE(constant_value != NULL);
        if (constant_value != NULL) {
            ASSERT_EQ_STR(expected_text,
                          constant_pool_get_string(class_file,
                                                   constant_value->info.constantvalue_index));
        }

        field = find_member(class_file, class_file->fields, class_file->fields_count,
                            "instanceField");
        ASSERT_TRUE(field != NULL && (field->access_flags & ACC_STATIC) == 0);
        ASSERT_TRUE(find_member(class_file, class_file->methods, class_file->methods_count,
                                "main") != NULL);
        ASSERT_TRUE(find_member(class_file, class_file->methods, class_file->methods_count,
                                "<init>") != NULL);
        class_file_free(class_file);
    }
}

/** @brief Herança, interfaces e flags de classe abstrata/interface. */
static void test_fixture_hierarchy(void)
{
    size_t version;
    for (version = 0; version < VERSION_COUNT; version++) {
        ClassFile *class_file = load_fixture(VERSIONS[version].directory, "Hierarchy");
        ClassFile *base = load_fixture(VERSIONS[version].directory, "Base");
        ClassFile *shape = load_fixture(VERSIONS[version].directory, "Shape");
        if (class_file != NULL) {
            ASSERT_EQ_STR("Base", constant_pool_get_class_name(class_file,
                                                               class_file->super_class));
            ASSERT_EQ_INT(2, class_file->interfaces_count);
            if (class_file->interfaces_count == 2) {
                ASSERT_EQ_STR("Shape", constant_pool_get_class_name(class_file,
                                                                    class_file->interfaces[0]));
                ASSERT_EQ_STR("Named", constant_pool_get_class_name(class_file,
                                                                    class_file->interfaces[1]));
            }
        }
        if (base != NULL) {
            ASSERT_TRUE((base->access_flags & ACC_ABSTRACT) != 0);
        }
        if (shape != NULL) {
            ASSERT_TRUE((shape->access_flags & ACC_INTERFACE) != 0);
        }
        class_file_free(class_file);
        class_file_free(base);
        class_file_free(shape);
    }
}

/** @brief Exceções, switch, classes internas, tabelas de depuração e StackMapTable. */
static void test_fixture_flow(void)
{
    size_t version;
    for (version = 0; version < VERSION_COUNT; version++) {
        ClassFile *class_file = load_fixture(VERSIONS[version].directory, "Flow");
        const MemberInfo *run_method, *divide;
        const CodeAttribute *code;
        const AttributeInfo *attribute;
        if (class_file == NULL) {
            continue;
        }
        run_method = find_member(class_file, class_file->methods, class_file->methods_count, "run");
        divide = find_member(class_file, class_file->methods, class_file->methods_count, "divide");
        code = find_method_code(run_method);
        ASSERT_TRUE(code != NULL);
        if (code != NULL) {
            ASSERT_TRUE(code->exception_table_length >= 2); /* catch + finally */
            ASSERT_TRUE(code_contains(code, 0xC5));         /* multianewarray */
            ASSERT_TRUE(attribute_find(code->attributes, code->attributes_count,
                                       ATTRIBUTE_LINE_NUMBER_TABLE) != NULL);
            ASSERT_TRUE(attribute_find(code->attributes, code->attributes_count,
                                       ATTRIBUTE_LOCAL_VARIABLE_TABLE) != NULL);
            attribute = attribute_find(code->attributes, code->attributes_count,
                                       ATTRIBUTE_STACK_MAP_TABLE);
            /* StackMapTable só existe a partir do Java 6 (major 50). */
            ASSERT_EQ_INT(VERSIONS[version].major >= 50, attribute != NULL);
            if (attribute != NULL) {
                ASSERT_TRUE(attribute->info.stack_map_table.number_of_entries > 0);
            }
        }
        attribute = divide ? attribute_find(divide->attributes, divide->attributes_count,
                                            ATTRIBUTE_EXCEPTIONS)
                   : NULL;
        ASSERT_TRUE(attribute != NULL);
        if (attribute != NULL && attribute->info.exceptions.number_of_exceptions == 1) {
            ASSERT_EQ_STR("Flow$Failure",
                          constant_pool_get_class_name(
                              class_file, attribute->info.exceptions.exception_index_table[0]));
        }
        ASSERT_TRUE(code_contains(find_method_code(find_member(class_file, class_file->methods,
                                                               class_file->methods_count,
                                              "dense")), 0xAA)); /* tableswitch */
        ASSERT_TRUE(code_contains(find_method_code(find_member(class_file, class_file->methods,
                                                               class_file->methods_count,
                                              "sparse")), 0xAB)); /* lookupswitch */
        ASSERT_TRUE(attribute_find(class_file->attributes, class_file->attributes_count,
                                   ATTRIBUTE_INNER_CLASSES) != NULL);
        ASSERT_TRUE(attribute_find(class_file->attributes, class_file->attributes_count,
                                   ATTRIBUTE_SOURCE_FILE) != NULL);
        class_file_free(class_file);
    }
}

/** @brief Java 8: invokedynamic, MethodHandle, BootstrapMethods e Signature. */
static void test_fixture_lambdas(void)
{
    ClassFile *class_file = load_fixture("java8", "Lambdas");
    const AttributeInfo *attribute;
    const MemberInfo *method;
    uint16_t i;
    int invokedynamic_count = 0, handles = 0;
    if (class_file == NULL) {
        return;
    }
    for (i = 1; i < class_file->constant_pool_count; i++) {
        invokedynamic_count += constant_pool_tag(class_file, i) == CONSTANT_InvokeDynamic;
        handles += constant_pool_tag(class_file, i) == CONSTANT_MethodHandle;
    }
    ASSERT_TRUE(invokedynamic_count >= 2);
    ASSERT_TRUE(handles >= 1);
    attribute = attribute_find(class_file->attributes, class_file->attributes_count,
                               ATTRIBUTE_BOOTSTRAP_METHODS);
    ASSERT_TRUE(attribute != NULL && attribute->info.bootstrap.num_bootstrap_methods >= 1);
    method = find_member(class_file, class_file->fields, class_file->fields_count, "names");
    ASSERT_TRUE(method != NULL &&
                attribute_find(method->attributes, method->attributes_count,
                               ATTRIBUTE_SIGNATURE) != NULL);
    class_file_free(class_file);
}

/** @brief Todo prefixo de um `.class` real gera truncamento; byte extra gera erro. */
static void test_fixture_truncation(void)
{
    uint8_t *data = NULL;
    size_t size = 0, length;
    int failures = 0;
    ClassFile *class_file = NULL;
    uint8_t *bigger;
    if (!file_read_all(FIXTURES_DIR "/java8/Flow.class", &data, &size)) {
        TEST_FAIL_("%s", "nao foi possivel ler Flow.class");
        return;
    }
    for (length = 0; length < size; length++) {
        if (class_file_parse(data, length, &class_file, NULL) != CLASS_FILE_ERROR_TRUNCATED) {
            failures++;
        }
        class_file_free(class_file);
    }
    ASSERT_EQ_INT(0, failures);
    bigger = malloc(size + 1);
    if (bigger != NULL) {
        memcpy(bigger, data, size);
        bigger[size] = 0;
        ASSERT_EQ_INT(CLASS_FILE_ERROR_TRAILING_BYTES, class_file_parse(bigger, size + 1,
                                                                        &class_file, NULL));
        free(bigger);
    }
    free(data);
}

/** @brief Registra os testes desta suíte. */
void suite_class_file_fixtures(void)
{
    RUN_TEST(test_fixture_constants);
    RUN_TEST(test_fixture_hierarchy);
    RUN_TEST(test_fixture_flow);
    RUN_TEST(test_fixture_lambdas);
    RUN_TEST(test_fixture_truncation);
}
