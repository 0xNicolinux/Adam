#pragma once
#include <cstddef>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace adam {

// O arquivo não é o que deveria. Só circula entre quem lê: para fora sai um Error.
struct BadModel : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// Um .glb aberto: a descrição, em JSON, e os números, em bytes. Todo acesso confere os limites, e lança
// BadModel ou nlohmann::json::exception se algo não fecha.
class Glb {
 public:
  explicit Glb(std::string_view file);

  [[nodiscard]] const nlohmann::json& json() const { return json_; }
  // O item de uma das listas do arquivo, como nodes ou meshes.
  [[nodiscard]] const nlohmann::json& item(const char* list, std::size_t index) const;
  // Os bytes de um bufferView.
  [[nodiscard]] std::string_view view(std::size_t index) const;
  // Os números de um accessor, em fila. type é o que ele precisa ser, como VEC3.
  [[nodiscard]] std::vector<float> numbers(std::size_t accessor, std::string_view type) const;
  [[nodiscard]] std::vector<std::uint32_t> integers(std::size_t accessor, std::string_view type) const;

 private:
  struct Column;
  [[nodiscard]] Column column(std::size_t accessor, std::string_view type) const;

  nlohmann::json json_;
  std::string_view bytes_;
};

}  // namespace adam
