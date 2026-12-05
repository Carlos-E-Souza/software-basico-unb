/**
 * @file cf_error.h
 * @brief Códigos e mensagens de erro da leitura de arquivos `.class`.
 *
 * @details Toda função de leitura retorna um #ClassFileStatus e, em caso de erro,
 * preenche uma estrutura #ClassFileError com a posição no arquivo e uma
 * mensagem legível (em português) para o usuário.
 */
#ifndef JVM_CF_ERROR_H
#define JVM_CF_ERROR_H

#include <stddef.h>

/** @brief Resultado das operações de leitura de `.class`. */
typedef enum ClassFileStatus {
    CLASS_FILE_OK = 0,                    /**< Sucesso. */
    CLASS_FILE_ERROR_IO,                  /**< Falha ao abrir ou ler o arquivo. */
    CLASS_FILE_ERROR_MEMORY,              /**< Falha de alocação de memória. */
    CLASS_FILE_ERROR_TRUNCATED,           /**< O arquivo terminou antes do esperado. */
    CLASS_FILE_ERROR_BAD_MAGIC,           /**< Número mágico diferente de 0xCAFEBABE. */
    CLASS_FILE_ERROR_UNSUPPORTED_VERSION, /**< Versão do formato fora de 45–52 (Java 1.1 a 8). */
    CLASS_FILE_ERROR_BAD_CONSTANT,        /**< Entrada inválida no pool de constantes. */
    CLASS_FILE_ERROR_BAD_INDEX,           /**< Índice para o pool de constantes inválido ou do tipo errado. */
    CLASS_FILE_ERROR_BAD_ATTRIBUTE,       /**< Atributo malformado. */
    CLASS_FILE_ERROR_TRAILING_BYTES       /**< Há bytes sobrando após o fim da estrutura ClassFile. */
} ClassFileStatus;

/** @brief Tamanho máximo da mensagem de erro, incluindo o '\\0'. */
#define CLASS_FILE_ERROR_MESSAGE_SIZE 256

/** @brief Detalhes de um erro de leitura. */
typedef struct ClassFileError {
    ClassFileStatus status;                      /**< Código do erro. */
    size_t offset;                               /**< Posição (em bytes) no arquivo onde o erro foi detectado. */
    char message[CLASS_FILE_ERROR_MESSAGE_SIZE]; /**< Descrição legível do erro. */
} ClassFileError;

/**
 * @brief Registra um erro (se @p error não for NULL) e retorna o próprio código.
 *
 * @details Permite escrever
 * `return class_file_fail(error, CLASS_FILE_ERROR_X, offset, "...", ...);`.
 *
 * **Algoritmo:**
 * 1. Se @p error for NULL, apenas retorna @p status;
 * 2. Caso contrário, grava @p status e @p offset e formata a mensagem com
 *    `vsnprintf` (truncada em #CLASS_FILE_ERROR_MESSAGE_SIZE).
 *
 * @param[out] error  Estrutura de erro a preencher (pode ser NULL).
 * @param[in]  status Código do erro.
 * @param[in]  offset Posição no arquivo onde o erro ocorreu.
 * @param[in]  format Formato da mensagem, no estilo `printf`.
 * @param[in]  ...    Argumentos do formato.
 * @return O próprio @p status.
 */
ClassFileStatus class_file_fail(ClassFileError *error, ClassFileStatus status, size_t offset,
                                const char *format, ...);

/**
 * @brief Retorna uma descrição genérica de um código de erro.
 *
 * @details **Algoritmo:** consulta uma tabela indexada pelo código.
 *
 * @param[in] status Código de erro.
 * @return String estática com a descrição (nunca NULL).
 */
const char *class_file_status_name(ClassFileStatus status);

#endif /* JVM_CF_ERROR_H */
