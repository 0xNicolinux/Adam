#!/bin/bash
# O que precisa passar antes de um commit ou PR. A CI roda este mesmo arquivo, uma parte por máquina.
#   bash scripts/check.sh [partes]     padrão: fixo dev memoria tidy, ao mesmo tempo
# fixo confere regras e formato; dev e memoria compilam e testam; tidy roda o clang-tidy.
# JOBS diz quantos núcleos usar, e TESTES passa opções ao ctest, como TESTES="-I 1,,2" para metade deles.
cd "$(dirname "$0")/.." || exit 2
[ $# -eq 0 ] && set -- fixo dev memoria tidy
jobs=${JOBS:-$((($(nproc) + 1) / 2))}
each=$((jobs / $# > 0 ? jobs / $# : 1))
read -ra testes <<<"${TESTES:-}"
logs=build/check
mkdir -p "$logs"
mapfile -t code < <(git ls-files -co --exclude-standard 'src/*.[ch]pp' 'tests/*.[ch]pp' | grep -v '^tests/plantado/')

fixo() {
  local base ruim=0
  base=$(git merge-base HEAD origin/main 2>/dev/null) || echo "aviso: sem origin/main, os commits não são conferidos"
  python3 scripts/regras.py ${base:+--desde "$base"} || ruim=1
  clang-format --dry-run --Werror "${code[@]}" || ruim=1
  return $ruim
}

# Sem compilar, os testes usariam executáveis antigos.
preset() {
  cmake --preset "$1" && cmake --build "build/$1" --parallel "$each" &&
    ctest --test-dir "build/$1" --output-on-failure --no-tests=error -j"$each" "${testes[@]}"
}

# O memoria é o que compila mais arquivos: só ele tem o fuzzing. O clang-tidy lê os shaders já traduzidos.
prepara_tidy() {
  local prontos
  cmake --preset memoria && mapfile -t prontos < <(ninja -C build/memoria -t targets all | sed -n 's/^\(gerado.*hpp\):.*/\1/p') &&
    ninja -C build/memoria -j "$jobs" "${prontos[@]}"
}
tidy() { printf '%s\n' "${code[@]}" | grep '\.cpp$' | tr '\n' '\0' | xargs -0 -P "$each" -n 1 clang-tidy --quiet -p build/memoria; }

for parte; do
  case $parte in
    # Antes das outras partes, porque mexe na mesma pasta que o memoria.
    tidy) prepara_tidy >"$logs/prepara.log" 2>&1 || { cat "$logs/prepara.log"; exit 1; } ;;
    fixo | dev | memoria) ;;
    *) echo "parte desconhecida: $parte" >&2; exit 2 ;;
  esac
done
pids=()
for parte; do
  case $parte in fixo | tidy) "$parte" ;; *) preset "$parte" ;; esac >"$logs/$parte.log" 2>&1 &
  pids+=($!)
done
failed=()
i=0
for parte; do
  echo "== $parte"
  if wait "${pids[i++]}"; then tail -n 4 "$logs/$parte.log"; else cat "$logs/$parte.log"; failed+=("$parte"); fi
done
if [ ${#failed[@]} -gt 0 ]; then printf 'FALHOU: %s\n' "${failed[@]}"; exit 1; fi
echo "Tudo passou."
