#include "app/shader_words.hpp"

#include <array>
#include <cstddef>
#include <format>
#include <regex>
#include <string>
#include <string_view>
#include <utility>

namespace adam {
namespace {

struct Phrase {
  const char* pattern;
  const char* said;  // $1 e $2 são o que o padrão guardou
};

constexpr std::array phrases = {
    Phrase{"^undefined identifier '(.*)'", "nome desconhecido: $1"},
    Phrase{"^'(.*)' is not a member of '(.*)'", "$2 não tem $1"},
    Phrase{"^expected an expression of type 'void', got '(.*)'",
           "a função não devolve nada, e recebeu um $1"},
    Phrase{"^expected an expression of type '(.*)', got '(.*)'", "aqui vai um $1, e veio um $2"},
    Phrase{"^unexpected '?end of file'?, expected (.*)", "o arquivo acabou, e faltava $1"},
    Phrase{"^unexpected (.*), expected (.*)", "veio $1 onde devia vir $2"},
    Phrase{"^unexpected (.*)", "$1 não pode vir aqui"},
    Phrase{"^syntax error", "não deu para entender esta linha"},
    Phrase{"^not enough arguments to call \\(got (\\d+), expected (\\d+)\\)",
           "faltam valores na chamada: são $2, e vieram $1"},
    Phrase{"^too many arguments to call \\(got (\\d+), expected (\\d+)\\)",
           "sobram valores na chamada: são $2, e vieram $1"},
    Phrase{"^no overload for '(.*)' applicable to arguments of type \\((.*)\\)",
           "$1 não aceita valores destes tipos: $2"},
    Phrase{"^ambiguous call to '(.*)' with arguments of type \\((.*)\\)",
           "não dá para saber qual $1 usar com valores destes tipos: $2"},
    Phrase{"^declaration of '(.*)' conflicts", "$1 já existe"},
    Phrase{"^left of '(.*)' is not an l-value", "o que está à esquerda de $1 não pode mudar"},
    Phrase{"^'(.*)' must appear inside", "$1 só vale dentro de um laço ou switch"},
    Phrase{"^failed to find include file '(.*)'", "não achei o arquivo $1"},
    Phrase{"^no call operation found for type '(.*)'", "isto é um $1, e não uma função"},
    Phrase{"^function is not allowed here", "uma função não pode ficar dentro de outra"},
    Phrase{"^(.*) is not allowed here", "$1 não pode ficar aqui"},
    Phrase{"^'(.*)' directive without '(.*)'", "#$1 sem $2 antes"},
    Phrase{"^end of file encountered during preprocessor conditional", "falta #endif"},
    Phrase{"^division by zero", "divisão por zero"},
    Phrase{"^invalid digit for base-(\\d+) literal: '(.*)'",
           "$2 não serve em um número que começa com 0: tire o 0 da frente"},
};

std::string swapped(std::string text, std::string_view from, std::string_view to) {
  for (std::size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size()))
    text.replace(at, from.size(), to);
  return text;
}

// vector<float,3> é o que se escreve float3.
std::string plainTypes(const std::string& text) {
  const std::string once = std::regex_replace(text, std::regex(R"(vector<(\w+), ?(\d)>)"), "$1$2");
  return std::regex_replace(once, std::regex(R"(matrix<(\w+), ?(\d), ?(\d)>)"), "$1$2x$3");
}

}  // namespace

std::string shaderWords(std::string_view message) {
  const std::string plain = plainTypes(std::string(message));
  for (const Phrase& phrase : phrases) {
    std::smatch found;
    if (!std::regex_search(plain, found, std::regex(phrase.pattern))) continue;
    std::string out = swapped(found.format(phrase.said), "end of file", "o fim do arquivo");
    out = swapped(std::move(out), "identifier", "um nome");
    return swapped(std::move(out), "String", "texto");
  }
  return std::format("o compilador de shaders disse, em inglês: {}", plain);
}

}  // namespace adam
