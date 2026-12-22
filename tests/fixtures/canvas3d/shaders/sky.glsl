#version 300 es
uniform vec2 uResolution;
uniform float uTime;
uniform vec4 uParams;
void main() {
  vec2 uv = gl_FragCoord.xy / uResolution;
  gl_FragColor = vec4(uv.x * uParams.x, uv.y * 0.4, 0.5 + 0.2 * sin(uTime), 1.0);
}
