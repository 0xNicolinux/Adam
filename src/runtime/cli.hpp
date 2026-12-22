#pragma once
#include "core/json.hpp"

namespace adam {
// Percorre argv uma opção por vez.
class Args {
  int argc, k = 0;
  char **argv;

public:
  Args(int argc, char **argv) : argc(argc), argv(argv) {}
  bool next(std::string &arg) {
    if (++k >= argc)
      return false;
    arg = argv[k];
    return true;
  }
  bool hasValue() const { return k + 1 < argc; }
  std::string value() {
    check(++k < argc, "missing argument");
    return argv[k];
  }
};
} // namespace adam
