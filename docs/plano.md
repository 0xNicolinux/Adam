# Plano da Adam 2.0

Objetivo: dar à Adam o que falta para jogos 2D com acabamento de indie grande, e provar isso recriando o Beyond the Horizon.

## Decisões (dezembro de 2026)

| Assunto | Decisão |
|---|---|
| Estilo | Pixel art e alta resolução com o mesmo cuidado: o Quinta Marcha usa uma, o Beyond the Horizon usa a outra |
| Arte | Modelos 3D transformados em imagens, em pixel art ou alta resolução, e pacotes CC0 |
| Jogo final | Recriar o Beyond the Horizon inteiro, fora deste repositório. Substituiu o jogo de chefes |
| Verificação | Era na CPU; desde a etapa 12, captura e janela usam a mesma placa e os mesmos shaders |
| Ritmo | Etapas em sequência, um commit local em cada. Sem pausas: o briefing do jogo já foi respondido |
| Compatibilidade | Pode mudar. A demo e os modelos são atualizados junto, com tabela do que mudou |
| Steam | Só deixar preparado, sem a parte que exige conta |

## Regras de todas as etapas

- Todo recurso visual funciona igual na janela e na captura sem janela. Por isso não há shaders livres: os efeitos vêm prontos. O palco, da etapa 10, usa a placa nos dois casos.
- Todo recurso novo tem teste, uma linha em [api.md](api.md) e um exemplo jogável pequeno.
- A mesma partida continua dando o mesmo resultado, com save no meio.
- A etapa só fecha com `scripts/check.sh` passando e a captura conferida.

## Etapas

### 1. Verificação em paralelo

- [x] `check` joga a partida inteira e a partida com save ao mesmo tempo.
- [x] Comparar um resumo de cada quadro, calculado pela engine, em vez de ler o estado inteiro em Python.
- [x] Vários jogos e várias fitas por comando, com limite de processos para não travar a máquina.
- [x] Folha de capturas: muitos quadros de uma partida em uma imagem, desenhados em paralelo. O vídeo usa o mesmo caminho.

**Feito.** O `check` da demo caiu de 4,7 s para 0,8 s. A engine passou a abrir em 0,03 s, em vez de 0,84 s, porque os sons só são decodificados quando alguém ouve.

**Pronto quando:** o `check` da demo cair de 4,7 s para menos de 2 s e continuar pegando os erros plantados.

### 2. Movimento

- [x] Imagem interpolada entre passos, para telas de 120 e 144 Hz. Capturas não mudam.
- [x] Personagem pronto: correr, pular, parede, dash, rampas, plataformas atravessáveis e móveis.
- [x] As dez tolerâncias descritas pelo [Celeste](https://maddymakesgames.com/articles/celeste_and_forgiveness/), cada uma ajustável.

**Feito.** `tests/movimento.py` joga cada tolerância ligada e desligada; o modelo `platformer` é o exemplo jogável. A suavização foi testada por conta, não numa tela de 144 Hz.

**Pronto quando:** uma sala de teste usar tudo, com uma fita para cada tolerância.

### 3. Combate e chefes

- [x] Áreas de golpe e de dano, recuo, invencibilidade e morte.
- [x] Impacto: congelar por alguns quadros, piscar em branco, tremor e partículas.
- [x] Padrões de ataque: aviso, golpe, recuperação, sequência, sorteio sem repetição e troca de fase por vida.
- [x] Projéteis em quantidade, com medida de custo.

**Feito.** O modelo `chefe` tem uma fita de vitória e uma de derrota. Mil projéteis custam uns 2 ms de regras por passo.

**Pronto quando:** um chefe provisório, com duas fases, puder ser vencido e perdido por fitas.

### 4. Animação e arte

- [x] Importar Aseprite: animações, duração por quadro, eventos e áreas de golpe.
- [x] Ferramenta de 3D para imagem no Blender, a partir da usada nos carros da demo: ângulos, poses e o mesmo formato do Aseprite. Saída em alta resolução ou em pixel art com paleta única e contorno.
- [x] Transições entre animações, esticar e achatar.
- [x] Imagens soltas da memória quando não são mais usadas.

**Feito.** `tools/sprites3d.py` e `tools/aseprite.py` geram o mesmo formato; o herói do modelo `chefe` veio de um modelo 3D CC0. O conversor recusa mapas de blocos e misturas especiais do Aseprite.

**Pronto quando:** um personagem 3D livre virar folha de sprites animada e lutar na sala da etapa 3.

### 5. Visual

- [x] Camadas com profundidade: o parallax sai da distância.
- [x] Luz: ambiente escuro, luzes suaves e coloridas, brilho.
- [x] Efeitos prontos: desfoque de fundo, névoa, troca de paleta, distorção, vinheta e correção de cor.
- [x] Malha com textura, para capas, cabelos, plantas e água.
- [x] Partículas com imagem, cor e tamanho ao longo da vida.

**Feito.** `layer`, `light`, `glow`, `mesh` e `vignette` em `src/media/effects.cpp`. Uma cena carregada saiu igual pela CPU e por OpenGL fora da tela (0,2% dos valores com diferença visível, só em bordas) e custou uns 30 ms na CPU em 960 × 540, perto de um quarto disso em 480 × 270.

**Pronto quando:** a mesma cena sair igual pela janela e pela captura, dentro de 16,7 ms por quadro na CPU em 480 × 270 e pela janela em 1280 × 720.

### 6. Fases

- [x] Importar [LDtk](https://ldtk.io): blocos, colisão, objetos e regras automáticas.
- [x] Salas ligadas, portas, transições, câmera por sala e pontos de retorno.
- [x] Mapa do mundo e carga por área.

**Feito.** `src/api/fases.lua`. `tests/fases.py` percorre três salas ida e volta; o mundo de exemplo do próprio LDtk 1.5.3 também abriu, com blocos automáticos e passagem de sala.

**Pronto quando:** três salas feitas no editor forem percorridas por uma fita, ida e volta. O jogo de chefes usa pouco disto; a etapa é menor que as outras.

### 7. Som

- [x] Música em camadas sincronizadas, que entram e saem conforme a luta, com ponto de repetição.
- [x] Abafamento, eco e redução da música nos impactos.
- [x] Variação automática de volume e tom, e limite de sons iguais ao mesmo tempo.

**Feito.** `s.loops` e `s.mix` descrevem o que deve soar, então a música volta com o save. `tests/som.py` mede no WAV o alinhamento das camadas, a cauda do eco, o abafamento e o limite. Ninguém ouviu em alto-falante ainda.

**Pronto quando:** o WAV gravado mostrar as camadas alinhadas e nenhum estouro de volume.

### 8. Controles e acabamento

- [x] Trocar teclas e botões, gatilhos, segundo analógico e vibração.
- [x] Ícones do controle em uso: Xbox, PlayStation, Switch, Steam Deck ou teclado.
- [x] Menu de opções pronto: volumes, tela, controles, tremor reduzido e tamanho do texto.
- [x] Vários saves, com cópia de segurança. Pasta de saves e texto dentro do que a [Steam pede](https://partner.steamgames.com/doc/steamhardware/compat).

**Feito.** `src/api/opcoes.lua`. `tests/opcoes.py` usa o menu inteiro só com entradas de controle, e `tests/unidade.cpp` liga um controle virtual da SDL. Falta testar com um controle de verdade: vibração e ícones certos dependem dele.

**Pronto quando:** o menu inteiro puder ser usado só com controle simulado, sem janela.

### 9. Guias para agentes e versão 2.0

- [x] Reescrever as skills de plataforma, câmera, fases, sensação de jogo e visual para a API da Adam. Hoje elas citam Godot e Unity.
- [x] Refazer o modelo de plataforma e criar um de chefe.
- [x] Atualizar os outros modelos e o Quinta Marcha, com prédios da pista noturna melhores.
- [x] Tabela do que mudou da 1.0 para a 2.0.

**Feito.** Oito skills escritas para a Adam; as antigas, com código de Godot e Unity, saíram do repositório. A Avenida Neon ganhou prédios próprios, e a música da demo volta com o save. A suíte passou no Linux; a do Windows só roda no GitHub, depois do push.

**Pronto quando:** a suíte passar no Linux e no Windows do GitHub.

### 10. Beyond the Horizon

Jogo de lançar um avião com catapulta, feito em 3D para navegador, recriado em 2D. O original, as capturas e o briefing ficam em `../adam-jogos/referencias/beyond-the-horizon`.

- [x] Portar as regras com os mesmos números: voo, sorteio, peças, preços, missões, memórias e textos.
- [x] Refazer em imagens os modelos e cenários, com o visual próximo do original: 6 regiões em camadas, avião com as peças e hangar em 8 estágios.
- [x] Telas: título, história, oficina, rota, diário, plano de voo, partida e boletim.
- [x] Som e música por região, em camadas.
- [x] Comparar o voo com o original: mesma semente e mesmas entradas precisam dar trajetórias equivalentes.
- [x] O que faltar na engine volta para ela como recurso geral, nunca como regra deste jogo.

**Feito, falta a aprovação.** O voo bate com o original em 60 partidas de mesma semente. Uma fita vai do jogo novo à cena final em 7 voos, só com teclas. O visual pediu uma cena iluminada na placa, que virou recurso da engine: o palco (`screen.stage`), com luz de HDRI, materiais, sombras, reflexos, nuvens volumétricas e acabamento de câmera. A arte é gerada no Blender.

**Pronto quando:** fitas cobrirem as 6 regiões e o final, e uma pessoa jogar e aprovar.

### 11. Entrega

- [x] Montar todos os shaders antes do primeiro quadro, com uma tela de espera.
- [x] Predefinições gráficas, da Mínima à Ultra, e uma automática. Cada ajuste também muda sozinho.
- [x] Sincronia vertical, limite de quadros e taxa na tela.
- [x] Pacotes de Windows e Linux que abrem com dois cliques, com aviso na tela quando algo falta.
- [x] Jogos fora do repositório; o README só mostra capturas.

**Feito, falta a prova em outros computadores.** O pacote do Windows abriu no Wine com clique duplo; ainda não foi aberto num Windows de verdade, nem em placas NVIDIA e Intel.

### 12. Qualidade de imagem

- [x] Palco separado em arquivos por assunto.
- [x] Temporal novo: história no tamanho da tela, menos rastro e borrão, e recomposição do detalhe abaixo de 100%. Rápido refeito.
- [x] Sombra que amolece com a distância, brilho sem cintilar e folhagem sem franja escura.
- [x] Folhas e texturas sobem para a placa fora do quadro e são reaproveitadas.
- [x] 2D comum na placa, com imagens reduzidas, desfoque, luz e degradês melhores (veja [arquitetura.md](arquitetura.md)).

**Feito, falta a prova em outros computadores.** Medido só numa RX 9060 XT.

## Fora do plano

Shaders livres, jogo em rede, celular, consoles e conquistas da Steam.
