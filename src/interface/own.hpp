#pragma once
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/StyleSheetContainer.h>
#include <RmlUi/Core/Types.h>

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/image.hpp"
#include "interface/interface.hpp"

namespace adam {

// As telas que são da engine, por cima das do jogo: as legendas e o inspetor.
class OwnScreens {
 public:
  explicit OwnScreens(const Rml::SharedPtr<Rml::StyleSheetContainer>& base);
  ~OwnScreens();
  OwnScreens(const OwnScreens&) = delete;
  OwnScreens& operator=(const OwnScreens&) = delete;

  void caption(std::vector<Inspected::Row> lines, double letters);
  void measure(const std::string& text);
  void inspect(const Inspected* seen);
  // Só entre o begin() e o finish() do Painter.
  void draw(Extent size, float ratio);

  // Devolve se o ponteiro está sobre o inspetor.
  bool touch(std::optional<std::array<float, 2>> at, bool pressed, float wheel);
  [[nodiscard]] Rml::Context& context() const { return *context_; }
  [[nodiscard]] InspectorAsk ask();

 private:
  class Rows;

  Rml::Context* context_ = nullptr;  // o RmlUi é o dono
  Rml::ElementDocument* captions_ = nullptr;
  Rml::ElementDocument* inspector_ = nullptr;
  Rml::ElementDocument* meter_ = nullptr;
  std::string measured_;
  Rml::DataModelHandle handle_;
  std::unique_ptr<Rows> rows_;
  std::vector<Inspected::Row> lines_;
  Inspected seen_;
  std::string filter_;
  std::optional<std::size_t> picked_;
  bool pressed_ = false, open_ = false;
};

}  // namespace adam
