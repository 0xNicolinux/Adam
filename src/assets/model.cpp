#include "model.hpp"
#include "core/json.hpp"
#define CGLTF_IMPLEMENTATION
#include "cgltf.h"
#include <fstream>
#include <algorithm>
#include <glm/gtc/type_ptr.hpp>
namespace adam::models {
using namespace glm;
Model::Model(const std::filesystem::path &path) {
  cgltf_options options{};
  cgltf_data *raw = nullptr;
  const auto name = path.string();
  check(cgltf_parse_file(&options, name.c_str(), &raw) == cgltf_result_success,
        "cannot parse " + name);
  std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data(raw, cgltf_free);
  for (size_t n = 0; n < raw->buffers_count; n++) {
    auto uri = raw->buffers[n].uri;
    if (uri && !std::string_view(uri).starts_with("data:"))
      check(std::filesystem::path(uri).filename() == uri &&
                std::string_view(uri).find('%') == std::string_view::npos,
            "buffer must be local");
  }
  check(cgltf_load_buffers(&options, raw, name.c_str()) ==
                cgltf_result_success &&
            cgltf_validate(raw) == cgltf_result_success,
        "invalid buffers: " + name);
  for (size_t i = 0; i < raw->nodes_count; i++) {
    auto *node = raw->nodes + i;
    if (!node->mesh)
      continue;
    if (raw->scene) {
      auto root = node;
      while (root->parent)
        root = root->parent;
      bool active = false;
      for (size_t n = 0; n < raw->scene->nodes_count; n++)
        if (raw->scene->nodes[n] == root)
          active = true;
      if (!active)
        continue;
    }
    mat4 world;
    cgltf_node_transform_world(node, value_ptr(world));
    auto normal = transpose(inverse(mat3(world)));
    for (size_t j = 0; j < node->mesh->primitives_count; j++) {
      auto &p = node->mesh->primitives[j];
      if (p.type != cgltf_primitive_type_triangles)
        continue;
      auto attr = [&](cgltf_attribute_type type) {
        return cgltf_find_accessor(&p, type, 0);
      };
      auto pos = attr(cgltf_attribute_type_position),
           norm = attr(cgltf_attribute_type_normal),
           uv = attr(cgltf_attribute_type_texcoord);
      check(pos && pos->type == cgltf_type_vec3 &&
                !p.has_draco_mesh_compression,
            "unsupported primitive");
      size_t count = p.indices ? p.indices->count : pos->count;
      check(count % 3 == 0 && count <= 6000000 &&
                triangles + count / 3 <= 2000000,
            "invalid triangle budget");
      auto &part = parts.emplace_back();
      if (p.material && p.material->has_pbr_metallic_roughness) {
        auto &mat = p.material->pbr_metallic_roughness;
        part.color = make_vec4(mat.base_color_factor);
        auto *t = mat.base_color_texture.texture;
        if (t && t->image) {
          auto *image = t->image;
          if (auto v = image->buffer_view) {
            auto b = cgltf_buffer_view_data(v);
            check(b && v->size <= 32000000, "invalid image");
            part.png.assign(b, b + v->size);
          } else if (image->uri) {
            std::filesystem::path file = image->uri;
            check(file.is_relative() && (file.extension()==".png" || file.extension()==".jpg" || file.extension()==".jpeg") && std::find(file.begin(),file.end(),"..")==file.end(),
                  "only local PNG or JPG textures");
            std::ifstream in(path.parent_path() / file, std::ios::binary);
            check(in.good(), "missing texture " + file.string());
            part.png.assign(std::istreambuf_iterator<char>(in), {});
          }
        }
      }
      part.vertices.resize(count);
      for (size_t k = 0; k < count; k++) {
        auto index = p.indices ? cgltf_accessor_read_index(p.indices, k) : k;
        auto &v = part.vertices[k];
        check(index < pos->count && cgltf_accessor_read_float(
                                        pos, index, value_ptr(v.position), 3),
              "bad vertex");
        v.position = vec3(world * vec4(v.position, 1));
        low = min(low, v.position);
        high = max(high, v.position);
        if (norm) {
          check(cgltf_accessor_read_float(norm, index, value_ptr(v.normal), 3),
                "bad normal");
          v.normal = normalize(normal * v.normal);
        } else if (k % 3 == 2) {
          auto &a = part.vertices[k - 2];
          auto &b = part.vertices[k - 1];
          a.normal = b.normal = v.normal = normalize(
              cross(b.position - a.position, v.position - a.position));
        }
        if (uv)
          check(cgltf_accessor_read_float(uv, index, value_ptr(v.uv), 2),
                "bad uv");
        else
          v.uv = {0, 0};
      }
      triangles += count / 3;
    }
  }
  check(triangles > 0, "model has no triangles: " + name);
}
} // namespace adam::models
