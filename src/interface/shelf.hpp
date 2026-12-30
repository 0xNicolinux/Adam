#pragma once
#include <cstdint>
#include <map>
#include <utility>

namespace adam {

// Guarda coisas do RmlUi e dá a cada uma um número, que é como ele as chama. O zero é nenhuma.
template <class T>
class Shelf {
 public:
  std::uintptr_t add(T thing) {
    things_.emplace(++last_, std::move(thing));
    return last_;
  }
  T& at(std::uintptr_t number) { return things_.at(number); }
  void erase(std::uintptr_t number) { things_.erase(number); }

 private:
  std::map<std::uintptr_t, T> things_;
  std::uintptr_t last_ = 0;
};

}  // namespace adam
