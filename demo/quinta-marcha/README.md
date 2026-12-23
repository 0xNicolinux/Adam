# Quinta Marcha

Corrida no estilo dos jogos de 16 bits, feita na [Adam](../../README.md). Quatro carros, quatro pistas (sol, fim de tarde, chuva e noite) e onze rivais. Chegue entre os cinco primeiros para avançar.

Na raiz do repositório, com a engine [compilada](../../README.md#jogue-a-demo):

```sh
build/adam demo/quinta-marcha                  # Linux
.\build\Release\adam.exe demo\quinta-marcha   # Windows
```

| Tecla | Ação |
|---|---|
| ← → | dirige |
| ↑ ↓ | acelera e freia |
| Espaço ou Shift | nitro, três por corrida |
| P | pausa |
| Enter · E | confirma · volta |

O tanque não dura as três voltas, menos no Tatu. O box fica à direita, logo depois da largada: entre nele e saia assim que o combustível bastar.

`pista.lua` tem o traçado das pistas e os atributos dos carros, `game.lua` as regras, `mundo.lua` a estrada e `draw.lua` as telas. `ferramentas/piloto.py` joga sozinho e grava a fita de teste: `python3 ferramentas/piloto.py ../../build/adam . smoke.jsonl`. Créditos em [assets/CREDITOS.md](assets/CREDITOS.md).
