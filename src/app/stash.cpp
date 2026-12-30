#include "app/stash.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <system_error>

#include "app/files.hpp"
#include "app/folder.hpp"
#include "base/asset.hpp"

namespace adam {
namespace {

std::filesystem::path placeOf(const Folder& folder, const std::string& kind, std::string name) {
  std::ranges::replace(name, '/', '+');
  return folder.path() / ".adam" / kind / pathOf(name);
}

}  // namespace

std::optional<std::string> stashed(const Folder& folder, const std::string& kind, const std::string& name,
                                   std::optional<std::uint64_t> key) {
  auto bytes = readFile(placeOf(folder, kind, name), name);
  std::uint64_t old = 0;
  if (!bytes || bytes->size() <= sizeof(old)) return std::nullopt;
  std::memcpy(&old, bytes->data(), sizeof(old));
  if (key && *key != old) return std::nullopt;
  return bytes->substr(sizeof(old));
}

void stash(const Folder& folder, const std::string& kind, const std::string& name, std::uint64_t key,
           std::span<const std::byte> bytes) {
  const std::filesystem::path place = placeOf(folder, kind, name);
  std::error_code code;
  std::filesystem::create_directories(place.parent_path(), code);
  std::string all(sizeof(key) + bytes.size(), '\0');
  std::memcpy(all.data(), &key, sizeof(key));
  if (!bytes.empty()) std::memcpy(&all[sizeof(key)], bytes.data(), bytes.size());
  if (!writeFile(place, name, std::as_bytes(std::span(all)))) std::filesystem::remove(place, code);
}

Stash stashFor(const Folder& folder, const std::string& kind) {
  return {
      .find = [&folder, kind](const std::string& name,
                              std::uint64_t key) { return stashed(folder, kind, name, key); },
      .keep = [&folder, kind](const std::string& name, std::uint64_t key,
                              std::span<const std::byte> bytes) { stash(folder, kind, name, key, bytes); }};
}

}  // namespace adam
