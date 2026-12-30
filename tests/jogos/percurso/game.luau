--!strict
local v = vector.create
local stone, wood, blue, sand = v(0.42, 0.44, 0.5), v(0.55, 0.33, 0.16), v(0.12, 0.34, 0.62), v(0.62, 0.52, 0.36)

-- Um corpo que se vê: size da física vira scale do desenho.
local function solid(shape, at, size, tint, extra)
	local it = spawn("body", "look", { kind = "fixed", shape = shape, model = shape, at = at, size = size, scale = size, tint = tint, group = "floor" })
	for name, value in extra or {} do
		it[name] = value
	end
	return it
end

local function loose(shape, at, size, tint, flat, extra)
	local it = solid(shape, at, size, tint, extra)
	it.kind, it.flat, it.group = "dynamic", flat, ""
	if shape == "sphere" then it.scale = v(size.x, size.x, size.x) end
	return it
end

local function course(z, flat)
	local function at(x, y) return v(x, y, z) end
	solid("box", at(0, -0.5), v(12, 1, 4), stone)
	for i = 1, 5 do solid("box", at(3 + i * 0.45, i * 0.1), v(0.45, i * 0.2, 4), sand) end
	solid("box", at(7, 0.5), v(3.05, 1, 4), sand)
	solid("ramp", at(10, 0.5), v(3, 1, 4), stone, { turn = v(0, math.pi, 0) })
	solid("box", at(12, -0.5), v(12, 1, 4), stone)
	loose("box", at(13, 0.4), v(0.8, 0.8, 0.8), wood, flat, { mass = 15 })
	-- Uma bola na corda, no caminho.
	local beam = solid("box", at(16, 5), v(0.3, 0.3, 4), wood)
	local ball = loose("sphere", at(18.6, 3.5), v(0.9, 0, 0), v(0.7, 0.16, 0.1), flat, { mass = 10 })
	spawn("joint", { link = "rope", from = beam, to = ball, slack = 3 })
	-- O vão, com a barca que vai e volta.
	spawn("body", "look", "shuttle", {
		kind = "moved", group = "floor", model = "box", at = at(20.6, -0.2), home = at(21, -0.2), sway = v(1.75, 0, 0), size = v(2.4, 0.4, 3),
		scale = v(2.4, 0.4, 3), tint = blue, friction = 1,
	})
	solid("box", at(30, -0.5), v(12, 1, 4), stone)
	solid("ramp", at(27, 1), v(3.46, 2, 4), sand)
	solid("box", at(29.7, 1), v(2, 2, 4), sand)
	-- O elevador leva à última laje, que se atravessa por baixo.
	spawn("body", "look", "shuttle", {
		kind = "moved", group = "floor", model = "box", at = at(31.8, 1.8), home = at(31.8, 2.9), sway = v(0, 1.2, 0), size = v(2, 0.4, 3),
		scale = v(2, 0.4, 3), tint = blue,
	})
	solid("box", at(35, 3.9), v(4.2, 0.2, 4), wood, { oneWay = true })
	solid("cylinder", at(34.5, 1.9), v(0.7, 3.8, 0.7), stone)
	solid("box", at(37.3, 3), v(0.6, 8, 4), stone)
	spawn("walker", "look", "runner", {
		shape = "capsule", size = v(0.6, 1.8, 0), model = "capsule", scale = v(0.6, 0.6, 0.6), at = at(-4, 1), mass = 70, lane = z,
		pushForce = 300, flat = flat, tint = if flat then v(0.9, 0.55, 0.08) else v(0.1, 0.6, 0.35),
	})
end

-- O chão a esta distância adiante, se não for alto demais: na barca, ele só desce ou sobe um degrau. Na beira de um vão largo, ele espera a barca.
local function floorAt(runner, ahead)
	local highest = if runner.ground:alive() and runner.ground:has("shuttle") then 0.25 else 0.6
	local from = runner.at + v(ahead, 0, 0)
	local hit = physics.cast(from, from - v(0, 1.7, 0), { group = "floor" })
	return if hit and hit.distance > 0.9 - highest then hit else nil
end

local function walk(runner)
	local onFerry = runner.grounded and runner.ground:has("shuttle")
	local ahead = floorAt(runner, 0.9) or floorAt(runner, 1.2)
	local pace = runner.hurry
	if runner.grounded and not ahead and runner.at.x < 35 then -- depois disso, a parede é o fim
		pace, runner.waits = 0, runner.waits + 1
	elseif onFerry and ahead.entity == runner.ground then
		pace = 1.5
	end
	local side = if runner.flat then 0 else math.sin(frame() / 25) - (runner.at.z - runner.lane)
	runner.speed = v(pace, runner.speed.y, side)
	if runner.at.x > 36.5 and runner.grounded and not runner.done then
		runner.done = true
		state.arrived += 1
	end
end

local function step()
	for _, shuttle in each("shuttle") do
		shuttle.speed = (shuttle.home + shuttle.sway * math.sin((frame() + 1) / 70) - shuttle.at) * 60
	end
	for _, runner in each("runner") do
		walk(runner)
		assert(runner.at.y > -1, `o personagem caiu do percurso em {runner.at}`)
		assert(not runner.flat or runner.at.z == runner.lane, "a faixa 2D saiu do plano")
	end
	local first = 0
	for _, runner in each("runner") do first += runner.at.x / 2 end
	state.eye, state.toward = v(first + 1, 6, 17), v(first + 1.5, 1.6, -2)
	if frame() == 1100 then
		for _, runner in each("runner") do assert(runner.done, `um personagem parou em {runner.at}`) end
	end
end

return {
	start = function()
		course(-6, false)
		course(0, true)
		state.lens, state.dome, state.antialias = 36, true, true
		state.sunFrom, state.eye, state.toward = v(-0.5, 0.8, 0.6), v(0, 6, 17), v(0, 1.6, -2)
	end,
	step = step,
}
