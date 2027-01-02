#include "estado/services.hpp"

#include <algorithm>
#include <iterator>
#include <string>
#include <vector>

#include "estado/schema.hpp"

namespace adam {

namespace {

std::vector<ComponentSpec> settingComponents() {
  using Text = std::string;
  return {
      // As opções de quem joga. Ficam guardadas entre uma partida e outra, com o componente kept do jogo.
      {"options",
       {{"language", Text("")},  // como "pt"; vazio: o do sistema
        {"volume", 1.0},         // o geral, de 0 a 1; os outros multiplicam
        {"musicVolume", 1.0},
        {"effectsVolume", 1.0},
        {"voiceVolume", 1.0},
        {"evenSound", false},  // aproxima os sons baixos dos altos, para jogar de noite
        {"textSize", 1.0},     // tamanho da letra da interface
        {"captions", false},   // legendas
        {"fullscreen", false},
        {"vibration", 1.0},  // quanto do tremor pedido chega ao controle
        // A predefinição gráfica: auto, minimum, low, medium, high ou ultra. auto começa em high e desce até
        // a placa dar conta.
        {"graphics", Text("auto")},
        // O que a pessoa mudou à mão, por cima da predefinição. -1: o que ela diz.
        {"graphicsScale", -1.0},        // lado da imagem calculada, de 0.5 a 1
        {"graphicsShadows", -1.0},      // de 0 a 3
        {"graphicsClouds", -1.0},       // de 0 a 3
        {"graphicsReflections", -1.0},  // 0 = do que está na tela, 1 = com os raios da placa
        {"graphicsLight", -1.0},        // 0 = só a direta, 1 = sombra nos cantos, 2 = também a rebatida
        {"graphicsMotion", -1.0},       // desfoque de movimento, 0 ou 1
        {"graphicsBloom", -1.0},        // 0 ou 1
        {"graphicsGrain", -1.0},        // 0 ou 1
        {"graphicsShafts", -1.0},       // raios de sol no ar, 0 ou 1
        {"verticalSync", true},         // espera a tela: sem ela, a imagem pode rasgar
        {"frameLimit", 0.0},            // quadros por segundo; 0 = sem limite. auto mira nele, ou em 60
        {"frameMeter", false}}},        // mostra os quadros por segundo no canto
      {"system",
       {{"rumble", 0.0},          // tremor do controle, de 0 a 1, enquanto estiver assim
        {"rumbleFine", -1.0},     // o motor fino, de zumbido; -1: igual a rumble, que então é só o pesado
        {"rumbleTriggers", 0.0},  // o dos gatilhos, nos controles que o têm
        {"rebind", Text("")},     // ação que espera um botão novo; quando ele vem, input.rebound é true
        // O ponteiro some e fica preso na janela, para olhar em volta com mouse:x e mouse:y. Uma tela com
        // grabs o solta enquanto estiver aberta.
        {"mouseHeld", false},
        {"quit", false},  // fecha o jogo
        {"hitPause",
         0.0},  // pausa de impacto: o mundo para por tantos segundos, até 2, e a câmera ainda treme
        // Daqui para baixo, quem escreve é a engine.
        {"hitPauseTaps", Text("")}}},  // o que foi apertado na pausa, para as regras verem depois dela
  };
}

}  // namespace

std::vector<ComponentSpec> serviceComponents() {
  using Text = std::string;
  std::vector<ComponentSpec> all{
      // Um som que dura enquanto o objeto existir: música, ambiente, motor. Para um som solto, use play().
      // Com place e earshot, ele vem de onde o objeto está.
      {"sound",
       {{"audio", Text("")},           // arquivo .wav, .flac ou .mp3 da pasta do jogo
        {"channel", Text("effects")},  // effects, music ou voice: cada um tem seu volume em options
        {"loudness", 1.0},             // de 0 a 1
        {"pitch", 1.0},                // 2 é uma oitava acima, e o dobro da velocidade
        {"repeats", true},             // volta ao começo quando acaba
        {"fade", 0.1},                 // segundos para entrar, sair e mudar de volume
        {"muffle", 0.0},               // de 0 a 1: perde o agudo, como atrás de uma parede
        {"echo", 0.0},                 // quanto dele vai para o eco de hearing
        {"earshot", 0.0},              // até onde se ouve, em metros; 0 = igual em todo lugar
        {"bar", 0.0}}},  // música: entra e sai só na divisa do compasso, deste tanto de segundos
      // Um documento da interface na tela enquanto o objeto existir.
      {"panel",
       {{"document", Text("")},  // arquivo .rml da pasta do jogo
        {"layer", 0.0},          // os maiores ficam na frente
        {"grabs", false}}},      // recebe setas, confirmar e ponteiro, que deixam de chegar às regras
      // Uma legenda: uma fala, ou um som que importa, como "[porta range]". Aparece se a opção captions
      // estiver ligada, e some sozinha.
      {"caption",
       {{"says", Text("")},    // o texto, ou a chave dele em texts/
        {"saidBy", Text("")},  // quem fala, se for alguém
        {"saysLeft", 3.0}}},   // quantos segundos faltam
      // Uma foto da cena, sem as telas, tirada quando o objeto nasce e guardada enquanto ele existir. Uma
      // tela a mostra com <img src="still:nome"/>. Ela não vai para o estado: quem continua uma partida
      // guardada tira outra, do que estiver à vista.
      {"still",
       {{"still", Text("")},  // o nome dela
        // Também vai para a pasta de quem joga, no lugar da que tinha esse nome. <img src="kept:nome"/> a
        // mostra a partir daí, sem o objeto, também na próxima vez que o jogo abrir.
        {"stillKept", false}}},
      // O que after() e every() criam. Destruí-lo cancela; se o objeto de timerOn sumir, ele some junto.
      {"timer",
       {{"timerCalls", Text("")},   // o nome da função, na tabela calls das regras
        {"timerLeft", 0.0},         // quantos segundos faltam
        {"timerEvery", 0.0},        // de quantos em quantos se repete; 0 = uma vez só
        {"timerOn", EntityId{}}}},  // o objeto que ela recebe

      // Daqui para baixo, tudo fica no objeto state.
      {"hearing",
       {{"roomEcho", 0.0},      // eco do lugar em que se está, de 0 a 1
        {"roomLength", 1.2},    // quantos segundos ele leva para sumir
        {"roomMuffle", 0.0}}},  // abafa tudo menos a música, como debaixo da água
  };
  std::ranges::move(settingComponents(), std::back_inserter(all));
  return all;
}

}  // namespace adam
