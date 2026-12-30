// Abre um jogo na janela sem tela e joga com um controle e um mouse de mentira. Cada argumento depois de "--"
// é um botão do controle; "@x,y" é um clique ali; "key:F1", uma tecla; "text:Bia", o que ela escreve;
// "wheel:1", a roda; e "+500" espera meio segundo. O resto é da adam.
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_joystick.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <string>
#include <string_view>
#include <vector>

#include "app/options.hpp"
#include "app/play.hpp"

namespace {

constexpr std::uint64_t half = 70;  // milissegundos apertado, e outros tantos solto

// Sem placa de vídeo os quadros demoram, e a partida anda mais devagar que o relógio.
std::uint64_t patience() {
  static const std::uint64_t times = SDL_getenv("ADAM_SEM_PLACA") != nullptr ? 8 : 1;
  return times;
}

struct Player {
  std::vector<std::string> moves;
  SDL_Joystick* pad = nullptr;
  std::size_t at = 0;
  std::uint64_t next = 0;
  int waits = 30;  // leituras em que o jogo ainda está abrindo
  bool down = false, late = false;
};

void click(const std::string& place) {
  const float x = std::stof(place.substr(1));
  const float y = std::stof(place.substr(place.find(',') + 1));
  SDL_Event event{};
  event.type = SDL_EVENT_MOUSE_MOTION;
  event.motion.x = x;
  event.motion.y = y;
  SDL_PushEvent(&event);
  event = {};
  event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
  event.button.button = SDL_BUTTON_LEFT;
  event.button.x = x;
  event.button.y = y;
  SDL_PushEvent(&event);
}

// Um evento de teclado ou de roda, se o movimento for um.
bool send(const std::string& move) {
  static std::string text;  // o SDL só guarda o endereço
  SDL_Event event{};
  if (move.starts_with("key:")) {
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.scancode = SDL_GetScancodeFromName(move.substr(4).c_str());
  } else if (move.starts_with("text:")) {
    text = move.substr(5);
    event.type = SDL_EVENT_TEXT_INPUT;
    event.text.text = text.c_str();
  } else if (move.starts_with("wheel:")) {
    event.type = SDL_EVENT_MOUSE_WHEEL;
    event.wheel.y = std::stof(move.substr(6));
  } else {
    return false;
  }
  SDL_PushEvent(&event);
  return true;
}

// O SDL chama isto sempre que lê os controles.
void SDLCALL play(void* data) {
  Player& player = *static_cast<Player*>(data);
  if (player.pad == nullptr || --player.waits > 0 || SDL_GetTicks() < player.next) return;
  player.waits = 0;
  if (player.at == player.moves.size()) {
    // As regras já deviam ter fechado o jogo.
    if (SDL_GetTicks() < player.next + (2000 * patience()) || player.late) return;
    player.late = true;
    SDL_Event quit{};
    quit.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&quit);
    return;
  }
  const std::string& move = player.moves[player.at];
  player.next = SDL_GetTicks() + half;
  if (move[0] == '+') {
    player.next += std::stoul(move.substr(1)) * patience();
    ++player.at;
    return;
  }
  if (send(move)) {
    ++player.at;
    return;
  }
  player.down = !player.down;
  if (move[0] != '@') {
    SDL_SetJoystickVirtualButton(player.pad, SDL_GetGamepadButtonFromString(move.c_str()), player.down);
  } else if (player.down) {
    click(move);
  }
  if (!player.down) ++player.at;
}

int run(const std::vector<std::string_view>& args) {
  const auto cut = std::ranges::find(args, "--");
  const auto options = adam::parseOptions({args.begin(), cut});
  if (!options || cut == args.end()) return 2;
  Player player{.moves = {cut + 1, args.end()}};
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) return 2;
  SDL_VirtualJoystickDesc about;
  SDL_INIT_INTERFACE(&about);
  about.type = SDL_JOYSTICK_TYPE_GAMEPAD;
  about.naxes = SDL_GAMEPAD_AXIS_COUNT;
  about.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
  about.userdata = &player;
  about.Update = play;
  player.pad = SDL_OpenJoystick(SDL_AttachVirtualJoystick(&about));
  const auto done = adam::runWindow(*options);
  // O último toque pode fechar o jogo antes de ser solto.
  if (done) return player.at + 1 >= player.moves.size() && !player.late ? 0 : 3;
  std::fprintf(stderr, "erro: %s\n", done.error().text().c_str());
  return 1;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    return run({argv + 1, argv + argc});
  } catch (const std::exception& e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 2;
  }
}
