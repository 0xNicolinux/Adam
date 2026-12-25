--!strict
local function block(at, size, tint)
	return spawn("look", "body", { model = "box", at = at, size = size, scale = size, tint = tint, mass = 4, friction = 0.7 })
end

local function lampAt(t)
	return vector.create(math.sin(t * 1.6) * 2.2, 2.7 - math.abs(math.sin(t * 1.6)) * 0.35, 1.7)
end

local function move()
	local t = frame() / 60
	state.bulb.at = lampAt(t)
	state.globe.at = lampAt(t) + vector.create(0, 0.13, 0)
	state.hoop.turn = vector.create(0, t * 2, 0)
	state.walker.at = vector.create(-2.6 + t * 0.55, 0.75 + math.abs(math.sin(t * 9)) * 0.06, 1)
	-- Uma bola derruba a torre aos dois segundos.
	if frame() == 90 then
		spawn("look", "body", {
			model = "sphere", shape = "sphere", at = vector.create(4.5, 1.1, 0), size = vector.create(0.6, 0, 0),
			scale = vector.create(0.6, 0.6, 0.6), tint = vector.create(0.75, 0.2, 0.15), mass = 14, bounce = 0.3,
			speed = vector.create(-8, 1.5, 0),
		})
	end
end

return {
	start = function()
		state.eye = vector.create(0.8, 3.4, 9)
		state.toward = vector.create(0, 1.05, 0)
		state.lens = 34
		state.sunFrom = vector.create(0.3, 1, 0.5)
		state.sunLight = vector.create(0.12, 0.15, 0.25)
		state.skyLight = vector.create(0.06, 0.08, 0.15)
		state.groundLight = vector.create(0.03, 0.03, 0.04)
		state.backdrop = vector.create(0.02, 0.03, 0.06)
		state.exposure = 1.4
		local floor = block(vector.create(0, -0.25, 0), vector.create(10, 0.5, 6), vector.create(0.4, 0.42, 0.45))
		local wall = block(vector.create(0, 2, -2.2), vector.create(10, 4, 0.3), vector.create(0.45, 0.38, 0.36))
		floor.kind = "fixed"
		wall.kind = "fixed"
		for level = 0, 4 do
			local tint = if level % 2 == 0 then vector.create(0.7, 0.5, 0.2) else vector.create(0.25, 0.5, 0.55)
			block(vector.create(1.7, level * 0.42 + 0.21, 0), vector.create(0.55, 0.42, 0.55), tint)
		end
		state.hoop = spawn("look", {
			model = "ring", at = vector.create(-0.3, 1.1, -0.7), scale = vector.create(1.1, 1.1, 1.1),
			tint = vector.create(0.3, 0.6, 0.35),
		})
		state.walker = spawn("look", { image = "robo.png", relief = "robo_relevo.png", scale = vector.create(1.125, 1.5, 1) })
		state.globe = spawn("look", { model = "sphere", scale = vector.create(0.15, 0.15, 0.15), tint = vector.create(1, 0.8, 0.5), glow = 9 })
		state.bulb = spawn("lamp", { light = vector.create(1, 0.72, 0.42), power = 9, reach = 12 })
		move()
	end,
	step = move,
}
