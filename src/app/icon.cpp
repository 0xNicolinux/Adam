#include "app/icon.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <map>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "base/error.hpp"
#include "base/image.hpp"
#include "base/png.hpp"

// Os recursos de um .exe são uma árvore de três andares: tipo, número e idioma. O ícone é um recurso para
// cada tamanho e uma lista deles. O Windows os acha pela seção .rsrc, e a árvore precisa ficar toda junta:
// por isso uma seção nova, no fim do arquivo, leva os recursos que já havia e os do ícone, e o cabeçalho
// passa a apontar para ela.
namespace adam {
namespace {

using Key = std::tuple<std::uint32_t, std::uint32_t, std::uint32_t>;  // tipo, número, idioma
using Resources = std::map<Key, std::string>;

constexpr std::uint32_t iconType = 3, iconListType = 14, english = 1033;
constexpr std::uint32_t deeper = 0x80000000;  // o endereço é de outra tabela, e não de um recurso
constexpr std::size_t sectionSize = 40, nodeSize = 16, entrySize = 8, leafSize = 16;

// Um número gravado do byte menor para o maior. Fora do arquivo, zero: quem chama confere os tamanhos.
template <std::unsigned_integral T>
T get(std::string_view bytes, std::size_t at) {
  T value = 0;
  if (at <= bytes.size() && bytes.size() - at >= sizeof(T)) std::memcpy(&value, bytes.data() + at, sizeof(T));
  return value;
}

template <std::unsigned_integral T>
void set(std::string& bytes, std::size_t at, T value) {
  std::memcpy(&bytes[at], &value, sizeof(T));
}

template <std::unsigned_integral T>
void add(std::string& bytes, T value) {
  bytes.append(reinterpret_cast<const char*>(&value), sizeof(T));
}

std::uint32_t roundUp(std::size_t size, std::uint32_t step) {
  return static_cast<std::uint32_t>((size + step - 1) / step * step);
}

// Onde ficam, no arquivo, as partes do cabeçalho que mudam.
struct Program {
  std::size_t coff = 0, optional = 0, sections = 0;
  std::uint16_t count = 0;
  std::uint32_t memoryStep = 0, fileStep = 0;

  // O lugar no arquivo do que vai para um endereço da memória.
  [[nodiscard]] std::size_t placeOf(std::string_view bytes, std::uint32_t address) const {
    for (std::size_t i = 0; i < count; ++i) {
      const std::size_t at = sections + i * sectionSize;
      const auto start = get<std::uint32_t>(bytes, at + 12), size = get<std::uint32_t>(bytes, at + 16);
      if (address >= start && address - start < size)
        return std::size_t{get<std::uint32_t>(bytes, at + 20)} + (address - start);
    }
    return bytes.size();
  }
};

constexpr std::size_t resourcesAt = 112 + 2 * 8;  // no cabeçalho opcional, o endereço da árvore

Result<Program> readHeader(std::string_view bytes) {
  Program out;
  out.coff = std::size_t{get<std::uint32_t>(bytes, 0x3C)} + 4;
  out.optional = out.coff + 20;
  out.count = get<std::uint16_t>(bytes, out.coff + 2);
  out.sections = out.optional + get<std::uint16_t>(bytes, out.coff + 16);
  out.memoryStep = get<std::uint32_t>(bytes, out.optional + 32);
  out.fileStep = get<std::uint32_t>(bytes, out.optional + 36);
  const bool wide = get<std::uint16_t>(bytes, out.optional) == 0x20B;  // 64 bits
  const std::size_t end = out.sections + (std::size_t{out.count} + 1) * sectionSize;
  if (!wide || out.memoryStep == 0 || out.fileStep == 0 || end > bytes.size() ||
      end > get<std::uint32_t>(bytes, out.optional + 60)) {
    return std::unexpected(Error{"não consegui pôr o ícone: o .exe não tem o formato que espero"});
  }
  return out;
}

// Os recursos que já estão lá, como o manifesto que faz o Windows entregar os acentos certos.
Result<Resources> readResources(std::string_view bytes, const Program& program) {
  Resources out;
  const auto address = get<std::uint32_t>(bytes, program.optional + resourcesAt);
  if (address == 0) return out;
  const std::size_t root = program.placeOf(bytes, address);
  bool good = root < bytes.size();
  Key key;
  const auto walk = [&](const auto& self, std::uint32_t node, int depth) -> void {
    const std::size_t at = root + node;
    // Um recurso com nome, em vez de número, a Adam não tem.
    good &= get<std::uint16_t>(bytes, at + 12) == 0;
    const auto count = get<std::uint16_t>(bytes, at + 14);
    for (std::size_t i = 0; good && i < count; ++i) {
      const std::size_t entry = at + nodeSize + i * entrySize;
      const auto id = get<std::uint32_t>(bytes, entry), next = get<std::uint32_t>(bytes, entry + 4);
      (depth == 0 ? std::get<0>(key) : depth == 1 ? std::get<1>(key) : std::get<2>(key)) = id;
      if (((next & deeper) != 0) != (depth < 2)) {
        good = false;
      } else if (depth < 2) {
        self(self, next & ~deeper, depth + 1);
      } else {
        const std::size_t data = program.placeOf(bytes, get<std::uint32_t>(bytes, root + next));
        const auto size = get<std::uint32_t>(bytes, root + next + 4);
        good = data < bytes.size() && size <= bytes.size() - data;
        if (good) out[key] = bytes.substr(data, size);
      }
    }
  };
  if (good) walk(walk, 0, 0);
  if (!good) return std::unexpected(Error{"não consegui pôr o ícone: não entendi os recursos do .exe"});
  return out;
}

// A árvore toda, para uma seção que começa em address: as tabelas, os endereços e o conteúdo.
std::string writeTree(const Resources& resources, std::uint32_t address) {
  std::map<std::uint32_t, std::map<std::uint32_t, std::map<std::uint32_t, const std::string*>>> tree;
  for (const auto& [key, data] : resources)
    tree[std::get<0>(key)][std::get<1>(key)][std::get<2>(key)] = &data;
  std::size_t names = 0;
  for (const auto& [type, ids] : tree) names += ids.size();
  const std::size_t second = nodeSize + tree.size() * entrySize;
  const std::size_t third = second + tree.size() * nodeSize + names * entrySize;
  const std::size_t leaves = third + names * nodeSize + resources.size() * entrySize;
  std::string top, middle, bottom, leaf, content;
  const auto node = [](std::string& out, std::size_t count) {
    out.append(nodeSize - 2, '\0');
    add(out, static_cast<std::uint16_t>(count));
  };
  const auto entry = [](std::string& out, std::uint32_t id, std::size_t to) {
    add(out, id);
    add(out, static_cast<std::uint32_t>(to));
  };
  const std::size_t start = leaves + resources.size() * leafSize;
  node(top, tree.size());
  for (const auto& [type, ids] : tree) {
    entry(top, type, (second + middle.size()) | deeper);
    node(middle, ids.size());
    for (const auto& [id, languages] : ids) {
      entry(middle, id, (third + bottom.size()) | deeper);
      node(bottom, languages.size());
      for (const auto& [language, data] : languages) {
        entry(bottom, language, leaves + leaf.size());
        add(leaf, static_cast<std::uint32_t>(address + start + content.size()));
        add(leaf, static_cast<std::uint32_t>(data->size()));
        leaf.append(8, '\0');
        content += *data;
        content.resize(roundUp(content.size(), 8));
      }
    }
  }
  return top + middle + bottom + leaf + content;
}

// A média do que cabe em cada ponto novo. O transparente não pesa na cor: sem isso, a borda sairia escura.
Image resize(const Image& from, std::uint32_t side) {
  Image out{.extent = {.width = side, .height = side}, .rgba = {}};
  // O ícone que não é quadrado fica no meio, com a proporção dele.
  const double scale = static_cast<double>(std::max(from.extent.width, from.extent.height)) / side;
  const double left = (scale * side - from.extent.width) / 2, top = (scale * side - from.extent.height) / 2;
  const auto cover = [](double start, double end, double pixel) {
    return std::max(0.0, std::min(end, pixel + 1) - std::max(start, pixel));
  };
  for (std::uint32_t y = 0; y < side; ++y) {
    for (std::uint32_t x = 0; x < side; ++x) {
      const double x0 = x * scale - left, y0 = y * scale - top, x1 = x0 + scale, y1 = y0 + scale;
      std::array<double, 4> sum{};
      const auto start = [](double at) { return static_cast<std::size_t>(std::max(at, 0.0)); };
      for (std::size_t v = start(y0); v < from.extent.height && static_cast<double>(v) < y1; ++v) {
        for (std::size_t u = start(x0); u < from.extent.width && static_cast<double>(u) < x1; ++u) {
          const std::size_t at = (v * from.extent.width + u) * 4;
          const double weight = cover(x0, x1, static_cast<double>(u)) *
                                cover(y0, y1, static_cast<double>(v)) * from.rgba[at + 3];
          for (std::size_t c = 0; c < 3; ++c) sum[c] += from.rgba[at + c] * weight;
          sum[3] += weight;
        }
      }
      for (std::size_t c = 0; c < 3; ++c)
        out.rgba.push_back(static_cast<std::uint8_t>(sum[3] > 0 ? std::lround(sum[c] / sum[3]) : 0));
      out.rgba.push_back(static_cast<std::uint8_t>(std::lround(sum[3] / (scale * scale))));
    }
  }
  return out;
}

// Um tamanho do ícone, no formato antigo, que todo canto do Windows lê: de baixo para cima, em azul, verde,
// vermelho e opacidade, e depois uma máscara de um bit por ponto, que a opacidade dispensa.
std::string bitmapOf(const Image& image) {
  const std::uint32_t side = image.extent.width;
  std::string out;
  add(out, std::uint32_t{40});
  add(out, side);
  add(out, side * 2);
  add(out, std::uint16_t{1});
  add(out, std::uint16_t{32});
  out.append(24, '\0');
  for (std::size_t y = side; y-- > 0;) {
    for (std::size_t x = 0; x < side; ++x) {
      const std::size_t at = (y * side + x) * 4;
      for (const std::size_t c : {2U, 1U, 0U, 3U}) out += static_cast<char>(image.rgba[at + c]);
    }
  }
  out.append(std::size_t{roundUp(side, 32)} / 8 * side, '\0');
  return out;
}

Result<void> addIcon(Resources& resources, const Image& icon) {
  std::erase_if(resources, [](const auto& one) {
    const std::uint32_t type = std::get<0>(one.first);
    return type == iconType || type == iconListType;
  });
  constexpr std::array<std::uint32_t, 5> sides = {16, 24, 32, 48, 256};
  std::string list;
  add(list, std::uint16_t{0});
  add(list, std::uint16_t{1});
  add(list, static_cast<std::uint16_t>(sides.size()));
  std::uint16_t id = 0;
  for (const std::uint32_t side : sides) {
    const Image image = resize(icon, side);
    std::string data;
    if (side < 256) {
      data = bitmapOf(image);
    } else {
      const auto png = writePng(image);
      if (!png) return std::unexpected(png.error());
      data.assign(reinterpret_cast<const char*>(png->data()), png->size());
    }
    ++id;
    list += static_cast<char>(side);  // 256 não cabe em um byte: por acordo, é 0
    list += static_cast<char>(side);
    list.append(2, '\0');
    add(list, std::uint16_t{1});
    add(list, std::uint16_t{32});
    add(list, static_cast<std::uint32_t>(data.size()));
    add(list, id);
    resources[{iconType, id, english}] = std::move(data);
  }
  resources[{iconListType, 1, english}] = std::move(list);
  return {};
}

}  // namespace

Result<void> putIcon(std::string& program, const Image& icon) {
  if (!program.starts_with("MZ")) return {};
  const auto header = readHeader(program);
  if (!header) return std::unexpected(header.error());
  auto resources = readResources(program, *header);
  if (!resources) return std::unexpected(std::move(resources).error());
  if (auto done = addIcon(*resources, icon); !done) return done;

  const std::size_t sizeAt = header->optional + 56;  // quanto o programa ocupa na memória: ali entra a seção
  const auto address = roundUp(get<std::uint32_t>(program, sizeAt), header->memoryStep);
  std::string tree = writeTree(*resources, address);
  const auto used = static_cast<std::uint32_t>(tree.size());
  tree.resize(roundUp(used, header->fileStep));
  program.resize(roundUp(program.size(), header->fileStep));

  std::string section(".adam\0\0\0", 8);
  add(section, used);
  add(section, address);
  add(section, static_cast<std::uint32_t>(tree.size()));
  add(section, static_cast<std::uint32_t>(program.size()));
  section.append(12, '\0');
  add(section, std::uint32_t{0x40000040});  // só leitura
  program.replace(header->sections + header->count * sectionSize, sectionSize, section);
  program += tree;
  set(program, header->coff + 2, static_cast<std::uint16_t>(header->count + 1));
  set(program, sizeAt, roundUp(std::size_t{address} + used, header->memoryStep));
  set(program, header->optional + 64, std::uint32_t{0});  // a soma de conferência, que só vale para drivers
  set(program, header->optional + resourcesAt, address);
  set(program, header->optional + resourcesAt + 4, used);
  return {};
}

}  // namespace adam
