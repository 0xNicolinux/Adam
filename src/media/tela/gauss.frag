#version 450
// Um sentido do desfoque gaussiano. Cada leitura filtrada cobre dois pixels.
layout(location = 0) in vec4 tint;
layout(location = 1) in vec2 uv;
layout(location = 0) out vec4 color;
layout(set = 2, binding = 0) uniform sampler2D image;
layout(set = 3, binding = 0) uniform U { vec4 how; }; // sentido em pixels, sigma

void main() {
  vec2 step = how.xy / vec2(textureSize(image, 0));
  float k = -.5 / (how.z * how.z), total = 1.;
  vec4 sum = textureLod(image, uv, 0.);
  int reach = int(ceil(how.z * 3.));
  for (int n = 1; n <= reach; n += 2) {
    float a = exp(k * float(n * n)), b = exp(k * float((n + 1) * (n + 1))), w = a + b, at = float(n) + b / w;
    sum += w * (textureLod(image, uv + step * at, 0.) + textureLod(image, uv - step * at, 0.));
    total += 2. * w;
  }
  color = sum / total;
}
