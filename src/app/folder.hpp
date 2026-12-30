#pragma once
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "base/error.hpp"
#include "jogo/game.hpp"
#include "jogo/library.hpp"

namespace adam {

// A pasta de um jogo. Várias threads podem ler ao mesmo tempo. Lembra que arquivos foram pedidos, para avisar
// quando um deles mudar.
class Folder {
 public:
  // packed: veio com o executável, ou está virando o jogo entregue. Só nela valem as regras já compiladas.
  explicit Folder(const std::string& path, bool packed = false);

  // O nome da pasta, que é o do jogo, ou o que ele recebeu ao ser empacotado.
  [[nodiscard]] std::string name() const;

  [[nodiscard]] const std::filesystem::path& path() const { return path_; }

  // Um arquivo que o jogo citou. Só vale dentro da pasta dele.
  Result<std::string> read(const std::string& name);
  // As línguas dos arquivos de texts/, em ordem alfabética.
  [[nodiscard]] std::vector<std::string> languages() const;
  // Os arquivos de uma pasta que combinam com um nome que tem um *, em ordem: "objetos/*.glb".
  [[nodiscard]] std::vector<std::string> matching(const std::string& pattern) const;
  // Os arquivos das regras.
  Result<GameSource> readSource();

  // Os modelos da pasta, para a imagem e para a física.
  [[nodiscard]] Library& library() { return *library_; }

  // Os que mudaram, apareceram ou sumiram desde a última resposta. Cada chamada olha uns poucos arquivos,
  // para não pesar em quadro nenhum; a volta por todos começa no máximo quatro vezes por segundo. Só conta um
  // arquivo que está igual em duas voltas seguidas: um programa pode estar no meio da gravação.
  std::vector<std::string> changed();

 private:
  struct Stamp {
    std::filesystem::file_time_type time;
    std::uintmax_t size = 0;
    bool operator==(const Stamp&) const = default;
  };
  struct Known {
    std::optional<Stamp> read, seen;  // como estava ao ser lido e na última olhada; vazio: não existe
  };
  [[nodiscard]] std::optional<Stamp> stampOf(const std::string& name) const;

  std::filesystem::path path_;
  bool packed_;
  std::mutex mutex_;  // guarda known_: quem carrega adiantado também lê
  std::map<std::string, Known> known_;
  std::shared_ptr<Library> library_;
  std::chrono::steady_clock::time_point looked_;  // quando esta volta começou
  std::string next_;                              // por onde ela continua; vazio: a volta acabou
};

}  // namespace adam
