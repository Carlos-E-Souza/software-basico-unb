/**
 * @file cf_error.c
 * @brief Implementação do registro de erros da leitura de `.class`.
 */
#include <stdarg.h>
#include <stdio.h>

#include "classfile/cf_error.h"

ClassFileStatus class_file_fail(ClassFileError *error, ClassFileStatus status, size_t offset,
                                const char *format, ...)
{
    va_list args;
    if (error == NULL) {
        return status;
    }
    error->status = status;
    error->offset = offset;
    va_start(args, format);
    vsnprintf(error->message, sizeof error->message, format, args);
    va_end(args);
    return status;
}

const char *class_file_status_name(ClassFileStatus status)
{
    switch (status) {
    case CLASS_FILE_OK:                      return "sucesso";
    case CLASS_FILE_ERROR_IO:                  return "erro de leitura do arquivo";
    case CLASS_FILE_ERROR_MEMORY:              return "memoria insuficiente";
    case CLASS_FILE_ERROR_TRUNCATED:           return "arquivo truncado";
    case CLASS_FILE_ERROR_BAD_MAGIC:           return "numero magico invalido";
    case CLASS_FILE_ERROR_UNSUPPORTED_VERSION: return "versao nao suportada";
    case CLASS_FILE_ERROR_BAD_CONSTANT:        return "constante invalida";
    case CLASS_FILE_ERROR_BAD_INDEX:           return "indice invalido no pool de constantes";
    case CLASS_FILE_ERROR_BAD_ATTRIBUTE:       return "atributo invalido";
    case CLASS_FILE_ERROR_TRAILING_BYTES:      return "bytes extras no fim do arquivo";
    }
    return "erro desconhecido";
}
