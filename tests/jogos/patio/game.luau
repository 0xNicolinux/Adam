--!strict
local v = vector.create

-- Aonde o herói vai, e a que velocidade. O muro baixo do meio ele salta; a rampa leva à plataforma.
local path = {
	{ at = v(-7, 0, 7), pace = 1.5 },
	{ at = v(7, 0, 7), pace = 5 },
	{ at = v(9.5, 1.6, -3.5), pace = 5 },
	{ at = v(1, 0, -7.5), pace = 5 },
	{ at = v(-3, 0, -7.5), pace = 1.5 },
}

local function solid(at, size, tint, more)
	local it = spawn("body", "look", { kind = "fixed", at = at, size = size, scale = size, model = "box", tint = tint })
	for name, value in more or {} do
		it[name] = value
	end
end

local function doll(at, tint)
	return spawn("walker", "look", "actor", "travel", {
		shape = "capsule", size = v(0.6, 1.8, 0), at = at + v(0, 0.91, 0), mass = 70,
		model = "boneco.glb", actorMoves = "boneco.moves.luau", tint = tint,
	})
end

return {
	start = function()
		local stone, wall, clay = v(0.36, 0.35, 0.33), v(0.55, 0.5, 0.42), v(0.45, 0.2, 0.12)
		solid(v(0, -0.5, 0), v(34, 1, 26), stone, { friction = 0.9 })
		for i = -8, 8 do
			spawn("look", { model = "box", at = v(i * 2, 0, 0), scale = v(0.07, 0.03, 26), tint = v(0.22, 0.22, 0.22) })
		end
		-- Os muros altos partem o pátio em corredores.
		solid(v(-4.5, 1.25, 3.5), v(15, 2.5, 0.5), wall)
		solid(v(3, 1.25, -1), v(0.5, 2.5, 9.5), wall)
		solid(v(-6, 1.25, -3.5), v(10, 2.5, 0.5), wall)
		solid(v(1, 0.4, 7), v(0.5, 0.8, 6.5), clay)
		-- A plataforma e a rampa que sobe para +x.
		solid(v(11, 0.8, -3), v(6, 1.6, 5), clay)
		solid(v(6, 0.8, -3), v(4, 1.6, 3), clay, { shape = "ramp", model = "ramp" })
		for i, at in { v(-1.5, 0.5, 0), v(-7, 0.5, 0.5), v(8, 0.5, 2.5), v(-9.5, 0.5, -7) } do
			solid(at, v(1, 1, 1) * (0.9 + i % 2 * 0.3), clay)
		end
		for _, at in { v(-10, 3.2, 3.5), v(3, 3.2, 3.6), v(-1.2, 3.2, -3.5) } do
			spawn("look", { model = "cylinder", at = at - v(0, 0.4, 0), scale = v(0.08, 0.8, 0.08), tint = v(0.1, 0.1, 0.1) })
			spawn("look", { model = "sphere", at = at, scale = v(0.3, 0.3, 0.3), tint = v(1, 0.7, 0.4), glow = 5 })
			spawn("lamp", { at = at + v(0, 0.1, 0.4), light = v(1, 0.62, 0.32), power = 22, reach = 9 })
		end

		state.hero = doll(v(-11, 0, 7), v(1, 1, 1))
		state.hero.goJump = 1.2
		state.hero.goDrop = 2
		for _, at in { v(-8, 0, 1.8), v(0.5, 0, 1), v(8, 0, -8) } do
			local it = doll(at, v(0.35, 0.55, 0.9))
			it:add("chaser")
			it.goAfter, it.goSpeed, it.goNear, it.goJump, it.goDrop = state.hero, 3.4, 0.5, 1.2, 2
		end

		state.filming = spawn("camera", {
			cameraStyle = "behind", filmed = state.hero, filmOffset = v(0, 0.7, 0), filmBack = 7.5, filmPitch = 0.42,
			filmYaw = -1.2, filmSwing = 1.4, filmLag = 0.12, filmLens = 45,
		})
		state.dome = true
		state.backdrop, state.zenith, state.clouds = v(0.55, 0.5, 0.52), v(0.13, 0.2, 0.42), 0.45
		state.sunFrom, state.sunLight = v(-0.6, 0.8, 0.5), v(2.4, 1.9, 1.4)
		state.skyLight, state.groundLight = v(0.26, 0.3, 0.42), v(0.14, 0.12, 0.1)
	end,

	step = function()
		local hero = state.hero
		if frame() == 1000 then assert(state.felled == 3, `derrubou {state.felled}, na parada {state.stage}`) end
		if state.stage == 0 or (hero.goDone and state.stage < #path) then
			state.stage += 1
			hero.goTo, hero.goSpeed = path[state.stage].at, path[state.stage].pace
			hero.goDone = false
		end
		if state.stage < #path or not hero.goDone then return end

		-- No fim do caminho, ele se vira e golpeia quem chega perto.
		state.rest = math.max(state.rest - 1, 0)
		if hero.plays == "" and state.rest == 0 then
			hero.actorFacing = vector.zero
			for _, it in each("chaser") do
				if not it.limp and vector.magnitude(it.at - hero.at) < 1.5 then
					hero.plays, state.foe = "slash", it
					break
				end
			end
		end
		local foe = state.foe
		if not foe:alive() or foe.limp then return end
		local away = (foe.at - hero.at) * v(1, 0, 1)
		hero.actorFacing = away
		if hero.plays == "slash" and hero.playTime >= 0.27 then
			foe.limpPush = vector.normalize(away) * 3.5 + v(0, 1.2, 0)
			foe.limp = true
			state.felled += 1
			state.rest = 30
			state.shake = 0.3
		end
	end,
}
