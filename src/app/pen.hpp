#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "base/image.hpp"
#include "render/overlay.hpp"

namespace adam {

struct Point {
  float x = 0, y = 0;
};
// Uma cor 0xRRGGBB e quanto ela cobre.
struct Ink {
  std::uint32_t rgb = 0xffffff;
  float alpha = 1;
};

// Desenha a abertura em uma folha de 960 por 540, que cabe inteira no meio de qualquer tela, e entrega ordens
// à interface.
class Pen {
 public:
  static constexpr float width = 960, height = 540;
  // O que separa duas letras seguidas, em relação ao tamanho.
  static constexpr float advance = 0.6F;

  Pen(std::vector<Overlay::Order>& to, Extent size, OverlayImage letters);

  void box(Point corner, Point size, Ink ink);
  void letter(char32_t letter, Point center, float size, Ink ink);
  // Centrada em center.
  void word(std::string_view text, Point center, float size, float step, Ink ink);
  void shape(std::span<const Point> around, Point center, Ink ink);
  // Um disco macio, que só clareia o que está embaixo.
  void glow(Point center, float radius, Ink ink);
  // Escurece os cantos.
  void vignette(float alpha);
  void sheet(Ink ink);  // cobre a tela toda

  // Entre open() e close(), o desenho sai borrado e com esta opacidade.
  void open();
  void close(float blur, float alpha);

  // Daqui em diante, nada pinta dentro desta forma.
  void spare(std::span<const Point> around, Point center);
  // Pinta também dentro dela, ou volta a respeitá-la.
  void overSpare(bool wanted);

  // Manda o que falta. Também é chamada quando a ordem importa.
  void flush();

 private:
  [[nodiscard]] Point place(Point at) const { return {left_ + (at.x * scale_), top_ + (at.y * scale_)}; }
  void quad(Point from, Point to, Point uvFrom, Point uvTo, std::array<std::uint8_t, 4> color);
  void fan(OverlayMesh& mesh, std::span<const Point> around, Point center, Ink ink) const;
  void draw(std::shared_ptr<const OverlayMesh> mesh, OverlayImage image,
            std::shared_ptr<const OverlayGradient> gradient = {});
  void use(bool letters);

  std::vector<Overlay::Order>& to_;
  std::array<float, 2> size_;
  float scale_ = 1, left_ = 0, top_ = 0;
  OverlayImage letters_;
  OverlayMesh mesh_;
  bool writing_ = false;  // mesh_ é de letras
  bool hasSpare_ = false, spared_ = false;
};

[[nodiscard]] std::vector<char32_t> lettersOf(std::string_view text);

}  // namespace adam
