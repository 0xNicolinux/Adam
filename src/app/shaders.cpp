#include "app/shaders.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <filesystem>
#include <format>
#include <future>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <regex>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

#include "app/files.hpp"
#include "app/folder.hpp"
#include "app/shader_words.hpp"
#include "app/stash.hpp"
#include "base/error.hpp"
#include "base/hash.hpp"
#include "plataforma/program.hpp"
#include "render/customs.hpp"

namespace adam {
namespace {

namespace fs = std::filesystem;
using Code = std::vector<std::uint32_t>;

std::string textOf(const fs::path& path) {
  const std::u8string text = path.generic_u8string();
  return {text.begin(), text.end()};
}

std::uint64_t hashOf(std::string_view text) { return hashBytes(std::as_bytes(std::span(text))); }

// O compilador e os shaders da engine, que os do jogo incluem.
struct Tools {
  fs::path compiler, sources;
  std::uint64_t key = 0;  // muda quando um shader da engine muda
};

// Ao lado do executável, shaders.txt diz onde os dois estão, um por linha.
std::optional<Tools> findTools() {
  const fs::path home = pathOf(programFolder());
  const auto list = readFile(home / "shaders.txt", "shaders.txt");
  if (!list) return std::nullopt;
  const std::size_t end = list->find('\n');
  if (end == std::string::npos) return std::nullopt;
  Tools out{.compiler = home / pathOf(list->substr(0, end)),
            .sources = home / pathOf(list->substr(end + 1, list->find('\n', end + 1) - end - 1))};
  std::error_code code;
  if (!fs::exists(out.compiler, code)) return std::nullopt;
  std::vector<fs::path> files;
  for (const auto& entry : fs::directory_iterator(out.sources / "render" / "shaders", code)) {
    files.push_back(entry.path());
  }
  std::ranges::sort(files);
  std::string all = textOf(out.compiler);
  for (const fs::path& file : files) all += readFile(file, "").value_or("");
  out.key = hashOf(all);
  return out;
}

std::string withoutComments(const std::string& source) {
  std::string out;
  for (std::size_t i = 0; i < source.size(); ++i) {
    if (source.compare(i, 2, "//") == 0) {
      i = std::min(source.find('\n', i), source.size());
      out += '\n';
    } else if (source.compare(i, 2, "/*") == 0) {
      const std::size_t end = source.find("*/", i + 2);
      if (end == std::string::npos) break;
      i = end + 1;
    } else {
      out += source[i];
    }
  }
  return out;
}

// O texto de um arquivo do jogo e dos que ele inclui. Pedi-los à pasta faz ela avisar quando um mudar.
void gather(Folder& folder, const std::string& source, std::set<std::string>& known, std::string& all) {
  static const std::regex include(R"re((^|\n)[ \t]*#[ \t]*include[ \t]*"([^"]+)")re");
  all += source;
  const std::string plain = withoutComments(source);
  for (std::sregex_iterator at(plain.begin(), plain.end(), include), end; at != end; ++at) {
    const std::string name = (*at)[2];
    if (name.starts_with("render/") || !known.insert(name).second) continue;
    if (const auto inside = folder.read(name)) gather(folder, *inside, known, all);
  }
}

// Que funções o arquivo define.
struct Hooks {
  bool surface = false, bend = false, screen = false;
};
Hooks hooksOf(const std::string& source) {
  const auto has = [plain = withoutComments(source)](const char* pattern) {
    return std::regex_search(plain, std::regex(pattern));
  };
  return {.surface = has(R"(\bvoid\s+surface\s*\()"),
          .bend = has(R"(\bvoid\s+bend\s*\()"),
          .screen = has(R"(\bfloat3\s+screen\s*\()")};
}

// Uma linha do compilador: E30015, error, arquivo, linha, coluna, linha, coluna, texto.
std::vector<std::string> wordsOf(std::string_view line) {
  std::vector<std::string> out;
  while (true) {
    const std::size_t tab = std::min(line.find('\t'), line.size());
    out.emplace_back(line.substr(0, tab));
    if (tab == line.size()) return out;
    line.remove_prefix(tab + 1);
  }
}

// O primeiro erro que o compilador apontou. O texto completo dele vem na linha seguinte, com span.
Error errorOf(const std::string& output, const std::string& name, const std::string& game) {
  std::vector<std::string> error;
  std::string text;
  for (std::size_t from = 0; from < output.size();) {
    const std::size_t end = std::min(output.find('\n', from), output.size());
    std::vector<std::string> words = wordsOf(std::string_view(output).substr(from, end - from));
    from = end + 1;
    if (words.size() < 8) continue;
    if (!error.empty()) {
      if (words[1] == "span" && !words[7].empty()) text = words[7];
      break;
    }
    if (words[1] != "error" && words[1] != "fatal error") continue;
    text = words[7];
    error = std::move(words);
  }
  if (error.empty()) return {"o compilador de shaders parou: " + output, name};
  std::string file = error[2];
  if (file.starts_with(game + "/")) file.erase(0, game.size() + 1);
  if (fs::path(file).is_absolute()) {
    return {std::format("as funções precisam ser void surface(inout Paint, Spot), void bend(inout float3 at, "
                        "inout float3 normal, Spot) e float3 screen(View) ({})",
                        shaderWords(text)),
            name};
  }
  int line = 0;
  std::from_chars(error[3].data(), error[3].data() + error[3].size(), line);
  return {shaderWords(text), file, line};
}

// Até onde bend() leva um vértice, em metros, se o arquivo diz: static const float bendReach = 3;
std::optional<float> bendReachOf(const std::string& source) {
  std::smatch found;
  const std::string plain = withoutComments(source);
  if (!std::regex_search(plain, found, std::regex(R"(\bbendReach\s*=\s*(\d+)(\.\d+)?)"))) return std::nullopt;
  const std::string number = found[1].str() + found[2].str();
  float out = 0;
  std::from_chars(number.data(), number.data() + number.size(), out);
  return out;
}

// Se surface() pode mudar paint.cover ou descartar o ponto, pelo texto do jogo inteiro. Na dúvida, pode.
bool cutsHoles(const std::string& source) {
  const std::string plain = withoutComments(source);
  if (std::regex_search(plain, std::regex(R"(\b(cover|discard|clip)\b)"))) return true;
  // Paint em outro lugar, ou trocado inteiro, pode levar cover junto sem dizer o nome.
  static const std::regex type(R"(\bPaint\b)");
  const auto uses =
      std::distance(std::sregex_iterator(plain.begin(), plain.end(), type), std::sregex_iterator());
  if (uses == 0) return false;
  std::smatch named;
  if (uses > 1 || !std::regex_search(plain, named, std::regex(R"(\binout\s+Paint\s+(\w+))"))) return true;
  return std::regex_search(plain, std::regex("\\b" + named[1].str() + R"(\s*=[^=])"));
}

class Maker {
 public:
  explicit Maker(Folder& folder) : folder_(&folder), tools_(findTools()) {}

  Result<GameShader> make(const std::string& name) {
    const auto source = folder_->read(name);
    if (!source) return std::unexpected(source.error());
    std::set<std::string> known = {name};
    std::string all;
    gather(*folder_, *source, known, all);
    const Hooks hooks = hooksOf(*source);
    if (!hooks.surface && !hooks.bend && !hooks.screen) {
      return std::unexpected(Error{"falta uma função surface(), bend() ou screen()", name});
    }
    const std::string start = std::format(
        "{}{}{}#include \"render/shaders/custom.slang\"\nnamespace game {{\n#line 1 \"{}\"\n{}\n}}\n",
        hooks.surface ? "#define GAME_SURFACE\n" : "", hooks.bend ? "#define GAME_BEND\n" : "",
        hooks.screen ? "#define GAME_SCREEN\n" : "", name, *source);
    const std::uint64_t key = hashOf(all + start) ^ (tools_ ? tools_->key : 0);
    const bool object = hooks.surface || hooks.bend;
    GameShader out;
    if (const auto reach = bendReachOf(*source)) out.bendReach = *reach;
    out.cuts = cutsHoles(all);
    out.bends = hooks.bend;
    // Cada um leva meio segundo: todos ao mesmo tempo.
    std::vector<std::pair<Code*, std::future<Result<Code>>>> jobs;
    for (const auto& [target, stage, wanted] : {std::tuple{&out.surfaces, "surfaces", object},
                                                {&out.shadows, "shadows", object},
                                                {&out.blocks, "bounce", object},
                                                {&out.screens, "screens", hooks.screen}}) {
      if (!wanted) continue;
      jobs.emplace_back(target, std::async(std::launch::async, [this, &name, &start, stage, key] {
                          return stageOf(name, start, stage, key);
                        }));
    }
    std::optional<Error> failed;
    for (auto& [target, job] : jobs) {
      auto code = job.get();
      if (code) {
        *target = *std::move(code);
      } else if (!failed) {
        failed = code.error();
      }
    }
    if (failed) return std::unexpected(*failed);
    return out;
  }

 private:
  // Compila uma das partes, ou a lê de onde ficou guardada. As contas são as de cmake/graficos.cmake.
  [[nodiscard]] Result<Code> stageOf(const std::string& name, const std::string& start, const char* stage,
                                     std::uint64_t key) const {
    const std::string kept = std::format("{}.{}.spv", name, stage);
    // Sem o compilador, serve o que houver.
    if (const auto known = stashed(*folder_, "shaders", kept, tools_ ? std::optional(key) : std::nullopt)) {
      return codeOf(*known);
    }
    if (!tools_) {
      return std::unexpected(Error{"este shader não foi compilado, e o compilador não está aqui", name});
    }
    std::error_code code;
    // Outra Adam pode estar compilando o mesmo shader agora: o sorteio separa os arquivos.
    const fs::path work =
        fs::temp_directory_path(code) / std::format("adam-{:08x}-{}", std::random_device{}(), stage);
    fs::path input = work, output = work;
    input += ".slang";
    output += ".spv";
    const std::string whole = std::format("{}#include \"render/shaders/{}.slang\"\n", start, stage);
    if (auto done = writeFile(input, name, std::as_bytes(std::span(whole))); !done) {
      return std::unexpected(done.error());
    }
    const std::string game = textOf(fs::absolute(folder_->path(), code).lexically_normal());
    const auto ran = runProgram(
        {textOf(tools_->compiler), textOf(input), "-I", textOf(tools_->sources), "-I", game, "-target",
         "spirv", "-profile", "spirv_1_6", "-O2", "-warnings-disable", "41012", "-fvk-use-entrypoint-name",
         "-fvk-use-scalar-layout", "-enable-machine-readable-diagnostics", "-o", textOf(output)});
    const auto made = readFile(output, name);
    fs::remove(input, code);
    fs::remove(output, code);
    if (!ran) return std::unexpected(ran.error());
    if (ran->code != 0 || !made) return std::unexpected(errorOf(ran->text, name, game));
    stash(*folder_, "shaders", kept, key, std::as_bytes(std::span(*made)));
    return codeOf(*made);
  }

  static Code codeOf(const std::string& bytes) {
    Code out(bytes.size() / sizeof(std::uint32_t));
    std::memcpy(out.data(), bytes.data(), out.size() * sizeof(std::uint32_t));
    return out;
  }

  Folder* folder_;
  std::optional<Tools> tools_;
};

}  // namespace

bool hasHooks(const std::string& source) {
  const Hooks hooks = hooksOf(source);
  return hooks.surface || hooks.bend || hooks.screen;
}

MakeShader shaderMaker(Folder& folder) {
  // Só procura o compilador se o jogo tiver um shader.
  struct Lazy {
    std::once_flag once;
    std::optional<Maker> maker;
  };
  return [&folder, lazy = std::make_shared<Lazy>()](const std::string& name) {
    std::call_once(lazy->once, [&] { lazy->maker.emplace(folder); });
    return lazy->maker->make(name);
  };
}

}  // namespace adam
