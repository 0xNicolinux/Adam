# Conferir

Quem mexe na engine é um agente de IA: ele lê tudo de novo a cada tarefa, roda a conferência muitas vezes e só sabe o que a saída conta. Por isso há um comando só:

```sh
python3 scripts/check.py                # antes de um commit: cerca de um minuto
python3 scripts/check.py luz agua       # enquanto trabalha: regras, compilação e só estes testes
python3 scripts/check.py --atualiza     # a mudança era para mudar imagens ou partidas
python3 scripts/check.py --tudo         # memória, clang-tidy em todo o código e uma foto de cada quadro
```

- **A saída é curta.** Uma linha quando passa. Quando falha, o erro, o conserto e o comando que repete só o que falhou; o resto fica em `build/check/`.
- **O que uma máquina conserta, ela conserta.** O formato é aplicado, e não reclamado.
- **Uma regra só existe se pega um defeito** que o compilador e os testes não veem: módulo que inclui o que não deve, dependência sem SHA-256, leitor de arquivo sem fuzzing, passada sem imagem de referência. Nomes, comentários e a divisão dos commits não são regra: gastavam idas e voltas e nunca acharam nada.
- **Os limites de tamanho são os de uma leitura.** 800 linhas por arquivo e 150 por função. Se passar, divida por assunto.
- **Valor esperado é arquivo, e não constante no teste.** Os resumos ficam em `tests/esperado/` e as imagens em `tests/imagens/`. `--atualiza` regrava só as que mudaram além da folga; abra cada uma e diga no commit por que mudou. Um resumo que mudou sem campo novo é uma partida que deixou de ser a mesma, e quebra os replays guardados.
- **Imagem que falha fica em `build/dev/diferentes/`**, para comparar com a referência.
- **Os testes de partida abrem uma foto a cada 50 quadros**, e não todas: cada uma é um processo novo. `--tudo` faz as de todo quadro.
- **`--raw` grava o PNG sem comprimir nem filtrar.** Os testes liam as imagens ponto a ponto em Python, e isso era quase todo o tempo deles.
- **Um teste não depende do relógio da máquina.** A CI desenha pelo processador e anda muito mais devagar que o tempo real: o jogo de prova fecha com um toque, e não em um quadro marcado.

A CI roda o mesmo arquivo, uma parte por máquina, inclusive o modo `memoria` e o clang-tidy em tudo.
