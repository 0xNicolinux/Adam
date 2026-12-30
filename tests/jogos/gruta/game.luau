--!strict
local v = vector.create

-- # pedra, G grama, X caixa, T tocha, C cristal. Cada letra é um quadrado de 1 m, com 16 pontos.
local map = {
	"####################",
	"#####..########..###",
	"##.......###......##",
	"#..................#",
	"#..................#",
	"#....T.......T.....#",
	"#..................#",
	"#GGGG........GGG...#",
	"####............C..#",
	"##.......X....GGGGG#",
	"#C......XX....######",
	"#GGGGGGGGGGG..######",
}

local function tile(name, x, y)
	spawn("look", { model = "box", image = name .. ".png", relief = name .. "_relevo.png", at = v(x, y, 0) })
end

local function torch(x, y)
	spawn("look", { image = "tocha.png", at = v(x, y, -0.9), scale = v(6 / 16, 10 / 16, 1) })
	spawn("torch", "lamp", { at = v(x, y + 0.5, 1.3), light = v(1, 0.55, 0.22), reach = 9, phase = x })
	spawn("emitter", {
		emitFrom = -10, -- já aceso quando a cena abre
		at = v(x, y + 0.42, -0.6), emitRate = 34, lifetime = 0.6, launch = v(0, 1.4, 0), scatter = v(0.25, 0.4, 0),
		birthArea = v(0.18, 0.05, 0), sizeStart = 0.42, sizeEnd = 0.08, colorStart = v(1, 0.62, 0.16),
		colorEnd = v(0.9, 0.12, 0.03), emitGlow = 6, additive = 0.8, density = 0.7,
	})
	spawn("emitter", {
		emitFrom = -10, -- já aceso quando a cena abre
		at = v(x, y + 0.6, -0.6), emitRate = 5, lifetime = 1.6, launch = v(0.1, 1.6, 0), scatter = v(0.5, 0.5, 0),
		sizeStart = 0.07, sizeEnd = 0.05, colorStart = v(1, 0.6, 0.2), colorEnd = v(1, 0.2, 0.05), emitGlow = 14, additive = 1,
	})
end

local function light()
	local t = frame() / 60
	for _, one in each("torch") do
		one.power = one.hot * (1 + 0.12 * math.sin(t * 11 + one.phase) + 0.08 * math.sin(t * 23.7 + one.phase * 3))
	end
	local walked = t * 1.6 % 14
	local x = if walked < 7 then walked else 14 - walked
	state.walker.at = v(-7 + x, -3.5 + math.abs(math.sin(t * 9)) * 0.07, 0.7)
	state.walker.scale = v(if walked < 7 then 1.5 else -1.5, 2, 1)
end

return {
	start = function()
		state.pixelRows, state.lens, state.span = 180, 0, 11.25
		state.eye, state.toward = v(0, 0, 20), v(0, 0, 0)
		state.sunFrom, state.sunLight = v(0.35, 1, 0.5), v(0, 0, 0)
		state.skyLight, state.groundLight = v(0.11, 0.13, 0.24), v(0.05, 0.05, 0.1)
		state.backdrop, state.exposure, state.bloom = v(0.01, 0.01, 0.02), 1.5, 0.1
		for row, line in map do
			for column = 1, #line do
				local x, y, what = column - 10.5, 6.5 - row, line:sub(column, column)
				if what == "#" then tile(if (row * 7 + column * 3) % 5 < 3 then "pedra1" else "pedra2", x, y)
				elseif what == "G" then tile("grama", x, y)
				elseif what == "X" then spawn("look", { model = "box", image = "caixa.png", at = v(x, y, 0) })
				elseif what == "T" then torch(x, y)
				elseif what == "C" then
					spawn("look", { image = "cristal.png", at = v(x, y - 3 / 16, 0), scale = v(10 / 16, 10 / 16, 1), glow = 1.6 })
					spawn("lamp", { at = v(x, y + 0.2, 1), light = v(0.2, 0.85, 1), power = 4.5, reach = 6 })
				end
			end
		end
		for x = -8, 8, 4 do
			for y = -4, 4, 4 do
				spawn("look", { image = "fundo.png", relief = "fundo_relevo.png", at = v(x, y, -1.4), scale = v(4, 4, 1) })
			end
		end
		-- O poço, visto de lado, e um pouco de neblina no fundo da caverna.
		spawn("pool", { at = v(3, -4.65, 0), poolSize = v(1.98, 1.4, 1.9), poolColor = v(0.02, 0.22, 0.34), poolClear = 1.6,
			poolWaves = 0.05, poolWaveSize = 1.1 })
		spawn("lamp", { at = v(3, -5.3, 0.4), light = v(0.1, 0.6, 1), power = 0.9, reach = 4 })
		spawn("fog", { at = v(0, -3.6, 0), fogSize = v(19, 3.4, 2.4), fogSight = 9, fogEdge = 1, fogColor = v(0.7, 0.85, 1) })
		-- Poeira no ar e uma goteira.
		spawn("emitter", {
		emitFrom = -10, -- já aceso quando a cena abre
			at = v(0, 0, 0.6), emitRate = 9, lifetime = 7, launch = v(0.1, 0.05, 0), scatter = v(0.12, 0.1, 0), birthArea = v(18, 9, 0),
			sizeStart = 0.07, sizeEnd = 0.07, colorStart = v(0.8, 0.8, 0.9), colorEnd = v(0.8, 0.8, 0.9), density = 0.8,
		})
		spawn("emitter", {
		emitFrom = -10, -- já aceso quando a cena abre
			at = v(4.5, 4.4, 0.3), emitRate = 1.4, lifetime = 1.35, launch = v(0, 0, 0), scatter = v(0, 0, 0), pull = 9.8,
			sizeStart = 0.09, sizeEnd = 0.09, colorStart = v(0.4, 0.8, 1), colorEnd = v(0.4, 0.8, 1), stretch = 0.02, emitGlow = 0.4,
		})
		state.walker = spawn("look", { image = "robo.png", relief = "robo_relevo.png" })
		light()
	end,
	step = light,
}
