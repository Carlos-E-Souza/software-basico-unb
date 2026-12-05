/**
 * @file native_string.c
 * @brief Métodos nativos de `java/lang/String` e construtores,
 *        `length()` e `toString()` de `StringBuilder`/`StringBuffer`.
 *        `append` e `valueOf` ficam em native_text.c.
 */
#include <stdio.h>
#include <string.h>

#include "vm/frame.h"
#include "vm/heap.h"
#include "vm/interpreter.h"
#include "vm/natives.h"

/** @brief Devolve o texto de um argumento, lançando `NullPointerException` se nulo. */
static Text *argument_text(Vm *vm, Slot slot)
{
    Object *object = (Object *)(uintptr_t)slot;
    if (object == NULL) {
        vm_throw_new(vm, "java/lang/NullPointerException", NULL);
        return NULL;
    }
    return &object->as.text;
}

/** @brief Lança `StringIndexOutOfBoundsException` com a mensagem do Java 8. */
static void throw_string_index_out_of_bounds(Vm *vm, int32_t value)
{
    char message[48];
    sprintf(message, "String index out of range: %ld", (long)value);
    vm_throw_new(vm, "java/lang/StringIndexOutOfBoundsException", message);
}

/**
 * @brief Construtores de `String`, `StringBuilder` e `StringBuffer` (`(I)`: capacidade,
 *        ignorada).
 */
static void string_init(Vm *vm, const char *descriptor, const Slot *args, Slot *result)
{
    Text *self = natives_this_text(args);
    const Text *source;
    (void)result;
    if (descriptor[1] == ')' || descriptor[1] == 'I') {
        return;
    }
    if (descriptor[1] == '[') {
        const Object *chars = (const Object *)(uintptr_t)args[1];
        if (chars == NULL) {
            vm_throw_new(vm, "java/lang/NullPointerException", NULL);
        } else if (chars->kind == OBJECT_ARRAY && strcmp(chars->as.array.type, "[C") == 0) {
            natives_text_append(vm, self, chars->as.array.data, chars->as.array.length);
        }
        return;
    }
    source = argument_text(vm, args[1]);
    if (source != NULL) {
        natives_text_append(vm, self, source->chars, source->length);
    }
}

/** @brief `length()I` de `String`, `StringBuilder` e `StringBuffer`. */
static void string_length(Vm *vm, const char *descriptor, const Slot *args, Slot *result)
{
    const Text *self = natives_this_text(args);
    (void)vm;
    (void)descriptor;
    result[0] = (Slot)self->length;
}

/** @brief `String.charAt(I)C`. */
static void string_char_at(Vm *vm, const char *descriptor, const Slot *args, Slot *result)
{
    const Text *self = natives_this_text(args);
    int32_t index = slot_to_int(args[1]);
    (void)descriptor;
    if (index < 0 || index >= self->length) {
        throw_string_index_out_of_bounds(vm, index);
        return;
    }
    result[0] = self->chars[index];
}

/** @brief `String.equals(Object)Z`: mesmo conteúdo. */
static void string_equals(Vm *vm, const char *descriptor, const Slot *args, Slot *result)
{
    const Text *self = natives_this_text(args);
    const Object *other = (const Object *)(uintptr_t)args[1];
    (void)vm;
    (void)descriptor;
    result[0] = 0;
    if (!natives_is_string(other) || other->as.text.length != self->length) {
        return;
    }
    result[0] = self->length == 0 ||
                memcmp(self->chars, other->as.text.chars,
                       (size_t)self->length * sizeof(uint16_t)) == 0;
}

/** @brief `String.concat(String)`. */
static void string_concat(Vm *vm, const char *descriptor, const Slot *args, Slot *result)
{
    const Text *self = natives_this_text(args);
    const Text *other = argument_text(vm, args[1]);
    Object *created;
    (void)descriptor;
    if (other == NULL) {
        return;
    }
    created = heap_new_string(vm, self->chars, self->length);
    if (created != NULL) {
        natives_text_append(vm, &created->as.text, other->chars, other->length);
        result[0] = (Slot)(uintptr_t)created;
    }
}

/** @brief `String.substring(I)` e `String.substring(II)`, com as exceções do Java 8. */
static void string_substring(Vm *vm, const char *descriptor, const Slot *args, Slot *result)
{
    const Text *self = natives_this_text(args);
    int32_t begin = slot_to_int(args[1]);
    int32_t end = descriptor[2] == 'I' ? slot_to_int(args[2]) : self->length;
    if (begin < 0) {
        throw_string_index_out_of_bounds(vm, begin);
    } else if (end > self->length) {
        throw_string_index_out_of_bounds(vm, end);
    } else if (begin > end) {
        throw_string_index_out_of_bounds(vm, end - begin);
    } else {
        result[0] = (Slot)(uintptr_t)heap_new_string(vm, self->chars + begin, end - begin);
    }
}

/** @brief `String.indexOf(I)I` e `String.indexOf(String)I`. */
static void string_index_of(Vm *vm, const char *descriptor, const Slot *args, Slot *result)
{
    const Text *self = natives_this_text(args);
    const Text *needle;
    int32_t i;
    result[0] = (Slot)-1;
    if (descriptor[1] == 'I') {
        for (i = 0; i < self->length; i++) {
            if (self->chars[i] == args[1]) {
                result[0] = (Slot)i;
                return;
            }
        }
        return;
    }
    needle = argument_text(vm, args[1]);
    for (i = 0; needle != NULL && i + needle->length <= self->length; i++) {
        if (needle->length == 0 ||
            memcmp(self->chars + i, needle->chars, (size_t)needle->length * 2) == 0) {
            result[0] = (Slot)i;
            return;
        }
    }
}

/** @brief `String.hashCode()I`: `s[0]*31^(n-1) + ... + s[n-1]`. */
static void string_hash_code(Vm *vm, const char *descriptor, const Slot *args, Slot *result)
{
    const Text *self = natives_this_text(args);
    uint32_t hash = 0;
    int32_t i;
    (void)vm;
    (void)descriptor;
    for (i = 0; i < self->length; i++) {
        hash = 31u * hash + self->chars[i];
    }
    result[0] = hash;
}

/** @brief `toString()` de `String` (ela mesma) e de `StringBuilder`/`StringBuffer` (cópia). */
static void string_to_string(Vm *vm, const char *descriptor, const Slot *args, Slot *result)
{
    Object *self = (Object *)(uintptr_t)args[0];
    const Text *text = &self->as.text;
    (void)descriptor;
    if (natives_is_string(self)) {
        result[0] = args[0];
    } else {
        result[0] = (Slot)(uintptr_t)heap_new_string(vm, text->chars, text->length);
    }
}

/** @brief Gera as linhas comuns a `StringBuilder` e `StringBuffer`. */
#define BUILDER_ENTRIES(class_name)                                         \
    {class_name, "<init>", "()V", string_init},                             \
    {class_name, "<init>", "(I)V", string_init},                            \
    {class_name, "<init>", "(Ljava/lang/String;)V", string_init},           \
    {class_name, "length", "()I", string_length},                           \
    {class_name, "toString", "()Ljava/lang/String;", string_to_string}

const NativeEntry native_string_methods[] = {
    {"java/lang/String", "<init>", "()V", string_init},
    {"java/lang/String", "<init>", "(Ljava/lang/String;)V", string_init},
    {"java/lang/String", "<init>", "([C)V", string_init},
    {"java/lang/String", "length", "()I", string_length},
    {"java/lang/String", "charAt", "(I)C", string_char_at},
    {"java/lang/String", "equals", "(Ljava/lang/Object;)Z", string_equals},
    {"java/lang/String", "concat", "(Ljava/lang/String;)Ljava/lang/String;", string_concat},
    {"java/lang/String", "substring", "(I)Ljava/lang/String;", string_substring},
    {"java/lang/String", "substring", "(II)Ljava/lang/String;", string_substring},
    {"java/lang/String", "indexOf", "(I)I", string_index_of},
    {"java/lang/String", "indexOf", "(Ljava/lang/String;)I", string_index_of},
    {"java/lang/String", "hashCode", "()I", string_hash_code},
    {"java/lang/String", "toString", "()Ljava/lang/String;", string_to_string},
    BUILDER_ENTRIES("java/lang/StringBuilder"),
    BUILDER_ENTRIES("java/lang/StringBuffer"),
    {NULL, NULL, NULL, NULL}
};
