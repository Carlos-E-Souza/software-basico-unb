/**
 * @file exec_object.c
 * @brief Objetos e campos: `new`, `getfield`, `putfield`, `getstatic`,
 *        `putstatic`, `instanceof`, `checkcast`, `athrow`, `monitorenter`
 *        e `monitorexit`.
 *
 * @details Campos são localizados por nome + descritor subindo a
 * hierarquia a cada execução. Os monitores não têm efeito
 * (sem threads).
 */
#include <string.h>

#include "classfile/constant_pool.h"
#include "vm/class_loader.h"
#include "vm/descriptor.h"
#include "vm/frame.h"
#include "vm/heap.h"
#include "vm/interpreter.h"

/** @brief Tamanho do buffer da mensagem de `ClassCastException`. */
#define CAST_MESSAGE_SIZE 600

/** @brief Resolve o `Fieldref` do operando u2 da instrução. */
static RuntimeClass *resolve_field(Frame *frame, const char **name, const char **descriptor)
{
    const char *class_name;
    constant_pool_get_member_ref(frame->class_ref->class_file, frame_read_code_u2(frame, 1),
                                 &class_name, name, descriptor);
    return class_load(frame->vm, class_name);
}

/** @brief Empilha o valor de um campo conforme o descritor. */
static void push_field(Frame *frame, const char *descriptor, const Field *field)
{
    frame_push(frame, field->value[0]);
    if (descriptor_type_slots(descriptor) == 2) {
        frame_push(frame, field->value[1]);
    }
}

/** @brief Desempilha um valor para um campo conforme o descritor. */
static void pop_field(Frame *frame, const char *descriptor, Slot *value)
{
    if (descriptor_type_slots(descriptor) == 2) {
        value[1] = frame_pop(frame);
    }
    value[0] = frame_pop(frame);
}

/** @brief `new`: cria uma instância da classe do operando. */
static void op_new(Frame *frame)
{
    const char *name = constant_pool_get_class_name(frame->class_ref->class_file,
                                                    frame_read_code_u2(frame, 1));
    RuntimeClass *class_ref = class_load(frame->vm, name);
    const Object *object;
    if (class_ref == NULL || !class_initialize(frame->vm, class_ref)) {
        return;
    }
    object = heap_new_object(frame->vm, class_ref);
    if (object != NULL) {
        frame_push_ref(frame, object);
    }
}

/** @brief `getfield`/`putfield`: lê ou escreve um campo de instância. */
static void op_field(Frame *frame)
{
    bool is_put = frame_read_code_u1(frame, 0) == 0xB5;
    const char *name, *descriptor;
    const RuntimeClass *class_ref = resolve_field(frame, &name, &descriptor);
    const Field *declaration = class_ref != NULL ? class_find_field(class_ref, name,
                                                                    descriptor) : NULL;
    Slot value[2] = {0, 0};
    Object *object;
    Field *field;
    if (declaration == NULL) {
        vm_fatal(frame->vm, "campo %s:%s nao encontrado", class_ref != NULL ? name : "?",
                 class_ref != NULL ? descriptor : "?");
        return;
    }
    if (is_put) {
        pop_field(frame, descriptor, value);
    }
    object = frame_pop_ref(frame);
    if (frame->vm->fatal) {
        return;
    }
    if (object == NULL) {
        vm_throw_new(frame->vm, "java/lang/NullPointerException", NULL);
        return;
    }
    field = object_field(object, declaration);
    if (is_put) {
        field->value[0] = value[0];
        field->value[1] = value[1];
    } else {
        push_field(frame, descriptor, field);
    }
}

/** @brief `getstatic`/`putstatic`: lê ou escreve um campo estático. */
static void op_static(Frame *frame)
{
    const char *name, *descriptor;
    RuntimeClass *owner = NULL;
    RuntimeClass *class_ref = resolve_field(frame, &name, &descriptor);
    Field *field = class_ref != NULL
                       ? class_find_static(frame->vm, class_ref, name, descriptor, &owner)
                       : NULL;
    if (field == NULL) {
        vm_fatal(frame->vm, "campo estatico %s:%s nao encontrado",
                 class_ref != NULL ? name : "?", class_ref != NULL ? descriptor : "?");
        return;
    }
    if (!class_initialize(frame->vm, owner)) {
        return;
    }
    if (frame_read_code_u1(frame, 0) == 0xB3) {
        pop_field(frame, descriptor, field->value);
    } else {
        push_field(frame, descriptor, field);
    }
}

/** @brief `instanceof`/`checkcast`: testa o tipo de uma referência. */
static void op_type_check(Frame *frame)
{
    const char *target = constant_pool_get_class_name(frame->class_ref->class_file,
                                                      frame_read_code_u2(frame, 1));
    const Object *object = frame_pop_ref(frame);
    bool is_instance = object != NULL && object_is_instance(frame->vm, object, target);
    if (frame_read_code_u1(frame, 0) == 0xC1) {
        frame_push_int(frame, is_instance ? 1 : 0);
        return;
    }
    frame_push_ref(frame, object);
    if (object != NULL && !is_instance && !frame->vm->fatal) {
        char message[CAST_MESSAGE_SIZE];
        size_t used;
        descriptor_dotted_name(message, sizeof message / 2, object_type_name(object));
        used = strlen(message);
        strcpy(message + used, " cannot be cast to ");
        used = strlen(message);
        descriptor_dotted_name(message + used, sizeof message - used, target);
        vm_throw_new(frame->vm, "java/lang/ClassCastException", message);
    }
}

/** @brief `athrow`: lança a exceção do topo da pilha. */
static void op_athrow(Frame *frame)
{
    Object *exception = frame_pop_ref(frame);
    if (frame->vm->fatal) {
        return;
    }
    if (exception == NULL) {
        vm_throw_new(frame->vm, "java/lang/NullPointerException", NULL);
    } else {
        vm_throw(frame->vm, exception);
    }
}

/** @brief `monitorenter`/`monitorexit`: sem efeito (monothread). */
static void op_monitor(Frame *frame)
{
    if (frame_pop_ref(frame) == NULL && !frame->vm->fatal) {
        vm_throw_new(frame->vm, "java/lang/NullPointerException", NULL);
    }
}

void exec_object_register(OpcodeHandler *table)
{
    table[0xB2] = table[0xB3] = op_static;
    table[0xB4] = table[0xB5] = op_field;
    table[0xBB] = op_new;
    table[0xBF] = op_athrow;
    table[0xC0] = table[0xC1] = op_type_check;
    table[0xC2] = table[0xC3] = op_monitor;
}
