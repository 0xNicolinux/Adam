#include "commands.hpp"
#include "gl.hpp"
#include <algorithm>
#include <fstream>

namespace adam::three::gfx {
static unsigned compile(lua_State *l, const std::string &name,
                        bool bloom = false) {
  auto &a = store(l);
  auto found = a.programs.find(name);
  if (found != a.programs.end())
    return found->second;
  std::string source;
  if (bloom)
    source = R"glsl(#version 330 compatibility
uniform sampler2D scene;
uniform vec2 adamOrigin,uResolution;
uniform vec4 uParams;
void main(){
 vec2 uv=(gl_FragCoord.xy-adamOrigin)/uResolution;
 vec3 halo=vec3(0);
 for(int y=-2;y<=2;++y)for(int x=-2;x<=2;++x){
  vec2 offset=vec2(x,y);
  vec3 c=textureLod(scene,uv+offset*uParams.z/uResolution,1.0).rgb;
  halo+=c*smoothstep(uParams.y,uParams.y+.1,max(c.r,max(c.g,c.b)))*exp(-.36*dot(offset,offset));
 }
 gl_FragColor=vec4(halo*uParams.x/8.2,0);
})glsl";
  else {
    std::ifstream in(a.root / "shaders" / name);
    if (!in)
      luaL_error(l, "missing shaders/%s", name.c_str());
    // Aceita GLSL ES 3.00 (Shadertoy adaptado, glsl-studies): troca o
    // cabeçalho.
    source = "#version 330 compatibility\n"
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
static int effect(lua_State *l, bool bloom) {
  auto name = bloom ? std::string("@bloom") : plain(l, 1, ".glsl");
  float time = luaL_optnumber(l, 2, 0);
  float p[4];
  for (int k = 0; k < 4; k++)
    p[k] = luaL_optnumber(l, 3 + k, 0);
  if (store(l).lighting.shadowPass)
    return 0;
  if (bloom) {
    p[0] = std::clamp(float(luaL_optnumber(l, 1, 1)), 0.f, 4.f);
    p[1] = std::clamp(float(luaL_optnumber(l, 2, .75)), 0.f, .99f);
    p[2] = std::clamp(float(luaL_optnumber(l, 3, 3)), .5f, 12.f);
  }
  unsigned program = compile(l, name, bloom);
  Unlit unlit(store(l).lighting);
  ADAM_GL(PFNGLUSEPROGRAMPROC, glUseProgram);
  ADAM_GL(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation);
  ADAM_GL(PFNGLUNIFORM1FPROC, glUniform1f);
  ADAM_GL(PFNGLUNIFORM2FPROC, glUniform2f);
  ADAM_GL(PFNGLUNIFORM4FPROC, glUniform4f);
  int view[4];
  glGetIntegerv(GL_VIEWPORT, view);
  if (bloom) {
    ADAM_GL(PFNGLGENERATEMIPMAPPROC, glGenerateMipmap);
    glPushAttrib(GL_TEXTURE_BIT | GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT);
    auto &tex = store(l).bloomTexture;
    if (!tex)
      glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 1);
    glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, view[0], view[1], view[2],
                     view[3], 0);
    glGenerateMipmap_(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
  }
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
  if (bloom)
    glPopAttrib();
  return 0;
}
int shader(lua_State *l) { return effect(l, false); }
int bloom(lua_State *l) { return effect(l, true); }
} // namespace adam::three::gfx
