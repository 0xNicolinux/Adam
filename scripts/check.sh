#!/bin/bash
# O que precisa passar antes de um commit ou PR. A CI roda este mesmo arquivo.
#   bash scripts/check.sh [presets]     padrão: dev memoria, ao mesmo tempo
cd "$(dirname "$0")/.." || exit 2
[ $# -eq 0 ] && set -- dev memoria
jobs=${JOBS:-$((($(nproc) + 1) / 2))}
each=$((jobs / $# > 0 ? jobs / $# : 1))
logs=build/check
mkdir -p "$logs"
failed=()
run() { local name=$1; shift; echo "== $name"; "$@" || failed+=("$name"); }

# Sem compilar, os testes usariam executáveis antigos.
preset() {
  cmake --preset "$1" && cmake --build "build/$1" --parallel "$each" &&
    ctest --test-dir "build/$1" --output-on-failure --no-tests=error -j"$each"
}

base=$(git merge-base HEAD origin/main 2>/dev/null) || echo "aviso: sem origin/main, os commits não são conferidos"
run "skills" python3 scripts/skills_lock.py
run "regras" python3 scripts/regras.py ${base:+--desde "$base"}
mapfile -t code < <(git ls-files -co --exclude-standard 'src/*.[ch]pp' 'tests/*.[ch]pp' | grep -v '^tests/plantado/')
run "formato" clang-format --dry-run --Werror "${code[@]}"

pids=()
for name; do preset "$name" >"$logs/$name.log" 2>&1 & pids+=($!); done
i=0
for name; do
  echo "== $name"
  if wait "${pids[i++]}"; then tail -n 4 "$logs/$name.log"; else cat "$logs/$name.log"; failed+=("$name"); fi
done
mapfile -t units < <(printf '%s\n' "${code[@]}" | grep '\.cpp$')
tidy() { printf '%s\0' "${units[@]}" | xargs -0 -P "$jobs" -n 1 clang-tidy --quiet -p "build/$1"; }
# O último preset é o que compila mais arquivos: só o "memoria" tem o fuzzing.
run "clang-tidy" tidy "${!#}"
if [ ${#failed[@]} -gt 0 ]; then printf 'FALHOU: %s\n' "${failed[@]}"; exit 1; fi
echo "Tudo passou."
