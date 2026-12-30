#include "app/mentions.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <format>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/asset.hpp"
#include "base/compiled.hpp"

namespace adam {
namespace {

// Um texto entre aspas do Luau, com o nome que vem antes dele: model em model = "a.glb".
struct Quote {
  std::string key, text;
  std::size_t table = 0;  // o { onde ele está
};

bool isWord(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_'; }

std::string lower(std::string_view text) {
  std::string out(text);
  std::ranges::transform(out, out.begin(), [](char c) {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  });
  return out;
}

// O nome antes de at, passando por =, ( e espaços: play("a.wav") dá play.
std::string keyBefore(std::string_view text, std::size_t at) {
  const auto isLink = [](char c) { return c == '=' || c == '(' || c == ' ' || c == '\n' || c == '\t'; };
  std::size_t end = at;
  while (end > 0 && isLink(text[end - 1])) --end;
  std::size_t start = end;
  while (start > 0 && isWord(text[start - 1])) --start;
  return lower(text.substr(start, end - start));
}

// Onde termina o comentário que começa em at.
std::size_t afterComment(std::string_view text, std::size_t at) {
  const bool block = text.substr(at, 4) == "--[[";
  const std::size_t end = block ? text.find("]]", at) : text.find('\n', at);
  return end == std::string_view::npos ? text.size() : end + (block ? 2 : 1);
}

std::vector<Quote> quotesIn(std::string_view text) {
  std::vector<Quote> out;
  std::vector<std::size_t> tables{0};
  std::size_t at = 0;
  while (at < text.size()) {
    const char c = text[at];
    if (text.substr(at, 2) == "--") {
      at = afterComment(text, at);
      continue;
    }
    if (c == '{') tables.push_back(at + 1);
    if (c == '}' && tables.size() > 1) tables.pop_back();
    if (c == '"' || c == '\'') {
      const std::size_t end = text.find(c, at + 1);
      if (end == std::string_view::npos) break;
      out.push_back({.key = keyBefore(text, at),
                     .text = std::string(text.substr(at + 1, end - at - 1)),
                     .table = tables.back()});
      at = end;
    }
    ++at;
  }
  return out;
}

// O sólido pede o casco fechado: há shape = "hull" na mesma tabela.
bool isHull(const std::vector<Quote>& quotes, const Quote& solid) {
  return std::ranges::any_of(quotes, [&](const Quote& other) {
    return other.table == solid.table && other.key == "shape" && other.text == "hull";
  });
}

constexpr std::array<std::string_view, 9> endings{".luau", ".glb", ".png", ".hdr", ".slang",
                                                  ".wav",  ".ogg", ".mp3", ".flac"};

bool isAsset(std::string_view name) {
  return std::ranges::any_of(endings, [&](std::string_view end) { return name.ends_with(end); });
}

class Finder {
 public:
  Finder(const ReadAsset& read, const ListAssets& list) : read_(read), list_(list) {}

  void look(std::string_view text) {
    if (isCompiled(text)) text = noteOf(text);
    const std::vector<Quote> quotes = quotesIn(text);
    for (const Quote& quote : quotes) {
      if (quote.key == "require") {
        const std::string file = quote.text + ".luau";
        if (!seen_.insert(file).second) continue;
        if (const auto more = read_(file)) look(*more);
      } else if (quote.text.contains('*')) {
        if (!list_ || !isAsset(quote.text)) continue;
        for (const std::string& name : list_(quote.text)) put({.key = quote.key, .text = name}, false);
      } else {
        put(quote, isHull(quotes, quote));
      }
    }
  }

  [[nodiscard]] Mentions take() { return std::move(out_); }

 private:
  void put(const Quote& quote, bool hull) {
    const std::string& name = quote.text;
    const auto ends = [&](std::string_view tail) {
      return name.size() > tail.size() && name.ends_with(tail);
    };
    if (quote.key == "solid") {
      if (isNew("solid " + name)) out_.needs.solids.push_back({.solid = name, .hull = hull});
    } else if (ends(".scene.luau")) {
      if (isNew(name)) out_.needs.scenes.push_back(name);
    } else if (ends(".glb") || ends(".map.luau") || ends(".terrain.luau")) {
      if (isNew(name)) out_.needs.models.push_back(name);
    } else if (ends(".png")) {
      const auto says = [&](std::string_view word) { return quote.key.contains(word); };
      auto& list = says("panel")    ? out_.screens
                   : says("relief") ? out_.needs.reliefs
                   : says("finish") ? out_.needs.finishes
                                    : out_.needs.images;
      if (isNew(name)) list.push_back(name);
    } else if (ends(".hdr")) {
      if (isNew(name)) out_.needs.arounds.push_back(name);
    } else if (ends(".slang")) {
      if (isNew(name)) out_.needs.shaders.push_back(name);
    } else if (ends(".wav") || ends(".ogg") || ends(".mp3") || ends(".flac")) {
      if (isNew(name)) out_.sounds.push_back(name);
    }
  }

  bool isNew(const std::string& name) { return seen_.insert(name).second; }

  const ReadAsset& read_;
  const ListAssets& list_;
  std::set<std::string> seen_;
  Mentions out_;
};

}  // namespace

std::string citationsOf(std::string_view rules) {
  const std::vector<Quote> quotes = quotesIn(rules);
  std::string out;
  for (const Quote& quote : quotes) {
    // Só nomes de arquivo: as falas do jogo não precisam ir em texto.
    const bool counts = quote.key == "require" || quote.key == "solid" || isAsset(quote.text);
    if (!counts || quote.text.contains('"')) continue;
    const std::string_view hull = quote.key == "solid" && isHull(quotes, quote) ? "shape=\"hull\" " : "";
    out += std::format("{{{}{}=\"{}\"}}\n", hull, quote.key, quote.text);
  }
  return out;
}

Mentions mentionsOf(std::string_view rules, const ReadAsset& read, const ListAssets& list) {
  Finder finder(read, list);
  finder.look(rules);
  return finder.take();
}

}  // namespace adam
