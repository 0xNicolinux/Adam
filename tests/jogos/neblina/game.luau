-- Um salão escuro com janelas: o sol entra em feixes, uma lâmpada acende o ar em volta dela e há névoa junto ao chão.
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
        state.eye = v(-5.2, 1.7, 5.4)
        state.toward = v(1.4, 1.7, -1.5)
        state.lens = 55
        state.sunFrom = v(0.62, 0.62, -0.32)
        state.sunLight = v(20, 17, 12.5)
        state.skyLight = v(0.5, 0.6, 0.8)
        state.groundLight = v(0.3, 0.28, 0.25)
        state.dome = true
        state.mistSight = 18
        state.mistColor = v(0.95, 0.97, 1)
        local stone = v(0.5, 0.47, 0.43)
        box(v(0, -0.1, 0), v(14, 0.2, 14), v(0.32, 0.27, 0.23), { gloss = 0.5 })
        box(v(0, 5.1, 0), v(14, 0.2, 14), stone)
        box(v(-7, 2.5, 0), v(0.3, 5, 14), stone)
        box(v(0, 2.5, -7), v(14, 5, 0.3), stone)
        box(v(0, 2.5, 7), v(14, 5, 0.3), stone)
        -- A parede do sol, com quatro janelas altas.
        box(v(7, 0.6, 0), v(0.3, 1.2, 14), stone)
        box(v(7, 4.7, 0), v(0.3, 0.8, 14), stone)
        for i = 0, 4 do
            box(v(7, 2.75, -6 + i * 3), v(0.3, 3.2, 1.6), stone)
        end
        for i = 0, 2 do
            spawn("look", { model = "cylinder", at = v(2.6, 2.5, -4.5 + i * 4), scale = v(0.7, 5, 0.7), tint = stone })
        end
        spawn("look", { model = "sphere", at = v(-1, 0.6, -2), scale = v(1.2, 1.2, 1.2), tint = v(0.7, 0.2, 0.12) })
        spawn("look", { model = "sphere", at = v(-4.6, 2.6, -4.6), scale = v(0.2, 0.2, 0.2), tint = v(1, 0.6, 0.3), glow = 6 })
        spawn("lamp", { at = v(-4.6, 2.6, -4.4), light = v(1, 0.55, 0.25), power = 5, reach = 6 })
        spawn("fog", { at = v(-1, 0.2, -2.5), fogSize = v(7, 1.4, 6), fogSight = 1.6, fogEdge = 0.8 })
    end,
    step = function() end,
}
