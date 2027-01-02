#include "app/keeper.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <future>
#include <span>
#include <string>
#include <system_error>
#include <utility>

#include "app/files.hpp"
#include "app/picture.hpp"
#include "base/error.hpp"
#include "base/png.hpp"
#include "estado/world.hpp"
#include "interface/interface.hpp"
#include "jogo/controls.hpp"
#include "jogo/game.hpp"
#include "jogo/player.hpp"
#include "plataforma/buttons.hpp"

namespace adam {

namespace fs = std::filesystem;

Result<Keeper> Keeper::open(const std::string& folder) {
  Keeper out;
  if (folder.empty()) return out;
  std::error_code code;
  fs::create_directories(pathOf(folder), code);
  if (code) return std::unexpected(Error{"não consegui criar a pasta", folder});
  const fs::path path = pathOf(folder) / "player.json";
  out.file_ = folder + "/player.json";
  out.folder_ = folder;
  if (!fs::exists(path, code)) return out;
  const auto text = readFile(path, out.file_);
  if (!text) return std::unexpected(text.error());
  auto data = readPlayer(out.file_, *text);
  if (data) {
    out.data_ = *std::move(data);
    out.written_ = *text;
  } else {
    // O jogo abre mesmo assim, e o arquivo fica ao lado para quem quiser consertar.
    std::fprintf(stderr, "erro: %s\n", data.error().text().c_str());
    fs::rename(path, pathOf(folder) / "player.estragado.json", code);
  }
  return out;
}

Result<void> Keeper::save(const World& world) {
  for (Photo& photo : std::exchange(photos_, {})) {
    if (auto done = photo.writing.get(); !done) return done;
  }
  if (auto done = finish(); !done) return done;
  if (auto done = saveSoon(world); !done) return done;
  return finish();
}

Result<void> Keeper::saveSoon(const World& world) {
  if (file_.empty()) return {};
  if (writing_.valid() && writing_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return {};
  if (auto done = finish(); !done) return done;
  collectPlayer(world, data_);
  std::string text = writePlayer(data_);
  if (text == written_) return {};
  written_ = text;
  writing_ = std::async(std::launch::async, [file = file_, text = std::move(text)] {
    return writeFile(pathOf(file), file, std::as_bytes(std::span(text)));
  });
  return {};
}

Result<void> Keeper::note(const std::string& text) const {
  if (folder_.empty()) return {};
  return writeFile(pathOf(folder_) / "queda.txt", "queda.txt", std::as_bytes(std::span(text)));
}

Result<void> Keeper::keepStills(Picture& picture) {
  if (folder_.empty()) return {};
  const auto fileOf = [](const std::string& name) { return "fotos/" + name + ".png"; };
  if (!reads_) {
    reads_ = true;
    picture.screens().readStills([folder = folder_, fileOf](const std::string& name) {
      return readFile(pathOf(folder) / pathOf(fileOf(name)), fileOf(name));
    });
  }
  for (auto photo = photos_.begin(); photo != photos_.end();) {
    if (photo->writing.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
      ++photo;
      continue;
    }
    const auto done = photo->writing.get();
    const std::string name = std::exchange(photo->name, {});
    photo = photos_.erase(photo);
    if (!done) return done;
    if (auto shown = picture.renew("kept:" + name); !shown) return shown;
  }
  for (TakenStill& taken : picture.screens().takeStills()) {
    if (auto done = makeFolder(folder_ + "/fotos"); !done) return done;
    // Duas com o mesmo nome: a segunda não pode chegar antes.
    const auto same = std::ranges::find(photos_, taken.name, &Photo::name);
    if (same != photos_.end()) same->writing.wait();
    photos_.push_back(
        {.name = taken.name,
         .writing = std::async(std::launch::async,
                               [path = pathOf(folder_) / pathOf(fileOf(taken.name)),
                                name = fileOf(taken.name), image = std::move(taken.image)]() -> Result<void> {
                                 const auto png = writePng(image);
                                 if (!png) return std::unexpected(png.error());
                                 return writeFile(path, name, *png);
                               })});
  }
  return {};
}

// Espera a gravação que está no meio.
Result<void> Keeper::finish() {
  if (!writing_.valid()) return {};
  auto done = writing_.get();
  if (!done) written_.clear();
  return done;
}

void Keeper::applyButtons(Game& game) const {
  for (const auto& [action, buttons] : data_.buttons) {
    auto* const target = buttonsOf(game.controls(), action);
    if (target != nullptr && std::ranges::all_of(buttons, Buttons::known)) *target = buttons;
  }
}

void Keeper::rebind(Game& game, const std::string& action, const std::string& button) {
  adam::rebind(game.controls(), action, button);
  // A troca também pode ter mexido em outra ação.
  data_.buttons.clear();
  for (const auto& [name, control] : game.controls()) {
    if (control.number) {
      data_.buttons[name + "-"] = control.minus;
      data_.buttons[name + "+"] = control.plus;
    } else {
      data_.buttons[name] = control.press;
    }
  }
}

}  // namespace adam
