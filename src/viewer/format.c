/**
 * @file format.c
 * @brief Formatação geral do exibidor: flags de acesso, indentação, texto
 *        MUTF-8 na tela e linhas no formato `Rotulo: valor`.
 */
#include <stdlib.h>
#include <string.h>

#include "common/mutf8.h"
#include "viewer/printer_internal.h"

/** @brief Bits de contexto usados na tabela de flags. */
enum {
    VALID_FOR_CLASS = 1 << FLAGS_CLASS,             /**< Válida para classes. */
    VALID_FOR_FIELD = 1 << FLAGS_FIELD,             /**< Válida para campos. */
    VALID_FOR_METHOD = 1 << FLAGS_METHOD,           /**< Válida para métodos. */
    VALID_FOR_INNER_CLASS = 1 << FLAGS_INNER_CLASS, /**< Válida para classes internas. */
    /** Válida em todos os contextos. */
    VALID_FOR_ALL = VALID_FOR_CLASS | VALID_FOR_FIELD | VALID_FOR_METHOD | VALID_FOR_INNER_CLASS
};

/** @brief Uma flag de acesso: bit, nome e contextos em que é válida. */
typedef struct FlagName {
    uint16_t flag_bit; /**< Valor do bit. */
    const char *name;  /**< Nome exibido (como no jclasslib). */
    int contexts;      /**< Combinação de VALID_FOR_*. */
} FlagName;

/** @brief Tabela das flags de acesso, na ordem usada para exibição. */
static const FlagName FLAG_NAMES[] = {
    {ACC_PUBLIC, "public", VALID_FOR_ALL},
    {ACC_PRIVATE, "private", VALID_FOR_FIELD | VALID_FOR_METHOD | VALID_FOR_INNER_CLASS},
    {ACC_PROTECTED, "protected", VALID_FOR_FIELD | VALID_FOR_METHOD | VALID_FOR_INNER_CLASS},
    {ACC_STATIC, "static", VALID_FOR_FIELD | VALID_FOR_METHOD | VALID_FOR_INNER_CLASS},
    {ACC_FINAL, "final", VALID_FOR_ALL},
    {ACC_SUPER, "super", VALID_FOR_CLASS},
    {ACC_SYNCHRONIZED, "synchronized", VALID_FOR_METHOD},
    {ACC_VOLATILE, "volatile", VALID_FOR_FIELD},
    {ACC_BRIDGE, "bridge", VALID_FOR_METHOD},
    {ACC_TRANSIENT, "transient", VALID_FOR_FIELD},
    {ACC_VARARGS, "varargs", VALID_FOR_METHOD},
    {ACC_NATIVE, "native", VALID_FOR_METHOD},
    {ACC_INTERFACE, "interface", VALID_FOR_CLASS | VALID_FOR_INNER_CLASS},
    {ACC_ABSTRACT, "abstract", VALID_FOR_CLASS | VALID_FOR_METHOD | VALID_FOR_INNER_CLASS},
    {ACC_STRICT, "strict", VALID_FOR_METHOD},
    {ACC_SYNTHETIC, "synthetic", VALID_FOR_ALL},
    {ACC_ANNOTATION, "annotation", VALID_FOR_CLASS | VALID_FOR_INNER_CLASS},
    {ACC_ENUM, "enum", VALID_FOR_CLASS | VALID_FOR_FIELD | VALID_FOR_INNER_CLASS},
};

void format_access_flags(char *buffer, size_t size, uint16_t flags,
                         FlagContext context)
{
    size_t i, used = 0;
    int mask = 1 << context;
    if (size == 0) {
        return;
    }
    buffer[0] = '\0';
    for (i = 0; i < sizeof FLAG_NAMES / sizeof FLAG_NAMES[0]; i++) {
        const FlagName *flag = &FLAG_NAMES[i];
        if ((flags & flag->flag_bit) != 0 && (flag->contexts & mask) != 0) {
            int written = snprintf(buffer + used, size - used, "%s%s",
                                   used > 0 ? " " : "", flag->name);
            if (written < 0 || (size_t)written >= size - used) {
                return; /* buffer cheio: resultado truncado */
            }
            used += (size_t)written;
        }
    }
}

void print_indent(FILE *output, int count)
{
    fprintf(output, "%*s", count, "");
}

/** @brief Escreve um código Unicode em UTF-8. */
static void write_code_point_utf8(FILE *output, uint32_t code_point)
{
    if (code_point < 0x80u) {
        fputc((int)code_point, output);
    } else if (code_point < 0x800u) {
        fputc((int)(0xC0u | (code_point >> 6)), output);
        fputc((int)(0x80u | (code_point & 0x3Fu)), output);
    } else if (code_point < 0x10000u) {
        fputc((int)(0xE0u | (code_point >> 12)), output);
        fputc((int)(0x80u | ((code_point >> 6) & 0x3Fu)), output);
        fputc((int)(0x80u | (code_point & 0x3Fu)), output);
    } else {
        fputc((int)(0xF0u | (code_point >> 18)), output);
        fputc((int)(0x80u | ((code_point >> 12) & 0x3Fu)), output);
        fputc((int)(0x80u | ((code_point >> 6) & 0x3Fu)), output);
        fputc((int)(0x80u | (code_point & 0x3Fu)), output);
    }
}

void print_mutf8(FILE *output, const char *bytes, size_t length)
{
    const uint8_t *utf8_bytes = (const uint8_t *)bytes;
    size_t count = mutf8_to_utf16(utf8_bytes, length, NULL);
    uint16_t *units;
    size_t i;

    if (count == 0) {
        return;
    }
    units = malloc(count * sizeof *units);
    if (units == NULL) {
        fwrite(bytes, 1, length, output); /* sem memória: escreve os bytes brutos */
        return;
    }
    mutf8_to_utf16(utf8_bytes, length, units);
    for (i = 0; i < count; i++) {
        uint16_t unit = units[i];
        if (unit >= 0xD800u && unit <= 0xDBFFu && i + 1 < count &&
            units[i + 1] >= 0xDC00u && units[i + 1] <= 0xDFFFu) {
            uint32_t code_point = 0x10000u + (((uint32_t)unit - 0xD800u) << 10) +
                          ((uint32_t)units[i + 1] - 0xDC00u);
            write_code_point_utf8(output, code_point);
            i++;
        } else if (unit == '\n') {
            fputs("\\n", output);
        } else if (unit == '\t') {
            fputs("\\t", output);
        } else if (unit == '\r') {
            fputs("\\r", output);
        } else if (unit < 0x20u || unit == 0x7Fu || (unit >= 0xD800u && unit <= 0xDFFFu)) {
            fprintf(output, "\\u%04X", (unsigned)unit);
        } else {
            write_code_point_utf8(output, unit);
        }
    }
    free(units);
}

void print_label(FILE *output, int indent, const char *label)
{
    print_indent(output, indent);
    fprintf(output, "%s:%*s", label, (int)(LABEL_WIDTH - strlen(label)), "");
}

void print_ref_line(FILE *output, const ClassFile *class_file, int indent,
                    const char *label, uint16_t index)
{
    print_label(output, indent, label);
    print_cp_ref(output, class_file, index);
    fputc('\n', output);
}

void print_number_line(FILE *output, int indent, const char *label,
                       unsigned long value)
{
    print_label(output, indent, label);
    fprintf(output, "%lu\n", value);
}

void print_flags_line(FILE *output, int indent, uint16_t flags,
                      FlagContext context)
{
    char names[FLAGS_BUFFER_SIZE];
    format_access_flags(names, sizeof names, flags, context);
    print_label(output, indent, "Access flags");
    fprintf(output, "0x%04X [%s]\n", (unsigned)flags, names);
}

void print_section(FILE *output, const char *title, long count)
{
    if (count >= 0) {
        fprintf(output, "\n=== %s (count = %ld) ===\n", title, count);
    } else {
        fprintf(output, "\n=== %s ===\n", title);
    }
}
