#pragma once
#include <iosfwd>
#include <json/json.h>
#include <string>

// JSON é o estado da cena, o save e o protocolo do agente.
namespace adam {
using J = Json::Value;
void check(bool ok, std::string message);
J parse(std::istream &in);
// Lê um arquivo JSON; a falha cita o caminho, a linha e a coluna.
J parseFile(const std::string &path);
std::string dump(const J &value);
} // namespace adam
