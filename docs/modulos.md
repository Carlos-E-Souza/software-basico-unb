# Comunicação entre módulos {#modulos}

Esta página mostra como os módulos da JVM se comunicam. Cada seta sai do
módulo que **chama** e aponta para o módulo **chamado**; o rótulo diz o que
passa entre eles. Os grafos de chamada de cada função (página de cada
função) mostram o mesmo no nível de função.

## Visão geral

`main` decide o modo pela linha de comando. No modo exibidor (`-v`) o
`.class` é lido pelo `classfile` e impresso pelo `viewer`. No modo
interpretador (`-i`) a `vm` carrega as classes pelo mesmo `classfile` e
executa o bytecode.

@dot
digraph modulos {
    rankdir=LR;
    node [shape=box, style="rounded,filled", fillcolor="#eef3fb", fontname="Helvetica", fontsize=11];
    edge [fontname="Helvetica", fontsize=9];

    main      [label="main\n(src/main.c)", fillcolor="#fde9c9"];
    cli       [label="cli\n(flags e classpath)"];
    classfile [label="classfile\n(leitor do .class)"];
    viewer    [label="viewer\n(exibidor jclasslib)"];
    vm        [label="vm\n(interpretador)"];
    bytecode  [label="bytecode\n(tabela de opcodes)"];
    common    [label="common\n(arquivos, MUTF-8,\nnúmeros, 32 bits)", fillcolor="#eeeeee"];

    main -> cli       [label="cli_parse()\ncli_resolve_class_path()"];
    main -> classfile [label="-v: class_file_load()\nclass_file_free()"];
    main -> viewer    [label="-v: viewer_print_class()"];
    main -> vm        [label="-i: vm_run_main()"];

    viewer -> classfile [label="ClassFile, constant_pool_get_*()"];
    viewer -> bytecode  [label="nome e tamanho\ndas instruções"];
    viewer -> common    [label="MUTF-8, números"];

    vm -> classfile [label="class_file_load()\nconstant_pool_get_*()"];
    vm -> bytecode  [label="tamanho e mnemônico\nda instrução"];
    vm -> common    [label="MUTF-8, números"];

    classfile -> common [label="file_io, MUTF-8"];
}
@enddot

| Módulo | Recebe | Entrega |
|--------|--------|---------|
| `cli` | `argc`/`argv` | `CliOptions` (modo, classpath, classe, saída) |
| `classfile` | caminho do `.class` | `ClassFile` validado ou código de erro |
| `viewer` | `ClassFile` + `FILE *` | texto no formato do jclasslib |
| `vm` | `CliOptions` (classpath e classe principal) | saída do programa Java e código de saída |
| `bytecode` | opcode (e bytes seguintes) | mnemônico e tamanho da instrução |
| `common` | bytes, números | arquivo lido, texto MUTF-8 convertido, número no formato do Java |

## Exibidor (`viewer`)

`printer.c` é a entrada (viewer_print_class()) e escreve as seções na ordem
do jclasslib. As demais partes são chamadas por ele pelo header interno
`printer_internal.h`.

@dot
digraph viewer {
    rankdir=LR;
    node [shape=box, style="rounded,filled", fillcolor="#eef3fb", fontname="Helvetica", fontsize=11];
    edge [fontname="Helvetica", fontsize=9];

    printer       [label="printer\n(seções, campos, métodos)", fillcolor="#fde9c9"];
    format        [label="format\n(flags, MUTF-8,\nRotulo: valor)"];
    pool          [label="print_constant_pool\n(cp_info #n <constante>)"];
    attributes    [label="print_attributes"];
    stack_map     [label="print_stack_map"];
    disassembler  [label="disassembler\n(bytecode)"];
    classfile     [label="classfile", shape=folder, fillcolor="#eeeeee"];
    bytecode      [label="bytecode", shape=folder, fillcolor="#eeeeee"];

    printer -> pool;
    printer -> attributes;
    printer -> format;
    attributes -> stack_map;
    attributes -> disassembler [label="atributo Code"];
    disassembler -> pool [label="operandos #n"];
    disassembler -> bytecode;
    pool -> classfile [label="constant_pool_get_*()"];
    attributes -> classfile;
}
@enddot

## Interpretador (`vm`)

`vm.c` é a entrada (vm_run_main()). `class_loader` busca as classes (do
`.class` ou da tabela de nativas) e `class_hierarchy` as inicializa e
procura métodos e campos pela hierarquia; `interpreter` executa cada método,
despachando cada opcode pela tabela `handlers[256]`, preenchida pelos
`exec_*_register()`. As instruções `invoke*` voltam ao `interpreter` (uma
chamada Java = uma chamada C).

@dot
digraph vm {
    rankdir=TB;
    node [shape=box, style="rounded,filled", fillcolor="#eef3fb", fontname="Helvetica", fontsize=11];
    edge [fontname="Helvetica", fontsize=9];

    vm          [label="vm\n(estado, erros, exceções, main)", fillcolor="#fde9c9"];
    loader      [label="class_loader + class_hierarchy\n(carga, <clinit>, busca de\nmétodos/campos, tipos)"];
    interpreter [label="interpreter\n(laço, handlers[256])"];
    exec        [label="exec_*\n(load_store, stack, int, float,\nbranch, object, array)"];
    invoke      [label="exec_invoke\n(invoke*)"];
    frame       [label="frame\n(pilha e locais)"];
    heap        [label="heap\n(objetos, arrays, strings)"];
    descriptor  [label="descriptor"];
    natives     [label="natives + native_*\n(Object, String, StringBuilder,\nSystem.out, exceções)"];
    classfile   [label="classfile", shape=folder, fillcolor="#eeeeee"];

    vm -> loader          [label="class_load()\nclass_initialize()"];
    vm -> interpreter     [label="interpreter_call(main)"];
    loader -> classfile   [label="class_file_load()"];
    loader -> natives     [label="classes nativas"];
    loader -> interpreter [label="<clinit>"];
    interpreter -> frame  [label="frame_create()"];
    interpreter -> exec   [label="handlers[opcode]"];
    interpreter -> invoke [label="handlers[opcode]"];
    exec -> frame         [label="push/pop"];
    exec -> heap          [label="new, arrays"];
    exec -> loader        [label="campos estáticos,\nnew"];
    invoke -> loader      [label="resolve método"];
    invoke -> descriptor  [label="nº de argumentos"];
    invoke -> natives     [label="método nativo"];
    invoke -> interpreter [label="interpreter_call()\n(recursão)", style=dashed];
    natives -> heap       [label="String, exceções"];
    exec -> vm            [label="lança exceção", style=dashed];
}
@enddot

O passo a passo do laço está na página principal, seção
*Laço principal do interpretador*. As estruturas trocadas entre os módulos
(`ClassFile`, `RuntimeClass`, `Frame`, `Object`, `Vm`) estão em
@ref estruturas.
