--!strict
local v = vector.create

local function box(at, scale, tint, extra)
	local look = { model = "box", at = at, scale = scale, tint = tint }
	for key, value in extra or {} do look[key] = value end
	return spawn("look", look)
end

local function ball(at, scale, tint)
	return spawn("look", { model = "sphere", at = at, scale = scale, tint = tint })
end

local function tree(x, z, size)
	box(v(x, 0.45 * size, z), v(0.22, 0.9, 0.22) * size, v(0.32, 0.2, 0.12), { turn = v(0, x, 0) })
	for i, green in { v(0.12, 0.34, 0.2), v(0.17, 0.44, 0.22), v(0.28, 0.56, 0.26) } do
		local wide = (1.5 - i * 0.32) * size
		ball(v(x + 0.08 * i, (0.75 + i * 0.42) * size, z), v(wide, wide * 0.8, wide), green)
	end
end

local function house(x, z, wall, turn)
	local across, along = v(math.cos(turn), 0, -math.sin(turn)), v(math.sin(turn), 0, math.cos(turn))
	local spin = v(0, turn, 0)
	local base = v(x, 0, z)
	box(base + v(0, 0.8, 0), v(2.2, 1.6, 1.8), wall, { turn = spin })
	for side = -1, 1, 2 do
		-- O telhado: duas águas em degraus de telha.
		for i = 0, 4 do
			local out = 1.3 - i * 0.28
			box(base + v(0, 1.62 + i * 0.2, 0) + along * (side * (out - 0.14) * 0.86), v(2.6, 0.2, 0.36), v(0.62, 0.2, 0.13) * (1 - i % 2 * 0.18), { turn = spin })
		end
	end
	box(base + v(0, 2.55, 0), v(2.62, 0.18, 0.34), v(0.5, 0.16, 0.11), { turn = spin })
	box(base + v(0, 1.75, 0), v(2.1, 0.7, 1.1), wall, { turn = spin })
	box(base + v(0, 2.15, 0), v(2.1, 0.5, 0.6), wall, { turn = spin })
	box(base + along * 0.92 + v(0, 0.5, 0), v(0.5, 1, 0.08), v(0.24, 0.13, 0.08), { turn = spin })
	for side = -1, 1, 2 do
		box(base + along * 0.91 + across * (side * 0.72) + v(0, 0.95, 0), v(0.42, 0.46, 0.06), v(1, 0.72, 0.32), { turn = spin, glow = 3.2 })
	end
	spawn("lamp", { at = base + along * 1.7 + v(0, 1.1, 0), light = v(1, 0.62, 0.28), power = 2.4, reach = 4 })
	spawn("emitter", {
		emitFrom = -10, -- já aceso quando a cena abre
		at = base + across * 0.7 + v(0, 3.05, 0), emitRate = 9, lifetime = 3.4, launch = v(0.25, 0.75, 0), scatter = v(0.12, 0.15, 0.12),
		sizeStart = 0.22, sizeEnd = 1.1, colorStart = v(0.75, 0.75, 0.8), colorEnd = v(0.6, 0.62, 0.7), density = 0.34, whirl = 0.6, airDrag = 0.3,
	})
	box(base + across * 0.7 + v(0, 2.6, 0), v(0.34, 0.8, 0.34), v(0.4, 0.33, 0.3), { turn = spin })
end

local function post(x, z)
	box(v(x, 0.6, z), v(0.09, 1.2, 0.09), v(0.14, 0.13, 0.15))
	spawn("look", { model = "box", at = v(x, 1.28, z), scale = v(0.2, 0.26, 0.2), tint = v(1, 0.7, 0.35), glow = 7 })
	spawn("lamp", { at = v(x, 1.05, z + 0.16), light = v(1, 0.6, 0.27), power = 3, reach = 4.5 })
end

local function move()
	local t = frame() / 60
	local x = math.sin(t * 0.55) * 3.6
	state.hero.at = v(x, 0.62 + math.abs(math.sin(t * 8)) * 0.05, 1.5)
	state.hero.scale = v(if math.cos(t * 0.55) > 0 then 0.9 else -0.9, 1.2, 1)
	for _, one in each("firefly") do
		local p = one.phase
		one.at = one.home + v(math.sin(t * 0.7 + p) * 0.8, math.sin(t * 1.3 + p * 2) * 0.25, math.cos(t * 0.6 + p * 1.7) * 0.8)
		one.power = 0.35 * (0.6 + 0.4 * math.sin(t * 3 + p * 5))
	end
end

return {
	start = function()
		state.eye, state.toward, state.lens = v(0, 13.5, 18.5), v(0, 0.55, 0.6), 23
		state.focusBlur = 0.07
		state.sunFrom, state.sunLight = v(-0.8, 0.55, 0.35), v(0.95, 0.5, 0.36)
		state.skyLight, state.groundLight = v(0.2, 0.24, 0.42), v(0.1, 0.09, 0.09)
		state.backdrop, state.exposure = v(0.05, 0.06, 0.12), 1.35
		state.bloom, state.vignette, state.warmth = 0.07, 0.35, 0.12
		-- O chão, com a vala do riacho.
		box(v(0, -0.5, -1.075), v(17, 1, 8.85), v(0.2, 0.33, 0.15))
		box(v(0, -0.5, 5.125), v(17, 1, 0.75), v(0.2, 0.33, 0.15))
		box(v(0, -0.85, 4.05), v(17, 0.6, 1.4), v(0.42, 0.36, 0.26))
		box(v(0, -1.25, 0), v(17, 0.5, 11), v(0.3, 0.2, 0.14))
		-- A trilha de pedras.
		for i = -13, 13 do
			for j = 0, 1 do
				local wide = 0.44 + (i * 7 + j * 3) % 5 * 0.03
				box(v(i * 0.6 + j * 0.3, 0.03, 1.25 + j * 0.55 + math.sin(i * 0.5) * 0.12), v(wide, 0.09, 0.42), v(0.4, 0.38, 0.38) * (0.8 + (i * 3 + j) % 4 * 0.1), { turn = v(0, i % 3 * 0.12, 0) })
			end
		end
		house(-4, -1.4, v(0.72, 0.62, 0.48), 0.25)
		house(0.4, -2.4, v(0.5, 0.58, 0.62), 0)
		house(4.6, -1.3, v(0.7, 0.5, 0.42), -0.3)
		for _, t in { { -7, 1.2, 1 }, { -6.6, -3.4, 1.25 }, { -1.9, -4.2, 1.2 }, { 2.7, -4.3, 1.05 }, { 7.2, -3.6, 1.3 }, { 7.3, 0.6, 0.95 }, { -5.3, 5.05, 0.75 }, { 6.6, 5.05, 0.8 } } do
			tree(t[1], t[2], t[3])
		end
		for _, x in { -5.4, -1.8, 1.8, 5.4 } do post(x, 2.45) end
		-- O riacho corre na frente da trilha; pedras o cercam.
		for i = 0, 40 do
			local x, side = -8.3 + i * 0.41, if i % 2 == 0 then 1 else -1
			local size = 0.3 + (i * 7) % 5 * 0.07
			ball(v(x, 0.02, 4.05 + side * 0.72 + math.sin(i * 2.4) * 0.08), v(size * 1.3, size * 0.7, size), v(0.34, 0.33, 0.36) * (0.8 + i % 3 * 0.12))
		end
		spawn("pool", { at = v(0, -0.06, 4.05), poolSize = v(16.98, 0.55, 1.4), poolColor = v(0.04, 0.24, 0.32), poolClear = 0.5,
			poolWaves = 0.025, poolWaveSize = 0.7, poolFlow = v(0.5, 0, 0), poolFoam = 0.05 })
		-- A ponte de tábuas.
		for i = 0, 7 do
			box(v(-1.95 + i * 0.21, 0.24, 4.05), v(0.18, 0.06, 1.8), v(0.42, 0.27, 0.16) * (0.85 + i % 3 * 0.12))
		end
		for i = 0, 11 do
			local home = v(-7 + i * 1.27, 0.7 + i % 3 * 0.3, if i % 2 == 0 then 3.6 else -0.2)
			spawn("firefly", "look", "lamp", { home = home, phase = i * 1.9, model = "sphere", scale = v(0.05, 0.05, 0.05), tint = v(0.75, 1, 0.35), glow = 16, light = v(0.7, 1, 0.3), reach = 1.6 })
		end
		state.hero = spawn("look", { image = "robo.png", relief = "robo_relevo.png" })
		move()
	end,
	step = move,
}
