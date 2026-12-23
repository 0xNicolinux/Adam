#!/bin/bash
# O que precisa passar antes de um commit ou PR. A CI roda este mesmo arquivo.
#   bash scripts/check.sh [opções para o cmake]
cd "$(dirname "$0")/.." || exit 2
failed=()
run() { local name=$1; shift; echo "== $name"; "$@" || failed+=("$name"); }

run "skills-lock" python3 scripts/skills_lock.py
# Sem compilar, os testes usariam executáveis antigos.
if cmake -S . -B build -DCMAKE_BUILD_TYPE=Release "$@" && cmake --build build --parallel "${JOBS:-$(nproc)}"; then
  run "testes" ctest --test-dir build --output-on-failure --no-tests=error -j4
else
  failed+=("compilar")
fi
if [ ${#failed[@]} -gt 0 ]; then printf 'FALHOU: %s\n' "${failed[@]}"; exit 1; fi
echo "Tudo passou."
