#pragma once
#include <optional>
#include <string>
#include <vector>

union SDL_Event;

namespace adam {

// Teclado, mouse e controles. Uma tecla tem o nome do SDL, como "Space", e o lugar dela no teclado americano.
// Um botão do controle é "pad:a" ou "pad:dpleft"; um eixo, "pad:leftx", e a metade dele, "pad:leftx-". Os
// nomes também são os do SDL. Do mouse há "mouse:left", "mouse:middle" e "mouse:right"; cada
// volta da roda é um toque em "mouse:wheelup" ou "mouse:wheeldown"; e "mouse:x" e "mouse:y" são eixos, quanto
// ele andou desde o último passo: 1 são 25 pontos da tela.
// Só existe um de cada, como no SDL: todos os controles ligados valem como um.
class Buttons {
 public:
  [[nodiscard]] static bool known(const std::string& name);
  // De 0 a 1, ou de -1 a 1 em um eixo inteiro. Um toque rápido conta até forgetTaps().
  [[nodiscard]] static float value(const std::string& name);
  static void forgetTaps();
  // Apertado de fato, mesmo que calado.
  [[nodiscard]] static bool held(const std::string& name);
  // Quanto a roda girou desde forgetTaps() ou forgetWheel(). Para cima é positivo.
  [[nodiscard]] static float wheel();
  static void forgetWheel();

  // O que se digitou desde a última vez: um texto, ou uma tecla de edição, como "Backspace" ou "Left".
  struct Stroke {
    std::string text, key;
  };
  [[nodiscard]] static std::vector<Stroke> takeStrokes();

  // Vale 0 até ser solto: quem já usou o toque não o deixa chegar a mais ninguém.
  static void mute(const std::string& name);
  // Como a pessoa o conhece: a letra do teclado dela, ou o que está escrito no controle ligado.
  [[nodiscard]] static std::string label(const std::string& name);
  // O último apertado desde forgetTaps().
  [[nodiscard]] static std::optional<std::string> pressed();
  // Um controle foi o último aparelho usado.
  [[nodiscard]] static bool padInHand();

  // Lugar na janela, em pontos dela. Vazio se o mouse está fora ou não foi o último a ser usado.
  struct Pointer {
    float x = 0, y = 0;
  };
  [[nodiscard]] static std::optional<Pointer> pointer();
  // Enquanto se escreve, as teclas viram texto e não chegam ao jogo, a não ser as que não escrevem: Enter,
  // Esc, setas para cima e para baixo e as de função.
  static void write(bool wanted);
  // O tremor, de 0 a 1. heavy é o motor pesado, de batidas; fine, o leve, de zumbido; e triggers, o dos
  // gatilhos, que poucos controles têm.
  struct Rumble {
    float heavy = 0, fine = 0, triggers = 0;
    bool operator==(const Rumble&) const = default;
  };
  // Para sozinho se ninguém o repetir.
  static void rumble(const Rumble& wanted);

 private:
  friend class Window;
  static void handle(const SDL_Event& event);
  static void settle();
  static void close();
};

}  // namespace adam
