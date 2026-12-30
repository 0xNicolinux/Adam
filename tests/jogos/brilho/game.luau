--!strict
-- Um corredor escuro com três letreiros acesos e, no quadro 60, uma porta clara: a exposição se acostuma.
local v = vector.create

local function box(at: vector, scale: vector, tint: vector, glow: number?)
	return spawn("look", { model = "box", at = at, scale = scale, tint = tint, glow = glow or 0 })
end

return {
	start = function()
		state.eye, state.toward, state.lens = v(0, 1.5, 6), v(0, 1.3, 0), 42
		state.sunLight, state.skyLight, state.groundLight = v(0, 0, 0), v(0.02, 0.022, 0.035), v(0.012, 0.01, 0.012)
		state.backdrop = v(0.004, 0.005, 0.01)
		state.bloom, state.adaptation, state.vignette, state.warmth = 0.12, 0.7, 0.5, 0.3
		box(v(0, -0.1, 0), v(8, 0.2, 12), v(0.3, 0.3, 0.34))
		box(v(0, 1.6, -4), v(8, 3.6, 0.2), v(0.4, 0.34, 0.34))
		for i, color in { v(1, 0.25, 0.12), v(0.15, 0.75, 1), v(1, 0.7, 0.2) } do
			local at = v((i - 2) * 1.9, 1.7, -1.5)
			spawn("look", { model = "ring", at = at, scale = v(1.1, 1.1, 1.1), tint = color, glow = 12 })
			spawn("lamp", { at = at + v(0, 0, 0.5), light = color, power = 1.6, reach = 7 })
		end
	end,
	step = function()
		if frame() == 59 then box(v(0, 1.4, -3.8), v(5, 2.6, 0.1), v(1, 0.95, 0.85), 14) end
	end,
}
