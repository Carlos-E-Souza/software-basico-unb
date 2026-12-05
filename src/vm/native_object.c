/**
 * @file native_object.c
 * @brief Métodos nativos de `java/lang/Object` e de `java/lang/Throwable`
 *        (herdados por todas as exceções).
 */
#include <stdio.h>
#include <string.h>

#include "vm/descriptor.h"
#include "vm/heap.h"
#include "vm/interpreter.h"
#include "vm/natives.h"

/** @brief Tamanho do buffer de `Object.toString()`. */
#define OBJECT_TEXT_SIZE 600

/** @brief `Object.<init>()V`: não faz nada. */
static void object_init(Vm *vm, const char *descriptor, const Slot *args, Slot *result)
{
    (void)vm;
    (void)descriptor;
    (void)args;
    (void)result;
}

/** @brief `Object.equals(Object)Z`: igualdade de referências. */
static void object_equals(Vm *vm, const char *descriptor, const Slot *args, Slot *result)
{
    (void)vm;
    (void)descriptor;
    result[0] = args[0] == args[1] ? 1u : 0u;
}

/** @brief `Object.hashCode()I`: o endereço do objeto (32 bits). */
static void object_hash_code(Vm *vm, const char *descriptor, const Slot *args, Slot *result)
{
    (void)vm;
    (void)descriptor;
    result[0] = args[0];
}

/**
 * @brief `Object.toString()`: `nome.da.Classe@hash`, com o `hashCode()` virtual em
 *        hexadecimal.
 */
static void object_to_string(Vm *vm, const char *descriptor, const Slot *args, Slot *result)
{
    Object *self = (Object *)(uintptr_t)args[0];
    const char *name = self->kind == OBJECT_ARRAY ? self->as.array.type : self->class_ref->name;
    char text[OBJECT_TEXT_SIZE];
    Slot hash[2];
    (void)descriptor;
    if (!interpreter_call_virtual(vm, self, "hashCode", "()I", hash)) {
        return;
    }
    descriptor_dotted_name(text, OBJECT_TEXT_SIZE - 12, name);
    sprintf(text + strlen(text), "@%lx", (unsigned long)hash[0]);
    result[0] = (Slot)(uintptr_t)heap_new_string_utf8(vm, text);
}

/** @brief `Throwable.<init>()V` e `Throwable.<init>(String)V`. */
static void throwable_init(Vm *vm, const char *descriptor, const Slot *args, Slot *result)
{
    Field *field = natives_message_field((Object *)(uintptr_t)args[0]);
    (void)vm;
    (void)result;
    if (descriptor[1] != ')') {
        field->value[0] = args[1];
    }
}

/** @brief `Throwable.getMessage()`. */
static void throwable_get_message(Vm *vm, const char *descriptor, const Slot *args,
                                  Slot *result)
{
    Field *field = natives_message_field((Object *)(uintptr_t)args[0]);
    (void)vm;
    (void)descriptor;
    result[0] = field->value[0];
}

/** @brief `Throwable.toString()`: `nome.da.Classe` ou `nome.da.Classe: mensagem`. */
static void throwable_to_string(Vm *vm, const char *descriptor, const Slot *args, Slot *result)
{
    Object *self = (Object *)(uintptr_t)args[0];
    Field *field = natives_message_field(self);
    const Object *message = field != NULL ? (const Object *)(uintptr_t)field->value[0] : NULL;
    char name[OBJECT_TEXT_SIZE];
    Object *text;
    (void)descriptor;
    descriptor_dotted_name(name, sizeof name - 2, self->class_ref->name);
    if (message != NULL) {
        strcat(name, ": ");
    }
    text = heap_new_string_utf8(vm, name);
    if (text != NULL && message != NULL) {
        natives_text_append(vm, &text->as.text, message->as.text.chars, message->as.text.length);
    }
    result[0] = (Slot)(uintptr_t)text;
}

/** @brief `Throwable.printStackTrace()`: imprime `toString()` em `stderr`. */
static void throwable_print_stack_trace(Vm *vm, const char *descriptor, const Slot *args,
                                        Slot *result)
{
    Slot text[2];
    const Object *string;
    (void)descriptor;
    (void)result;
    fflush(vm->output);
    if (!interpreter_call_virtual(vm, (Object *)(uintptr_t)args[0], "toString",
                                  "()Ljava/lang/String;", text)) {
        return;
    }
    string = (Object *)(uintptr_t)text[0];
    if (string != NULL) {
        natives_write_utf16(stderr, string->as.text.chars, string->as.text.length);
    }
    fputc('\n', stderr);
}

const NativeEntry native_object_methods[] = {
    {"java/lang/Object", "<init>", "()V", object_init},
    {"java/lang/Object", "equals", "(Ljava/lang/Object;)Z", object_equals},
    {"java/lang/Object", "hashCode", "()I", object_hash_code},
    {"java/lang/Object", "toString", "()Ljava/lang/String;", object_to_string},
    {"java/lang/Throwable", "<init>", "()V", throwable_init},
    {"java/lang/Throwable", "<init>", "(Ljava/lang/String;)V", throwable_init},
    {"java/lang/Throwable", "getMessage", "()Ljava/lang/String;", throwable_get_message},
    {"java/lang/Throwable", "toString", "()Ljava/lang/String;", throwable_to_string},
    {"java/lang/Throwable", "printStackTrace", "()V", throwable_print_stack_trace},
    {NULL, NULL, NULL, NULL}
};
