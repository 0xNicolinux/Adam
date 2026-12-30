#include "base/stock.hpp"

#include <doctest.h>

#include <atomic>
#include <chrono>
#include <expected>
#include <stdexcept>
#include <string>
#include <thread>

#include "base/error.hpp"
#include "base/workers.hpp"

namespace {

using adam::Result;
using adam::Stock;

}  // namespace

TEST_CASE("várias threads pedem a mesma coisa e só uma a faz") {
  Stock<int, int> stock;
  std::atomic<int> made = 0;
  std::atomic<int> wrong = 0;
  {
    adam::Workers workers(8);
    for (int i = 0; i < 800; ++i) {
      workers.add([&, key = i % 10] {
        const auto value = stock.get(key, [&]() -> Result<int> {
          ++made;
          std::this_thread::yield();
          return key * 2;
        });
        if (!value || *value != key * 2) ++wrong;
      });
    }
    while (made < 10) std::this_thread::yield();
    workers.rest();
  }
  CHECK(made == 10);
  CHECK(wrong == 0);
  CHECK(stock.ready().size() == 10);
}

TEST_CASE("o que saiu do estoque só é feito de novo por quem precisa dele") {
  Stock<std::string, int> stock;
  int made = 0;
  const auto make = [&]() -> Result<int> { return ++made; };
  stock.prepare("a", make);
  stock.prepare("a", make);
  CHECK(made == 1);
  CHECK(stock.take("a", make) == 1);
  CHECK(stock.ready().empty());
  stock.prepare("a", make);  // já foi entregue
  CHECK(made == 1);
  CHECK(stock.take("a", make) == 2);
  stock.forget([](const std::string& key) { return key == "a"; });
  stock.prepare("a", make);
  CHECK(made == 3);
  // Um erro não fica guardado.
  const auto failed = stock.get("b", []() -> Result<int> { return std::unexpected(adam::Error{"não deu"}); });
  CHECK(!failed);
  CHECK(stock.get("b", make) == 4);
}

TEST_CASE("uma exceção no meio não prende quem espera nem derruba o jogo") {
  Stock<std::string, int> stock;
  std::atomic<bool> making = false;
  std::atomic<int> got = 0;
  adam::Workers workers(2);
  workers.add([&] {
    got = stock
              .get("a",
                   [&]() -> Result<int> {
                     making = true;
                     std::this_thread::sleep_for(std::chrono::milliseconds(20));
                     throw std::runtime_error("acabou a memória");
                   })
              .value_or(-1);
  });
  while (!making) std::this_thread::yield();
  workers.add([&] { got = stock.get("a", []() -> Result<int> { return 7; }).value_or(-1); });
  while (got == 0) std::this_thread::yield();
  CHECK(got == 7);
}
