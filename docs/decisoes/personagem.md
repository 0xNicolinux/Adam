# Personagens

- **Um arquivo só.** O modelo, os ossos e os movimentos chegam em um `.glb`, que `jogo/model_reader.cpp` lê e confere. O que o glTF não tem vai em `extras`: que osso pisa, que osso é auxiliar e quanto a luz atravessa a pele.
- **Sem fastgltf e sem ozz**, que o plano previa. Já havia um leitor de JSON, o formato que os jogos usam cabe em um arquivo curto, e a mistura precisa de duas coisas que o ozz não faz sozinho: manter no lugar os pés de quem pisa e calcular os ossos auxiliares, que não deixam a dobra murchar. Se um jogo precisar de centenas de personagens, vale rever o ozz pela compressão e pela velocidade.
- **É aparência.** As regras dizem que movimento toca, em que segundo e com que peso, pelo componente `motion`, ou deixam a escolha com [actor](movimento.md). A pose fica fora do estado, e a foto não a guarda. Ela só muda a partida quando alguém cai: os pedaços do corpo partem dela.
- **A placa move os vértices.** Cada um segue até quatro ossos. O quadro leva também os ossos do quadro anterior, para o antisserrilhado saber quanto cada ponto andou.
