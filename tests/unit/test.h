/**
 * @file test.h
 * @brief Mini-framework de testes unitários (sem dependências externas).
 *
 * @details Cada arquivo `test_*.c` define uma função de suíte
 * `void suite_<nome>(void)` que chama #RUN_TEST para cada caso de teste.
 * A suíte deve ser registrada em `test_main.c`.
 *
 * Exemplo:
 * @code
 * static void test_soma(void) { ASSERT_EQ_INT(4, 2 + 2); }
 * void suite_exemplo(void) { RUN_TEST(test_soma); }
 * @endcode
 */
#ifndef JVM_TEST_H
#define JVM_TEST_H

#include <stdio.h>
#include <string.h>

/** @brief Total de asserções que falharam (definido em test_main.c). */
extern int test_failures;
/** @brief Total de casos de teste executados (definido em test_main.c). */
extern int test_count;
/** @brief Indica se o caso de teste atual já falhou (definido em test_main.c). */
extern int test_current_failed;

/** @brief Registra uma falha com arquivo e linha. */
#define TEST_FAIL_(message_format, ...)                                       \
    do {                                                                      \
        fprintf(stderr, "    FALHA %s:%d: " message_format "\n", __FILE__,       \
                __LINE__, __VA_ARGS__);                                       \
        test_failures++;                                                      \
        test_current_failed = 1;                                              \
    } while (0)

/** @brief Verifica se a condição é verdadeira. */
#define ASSERT_TRUE(condition)                                                \
    do {                                                                      \
        if (!(condition)) TEST_FAIL_("esperado verdadeiro: %s", #condition);  \
    } while (0)

/** @brief Verifica se dois inteiros são iguais. */
#define ASSERT_EQ_INT(expected, actual)                                       \
    do {                                                                      \
        long long expected_value_ = (long long)(expected);                    \
        long long actual_value_ = (long long)(actual);                        \
        if (expected_value_ != actual_value_)                                 \
            TEST_FAIL_("esperado %lld, obtido %lld", expected_value_,         \
                       actual_value_);                                        \
    } while (0)

/** @brief Verifica se duas strings C são iguais. */
#define ASSERT_EQ_STR(expected, actual)                                       \
    do {                                                                      \
        const char *expected_value_ = (expected), *actual_value_ = (actual);  \
        if (expected_value_ == NULL || actual_value_ == NULL ||               \
            strcmp(expected_value_, actual_value_) != 0)                      \
            TEST_FAIL_("esperado \"%s\", obtido \"%s\"",                      \
                       expected_value_ ? expected_value_ : "(null)",          \
                       actual_value_ ? actual_value_ : "(null)");             \
    } while (0)

/** @brief Executa um caso de teste e imprime OK/FALHOU. */
#define RUN_TEST(test_function)                                               \
    do {                                                                      \
        test_current_failed = 0;                                              \
        test_count++;                                                         \
        test_function();                                                      \
        printf("  [%s] %s\n", test_current_failed ? "FALHOU" : "OK",          \
               #test_function);                                               \
    } while (0)

#endif /* JVM_TEST_H */
