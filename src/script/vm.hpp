#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "base/error.hpp"

struct lua_State;

namespace adam {

// Uma máquina Luau fechada: sem arquivos, relógio, rede ou sorteio próprio, e com limite de
// memória e de trabalho. Não pode ser movida: a VM guarda o endereço dela.
class Vm {
 public:
  static constexpr std::size_t maxMemory = std::size_t{512} * 1024 * 1024;
  // Voltas de laço e chamadas em uma só execução. Conta, em vez de medir tempo, para o limite
  // cair sempre no mesmo lugar.
  static constexpr std::uint64_t maxWork = 50'000'000;

  explicit Vm(void* owner);
  ~Vm();
  Vm(const Vm&) = delete;
  Vm& operator=(const Vm&) = delete;

  [[nodiscard]] lua_State* state() const { return state_; }
  // Fecha o ambiente, compila e executa o arquivo. O que ele devolver fica no topo da pilha.
  // Só uma vez por máquina, depois de pôr no ambiente o que o script vai usar.
  Result<void> run(const std::string& file, std::string_view source, int results);
  // Chama a função que está na pilha, abaixo dos argumentos.
  Result<void> call(int arguments, int results);

  // O dono passado ao criar a VM, a partir de uma função chamada pelo script.
  static void* owner(lua_State* state);

 private:
  static void* allocate(void* self, void* block, std::size_t oldSize, std::size_t newSize);
  static void interrupt(lua_State* state, int collecting);
  void watchGlobals();

  void* owner_;
  std::size_t memory_ = 0;
  std::uint64_t work_ = 0;
  lua_State* state_;  // por último: criá-la já usa os de cima
};

}  // namespace adam
