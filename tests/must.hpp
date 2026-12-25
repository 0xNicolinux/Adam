#pragma once
#include <cstdlib>
#include <optional>
#include <utility>

// O valor que o teste sabe que existe; se não existir, o teste cai aqui.
template <class T>
T must(std::optional<T> value) {
  if (!value) std::abort();
  return *std::move(value);
}
