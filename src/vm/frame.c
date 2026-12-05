/**
 * @file frame.c
 * @brief Frames: criação, pilha de operandos (cat. 1 e cat. 2), variáveis
 *        locais e leitura dos operandos do bytecode.
 */
#include <stdlib.h>
#include <string.h>

#include "vm/frame.h"
#include "vm/interpreter.h"

Frame *frame_create(Vm *vm, RuntimeClass *class_ref, const MethodInfo *method,
                    const CodeAttribute *code)
{
    Frame *frame = calloc(1, sizeof *frame);
    if (frame == NULL) {
        return NULL;
    }
    frame->vm = vm;
    frame->class_ref = class_ref;
    frame->method = method;
    frame->code_attr = code;
    /* Um bloco só: locais e, em seguida, a pilha (+1 evita calloc de 0). */
    frame->locals = calloc((size_t)code->max_locals + code->max_stack + 1, sizeof(Slot));
    if (frame->locals == NULL) {
        free(frame);
        return NULL;
    }
    frame->stack = frame->locals + code->max_locals;
    return frame;
}

void frame_free(Frame *frame)
{
    if (frame == NULL) {
        return;
    }
    free(frame->locals);
    free(frame);
}

void frame_push(Frame *frame, Slot value)
{
    if (frame->stack_size >= frame->code_attr->max_stack) {
        vm_fatal(frame->vm, "pilha de operandos cheia (max_stack = %u)",
                 (unsigned)frame->code_attr->max_stack);
        return;
    }
    frame->stack[frame->stack_size] = value;
    frame->stack_size++;
}

Slot frame_pop(Frame *frame)
{
    if (frame->stack_size == 0) {
        vm_fatal(frame->vm, "pilha de operandos vazia");
        return 0;
    }
    frame->stack_size--;
    return frame->stack[frame->stack_size];
}

int32_t slot_to_int(Slot slot)
{
    if (slot <= (Slot)INT32_MAX) {
        return (int32_t)slot;
    }
    return -(int32_t)(~slot) - 1;
}

int64_t slots_to_long(Slot high, Slot low)
{
    uint64_t bits = ((uint64_t)high << 32) | low;
    if (bits <= (uint64_t)INT64_MAX) {
        return (int64_t)bits;
    }
    return -(int64_t)(~bits) - 1;
}

void frame_push_int(Frame *frame, int32_t value)
{
    frame_push(frame, (Slot)value);
}

int32_t frame_pop_int(Frame *frame)
{
    return slot_to_int(frame_pop(frame));
}

void frame_push_float(Frame *frame, float value)
{
    Slot bits;
    memcpy(&bits, &value, sizeof bits);
    frame_push(frame, bits);
}

float frame_pop_float(Frame *frame)
{
    Slot bits = frame_pop(frame);
    float value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

void frame_push_long(Frame *frame, int64_t value)
{
    uint64_t bits = (uint64_t)value;
    frame_push(frame, (Slot)(bits >> 32));
    frame_push(frame, (Slot)bits);
}

int64_t frame_pop_long(Frame *frame)
{
    Slot low = frame_pop(frame);
    Slot high = frame_pop(frame);
    return slots_to_long(high, low);
}

void frame_push_double(Frame *frame, double value)
{
    int64_t bits;
    memcpy(&bits, &value, sizeof bits);
    frame_push_long(frame, bits);
}

double frame_pop_double(Frame *frame)
{
    int64_t bits = frame_pop_long(frame);
    double value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

void frame_push_ref(Frame *frame, const Object *reference)
{
    frame_push(frame, (Slot)(uintptr_t)reference);
}

Object *frame_pop_ref(Frame *frame)
{
    return (Object *)(uintptr_t)frame_pop(frame);
}

Slot frame_load(Frame *frame, uint32_t index)
{
    if (index >= frame->code_attr->max_locals) {
        vm_fatal(frame->vm, "variavel local %lu fora de max_locals",
                 (unsigned long)index);
        return 0;
    }
    return frame->locals[index];
}

void frame_store(Frame *frame, uint32_t index, Slot value)
{
    if (index >= frame->code_attr->max_locals) {
        vm_fatal(frame->vm, "variavel local %lu fora de max_locals",
                 (unsigned long)index);
        return;
    }
    frame->locals[index] = value;
}

uint8_t frame_read_code_u1(const Frame *frame, uint32_t offset)
{
    return frame->code_attr->code[frame->pc + offset];
}

uint16_t frame_read_code_u2(const Frame *frame, uint32_t offset)
{
    const uint8_t *code = frame->code_attr->code;
    return (uint16_t)((code[frame->pc + offset] << 8) | code[frame->pc + offset + 1]);
}
