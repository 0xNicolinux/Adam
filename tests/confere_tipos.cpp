// Confere um jogo como o editor faria: tipos DEFINIÇÕES ARQUIVO.luau… Escreve cada erro e sai com 1 se houver
// algum.
#include <Luau/Ast.h>
#include <Luau/BuiltinDefinitions.h>
#include <Luau/ConfigResolver.h>
#include <Luau/Error.h>
#include <Luau/FileResolver.h>
#include <Luau/Frontend.h>
#include <Luau/ParseOptions.h>
#include <Luau/Type.h>
#include <Luau/TypeArena.h>
#include <Luau/TypeCheckLimits.h>

#include <cstdio>
#include <fstream>
#include <ios>
#include <iterator>
#include <optional>
#include <string>

namespace {

std::optional<std::string> textOf(const std::string& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) return std::nullopt;
  return std::string(std::istreambuf_iterator<char>(file), {});
}

struct Files final : Luau::FileResolver {
  std::optional<Luau::SourceCode> readSource(const Luau::ModuleName& name) override {
    auto text = textOf(name);
    if (!text) return std::nullopt;
    return Luau::SourceCode{*text, Luau::SourceCode::Module};
  }
  // require("contas") é contas.luau, na mesma pasta.
  std::optional<Luau::ModuleInfo> resolveModule(const Luau::ModuleInfo* from, Luau::AstExpr* wanted,
                                                const Luau::TypeCheckLimits& /*limits*/) override {
    const auto* const text = wanted->as<Luau::AstExprConstantString>();
    if (from == nullptr || text == nullptr) return std::nullopt;
    const std::string folder = from->name.substr(0, from->name.rfind('/') + 1);
    return Luau::ModuleInfo{folder + std::string(text->value.data, text->value.size) + ".luau"};
  }
};

int check(Luau::SolverMode solver, const std::string& types, int count, char** args) {
  Files files;
  Luau::NullConfigResolver config;
  config.defaultConfig.mode =
      Luau::Mode::Nonstrict;  // como no editor, a não ser que o arquivo diga --!strict
  Luau::Frontend frontend(solver, &files, &config);
  Luau::registerBuiltinGlobals(frontend, frontend.globals);
  const auto loaded =
      frontend.loadDefinitionFile(frontend.globals, frontend.globals.globalScope, types, "adam", false);
  int wrong = loaded.success ? 0 : 1;
  for (const auto& error : loaded.parseResult.errors)
    std::printf("definições:%u: %s\n", error.getLocation().begin.line + 1, error.getMessage().c_str());
  Luau::freeze(frontend.globals.globalTypes);
  for (int i = 2; i < count; ++i) {
    for (const auto& error : frontend.check(args[i]).errors) {
      ++wrong;
      std::printf("%s:%u: %s\n", args[i], error.location.begin.line + 1, Luau::toString(error).c_str());
    }
  }
  return wrong;
}

}  // namespace

int main(int count, char** args) {
  const std::string types = textOf(args[1]).value_or("?");
  // O editor pode usar qualquer um dos dois verificadores do Luau.
  const int wrong =
      check(Luau::SolverMode::Old, types, count, args) + check(Luau::SolverMode::New, types, count, args);
  return wrong > 0 ? 1 : 0;
}
