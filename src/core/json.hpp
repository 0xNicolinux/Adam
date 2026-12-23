#pragma once
#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>

// JSON é o estado do jogo, o save e o protocolo do agente.
namespace adam {
using J = nlohmann::json;
namespace fs = std::filesystem;

[[noreturn]] void fail(const std::string &message);
inline void check(bool ok, const std::string &message) {
  if (!ok)
    fail(message);
}
// Os textos da engine são UTF-8 em qualquer sistema, inclusive nos caminhos.
fs::path pathOf(const std::string &utf8);
std::string textOf(const fs::path &path);

J parse(const std::string &text, const std::string &where);
std::string readFile(const fs::path &path);
J readJson(const fs::path &path);
std::string dump(const J &value);
// Grava num arquivo temporário e troca, para nunca deixar um save pela metade.
void writeFile(const fs::path &path, const std::string &text);
// Campo por caminho: "entities.hero.x" ou "fila.1.nome". Em listas vale o id ou a
// posição, começando em 1 como no Lua. Devolve nullptr se não existir.
const J *lookup(const J &state, const std::string &path);

// Para telas acima de 60 Hz: o estado `now` com os campos de `paths` a caminho, entre
// `before` (t = 0) e `now` (t = 1). "entities.*.x" vale para todas as entidades, casadas
// pelo id. Um salto maior que `jump` é teletransporte e não passa pelo meio.
J between(const J &before, const J &now, double t, const std::vector<std::string> &paths,
          double jump);
} // namespace adam
