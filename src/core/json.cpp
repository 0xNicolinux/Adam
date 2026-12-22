#include "json.hpp"
#include <fstream>
#include <istream>
#include <stdexcept>

namespace adam {
void check(bool ok, std::string message) {
  if (!ok)
    throw std::runtime_error(message);
}
J parse(std::istream &in) {
  J v;
  std::string err;
  Json::CharReaderBuilder b;
  b["failIfExtra"] = true;
  bool ok = Json::parseFromStream(b, in, &v, &err);
  check(ok, err);
  return v;
}
J parseFile(const std::string &path) {
  std::ifstream in(path);
  check(in.good(), "não foi possível abrir " + path);
  try {
    return parse(in);
  } catch (const std::exception &e) {
    throw std::runtime_error("JSON inválido em " + path + ":\n" + e.what());
  }
}
std::string dump(const J &v) {
  Json::StreamWriterBuilder b;
  b["indentation"] = "";
  return Json::writeString(b, v);
}
} // namespace adam
