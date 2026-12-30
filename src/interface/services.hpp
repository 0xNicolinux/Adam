#pragma once
#include <RmlUi/Core/FileInterface.h>
#include <RmlUi/Core/Log.h>
#include <RmlUi/Core/SystemInterface.h>
#include <RmlUi/Core/Types.h>

#include <cstddef>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "base/asset.hpp"
#include "base/error.hpp"
#include "interface/shelf.hpp"
#include "interface/translator.hpp"

namespace adam {

// O que o RmlUi pede ao sistema: a hora, onde reclamar e o caminho dos arquivos.
class Desk final : public Rml::SystemInterface {
 public:
  // A hora é a do jogo, para uma animação sair igual em toda captura. Ela nunca volta.
  void tell(double seconds);
  double GetElapsedTime() override { return time_; }

  // Um aviso do RmlUi quase sempre é um erro de digitação no documento: aqui, todo aviso é erro.
  bool LogMessage(Rml::Log::Type type, const Rml::String& message) override;
  void fail(Error error) {
    if (!error_) error_ = std::move(error);
  }
  // O primeiro erro desde a última vez.
  [[nodiscard]] std::optional<Error> takeError() { return std::exchange(error_, std::nullopt); }

  int TranslateString(Rml::String& out, const Rml::String& text) override;
  [[nodiscard]] Translator& translator() { return translator_; }

  // Um caminho em um documento é em relação à pasta dele; com / no começo, à do jogo.
  void JoinPath(Rml::String& out, const Rml::String& document, const Rml::String& path) override;

 private:
  Translator translator_;
  double time_ = 0, last_ = 0;
  std::optional<Error> error_;
};

// Os arquivos do RmlUi vêm da pasta do jogo.
class Files final : public Rml::FileInterface {
 public:
  Files(ReadAsset read, Desk& desk) : read_(std::move(read)), desk_(desk) {}
  // Se o arquivo já foi pedido.
  [[nodiscard]] bool uses(const std::string& name) const { return names_.contains(name); }

  Rml::FileHandle Open(const Rml::String& path) override;
  void Close(Rml::FileHandle file) override { opened_.erase(file); }
  std::size_t Read(void* buffer, std::size_t size, Rml::FileHandle file) override;
  bool Seek(Rml::FileHandle file, long offset, int origin) override;
  std::size_t Tell(Rml::FileHandle file) override { return opened_.at(file).at; }

 private:
  struct Opened {
    std::string text;
    std::size_t at = 0;
  };
  ReadAsset read_;
  Desk& desk_;
  Shelf<Opened> opened_;
  std::set<std::string> names_;
};

}  // namespace adam
