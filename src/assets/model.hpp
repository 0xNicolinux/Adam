#pragma once
#include <filesystem>
#include <glm/glm.hpp>
#include <vector>
namespace adam::models {
struct Vertex {
  glm::vec3 position, normal;
  glm::vec2 uv;
};
struct Part {
  std::vector<Vertex> vertices;
  glm::vec4 color{1};
  std::vector<unsigned char> png;
};
struct Model {
  std::vector<Part> parts;
  glm::vec3 low{1e30f}, high{-1e30f};
  size_t triangles = 0;
  explicit Model(const std::filesystem::path &path);
};
} // namespace adam::models
