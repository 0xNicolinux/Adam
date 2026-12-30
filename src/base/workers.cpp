#include "base/workers.hpp"

#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <utility>

namespace adam {

Workers::Workers(unsigned count) {
  threads_.reserve(count);
  for (unsigned i = 0; i < count; ++i) threads_.emplace_back([this] { work(); });
}

Workers::~Workers() {
  {
    const std::scoped_lock lock(mutex_);
    tasks_.clear();
    later_.clear();
    closing_ = true;
  }
  news_.notify_all();
  for (std::thread& thread : threads_) thread.join();
}

void Workers::add(std::function<void()> task, bool urgent) {
  {
    const std::scoped_lock lock(mutex_);
    (urgent ? tasks_ : later_).push_back(std::move(task));
  }
  news_.notify_all();
}

void Workers::rest() {
  std::unique_lock lock(mutex_);
  // Uma tarefa em andamento pode pedir outras.
  news_.wait(lock, [&] {
    tasks_.clear();
    later_.clear();
    return busy_ == 0;
  });
}

void Workers::work() {
  std::unique_lock lock(mutex_);
  while (true) {
    news_.wait(lock, [&] { return closing_ || !tasks_.empty() || !later_.empty(); });
    if (closing_) return;
    std::deque<std::function<void()>>& from = tasks_.empty() ? later_ : tasks_;
    const std::function<void()> task = std::move(from.front());
    from.pop_front();
    ++busy_;
    lock.unlock();
    try {
      task();
    } catch (...) {  // NOLINT(bugprone-empty-catch)
      // O que se faz aqui é só adiantado: quem precisar tenta de novo, e lá o erro aparece com o lugar certo.
    }
    lock.lock();
    --busy_;
    news_.notify_all();
  }
}

}  // namespace adam
