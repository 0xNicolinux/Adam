#include "jogo/compile.hpp"

#include <expected>
#include <string>
#include <string_view>

#include "base/compiled.hpp"
#include "base/error.hpp"
#include "script/vm.hpp"

namespace adam {

Result<std::string> compileRules(const std::string& file, std::string_view source, std::string_view note) {
  Vm vm(nullptr);
  // O erro de sintaxe viraria código também: carregar mostra qual é.
  if (auto done = vm.load(file, source); !done) return std::unexpected(done.error());
  return joinCompiled(toBytecode(source), note);
}

}  // namespace adam
