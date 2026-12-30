#pragma once
#include <string>
#include <string_view>

namespace adam {

// Um arquivo .luau já compilado: o código e, legível, o que mais alguém precisa saber do texto que se foi.
// A máquina do Luau confia no código: só abra o que veio com o próprio executável.
[[nodiscard]] std::string joinCompiled(std::string_view code, std::string_view note);
[[nodiscard]] bool isCompiled(std::string_view text);
[[nodiscard]] std::string_view noteOf(std::string_view compiled);
[[nodiscard]] std::string_view codeOf(std::string_view compiled);

}  // namespace adam
