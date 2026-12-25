# Plano da Adam 3.0

**Situação: em execução desde 25 de dezembro de 2026.** Etapas 0 a 4 feitas.

A 3.0 é uma engine nova: 2D, 2.5D e 3D na mesma cena, com um renderizador, uma física e um jeito só de guardar o estado. A prova é um jogo de surf 3D com cara de filme de animação, e depois o Beyond the Horizon portado.

Base: a auditoria da 2.0 e nove pesquisas de dezembro de 2026. Os pontos marcados com ✔ foram conferidos por mim na fonte; os outros vêm das pesquisas. Nada aqui foi compilado ainda.

## O que muda e por quê

| Problema medido na 2.0 | Resposta na 3.0 |
|---|---|
| O estado é copiado inteiro C++ → Lua → C++ a cada passo. Com 5.000 objetos, uns 95% dos 4,3 ms das regras são cópia | O estado mora em um lugar só. O script lê e escreve direto nele |
| O mundo físico é refeito a cada passo, e pilhas de caixas desabam | O mundo físico persiste e entra no save |
| Dois renderizadores emendados: SDL_Renderer no 2D e SDL_GPU no palco | Um renderizador. 2D é a mesma cena com câmera ortográfica |
| Só sol e céu, câmera quase fixa, sem personagem com esqueleto | Luzes locais, câmera livre, esqueleto, cabelo e tecido |
| Cada jogo faz seu conversor de arte e sua interface à mão | Um conversor da engine e uma biblioteca de interface |
| Regra de um jogo (tinta de avião) dentro do shader geral | Materiais e shaders do jogo ficam no jogo |

**Fica, como ideia e como teste:** jogos em texto, script em caixa fechada, replay idêntico, save em qualquer quadro, jogo sem janela, agente por JSONL, erros em português com arquivo e linha.

## Linguagens

| Onde | Escolha | Segunda opção |
|---|---|---|
| Engine | **C++23**, compilado com Clang nos dois sistemas, sem módulos e sem reflexão | Rust com wgpu |
| Regras do jogo | **Luau**, com tipos obrigatórios | Lua 5.5 |
| Shaders | **Slang** | GLSL |
| Interface | **RML e RCSS** (marcação e estilo, parecidos com HTML e CSS) | layout próprio |
| Ferramentas e testes de fora | **Python** | |
| Arte | **Python do Blender**, em scripts versionados com o jogo | |

- **C++ e não Rust:** Jolt, ozz, RmlUi, Luau e Slang entram sem camada de ligação. O preço é a segurança de memória, coberta por sanitizers, avisos como erro e fuzzing. Se corrupção de memória continuar aparecendo depois da etapa 2, a escolha é reaberta.
- **Luau e não Lua:** o [stack da 2.0](stack.md) o recusou por ser um dialeto. O que mudou foi o peso: os tipos pegam erros de agentes antes de rodar, e a API tem acesso direto a campos de objetos do C++, sem cópia ✔. O preço: todo Lua de hoje precisa ser portado.

## Stack

| Peça | Escolha | Versão | Licença |
|---|---|---|---|
| Janela, controle, dispositivo de som | [SDL3](https://github.com/libsdl-org/SDL) | 3.4.22 | Zlib |
| Placa de vídeo | **Vulkan 1.3 direto**, com [volk](https://github.com/zeux/volk), [VMA](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator) e [vk-bootstrap](https://github.com/charles-lunarg/vk-bootstrap) | 1.4.350 · 3.5.0 ✔ | MIT ✔ |
| Shaders | [Slang](https://github.com/shader-slang/slang) | 2026.24.2 ✔ | Apache-2.0 com exceção LLVM ✔ |
| Física | [Jolt](https://github.com/jrouwe/JoltPhysics) | 5.7.0 ✔ | MIT ✔ |
| Animação | [ozz-animation](https://github.com/guillaumeblanc/ozz-animation) | 0.17.0 ✔ | MIT ✔ |
| Script | [Luau](https://github.com/luau-lang/luau) e [luau-lsp](https://github.com/JohnnyMorganz/luau-lsp) | 0.751 · 1.71.0 ✔ | MIT ✔ |
| Fitas e protocolo do agente | [nlohmann/json](https://github.com/nlohmann/json) | 3.12.0 | MIT |
| Tarefas em paralelo | [enkiTS](https://github.com/dougbinks/enkiTS) | 1.12 ✔ | Zlib ✔ |
| Som | [miniaudio](https://github.com/mackron/miniaudio), com mixagem própria | 0.11.26 ✔ | domínio público ou MIT-0 |
| Interface | [RmlUi](https://github.com/mikke89/RmlUi), com desenho próprio | 6.3 ✔ | MIT ✔ |
| Texto | [FreeType](https://freetype.org), [HarfBuzz](https://github.com/harfbuzz/harfbuzz) e [msdf-atlas-gen](https://github.com/Chlumsky/msdf-atlas-gen) | — · 15.2.0 · 1.4 ✔ | FTL · MIT antiga · MIT |
| Malhas | [fastgltf](https://github.com/spnda/fastgltf) e [meshoptimizer](https://github.com/zeux/meshoptimizer) | 1.0.3 · 1.3 ✔ | MIT ✔ |
| Texturas | KTX2 com [zstd](https://github.com/facebook/zstd), BC7 por [bc7enc_rdo](https://github.com/richgel999/bc7enc_rdo) | 1.6.0 (zstd) ✔ | BSD-3 · MIT e Apache-2.0 |
| Medição | [Tracy](https://github.com/wolfpld/tracy), [Dear ImGui](https://github.com/ocornut/imgui) | 0.15.1 · 1.93.1 ✔ | BSD-3 · MIT |
| Testes | [doctest](https://github.com/doctest/doctest), [FLIP](https://github.com/NVlabs/flip) | 2.5.3 ✔ · — | MIT · BSD-3 |
| Compilação | CMake com presets, Ninja, ccache; dependências fixadas por SHA-256 e compiladas do código | | |

Saem: SDL_Renderer, SDL_GPU, SDL3_mixer, SDL3_ttf, Box2D, Lua 5.4 e SMAA.

### Onde discordei das pesquisas

- **vcpkg:** recusado. Jolt, Luau e ozz precisam das mesmas opções de ponto flutuante e dos mesmos sanitizers que a engine. A lista com SHA-256 que já usamos faz isso.
- **Descrição de componentes virando C++:** só para os da engine. Os do jogo são texto, e o formato deles é montado ao abrir o jogo; senão cada jogo exigiria compilar a engine.
- **Dois textos, um para a interface e outro para o mundo:** seria a primeira emenda. O RmlUi aceita um motor de fontes de fora ✔, então o nosso serve aos dois.
- **RmlUi sobre SDL_GPU:** não combina com Vulkan direto. Além disso, os desenhos prontos para os dois não têm recorte arredondado, sombra nem desfoque ✔. O nosso terá.
- **XeGTAO como dependência:** o repositório foi arquivado ✔. Serve de referência do método.

### Por que Vulkan direto

A SDL_GPU foi boa para a 2.0, mas não oferece ray tracing nem mesh shaders, que "não são para o futuro próximo" ✔, e o pedido de bindless foi fechado como não planejado ✔. Uma engine nova não deve nascer nesse teto. O preço é mais código e sincronização nossa. O render graph calcula as barreiras, e a validação do Vulkan reprova o teste. Se mesmo assim a sincronização virar fonte repetida de erros, o plano B é a [NVRHI](https://github.com/NVIDIA-RTX/NVRHI) (MIT).

## Arquitetura

```
base → plataforma → gpu → render ─┐
  │                               ├→ jogo → agente e janela
  └→ estado → fisica, animacao ───┘
              script, som, interface
```

Cada módulo é um alvo do CMake e só enxerga o que `camadas.toml` permite. As regras rodam sem `gpu` nem `render`.

### Estado

- O jogo declara seus componentes em texto, com tipos. A engine guarda cada campo em uma coluna de memória e identifica cada objeto por número e geração.
- O script recebe uma referência ao objeto: `barco.vida -= 1` altera a coluna, sem cópia.
- **Foto:** cópia das colunas, do sorteio, dos eventos, dos temporizadores e da física. Serve a replay, volta no tempo e testes.
- **Save do jogador:** campos com nome e versão, para sobreviver a atualizações do jogo.
- Variável solta no script não entra no save. Um teste carrega a foto em um script recém-aberto e acusa a diferença.

### Um passo do jogo

Passo fixo de 60 por segundo: entrada → regras → física → eventos em ordem estável → resumo do estado. O desenho interpola entre dois passos. Cabelo, tecido, spray e espuma vêm depois, só como aparência: nunca voltam às regras.

### Replay

O replay idêntico continua garantido na mesma compilação. Entre Linux e Windows vira **meta testada**: Clang nos dois, sem contração de ponto flutuante, seno e potência próprios no script e Jolt no modo multiplataforma, que custa cerca de 8%. Imagem igual entre placas diferentes não é prometida: o Vulkan não garante isso. Janela e captura usam o mesmo caminho e dão a mesma imagem na mesma máquina.

## Renderização

Forward+ em clusters com um render graph pequeno. O padrão combina com água, vidro, folhagem e materiais estilizados, que são o centro do que você quer.

| Ordem | Passada |
|---|---|
| 1 | Esqueletos e molas aplicados às malhas, em compute |
| 2 | Descarte do que não aparece e desenho indireto |
| 3 | Sombras: cascatas para o sol e um atlas para as luzes locais |
| 4 | Profundidade, normal e movimento |
| 5 | Luzes por cluster; oclusão de ambiente (método GTAO); sombra de contato |
| 6 | Opacos: malhas, sprites com normal, areia, pele, tecido |
| 7 | Céu e nuvens |
| 8 | Água, com refração e reflexo |
| 9 | Transparentes e partículas |
| 10 | Antisserrilhado temporal próprio, com ampliação |
| 11 | Desfoque, brilho, exposição, AgX e cor por cena |
| 12 | Pixel art na grade, interface e texto, sem borrão temporal |

**2D, 2.5D e 3D:** sprite é um plano na cena, com a mesma luz e a mesma sombra das malhas. Pixel art tem dois modos: puro, em resolução interna e escala inteira, e misturado ao 3D.

| Entra na 3.0 | Fica preparado para depois | Fora, com motivo |
|---|---|---|
| Luzes locais, sondas de luz assadas, IBL | Luz indireta dinâmica (DDGI), ray tracing opcional | Geometria virtual tipo Nanite: rende em cenas muito maiores |
| Sombras em cascata, locais e 2D | Mesh shaders | Virtual shadow maps: a Epic as recomenda junto do Nanite |
| Troca de nível de detalhe por erro menor que 1 pixel | HDR de saída | DLSS, XeSS e FSR 4: binários fechados |
| Ampliação própria | FSR 3.1, [MIT na v1.1.4](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/blob/v1.1.4/LICENSE.txt) ✔ | Geração de quadros |

**Meta de desempenho, a medir:** 1440p a 60 quadros por segundo na RX 9060 XT com qualidade máxima; predefinições abaixo dela para placas mais fracas e Steam Deck. Cada passada tem orçamento e tempo registrado.

## Surf

### A onda

Simular o fluido em tempo real está fora. O filme Tá Dando Onda [descartou a simulação](https://www.imageworks.com/sites/default/files/2023-10/making-waves-for-surfs-up.pdf) porque os animadores precisavam de controle, e o [Horizon Forbidden West](https://advances.realtimerendering.com/s2022/SIGGRAPH2022-Advances-Water-Malan.pdf) aplica uma seção animada ao longo da frente da onda. Fazemos o mesmo:

1. Um perfil 2D animado: inchar, empinar, formar o lábio, fechar o tubo e virar espuma.
2. O perfil é varrido ao longo da crista. A idade da quebra muda ao longo dela, e o tubo corre.
3. Processador e placa leem **a mesma tabela**. A prancha anda sobre a superfície da onda, então "está no tubo" é conta exata.
4. Espuma, spray, ondulação fina e o mar ao redor são só aparência.

### Aparência, em ordem de impacto

Cor pela espessura da parede (azul fundo a turquesa, com o sol por trás) → espuma em camadas → brilho em movimento → reflexo do céu → fundo de areia e cáusticas → areia molhada, linha d'água e pegadas → spray em massa → palmeiras com o mesmo vento.

### Surfista

- Bloco simples primeiro, já surfando. A folha de referência e a silhueta passam por você antes da malha final.
- Rigify no Blender; na engine, ozz para misturar poses, IK para prender os pés à prancha e molas no tronco.
- Cabelo em 8 a 20 mechas modeladas, cada uma com 3 a 6 ossos de mola e colisão com a testa. É o caminho com melhor silhueta e menor risco.
- Short em tecido do Jolt, num mundo físico separado do das regras. Plano B: molas na barra.
- Queda: o corpo passa da animação para a física aos poucos.

### Blender

O MCP oficial do Blender serve para modelar e olhar junto. O resultado que vale é sempre um **script versionado** que refaz a peça sem janela. Assim a arte se repete e se corrige. O MCP executa código gerado por IA sem proteção e, por decisão do Nícolas, roda no usuário dele. Por isso: ligado só durante a modelagem, com o trabalho salvo antes, e sem scripts nem arquivos `.blend` de terceiros. Ele ainda não está conectado aqui, e não consegui abrir a página oficial para confirmar a instalação.

## Assets, som e interface

- **`adam cook`:** converte glTF, Aseprite, LDtk, PNG e WAV. Só refaz o que mudou e recarrega com o jogo aberto. Não aceita arquivo sem licença declarada.
- **Qualidade:** nada é comprimido às cegas. O conversor mede a diferença de cada textura e, acima do limite que você aprovar, guarda sem perda. Pixel art e interface nunca são comprimidas com perda.
- **Fases:** LDtk no 2D e Blender no 3D. O carregamento é por pedaços, com antecedência; se atrasar, a transição espera, e nada surge à vista.
- **Som:** canais com volume próprio, abafamento, eco por zona, música em camadas que troca no compasso e gravação em WAV para teste. FMOD e Wwise ficam fora: são pagos acima de certo porte e não podem ir numa engine aberta.
- **Interface:** RmlUi ligado ao estado do jogo, com navegação por controle e estilo próprio em cada jogo.
- **Tradução e acessibilidade:** textos por idioma com plurais, legendas, tamanho de letra, controles remapeáveis, opções de cor e de tremor.
- **Steam:** a engine tem uma porta vazia; o código da Steam fica em repositório privado.

## Regras contra um novo Frankenstein

O teste reprova quando:

1. um módulo inclui o que `camadas.toml` não permite, ou há ciclo;
2. algo fora de `gpu/` fala com o Vulkan;
3. há aviso do compilador ou do clang-tidy;
4. um arquivo passa de 600 linhas ou uma função de 80, sem exceção escrita;
5. aparecem nomes como `legacy`, `compat`, `_old`, `v2`, ou um `TODO` sem dono;
6. uma dependência entra sem motivo, versão e licença em `docs/decisoes/`;
7. uma passada não tem imagem de referência, ou um leitor de arquivo não tem fuzzing;
8. a validação do Vulkan acusa qualquer coisa.

E uma regra de processo: imagem de referência, limite ou camada só muda em commit separado, com a sua aprovação. Assim um agente não afrouxa o próprio teste.

**Código antigo:** a branch `adam-3.0` apaga `src/` no primeiro commit de código. A 2.0 continua inteira na `main`, e o Beyond roda nela até ser portado. O que valer a pena (contas de TAA, sombra suave, nuvens, AgX, leitor de Aseprite) volta arquivo por arquivo, revisado. Os testes de comportamento da 2.0 viram a lista do que a 3.0 precisa cumprir.

## Etapas

Cada etapa termina com algo que roda. As três primeiras são provas: se uma falhar, o plano muda antes de a engine crescer em cima dela.

| # | Etapa | Pronta quando |
|---|---|---|
| 0 | **Fundação:** árvore nova, camadas, compilação, testes, Linux e Windows no GitHub | um programa vazio passa em tudo, e um erro plantado de cada regra é reprovado |
| 1 | **Prova do estado:** colunas, Luau, foto e replay | com 5.000 objetos, trocar dados com o script custa menos de 0,5 ms por passo; foto em qualquer quadro, aberta em outro processo, continua idêntica |
| 2 | **Prova da física:** Jolt em 3D e preso a um plano | pilha de 10 caixas fica de pé por 60 s em 2D e 3D; save em cada quadro continua idêntico com 1 e 8 threads, incluindo boneco articulado e corpos criados no meio |
| 3 | **Prova da imagem:** Vulkan, render graph, Slang | uma cena com sprite, malha 3D e lâmpada, a mesma luz e sombra nos três, idêntica na janela e na captura, sem aviso da validação |
| 4 | **Prova da onda:** perfil varrido, prancha em cinza, depois uma captura bonita | o tubo se forma e corre, a prancha entra e sai dele com replay idêntico, e **você aprova a imagem** |
| 5 | **Renderizador completo:** passadas da tabela, partículas, antisserrilhado | cenas de teste em 2D, 2.5D e 3D aprovadas, dentro do orçamento |
| 6 | **Personagem:** animação, IK, cabelo, tecido, queda | o surfista faz cada manobra em vídeo capturado na engine, aprovado por você |
| 7 | **Assets, som, interface, tradução** | mudar um arquivo recarrega o jogo aberto; um menu completo funciona só com controle |
| 8 | **Jogo de surf** | uma praia completa, com manobras, combos, tubo, pontuação e recordes, do menu ao fim |
| 9 | **Porte:** Beyond the Horizon e modelos | o Beyond termina na 3.0, e você o considera igual ou melhor que na 2.0 |
| 10 | **Lançamento:** guia de mudanças, pacotes, documentação, skills | tudo passa nos dois sistemas, e nada da 2.0 resta na árvore |

As etapas 1, 2 e 3 não dependem umas das outras. O jogo de surf começa pelo briefing, antes da etapa 4, e fica fora deste repositório.

**Etapa 1, resultado:** uma foto de cada um dos 601 quadros do jogo de prova, aberta em outro processo, continua idêntica. Mover 5.000 objetos custa 0,42 ms; regras que tocam mais campos passam de 0,5 ms (0,91 ms com 7 acessos por objeto). Detalhes e pendências em [estado.md](decisoes/estado.md).

**Etapa 2, resultado:** o Jolt serve ao 2D e ao 3D, e o Box2D não volta. As pilhas ficam de pé por 60 s mesmo sem dormir, e uma foto de cada um dos 601 quadros, com bonecos articulados e corpos criados no meio, continua idêntica com 1 e 8 threads. Seno e potência agora vêm da engine, não do sistema. Detalhes e limites em [fisica.md](decisoes/fisica.md).

**Etapa 3, resultado:** sprite, malhas e lâmpada dividem um shader só, com a mesma luz e sombra, e a mesma cena sai em 2D, 2.5D e 3D só trocando a câmera. A imagem lida da janela é idêntica, byte a byte, à da captura, sem nenhum aviso da validação. Isso foi conferido em uma janela no Hyprland e, nos testes, com a janela sem tela do SDL, na RX 9060 XT e no Vulkan por software. Detalhes e limites em [imagem.md](decisoes/imagem.md).

**Etapa 4, resultado:** a onda é um corte desenhado no jogo e varrido ao longo da crista, com a mesma conta no processador e na placa. O tubo se forma e corre, a prancha entra e sai dele, e a partida se repete idêntica nos 657 quadros, com 1 e 8 threads e continuando de 26 fotos. O Nícolas aprovou a imagem e escolheu a câmera "atrás e ao lado" para jogar. Faltou conferir o teclado e a fluidez em uma janela de verdade. Detalhes e limites em [onda.md](decisoes/onda.md).

## Riscos

| Risco | Como reduzir |
|---|---|
| Tamanho: é a engine inteira mais dois jogos | Provas primeiro; só entra o que o surf ou o Beyond usarem |
| Personagem com cara genérica ou movimento sem peso. É o maior risco visual, e imagem parada não o revela | Aprovação por fase, vídeos curtos, referência em vídeo; um artista para a malha base é opção |
| Impacto da onda e espuma fracos | Prova na etapa 4; plano B com volume pré-calculado |
| Jolt pior que o Box2D em 2D | A prova 2 decide. Se perder, o Box2D 3.2 volta só para o 2D, com o custo de dois sistemas |
| Restaurar o Jolt em outro processo não é o caso documentado, que é voltar no mesmo mundo ✔ | Prova 2, com os mesmos números de corpo |
| Slang e Luau mudam rápido | Versões fixas; atualizar é um commit próprio |
| Windows, NVIDIA e Intel sem máquina para testar | Vulkan por software no GitHub; placa real antes de lançar |

**Patente:** ondas que quebram a partir de simulação de águas rasas são de uma [patente da NVIDIA](https://patents.google.com/patent/US8204725), listada como ativa até 2030. Pelo resumo que li, as reivindicações exigem essa simulação, que não usamos. Isso não é parecer jurídico.

## Decisões do Nícolas

| Assunto | Decisão |
|---|---|
| Script | Luau, com o porte de todo o Lua atual |
| Código da 2.0 | `src/` é apagado no início da branch; a 2.0 fica na `main` |
| Câmera do surf | "Atrás e ao lado" para jogar, escolhida na etapa 4 depois de comparar com "de lado, solta" |
| Blender | MCP oficial no usuário dele, não em um separado |
