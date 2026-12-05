/**
 * @file exec_invoke.c
 * @brief Invocação de métodos: `invokevirtual`, `invokespecial`,
 *        `invokestatic`, `invokeinterface` e `invokedynamic` (sem suporte).
 *
 * @details `invokevirtual` e `invokeinterface` usam a mesma busca: sobem a
 * hierarquia a partir da classe real do objeto procurando nome + descritor.
 * `invokestatic` e `invokespecial` procuram a partir da classe do
 * `Methodref`.
 */
#include "classfile/constant_pool.h"
#include "vm/class_loader.h"
#include "vm/descriptor.h"
#include "vm/frame.h"
#include "vm/interpreter.h"

/** @brief Tipo de invocação. */
typedef enum InvokeKind {
    INVOKE_VIRTUAL,  /**< `invokevirtual` e `invokeinterface`. */
    INVOKE_SPECIAL,  /**< `invokespecial`. */
    INVOKE_STATIC    /**< `invokestatic`. */
} InvokeKind;

/** @brief Procura o método a ser chamado a partir de uma classe. */
static bool find_invoke_target(Frame *frame, RuntimeClass *start, const char *class_name,
                               const char *name, const char *descriptor, MethodRef *method_ref)
{
    if (start == NULL) {
        return false;
    }
    if (!class_find_method(start, name, descriptor, method_ref)) {
        vm_fatal(frame->vm, "metodo %s.%s%s nao encontrado", class_name, name, descriptor);
        return false;
    }
    return true;
}

/** @brief Implementação comum das instruções `invoke*`. */
static void invoke_method(Frame *frame, InvokeKind kind)
{
    const ClassFile *class_file = frame->class_ref->class_file;
    const char *class_name, *name, *descriptor, *return_value;
    uint16_t total;
    const Slot *args;
    RuntimeClass *start;
    MethodRef method_ref;
    Slot result[2];
    constant_pool_get_member_ref(class_file, frame_read_code_u2(frame, 1), &class_name, &name,
                                 &descriptor);
    total = (uint16_t)(descriptor_arg_slots(descriptor) + (kind == INVOKE_STATIC ? 0 : 1));
    args = &frame->stack[frame->stack_size - total];
    if (kind == INVOKE_STATIC) {
        start = class_load(frame->vm, class_name);
    } else {
        const Object *receiver = (const Object *)(uintptr_t)args[0];
        if (receiver == NULL) {
            frame->stack_size = (uint16_t)(frame->stack_size - total);
            vm_throw_new(frame->vm, "java/lang/NullPointerException", NULL);
            return;
        }
        start = kind == INVOKE_VIRTUAL ? class_of_object(frame->vm, receiver)
                                       : class_load(frame->vm, class_name);
    }
    if (!find_invoke_target(frame, start, class_name, name, descriptor, &method_ref) ||
        (kind == INVOKE_STATIC && !class_initialize(frame->vm, method_ref.owner))) {
        return;
    }
    frame->stack_size = (uint16_t)(frame->stack_size - total);
    if (!interpreter_call(frame->vm, &method_ref, descriptor, args, total, result)) {
        return;
    }
    return_value = descriptor_return(descriptor);
    if (return_value[0] != 'V') {
        frame_push(frame, result[0]);
        if (descriptor_type_slots(return_value) == 2) {
            frame_push(frame, result[1]);
        }
    }
}

/** @brief `invokevirtual` e `invokeinterface` (mesma busca). */
static void op_invokevirtual(Frame *frame)
{
    invoke_method(frame, INVOKE_VIRTUAL);
}

/** @brief `invokespecial`: construtores, métodos privados e `super.metodo()`. */
static void op_invokespecial(Frame *frame)
{
    invoke_method(frame, INVOKE_SPECIAL);
}

/** @brief `invokestatic`. */
static void op_invokestatic(Frame *frame)
{
    invoke_method(frame, INVOKE_STATIC);
}

/** @brief `invokedynamic`: fora do escopo, erro fatal. */
static void op_invokedynamic(Frame *frame)
{
    vm_fatal(frame->vm, "invokedynamic nao suportado (lambdas e afins estao fora do escopo)");
}

void exec_invoke_register(OpcodeHandler *table)
{
    table[0xB6] = op_invokevirtual;
    table[0xB7] = op_invokespecial;
    table[0xB8] = op_invokestatic;
    table[0xB9] = op_invokevirtual;
    table[0xBA] = op_invokedynamic;
}
