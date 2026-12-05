/**
 * @file native_print.c
 * @brief Simulação de `System.out.print`/`println` (`java/io/PrintStream`)
 *        para todos os tipos.
 *
 * @details O texto de cada valor vem de natives_to_string() (as mesmas
 * regras de `String.valueOf`), e é escrito em UTF-8 em `vm->out`.
 */
#include "vm/interpreter.h"
#include "vm/natives.h"

/** @brief Escreve o valor do parâmetro (se houver) e, opcionalmente, `\n`. */
static void print_value(Vm *vm, const char *descriptor, const Slot *args, bool newline)
{
    if (descriptor[1] != ')') {
        const Object *text = natives_to_string(vm, descriptor + 1, args + 1);
        if (text == NULL) {
            return;
        }
        natives_write_utf16(vm->output, text->as.text.chars, text->as.text.length);
    }
    if (newline) {
        fputc('\n', vm->output);
    }
}

/** @brief `PrintStream.print(x)V`. */
static void native_print(Vm *vm, const char *descriptor, const Slot *args, Slot *result)
{
    (void)result;
    print_value(vm, descriptor, args, false);
}

/** @brief `PrintStream.println()V` e `PrintStream.println(x)V`. */
static void native_println(Vm *vm, const char *descriptor, const Slot *args, Slot *result)
{
    (void)result;
    print_value(vm, descriptor, args, true);
}

/** @brief Gera as linhas `print(x)` e `println(x)` para um tipo de parâmetro. */
#define PRINT_ENTRIES(type)                                     \
    {"java/io/PrintStream", "print", "(" type ")V", native_print},     \
    {"java/io/PrintStream", "println", "(" type ")V", native_println}

const NativeEntry native_print_methods[] = {
    {"java/io/PrintStream", "println", "()V", native_println},
    PRINT_ENTRIES("I"),
    PRINT_ENTRIES("J"),
    PRINT_ENTRIES("F"),
    PRINT_ENTRIES("D"),
    PRINT_ENTRIES("C"),
    PRINT_ENTRIES("Z"),
    PRINT_ENTRIES("[C"),
    PRINT_ENTRIES("Ljava/lang/String;"),
    PRINT_ENTRIES("Ljava/lang/Object;"),
    {NULL, NULL, NULL, NULL}
};
