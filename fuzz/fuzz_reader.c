/**
 * @file fuzz_reader.c
 * @brief Alvo do libFuzzer para o leitor e o exibidor de `.class`
 *        (atividades L-09 e E-05).
 *
 * @details Cada entrada gerada pelo fuzzer é tratada como um arquivo `.class`.
 * Se a leitura tiver sucesso, todas as funções de consulta do pool são
 * exercitadas, a classe inteira é escrita pelo exibidor (incluindo a
 * desmontagem de bytecode arbitrário) em um arquivo descartável, e a
 * estrutura é liberada. O AddressSanitizer/UBSan detectam qualquer acesso inválido,
 * vazamento ou comportamento indefinido.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "classfile/attributes.h"
#include "classfile/class_file.h"
#include "classfile/constant_pool.h"
#include "common/mutf8.h"
#include "viewer/viewer.h"

/** @brief Destino descartável da saída do exibidor (aberto uma única vez). */
static FILE *sink_file = NULL;

/** @brief Percorre todas as entradas do pool chamando as funções de consulta. */
static unsigned exercise_constant_pool(const ClassFile *class_file)
{
    unsigned checksum = 0;
    uint32_t i;
    for (i = 0; i <= class_file->constant_pool_count; i++) {
        uint16_t index = (uint16_t)i;
        const char *utf8_text, *class_name, *member_name;
        int32_t int_value;
        int64_t long_value;
        float float_value;
        double double_value;
        checksum += (unsigned)constant_pool_tag(class_file, index);
        checksum += constant_pool_tag_name(constant_pool_tag(class_file, index))[0];
        if ((utf8_text = constant_pool_get_utf8(class_file, index)) != NULL) {
            const ConstantUtf8 *utf8_constant = &class_file->constant_pool[index].info.utf8;
            checksum += (unsigned)mutf8_to_utf16((const uint8_t *)utf8_constant->bytes,
                                                 utf8_constant->length, NULL);
        }
        checksum += constant_pool_get_class_name(class_file, index) != NULL;
        checksum += constant_pool_get_string(class_file, index) != NULL;
        checksum += constant_pool_get_name_and_type(class_file, index, &utf8_text, &class_name);
        checksum += constant_pool_get_member_ref(class_file, index, &utf8_text, &class_name,
                                                 &member_name);
        checksum += constant_pool_get_int(class_file, index, &int_value);
        checksum += constant_pool_get_float(class_file, index, &float_value);
        checksum += constant_pool_get_long(class_file, index, &long_value);
        checksum += constant_pool_get_double(class_file, index, &double_value);
    }
    return checksum;
}

/**
 * @brief Função chamada pelo libFuzzer para cada entrada gerada.
 *
 * @details
 * **Algoritmo:**
 * 1. Chama class_file_parse() sobre os bytes;
 * 2. Em caso de sucesso, exercita o pool, procura o atributo Code de cada
 *    método e escreve a classe com viewer_print_class() em `/dev/null`;
 * 3. Libera a estrutura.
 *
 * @param[in] data Bytes gerados pelo fuzzer.
 * @param[in] size Quantidade de bytes em @p data.
 * @return Sempre 0 (convenção do libFuzzer).
 */
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    ClassFile *class_file = NULL;
    ClassFileError error;
    volatile unsigned sink = 0;

    if (class_file_parse(data, size, &class_file, &error) == CLASS_FILE_OK) {
        uint16_t i;
        sink += exercise_constant_pool(class_file);
        for (i = 0; i < class_file->methods_count; i++) {
            const MethodInfo *method = &class_file->methods[i];
            sink += attribute_find(method->attributes, method->attributes_count,
                                   ATTRIBUTE_CODE) != NULL;
        }
        sink += class_file_java_version_name(class_file->major_version)[0];
        if (sink_file == NULL) {
            sink_file = fopen("/dev/null", "w");
        }
        if (sink_file != NULL) {
            viewer_print_class(sink_file, class_file, "fuzz");
        }
    }
    sink += class_file_status_name(error.status)[0];
    class_file_free(class_file);
    (void)sink;
    return 0;
}
