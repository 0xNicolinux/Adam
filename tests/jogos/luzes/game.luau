--!strict
-- Quadro 0: 3D, em perspectiva. 1: 2.5D, inclinado e sem perspectiva. 2: 2D, de frente.
local views = {
	{ eye = vector.create(4.2, 3.6, 8.4), toward = vector.create(0, 0.95, 0), lens = 32 },
	{ eye = vector.create(6, 7, 9), toward = vector.create(0, 0.8, 0), lens = 0, span = 5.4 },
	{ eye = vector.create(0, 1.35, 10), toward = vector.create(0, 1.35, 0), lens = 0, span = 4.2 },
}

local function look(values)
	return spawn("look", values)
end

local function aim(shown)
	for name, value in views[math.min(shown, 2) + 1] do
		state[name] = value
	end
end

return {
	start = function()
		state.sunFrom = vector.create(-0.55, 0.62, 0.6)
		state.sunLight = vector.create(0.55, 0.6, 0.85)
		state.skyLight = vector.create(0.1, 0.13, 0.24)
		state.groundLight = vector.create(0.05, 0.045, 0.05)
		state.backdrop = vector.create(0.035, 0.05, 0.1)
		state.exposure = 1.3
		look({ model = "box", at = vector.create(0, -0.25, 0), scale = vector.create(9, 0.5, 6), tint = vector.create(0.36, 0.42, 0.45) })
		look({ model = "box", at = vector.create(0, 1.6, -2), scale = vector.create(9, 3.4, 0.3), tint = vector.create(0.5, 0.36, 0.36) })
		-- O sprite fica entre as malhas: recebe a sombra delas e faz a dele.
		look({ image = "robo.png", relief = "robo_relevo.png", at = vector.create(-0.25, 0.75, 0.2), scale = vector.create(1.125, 1.5, 1) })
		look({ model = "sphere", at = vector.create(1.55, 0.55, 0.35), scale = vector.create(1.1, 1.1, 1.1), tint = vector.create(0.8, 0.55, 0.2) })
		look({ model = "ring", at = vector.create(-1.9, 0.62, -0.35), turn = vector.create(0, 0.5, 0), scale = vector.create(1.24, 1.24, 1.24), tint = vector.create(0.2, 0.55, 0.6) })
		-- A lâmpada: um globo que brilha e a luz que sai dele.
		local bulb = vector.create(0.62, 1.75, 1.05)
		look({ model = "sphere", at = bulb, scale = vector.create(0.16, 0.16, 0.16), tint = vector.create(1, 0.75, 0.4), glow = 9 })
		spawn("lamp", { at = bulb + vector.create(0, -0.12, 0), light = vector.create(1, 0.66, 0.34), power = 6.5, reach = 9 })
		aim(0)
	end,
	step = function()
		aim(frame() + 1)
	end,
}
