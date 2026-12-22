#include "inspector.hpp"
#include "painter.hpp"
#include <string>

namespace adam {
void drawScene(SDL_Renderer *r, text::Fonts &fonts, const J &s,
               int highlight) {
  for (int x = 20; x < 960; x += 40)
    for (int y = 30; y < 540; y += 40)
      fillRect(r, x, y, 2, 2, 0x3f3f3f);
  if (s.get("divider", false).asBool())
    for (int y = 0; y < 540; y += 20)
      fillRect(r, 479, y, 2, 9, 0x555555);
  if (s.isMember("labels"))
    for (const auto &item : s["labels"]) {
      const auto &field = s[item["field"].asString()];
      auto value =
          field.isInt() ? std::to_string(field.asInt()) : field.asString();
      drawLabel(r, fonts, item["x"].asFloat(), item["y"].asFloat(), value,
                std::stoul(item["color"].asString(), nullptr, 16),
                item.get("scale", 2).asInt() * 10.f);
    }

  int index = 0;
  for (auto &e : s["entities"]) {
    float x = e["x"].asFloat(), y = e["y"].asFloat(), w = e["w"].asFloat(),
          h = e["h"].asFloat();
    unsigned c = std::stoul(e["color"].asString(), nullptr, 16);
    if (index++ == highlight)
      fillRect(r, x - 3, y - 3, w + 6, h + 6, 0xffffff);
    fillRect(r, x, y, w, h, c);
  }
}
void drawInspector(SDL_Renderer *r, text::Fonts &fonts, const J &s,
                   int selected, bool paused) {
  auto label = [&](float x, float y, const std::string &str,
                   unsigned color = 0xcfcfcf, float size = 17) {
    drawLabel(r, fonts, x, y, str, color, size);
  };
  fillRect(r, 960, 0, 280, 540, 0x222222);
  drawLabel(r, fonts, 984, 20, "Adam", 0xffffff, 24, "bold");
  label(984, 62, s["title"].asString());
  label(984, 98, paused ? "Pausado" : "Rodando", 0xffcc80);
  label(984, 128, "Quadro " + std::to_string(s["frame"].asInt()));
  label(984, 176, "Entidade " + std::to_string(selected + 1), 0x999999);
  auto &e = s["entities"][selected];
  label(984, 204, e["id"].asString(), 0xffffff);
  for (int n = 0; n < 4; n++) {
    std::string k(1, "xywh"[n]);
    label(984, 238 + n * 22, k + "  " + std::to_string(e[k].asInt()));
  }
  label(984, 366, "Espaço: pausa");
  label(984, 394, "N: um passo");
  label(984, 422, "Tab: seleciona");
  label(984, 450, "Setas: editam");
  label(984, 478, "F12: captura");
  label(984, 512, SDL_GetRendererName(r), 0x999999, 12);
}
} // namespace adam
