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
static const MethodInfo *find_declared_method(const ClassFile *cf, const char *name,
                                              const char *descriptor)
{
    uint16_t i;
    for (i = 0; i < cf->methods_count; i++) {
        const char *m_name = cp_get_utf8(cf, cf->methods[i].name_index);
        const char *m_desc = cp_get_utf8(cf, cf->methods[i].descriptor_index);
        if (m_name != NULL && m_desc != NULL && strcmp(m_name, name) == 0 &&
            strcmp(m_desc, descriptor) == 0) {
            return &cf->methods[i];
        }
    }
    return NULL;
}

bool class_initialize(Vm *vm, RuntimeClass *class_ref)
{
    MethodRef ref;
    if (class_ref->state != CLASS_LOADED) {
        return true;
    }
    class_ref->state = CLASS_INITIALIZING;
    if (class_ref->super_class != NULL && !class_initialize(vm, class_ref->super_class)) {
        return false;
    }
    if (class_ref->class_file != NULL) {
        ref.owner = class_ref;
        ref.native = NULL;
        ref.method = find_declared_method(class_ref->class_file, "<clinit>", "()V");
        if (ref.method != NULL) {
            Slot result[2];
            if (!interpreter_call(vm, &ref, "()V", NULL, 0, result)) {
                return false;
            }
        }
    }
    class_ref->state = CLASS_INITIALIZED;
    return true;
}

bool class_find_method(RuntimeClass *class_ref, const char *name,
                       const char *descriptor, MethodRef *out)
{
    RuntimeClass *c;
    for (c = class_ref; c != NULL; c = c->super_class) {
        out->owner = c;
        out->method = NULL;
        out->native = NULL;
        if (c->class_file != NULL) {
            out->method = find_declared_method(c->class_file, name, descriptor);
        } else {
            out->native = natives_find(c->name, name, descriptor);
        }
        if (out->method != NULL || out->native != NULL) {
            return true;
        }
    }
    return false;
}

const Field *class_find_field(const RuntimeClass *class_ref, const char *name,
                              const char *descriptor)
{
    const RuntimeClass *c;
    uint16_t i;
    for (c = class_ref; c != NULL; c = c->super_class) {
        for (i = 0; i < c->field_count; i++) {
            if (strcmp(c->fields[i].name, name) == 0 &&
                strcmp(c->fields[i].descriptor, descriptor) == 0) {
                return &c->fields[i];
            }
        }
    }
    return NULL;
}

/** @brief Critério de busca na hierarquia: `true` se a classe @p c serve. */
typedef bool (*ClassMatch)(const RuntimeClass *c, const void *context);

/**
 * @brief Procura a primeira classe que satisfaz @p match subindo pelas superclasses e,
 *        em cada uma, pelas interfaces (recursão limitada a #MAX_INTERFACE_DEPTH níveis).
 */
static RuntimeClass *search_hierarchy(Vm *vm, RuntimeClass *class_ref, ClassMatch match,
                                      const void *context, int depth)
{
    RuntimeClass *c;
    uint16_t i;
    if (depth > MAX_INTERFACE_DEPTH) {
        return NULL;
    }
    for (c = class_ref; c != NULL; c = c->super_class) {
        const ClassFile *cf = c->class_file;
        if (match(c, context)) {
            return c;
        }
        for (i = 0; cf != NULL && i < cf->interfaces_count; i++) {
            const char *iface_name = cp_get_class_name(cf, cf->interfaces[i]);
            RuntimeClass *iface = iface_name != NULL ? class_load(vm, iface_name) : NULL;
            RuntimeClass *found = iface != NULL
                                      ? search_hierarchy(vm, iface, match, context, depth + 1)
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

/** @brief Campo estático declarado em @p c com o nome e o descritor de @p key (ou NULL). */
static Field *declared_static(const RuntimeClass *c, const FieldKey *key)
{
    uint16_t i;
    for (i = 0; i < c->static_count; i++) {
        if (strcmp(c->statics[i].name, key->name) == 0 &&
            strcmp(c->statics[i].descriptor, key->descriptor) == 0) {
            return &c->statics[i];
        }
    }
    return NULL;
}

/** @brief Critério: a classe declara o campo estático de @p context (#FieldKey). */
static bool has_static(const RuntimeClass *c, const void *context)
{
    return declared_static(c, context) != NULL;
}

/** @brief Critério: a classe tem o nome @p context. */
static bool has_name(const RuntimeClass *c, const void *context)
{
    return strcmp(c->name, context) == 0;
}

Field *class_find_static(Vm *vm, RuntimeClass *class_ref, const char *name,
                         const char *descriptor, RuntimeClass **owner)
{
    FieldKey key;
    key.name = name;
    key.descriptor = descriptor;
    *owner = search_hierarchy(vm, class_ref, has_static, &key, 0);
    return *owner != NULL ? declared_static(*owner, &key) : NULL;
}

bool class_is_assignable(Vm *vm, const RuntimeClass *class_ref, const char *target)
{
    /* A busca não altera a classe; o cast só adapta ao tipo de retorno comum. */
    return search_hierarchy(vm, (RuntimeClass *)class_ref, has_name, target, 0) != NULL;
}

/**
 * @brief Indica se um tipo (descritor) é atribuível a outro: qualquer referência vai para
 *        `Ljava/lang/Object;`, arrays comparam os elementos, classes usam
 *        class_is_assignable() e primitivos só se forem iguais.
 */
static bool type_is_assignable(Vm *vm, const char *source, const char *target)
{
    char name[TYPE_NAME_SIZE];
    const char *end;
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
    end = strchr(source, ';');
    length = end == NULL ? 0 : (size_t)(end - source - 1);
    if (length == 0 || length >= sizeof name) {
        return false;
    }
    memcpy(name, source + 1, length);
    name[length] = '\0';
    source_class = class_load(vm, name);
    if (source_class == NULL) {
        return false;
    }
    end = strchr(target, ';');
    length = end == NULL ? 0 : (size_t)(end - target - 1);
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
