/**
 * @file descriptor.c
 * @brief Leitura de descritores de campos e métodos, usada para
 *        contar argumentos e tipos de retorno nas invocações.
 */
#include <string.h>

#include "vm/descriptor.h"

const char *descriptor_skip_type(const char *cursor)
{
    while (*cursor == '[') {
        cursor++;
    }
    switch (*cursor) {
    case 'B': case 'C': case 'D': case 'F': case 'I':
    case 'J': case 'S': case 'Z':
        return cursor + 1;
    case 'L':
        cursor = strchr(cursor, ';');
        return cursor == NULL ? NULL : cursor + 1;
    default:
        return NULL;
    }
}

int descriptor_arg_slots(const char *descriptor)
{
    const char *cursor = descriptor;
    int slots = 0;
    if (*cursor != '(') {
        return -1;
    }
    cursor++;
    while (*cursor != ')') {
        const char *next = descriptor_skip_type(cursor);
        if (next == NULL) {
            return -1;
        }
        slots += descriptor_type_slots(cursor);
        cursor = next;
    }
    return slots;
}

const char *descriptor_return(const char *descriptor)
{
    const char *cursor = strchr(descriptor, ')');
    return cursor == NULL ? "V" : cursor + 1;
}

int descriptor_type_slots(const char *type)
{
    switch (type[0]) {
    case 'J': case 'D': return 2;
    case 'V':           return 0;
    default:            return 1;
    }
}

bool descriptor_is_ref(const char *type)
{
    return type[0] == 'L' || type[0] == '[';
}

void descriptor_dotted_name(char *buffer, size_t size, const char *name)
{
    size_t i;
    for (i = 0; i + 1 < size && name[i] != '\0'; i++) {
        buffer[i] = name[i] == '/' ? '.' : name[i];
    }
    buffer[i] = '\0';
}
