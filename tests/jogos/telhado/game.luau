--!strict
local v = vector.create

local function block(at, size, tint, more)
	spawn("body", "look", { kind = "fixed", at = at, size = size, model = "box", scale = size, tint = tint, oneWay = more == "ledge", group = "roof" })
end

local function building(x, z, wide, tall, tint)
	spawn("look", { model = "box", at = v(x, tall / 2 - 9, z), scale = v(wide, tall, 3), tint = tint })
	for floor = 0, tall / 2 - 2 do
		for i = 1, wide / 1.4 do
			if (i * 7 + floor * 5 + wide) % 4 < 1 then
				spawn("look", { model = "box", at = v(x - wide / 2 + i * 1.4 - 0.3, floor * 2 - 7.6, z + 1.5), scale = v(0.6, 0.9, 0.06), tint = v(1, 0.7, 0.35), glow = 1.6 })
			end
		end
	end
end

local function bug(x, y, pace)
	spawn("walker", "look", "actor", "travel", "bug", {
		shape = "capsule", size = v(0.6, 0.8, 0), at = v(x, y, 0), flat = true, mass = 12, group = "bug",
		model = "besouro.sprite.luau", actorMoves = "besouro.moves.luau",
		goAfter = state.hero, goSpeed = pace, goNear = 0.5, goJump = 1.7, goDrop = 6,
	})
end

return {
	start = function()
		local brick, slab = v(0.32, 0.16, 0.13), v(0.2, 0.22, 0.28)
		block(v(1, -2, 0), v(30, 4, 4), slab)
		block(v(30, -2, 0), v(24, 4, 4), slab)
		block(v(2, 0.6, 0), v(1.6, 1.2, 2), brick)
		block(v(8.5, 1.15, 0), v(2, 2.3, 2.4), brick)
		block(v(11.4, 0.5, 0), v(1.2, 1, 1.6), brick)
		block(v(5.6, 1.4, 0), v(2.2, 0.2, 2), v(0.4, 0.42, 0.45), "ledge")
		block(v(27, 0.7, 0), v(2.2, 1.4, 2), brick)
		block(v(31.5, 2.2, 0), v(4, 0.2, 2), v(0.4, 0.42, 0.45), "ledge")
		-- Caixas de ar e canos, só de vista.
		for i, x in { -6, 14, 22, 38 } do
			spawn("look", { model = "box", at = v(x, 0.55, -1.4), scale = v(1.5, 1.1, 0.9), tint = v(0.35, 0.38, 0.4) })
			spawn("look", { model = "cylinder", at = v(x + 1.3, 0.8, -1.5), scale = v(0.25, 1.6, 0.25), tint = v(0.3, 0.3, 0.33) })
			spawn("lamp", "place", { at = v(x + 1.3, 2, -0.4), light = v(1, 0.6, 0.3), power = 9, reach = 6 })
			spawn("look", { model = "sphere", at = v(x + 1.3, 1.75, -1.5), scale = v(0.3, 0.3, 0.3), tint = v(1, 0.65, 0.35), glow = 2.5 })
		end
		for i = 0, 11 do
			building(-20 + i * 6.5, -9 - (i * 5) % 9, 4 + i % 3, 12 + (i * 7) % 9, v(0.12, 0.13, 0.2) * (1 + i % 3 * 0.25))
		end

		state.hero = spawn("walker", "look", "actor", {
			shape = "capsule", size = v(0.6, 1.5, 0), at = v(-9, 0.76, 0), flat = true, mass = 60, fallScale = 2,
			model = "robo.sprite.luau", actorMoves = "robo.moves.luau",
		})
		bug(12, 0.41, 3.4)
		bug(24, 0.41, 2.8)
		bug(36, 0.41, 3)

		state.filming = spawn("camera", { filmed = state.hero, filmOffset = v(0, 1.1, 0), filmBack = 17, filmPitch = 0.08, filmLead = 0.3, filmLag = 0.25, filmRoom = v(0, 2.4, 0), filmLens = 26 })
		state.dome = true
		state.backdrop, state.zenith, state.clouds = v(0.85, 0.42, 0.3), v(0.12, 0.13, 0.34), 0.35
		state.sunFrom, state.sunLight = v(-0.9, 0.55, 0.8), v(2.6, 1.6, 1)
		state.skyLight, state.groundLight = v(0.25, 0.24, 0.4), v(0.16, 0.1, 0.1)
	end,

	step = function()
		local hero, clock = state.hero, frame()
		if clock == 1200 then
			-- Dois se foram; o terceiro passou por tudo, na ida e na volta, e o alcançou.
			local left = each("bug", "travel")
			assert(state.zapped == 2 and #left == 1 and vector.magnitude(left[1].at - hero.at) < 2, state.zapped)
		end
		-- O roteiro: anda, corre, salta o que estiver na frente, encara quem o alcança e volta correndo.
		local pace = if clock < 90 then 1.2 elseif clock < 420 then 3.9 elseif clock < 680 then 0 else -3.9
		if clock > 900 then pace = 0 end
		local way = math.sign(pace)
		local up = hero.speed.y
		if hero.grounded and way ~= 0 then
			local feet = hero.at - v(0, 0.55, 0)
			local wall = physics.cast(feet, feet + v(way * 0.9, 0, 0), { skip = hero, group = "roof" })
			local gap = not physics.cast(feet + v(way * 0.8, 0, 0), feet + v(way * 0.8, -1.5, 0), { skip = hero, group = "roof" })
			if wall or gap then up = 10 end
		end
		hero.speed = v(pace, up, 0)

		-- Parado, ele dá um choque em quem chega perto. O terceiro escapa e o persegue na volta.
		if pace == 0 and hero.plays == "" and state.zapped < 2 then
			for _, it in each("bug", "travel") do
				if vector.magnitude(it.at - hero.at) < 1.9 then
					hero.plays, state.prey = "zap", it
					hero.actorFacing = it.at - hero.at
					break
				end
			end
		end
		local prey = state.prey
		if prey:alive() and hero.playTime > 0.14 then
			-- O besouro voa para longe e cai para fora da cena.
			prey:remove("travel")
			prey.ghost, prey.fallScale = true, 2
			prey.speed = v(math.sign(prey.at.x - hero.at.x) * 5, 8, 0)
			after(1.5, "gone", prey)
			state.prey = entity
			state.zapped += 1
			state.shake = 0.35
		end
		if hero.plays == "" then hero.actorFacing = vector.zero end
	end,

	calls = {
		gone = function(it)
			it:destroy()
		end,
	},
}
