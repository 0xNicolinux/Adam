#pragma once
#include <condition_variable>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

#include "base/error.hpp"

namespace adam {

// Coisas demoradas, feitas uma vez por nome. Várias threads podem pedir a mesma: uma faz, as outras esperam.
// make devolve um Result<Value>; um erro não fica guardado.
template <class Key, class Value>
class Stock {
 public:
  // Fica com uma cópia no estoque.
  template <class Make>
  Result<Value> get(const Key& key, Make make) {
    std::unique_lock lock(mutex_);
    if (waitFor(lock, key) == State::ready) return Value(*items_.at(key).value);
    return fill(lock, key, make);
  }

  // Adianta o que alguém vai pedir. Não faz nada se já foi pedida, mesmo que já tenha saído do estoque.
  template <class Make>
  void prepare(const Key& key, Make make) {
    std::unique_lock lock(mutex_);
    if (!items_.contains(key)) (void)fill(lock, key, make);
  }

  // Tira do estoque: quem pede passa a ser o dono.
  template <class Make>
  Result<Value> take(const Key& key, Make make) {
    std::unique_lock lock(mutex_);
    Result<Value> out = waitFor(lock, key) == State::ready ? Result<Value>(*std::move(items_.at(key).value))
                                                           : fill(lock, key, make);
    if (out) items_[key] = {.state = State::gone, .value = nullptr};
    return out;
  }

  // As que estão prontas à espera de alguém.
  [[nodiscard]] std::vector<Key> ready() const {
    const std::scoped_lock lock(mutex_);
    std::vector<Key> out;
    for (const auto& [key, item] : items_) {
      if (item.state == State::ready) out.push_back(key);
    }
    return out;
  }

  // Troca o que está guardado, ou guarda pela primeira vez. Só com as outras threads paradas.
  void put(const Key& key, Value value) {
    const std::scoped_lock lock(mutex_);
    items_[key] = {.state = State::ready, .value = std::make_unique<Value>(std::move(value))};
  }

  // O que foi tirado do estoque pode ser pedido de novo.
  template <class Test>
  void again(Test test) {
    const std::scoped_lock lock(mutex_);
    std::erase_if(items_,
                  [&](const auto& item) { return item.second.state == State::gone && test(item.first); });
  }

  // Só com as outras threads paradas.
  template <class Test>
  void forget(Test test) {
    const std::scoped_lock lock(mutex_);
    std::erase_if(items_, [&](const auto& item) { return test(item.first); });
  }

 private:
  enum class State : std::uint8_t { making, ready, gone };
  struct Item {
    State state = State::making;
    std::unique_ptr<Value> value;  // só em ready
  };

  // O estado de um nome depois que ninguém mais o está fazendo. gone também quer dizer que ele nunca existiu.
  State waitFor(std::unique_lock<std::mutex>& lock, const Key& key) {
    while (true) {
      const auto known = items_.find(key);
      if (known == items_.end()) return State::gone;
      if (known->second.state != State::making) return known->second.state;
      made_.wait(lock);
    }
  }

  template <class Make>
  Result<Value> fill(std::unique_lock<std::mutex>& lock, const Key& key, Make& make) {
    items_[key] = {};
    lock.unlock();
    Result<Value> value;
    try {
      value = make();
    } catch (...) {
      // Sem isto, quem espera por este nome esperaria para sempre.
      lock.lock();
      items_.erase(key);
      made_.notify_all();
      throw;
    }
    lock.lock();
    if (value) {
      items_[key] = {.state = State::ready, .value = std::make_unique<Value>(*value)};
    } else {
      items_.erase(key);
    }
    made_.notify_all();
    return value;
  }

  mutable std::mutex mutex_;
  std::condition_variable made_;
  std::map<Key, Item> items_;
};

}  // namespace adam
