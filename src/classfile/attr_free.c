/**
 * @file attr_free.c
 * @brief Liberação da memória dos atributos.
 */
#include <stdlib.h>

#include "classfile/attributes.h"

/** @brief Libera o conteúdo de um atributo Code. */
static void code_free(CodeAttribute *code)
{
    if (code == NULL) {
        return;
    }
    free(code->code);
    free(code->exception_table);
    attributes_free(code->attributes, code->attributes_count);
    free(code);
}

void attributes_free(AttributeInfo *attributes, uint16_t count)
{
    uint16_t i, j;
    if (attributes == NULL) {
        return;
    }
    for (i = 0; i < count; i++) {
        AttributeInfo *attribute = &attributes[i];
        switch (attribute->kind) {
        case ATTRIBUTE_CODE:
            code_free(attribute->info.code);
            break;
        case ATTRIBUTE_STACK_MAP_TABLE:
            for (j = 0; j < attribute->info.stack_map_table.number_of_entries; j++) {
                free(attribute->info.stack_map_table.entries[j].locals);
                free(attribute->info.stack_map_table.entries[j].stack);
            }
            free(attribute->info.stack_map_table.entries);
            break;
        case ATTRIBUTE_EXCEPTIONS:
            free(attribute->info.exceptions.exception_index_table);
            break;
        case ATTRIBUTE_INNER_CLASSES:
            free(attribute->info.inner_classes.classes);
            break;
        case ATTRIBUTE_LINE_NUMBER_TABLE:
            free(attribute->info.line_numbers.line_number_table);
            break;
        case ATTRIBUTE_LOCAL_VARIABLE_TABLE:
        case ATTRIBUTE_LOCAL_VARIABLE_TYPE_TABLE:
            free(attribute->info.local_variables.local_variable_table);
            break;
        case ATTRIBUTE_BOOTSTRAP_METHODS:
            for (j = 0; j < attribute->info.bootstrap.num_bootstrap_methods; j++) {
                free(attribute->info.bootstrap.bootstrap_methods[j].bootstrap_arguments);
            }
            free(attribute->info.bootstrap.bootstrap_methods);
            break;
        case ATTRIBUTE_UNKNOWN:
            free(attribute->info.raw_bytes);
            break;
        default:
            break; /* tipos sem memória própria */
        }
    }
    free(attributes);
}
