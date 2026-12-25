# Onde mora o estado da partida

Tudo o que importa fica em `World`, uma coluna de memória por campo. O script lê e escreve direto nela: `boat.hp -= 1` altera a coluna, sem cópia.

- **Referência a objeto é um valor, não um objeto do Luau.** Ela guarda o lugar e a geração. O objeto do Luau teria um caminho mais curto na VM (9 ns contra 16 ns por acesso, em um teste isolado), mas a ordem dele como chave de tabela depende do endereço de memória, que muda a cada execução e quebraria o replay.
- **Cada nome de campo existe uma vez só.** Assim `boat.hp` dispensa dizer o componente, e um nome repetido é erro ao abrir o jogo.
- **`destroy` vale no fim do passo.** Dá para destruir no meio de um laço sem pular nem repetir objetos.
- **`state` precisa estar em `mutableGlobals` do compilador.** Sem isso, o Luau lê `state.score` uma vez, ao carregar o arquivo, e congela o valor. O teste `estado` pegou esse erro.
- **Sem corrotinas, `os`, `debug`, `math.random` e variáveis globais.** Guardariam ou trariam algo que a foto não vê. Uma variável `local` do arquivo ainda pode esconder estado; o teste que abre a foto em outro processo acusa.
- **Limite de trabalho, não de tempo.** Um laço sem fim para sempre no mesmo ponto, em qualquer máquina.

## Medido na RX 9060 XT / Ryzen 5 7600, com 5.000 objetos

| O que o script faz por passo | Tempo |
|---|---|
| percorrer a lista | 0,05 ms |
| mover (2 leituras e 1 escrita por objeto) | 0,42 ms |
| 4 leituras e 3 escritas por objeto | 0,91 ms |

Na 2.0, só copiar o estado custava 4,06 ms. Para repetir: `cmake --build build/release --target medida_estado && build/release/medida_estado`.

## Ainda falta

- `math.sin`, `math.exp` e parentes usam a biblioteca do sistema. O replay é igual na mesma compilação, mas ainda não entre sistemas quando o jogo os usa.
- O save do jogador, que sobrevive a mudanças nos componentes. A foto só abre com os mesmos nomes e tipos.
- Os tipos dos campos para o editor e o verificador do Luau.
