/**
 * @file number_format.c
 * @brief Implementação da formatação de números de ponto flutuante no estilo Java.
 */
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common/number_format.h"

/**
 * @brief Obtém os dígitos significativos mínimos (a menor precisão de `%e` que reproduz o
 *        valor) e o expoente decimal de um valor finito e não nulo.
 */
static void shortest_digits(double magnitude, int max_digits, int is_float,
                            char digits[20], int *exponent)
{
    char text[40];
    const char *cursor;
    size_t digit_count = 0;
    int precision;
    int subnormal = is_float ? (magnitude < FLT_MIN) : (magnitude < DBL_MIN);

    for (precision = subnormal ? 2 : 1; precision <= max_digits; precision++) {
        double back;
        snprintf(text, sizeof text, "%.*e", precision - 1, magnitude);
        back = strtod(text, NULL);
        if (is_float ? ((float)back == (float)magnitude) : (back == magnitude)) {
            break;
        }
    }
    for (cursor = text; *cursor != '\0' && *cursor != 'e' && digit_count < 19; cursor++) {
        if (*cursor >= '0' && *cursor <= '9') {
            digits[digit_count++] = *cursor;
        }
    }
    while (digit_count > 1 && digits[digit_count - 1] == '0') {
        digit_count--;
    }
    digits[digit_count] = '\0';
    *exponent = (*cursor == 'e') ? atoi(cursor + 1) : 0;
}

/**
 * @brief Monta o texto final a partir de sinal, dígitos e expoente: notação decimal se 10⁻³
 *        ≤ |x| < 10⁷, senão `d.ddd` + `E` + expoente (como o Java).
 */
static void build_text(char *buffer, size_t size, int negative,
                       const char *digits, int exponent)
{
    char text[NUMBER_FORMAT_SIZE + 16];
    size_t length = strlen(digits), position = 0;
    int i;

    if (negative) {
        text[position++] = '-';
    }
    if (exponent >= -3 && exponent < 7) {
        if (exponent >= 0) {
            for (i = 0; i <= exponent; i++) {
                text[position++] = (size_t)i < length ? digits[i] : '0';
            }
            text[position++] = '.';
            if ((size_t)exponent + 1 < length) {
                for (i = exponent + 1; (size_t)i < length; i++) {
                    text[position++] = digits[i];
                }
            } else {
                text[position++] = '0';
            }
        } else {
            text[position++] = '0';
            text[position++] = '.';
            for (i = 0; i < -exponent - 1; i++) {
                text[position++] = '0';
            }
            for (i = 0; (size_t)i < length; i++) {
                text[position++] = digits[i];
            }
        }
        text[position] = '\0';
    } else {
        text[position++] = digits[0];
        text[position++] = '.';
        if (length > 1) {
            for (i = 1; (size_t)i < length; i++) {
                text[position++] = digits[i];
            }
        } else {
            text[position++] = '0';
        }
        snprintf(text + position, sizeof text - position, "E%d", exponent);
    }
    snprintf(buffer, size, "%s", text);
}

/** @brief Implementação comum de java_format_double() e java_format_float(). */
static void format_java_number(char *buffer, size_t size, double value, int max_digits,
                               int is_float)
{
    char digits[20];
    int exponent;
    if (isnan(value)) {
        snprintf(buffer, size, "NaN");
    } else if (isinf(value)) {
        snprintf(buffer, size, value > 0 ? "Infinity" : "-Infinity");
    } else if (value == 0.0) {
        snprintf(buffer, size, signbit(value) ? "-0.0" : "0.0");
    } else {
        shortest_digits(fabs(value), max_digits, is_float, digits, &exponent);
        build_text(buffer, size, value < 0, digits, exponent);
    }
}

void java_format_double(char *buffer, size_t size, double value)
{
    format_java_number(buffer, size, value, 17, 0);
}

void java_format_float(char *buffer, size_t size, float value)
{
    format_java_number(buffer, size, (double)value, 9, 1);
}
