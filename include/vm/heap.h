/**
 * @file heap.h
 * @brief Heap da VM: criação de objetos, arrays e strings; lista de
 *        alocações liberada no fim da execução (sem GC).
 *
 * @details Toda alocação passa por heap_alloc(); falta de memória é erro
 * fatal.
 */
#ifndef JVM_HEAP_H
#define JVM_HEAP_H

#include "vm/runtime.h"

/**
 * @brief Aloca memória zerada para @p count elementos de @p size bytes.
 *
 * @details **Algoritmo:** se `count * size` não cabe em `size_t`, erro
 * fatal "sem memória"; senão chama `calloc(count, size)` (com `count` 0
 * tratado como 1) e, se ele devolver NULL, o mesmo erro fatal.
 *
 * @param[in,out] vm    Máquina virtual.
 * @param[in]     count Quantidade de elementos.
 * @param[in]     size  Bytes por elemento (maior que 0).
 * @return Memória zerada (o dono a libera); NULL em caso de erro fatal.
 */
void *heap_alloc(Vm *vm, size_t count, size_t size);

/**
 * @brief Cria uma instância de uma classe com os campos zerados.
 *
 * @details
 * **Algoritmo:**
 * 1. Classes de texto (`String`, `StringBuilder`, `StringBuffer`): objeto
 *    #OBJECT_TEXT vazio;
 * 2. Demais: conta os campos declarados na classe e nas superclasses,
 *    aloca o vetor e copia os modelos, da raiz para a classe concreta;
 * 3. Insere o objeto na lista do heap.
 *
 * @param[in,out] vm        Máquina virtual.
 * @param[in]     class_ref Classe.
 * @return Objeto; NULL em caso de erro fatal.
 */
Object *heap_new_object(Vm *vm, RuntimeClass *class_ref);

/**
 * @brief Cria um array com elementos zerados.
 *
 * @details **Algoritmo:** o tamanho do elemento vem do tipo após `[`
 * (`Z`/`B` = 1, `C`/`S` = 2, `I`/`F`/referências = 4, `J`/`D` = 8); copia o
 * descritor e aloca os dados contíguos.
 *
 * @param[in,out] vm     Máquina virtual.
 * @param[in]     type   Descritor do array (ex.: `[I`, `[[D`, `[Ljava/lang/String;`).
 * @param[in]     length Quantidade de elementos (>= 0).
 * @return Objeto array; NULL em caso de erro fatal.
 */
Object *heap_new_array(Vm *vm, const char *type, int32_t length);

/**
 * @brief Cria uma `String` com uma cópia das unidades UTF-16.
 *
 * @details **Algoritmo:** heap_new_object() da classe `java/lang/String` e
 * cópia de @p length unidades.
 *
 * @param[in,out] vm     Máquina virtual.
 * @param[in]     chars  Unidades UTF-16 (pode ser NULL se @p length = 0).
 * @param[in]     length Quantidade de unidades.
 * @return Objeto `String`; NULL em caso de erro fatal.
 */
Object *heap_new_string(Vm *vm, const uint16_t *chars, int32_t length);

/**
 * @brief Cria uma `String` a partir de texto MUTF-8/ASCII.
 *
 * @details **Algoritmo:** decodifica com mutf8_to_utf16() e chama
 * heap_new_string().
 *
 * @param[in,out] vm   Máquina virtual.
 * @param[in]     text Texto terminado em '\\0'.
 * @return Objeto `String`; NULL em caso de erro fatal.
 */
Object *heap_new_string_utf8(Vm *vm, const char *text);

/**
 * @brief Devolve o objeto `String` internado de um literal (`ldc`).
 *
 * @details **Algoritmo:** cria a `String`; procura na lista de internalizados
 * uma com o mesmo conteúdo (busca linear); se achar devolve a existente
 * (a nova fica no heap e é liberada no fim), senão acrescenta a nova.
 *
 * @param[in,out] vm   Máquina virtual.
 * @param[in]     text Literal MUTF-8 do pool.
 * @return Objeto `String` internado; NULL em caso de erro fatal.
 */
Object *heap_intern(Vm *vm, const char *text);

/**
 * @brief Procura em um objeto o campo correspondente a uma declaração.
 *
 * @details **Algoritmo:** os campos do objeto foram copiados dos modelos
 * da classe; o campo certo é o que tem o mesmo ponteiro de nome do modelo
 * @p declaration (isso diferencia campos homônimos de superclasse e subclasse).
 *
 * @param[in] object      Instância (#OBJECT_INSTANCE).
 * @param[in] declaration Modelo do campo (de RuntimeClass::fields).
 * @return Campo do objeto ou NULL.
 */
Field *object_field(Object *object, const Field *declaration);

/**
 * @brief Libera todos os objetos do heap.
 *
 * @details **Algoritmo:** percorre a lista liberando campos, dados de
 * arrays, textos e o próprio objeto.
 *
 * @param[in,out] vm Máquina virtual.
 */
void heap_free_all(Vm *vm);

#endif /* JVM_HEAP_H */
