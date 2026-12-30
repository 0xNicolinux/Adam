-- Marcas projetadas no chão, na parede e em caixas: rachaduras com relevo, tinta, poça que reflete e sombra redonda.
local v = vector.create
local down = v(-math.pi / 2, 0, 0)

local function box(at: vector, scale: vector, tint: vector, turn: vector?)
    return spawn("look", { model = "box", at = at, scale = scale, tint = tint, turn = turn or v(0, 0, 0) })
end

return {
    start = function()
        state.eye = v(-2.6, 2.3, 5.6)
        state.toward = v(0.2, 0.8, -0.4)
        state.lens = 48
        state.sunFrom = v(-0.8, 0.6, 0.35)
        state.sunLight = v(2, 1.8, 1.5)
        state.skyLight = v(0.3, 0.36, 0.48)
        state.groundLight = v(0.25, 0.23, 0.2)
        state.dome = true
        box(v(0, -0.1, 0), v(12, 0.2, 10), v(0.3, 0.28, 0.26))
        box(v(0, 1.6, -2.2), v(12, 3.2, 0.3), v(0.72, 0.62, 0.5))
        box(v(1.3, 0.4, 0.2), v(0.8, 0.8, 0.8), v(0.75, 0.5, 0.28), v(0, 0.4, 0))
        spawn("look", { model = "sphere", at = v(2.6, 0.5, 0.9), scale = v(1, 1, 1), tint = v(0.85, 0.85, 0.82) })
        -- Na parede, uma pancada; no chão, outra.
        spawn("decal", { at = v(-1.2, 1.7, -2.05), decalImage = "rachadura.png", decalRelief = "rachadura_relevo.png",
            decalSize = v(2.2, 2.2, 0.4) })
        spawn("decal", { at = v(-1.5, 0, 1.6), turn = down, decalImage = "rachadura.png",
            decalRelief = "rachadura_relevo.png", decalSize = v(1.8, 1.8, 0.4) })
        -- Tinta que sobe do chão pela caixa e pela bola.
        spawn("decal", { at = v(1.8, 0.4, 0.9), turn = v(-math.pi / 4, 0, 0), decalImage = "mancha.png",
            decalSize = v(2.6, 2.6, 2.4), decalTint = v(0.1, 0.35, 0.8), decalGloss = 0.6, decalLayer = 1 })
        -- Uma poça.
        spawn("decal", { at = v(0.2, 0, -0.7), turn = down, decalImage = "mancha.png", decalSize = v(3, 2.4, 0.2),
            decalTint = v(0.05, 0.045, 0.04), decalShow = 0.95, decalGloss = 0.97 })
        spawn("decal", { at = v(3.4, 1.8, -2.05), decalImage = "", decalSize = v(1.4, 1.4, 0.4),
            decalTint = v(0.8, 0.12, 0.08) })
    end,
    step = function() end,
}
