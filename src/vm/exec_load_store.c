/**
 * @file exec_load_store.c
 * @brief Instruções de constantes, loads, stores, `iinc` e `wide`.
 *
 * @details As famílias em que o opcode codifica o tipo e o índice
 * (`iload_0` ... `aload_3`, `istore_0` ... `astore_3`, `iconst_m1` ...
 * `iconst_5`) são tratadas por uma função por família, que calcula tipo e
 * índice a partir do opcode.
 */
#include "classfile/constant_pool.h"
#include "vm/frame.h"
#include "vm/heap.h"
#include "vm/interpreter.h"

/** @brief Tipos das famílias de load/store, na ordem dos opcodes. */
static const char LOAD_STORE_TYPES[] = "IJFDA";

/** @brief Copia uma variável local para a pilha conforme o tipo. */
static void load_local(Frame *frame, char type, uint32_t index)
{
    frame_push(frame, frame_load(frame, index));
    if (type == 'J' || type == 'D') {
        frame_push(frame, frame_load(frame, index + 1));
    }
}

/**
 * @brief Copia o topo da pilha para uma variável local conforme o tipo (`astore` também
 *        guarda o `returnAddress` de `jsr`).
 */
static void store_local(Frame *frame, char type, uint32_t index)
{
    Slot value = frame_pop(frame);
    if (type == 'J' || type == 'D') {
        Slot high = frame_pop(frame);
        frame_store(frame, index, high);
        frame_store(frame, index + 1, value);
    } else {
        frame_store(frame, index, value);
    }
}

/** @brief `nop`: não faz nada. */
static void op_nop(Frame *frame)
{
    (void)frame;
}

/** @brief `aconst_null`: empilha a referência nula. */
static void op_aconst_null(Frame *frame)
{
    frame_push_ref(frame, NULL);
}

/** @brief `iconst_m1` ... `iconst_5`: empilha um `int` de -1 a 5. */
static void op_iconst(Frame *frame)
{
    frame_push_int(frame, (int32_t)frame_read_code_u1(frame, 0) - 0x03);
}

/** @brief `lconst_0`/`lconst_1`: empilha o `long` 0 ou 1. */
static void op_lconst(Frame *frame)
{
    frame_push_long(frame, (int64_t)frame_read_code_u1(frame, 0) - 0x09);
}

/** @brief `fconst_0` ... `fconst_2`: empilha o `float` 0, 1 ou 2. */
static void op_fconst(Frame *frame)
{
    frame_push_float(frame, (float)(frame_read_code_u1(frame, 0) - 0x0B));
}

/** @brief `dconst_0`/`dconst_1`: empilha o `double` 0 ou 1. */
static void op_dconst(Frame *frame)
{
    frame_push_double(frame, (double)(frame_read_code_u1(frame, 0) - 0x0E));
}

/** @brief `bipush`/`sipush`: empilha o byte/short com sinal do operando. */
static void op_push(Frame *frame)
{
    if (frame_read_code_u1(frame, 0) == 0x10) {
        frame_push_int(frame, (int32_t)(int8_t)frame_read_code_u1(frame, 1));
    } else {
        frame_push_int(frame, (int32_t)(int16_t)frame_read_code_u2(frame, 1));
    }
}

/** @brief `ldc`, `ldc_w`, `ldc2_w`: empilha uma constante do pool. */
static void op_ldc(Frame *frame)
{
    const ClassFile *class_file = frame->class_ref->class_file;
    uint8_t opcode = frame_read_code_u1(frame, 0);
    uint16_t index = opcode == 0x12 ? frame_read_code_u1(frame, 1) : frame_read_code_u2(frame, 1);
    ConstantTag tag = constant_pool_tag(class_file, index);
    const Object *string;
    switch (tag) {
    case CONSTANT_Integer:
    case CONSTANT_Float:
        frame_push(frame, class_file->constant_pool[index].info.integer_bytes);
        break;
    case CONSTANT_String:
        string = heap_intern(frame->vm, constant_pool_get_string(class_file, index));
        if (string != NULL) {
            frame_push_ref(frame, string);
        }
        break;
    case CONSTANT_Long:
    case CONSTANT_Double:
        frame_push(frame, class_file->constant_pool[index].info.long_or_double.high_bytes);
        frame_push(frame, class_file->constant_pool[index].info.long_or_double.low_bytes);
        break;
    default:
        vm_fatal(frame->vm, "constante #%u (%s) nao suportada por ldc", (unsigned)index,
                 constant_pool_tag_name(tag));
        break;
    }
}

/** @brief `iload`, `lload`, `fload`, `dload`, `aload` com índice explícito. */
static void op_load(Frame *frame)
{
    load_local(frame, LOAD_STORE_TYPES[frame_read_code_u1(frame, 0) - 0x15],
               frame_read_code_u1(frame, 1));
}

/** @brief `iload_<n>` ... `aload_<n>`: load com índice 0 a 3 no opcode. */
static void op_load_n(Frame *frame)
{
    unsigned opcode_offset = frame_read_code_u1(frame, 0) - 0x1Au;
    load_local(frame, LOAD_STORE_TYPES[opcode_offset / 4], opcode_offset % 4);
}

/** @brief `istore`, `lstore`, `fstore`, `dstore`, `astore` com índice explícito. */
static void op_store(Frame *frame)
{
    store_local(frame, LOAD_STORE_TYPES[frame_read_code_u1(frame, 0) - 0x36],
                frame_read_code_u1(frame, 1));
}

/** @brief `istore_<n>` ... `astore_<n>`: store com índice 0 a 3 no opcode. */
static void op_store_n(Frame *frame)
{
    unsigned opcode_offset = frame_read_code_u1(frame, 0) - 0x3Bu;
    store_local(frame, LOAD_STORE_TYPES[opcode_offset / 4], opcode_offset % 4);
}

/**
 * @brief Soma uma constante a uma local `int` em `uint32_t`, sem UB (base de `iinc` e
 *        `wide iinc`).
 */
static void add_to_local(Frame *frame, uint32_t index, int32_t delta)
{
    Slot value = frame_load(frame, index);
    frame_store(frame, index, value + (Slot)delta);
}

/** @brief `iinc`: soma uma constante de 8 bits com sinal a uma local. */
static void op_iinc(Frame *frame)
{
    add_to_local(frame, frame_read_code_u1(frame, 1), (int8_t)frame_read_code_u1(frame, 2));
}

/** @brief `wide`: versão de 16 bits do índice de load/store/`ret`/`iinc`. */
static void op_wide(Frame *frame)
{
    uint8_t opcode = frame_read_code_u1(frame, 1);
    uint16_t index = frame_read_code_u2(frame, 2);
    if (opcode == 0x84) {
        add_to_local(frame, index, (int16_t)frame_read_code_u2(frame, 4));
    } else if (opcode >= 0x15 && opcode <= 0x19) {
        load_local(frame, LOAD_STORE_TYPES[opcode - 0x15], index);
    } else if (opcode >= 0x36 && opcode <= 0x3A) {
        store_local(frame, LOAD_STORE_TYPES[opcode - 0x36], index);
    } else {
        frame->next_pc = frame_load(frame, index);
    }
}

void exec_load_store_register(OpcodeHandler *table)
{
    int opcode;
    table[0x00] = op_nop;
    table[0x01] = op_aconst_null;
    for (opcode = 0x02; opcode <= 0x08; opcode++) table[opcode] = op_iconst;
    table[0x09] = table[0x0A] = op_lconst;
    table[0x0B] = table[0x0C] = table[0x0D] = op_fconst;
    table[0x0E] = table[0x0F] = op_dconst;
    table[0x10] = table[0x11] = op_push;
    table[0x12] = table[0x13] = table[0x14] = op_ldc;
    for (opcode = 0x15; opcode <= 0x19; opcode++) table[opcode] = op_load;
    for (opcode = 0x1A; opcode <= 0x2D; opcode++) table[opcode] = op_load_n;
    for (opcode = 0x36; opcode <= 0x3A; opcode++) table[opcode] = op_store;
    for (opcode = 0x3B; opcode <= 0x4E; opcode++) table[opcode] = op_store_n;
    table[0x84] = op_iinc;
    table[0xC4] = op_wide;
}
