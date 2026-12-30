"""O que a engine faz pelas regras: temporizadores."""
import unittest

from partida import ComPasta, diferenca, diferencas, resumos, roda

COMPONENTES = "return { state = { log = '', bomb = entity, clock = entity }, foe = { hp = 3, nome = '' } }"
PASSOS = 100


class Temporizadores(ComPasta):
    def jogo(self, regras):
        pasta = self.pasta / "jogo"
        pasta.mkdir(exist_ok=True)
        (pasta / "components.luau").write_text(COMPONENTES, encoding="utf8")
        (pasta / "game.luau").write_text(regras, encoding="utf8")
        return pasta

    def falha(self, trecho, regras):
        r = roda(self.jogo(regras), "--steps", 5)
        self.assertEqual(r.returncode, 1)
        self.assertIn(trecho, r.stderr)

    def test_na_hora_certa(self):
        jogo = self.jogo("""return { start = function()
            state.bomb = spawn("foe")
            after(0.5, "boom", state.bomb)
            after(0.25, "say", state.bomb)
            after(0.75, "never", state.bomb)
            state.clock = every(0.1, "tick")
            after(1, "stop")
            after(0, "now")
        end, step = function()
            if frame() == 99 then assert(state.log == "n0 t5 t11 s14 t17 t23 b29 t29 t35 t41 t47 t53 t59 x59 ", state.log) end
        end, calls = {
            boom = function(it) state.log ..= `b{frame()} ` it:destroy() end,
            say = function(it) assert(it.hp == 3) state.log ..= `s{frame()} ` end,
            never = function() error("o objeto já sumiu") end,
            tick = function() state.log ..= `t{frame()} ` end,
            stop = function() state.log ..= `x{frame()} ` state.clock:destroy() end,
            now = function() state.log ..= `n{frame()} ` end,
        } }""")
        inteira = resumos(jogo, "--steps", PASSOS, "--photos", self.pasta)
        # O que falta contar vai na foto.
        self.assertEqual(diferencas(range(0, PASSOS, 9), lambda q: diferenca(
            jogo, self.pasta, inteira, q, "--steps", PASSOS)), [])

    def test_pausa_de_impacto(self):
        jogo = self.jogo("""return { start = function()
            state.bomb = spawn("foe", "body", { speed = vector.create(1, 0, 0) })
            after(0.5, "boom")
        end, step = function(input)
            state.log ..= if input.fire then "F" else "."
            if frame() == 10 then state.hitPause, state.shake = 0.1, 1 end
            if frame() == 9 then state.bomb.hp = state.bomb.at.x end
            if frame() == 17 then assert(math.abs(state.bomb.at.x - state.bomb.hp - 2 / 60) < 1e-4, state.bomb.at.x) end
            if frame() == 35 then assert(state.log == string.rep(".", 11) .. "F" .. string.rep(".", 18), state.log) end
        end, calls = { boom = function() assert(frame() == 35, frame()) end } }""")
        fita = self.pasta / "fita.jsonl"
        fita.write_text('{"steps":12}\n{"steps":1,"input":{"fire":true}}\n{"steps":40}\n', encoding="utf8")
        r = roda(jogo, "--tape", fita)
        self.assertEqual(r.returncode, 0, r.stderr)
        inteira = resumos(jogo, "--tape", fita, "--photos", self.pasta)
        self.assertEqual(diferencas(range(8, 20), lambda q: diferenca(jogo, self.pasta, inteira, q, "--tape", fita)), [])

    def test_erros(self):
        self.falha("não há a função boom em calls", 'return { step = function() after(1, "boom") end }')
        self.falha("a partir de zero",
                   'return { step = function() after(-1, "a") end, calls = { a = function() end } }')
        self.falha("game.luau:1: estragou", 'return { start = function() after(0, "a") end, '
                   'step = function() end, calls = { a = function() error("estragou") end } }')

    def test_valores_que_nao_existem(self):
        comeca = 'return { start = function() %s end, step = function() end }'
        self.falha("hp recebeu um número que não existe (nan)", comeca % 'spawn("foe").hp = 0 / 0')
        self.falha("emitRate recebeu um número", comeca % 'spawn("emitter", { emitRate = 0 / 0 })')
        self.falha("goTo recebeu um vetor", comeca % 'spawn("travel").goTo = vector.create(0 / 0, 0, 0)')
        self.falha("at recebeu um vetor", comeca % 'spawn("body").at = vector.create(0, math.huge, 0)')

    def test_exageros(self):
        # Textos grandes de um passo só não juntam memória, e os de um estado inteiro têm limite.
        anda = 'return { step = function() state.log = string.rep("x", 2 ^ 23) .. frame() end }'
        r = roda(self.jogo(anda), "--steps", 60)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.falha("textos demais no estado", 'return { step = function() for i = 1, 20 do '
                   'spawn("foe", { nome = string.rep("x", 2 ^ 23) .. i }) end end }')
        # O caminho entre dois lugares muito longe um do outro só não existe.
        longe = """return { start = function() spawn("body", { kind = "fixed", size = vector.create(9, 1, 9) }) end,
            step = function() physics.way(vector.create(-1e9, 0, 0), vector.create(1e9, 0, 0)) end }"""
        r = roda(self.jogo(longe), "--steps", 5)
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_embarcar_sem_pes(self):
        jogo = self.jogo("""return { start = function()
            local h = spawn("travel", { at = vector.create(0, 1, 0) })
            h.goTo, h.goFerry = vector.create(5, 1, 0), h
        end, step = function() end }""")
        r = roda(jogo, "--steps", 30)
        self.assertEqual(r.returncode, 0, r.stderr)


if __name__ == "__main__":
    unittest.main()
