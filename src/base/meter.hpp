#pragma once
#include <chrono>
#include <string>
#include <string_view>
#include <vector>

namespace adam {

// Quanto o processador leva em cada parte. Só mede: nada na partida pode depender disto.
class Meter {
 public:
  struct Cost {
    std::string name;
    double all = 0, recent = 0;  // em milissegundos: a soma, e a média das últimas vezes
    unsigned times = 0;
    [[nodiscard]] double mean() const { return times == 0 ? 0 : all / times; }
  };

  // Mede de quando nasce até sumir.
  class Lap {
   public:
    Lap(Meter& meter, std::string_view name) : meter_(meter), name_(name) {}
    Lap(const Lap&) = delete;
    Lap& operator=(const Lap&) = delete;
    ~Lap() {
      const std::chrono::duration<double, std::milli> went = std::chrono::steady_clock::now() - from_;
      meter_.add(name_, went.count());
    }

   private:
    Meter& meter_;
    std::string_view name_;  // sempre um texto fixo do código
    std::chrono::steady_clock::time_point from_ = std::chrono::steady_clock::now();
  };

  // Na ordem em que apareceram.
  [[nodiscard]] const std::vector<Cost>& costs() const { return costs_; }

  // O que levou menos que least não entra: serve ao que só interessa quando atrasa.
  template <class Work>
  auto late(const std::string& name, double least, Work work) {
    const auto from = std::chrono::steady_clock::now();
    auto out = work();
    const std::chrono::duration<double, std::milli> went = std::chrono::steady_clock::now() - from;
    if (went.count() >= least) add(name, went.count());
    return out;
  }

 private:
  void add(std::string_view name, double milliseconds);
  std::vector<Cost> costs_;
};

}  // namespace adam
