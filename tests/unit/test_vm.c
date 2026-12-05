/**
 * @file test_vm.c
 * @brief Testes unitários das estruturas de execução: pilha de operandos
 *        (cat. 1 e cat. 2), locais, heap, carregador de classes e
 *        tabela de despacho.
 */
#include <string.h>

#include "test.h"
#include "vm/class_loader.h"
#include "vm/descriptor.h"
#include "vm/frame.h"
#include "vm/heap.h"
#include "vm/interpreter.h"
#include "vm/natives.h"

/** @brief Bytecode mínimo usado para criar frames de teste. */
static uint8_t dummy_code[1] = {0x00};

/** @brief Cria um frame de teste sem classe, com pilha e locais dados. */
static Frame *test_frame(Vm *vm, uint16_t max_stack, uint16_t max_locals)
{
    static CodeAttribute code;
    memset(&code, 0, sizeof code);
    code.max_stack = max_stack;
    code.max_locals = max_locals;
    code.code_length = 1;
    code.code = dummy_code;
    return frame_create(vm, NULL, NULL, &code);
}

/** @brief Empilha e desempilha `int` e `float`, inclusive negativos e extremos. */
static void test_push_pop_cat1(void)
{
    Vm vm;
    Frame *frame;
    vm_init(&vm, NULL, stdout);
    frame = test_frame(&vm, 4, 0);
    frame_push_int(frame, -1);
    frame_push_int(frame, INT32_MIN);
    frame_push_float(frame, -2.5f);
    ASSERT_EQ_INT(3, frame->stack_size);
    ASSERT_TRUE(frame_pop_float(frame) == -2.5f);
    ASSERT_EQ_INT(INT32_MIN, frame_pop_int(frame));
    ASSERT_EQ_INT(-1, frame_pop_int(frame));
    ASSERT_EQ_INT(0, frame->stack_size);
    ASSERT_TRUE(!vm.fatal);
    frame_free(frame);
    vm_free(&vm);
}

/** @brief `long` e `double` ocupam 2 slots (alto, baixo). */
static void test_push_pop_cat2(void)
{
    Vm vm;
    Frame *frame;
    vm_init(&vm, NULL, stdout);
    frame = test_frame(&vm, 4, 0);
    frame_push_long(frame, -1234567890123LL);
    ASSERT_EQ_INT(2, frame->stack_size);
    ASSERT_EQ_INT(-1234567890123LL, frame_pop_long(frame));
    frame_push_long(frame, INT64_MIN);
    ASSERT_TRUE(frame->stack[0] == 0x80000000u && frame->stack[1] == 0);
    ASSERT_TRUE(frame_pop_long(frame) == INT64_MIN);
    frame_push_double(frame, 0.1);
    frame_push_double(frame, -1e300);
    ASSERT_EQ_INT(4, frame->stack_size);
    ASSERT_TRUE(frame_pop_double(frame) == -1e300);
    ASSERT_TRUE(frame_pop_double(frame) == 0.1);
    frame_free(frame);
    vm_free(&vm);
}

/** @brief Referências: o ponteiro cabe em 1 slot. */
static void test_push_pop_ref(void)
{
    Vm vm;
    Frame *frame;
    int dummy;
    vm_init(&vm, NULL, stdout);
    frame = test_frame(&vm, 2, 0);
    frame_push_ref(frame, (Object *)&dummy);
    frame_push_ref(frame, NULL);
    ASSERT_EQ_INT(2, frame->stack_size);
    ASSERT_TRUE(frame_pop_ref(frame) == NULL);
    ASSERT_TRUE(frame_pop_ref(frame) == (Object *)&dummy);
    ASSERT_TRUE(!vm.fatal);
    frame_free(frame);
    vm_free(&vm);
}

/** @brief Pilha cheia, pilha vazia e local fora de `max_locals` são erros fatais. */
static void test_stack_limits(void)
{
    Vm vm;
    Frame *frame;
    vm_init(&vm, NULL, stdout);
    frame = test_frame(&vm, 1, 1);
    frame_push_int(frame, 1);
    frame_push_int(frame, 2);
    ASSERT_TRUE(vm.fatal);
    ASSERT_EQ_INT(1, frame->stack_size);
    vm.fatal = false;
    frame_pop_int(frame);
    frame_pop_int(frame);
    ASSERT_TRUE(vm.fatal);
    vm.fatal = false;
    frame_store(frame, 0, 7);
    ASSERT_EQ_INT(7, frame_load(frame, 0));
    frame_store(frame, 1, 7);
    ASSERT_TRUE(vm.fatal);
    frame_free(frame);
    vm_free(&vm);
}

/** @brief Objetos, arrays e strings do heap são liberados por vm_free() (ASan). */
static void test_heap(void)
{
    Vm vm;
    Object *array, *string;
    const Object *same;
    vm_init(&vm, NULL, stdout);
    array = heap_new_array(&vm, "[J", 3);
    ASSERT_TRUE(array != NULL);
    ASSERT_EQ_INT(3, array->as.array.length);
    ASSERT_EQ_INT(8, array->as.array.element_size);
    ASSERT_EQ_INT(1, heap_new_array(&vm, "[Z", 1)->as.array.element_size);
    ASSERT_EQ_INT(2, heap_new_array(&vm, "[C", 1)->as.array.element_size);
    string = heap_intern(&vm, "ola");
    same = heap_intern(&vm, "ola");
    ASSERT_TRUE(string != NULL && string == same);
    ASSERT_EQ_INT(3, string->as.text.length);
    ASSERT_EQ_INT('o', string->as.text.chars[0]);
    vm_free(&vm);
}

/** @brief Nome interno com `/` vira nome com `.`, truncado no tamanho do destino. */
static void test_dotted_name(void)
{
    char buffer[32];
    descriptor_dotted_name(buffer, sizeof buffer, "java/lang/String");
    ASSERT_EQ_STR("java.lang.String", buffer);
    descriptor_dotted_name(buffer, 5, "java/lang/String");
    ASSERT_EQ_STR("java", buffer);
}

/** @brief Só objetos de texto da classe `java/lang/String` são `String`. */
static void test_is_string(void)
{
    Vm vm;
    RuntimeClass *builder;
    vm_init(&vm, NULL, stdout);
    builder = class_load(&vm, "java/lang/StringBuilder");
    ASSERT_TRUE(natives_is_string(heap_intern(&vm, "ola")));
    ASSERT_TRUE(builder != NULL && !natives_is_string(heap_new_object(&vm, builder)));
    ASSERT_TRUE(!natives_is_string(heap_new_array(&vm, "[C", 1)));
    ASSERT_TRUE(!natives_is_string(NULL));
    vm_free(&vm);
}

/** @brief Array grande demais (tamanho estoura 32 bits) é erro fatal, sem estouro na conta. */
static void test_huge_array_fails_cleanly(void)
{
    Vm vm;
    vm_init(&vm, NULL, stdout);
    ASSERT_TRUE(heap_new_array(&vm, "[J", 0x7fffffff) == NULL);
    ASSERT_TRUE(vm.fatal);
    vm.fatal = false;
    /* 0x20000001 * 8 = 2^32 + 8: multiplicado em 32 bits, viraria 8 bytes. */
    ASSERT_TRUE(heap_new_array(&vm, "[J", 0x20000001) == NULL);
    ASSERT_TRUE(vm.fatal);
    vm_free(&vm);
}

/** @brief Carrega hierarquia de 3 níveis (Hierarchy → Base → Object) e consulta-a. */
static void test_class_loader(void)
{
    Vm vm;
    RuntimeClass *runtime_class;
    MethodRef method_ref;
    Object *object;
    vm_init(&vm, FIXTURES_DIR "/java8", stdout);
    runtime_class = class_load(&vm, "Hierarchy");
    ASSERT_TRUE(runtime_class != NULL);
    if (runtime_class == NULL) {
        vm_free(&vm);
        return;
    }
    ASSERT_EQ_STR("Base", runtime_class->super_class->name);
    ASSERT_EQ_STR("java/lang/Object", runtime_class->super_class->super_class->name);
    ASSERT_TRUE(runtime_class->super_class->super_class->super_class == NULL);
    ASSERT_TRUE(class_load(&vm, "Hierarchy") == runtime_class);
    ASSERT_TRUE(class_is_assignable(&vm, runtime_class, "Shape"));
    ASSERT_TRUE(class_is_assignable(&vm, runtime_class, "Base"));
    ASSERT_TRUE(!class_is_assignable(&vm, runtime_class, "java/lang/String"));
    ASSERT_TRUE(class_find_method(runtime_class, "run", "()V",
                                  &method_ref) && method_ref.owner == runtime_class);
    ASSERT_TRUE(class_find_method(runtime_class, "hashCode", "()I",
                                  &method_ref) && method_ref.native != NULL);
    ASSERT_TRUE(class_find_field(runtime_class, "id", "I") != NULL);
    ASSERT_TRUE(class_find_field(runtime_class, "nada", "I") == NULL);
    object = heap_new_object(&vm, runtime_class);
    ASSERT_EQ_INT(2, object->as.fields.count);
    ASSERT_TRUE(object_is_instance(&vm, object, "Named"));
    ASSERT_TRUE(class_of_object(&vm, object) == runtime_class);
    ASSERT_TRUE(class_of_object(&vm, heap_new_array(&vm, "[I",
                                                    1)) == runtime_class->super_class->super_class);
    {
        RuntimeClass *constants_class = class_load(&vm, "AllConstants");
        RuntimeClass *owner = NULL;
        ASSERT_TRUE(constants_class != NULL);
        if (constants_class != NULL) {
            ASSERT_TRUE(class_find_static(&vm, constants_class, "BIG_INT", "I", &owner) != NULL);
            ASSERT_TRUE(owner == constants_class);
            ASSERT_TRUE(class_find_static(&vm, constants_class, "BIG_INT", "J", &owner) == NULL);
            ASSERT_TRUE(class_find_static(&vm, runtime_class, "BIG_INT", "I", &owner) == NULL);
        }
    }
    ASSERT_TRUE(class_load(&vm, "NaoExiste") == NULL);
    ASSERT_TRUE(vm.fatal);
    ASSERT_EQ_INT(EXIT_CODE_CLASS_LOAD, vm.exit_code);
    vm_free(&vm);
}

/** @brief Todos os opcodes 0x00–0xC9 têm função na tabela; 0xCA–0xFF não. */
static void test_handler_table(void)
{
    int opcode;
    int missing = 0;
    interpreter_init();
    for (opcode = 0x00; opcode <= 0xC9; opcode++) {
        if (interpreter_is_unimplemented(interpreter_handler((uint8_t)opcode))) {
            fprintf(stderr, "    opcode sem funcao: 0x%02X\n", (unsigned)opcode);
            missing++;
        }
    }
    ASSERT_EQ_INT(0, missing);
    for (opcode = 0xCA; opcode <= 0xFF; opcode++) {
        ASSERT_TRUE(interpreter_is_unimplemented(interpreter_handler((uint8_t)opcode)));
    }
}

/** @brief Executa os testes das estruturas de execução. */
void suite_vm(void)
{
    RUN_TEST(test_push_pop_cat1);
    RUN_TEST(test_push_pop_cat2);
    RUN_TEST(test_push_pop_ref);
    RUN_TEST(test_stack_limits);
    RUN_TEST(test_heap);
    RUN_TEST(test_dotted_name);
    RUN_TEST(test_is_string);
    RUN_TEST(test_huge_array_fails_cleanly);
    RUN_TEST(test_class_loader);
    RUN_TEST(test_handler_table);
}
