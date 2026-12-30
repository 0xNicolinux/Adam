#pragma once
#include <functional>
#include <string>
#include <vector>

#include "base/error.hpp"
#include "script/script.hpp"  // IWYU pragma: export
#include "script/tables.hpp"  // IWYU pragma: export

namespace adam {

// Quanto um botão está apertado, de 0 a 1; um eixo inteiro vai de -1 a 1. Quem sabe é o app.
using ButtonValue = std::function<float(const std::string& button)>;
using ButtonTest = std::function<bool(const std::string& button)>;

[[nodiscard]] Result<void> checkControls(const Controls& controls, const ButtonTest& known);
// As ações de agora: true se apertada, ou um número de -1 a 1 para as que têm minus, plus ou axis.
[[nodiscard]] Input readInput(const Controls& controls, const ButtonValue& value);
[[nodiscard]] bool usesButton(const Controls& controls, const std::string& button);

// Os botões de uma ação. De uma que dá número, "steer-" é o lado minus e "steer+", o plus. Vazio se não há.
[[nodiscard]] std::vector<std::string>* buttonsOf(Controls& controls, const std::string& action);
// Põe button na ação, no lugar dos que ela tinha no mesmo aparelho. Se outra o usava, ela fica com o antigo.
void rebind(Controls& controls, const std::string& action, const std::string& button);

}  // namespace adam
