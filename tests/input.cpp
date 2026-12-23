#include "input/input.hpp"
int main() {
  adam::Input input;
  SDL_Event e{};
  e.type = SDL_EVENT_KEY_DOWN;
  for (auto key : {SDL_SCANCODE_A, SDL_SCANCODE_RIGHT, SDL_SCANCODE_J}) {
    e.key.scancode = key;
    input.event(e);
  }
  auto s = input.consume(adam::J(Json::objectValue));
  return !(s["left"].asBool() && s["right"].asBool() && s["p1left"].asBool() &&
           s["p2right"].asBool() && s["p2action"].asBool() &&
           !s.isMember("p1right") &&
           !input.consume(adam::J(Json::objectValue)).isMember("p2action"));
}
