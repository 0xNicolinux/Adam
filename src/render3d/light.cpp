#include "light.hpp"
#include "gl.hpp"
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace adam::three {
namespace {
const char *vertexSource = R"(#version 120
uniform mat4 uShadow;
varying vec3 vNormal;
varying vec4 vShadow;
void main() {
  vec4 eye = gl_ModelViewMatrix * gl_Vertex;
  vNormal = gl_NormalMatrix * gl_Normal;
  vShadow = uShadow * eye;
  gl_FrontColor = gl_Color;
  gl_BackColor = gl_Color;
  gl_TexCoord[0] = gl_MultiTexCoord0;
  gl_FogFragCoord = -eye.z;
  gl_Position = ftransform();
})";
const char *fragmentSource = R"(#version 120
uniform sampler2D uTexture;
uniform sampler2DShadow uMap;
uniform vec3 uLight, uSun, uAmbient;
uniform float uStrength, uTexel;
uniform bool uTextured, uShadows, uFog;
varying vec3 vNormal;
varying vec4 vShadow;
float lit(float ndl) {
  if (!uShadows) return 1.0;
  vec3 p = vShadow.xyz / vShadow.w;
  if (p.x < 0.0 || p.x > 1.0 || p.y < 0.0 || p.y > 1.0 || p.z > 1.0)
    return 1.0;
  p.z -= mix(0.004, 0.0008, ndl);
  float sum = 0.0;
  for (int x = -1; x <= 1; x++)
    for (int y = -1; y <= 1; y++)
      sum += shadow2D(uMap, p + vec3(float(x), float(y), 0.0) * uTexel).r;
  return mix(1.0, sum / 9.0, uStrength);
}
void main() {
  vec4 base = gl_Color;
  if (uTextured) base *= texture2D(uTexture, gl_TexCoord[0].xy);
  float ndl = max(dot(normalize(vNormal), uLight), 0.0);
  vec3 rgb = base.rgb * (uAmbient + uSun * ndl * lit(ndl));
  if (uFog) {
    float f = clamp((gl_Fog.end - gl_FogFragCoord) * gl_Fog.scale, 0.0, 1.0);
    rgb = mix(gl_Fog.color.rgb, rgb, f);
  }
  gl_FragColor = vec4(rgb, base.a);
})";
unsigned stage(GLenum kind, const char *source) {
  ADAM_GL(PFNGLCREATESHADERPROC, glCreateShader);
  ADAM_GL(PFNGLSHADERSOURCEPROC, glShaderSource);
  ADAM_GL(PFNGLCOMPILESHADERPROC, glCompileShader);
  ADAM_GL(PFNGLGETSHADERIVPROC, glGetShaderiv);
  ADAM_GL(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog);
  unsigned shader = glCreateShader_(kind);
  glShaderSource_(shader, 1, &source, nullptr);
  glCompileShader_(shader);
  int ok = 0;
  glGetShaderiv_(shader, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[1024]{};
    glGetShaderInfoLog_(shader, sizeof log, nullptr, log);
    throw std::runtime_error(std::string("light shader: ") + log);
  }
  return shader;
}
} // namespace

V defaultSun() { return glm::normalize(V(-.42, .78, .46)); }

bool Light::sameShadow(const Light &o) const {
  return o.shadows && glm::dot(direction, o.direction) > .9999f &&
         area == o.area && size == o.size && hasCenter == o.hasCenter &&
         (!hasCenter || center == o.center);
}

void Lighting::build() {
  if (program)
    return;
  ADAM_GL(PFNGLCREATEPROGRAMPROC, glCreateProgram);
  ADAM_GL(PFNGLATTACHSHADERPROC, glAttachShader);
  ADAM_GL(PFNGLLINKPROGRAMPROC, glLinkProgram);
  ADAM_GL(PFNGLGETPROGRAMIVPROC, glGetProgramiv);
  ADAM_GL(PFNGLDELETESHADERPROC, glDeleteShader);
  unsigned v = stage(GL_VERTEX_SHADER, vertexSource),
           f = stage(GL_FRAGMENT_SHADER, fragmentSource);
  program = glCreateProgram_();
  glAttachShader_(program, v);
  glAttachShader_(program, f);
  glLinkProgram_(program);
  glDeleteShader_(v);
  glDeleteShader_(f);
  int ok = 0;
  glGetProgramiv_(program, GL_LINK_STATUS, &ok);
  if (!ok)
    throw std::runtime_error("light shader did not link");
}
int Lighting::at(const char *name) {
  ADAM_GL(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation);
  return glGetUniformLocation_(program, name);
}
void Lighting::apply() {
  if (!active)
    return;
  ADAM_GL(PFNGLUNIFORM1IPROC, glUniform1i);
  ADAM_GL(PFNGLUNIFORM1FPROC, glUniform1f);
  ADAM_GL(PFNGLUNIFORM3FVPROC, glUniform3fv);
  ADAM_GL(PFNGLUNIFORMMATRIX4FVPROC, glUniformMatrix4fv);
  V direction = glm::normalize(glm::mat3(view) * light.direction),
    sun = light.color * light.intensity,
    ambient = light.ambient * light.ambientLevel;
  glUniform3fv_(at("uLight"), 1, &direction.x);
  glUniform3fv_(at("uSun"), 1, &sun.x);
  glUniform3fv_(at("uAmbient"), 1, &ambient.x);
  bool shadows = light.shadows && mapped;
  glm::mat4 bias = glm::translate(glm::mat4(1), V(.5f)) *
                   glm::scale(glm::mat4(1), V(.5f));
  glm::mat4 matrix = bias * lightClip * glm::inverse(view);
  glUniformMatrix4fv_(at("uShadow"), 1, GL_FALSE, glm::value_ptr(matrix));
  glUniform1i_(at("uTexture"), 0);
  glUniform1i_(at("uMap"), 1);
  glUniform1i_(at("uShadows"), shadows);
  glUniform1f_(at("uStrength"), light.strength);
  glUniform1f_(at("uTexel"), depthSize ? 1.f / depthSize : 0);
  glUniform1i_(at("uTextured"), 0);
  glUniform1i_(at("uFog"), foggy);
}
void Lighting::activate() {
  if (shadowPass)
    return;
  build();
  ADAM_GL(PFNGLUSEPROGRAMPROC, glUseProgram);
  ADAM_GL(PFNGLACTIVETEXTUREPROC, glActiveTexture);
  glUseProgram_(program);
  active = true;
  if (depth) {
    glActiveTexture_(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, depth);
    glActiveTexture_(GL_TEXTURE0);
  }
  apply();
}
void Lighting::deactivate() {
  if (!active)
    return;
  ADAM_GL(PFNGLUSEPROGRAMPROC, glUseProgram);
  glUseProgram_(0);
  active = false;
}
void Lighting::textured(bool on) {
  if (!active)
    return;
  ADAM_GL(PFNGLUNIFORM1IPROC, glUniform1i);
  glUniform1i_(at("uTextured"), on);
}
void Lighting::fog(bool on) {
  foggy = on;
  if (!active)
    return;
  ADAM_GL(PFNGLUNIFORM1IPROC, glUniform1i);
  glUniform1i_(at("uFog"), on);
}
void Lighting::receive(bool on) {
  if (!active)
    return;
  ADAM_GL(PFNGLUNIFORM1IPROC, glUniform1i);
  glUniform1i_(at("uShadows"), on && light.shadows && mapped);
}
void Lighting::camera(const glm::mat4 &modelview, V target) {
  if (!shadowPass) {
    view = modelview;
    if (light.custom)
      activate();
    return;
  }
  // Passo de sombra: troca a câmera pelo ponto de vista da luz.
  V center = light.hasCenter ? light.center : target;
  V up = std::abs(light.direction.y) > .99f ? V(0, 0, 1) : V(0, 1, 0);
  float half = light.area / 2;
  glm::mat4 projection =
      glm::ortho(-half, half, -half, half, .1f, light.area * 4);
  glm::mat4 from =
      glm::lookAt(center + light.direction * light.area * 2.f, center, up);
  if (!mapped)
    lightClip = projection * from;
  mapped = true;
  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  glMatrixMode(GL_MODELVIEW);
  glLoadMatrixf(glm::value_ptr(lightClip));
}
void Lighting::beginShadow(const Light &from) {
  ADAM_GL(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers);
  ADAM_GL(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer);
  ADAM_GL(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D);
  ADAM_GL(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus);
  ADAM_GL(PFNGLACTIVETEXTUREPROC, glActiveTexture);
  deactivate();
  glActiveTexture_(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, 0);
  glActiveTexture_(GL_TEXTURE0);
  light = from;
  shadowPass = true;
  mapped = false;
  if (depth && depthSize != light.size) {
    glDeleteTextures(1, &depth);
    depth = 0;
  }
  if (!fbo)
    glGenFramebuffers_(1, &fbo);
  glBindFramebuffer_(GL_FRAMEBUFFER, fbo);
  if (!depth) {
    depthSize = light.size;
    glGenTextures(1, &depth);
    glBindTexture(GL_TEXTURE_2D, depth);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, depthSize, depthSize,
                 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE,
                    GL_COMPARE_R_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glFramebufferTexture2D_(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D,
                            depth, 0);
  }
  glDrawBuffer(GL_NONE);
  glReadBuffer(GL_NONE);
  if (glCheckFramebufferStatus_(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    throw std::runtime_error("shadow framebuffer incomplete");
  glViewport(0, 0, depthSize, depthSize);
  glDisable(GL_SCISSOR_TEST);
  glDepthMask(GL_TRUE);
  glClear(GL_DEPTH_BUFFER_BIT);
  glEnable(GL_POLYGON_OFFSET_FILL);
  glPolygonOffset(1.5f, 2);
}
void Lighting::endShadow() {
  // Sem soltar a textura da unidade 0, o primeiro desenho 2D depois do passe de
  // sombra (o degradê de fundo) sai preto no Mesa.
  glBindTexture(GL_TEXTURE_2D, 0);
  ADAM_GL(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer);
  glDisable(GL_POLYGON_OFFSET_FILL);
  glBindFramebuffer_(GL_FRAMEBUFFER, 0);
  shadowPass = false;
}
void Lighting::release() {
  ADAM_GL(PFNGLDELETEPROGRAMPROC, glDeleteProgram);
  ADAM_GL(PFNGLDELETEFRAMEBUFFERSPROC, glDeleteFramebuffers);
  deactivate();
  if (program)
    glDeleteProgram_(program);
  if (fbo)
    glDeleteFramebuffers_(1, &fbo);
  if (depth)
    glDeleteTextures(1, &depth);
  program = fbo = depth = 0;
}
} // namespace adam::three
