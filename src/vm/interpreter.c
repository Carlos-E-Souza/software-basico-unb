/**
 * @file interpreter.c
 * @brief Laço *fetch–decode–execute* com a tabela de despacho `handlers[256]`,
 *        chamada de métodos e desvio para tratadores de exceção.
 */
#include "bytecode/opcodes.h"
#include "classfile/constant_pool.h"
#include "vm/class_loader.h"
#include "vm/descriptor.h"
#include "vm/frame.h"
#include "vm/interpreter.h"

/** @brief Tabela de despacho indexada pelo opcode (montada por interpreter_init()). */
static OpcodeHandler handlers[256];

/** @brief Instrução sem implementação: erro fatal com nome e *offset*. */
static void op_unimplemented(Frame *frame)
{
    uint8_t opcode = frame->code_attr->code[frame->pc];
    const char *mnemonic = opcode_info(opcode)->mnemonic;
    vm_fatal(frame->vm, "instrucao '%s' (0x%02X) nao suportada em pc=%lu",
             mnemonic != NULL ? mnemonic : "?", (unsigned)opcode,
             (unsigned long)frame->pc);
}

void interpreter_init(void)
{
    int i;
    for (i = 0; i < 256; i++) {
        handlers[i] = op_unimplemented;
    }
    exec_load_store_register(handlers);
    exec_stack_register(handlers);
    exec_int_register(handlers);
    exec_float_register(handlers);
    exec_branch_register(handlers);
    exec_object_register(handlers);
    exec_invoke_register(handlers);
    exec_array_register(handlers);
}

OpcodeHandler interpreter_handler(uint8_t opcode)
{
    return handlers[opcode];
}

bool interpreter_is_unimplemented(OpcodeHandler handler)
{
    return handler == op_unimplemented;
}

/**
 * @brief Procura na `exception_table` a primeira entrada que cobre @p pc e aceita a exceção
 *        pendente (`catch_type` 0 ou superclasse) e desvia para ela.
 */
static bool handle_exception(Frame *frame, uint32_t pc)
{
    Vm *vm = frame->vm;
    const ClassFile *class_file = frame->class_ref->class_file;
    const CodeAttribute *code = frame->code_attr;
    uint16_t i;
    for (i = 0; i < code->exception_table_length; i++) {
        const ExceptionTableEntry *entry = &code->exception_table[i];
        if (pc < entry->start_pc || pc >= entry->end_pc) {
            continue;
        }
        if (entry->catch_type != 0) {
            const char *catch_name = constant_pool_get_class_name(class_file, entry->catch_type);
            if (catch_name == NULL ||
                !class_is_assignable(vm, vm->exception->class_ref, catch_name)) {
                if (vm->fatal) {
                    return false;
                }
                continue;
            }
        }
        frame->stack_size = 0;
        frame_push_ref(frame, vm->exception);
        vm->exception = NULL;
        frame->pc = entry->handler_pc;
        return !vm->fatal;
    }
    return false;
}

bool interpreter_step(Frame *frame)
{
    const Vm *vm = frame->vm;
    uint32_t pc = frame->pc;
    const CodeAttribute *code = frame->code_attr;
    frame->next_pc = pc + bytecode_instruction_length(code->code, code->code_length, pc);
    handlers[code->code[pc]](frame);
    if (vm->fatal) {
        return false;
    }
    frame->pc = frame->next_pc;
    if (vm->exception != NULL) {
        return handle_exception(frame, pc);
    }
    return true;
}

/** @brief Devolve o atributo `Code` de um método. */
static const CodeAttribute *find_code_attribute(const MethodInfo *method)
{
    uint16_t i;
    for (i = 0; i < method->attributes_count; i++) {
        if (method->attributes[i].kind == ATTRIBUTE_CODE) {
            return method->attributes[i].info.code;
        }
    }
    return NULL;
}

bool interpreter_call(Vm *vm, const MethodRef *method_ref, const char *descriptor,
                      const Slot *args, uint16_t arg_count, Slot *result)
{
    const CodeAttribute *code;
    Frame *frame;
    uint16_t i;
    bool ok = true;
    result[0] = result[1] = 0;
    if (method_ref->native != NULL) {
        method_ref->native(vm, descriptor, args, result);
        return !vm->fatal && vm->exception == NULL;
    }
    code = find_code_attribute(method_ref->method);
    if (code == NULL) {
        vm_fatal(vm, "metodo abstrato ou nativo sem implementacao em '%s'",
                 method_ref->owner->name);
        return false;
    }
    if (vm->depth >= VM_MAX_DEPTH) {
        vm_throw_new(vm, "java/lang/StackOverflowError", NULL);
        return false;
    }
    frame = frame_create(vm, method_ref->owner, method_ref->method, code);
    if (frame == NULL) {
        vm_fatal(vm, "memoria insuficiente para o frame");
        return false;
    }
    for (i = 0; i < arg_count; i++) {
        frame->locals[i] = args[i];
    }
    vm->depth++;
    while (ok && !frame->returned) {
        ok = interpreter_step(frame);
    }
    vm->depth--;
    if (ok) {
        result[0] = frame->result[0];
        result[1] = frame->result[1];
    }
    frame_free(frame);
    return ok;
}

bool interpreter_call_virtual(Vm *vm, const Object *object, const char *name,
                              const char *descriptor, Slot *result)
{
    RuntimeClass *start = class_of_object(vm, object);
    MethodRef method_ref;
    Slot receiver_argument = (Slot)(uintptr_t)object;
    if (start == NULL) {
        return false;
    }
    if (!class_find_method(start, name, descriptor, &method_ref)) {
        vm_fatal(vm, "metodo %s%s nao encontrado em '%s'", name, descriptor, start->name);
        return false;
    }
    return interpreter_call(vm, &method_ref, descriptor, &receiver_argument, 1, result);
}
