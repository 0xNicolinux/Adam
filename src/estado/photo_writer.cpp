#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <type_traits>
#include <vector>

#include "base/hash.hpp"
#include "estado/photo_format.hpp"
#include "estado/world.hpp"

namespace adam {
namespace {

void putBytes(std::vector<std::byte>& out, std::span<const std::byte> bytes) {
  out.insert(out.end(), bytes.begin(), bytes.end());
}

template <class T>
void put(std::vector<std::byte>& out, const T& value) {
  static_assert(std::is_trivially_copyable_v<T>);
  putBytes(out, std::as_bytes(std::span(&value, 1)));
}

template <class T>
void putList(std::vector<std::byte>& out, const std::vector<T>& list) {
  put(out, static_cast<std::uint32_t>(list.size()));
  putBytes(out, std::as_bytes(std::span(list)));
}

}  // namespace

std::vector<std::byte> World::photo(std::span<const std::byte> attachment) const {
  std::vector<std::byte> out(sizeof(PhotoHeader));
  const std::string& names = schema_.signature();
  put(out, static_cast<std::uint32_t>(names.size()));
  putBytes(out, std::as_bytes(std::span(names)));
  put(out, frame_);
  put(out, random_.state);
  putList(out, generations_);
  putBytes(out, std::as_bytes(std::span(masks_)));
  putList(out, free_);
  put(out, static_cast<std::uint32_t>(texts_.size()));
  for (const std::string& text : texts_) {
    put(out, static_cast<std::uint32_t>(text.size()));
    putBytes(out, std::as_bytes(std::span(text)));
  }
  for (const std::vector<std::byte>& column : columns_) putList(out, column);
  putList(out, hits_);
  put(out, static_cast<std::uint32_t>(attachment.size()));
  putBytes(out, attachment);

  const PhotoHeader header{.schema = schema_.hash(),
                           .body = hashLong(std::span(out).subspan(sizeof(PhotoHeader)))};
  std::memcpy(out.data(), &header, sizeof(header));
  return out;
}

}  // namespace adam
