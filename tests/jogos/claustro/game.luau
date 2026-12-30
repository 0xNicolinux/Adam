--!strict
local v = vector.create
local stone, dark, tile = v(0.62, 0.52, 0.42), v(0.4, 0.33, 0.28), v(0.46, 0.4, 0.36)

local function box(at, scale, tint, extra)
	local look = { model = "box", at = at, scale = scale, tint = tint }
	for key, value in extra or {} do look[key] = value end
	return spawn("look", look)
end

local function ball(at, size, tint, glow)
	return spawn("look", { model = "sphere", at = at, scale = v(size, size, size), tint = tint, glow = glow or 0 })
end

local function column(x, z)
	box(v(x, 0.15, z), v(0.95, 0.3, 0.95), dark)
	box(v(x, 0.38, z), v(0.78, 0.16, 0.78), stone)
	for i = 0, 5 do
		spawn("look", { model = "sphere", at = v(x, 0.7 + i * 0.52, z), scale = v(0.62, 1.4, 0.62), tint = stone })
	end
	box(v(x, 3.75, z), v(0.78, 0.18, 0.78), stone)
	box(v(x, 3.95, z), v(1, 0.24, 1), dark)
end

local function brazier(x, z)
	for i = 0, 2 do
		local a = i * 2.094
		box(v(x + math.cos(a) * 0.2, 0.45, z + math.sin(a) * 0.2), v(0.05, 0.95, 0.05), v(0.08, 0.07, 0.07))
	end
	spawn("look", { model = "sphere", at = v(x, 0.92, z), scale = v(0.66, 0.36, 0.66), tint = v(0.1, 0.08, 0.08) })
	spawn("look", { model = "sphere", at = v(x, 1.02, z), scale = v(0.5, 0.24, 0.5), tint = v(1, 0.3, 0.06), glow = 5 })
	spawn("flame", "lamp", { at = v(x, 1.5, z), light = v(1, 0.48, 0.16), reach = 7, phase = x + z })
	spawn("emitter", {
		emitFrom = -10, -- já aceso quando a cena abre
		at = v(x, 1.12, z), emitRate = 60, lifetime = 0.75, launch = v(0, 1.7, 0), scatter = v(0.3, 0.5, 0.3), birthArea = v(0.3, 0.05, 0.3),
		sizeStart = 0.5, sizeEnd = 0.12, colorStart = v(1, 0.5, 0.12), colorEnd = v(0.9, 0.1, 0.02), emitGlow = 5, additive = 0.85, density = 0.5, whirl = 2,
	})
	spawn("emitter", {
		emitFrom = -10, -- já aceso quando a cena abre
		at = v(x, 1.3, z), emitRate = 14, lifetime = 1.9, launch = v(0.1, 1.9, 0), scatter = v(0.8, 0.7, 0.8), airDrag = 0.5,
		sizeStart = 0.022, sizeEnd = 0.012, colorStart = v(1, 0.6, 0.2), colorEnd = v(1, 0.2, 0.04), emitGlow = 40, additive = 1, stretch = 0.05,
	})
	spawn("emitter", {
		emitFrom = -10, -- já aceso quando a cena abre
		at = v(x, 1.75, z), emitRate = 10, lifetime = 3.2, launch = v(0.15, 0.95, 0), scatter = v(0.16, 0.2, 0.16),
		sizeStart = 0.35, sizeEnd = 1.7, colorStart = v(0.3, 0.27, 0.26), colorEnd = v(0.42, 0.4, 0.4), density = 0.2, whirl = 0.5, airDrag = 0.2,
	})
end

local function burn()
	local t = frame() / 60
	for _, one in each("flame") do
		one.power = one.hot * (1 + 0.12 * math.sin(t * 12 + one.phase) + 0.08 * math.sin(t * 27 + one.phase * 3))
	end
	-- Um passeio lento, para as sombras e as bordas provarem que não tremem.
	state.eye = v(-0.55 + math.sin(t * 0.25) * 0.4, 1.65, 7.5 - t * 0.7)
	state.toward = state.eye + v(0.13, -0.05, -1) * 7
end

return {
	start = function()
		state.lens = 52
		state.sunFrom, state.sunLight = v(0.85, 0.62, -0.28), v(5.2, 3.5, 2.1)
		state.skyLight, state.groundLight = v(0.32, 0.4, 0.58), v(0.2, 0.15, 0.11)
		state.dome, state.backdrop, state.zenith, state.clouds = true, v(0.95, 0.72, 0.55), v(0.13, 0.27, 0.55), 0.45
		state.occlusionReach, state.bloom, state.exposure, state.vignette = 0.8, 0.06, 0.95, 0.2
		box(v(0, -0.6, -50), v(90, 1, 160), v(0.33, 0.36, 0.2))
		for z = 9, -108, -1.5 do
			for x = -1, 1 do
				local shade = 0.86 + (x * 5 + z * 2) % 7 * 0.035
				box(v(x * 1.5, -0.06, z), v(1.46, 0.14, 1.46), tile * shade)
			end
		end
		for i = 0, 28 do
			local z = 8 - i * 4
			column(-2.75, z)
			column(2.75, z)
			box(v(0, 4.55, z), v(6.2, 0.35, 0.4), v(0.3, 0.19, 0.12))
		end
		for side = -1, 1, 2 do box(v(side * 2.75, 4.22, -48), v(0.8, 0.34, 116), stone) end
		for z = 9, -108, -0.8 do box(v(-1.6, 4.8, z), v(3.3, 0.1, 0.3), v(0.34, 0.21, 0.13)) end
		for i = 0, 6 do
			brazier(-1.75, 1.4 - i * 12)
			if i > 0 then brazier(1.75, 5.4 - i * 12) end
		end
		-- Três painéis de vidro e uma esfera de cada tipo.
		for i, color in { v(0.9, 0.16, 0.1), v(0.95, 0.65, 0.1), v(0.1, 0.45, 0.75) } do
			box(v(2.75, 2, 2 - i * 4 + 4), v(0.05, 2.6, 2.5), color, { opacity = 0.45 })
		end
		ball(v(1.35, 0.46, 0.6), 0.9, v(0.75, 0.75, 0.72))
		ball(v(0.55, 0.26, 1.5), 0.5, v(0.75, 0.18, 0.1))
		ball(v(1.9, 0.2, 2), 0.38, v(0.15, 0.35, 0.5))
		for i = 1, 26 do
			local z = 4 - i * 4
			ball(v(0, 3.95, z), 0.16, v(1, 0.72, 0.4), 9)
			spawn("lamp", { at = v(0, 3.8, z), light = v(1, 0.62, 0.32), power = 1.6, reach = 5 })
		end
		-- Poeira que o sol acende.
		spawn("emitter", {
		emitFrom = -10, -- já aceso quando a cena abre
			at = v(0, 1.8, 0), emitRate = 60, lifetime = 8, launch = v(0.03, 0.02, 0.02), scatter = v(0.08, 0.05, 0.08), birthArea = v(6, 3.6, 16),
			sizeStart = 0.016, sizeEnd = 0.016, colorStart = v(1, 0.9, 0.75), colorEnd = v(1, 0.9, 0.75), density = 0.8,
		})
		burn()
	end,
	step = burn,
}
