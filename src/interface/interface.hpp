#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "base/asset.hpp"
#include "base/error.hpp"
#include "base/image.hpp"
#include "estado/texts.hpp"
#include "estado/world.hpp"
#include "render/overlay.hpp"
#include "render/renderer.hpp"

namespace adam {

enum class MenuKey : std::uint8_t { up, down, left, right, confirm };

// O que o inspetor mostra. Uma linha sem value é um título.
struct Inspected {
  struct Row {
    std::string name, value = {};
    bool chosen = false;
  };
  std::string head;
  std::vector<Row> costs, objects, fields;
};
// O que se pediu nele: o que está escrito no filtro e o número da linha de objects que foi clicada.
struct InspectorAsk {
  std::string filter;
  std::optional<std::size_t> picked;
};

// Uma foto com stillKept, pronta para ir ao disco.
struct TakenStill {
  std::string name;
  Image image;
};

// As telas de um jogo: os documentos .rml dos objetos com panel. Eles leem o mundo e pedem ações às regras
// com send(), em data-event-click="send('play')" ou data-event-change="send('volume', ev.value)". Só existe
// uma por vez, como a janela.
class Interface {
 public:
  // O que está na mão de quem joga. button diz o nome do botão de uma ação, ou nada se ela não existe.
  struct Hands {
    std::function<bool()> pad;
    std::function<std::optional<std::string>(const std::string& action)> button;
  };
  static Result<std::unique_ptr<Interface>> open(const ReadAsset& read, Hands hands);
  virtual ~Interface() = default;
  Interface(const Interface&) = delete;
  Interface& operator=(const Interface&) = delete;

  // Acompanha a partida depois de cada passo. O mundo precisa durar até a próxima chamada.
  virtual Result<void> follow(const World& world) = 0;
  // Troca a língua: [chave] em um documento vira o texto dela.
  virtual Result<void> speak(Texts texts) = 0;
  // Um arquivo do jogo mudou no disco.
  virtual Result<void> renew(const std::string& name) = 0;
  // Lê e abre adiantada uma imagem das telas. Qualquer thread pode chamar.
  virtual void prepare(const std::string& name) = 0;
  // O que pintar por cima da cena. Vale até a próxima chamada.
  virtual Result<const Overlay*> draw(Renderer& renderer, const World& world, Extent size, float part) = 0;

  // Há uma foto, um objeto com still, à espera do próximo draw().
  [[nodiscard]] virtual bool waitsPicture() const = 0;
  // As que são para guardar e chegaram desde a última vez.
  [[nodiscard]] virtual std::vector<TakenStill> takeStills() = 0;
  // De onde vem uma foto guardada, pelo nome. Quem não a acha não desenha nada, e não é erro.
  virtual void readStills(ReadAsset read) = 0;

  // A tela com grabs que está na frente, e recebe o que vem abaixo: um número novo a cada troca, ou zero.
  [[nodiscard]] virtual std::uint64_t front() const = 0;
  virtual void press(MenuKey key) = 0;
  // O ponteiro, em pixels a partir do canto de cima, à esquerda.
  virtual void point(std::optional<std::array<float, 2>> at, bool pressed) = 0;
  virtual void scroll(float notches) = 0;

  // Há um campo de texto à espera de letras. As teclas de edição têm o nome delas em Buttons.
  [[nodiscard]] virtual bool writes() const = 0;
  virtual void type(const std::string& text) = 0;
  virtual void edit(const std::string& key) = 0;

  // Um texto curto no canto, por cima de tudo: o medidor de quadros. Vazio o tira.
  virtual void measure(const std::string& text) = 0;
  // O painel de quem faz o jogo. Vazio o fecha. touchInspector devolve se o ponteiro está sobre ele.
  virtual void inspect(const Inspected* seen) = 0;
  virtual bool touchInspector(std::optional<std::array<float, 2>> at, bool pressed, float wheel) = 0;
  [[nodiscard]] virtual InspectorAsk askInspector() = 0;

  // As ações pedidas desde a última vez, como input as recebe.
  using Actions = std::map<std::string, std::variant<bool, double, std::string>, std::less<>>;
  [[nodiscard]] virtual Actions take() = 0;

 protected:
  Interface() = default;
};

}  // namespace adam
