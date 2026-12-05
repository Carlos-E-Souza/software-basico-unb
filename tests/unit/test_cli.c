/**
 * @file test_cli.c
 * @brief Testes da interpretação da linha de comando e da resolução de caminhos.
 */
#include <string.h>

#include "cli/cli.h"
#include "test.h"

/** @brief Interpreta um vetor de argumentos terminado em NULL. */
static bool parse(const char **args, CliOptions *options, char *error)
{
    int argc = 0;
    while (args[argc] != NULL) {
        argc++;
    }
    return cli_parse(argc, (char **)args, options, error, CLI_ERROR_SIZE);
}

/** @brief Formas válidas: atalhos, --mode, classpath, saída e ordem livre. */
static void test_parse_valid(void)
{
    CliOptions options;
    char error[CLI_ERROR_SIZE];
    const char *argument1[] = {"jvm", "-v", "-cp", "dir", "Hello", NULL};
    const char *argument2[] = {"jvm", "Hello", "--mode", "interpreter", "--classpath", "d", NULL};
    const char *argument3[] = {"jvm", "--viewer", "x/Hello.class", "-o", "out.txt", NULL};
    const char *argument4[] = {"jvm", "-x", "--help", NULL};

    ASSERT_TRUE(parse(argument1, &options, error));
    ASSERT_EQ_INT(CLI_MODE_VIEWER, options.mode);
    ASSERT_EQ_STR("dir", options.classpath);
    ASSERT_EQ_STR("Hello", options.target);
    ASSERT_TRUE(options.output == NULL);

    ASSERT_TRUE(parse(argument2, &options, error));
    ASSERT_EQ_INT(CLI_MODE_INTERPRETER, options.mode);
    ASSERT_EQ_STR("d", options.classpath);

    ASSERT_TRUE(parse(argument3, &options, error));
    ASSERT_EQ_STR("out.txt", options.output);
    ASSERT_TRUE(options.classpath == NULL);

    /* opção desconhecida antes de --help é erro (a análise é sequencial) */
    ASSERT_TRUE(!parse(argument4, &options, error));
}

/** @brief Erros de uso geram mensagem e retornam false. */
static void test_parse_errors(void)
{
    CliOptions options;
    char error[CLI_ERROR_SIZE];
    const char *no_mode[] = {"jvm", "Hello", NULL};
    const char *no_target[] = {"jvm", "-v", NULL};
    const char *two_targets[] = {"jvm", "-v", "A", "B", NULL};
    const char *two_modes[] = {"jvm", "-v", "-i", "A", NULL};
    const char *missing_cp[] = {"jvm", "-v", "A", "-cp", NULL};
    const char *bad_mode[] = {"jvm", "--mode", "x", "A", NULL};
    const char *output_interp[] = {"jvm", "-i", "A", "-o", "f", NULL};
    const char *help[] = {"jvm", "--help", NULL};
    const char *version[] = {"jvm", "--version", NULL};

    ASSERT_TRUE(!parse(no_mode, &options, error));
    ASSERT_TRUE(strstr(error, "modo") != NULL);
    ASSERT_TRUE(!parse(no_target, &options, error));
    ASSERT_TRUE(!parse(two_targets, &options, error));
    ASSERT_TRUE(strstr(error, "B") != NULL);
    ASSERT_TRUE(!parse(two_modes, &options, error));
    ASSERT_TRUE(!parse(missing_cp, &options, error));
    ASSERT_TRUE(!parse(bad_mode, &options, error));
    ASSERT_TRUE(!parse(output_interp, &options, error));
    ASSERT_TRUE(parse(help, &options, error));
    ASSERT_EQ_INT(CLI_MODE_HELP, options.mode);
    ASSERT_TRUE(parse(version, &options, error));
    ASSERT_EQ_INT(CLI_MODE_VERSION, options.mode);
}

/** @brief Resolução: nome de classe, pacote, arquivo .class com e sem classpath. */
static void test_resolve_path(void)
{
    CliOptions options;
    char path[64];
    memset(&options, 0, sizeof options);

    options.target = "Hello";
    ASSERT_TRUE(cli_resolve_class_path(&options, path, sizeof path));
    ASSERT_EQ_STR("./Hello.class", path);

    options.classpath = "out/java8";
    ASSERT_TRUE(cli_resolve_class_path(&options, path, sizeof path));
    ASSERT_EQ_STR("out/java8/Hello.class", path);

    options.target = "pkg.sub.Hello";
    options.classpath = "../a.b";
    ASSERT_TRUE(cli_resolve_class_path(&options, path, sizeof path));
    ASSERT_EQ_STR("../a.b/pkg/sub/Hello.class", path);

    options.target = "x/Hello.class";
    options.classpath = NULL;
    ASSERT_TRUE(cli_resolve_class_path(&options, path, sizeof path));
    ASSERT_EQ_STR("x/Hello.class", path);

    options.classpath = "base";
    ASSERT_TRUE(cli_resolve_class_path(&options, path, sizeof path));
    ASSERT_EQ_STR("base/x/Hello.class", path);

    ASSERT_TRUE(!cli_resolve_class_path(&options, path, 8));
}

/** @brief Registra os testes desta suíte. */
void suite_cli(void)
{
    RUN_TEST(test_parse_valid);
    RUN_TEST(test_parse_errors);
    RUN_TEST(test_resolve_path);
}
