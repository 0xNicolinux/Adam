#pragma once
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace adam {

// Threads que fazem tarefas fora do quadro: antes as urgentes, e cada grupo na ordem em que chega. O jogo não
// pode depender de quando uma delas termina.
class Workers {
 public:
  explicit Workers(unsigned count);
  Workers(const Workers&) = delete;
  Workers& operator=(const Workers&) = delete;
  ~Workers();

  void add(std::function<void()> task, bool urgent = true);
  // Desiste do que ainda não começou e espera o que começou.
  void rest();

 private:
  void work();

  std::mutex mutex_;
  std::condition_variable news_;  // chegou uma tarefa, ou acabou uma
  std::deque<std::function<void()>> tasks_, later_;
  std::size_t busy_ = 0;
  bool closing_ = false;
  std::vector<std::thread> threads_;
};

}  // namespace adam
