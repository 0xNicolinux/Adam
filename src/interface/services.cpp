#include "interface/services.hpp"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Log.h>
#include <RmlUi/Core/Types.h>

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <utility>

namespace adam {

void Desk::tell(double seconds) {
  time_ += std::max(seconds - last_, 0.0);
  last_ = seconds;
}

bool Desk::LogMessage(Rml::Log::Type type, const Rml::String& message) {
  if (type == Rml::Log::LT_ERROR || type == Rml::Log::LT_ASSERT || type == Rml::Log::LT_WARNING) {
    fail({"interface: " + message});
  }
  return true;
}

int Desk::TranslateString(Rml::String& out, const Rml::String& text) {
  std::optional<std::string> missing;
  out = translator_.translate(text, missing);
  if (missing) {
    fail({std::format("falta o texto {}", *missing), std::format("texts/{}.luau", translator_.language())});
  }
  return out == text ? 0 : 1;
}

void Desk::JoinPath(Rml::String& out, const Rml::String& document, const Rml::String& path) {
  if (path.starts_with("still:") || path.starts_with("kept:")) {
    out = path;
    return;
  }
  if (path.starts_with('/')) {
    out = path.substr(1);
    return;
  }
  const auto folder = std::filesystem::path(document).parent_path();
  out = (folder / path).lexically_normal().generic_string();
}

Rml::FileHandle Files::Open(const Rml::String& path) {
  names_.insert(path);
  auto text = read_(path);
  if (text) return opened_.add({.text = *std::move(text)});
  desk_.fail(text.error());
  return 0;
}

std::size_t Files::Read(void* buffer, std::size_t size, Rml::FileHandle file) {
  Opened& from = opened_.at(file);
  const std::size_t count = std::min(size, from.text.size() - from.at);
  std::memcpy(buffer, from.text.data() + from.at, count);
  from.at += count;
  return count;
}

bool Files::Seek(Rml::FileHandle file, long offset, int origin) {
  Opened& in = opened_.at(file);
  const auto size = static_cast<long>(in.text.size());
  const long from = origin == SEEK_SET ? 0 : origin == SEEK_END ? size : static_cast<long>(in.at);
  if (from + offset < 0 || from + offset > size) return false;
  in.at = static_cast<std::size_t>(from + offset);
  return true;
}

}  // namespace adam
