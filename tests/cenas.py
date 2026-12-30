"""Cenas curtas de física: cada caso monta uma, roda e confere sozinho, em Luau."""
from concurrent.futures import ThreadPoolExecutor

from partida import ComPasta, roda

COMPONENTES = """return { state = { me = entity, other = entity, third = entity, tally = 0,
far = vector.zero } }"""

REGRAS = """local v = vector.create
local FLAT = %s
local function solid(at, size, more)
	local it = spawn("body", { kind = "fixed", at = at, size = size })
	for name, value in more or {} do it[name] = value end
	return it
end
local function thing(at, more)
	local it = spawn("body", { at = at, flat = FLAT })
	for name, value in more or {} do it[name] = value end
	return it
end
local function hero(at, more)
	local it = spawn("walker", { shape = "capsule", size = v(0.6, 1.8, 0), at = at, mass = 70, flat = FLAT })
	for name, value in more or {} do it[name] = value end
	return it
end
local function near(a, b, slack)
	assert(math.abs(a - b) < (slack or 0.03), `{a} em vez de {b}, no quadro {frame()}`)
end
local function go(x, y)
	state.me.speed = v(x, y or state.me.speed.y, 0)
end
return { start = function() solid(v(0, -0.5, 0), v(200, 1, 10)) %s end,
step = function() local me, f = state.me, frame() %s end }"""


class ComCenas(ComPasta):
    def provas(self, casos, arquivos=None, planos=("false", "true")):
        """Roda cada caso, (início, passo, quadros), em 3D e em 2D, ou só em um deles."""
        def prova(caso):
            numero, plano, (inicio, passo, quadros) = caso
            jogo = self.pasta / f"{plano}{numero}"
            jogo.mkdir()
            (jogo / "components.luau").write_text(COMPONENTES, encoding="utf8")
            (jogo / "game.luau").write_text(REGRAS % (plano, inicio, passo), encoding="utf8")
            for nome, dados in (arquivos or {}).items():
                (jogo / nome).write_bytes(dados)
            return roda(jogo, "--steps", quadros)

        lista = [(i, plano, caso) for plano in planos for i, caso in enumerate(casos.values())]
        with ThreadPoolExecutor(4) as grupo:
            for (i, plano, _), r in zip(lista, grupo.map(prova, lista)):
                with self.subTest(list(casos)[i], flat=plano):
                    self.assertEqual(r.returncode, 0, r.stderr)
