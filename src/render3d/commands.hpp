#pragma once
#include "canvas.hpp"
#include "core/lua.hpp"
#include <SDL3/SDL_opengl.h>
#include <glm/glm.hpp>

// Comandos gfx.* do draw.lua 3D, um arquivo por assunto.
namespace adam::three::gfx {
// Argumentos comuns a todos os comandos.
float num(lua_State *l, int i);
V vec(lua_State *l, int i);
unsigned rgb(lua_State *l, int i);
void tint(unsigned color, float light = 1);
Display &screen(lua_State *l);
Canvas3D::Assets &store(lua_State *l);
// Nome de recurso sem pasta, com a extensão garantida.
std::string plain(lua_State *l, int i, const char *extension);
extern const V sun;
// Cor de um vértice: lisa com normal sob gfx.light, pré-iluminada sem.
void shade(lua_State *l, unsigned color, V normal, float legacy);

// shapes.cpp
int push(lua_State *);
int pop(lua_State *);
int translate(lua_State *);
int rotate(lua_State *);
int mesh(lua_State *);
int blend(lua_State *);
int bloom(lua_State *);
int camera(lua_State *l);
int line(lua_State *l);
int box(lua_State *l);
int ball(lua_State *l);
int cylinder(lua_State *l);
int plane(lua_State *l);
int billboard(lua_State *l);
int light(lua_State *l);
// models.cpp
int model(lua_State *l);
// shaders.cpp
int shader(lua_State *l);
// screen.cpp: estado e desenho 2D
int gradient(lua_State *l);
int alpha(lua_State *l);
int fog(lua_State *l);
int disc(lua_State *l);
int rect(lua_State *l);
int overlay(lua_State *l);
} // namespace adam::three::gfx
