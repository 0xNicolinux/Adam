#include "app/create.hpp"

#include <cstdio>
#include <expected>
#include <filesystem>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

#include "app/files.hpp"
#include "app/folder.hpp"
#include "app/options.hpp"
#include "app/session.hpp"
#include "app/types.hpp"
#include "base/error.hpp"
#include "jogo/player.hpp"

namespace adam {
namespace {

struct Starter {
  std::string_view name, text;
};

constexpr Starter starters[] = {
    {"components.luau",
     R"(-- Tudo o que muda durante a partida mora aqui: é o que a foto guarda. Um valor é o inicial; entity aponta um objeto.
return {
	state = { ball = entity },
	rolls = { rollSpeed = 4.0 },
}
)"},
    {"controls.luau", R"(--!strict
-- O nome de cada ação e os botões dela. steer e push vão de -1 a 1.
return {
	steer = { minus = { "Left", "A" }, plus = { "Right", "D" }, axis = { "pad:leftx" } },
	push = { minus = { "Up", "W" }, plus = { "Down", "S" }, axis = { "pad:lefty" } },
}
)"},
    {"game.luau", R"(--!strict
local v = vector.create

return {
	-- Uma vez, no começo da partida.
	start = function()
		state.eye, state.toward, state.lens = v(0, 5, 9), v(0, 0.4, 0), 40
		state.sunFrom, state.sunLight = v(-0.5, 0.8, 0.4), v(1.15, 1, 0.8)
		state.skyLight, state.backdrop = v(0.16, 0.2, 0.28), v(0.35, 0.5, 0.66)
		spawn("look", { model = "box", at = v(0, -0.25, 0), scale = v(12, 0.5, 8), tint = v(0.2, 0.3, 0.2) })
		state.ball = spawn("look", "rolls", { model = "sphere", at = v(0, 0.5, 0), tint = v(0.8, 0.2, 0.08) })
	end,

	-- 60 vezes por segundo. input tem as ações de controls.luau.
	step = function(input: Input)
		local ball = state.ball
		local move = v(input.steer or 0, 0, input.push or 0)
		local at = ball.at + move * (ball.rollSpeed / 60)
		ball.at = v(math.clamp(at.x, -5.5, 5.5), at.y, math.clamp(at.z, -3.5, 3.5))
	end,
}
)"},
    {"tapes/anda.jsonl", R"({"steps":60,"input":{"steer":1}}
{"expect":{"state.ball.at.x":4,"state.ball.at.z":0}}
{"steps":60,"input":{"push":-1}}
{"expect":{"state.ball.at.z":{"<":-3}}}
)"},
    {".gitignore", ".adam/\n"},
    // Para o editor completar os nomes e apontar erros, com a extensão JohnnyMorganz.luau-lsp.
    {".vscode/settings.json", R"({
	"luau-lsp.platform.type": "standard",
	"luau-lsp.types.definitionFiles": { "adam": ".adam/types.d.lua" }
}
)"},
    {".vscode/extensions.json", "{ \"recommendations\": [\"JohnnyMorganz.luau-lsp\"] }\n"},
};

}  // namespace

Result<void> createGame(const std::string& folder) {
  const std::filesystem::path root = pathOf(folder);
  std::error_code code;
  if (std::filesystem::exists(root, code) && !std::filesystem::is_empty(root, code)) {
    return std::unexpected(Error{"a pasta já existe e não está vazia", folder});
  }
  for (const char* const part : {"/tapes", "/.vscode"}) {
    if (auto done = makeFolder(folder + part); !done) return done;
  }
  for (const Starter& file : starters) {
    const std::string name(file.name);
    if (auto done = writeFile(root / name, name, std::as_bytes(std::span(file.text))); !done) return done;
  }
  Options options;
  options.game = folder;
  Folder made(folder);
  auto session = openSession(options, made, PlayerData{});
  if (!session) return std::unexpected(session.error());
  putTypes(made, session->game);
  std::printf("%s\n", std::format("Projeto criado em {0}. Agora:\n"
                                  "  adam {0}                          joga em uma janela, com as setas\n"
                                  "  adam {0} --check --shots imagens  confere e desenha\n"
                                  "  adam {0} --agent                  joga por texto",
                                  folder)
                          .c_str());
  return {};
}

}  // namespace adam
