#include "estado/visual.hpp"

#include <algorithm>
#include <iterator>
#include <string>
#include <vector>

#include "estado/schema.hpp"

namespace adam {

std::vector<ComponentSpec> placeComponents() {
  return {{"place",
           {{"at", Vec3{}},       // o meio dele, em metros; y é para cima
            {"turn", Vec3{}}}}};  // eixo do giro, com o ângulo no comprimento; em 2D, só z
}

namespace {

// O que cada objeto da cena pode ter.
std::vector<ComponentSpec> objectComponents() {
  using Text = std::string;
  return {
      // Sprite e malha são a mesma coisa: um sprite é um plano na cena, com a mesma luz e sombra.
      {"look",
       {{"model",
         Text("sprite")},      // sprite, cloth (dividido, para dobrar), box, sphere, ring, cylinder,
                               // capsule, ramp ou um arquivo: .glb, .sprite.luau, .map.luau ou .terrain.luau
        {"image", Text("")},   // PNG na pasta do jogo; vazio é branco, ou a imagem do .glb
        {"relief", Text("")},  // PNG com a direção da superfície em cada ponto (normal map)
        {"finish", Text("")},  // PNG do acabamento, como no glTF: verde é o quanto é fosco, e azul, metal
        {"gloss", -1.0},       // de 0, fosco, a 1, espelho; -1 é o do .glb
        {"metal", -1.0},       // de 0 a 1: o metal só tem reflexo, da cor dele; -1 é o do .glb
        {"scale", Vec3{1, 1, 1}},  // em metros
        {"tint", Vec3{1, 1, 1}},   // cor que multiplica a da imagem
        {"glow", 0.0},             // quanto brilha sozinho
        {"opacity", 1.0},          // menos que 1 deixa ver através
        {"shadow", true},          // faz sombra; chuva, faísca e luz não precisam, e sem isso custam menos
        {"stains", true},          // as marcas (decal) pegam nele; em quem segue ossos, nunca
        {"softEdge", false},   // a imagem tem partes meio transparentes; sem isto, cada ponto aparece ou some
        {"coarse", false},     // de quem deixa ver através: calculado em um quarto dos pontos e ampliado sem
                               // vazar nos contornos. Para nuvem, fumaça e o que mais não tem linha fina
        {"shader", Text("")},  // um .slang do jogo com surface() ou bend(); veja shaders/custom.slang
        {"shaderImage", Text("")},  // PNG que só ele lê, em spot.extra: uma máscara de pintura, por exemplo
        {"dials", Vec3{}},          // números que ele lê
        {"dialTint", Vec3{1, 1, 1}}},  // uma cor que ele lê
       "place"},
      {"lamp",
       {{"light", Vec3{1, 1, 1}},  // cor
        {"power", 10.0},           // força
        {"reach", 10.0}},          // até onde ilumina, em metros
       "place"},
      // Um pedaço de neblina, em uma caixa que gira com turn. Soma-se à da cena inteira.
      {"fog",
       {{"fogSize", Vec3{4, 2, 4}},  // em metros
        {"fogSight", 3.0},           // como mistSight
        {"fogEdge", 0.6},            // de 0, borda dura, a 1, some desde o meio
        {"fogColor", Vec3{1, 1, 1}}},
       "place"},
      // Uma marca nas superfícies que estão dentro da caixa dela: sangue, rachadura, poça, pegada. Olha para
      // onde um
      // sprite olharia; no chão, turn = vector.create(-math.pi / 2, 0, 0).
      {"decal",
       {{"decalImage", Text("")},         // PNG; vazio é uma mancha redonda
        {"decalRelief", Text("")},        // PNG com a direção da superfície
        {"decalSize", Vec3{1, 1, 0.5F}},  // largura, altura e até que fundura ela pega, em metros
        {"decalTint", Vec3{1, 1, 1}},
        {"decalShow", 1.0},    // de 0, invisível, a 1
        {"decalGloss", -1.0},  // de 0, fosco, a 1, espelho; -1 deixa o que está embaixo
        {"decalMetal", -1.0},
        {"decalLayer", 0.0}},  // a maior fica por cima
       "place"},
      // Solta partículas. Cada uma é uma conta sobre o tempo da partida: a foto não precisa guardá-las.
      {"emitter",
       {{"emitRate", 20.0},                   // por segundo
        {"lifetime", 1.0},                    // de cada uma, em segundos
        {"emitFrom", 0.0},                    // de que segundo da partida
        {"emitUntil", 0.0},                   // até qual; 0 = sem fim. As últimas ainda vivem lifetime
        {"launch", Vec3{0, 1, 0}},            // velocidade ao nascer; gira com turn
        {"scatter", Vec3{0.5F, 0.5F, 0.5F}},  // quanto ela varia para cada lado
        {"birthArea", Vec3{}},                // tamanho da caixa em que nascem
        {"drift", Vec3{}},                    // velocidade do próprio emissor, se ele anda
        {"veer", Vec3{}},                     // e para onde ele vira: o eixo, vezes radianos por segundo
        {"pull", 0.0},                        // para baixo, em m/s²; negativo sobe
        {"airDrag", 0.0},                     // quanto o ar as segura
        // -1 = atravessam tudo; de 0, param onde batem, a 1, quicam sem perder força
        {"ricochet", -1.0},
        {"sizeStart", 0.1},  // tamanho ao nascer, em metros
        {"sizeEnd", 0.1},    // e ao sumir
        {"colorStart", Vec3{1, 1, 1}},
        {"colorEnd", Vec3{1, 1, 1}},
        {"density", 1.0},          // de 0, invisível, a 1
        {"emitGlow", 0.0},         // quanto brilham sozinhas
        {"additive", 0.0},         // 1 soma luz sem tapar o fundo: fogo e faísca
        {"whirl", 0.0},            // giro, em radianos por segundo, para um lado ou outro
        {"stretch", 0.0},          // vira um risco: quantos segundos do voo ele mostra
        {"emitImage", Text("")}},  // PNG; vazio é uma bolinha de borda macia
       "place"},
  };
}

// Como se movem os modelos que têm movimentos.
std::vector<ComponentSpec> figureComponents() {
  using Text = std::string;
  return {
      // Um movimento do modelo de figure, .glb ou .sprite.luau. Vários para o mesmo objeto se misturam pelos
      // pesos.
      {"motion",
       {{"figure", EntityId{}},  // quem se move
        {"clip", Text("")},      // o nome dele no arquivo
        {"moment", 0.0},         // em que segundo dele; quem conta são as regras
        {"weight", 1.0},         // em relação aos outros
        {"loops", false}}},      // depois do fim, volta ao começo
      // O corpo de quem segue ossos, por cima dos movimentos.
      {"posture",
       {{"lean", Vec3{}},  // deita o corpo inteiro por cima dos pés, que não saem do lugar: eixo e ângulo
        {"gaze", Vec3{}},  // para onde a cabeça olha, na cena
        {"heed", 0.0}}},   // quanto ela obedece a gaze, de 0 a 1
      // Quem anda: a engine escolhe e mistura os movimentos pela velocidade do corpo e pelo chão, vira o
      // modelo para onde ele vai e põe os pés dele embaixo do corpo. Serve a um .glb e a um .sprite.luau.
      {"actor",
       {{"actorMoves", Text("")},  // o arquivo .moves.luau
        {"plays", Text("")},       // um dos plays dele; a engine o apaga quando termina
        {"playTime", 0.0},         // em que segundo dele está
        // Quanto as mãos procuram um corrimão ou a parede ao lado dele, de 0 a 1. Pede limbs no arquivo.
        {"actorTouch", 1.0},
        {"actorFacing", Vec3{}},  // para onde se vira; zero: para onde anda
        // Solta o corpo: ele cai pela física, com os limbs do arquivo, a partir da pose em que está. De
        // volta a falso, levanta-se em rising segundos onde está. Sem altura para ficar de pé, arrasta-se até
        // o lugar livre mais perto; sem nenhum, continua caído até haver.
        {"limp", false},
        {"limpPush", Vec3{}},  // velocidade que o tranco soma, mais no alto do corpo
        // Daqui para baixo, quem escreve é a engine.
        {"actorLimp", false},
        {"actorRise", 0.0},  // quanto falta para acabar de se levantar, de 1 a 0
        {"actorGhost", false},
        {"actorSpot", Vec3{}},   // para onde ele se arrasta antes de se levantar
        {"actorCrawls", false},  // e se está fazendo isso
        {"actorGesture", 0.0},   // de que jeito se levanta, de 0 a 3
        {"actorYaw", 0.0},       // para onde o modelo está virado
        {"actorSide", 0.0},      // em 2D, e para que lado vai ficar
        {"actorPace", 0.0},      // metros por segundo, sem trancos
        {"actorSlant", 0.0},     // quanto as pernas andam de lado, em relação a para onde ele olha
        {"actorBack", false},    // anda de costas
        {"actorStride", 0.0},    // em que parte da passada está, de 0 a 1
        {"actorAir", 0.0},       // quanto aparece o movimento do ar, de 0 a 1
        {"actorFall", 0.0},      // e, nele, quanto é queda e não subida
        {"actorAirTime", 0.0},   // segundos fora do chão
        {"actorLand", -1.0},     // segundos desde o pouso; -1: já passou
        {"actorDoing", Text("")},
        {"actorPlay", 0.0},  // quanto aparece o que ele faz, de 0 a 1
        {"actorWas", Text("")},
        {"actorWasTime", 0.0},
        {"actorWasPlay", 0.0},
        {"actorReady", false}},
       "look"},
      // Um pedaço de um corpo caído. A engine cria e apaga; as regras podem empurrá-lo como a qualquer corpo.
      {"limb", {{"limbOf", EntityId{}}, {"limbIndex", 0.0}}, "place"},
      // Leva a ponta de um braço ou de uma perna de reacher a um lugar da cena.
      {"reach",
       {{"reacher", EntityId{}},  // de quem é o braço
        {"limb", Text("")},       // o osso da ponta, como a mão
        {"goal", Vec3{}},         // o lugar, na cena
        {"grip", 1.0}}},          // de 0, a pose, a 1, o lugar
  };
}

// O mar e o que o toca.
std::vector<ComponentSpec> waterComponents() {
  return {
      // Água parada ou de rio: uma caixa cheia, de cima ou de lado. at é o meio da face de cima. O que
      // estiver dentro,
      // como o chão de um lago, dá a forma das margens.
      {"pool",
       {{"poolSize", Vec3{6, 1.5F, 6}},  // largura, fundura e comprimento
        {"poolColor", Vec3{0.05F, 0.3F, 0.33F}},
        {"poolClear", 3.0},     // em quantos metros a cor dela toma conta
        {"poolWaves", 0.04},    // altura das ondas, em metros; 0 = um espelho
        {"poolWaveSize", 1.5},  // comprimento da maior; acima de 8, é água aberta: reflete o que a tela
                                // mostra, com raios só rente a ela, e o vento a enruga
        {"poolWind", Vec3{}},   // para onde elas vão; zero: a água só balança
        {"poolFlow", Vec3{}},   // correnteza, em metros por segundo
        {"poolFoam", 0.12}},    // espuma onde a água é mais rasa que isto
       "place"},
      // Um anel que se abre na água em que at está, como o de uma gota.
      {"waterRing",
       {{"ringFrom", 0.0},        // em que segundo da partida nasce; ele some sozinho da imagem em 5 s
        {"ringHeight", 0.06},     // em metros
        {"ringBy", EntityId{}}},  // quem boia e o fez: este a engine cria e apaga sozinha
       "place"},
      // Uma onda do mar, que quebra ao longo de x e anda para +z. O corte dela está em wave.luau. turn.y gira
      // o
      // mar inteiro em volta da origem da cena, e todas as ondas têm o mesmo; cabem 8, uma atrás da outra.
      {"wave",
       {{"waveAge", 0.0},   // idade da quebra no lugar do objeto: a linha de wave.luau, contada do 0
        {"waveSize", 1.0},  // multiplica o corte inteiro: a mesma onda, menor ou maior
        {"peel", 0.2},      // quanto a idade cai por metro em +x: a quebra corre para lá
        {"peelRagged",
         0.0},  // quanto a idade varia de um trecho a outro: uns fecham de repente, outros demoram
        {"travel",
         0.0},  // metros por segundo que as regras a fazem andar: a espuma e quem boia contam com isto
        {"aging", 0.0},  // e quanto a idade sobe por segundo: o borrifo e quem boia também
        {"deepWater", Vec3{0.004F, 0.09F, 0.2F}},
        {"shallowWater", Vec3{0.03F, 0.5F, 0.5F}},
        {"seabed", 6.0},    // a que profundidade está o fundo, em volta da onda
        {"clarity", 2.5}},  // metros de água até a cor de shallowWater virar a de deepWater
       "place"},
      // Uma ondulação que cruza o mar por baixo das ondas, em outro rumo. Vale na cena inteira; cabem 4.
      {"swell",
       {{"swellHigh", 0.4},    // da cava à crista, em metros
        {"swellLong", 14.0},   // de uma crista a outra; ela anda mais depressa quanto mais comprida
        {"swellTurn", 1.2}}},  // o rumo, em radianos: 0 vai para +z, como as ondas
      // Um ponto do rastro que algo deixou na água. Os do mesmo trail se ligam, do mais novo ao mais velho.
      {"wake",
       {{"trail", 0.0},       // número do rastro
        {"mark", Vec3{}},     // x e skin, o quarto valor de waves.at; o z não conta
        {"breadth", 0.3},     // meia largura, em metros, ao nascer; ela cresce com o tempo
        {"froth", 1.0},       // espuma, de 0 a 1; com 0, o rastro se interrompe
        {"wakeTime", 0.0}}},  // segundos desde que foi deixado; quem conta e apaga são as regras
      // Algo que boia, como uma prancha ou um barco: a água cede sob ele e espuma em volta. Só aparência.
      // O comprimento segue o eixo x do objeto, a largura o z, e o fundo fica em y = -hullDeep.
      {"hull",
       {{"hullLong", 1.8}, {"hullWide", 0.5}, {"hullDeep", 0.06}, {"hullFroth", 0.0}},  // de 0, parado, a 1
       "place"},
  };
}

// As câmeras prontas: a engine escreve eye, toward e lens por elas.
std::vector<ComponentSpec> cameraComponents() {
  using Text = std::string;
  return {
      // Segue filmed. A que filma agora é a de state.filming; as outras esperam.
      {"camera",
       {// side acompanha de um lado fixo; behind fica atrás de quem anda e chega mais perto quando há uma
        // parede no caminho; still não sai do lugar e só vira para olhar.
        {"cameraStyle", Text("side")},
        {"filmed", EntityId{}},         // quem ela segue
        {"filmOffset", Vec3{0, 1, 0}},  // o ponto que ela olha, contado do meio de filmed
        {"filmBack", 12.0},             // a que distância dele, em metros; 0 vê pelos olhos dele
        {"filmYaw", 0.0},               // de que lado: 0 olha para -z. Em radianos
        {"filmPitch", 0.0},             // de que altura: positivo olha para baixo
        {"filmSwing", 0.0},             // behind: a pressa com que volta para trás de quem anda
        {"filmLag", 0.15},              // quanto demora a alcançá-lo, em segundos
        {"filmLead", 0.0},              // quantos segundos olha adiante, no rumo da velocidade
        {"filmRoom", Vec3{}},           // quanto ele anda sem ela se mexer: largura, altura e fundo
        {"filmMin", Vec3{}},            // o ponto olhado não sai daqui; iguais = sem limite
        {"filmMax", Vec3{}},
        {"filmLens", 40.0},  // como em lens
        {"filmSpan", 10.0},  // como em span
        // Daqui para baixo, quem escreve é a engine.
        {"filmFocus", Vec3{}},
        {"filmNear", 0.0},
        {"filmHigh", 0.0},     // a altura em que filmed estava
        {"filmStood", false},  // e se tinha chão
        {"filmStep", 0.0},     // quanto do último degrau falta subir ou descer
        {"filmReady", false}},
       "place"},
      // Fica no objeto state.
      {"filming",
       {{"filming", EntityId{}},  // a câmera que filma; vazio: as regras escrevem eye e toward
        {"filmBlend", 0.6},       // quantos segundos leva a troca de uma para outra; 0 corta
        {"shake", 0.0},           // tremor, de 0 a 1; passa sozinho
        {"shakeSize", 0.4},       // quantos metros ela treme com 1
        {"shakeFade", 0.6},       // em quantos segundos passa
        // Daqui para baixo, quem escreve é a engine.
        {"filmWas", EntityId{}},
        {"blendLeft", 0.0},
        {"blendEye", Vec3{}},
        {"blendToward", Vec3{}},
        {"blendLens", 0.0},
        {"blendSpan", 0.0}}},
  };
}

// O que vale para a cena inteira: fica no objeto state.
std::vector<ComponentSpec> viewComponents() {
  return {
      {"view",
       {{"eye", Vec3{0, 0, 10}},  // onde está a câmera
        {"toward", Vec3{}},       // e o ponto que ela olha
        {"tilt", 0.0},            // quantos graus ela se inclina para a direita, como a cabeça em uma curva
        // Para onde a câmera vai saltar: as cenas perto daqui são carregadas antes do corte, e ele não trava.
        // Zero: não vai saltar.
        {"nextEye", Vec3{}},
        {"lens", 40.0},       // abertura vertical em graus; 0 = sem perspectiva, para 2D
        {"span", 10.0},       // sem perspectiva: altura visível, em metros
        {"exposure", 1.0},    // claridade da imagem inteira
        {"antialias", true},  // falso só em pixel art puro, em que cada degrau é de propósito
        {"pixelRows", 0.0},   // pixel art puro: quantas linhas a tela tem; cada ponto vira um quadrado
        {"focusBlur", 0.0},   // desfoque de lente ao longe, em parte da altura da tela; 0,01 já aparece
        {"focusAt", 0.0},     // distância nítida, em metros; 0 = a do ponto toward
        {"motionBlur", 0.0},  // que parte de um passo o obturador fica aberto: 0,5 é a do cinema; 0 = parado
        // A cena para na última imagem, e só as telas continuam: atrás de um menu desfocado, a placa
        // descansa. Os primeiros quadros ainda são desenhados, para a imagem assentar.
        {"sceneStill", false}}},
      // O acabamento da imagem: cada cena pode ter o seu.
      {"grade",
       {{"bloom", 0.04},      // quanto da luz forte se espalha em volta, de 0 a 1
        {"adaptation", 0.0},  // quanto o olho se acostuma ao claro e ao escuro: 0, nada; 1, por inteiro
        {"contrast", 1.25},   // 1 = como saiu da luz
        {"saturation", 1.3},  // 0 = preto e branco
        {"warmth", 0.0},      // de -1, azulada, a 1, alaranjada
        {"vignette", 0.0},    // quanto os cantos escurecem, de 0 a 1
        {"grain", 0.0},       // grão de filme, de 0 a 1
        {"shadowTint", Vec3{1, 1, 1}},   // multiplica a cor das partes escuras da imagem
        {"lightTint", Vec3{1, 1, 1}}}},  // e a das claras
  };
}

std::vector<ComponentSpec> airComponents() {
  return {
      {"sky",
       {{"sunFrom", Vec3{0.4F, 1, 0.6F}},           // direção de onde vem o sol
        {"sunLight", Vec3{2, 1.9F, 1.7F}},          // cor e força dele; zero: não há
        {"sunDisc", 1.0},                           // quanto do disco dele se vê: 0 = atrás das nuvens
        {"skyLight", Vec3{0.25F, 0.3F, 0.4F}},      // luz que vem de cima
        {"groundLight", Vec3{0.12F, 0.1F, 0.08F}},  // e a que volta do chão
        {"backdrop", Vec3{0.2F, 0.3F, 0.45F}},      // cor do fundo
        {"dome", false},                            // céu aberto: backdrop vira a cor do horizonte
        {"zenith", Vec3{0.05F, 0.2F, 0.55F}},       // e esta, a do alto
        {"clouds", 0.4},                            // de 0, limpo, a 1, coberto
        {"haze", 0.0},  // em quantos metros o ar cobre quase dois terços do que está atrás; 0 = ar limpo
        // PNG do céu em volta, no lugar das nuvens e das cores acima; pede dome. A largura é a volta inteira,
        // com -z no meio, e ela desce do alto até onde a altura der: metade da largura mostra o céu e o chão.
        {"skyPhoto", std::string()},
        {"skyPhotoTurn", 0.0},            // giro em volta de y, em radianos
        {"skyPhotoNext", std::string()},  // outro céu, para passar de um ao outro
        {"skyPhotoNextTurn", 0.0},
        {"skyPhotoMix", 0.0},    // quanto dele aparece, de 0 a 1
        {"skyPhotoPower", 1.0},  // multiplica a luz da foto
        // A luz do céu em volta, de um .hdr (HDRI) que mostra a volta inteira, do alto ao chão: toma o lugar
        // de skyLight no ambiente e nos reflexos, e o de backdrop no ar ao longe. O sol dela é cortado,
        // porque ele é sunLight. O giro e a mistura são os das fotos.
        {"skyAround", std::string()},
        {"skyAroundNext", std::string()},
        {"skyAroundPower", 1.0},      // multiplica essa luz
        {"hazeStart", 0.0},           // até esta distância, em metros, o ar é limpo
        {"hazeDrop", 0.0},            // quanto ele rala por metro de altura; 0,007 é um vale com névoa
        {"hazeMost", 1.0},            // o máximo que ele cobre, de 0 a 1
        {"hazeTint", Vec3{1, 1, 1}},  // multiplica a cor que ele tira de skyAround
        {"hazeGlow", 0.0},            // quanto ele clareia em volta do sol
        // O horizonte: o raio do planeta, em metros; 0 = plano. Só no desenho: o que está longe da câmera
        // baixa, o mar termina em uma linha curva, e a física continua plana. 40000 já se nota a cem metros
        // de altura.
        {"worldRadius", 0.0},
        {"sunRays", 0.0},  // raios de sol entre as coisas, na imagem; de 0 a 1
        // Nuvens com volume, que a câmera atravessa.
        {"cloudThick", 0.0},                 // quanto elas apagam por metro; 0 = não há, 0,03 já é uma nuvem
        {"cloudBase", 250.0},                // de que altura
        {"cloudTop", 400.0},                 // até que altura, em metros
        {"cloudCover", 0.45},                // quanto do céu elas cobrem, de 0 a 1
        {"cloudSize", 1.0},                  // multiplica o tamanho delas
        {"cloudTint", Vec3{1, 1, 1}},        // a cor delas
        {"cloudWind", Vec3{1.4F, 0, 0.4F}},  // em metros por segundo
        {"cloudShadow", 0.0}}},              // quanto elas escurecem o chão ao passar, de 0 a 1
      // A neblina com volume: o sol e as lâmpadas desenham feixes nela, e as coisas fazem sombra.
      {"mist",
       {{"mistSight", 0.0},  // em quantos metros ela cobre quase dois terços do que está atrás; 0 = não há
        {"mistColor", Vec3{1, 1, 1}},
        {"mistTop", 1000.0},               // até que altura ela vai
        {"mistFade", 2.0},                 // e em quantos metros some, até lá
        {"mistForward", 0.5},              // de 0 a 0,9: quanto ela brilha mais para quem olha para o sol
        {"mistPatches", 0.0},              // de 0, lisa, a 1, em tufos
        {"mistPatchSize", 6.0},            // tamanho dos tufos, em metros
        {"mistWind", Vec3{0.3F, 0, 0}}}},  // e a velocidade deles
      // O acabamento que o jogo escreveu, por cima da imagem pronta e por baixo da interface.
      {"screenLook",
       {{"screenShader", std::string()},  // um .slang com screen()
        {"screenDials", Vec3{}},          // números e
        {"screenTint", Vec3{1, 1, 1}}}},  // cor que ele lê
      // Como as coisas tapam a luz umas das outras de perto.
      {"shade",
       {{"occlusion", 1.0},       // quanto os cantos e as frestas escurecem, de 0 a 1
        {"occlusionReach", 0.5},  // até que distância algo os tapa, em metros
        {"contactShadow", 0.12},  // sombra fina no pé das coisas: até onde procurar, em metros
        // De 0 a 1, quanto a luz rebate nas coisas e leva a cor delas adiante, e quanto o céu só ilumina o
        // que o vê. Com 0, skyLight e groundLight chegam a todo lugar, até dentro de uma caverna.
        {"rebound", 1.0}}},
  };
}

}  // namespace

std::vector<ComponentSpec> visualComponents() {
  std::vector<ComponentSpec> all = objectComponents();
  std::ranges::move(figureComponents(), std::back_inserter(all));
  std::ranges::move(waterComponents(), std::back_inserter(all));
  std::ranges::move(cameraComponents(), std::back_inserter(all));
  std::ranges::move(viewComponents(), std::back_inserter(all));
  std::ranges::move(airComponents(), std::back_inserter(all));
  return all;
}

}  // namespace adam
