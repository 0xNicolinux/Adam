// Incluído à força em cada arquivo do Luau (ver contas.cmake). Os cabeçalhos do sistema vêm antes,
// para a troca de nomes não chegar neles.
#pragma once
#include <math.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

extern "C" {
double adam_sin(double);
double adam_cos(double);
double adam_tan(double);
double adam_asin(double);
double adam_acos(double);
double adam_atan(double);
double adam_atan2(double, double);
double adam_sinh(double);
double adam_cosh(double);
double adam_tanh(double);
double adam_exp(double);
double adam_log(double);
double adam_log2(double);
double adam_log10(double);
double adam_pow(double, double);
}

#define sin adam_sin
#define cos adam_cos
#define tan adam_tan
#define asin adam_asin
#define acos adam_acos
#define atan adam_atan
#define atan2 adam_atan2
#define sinh adam_sinh
#define cosh adam_cosh
#define tanh adam_tanh
#define exp adam_exp
#define log adam_log
#define log2 adam_log2
#define log10 adam_log10
#define pow adam_pow
