# Plano da Adam 2.0

Objetivo: dar à Adam o que falta para jogos 2D com acabamento de indie grande, e provar isso com um jogo de lutas contra chefes.

## Decisões (dezembro de 2026)

| Assunto | Decisão |
|---|---|
| Estilo | Pixel art primeiro. Alta resolução continua funcionando |
| Arte | Modelos 3D livres renderizados como pixel art, e pacotes CC0 |
| Jogo final | Só lutas contra chefes, com briefing próprio, fora deste repositório |
| Verificação | CPU, com todos os núcleos. A janela continua usando a placa de vídeo |
| Ritmo | Etapas em sequência, um commit local em cada. Pausa só no briefing do jogo |
| Compatibilidade | Pode mudar. A demo e os modelos são atualizados junto, com tabela do que mudou |
| Steam | Só deixar preparado, sem a parte que exige conta |

## Regras de todas as etapas

- Todo recurso visual funciona igual na janela e na captura sem janela. Por isso não há shaders livres: os efeitos vêm prontos.
- Todo recurso novo tem teste, uma linha em [api.md](api.md) e um exemplo jogável pequeno.
- A mesma partida continua dando o mesmo resultado, com save no meio.
- A etapa só fecha com `scripts/check.sh` passando e a captura conferida.

## Etapas

### 1. Verificação em paralelo

- [ ] `check` joga a partida inteira e a partida com save ao mesmo tempo.
- [ ] Comparar um resumo de cada quadro, calculado pela engine, em vez de ler o estado inteiro em Python.
- [ ] Vários jogos e várias fitas por comando, com limite de processos para não travar a máquina.
- [ ] Folha de capturas: muitos quadros de uma partida em uma imagem, desenhados em paralelo. O vídeo usa o mesmo caminho.

**Pronto quando:** o `check` da demo cair de 4,7 s para menos de 2 s e continuar pegando os erros plantados.

### 2. Movimento

- [ ] Imagem interpolada entre passos, para telas de 120 e 144 Hz. Capturas não mudam.
- [ ] Personagem pronto: correr, pular, parede, dash, rampas, plataformas atravessáveis e móveis.
- [ ] As dez tolerâncias descritas pelo [Celeste](https://maddymakesgames.com/articles/celeste_and_forgiveness/), cada uma ajustável.

**Pronto quando:** uma sala de teste usar tudo, com uma fita para cada tolerância.

### 3. Combate e chefes

- [ ] Áreas de golpe e de dano, recuo, invencibilidade e morte.
- [ ] Impacto: congelar por alguns quadros, piscar em branco, tremor e partículas.
- [ ] Padrões de ataque: aviso, golpe, recuperação, sequência, sorteio sem repetição e troca de fase por vida.
- [ ] Projéteis em quantidade, com medida de custo.

**Pronto quando:** um chefe provisório, com duas fases, puder ser vencido e perdido por fitas.

### 4. Animação e arte

- [ ] Importar Aseprite: animações, duração por quadro, eventos e áreas de golpe.
- [ ] Ferramenta de 3D para pixel art no Blender, a partir da usada nos carros da demo: ângulos, poses, paleta única, contorno e o mesmo formato do Aseprite.
- [ ] Transições entre animações, esticar e achatar.
- [ ] Imagens soltas da memória quando não são mais usadas.

**Pronto quando:** um personagem 3D livre virar folha de sprites animada e lutar na sala da etapa 3.

### 5. Visual

- [ ] Camadas com profundidade: o parallax sai da distância.
- [ ] Luz: ambiente escuro, luzes suaves e coloridas, brilho.
- [ ] Efeitos prontos: desfoque de fundo, névoa, troca de paleta, distorção, vinheta e correção de cor.
- [ ] Malha com textura, para capas, cabelos, plantas e água.
- [ ] Partículas com imagem, cor e tamanho ao longo da vida.

**Pronto quando:** a mesma cena sair igual pela janela e pela captura, dentro de 16,7 ms por quadro na CPU em 480 × 270.

### 6. Fases

- [ ] Importar [LDtk](https://ldtk.io): blocos, colisão, objetos e regras automáticas.
- [ ] Salas ligadas, portas, transições, câmera por sala e pontos de retorno.
- [ ] Mapa do mundo e carga por área.

**Pronto quando:** três salas feitas no editor forem percorridas por uma fita, ida e volta. O jogo de chefes usa pouco disto; a etapa é menor que as outras.

### 7. Som

- [ ] Música em camadas sincronizadas, que entram e saem conforme a luta, com ponto de repetição.
- [ ] Abafamento, eco e redução da música nos impactos.
- [ ] Variação automática de volume e tom, e limite de sons iguais ao mesmo tempo.

**Pronto quando:** o WAV gravado mostrar as camadas alinhadas e nenhum estouro de volume.

### 8. Controles e acabamento

- [ ] Trocar teclas e botões, gatilhos, segundo analógico e vibração.
- [ ] Ícones do controle em uso: Xbox, PlayStation, Switch, Steam Deck ou teclado.
- [ ] Menu de opções pronto: volumes, tela, controles, tremor reduzido e tamanho do texto.
- [ ] Vários saves, com cópia de segurança. Pasta de saves e texto dentro do que a [Steam pede](https://partner.steamgames.com/doc/steamhardware/compat).

**Pronto quando:** o menu inteiro puder ser usado só com controle simulado, sem janela.

### 9. Guias para agentes e versão 2.0

- [ ] Reescrever as skills de plataforma, câmera, fases, sensação de jogo e visual para a API da Adam. Hoje elas citam Godot e Unity.
- [ ] Refazer o modelo de plataforma e criar um de chefe.
- [ ] Atualizar os outros modelos e o Quinta Marcha, com prédios da pista noturna melhores.
- [ ] Tabela do que mudou da 1.0 para a 2.0.

**Pronto quando:** a suíte passar no Linux e no Windows do GitHub.

### 10. Jogo de chefes

- [ ] Briefing com o usuário. **Aqui o trabalho para e espera as respostas.**
- [ ] Um chefe completo primeiro, para acertar a qualidade. Os outros só depois.
- [ ] Proposta de tamanho: três chefes, um personagem, três cenários e menu completo.
- [ ] O que faltar na engine volta para ela como recurso geral, nunca como regra deste jogo.

**Pronto quando:** cada chefe puder ser vencido por uma fita, e uma pessoa jogar e aprovar.

## Fora do plano

Shaders livres, captura pela placa de vídeo, jogo em rede, celular, consoles e conquistas da Steam.
