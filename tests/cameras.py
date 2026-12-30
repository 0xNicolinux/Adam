"""As câmeras prontas: seguir, folga, limites, parede no caminho, troca e tremor."""
import unittest

from cenas import ComCenas
from partida import diferenca, diferencas, resumos

SEGUE = """state.me = hero(v(0, 0.95, 0))
state.filming = spawn("camera", { filmed = state.me, filmBack = 10, filmOffset = v(0, 0.5, 0)%s }) """

CASOS = {
    "de lado, alcança e para": (
        SEGUE % "",
        "if f < 60 then go(5) else go(0) end if f == 0 then near(state.eye.z, 10) near(state.eye.x, 0) end "
        "if f == 30 then assert(state.eye.x > 0.8 and state.eye.x < me.at.x - 0.3, state.eye) end "
        "if f == 150 then near(state.eye.x, me.at.x) near(state.toward.x, me.at.x) near(state.lens, 40) end", 151),
    "a folga deixa andar sem se mexer": (
        SEGUE % ", filmRoom = v(4, 2, 0)",
        "if f < 30 then go(3) near(state.eye.x, 0, 1e-5) elseif f < 90 then go(3) else go(0) end "
        "if f == 200 then near(me.at.x - state.eye.x, 2) end", 201),
    "não sai dos limites": (
        SEGUE % ", filmLag = 0, filmMin = v(-1, 1, -1), filmMax = v(2, 9, 1)",
        "go(5) assert(state.eye.x <= 2 and state.eye.y >= 1) if f == 90 then near(state.eye.x, 2) end", 91),
    "olha adiante": (
        SEGUE % ", filmLead = 0.5",
        "go(4) if f == 100 then assert(state.eye.x > me.at.x + 1.2, state.eye) end", 101),
    "chega perto se há parede atrás": (
        "solid(v(0, 2, 4), v(20, 6, 1), { group = 'wall' }) " + SEGUE % ", cameraStyle = 'behind'",
        "if f > 30 then near(state.eye.z, 3.25, 0.05) end", 60),
    "caixa solta não conta como parede": (
        "thing(v(0, 0.6, 4), { size = v(3, 3, 1), mass = 9 }) " + SEGUE % ", cameraStyle = 'behind'",
        "if f > 30 then near(state.eye.z, 10) end", 60),
    "volta para trás de quem anda": (
        SEGUE % ", cameraStyle = 'behind', filmSwing = 4",
        "go(4) if f == 170 then near(state.eye.x, me.at.x - 10, 0.8) near(state.eye.z, 0, 0.5) end", 171),
    "parada, só vira": (
        "state.me = hero(v(0, 0.95, 0)) state.filming = spawn('camera', { cameraStyle = 'still', at = v(3, 5, 8), "
        "filmed = state.me, filmOffset = v(0, 0, 0) })",
        "go(4) near(state.eye.x, 3) near(state.eye.y, 5) if f == 60 then assert(state.toward.x > 3) end", 61),
    "pelos olhos": (
        SEGUE % ", filmLag = 0" + "state.filming.filmBack = 0",
        "near(state.eye.x, me.at.x, 1e-4) near(state.eye.y, me.at.y + 0.5, 1e-4) near(state.toward.z, -1)", 30),
    "sobe a escada sem solavanco": (
        "for i = 1, 8 do solid(v(1 + i * 0.4, i * 0.1, 0), v(0.4, i * 0.2, 6)) end " + SEGUE % ", filmLag = 0",
        "go(f < 60 and 3 or 0) if f > 1 and math.abs(state.eye.y - state.far.y) > 0.075 then "
        "error(`pulou {state.eye.y - state.far.y} no quadro {f}`) end state.far = state.eye "
        "if f == 100 then assert(me.at.y > 1.5, `{me.at}`) near(state.eye.y, me.at.y + 0.5, 0.01) end", 101),
    "no elevador, vai junto": (
        "state.other = solid(v(0, 0.1, 0), v(4, 0.2, 4), { kind = 'moved' }) state.me = hero(v(0, 1.15, 0)) "
        "state.filming = spawn('camera', { filmed = state.me, filmLag = 0, filmOffset = v(0, 0.5, 0) })",
        "state.other.speed = v(0, 2.5, 0) if f > 5 then near(state.eye.y, me.at.y + 0.5, 0.005) end", 60),
    "troca suave": (
        SEGUE % "" + "state.other = spawn('camera', { cameraStyle = 'still', at = v(20, 5, 10), filmLens = 60 })",
        "if f == 10 then state.filmBlend = 1 state.filming = state.other end "
        "if f == 41 then near(state.eye.x, 10, 0.6) near(state.lens, 50, 1) end "
        "if f == 80 then near(state.eye.x, 20, 1e-4) near(state.lens, 60, 1e-4) end", 81),
    "o tremor passa sozinho": (
        SEGUE % "",
        "if f == 30 then state.shake = 1 end if f == 34 then state.tally = vector.magnitude(state.eye - v(0, "
        "1.4, 10)) assert(state.tally > 0.02 and state.tally < 0.5, state.tally) end "
        "if f == 80 then near(state.shake, 0, 1e-9) near(state.eye.x, 0, 1e-4) end", 81),
}


class Cameras(ComCenas):
    def test_provas(self):
        self.provas(CASOS)

    def test_a_foto_continua_no_meio_da_troca(self):
        nome = "troca suave"
        self.provas({nome: CASOS[nome]})
        jogo = self.pasta / "false0"
        inteira = resumos(jogo, "--steps", 81, "--photos", self.pasta)
        self.assertEqual(diferencas(range(0, 81, 7), lambda q: diferenca(
            jogo, self.pasta, inteira, q, "--steps", 81)), [])


if __name__ == "__main__":
    unittest.main()
