#pragma once
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/asset.hpp"
#include "base/error.hpp"
#include "base/stock.hpp"
#include "estado/block_map.hpp"
#include "estado/model.hpp"
#include "estado/moves.hpp"
#include "jogo/block_model.hpp"
#include "jogo/chunk_name.hpp"
#include "jogo/relief.hpp"

namespace adam {

// Os arquivos de modelo de um jogo, lidos uma vez para a imagem e para a física: .glb, mapas de blocos,
// terrenos e sprites.
// Várias threads podem pedir ao mesmo tempo; renew é só da principal, com as outras paradas.
class Library {
 public:
  explicit Library(ReadAsset read) : read_(std::move(read)) {}

  // Vale até o renew deste arquivo. O de um pedaço de mapa, só até o próximo pedido.
  Result<const ModelFile*> model(const std::string& name);
  // Um arquivo .moves.luau. Vale enquanto a biblioteca existir: mudá-lo recarrega as regras.
  Result<std::shared_ptr<const Moves>> moves(const std::string& name);
  // Um mapa, com toda linha completa, e as alturas de um terreno.
  Result<std::shared_ptr<const BlockMap>> map(const std::string& name);
  Result<std::shared_ptr<const Relief>> relief(const std::string& name);
  // Só os triângulos. Em um mapa, o nome seguido de #ledges dá as lajes que se atravessam por baixo.
  // O pedaço de um mapa que muda pode não ter nenhum.
  Result<Solid> solid(const std::string& name);
  // O arquivo mudou no disco. Devolve os modelos feitos dele, lidos de novo; se um não servir, o antigo fica.
  Result<std::vector<std::string>> renew(const std::string& name);

  // O nome é de um arquivo de modelo, e não de uma das formas que já vêm na engine.
  [[nodiscard]] static bool isFile(std::string_view name);

 private:
  struct Loaded {
    ModelFile model;
    std::set<std::string> from;  // todos os arquivos de que ele saiu
  };
  [[nodiscard]] Result<std::shared_ptr<const Loaded>> load(const std::string& name);
  // Um pedaço de um mapa ou terreno que muda.
  [[nodiscard]] Result<ModelFile> loadChunk(const std::string& name, std::set<std::string>& from);
  [[nodiscard]] Result<BlockMap> edited(const ChunkName& chunk);
  [[nodiscard]] Result<Solid> chunkSolid(const std::string& name, bool ledges);

  // Os PNGs de um mapa ou sprite, com os nomes anotados em from. relief pode ser vazio.
  [[nodiscard]] Result<BlockImages> pictures(const std::string& image, const std::string& relief,
                                             std::set<std::string>& from) const;

  ReadAsset read_;
  Stock<std::string, std::shared_ptr<const Loaded>> models_;
  Stock<std::string, std::shared_ptr<const Moves>> moves_;
  Stock<std::string, std::shared_ptr<const BlockMap>> maps_;
  Stock<std::string, std::shared_ptr<const Relief>> reliefs_;
  std::uint64_t chunks_ = 0;  // quantos pedaços foram feitos desde a última limpeza
};

}  // namespace adam
