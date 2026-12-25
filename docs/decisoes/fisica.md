# Física

O [Jolt](dep-jolt.md) simula o 3D e o 2D. Um corpo com `flat = true` anda só em x e y e gira só em z, e convive com os outros na mesma cena. O Box2D não volta: a pilha 2D ficou mais firme que a 3D.

## Como se usa

Todo jogo já tem três componentes: `body`, `joint` e, no objeto `state`, `physics`, com a gravidade. Os campos estão em [components.cpp](../../src/fisica/components.cpp).

```lua
spawn("body", { at = vector.create(0, 3, 0), shape = "sphere", size = vector.create(0.5, 0, 0), bounce = 0.4 })
for _, hit in hits() do print(hit.first, hit.second, hit.at, hit.impact) end
```

- **O script manda, a física responde.** Escrever em `at`, `speed` ou em qualquer outro campo vale no mesmo passo. Depois dele, `at`, `turn`, `speed` e `spin` trazem o resultado.
- **`hits()`** devolve os toques que começaram no passo anterior, sempre na mesma ordem.
- **Dois corpos presos por uma junta não colidem entre si.**
- **Valor impossível é erro**, com o nome do campo: tamanho zero, massa zero, `NaN`, posição além de 1.000 km.

## Escolhas

- **O mundo do Jolt não é refeito a cada passo.** Só o que mudou nas colunas vai para ele.
- **O número de cada corpo vem do objeto**, e as juntas têm a prioridade do objeto. Assim, o mundo refeito a partir de uma foto resolve tudo na mesma ordem.
- **A foto leva a memória do Jolt:** contatos, forças acumuladas e quem está dormindo. Só com as colunas, a partida continuada se separaria da original.
- **Cada passo de 1/60 s é resolvido em dois.** Com um só, a pilha 3D que nunca dorme balançou 53 cm no topo em 60 s; com dois, 5 cm. A simulação custa cerca do dobro.
- **Seno, exponencial e parentes** vêm da [openlibm](dep-openlibm.md), na engine e no script. Em C++, código que afeta a partida usa `base/math.hpp`, não `std::sin`.

## Provado em `tests/fisica.py`

- Pilhas de 10 caixas, em 2D e 3D, de pé por 60 s sem poder dormir: o jogo mexe na gravidade em todo quadro.
- Bonecos articulados com motor, porta, elevador e bolas, criados e destruídos no meio: o resultado é o mesmo com 1 e 8 threads. Cada um dos 601 quadros, aberto em outro processo, continua idêntico por 120 quadros.
- O resumo final está escrito no teste, e a CI exige o mesmo no Linux e no Windows.

## Limites

- Até 65.536 corpos e 16.384 contatos ao mesmo tempo. Passar disso é erro, não perda silenciosa.
- A parte da física na foto tem resumo contra arquivo corrompido, mas não resiste a um arquivo feito de má-fé. Antes de abrir fotos de estranhos, isso precisa mudar.
- Faltam raio e consulta de área, controle de personagem, formas de malha e terreno, e escolher quem colide com quem.
