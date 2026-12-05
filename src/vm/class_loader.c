/**
 * @file class_loader.c
 * @brief Carregamento de classes do usuário (`<dir>/pkg/Classe.class`) e
 *        nativas, campos de instância e estáticos e liberação.
 */
#include <stdlib.h>
#include <string.h>

#include "classfile/constant_pool.h"
#include "vm/class_loader.h"
#include "vm/heap.h"
#include "vm/interpreter.h"
#include "vm/natives.h"

/** @brief Tamanho máximo do caminho de um `.class`. */
#define CLASS_PATH_SIZE 4096

/** @brief Procura uma classe já carregada. */
static RuntimeClass *find_loaded_class(const Vm *vm, const char *name)
{
    RuntimeClass *runtime_class;
    for (runtime_class = vm->classes; runtime_class != NULL; runtime_class = runtime_class->next) {
        if (strcmp(runtime_class->name, name) == 0) {
            return runtime_class;
        }
    }
    return NULL;
}

/** @brief Grava em um campo o valor do atributo `ConstantValue`. */
static bool apply_constant_value(Vm *vm, const ClassFile *class_file, const FieldInfo *info,
                                 Field *field)
{
    uint16_t i;
    for (i = 0; i < info->attributes_count; i++) {
        uint16_t index;
        const ConstantPoolEntry *entry;
        const Object *string;
        if (info->attributes[i].kind != ATTRIBUTE_CONSTANT_VALUE) {
            continue;
        }
        index = info->attributes[i].info.constantvalue_index;
        entry = &class_file->constant_pool[index];
        switch (entry->tag) {
        case CONSTANT_Integer:
            field->value[0] = entry->info.integer_bytes;
            break;
        case CONSTANT_Float:
            field->value[0] = entry->info.float_bytes;
            break;
        case CONSTANT_Long:
        case CONSTANT_Double:
            field->value[0] = entry->info.long_or_double.high_bytes;
            field->value[1] = entry->info.long_or_double.low_bytes;
            break;
        default: /* CONSTANT_String */
            string = heap_intern(vm, constant_pool_get_string(class_file, index));
            if (string == NULL) {
                return false;
            }
            field->value[0] = (Slot)(uintptr_t)string;
            break;
        }
    }
    return true;
}

/** @brief Monta os modelos de campos de instância e os campos estáticos. */
static bool build_fields(Vm *vm, RuntimeClass *class_ref)
{
    const ClassFile *class_file = class_ref->class_file;
    uint16_t i, n_static = 0, n_instance = 0;
    for (i = 0; i < class_file->fields_count; i++) {
        if (class_file->fields[i].access_flags & ACC_STATIC) {
            n_static++;
        } else {
            n_instance++;
        }
    }
    class_ref->statics = calloc((size_t)n_static + 1, sizeof(Field));
    class_ref->fields = calloc((size_t)n_instance + 1, sizeof(Field));
    if (class_ref->statics == NULL || class_ref->fields == NULL) {
        vm_fatal(vm, "memoria insuficiente");
        return false;
    }
    for (i = 0; i < class_file->fields_count; i++) {
        const FieldInfo *info = &class_file->fields[i];
        bool is_static = (info->access_flags & ACC_STATIC) != 0;
        Field *field = is_static ? &class_ref->statics[class_ref->static_count++]
                                 : &class_ref->fields[class_ref->field_count++];
        field->name = constant_pool_get_utf8(class_file, info->name_index);
        field->descriptor = constant_pool_get_utf8(class_file, info->descriptor_index);
        if (is_static && !apply_constant_value(vm, class_file, info, field)) {
            return false;
        }
    }
    return true;
}

/** @brief Prepara uma classe do usuário cujo `ClassFile` já foi lido. */
static bool prepare_user_class(Vm *vm, RuntimeClass *class_ref)
{
    const char *super_name = constant_pool_get_class_name(class_ref->class_file,
                                                          class_ref->class_file->super_class);
    class_ref->super_class = class_load(vm, super_name);
    return class_ref->super_class != NULL && build_fields(vm, class_ref);
}

/**
 * @brief Lê o `.class` de uma classe do usuário e a prepara; erro de leitura sai com
 *        #EXIT_CODE_CLASS_LOAD, falta de memória com o código de erro da VM.
 */
static bool load_user_class(Vm *vm, RuntimeClass *class_ref)
{
    char path[CLASS_PATH_SIZE];
    ClassFileError error;
    const char *this_name;
    int written = snprintf(path, sizeof path, "%s/%s.class",
                           vm->classpath != NULL ? vm->classpath : ".", class_ref->name);
    if (written < 0 || (size_t)written >= sizeof path) {
        vm->exit_code = EXIT_CODE_CLASS_LOAD;
        vm_fatal(vm, "caminho muito longo para a classe '%s'", class_ref->name);
        return false;
    }
    if (class_file_load(path, &class_ref->class_file, &error) != CLASS_FILE_OK) {
        vm->exit_code = EXIT_CODE_CLASS_LOAD;
        vm_fatal(vm, "classe '%s' nao carregada: %s (%s)", class_ref->name,
                 error.message, path);
        return false;
    }
    this_name = constant_pool_get_class_name(class_ref->class_file,
                                             class_ref->class_file->this_class);
    if (this_name == NULL || strcmp(this_name, class_ref->name) != 0) {
        vm->exit_code = EXIT_CODE_CLASS_LOAD;
        vm_fatal(vm, "'%s' nao declara a classe '%s'", path, class_ref->name);
        return false;
    }
    return prepare_user_class(vm, class_ref);
}

/**
 * @brief Libera uma classe (os nomes dos campos pertencem ao pool ou são literais e não são
 *        liberados).
 */
static void free_class(RuntimeClass *class_ref)
{
    if (class_ref == NULL) {
        return;
    }
    class_file_free(class_ref->class_file);
    free(class_ref->fields);
    free(class_ref->statics);
    free(class_ref->name);
    free(class_ref);
}

RuntimeClass *class_load(Vm *vm, const char *name)
{
    RuntimeClass *class_ref = find_loaded_class(vm, name);
    const char *super_name = NULL;
    bool ok;
    if (class_ref != NULL || vm->fatal) {
        return class_ref;
    }
    if (name[0] == '[') {
        vm->exit_code = EXIT_CODE_CLASS_LOAD;
        vm_fatal(vm, "classe '%s' invalida", name);
        return NULL;
    }
    class_ref = calloc(1, sizeof *class_ref);
    if (class_ref == NULL || (class_ref->name = malloc(strlen(name) + 1)) == NULL) {
        free(class_ref);
        vm_fatal(vm, "memoria insuficiente");
        return NULL;
    }
    strcpy(class_ref->name, name);
    class_ref->instance_kind = OBJECT_INSTANCE;
    if (natives_class_super(name, &super_name)) {
        ok = super_name == NULL || (class_ref->super_class = class_load(vm, super_name)) != NULL;
        if (ok) {
            /* Insere antes de preparar: o System cria um PrintStream. */
            class_ref->next = vm->classes;
            vm->classes = class_ref;
            return natives_setup_class(vm, class_ref) ? class_ref : NULL;
        }
    } else {
        ok = load_user_class(vm, class_ref);
    }
    if (!ok) {
        free_class(class_ref);
        return NULL;
    }
    class_ref->next = vm->classes;
    vm->classes = class_ref;
    return class_ref;
}

void class_free_all(Vm *vm)
{
    RuntimeClass *runtime_class = vm->classes;
    while (runtime_class != NULL) {
        RuntimeClass *next = runtime_class->next;
        free_class(runtime_class);
        runtime_class = next;
    }
    vm->classes = NULL;
}
