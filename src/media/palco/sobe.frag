#version 450
layout(set = 2, binding = 0) uniform sampler2D src;
layout(std140, set = 3, binding = 0) uniform Pass { vec4 p; } P;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
void main() {
  vec2 r = P.p.x / vec2(textureSize(src, 0));
  vec3 c = texture(src, uv).rgb * 4.0;
  c += (texture(src, uv + vec2(-r.x, 0)).rgb + texture(src, uv + vec2(r.x, 0)).rgb + texture(src, uv + vec2(0, -r.y)).rgb + texture(src, uv + vec2(0, r.y)).rgb) * 2.0;
  c += texture(src, uv - r).rgb + texture(src, uv + r).rgb + texture(src, uv + vec2(-r.x, r.y)).rgb + texture(src, uv + vec2(r.x, -r.y)).rgb;
  color = vec4(c / 16.0, P.p.y);
}
