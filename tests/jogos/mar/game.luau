--!strict
-- Uma prancha que freia até o tubo a alcançar e acelera até sair dele.
local v = vector.create
local STEP = 1 / 60
local PEEL, AGING, TRAVEL = 0.2, 1, 5

return {
	start = function()
		state.eye, state.toward, state.lens = v(8, 2.4, 9), v(1, 1.1, 0), 46
		state.sunFrom = v(0.45, 0.8, -0.42)
		state.sunLight = v(4.2, 3.85, 3.2)
		state.skyLight = v(0.55, 0.85, 1.15)
		state.groundLight = v(0.3, 0.33, 0.28)
		state.dome, state.backdrop, state.zenith = true, v(0.42, 0.85, 1.2), v(0.03, 0.22, 0.85)
		state.wave = spawn("wave", { waveAge = 1.6, peel = PEEL, travel = TRAVEL, aging = AGING, seabed = 4 })
		spawn("look", { model = "box", at = v(0, -4.5, 0), scale = v(2000, 1, 2000), tint = v(0.85, 0.72, 0.48) })
		state.board = spawn("board", "look", { model = "sphere", scale = v(1.6, 0.12, 0.5), tint = v(0.9, 0.3, 0.2) })
		state.board.at = waves.at(state.wave, state.board.u, 0)
	end,
	step = function(input)
		local wave, board = state.wave, state.board
		wave.at += v(0, 0, TRAVEL * STEP)
		wave.waveAge += AGING * STEP
		local wanted = if input.back then 1 elseif input.go then 9 else AGING / PEEL
		board.along += (wanted - board.along) * 0.05
		local at, normal = waves.at(wave, board.u, board.at.x + board.along * STEP)
		board.at = at
		-- O lugar mais perto é o próprio lugar, na água em que ela está e não no teto.
		assert(math.abs(waves.near(wave, at, board.u) - board.u) < 0.001)
		assert(normal.y > 0)
		local inside = waves.over(wave, at + v(0, 0.1, 0)) ~= nil
		if inside and not state.inside then state.tubes += 1 end
		if state.inside and not inside then state.exits += 1 end
		state.inside = inside
		state.eye += v(AGING / PEEL * STEP, 0, TRAVEL * STEP)
		state.toward += v(AGING / PEEL * STEP, 0, TRAVEL * STEP)
	end,
}
