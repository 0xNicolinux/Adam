#include "app/types.hpp"

#include <algorithm>
#include <filesystem>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>

#include "app/files.hpp"
#include "app/folder.hpp"
#include "estado/schema.hpp"
#include "jogo/controls.hpp"
#include "jogo/game.hpp"

namespace adam {
namespace {

constexpr std::string_view head =
    R"(-- Escrito pela Adam a cada partida; não edite aqui. Os campos estão explicados em docs/campos.md.

)";

constexpr std::string_view functions = R"(
declare state: Entity
declare entity: Entity
declare function spawn(first: Component, ...: Component | Fields): Entity
declare function each(first: Component, ...: Component): { Entity }
declare function frame(): number
declare function random(low: number?, high: number?): number
declare function hits(): { { first: Entity, second: Entity, at: vector, impact: number } }
declare function after(seconds: number, call: string, about: Entity?): Entity
declare function every(seconds: number, call: string, about: Entity?): Entity
declare function play(sound: string, how: {
	loudness: number?, pitch: number?, muffle: number?, echo: number?, earshot: number?, channel: string?, at: vector?,
}?): ()

export type Finding = { entity: Entity, at: vector, normal: vector, distance: number }
export type Search = { radius: number?, skip: Entity?, group: string?, ghosts: boolean? }

declare physics: {
	cast: (from: vector, to: vector, how: Search?) -> Finding?,
	castAll: (from: vector, to: vector, how: Search?) -> { Finding },
	touching: (at: vector, how: {
		radius: number?, size: vector?, turn: vector?, skip: Entity?, group: string?, ghosts: boolean?,
	}) -> { Entity },
	way: (from: vector, to: vector, how: {
		radius: number?, height: number?, stepUp: number?, maxSlope: number?, jump: number?, drop: number?, pace: number?,
		flat: boolean?, floats: boolean?, ignores: string?,
	}?) -> ({ vector }, boolean),
}

declare scenes: {
	open: (file: string, how: { at: vector?, turn: vector? }?) -> Entity,
	find: (called: string, scene: Entity?) -> Entity, -- nil se não houver
	marks: (file: string, letter: string) -> { vector },
}

declare carve: {
	set: (map: Entity, at: vector, letter: string) -> (),
	get: (map: Entity, at: vector) -> string,
	dig: (ground: Entity, at: vector, radius: number, depth: number) -> (),
	bore: (ground: Entity, from: vector, to: vector, radius: number) -> (),
}

declare waves: {
	at: (wave: Entity, u: number, x: number) -> (vector, vector, number, number),
	near: (wave: Entity, point: vector, u: number?) -> (number, number),
	over: (wave: Entity, point: vector) -> number?,
	depth: (point: vector) -> (number?, vector, vector),
}
)";

// As palavras da língua não servem de nome de campo em uma definição.
bool isReserved(std::string_view name) {
  constexpr std::string_view words[] = {"and", "break",    "do",     "else", "elseif", "end",   "false",
                                        "for", "function", "if",     "in",   "local",  "nil",   "not",
                                        "or",  "repeat",   "return", "then", "true",   "until", "while"};
  return std::ranges::contains(words, name);
}

std::string typeOf(FieldType type) {
  return type == FieldType::entity ? "Entity" : std::string(typeName(type));
}

}  // namespace

std::string describeTypes(const Schema& schema, const Controls& controls) {
  std::string out(head);
  out += "export type Component =";
  for (const std::string& name : schema.components()) out += std::format("\n\t| \"{}\"", name);
  // Um objeto pode ter qualquer componente: ler o campo de um que ele não tem é erro só na partida.
  out += "\n\ndeclare extern type Entity with\n";
  for (const Field& field : schema.fields()) {
    if (!isReserved(field.name)) out += std::format("\t{}: {}\n", field.name, typeOf(field.type()));
  }
  out +=
      "\tfunction has(self, component: Component): boolean\n"
      "\tfunction add(self, component: Component): ()\n"
      "\tfunction remove(self, component: Component): ()\n"
      "\tfunction destroy(self): ()\n"
      "\tfunction alive(self): boolean\n"
      "end\n\n-- O que spawn aceita depois dos componentes.\nexport type Fields = {\n";
  for (const Field& field : schema.fields()) {
    if (!isReserved(field.name)) out += std::format("\t{}: {}?,\n", field.name, typeOf(field.type()));
  }
  out +=
      "}\n\n-- O que step recebe: function(input: Input). Além das ações, o que uma tela pede com send.\n"
      "export type Input = {\n";
  for (const auto& [action, control] : controls) {
    if (!isReserved(action))
      out += std::format("\t{}: {}?,\n", action, control.number ? "number" : "boolean");
  }
  out += "\t[string]: any,\n}\n";
  out += functions;
  return out;
}

void putTypes(const Folder& folder, Game& game) {
  const std::string name = "types.d.lua";
  const std::filesystem::path path = folder.path() / ".adam" / name;
  const std::string text = describeTypes(game.world().schema(), game.controls());
  if (const auto old = readFile(path, name); old && *old == text) return;
  std::error_code code;
  std::filesystem::create_directories(path.parent_path(), code);
  // O jogo abre do mesmo jeito em uma pasta que não deixa gravar: só o editor fica sem os tipos.
  std::ignore = writeFile(path, name, std::as_bytes(std::span(text)));
}

}  // namespace adam
