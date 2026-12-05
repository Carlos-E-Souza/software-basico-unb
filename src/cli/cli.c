/**
 * @file cli.c
 * @brief Implementação da interpretação da linha de comando.
 */
#include <stdio.h>
#include <string.h>

#include "cli/cli.h"

/** @brief Registra uma mensagem de erro (se houver buffer) e retorna `false`. */
static bool report_cli_error(char *error, size_t error_size, const char *message,
                             const char *detail)
{
    if (error != NULL && error_size > 0) {
        snprintf(error, error_size, "%s%s", message, detail);
    }
    return false;
}

/** @brief Define o modo de operação, recusando um segundo modo diferente. */
static bool set_mode(CliOptions *options, CliMode mode)
{
    if (options->mode != CLI_MODE_NONE && options->mode != mode) {
        return false;
    }
    options->mode = mode;
    return true;
}

bool cli_parse(int argc, char **argv, CliOptions *options, char *error,
               size_t error_size)
{
    int i;
    memset(options, 0, sizeof *options);

    for (i = 1; i < argc; i++) {
        const char *argument = argv[i];
        bool has_value = (i + 1 < argc);

        if (strcmp(argument, "-h") == 0 || strcmp(argument, "--help") == 0) {
            options->mode = CLI_MODE_HELP;
            return true;
        }
        if (strcmp(argument, "--version") == 0) {
            options->mode = CLI_MODE_VERSION;
            return true;
        }
        if (strcmp(argument, "-v") == 0 || strcmp(argument, "--viewer") == 0) {
            if (!set_mode(options, CLI_MODE_VIEWER)) {
                return report_cli_error(error, error_size, "modo informado mais de uma vez: ",
                                        argument);
            }
        } else if (strcmp(argument, "-i") == 0 || strcmp(argument, "--interpreter") == 0) {
            if (!set_mode(options, CLI_MODE_INTERPRETER)) {
                return report_cli_error(error, error_size, "modo informado mais de uma vez: ",
                                        argument);
            }
        } else if (strcmp(argument, "--mode") == 0) {
            CliMode mode;
            if (!has_value) {
                return report_cli_error(error, error_size, "falta o valor de ", argument);
            }
            argument = argv[++i];
            if (strcmp(argument, "viewer") == 0) {
                mode = CLI_MODE_VIEWER;
            } else if (strcmp(argument, "interpreter") == 0) {
                mode = CLI_MODE_INTERPRETER;
            } else {
                return report_cli_error(error, error_size,
                                        "modo invalido (use viewer ou interpreter): ", argument);
            }
            if (!set_mode(options, mode)) {
                return report_cli_error(error, error_size, "modo informado mais de uma vez: ",
                                        argument);
            }
        } else if (strcmp(argument, "-cp") == 0 || strcmp(argument, "--classpath") == 0) {
            if (!has_value) {
                return report_cli_error(error, error_size, "falta o diretorio de ", argument);
            }
            options->classpath = argv[++i];
        } else if (strcmp(argument, "-o") == 0 || strcmp(argument, "--output") == 0) {
            if (!has_value) {
                return report_cli_error(error, error_size, "falta o arquivo de ", argument);
            }
            options->output = argv[++i];
        } else if (argument[0] == '-' && argument[1] != '\0') {
            return report_cli_error(error, error_size, "opcao desconhecida: ", argument);
        } else if (options->target != NULL) {
            return report_cli_error(error, error_size, "mais de uma classe informada: ", argument);
        } else {
            options->target = argument;
        }
    }

    if (options->mode == CLI_MODE_NONE) {
        return report_cli_error(error, error_size,
                                "informe o modo: -v (exibidor) ou -i (interpretador)", "");
    }
    if (options->target == NULL) {
        return report_cli_error(error, error_size, "informe a classe ou o arquivo .class", "");
    }
    if (options->output != NULL && options->mode != CLI_MODE_VIEWER) {
        return report_cli_error(error, error_size, "--output so pode ser usado com o exibidor", "");
    }
    return true;
}

/** @brief Indica se @p text termina com @p suffix. */
static bool ends_with(const char *text, const char *suffix)
{
    size_t text_length = strlen(text), suffix_length = strlen(suffix);
    return text_length >= suffix_length && strcmp(text + text_length - suffix_length, suffix) == 0;
}

bool cli_resolve_class_path(const CliOptions *options, char *buffer, size_t size)
{
    const char *directory = options->classpath;
    const char *target = options->target;
    size_t directory_length, i, start;
    int written;

    if (ends_with(target, ".class")) {
        written = (directory == NULL) ? snprintf(buffer, size, "%s", target)
                          : snprintf(buffer, size, "%s/%s", directory, target);
        return written >= 0 && (size_t)written < size;
    }

    if (directory == NULL) {
        directory = ".";
    }
    written = snprintf(buffer, size, "%s/%s.class", directory, target);
    if (written < 0 || (size_t)written >= size) {
        return false;
    }
    /* pacote.Classe -> pacote/Classe (só na parte do nome da classe) */
    directory_length = strlen(directory);
    start = directory_length + 1;
    for (i = start; i + 6 < (size_t)written; i++) {
        if (buffer[i] == '.') {
            buffer[i] = '/';
        }
    }
    return true;
}

void cli_print_usage(FILE *output, const char *program_name)
{
    fprintf(output,
            "Uso:\n"
            "  %s -v [-cp <dir>] <Classe|arquivo.class> [-o <arquivo>]\n"
            "  %s -i [-cp <dir>] <ClassePrincipal>\n"
            "\n"
            "Opcoes:\n"
            "  -v, --viewer, --mode viewer           Leitor/exibidor de arquivos .class\n"
            "  -i, --interpreter, --mode interpreter Interpretador de bytecode\n"
            "  -cp, --classpath <dir>                Diretorio onde ficam os .class\n"
            "                                        (padrao: diretorio atual)\n"
            "  -o, --output <arquivo>                (exibidor) grava a saida em arquivo\n"
            "  -h, --help                            Mostra esta ajuda\n"
            "  --version                             Mostra a versao do programa\n"
            "\n"
            "Exemplos:\n"
            "  %s -v -cp out/java8 Exemplo\n"
            "  %s -v out/java8/Exemplo.class -o exemplo.txt\n"
            "  %s -i -cp out/java8 Exemplo\n",
            program_name, program_name, program_name, program_name, program_name);
}
