#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "base/error.hpp"
#include "estado/random.hpp"
#include "estado/schema.hpp"

namespace adam {

// Dois objetos que passaram a se tocar no último passo.
struct Hit {
  EntityId first, second;  // o de lugar menor vem primeiro
  Vec3 at;
  float impact = 0;  // velocidade com que se aproximavam, em metros por segundo
};

// Todo o estado de uma partida. Cada campo é uma coluna de memória, indexada pelo lugar do
// objeto. É a única cópia: script, física e save leem e escrevem aqui.
class World {
 public:
  static constexpr std::uint32_t maxEntities = 1U << 20U;
  static constexpr std::uint32_t maxTexts = 1U << 16U;
  static constexpr std::uint32_t maxHits = 1U << 20U;

  explicit World(Schema schema);

  [[nodiscard]] const Schema& schema() const { return schema_; }
  [[nodiscard]] std::uint64_t frame() const { return frame_; }
  Random& random() { return random_; }
  // O objeto que existe do começo ao fim: tem o componente "state" do jogo e os da engine.
  [[nodiscard]] EntityId state() const { return {.slot = 0, .generation = generations_[0]}; }

  // Vazio se o mundo estiver cheio.
  std::optional<EntityId> spawn();
  // O objeto some no fim do passo: até lá ainda pode ser lido, mas não aparece em each().
  void destroy(EntityId id);
  [[nodiscard]] bool alive(EntityId id) const {
    return id.slot < generations_.size() && generations_[id.slot] == id.generation && id.generation % 2 == 1;
  }

  // As funções abaixo esperam um objeto vivo.
  void add(EntityId id, std::uint32_t component);
  void remove(EntityId id, std::uint32_t component) { masks_[id.slot] &= ~bit(component); }
  [[nodiscard]] bool has(EntityId id, std::uint32_t component) const {
    return (masks_[id.slot] & bit(component)) != 0;
  }
  // Também esperam que ele tenha o componente dono do campo.
  template <class T>
  [[nodiscard]] T read(EntityId id, std::uint32_t field) const {
    T value;
    std::memcpy(&value, columns_[field].data() + (id.slot * sizeof(T)), sizeof(T));
    return value;
  }
  template <class T>
  void write(EntityId id, std::uint32_t field, const T& value) {
    std::memcpy(columns_[field].data() + (id.slot * sizeof(T)), &value, sizeof(T));
  }

  // Objetos que têm todos os componentes da máscara, em ordem de lugar.
  void each(std::uint64_t mask, std::vector<EntityId>& out) const;
  [[nodiscard]] static constexpr std::uint64_t bit(std::uint32_t component) { return 1ULL << component; }

  // Vazio se já houver textos diferentes demais.
  std::optional<TextId> text(std::string_view value);
  [[nodiscard]] std::string_view text(TextId id) const { return texts_[id.index]; }

  // Toques do passo anterior, em ordem estável. Quem preenche é a física.
  std::vector<Hit>& hits() { return hits_; }

  void endStep();

  // Foto do mundo inteiro, tirada entre dois passos. Só abre com os mesmos componentes.
  // O anexo é a memória interna da física, que não cabe em colunas.
  [[nodiscard]] std::vector<std::byte> photo(std::span<const std::byte> attachment = {}) const;
  static Result<World> open(Schema schema, std::span<const std::byte> photo,
                            std::vector<std::byte>* attachment = nullptr);

 private:
  struct Loader;

  Schema schema_;
  std::uint64_t frame_ = 0;
  Random random_;
  std::vector<std::uint32_t> generations_;
  std::vector<std::uint64_t> masks_;
  std::vector<std::uint32_t> free_, dying_;
  std::vector<std::uint8_t> dyingFlags_;
  std::vector<Hit> hits_;
  std::vector<std::vector<std::byte>> columns_;
  std::vector<std::string> texts_ = {""};
  std::map<std::string, std::uint32_t, std::less<>> textIndex_ = {{"", 0}};
};

}  // namespace adam
