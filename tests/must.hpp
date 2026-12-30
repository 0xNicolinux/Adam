#pragma once
#include <cstdlib>
#include <utility>

// O valor que o teste sabe que existe, de um std::optional ou de um Result; se faltar, o teste cai aqui.
template <class Box>
typename Box::value_type must(Box box) {
  if (!box) std::abort();
  return *std::move(box);
}
