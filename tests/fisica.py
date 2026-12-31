"""A física é a mesma com qualquer número de threads, em qualquer sistema e a partir de qualquer foto."""
import unittest

from malhas import malha
from partida import JOGOS, SALTO, ComPasta, diferenca, diferencas, resumos, roda

QUADROS = 600
ADIANTE = 120  # quanto cada foto continua
# Resumos do último quadro, exigidos no Linux e no Windows. Mudam com o Jolt, os ajustes da física, as
# regras do jogo de prova ou o formato da foto.
RESUMOS = {"tombos": "8f611634b696d48a", "percurso": "05757dcbc65a8f45",
           "degraus": "a12ff3396b80da81", "telhado": "9dadb4e842923300",
           "patio": "c4ae77277fa3554e", "vale": "20985c374d8916f6"}
RESUMO_CONTAS = "26938785a0dd54e4"

CONTAS = """return { step = function()
local x = (frame() + 0.37) * 1.7
local v = math.sin(x) + math.cos(x) + math.tan(x) + math.exp(math.sin(x)) + math.log(x) + math.log(x, 10)
v += math.atan2(x, 3) + math.asin(math.sin(x)) + math.acos(math.cos(x)) + math.atan(x) + x ^ 1.3 + 2 ^ -x
v += math.sinh(1 / x) + math.cosh(1 / x) + math.tanh(1 / x) + math.fmod(x, 0.3) + math.sqrt(x) + math.log(x, 2)
state.score += v
assert(math.abs(state.score) < 1e9)
end }"""

APOIO = """return {{ start = function()
state.best = spawn("body", {{ kind = "fixed", at = vector.create(0, 2, 0) }})
state.other = spawn("body", {{ at = vector.create(0, 3, 0) }})
end, step = function()
if frame() == 200 then {acao} end
if frame() == 300 then assert({espera}) end
end }}"""

COMPONENTES = "return { state = { score = 0, best = entity, other = entity } }"


class Fisica(ComPasta):
    def jogo(self, regras):
        return self.copia("pilhas", regras, COMPONENTES)

    def test_pilhas_de_pe_por_60_segundos(self):
        # O próprio jogo confere cada caixa em cada quadro.
        r = roda(JOGOS / "pilhas", "--steps", 3600)
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_threads_e_fotos_nao_mudam_nada(self):
        for nome, resumo in RESUMOS.items():
            with self.subTest(nome):
                self.identica(JOGOS / nome, resumo)

    def identica(self, jogo, resumo):
        fotos = self.pasta / jogo.name
        fotos.mkdir()
        inteira = resumos(jogo, "--steps", QUADROS, "--photos", fotos)
        self.assertEqual(len(inteira), QUADROS + 1)
        self.assertEqual(inteira, resumos(jogo, "--steps", QUADROS, "--threads", 8))
        self.assertEqual(inteira[-1], f"{QUADROS} {resumo}")

        def compara(quadro):
            fim = min(quadro + ADIANTE, QUADROS)
            threads = 8 if quadro // SALTO % 2 else 1
            return diferenca(jogo, fotos, inteira, quadro, "--steps", fim, "--threads", threads)

        self.assertEqual(diferencas(range(0, QUADROS + 1, SALTO), compara), [])

    def test_o_percurso_chega_ao_fim(self):
        # O próprio jogo confere se os dois personagens chegaram à parede.
        r = roda(JOGOS / "percurso", "--steps", 1101)
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_contas_do_script(self):
        final = resumos(self.jogo(CONTAS), "--steps", 300)[-1]
        self.assertEqual(final, f"300 {RESUMO_CONTAS}")

    def test_quem_dorme_acorda(self):
        casos = {
            "local _": "state.other.at.y > 2.9",
            "state.best:destroy()": "state.other.at.y < 0",
            "state.best.at = vector.create(9, 2, 0)": "state.other.at.y < 0",
            "state.best.ghost = true": "state.other.at.y < 0",
            "state.gravity = vector.create(0, 5, 0)": "state.other.at.y > 5",
            "state.other.speed = vector.create(0, 9, 0) state.gravity = vector.zero": "state.other.at.y > 10",
            'state.other:remove("body")': 'not state.other:has("body")',
        }
        for acao, espera in casos.items():
            with self.subTest(acao):
                r = roda(self.jogo(APOIO.format(acao=acao, espera=espera)), "--steps", 301)
                self.assertEqual(r.returncode, 0, r.stderr)

    def test_toques(self):
        jogo = self.jogo("""return { start = function()
            state.best = spawn("body", { kind = "fixed" })
            state.other = spawn("body", { at = vector.create(0, 4, 0), shape = "sphere" })
        end, step = function()
            for _, hit in hits() do
                state.score += 1
                assert(hit.first == state.best and hit.second == state.other)
                assert(math.abs(hit.at.y - 0.5) < 0.05 and math.abs(hit.impact - 7.67) < 0.3, hit.impact)
            end
            if frame() == 120 then assert(state.score == 1, state.score) end
        end }""")
        r = roda(jogo, "--steps", 121)
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_corpo_errado_diz_o_que_corrigir(self):
        casos = {
            'spawn("body", { kind = "static" })': "kind é dynamic, fixed ou moved",
            'spawn("body", { size = vector.zero })': "size precisa ser maior que zero",
            'spawn("body", { mass = 0 })': "mass precisa ser maior que zero",
            'spawn("body", { at = vector.create(0/0, 0, 0) })': "at recebeu um vetor que não existe",
            'spawn("joint", { fromAxis = vector.zero })': "precisa ter comprimento 1",
            'spawn("body", { shape = "mesh", solid = "x.glb" })': "Para cair e ser empurrado, use hull",
            'spawn("body", { shape = "hull" })': "solid precisa dizer o arquivo",
            'spawn("body", { shape = "hull", solid = "x.glb" })': "x.glb",
            'spawn("body", { shape = "hull", solid = "torto.glb" })': "um triângulo usa um vértice que não existe",
            'spawn("body", { shape = "capsule" })': "precisa de y maior que x",
            'spawn("walker", { maxSlope = 95 })': "maxSlope vai de 0 a 89",
            'spawn("joint", { link = "glue" })': "link é ball, hinge",
            'spawn("joint", { slack = -1 })': "slack é 0 ou mais",
            "for i = 1, 65 do spawn('body', { group = `g{i}` }) end": "o máximo é 64 nomes",
            "physics.cast(vector.zero, vector.one, { size = 1 })": "aceita radius, skip",
            "physics.touching(vector.zero, {})": "um dos dois",
            "state.gravity = vector.create(0, -1e9, 0)": "gravity não é uma aceleração",
        }
        torto = malha([(0, 0, 0), (1, 0, 0), (0, 1, 0)], [(0, 1, 9)])
        for codigo, trecho in casos.items():
            with self.subTest(codigo):
                jogo = self.jogo(f"return {{ step = function() {codigo} end }}")
                (jogo / "torto.glb").write_bytes(torto)
                r = roda(jogo, "--steps", 1)
                self.assertEqual(r.returncode, 1)
                self.assertIn(trecho, r.stderr)


if __name__ == "__main__":
    unittest.main()
