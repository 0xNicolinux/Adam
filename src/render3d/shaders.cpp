#include "commands.hpp"
#include "gl.hpp"
#include <fstream>

namespace adam::three::gfx {
static unsigned compile(lua_State *l, const std::string &name) {
  auto &a = store(l);
  auto found = a.programs.find(name);
  if (found != a.programs.end())
    return found->second;
  std::ifstream in(a.root / "shaders" / name);
  if (!in)
    luaL_error(l, "missing shaders/%s", name.c_str());
  // Aceita GLSL ES 3.00 (Shadertoy adaptado, glsl-studies): troca o cabeçalho.
  std::string source = "#version 330 compatibility\n"
                       "uniform vec2 adamOrigin;\n"
                       "#define adam_FragCoord "
                       "vec4(gl_FragCoord.xy-adamOrigin,gl_FragCoord.zw)\n";
  for (std::string row; std::getline(in, row);) {
    if (row.starts_with("#version"))
      row.clear();
    for (size_t at; (at = row.find("gl_FragCoord")) != std::string::npos;)
      row.replace(at, 12, "adam_FragCoord");
    source += row + "\n";
  }
  ADAM_GL(PFNGLCREATESHADERPROC, glCreateShader);
  ADAM_GL(PFNGLSHADERSOURCEPROC, glShaderSource);
  ADAM_GL(PFNGLCOMPILESHADERPROC, glCompileShader);
  ADAM_GL(PFNGLGETSHADERIVPROC, glGetShaderiv);
  ADAM_GL(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog);
  ADAM_GL(PFNGLDELETESHADERPROC, glDeleteShader);
  ADAM_GL(PFNGLCREATEPROGRAMPROC, glCreateProgram);
  ADAM_GL(PFNGLATTACHSHADERPROC, glAttachShader);
  ADAM_GL(PFNGLLINKPROGRAMPROC, glLinkProgram);
  ADAM_GL(PFNGLGETPROGRAMIVPROC, glGetProgramiv);
  ADAM_GL(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog);
  unsigned shader = glCreateShader_(GL_FRAGMENT_SHADER);
  const char *text = source.c_str();
  glShaderSource_(shader, 1, &text, nullptr);
  glCompileShader_(shader);
  int ok = 0;
  char log[1024]{};
  glGetShaderiv_(shader, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    glGetShaderInfoLog_(shader, sizeof log, nullptr, log);
    glDeleteShader_(shader);
    luaL_error(l, "shaders/%s: %s", name.c_str(), log);
  }
  unsigned program = glCreateProgram_();
  glAttachShader_(program, shader);
  glLinkProgram_(program);
  glDeleteShader_(shader);
  glGetProgramiv_(program, GL_LINK_STATUS, &ok);
  if (!ok) {
    glGetProgramInfoLog_(program, sizeof log, nullptr, log);
    luaL_error(l, "shaders/%s: %s", name.c_str(), log);
  }
  return a.programs[name] = program;
}
// shader(nome [, tempo, a,b,c,d]) preenche a tela com shaders/nome.glsl.
// Uniforms: uResolution, uTime, uParams (vec4). Chame antes da geometria.
int shader(lua_State *l) {
  auto name = plain(l, 1, ".glsl");
  float time = luaL_optnumber(l, 2, 0);
  float p[4];
  for (int k = 0; k < 4; k++)
    p[k] = luaL_optnumber(l, 3 + k, 0);
  if (store(l).lighting.shadowPass)
    return 0;
  unsigned program = compile(l, name);
  Unlit unlit(store(l).lighting);
  ADAM_GL(PFNGLUSEPROGRAMPROC, glUseProgram);
  ADAM_GL(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation);
  ADAM_GL(PFNGLUNIFORM1FPROC, glUniform1f);
  ADAM_GL(PFNGLUNIFORM2FPROC, glUniform2f);
  ADAM_GL(PFNGLUNIFORM4FPROC, glUniform4f);
  int view[4];
  glGetIntegerv(GL_VIEWPORT, view);
  glUseProgram_(program);
  auto at = [&](const char *u) { return glGetUniformLocation_(program, u); };
  glUniform2f_(at("adamOrigin"), view[0], view[1]);
  glUniform2f_(at("uResolution"), view[2], view[3]);
  glUniform1f_(at("uTime"), time);
  glUniform4f_(at("uParams"), p[0], p[1], p[2], p[3]);
  glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT);
  glDisable(GL_DEPTH_TEST);
  glMatrixMode(GL_PROJECTION);
  glPushMatrix();
  glLoadIdentity();
  glMatrixMode(GL_MODELVIEW);
  glPushMatrix();
  glLoadIdentity();
  glRectf(-1, -1, 1, 1);
  glPopMatrix();
  glMatrixMode(GL_PROJECTION);
  glPopMatrix();
  glMatrixMode(GL_MODELVIEW);
  glPopAttrib();
  glUseProgram_(0);
  return 0;
}
} // namespace adam::three::gfx
