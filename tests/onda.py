"""A onda: a prancha entra no tubo e sai dele, sempre igual, e as regras veem a água que se desenha."""
import unittest

from partida import JOGOS, SALTO, ComPasta, diferenca, diferencas, resumos, roda

MAR = JOGOS / "mar"
QUADROS = 400
ADIANTE = 60
FITA = ("--tape", MAR / "fita.jsonl")
# Resumo do último quadro, exigido no Linux e no Windows. Muda com as contas da onda, o jogo de prova,
# os componentes da engine ou o formato da foto.
RESUMO = "cf213184600a910e"


class Onda(ComPasta):
    def test_entra_no_tubo_e_sai(self):
        regras = (MAR / "game.luau").read_text(encoding="utf8")
        fim = "\t\tstate.inside = inside\n"
        self.assertIn(fim, regras)
        jogo = self.copia("mar", regras.replace(fim, fim + "\t\tprint(inside)\n"))
        r = roda(jogo, *FITA)
        self.assertEqual(r.returncode, 0, r.stderr)
        dentro = r.stderr.split()
        self.assertEqual(len(dentro), QUADROS)
        trocas = [q for q in range(1, QUADROS) if dentro[q] != dentro[q - 1]]
        self.assertEqual((dentro[0], dentro[-1], len(trocas)), ("false", "false", 2), trocas)
        self.assertGreater(trocas[1] - trocas[0], 60, "ficou menos de um segundo no tubo")

    def test_replay_e_fotos_identicos(self):
        inteira = resumos(MAR, *FITA, "--photos", self.pasta)
        self.assertEqual(inteira[-1], f"{QUADROS} {RESUMO}")

        def compara(quadro):
            return diferenca(MAR, self.pasta, inteira, quadro, *FITA, "--steps", min(quadro + ADIANTE, QUADROS))

        self.assertEqual(diferencas(range(0, QUADROS + 1, SALTO), compara), [])

    def test_varias_ondas_em_um_mar_girado(self):
        # Três ondas e quatro coisas que boiam nelas: refeita de uma foto, a partida é a mesma.
        regras = """local v = vector.create
local TURN = 0.6
local ahead = v(math.sin(TURN), 0, math.cos(TURN))
return { start = function()
for i = 0, 2 do spawn("wave", { at = ahead * (-6 - i * 40), turn = v(0, TURN, 0), waveAge = 3 - i, travel = 5, aging = 0.6 }) end
for i = 0, 3 do spawn("buoy", { shape = i % 2 == 0 and "box" or "sphere", at = v(i * 3, 1, 12), buoyRest = 0.4 }) end
end, step = function() for _, wave in each("wave") do wave.at += ahead / 12 wave.waveAge += 0.01 end
if frame() == 100 then for i, wave in each("wave") do
-- A água segue sem emenda da onda da frente até a de trás.
local z = -6 - (i - 2) * 40 + 100 / 12 - 21.5
local function skin(which, at) local _, _, _, found = waves.at(which, waves.near(which, ahead * at)) return found end
if i > 1 then local other = each("wave")[i - 1] local a, b = skin(wave, z), skin(other, z) assert(math.abs(a - b) < 0.01, `{a} {b}`) end end end
if frame() == 299 then local high = 0 for _, it in each("buoy") do high = math.max(high, it.at.y) assert(it.at.y > -1.5, `{it.at}`) end
local went = vector.dot(each("buoy")[1].at - v(0, 1, 12), ahead) assert(went > 1, `{went}`) end end }"""
        jogo = self.copia("mar", regras, "return {}")
        inteira = resumos(jogo, "--steps", 300, "--photos", self.pasta)
        quadros = range(0, 300, max(SALTO, 20))
        self.assertEqual(diferencas(quadros, lambda q: diferenca(jogo, self.pasta, inteira, q, "--steps", 300)), [])

    def test_erros_dizem_o_que_corrigir(self):
        curta = "return { { vector.zero }, { vector.zero } }"
        ponta = "local v = vector.create\nlocal a = { v(0, 1, 0), v(1, 0, 0), v(2, 0, 0), v(3, 0, 0) }\nreturn { a, a }"
        casos = {
            "return 3": "o arquivo devolve uma lista de idades",
            "return { { 1, 2, 3, 4 }, {} }": "o arquivo devolve uma lista de idades",
            curta: "cada idade tem de 4 a 64 pontos",
            ponta: "a primeira e a última altura em zero",
            ponta.replace("0, 1, 0", "0, 0, 2"): "espuma de 0 a 1",
            ponta.replace("0, 1, 0", "0/0, 0, 0"): "em metros",
        }
        for forma, trecho in casos.items():
            with self.subTest(forma):
                jogo = self.copia("mar")
                (jogo / "wave.luau").write_text(forma, encoding="utf8")
                r = roda(jogo, "--steps", 1)
                self.assertEqual(r.returncode, 1)
                self.assertIn("wave.luau", r.stderr)
                self.assertIn(trecho, r.stderr)
        chamadas = {
            "waves.at(state, 0, 0)": "este objeto não tem wave",
            "waves.at(state.wave, 0/0, 0)": "um número que não existe",
            "waves.near(state.wave, vector.create(1/0, 0, 0))": "um ponto que não existe",
        }
        for chamada, trecho in chamadas.items():
            with self.subTest(chamada):
                regras = (MAR / "game.luau").read_text(encoding="utf8").replace(
                    "step = function(input)", f"step = function(input) {chamada}")
                r = roda(self.copia("mar", regras), "--steps", 1)
                self.assertEqual(r.returncode, 1)
                self.assertIn(trecho, r.stderr)
        jogo = self.copia("mar")
        (jogo / "wave.luau").unlink()
        self.assertIn("falta wave.luau", roda(jogo, "--steps", 1).stderr)


if __name__ == "__main__":
    unittest.main()
