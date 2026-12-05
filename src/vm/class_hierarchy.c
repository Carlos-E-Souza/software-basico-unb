/**
 * @file class_hierarchy.c
 * @brief Consultas à hierarquia de classes: inicialização (`<clinit>`),
 *        busca de métodos e campos e compatibilidade de tipos
 *        (busca linear, sem *cache* nem *vtable*).
 */
#include <string.h>

#include "classfile/constant_pool.h"
#include "vm/class_loader.h"
#include "vm/interpreter.h"
#include "vm/natives.h"

/** @brief Tamanho máximo do nome de uma classe extraído de um descritor. */
#define TYPE_NAME_SIZE 512
/** @brief Profundidade máxima da busca recursiva pelas interfaces herdadas. */
#define MAX_INTERFACE_DEPTH 32

/** @brief Procura um método declarado em um `.class` (sem subir a hierarquia). */
static const MethodInfo *find_declared_method(const ClassFile *class_file, const char *name,
                                              const char *descriptor)
{
    uint16_t i;
    for (i = 0; i < class_file->methods_count; i++) {
        const char *method_name =
            constant_pool_get_utf8(class_file, class_file->methods[i].name_index);
        const char *method_descriptor =
            constant_pool_get_utf8(class_file, class_file->methods[i].descriptor_index);
        if (method_name != NULL && method_descriptor != NULL && strcmp(method_name, name) == 0 &&
            strcmp(method_descriptor, descriptor) == 0) {
            return &class_file->methods[i];
        }
    }
    return NULL;
}

bool class_initialize(Vm *vm, RuntimeClass *class_ref)
{
    MethodRef method_ref;
    if (class_ref->state != CLASS_LOADED) {
        return true;
    }
    class_ref->state = CLASS_INITIALIZING;
    if (class_ref->super_class != NULL && !class_initialize(vm, class_ref->super_class)) {
        return false;
    }
    if (class_ref->class_file != NULL) {
        method_ref.owner = class_ref;
        method_ref.native = NULL;
        method_ref.method = find_declared_method(class_ref->class_file, "<clinit>", "()V");
        if (method_ref.method != NULL) {
            Slot result[2];
            if (!interpreter_call(vm, &method_ref, "()V", NULL, 0, result)) {
                return false;
            }
        }
    }
    class_ref->state = CLASS_INITIALIZED;
    return true;
}

bool class_find_method(RuntimeClass *class_ref, const char *name,
                       const char *descriptor, MethodRef *result)
{
    RuntimeClass *runtime_class;
    for (runtime_class = class_ref; runtime_class != NULL;
         runtime_class = runtime_class->super_class) {
        result->owner = runtime_class;
        result->method = NULL;
        result->native = NULL;
        if (runtime_class->class_file != NULL) {
            result->method = find_declared_method(runtime_class->class_file, name, descriptor);
        } else {
            result->native = natives_find(runtime_class->name, name, descriptor);
        }
        if (result->method != NULL || result->native != NULL) {
            return true;
        }
    }
    return false;
}

const Field *class_find_field(const RuntimeClass *class_ref, const char *name,
                              const char *descriptor)
{
    const RuntimeClass *runtime_class;
    uint16_t i;
    for (runtime_class = class_ref; runtime_class != NULL;
         runtime_class = runtime_class->super_class) {
        for (i = 0; i < runtime_class->field_count; i++) {
            if (strcmp(runtime_class->fields[i].name, name) == 0 &&
                strcmp(runtime_class->fields[i].descriptor, descriptor) == 0) {
                return &runtime_class->fields[i];
            }
        }
    }
    return NULL;
}

/** @brief Critério de busca na hierarquia: `true` se a classe @p runtime_class serve. */
typedef bool (*ClassMatch)(const RuntimeClass *runtime_class, const void *context);

/**
 * @brief Procura a primeira classe que satisfaz @p match subindo pelas superclasses e,
 *        em cada uma, pelas interfaces (recursão limitada a #MAX_INTERFACE_DEPTH níveis).
 */
static RuntimeClass *search_hierarchy(Vm *vm, RuntimeClass *class_ref, ClassMatch match,
                                      const void *context, int depth)
{
    RuntimeClass *runtime_class;
    uint16_t i;
    if (depth > MAX_INTERFACE_DEPTH) {
        return NULL;
    }
    for (runtime_class = class_ref; runtime_class != NULL;
         runtime_class = runtime_class->super_class) {
        const ClassFile *class_file = runtime_class->class_file;
        if (match(runtime_class, context)) {
            return runtime_class;
        }
        for (i = 0; class_file != NULL && i < class_file->interfaces_count; i++) {
            const char *iface_name = constant_pool_get_class_name(class_file,
                                                                  class_file->interfaces[i]);
            RuntimeClass *interface_class = iface_name != NULL ? class_load(vm, iface_name) : NULL;
            RuntimeClass *found = interface_class != NULL
                                      ? search_hierarchy(vm, interface_class, match, context,
                                                         depth + 1)
                                      : NULL;
            if (found != NULL) {
                return found;
            }
        }
    }
    return NULL;
}

/** @brief Nome e descritor de um campo procurado. */
typedef struct FieldKey {
    const char *name;       /**< Nome do campo. */
    const char *descriptor; /**< Descritor do campo. */
} FieldKey;

/**
 * @brief Campo estático declarado em @p runtime_class com o nome e o descritor de
 *        @p key (ou NULL).
 */
static Field *find_declared_static_field(const RuntimeClass *runtime_class, const FieldKey *key)
{
    uint16_t i;
    for (i = 0; i < runtime_class->static_count; i++) {
        if (strcmp(runtime_class->statics[i].name, key->name) == 0 &&
            strcmp(runtime_class->statics[i].descriptor, key->descriptor) == 0) {
            return &runtime_class->statics[i];
        }
    }
    return NULL;
}

/** @brief Critério: a classe declara o campo estático de @p context (#FieldKey). */
static bool class_declares_static_field(const RuntimeClass *runtime_class, const void *context)
{
    return find_declared_static_field(runtime_class, context) != NULL;
}

/** @brief Critério: a classe tem o nome @p context. */
static bool class_has_name(const RuntimeClass *runtime_class, const void *context)
{
    return strcmp(runtime_class->name, context) == 0;
}

Field *class_find_static(Vm *vm, RuntimeClass *class_ref, const char *name,
                         const char *descriptor, RuntimeClass **owner)
{
    FieldKey key;
    key.name = name;
    key.descriptor = descriptor;
    *owner = search_hierarchy(vm, class_ref, class_declares_static_field, &key, 0);
    return *owner != NULL ? find_declared_static_field(*owner, &key) : NULL;
}

bool class_is_assignable(Vm *vm, const RuntimeClass *class_ref, const char *target)
{
    /* A busca não altera a classe; o cast só adapta ao tipo de retorno comum. */
    return search_hierarchy(vm, (RuntimeClass *)class_ref, class_has_name, target, 0) != NULL;
}

/**
 * @brief Indica se um tipo (descritor) é atribuível a outro: qualquer referência vai para
 *        `Ljava/lang/Object;`, arrays comparam os elementos, classes usam
 *        class_is_assignable() e primitivos só se forem iguais.
 */
static bool type_is_assignable(Vm *vm, const char *source, const char *target)
{
    char name[TYPE_NAME_SIZE];
    const char *name_end;
    size_t length;
    const RuntimeClass *source_class;
    if (strcmp(target, "Ljava/lang/Object;") == 0 && (source[0] == 'L' || source[0] == '[')) {
        return true;
    }
    if (source[0] == '[' && target[0] == '[') {
        return type_is_assignable(vm, source + 1, target + 1);
    }
    if (source[0] != 'L' || target[0] != 'L') {
        return strcmp(source, target) == 0;
    }
    name_end = strchr(source, ';');
    length = name_end == NULL ? 0 : (size_t)(name_end - source - 1);
    if (length == 0 || length >= sizeof name) {
        return false;
    }
    memcpy(name, source + 1, length);
    name[length] = '\0';
    source_class = class_load(vm, name);
    if (source_class == NULL) {
        return false;
    }
    name_end = strchr(target, ';');
    length = name_end == NULL ? 0 : (size_t)(name_end - target - 1);
    if (length == 0 || length >= sizeof name) {
        return false;
    }
    memcpy(name, target + 1, length);
    name[length] = '\0';
    return class_is_assignable(vm, source_class, name);
}

bool object_is_instance(Vm *vm, const Object *object, const char *target)
{
    char wrapped[TYPE_NAME_SIZE];
    if (object->kind != OBJECT_ARRAY) {
        return class_is_assignable(vm, object->class_ref, target);
    }
    if (target[0] == '[') {
        return type_is_assignable(vm, object->as.array.type, target);
    }
    if (strlen(target) + 3 > sizeof wrapped) {
        return false;
    }
    sprintf(wrapped, "L%s;", target);
    return type_is_assignable(vm, object->as.array.type, wrapped);
}

const char *object_type_name(const Object *object)
{
    return object->kind == OBJECT_ARRAY ? object->as.array.type : object->class_ref->name;
}

RuntimeClass *class_of_object(Vm *vm, const Object *object)
{
    return object->kind == OBJECT_ARRAY ? class_load(vm, "java/lang/Object") : object->class_ref;
}
