#!/bin/bash
# O que precisa passar antes de um commit ou PR. A CI roda este mesmo arquivo.
#   bash scripts/check.sh            # 2D e 3D, em build/fps
#   ADAM_3D=OFF bash scripts/check.sh # só o 2D, em build
cd "$(dirname "$0")/.." || exit 2
three=${ADAM_3D:-ON}
if [ "$three" = ON ]; then dir=build/fps; else dir=build; fi
failed=()
run() { local name=$1; shift; echo "== $name"; "$@" || failed+=("$name"); }

run "skills-lock" python3 scripts/skills_lock.py
run "configurar" cmake -S . -B "$dir" -DADAM_3D="$three" -DADAM_BOX2D="$three" -DCMAKE_BUILD_TYPE=Release
# Sem compilar, os testes usariam executáveis antigos.
if [ ${#failed[@]} -eq 0 ] || [ "${failed[*]}" = "skills-lock" ]; then
  if cmake --build "$dir" --parallel "${JOBS:-$(nproc)}"; then
    run "testes" ctest --test-dir "$dir" --output-on-failure --no-tests=error -j4
  else failed+=("compilar"); fi
fi
if [ ${#failed[@]} -gt 0 ]; then printf 'FALHOU: %s\n' "${failed[@]}"; exit 1; fi
echo "Tudo passou."
