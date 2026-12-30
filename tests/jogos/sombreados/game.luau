-- Shaders do próprio jogo: um pano que balança, uma bola que se desfaz em brasa, lava e um traço de nanquim na tela.
local v = vector.create

return {
    start = function()
        state.eye = v(0.3, 1.7, 5.2)
        state.toward = v(0.1, 0.95, 0)
        state.lens = 45
        state.sunFrom = v(-0.5, 0.7, 0.6)
        state.sunLight = v(2.2, 2, 1.7)
        state.skyLight = v(0.3, 0.38, 0.5)
        state.groundLight = v(0.25, 0.23, 0.2)
        state.dome = true
        state.screenShader = "nanquim.slang"
        state.screenDials = v(1.5, 0, 0)
        state.screenTint = v(0.05, 0.04, 0.08)
        spawn("look", { model = "box", at = v(0, -0.1, 0), scale = v(12, 0.2, 10), tint = v(0.6, 0.55, 0.45) })
        spawn("look", { model = "cylinder", at = v(-2.4, 1.2, 0), scale = v(0.08, 2.4, 0.08), tint = v(0.4, 0.25, 0.15) })
        spawn("look", { model = "cloth", at = v(-1.55, 1.85, 0), scale = v(1.7, 1, 1),
            shader = "bandeira.slang", dials = v(0.13, 0, 0), dialTint = v(0.75, 0.1, 0.08) })
        spawn("look", { model = "sphere", at = v(0.4, 0.75, 0.3), scale = v(1.5, 1.5, 1.5), tint = v(0.35, 0.5, 0.6),
            shader = "brasa.slang", dials = v(0.5, 0, 0), dialTint = v(1, 0.35, 0.05) })
        spawn("look", { model = "sphere", at = v(2.1, 0.6, 0), scale = v(1.2, 1.2, 1.2), tint = v(0.12, 0.1, 0.1),
            shader = "lava.slang", dialTint = v(1, 0.3, 0.04) })
    end,
    step = function() end,
}
