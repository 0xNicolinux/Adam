-- Uma piscina de azulejo com um muro, uma bola boiando, anéis na água e um poste aceso.
local v = vector.create

local function box(at: vector, scale: vector, tint: vector, more: any?)
    local look: any = { model = "box", at = at, scale = scale, tint = tint }
    for name, value in more or {} do
        look[name] = value
    end
    return spawn("look", look)
end

return {
    start = function()
        state.eye = v(-4.6, 2.5, 6.2)
        state.toward = v(0.2, -0.2, 0)
        state.lens = 48
        state.sunFrom = v(0.5, 0.75, 0.3)
        state.sunLight = v(3, 2.8, 2.4)
        state.skyLight = v(0.4, 0.5, 0.7)
        state.groundLight = v(0.25, 0.23, 0.2)
        state.dome = true
        local tile, rim = v(0.75, 0.85, 0.85), v(0.72, 0.66, 0.58)
        box(v(0, -1.7, 0), v(8, 0.2, 5), tile)
        for i = 0, 7 do
            box(v(-3.5 + i, -1.59, 0), v(0.06, 0.02, 5), v(0.12, 0.3, 0.5))
        end
        box(v(0, -0.8, -3), v(12, 1.9, 1), rim)
        box(v(0, -0.8, 3), v(12, 1.9, 1), rim)
        box(v(-5, -0.8, 0), v(2, 1.9, 5), rim)
        box(v(5, -0.8, 0), v(2, 1.9, 5), rim)
        box(v(0, 1, -3.3), v(12, 1.8, 0.3), v(0.8, 0.35, 0.22))
        box(v(2.6, -1.2, 1.2), v(0.9, 1.6, 0.9), v(0.85, 0.8, 0.7))
        spawn("look", { model = "sphere", at = v(0.2, -0.12, 0.3), scale = v(0.7, 0.7, 0.7), tint = v(0.9, 0.2, 0.12), gloss = 0.7 })
        spawn("pool", { at = v(0, -0.2, 0), poolSize = v(8, 1.4, 5), poolWaves = 0.035 })
        spawn("waterRing", { at = v(0.2, -0.2, 0.3), ringFrom = 0.1, ringHeight = 0.05 })
        spawn("waterRing", { at = v(-1.9, -0.2, 1.1), ringFrom = 0.3, ringHeight = 0.05 })
        box(v(3.4, 1, -2.7), v(0.1, 2, 0.1), v(0.2, 0.2, 0.22))
        spawn("look", { model = "sphere", at = v(3.4, 2.1, -2.7), scale = v(0.35, 0.35, 0.35), tint = v(1, 0.8, 0.5), glow = 4 })
    end,
    step = function() end,
}
