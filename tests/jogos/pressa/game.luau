--!strict
local v = vector.create

local function follow()
	local x = state.car.at.x
	state.eye, state.toward = v(x, 1.7, 7), v(x, 1.1, 0)
end

return {
	start = function()
		state.sunFrom, state.sunLight, state.skyLight = v(-0.5, 0.8, 0.5), v(2.4, 2.2, 1.9), v(0.4, 0.5, 0.7)
		state.groundLight, state.backdrop = v(0.2, 0.2, 0.18), v(0.5, 0.65, 0.8)
		state.lens, state.motionBlur = 45, 0.5
		spawn("look", { model = "box", at = v(0, -0.1, 0), scale = v(200, 0.2, 14), tint = v(0.3, 0.32, 0.34) })
		for i = -30, 30 do
			spawn("look", { model = "box", at = v(i * 2, 1.1, -3), scale = v(0.5, 2.2, 0.5), tint = if i % 2 == 0 then v(0.8, 0.25, 0.2) else v(0.85, 0.8, 0.7) })
		end
		state.car = spawn("look", { model = "box", at = v(-10, 0.7, 0), scale = v(2.2, 0.8, 1.2), tint = v(0.15, 0.4, 0.75) })
		-- Uma barra que gira no lugar: borra mais na ponta do que no meio.
		state.wheel = spawn("look", { model = "box", at = v(-8, 2.2, 0), scale = v(1.6, 0.16, 0.1), tint = v(0.95, 0.75, 0.2) })
		follow()
	end,
	step = function()
		local x = state.car.at.x + 0.3
		state.car.at, state.wheel.at = v(x, 0.7, 0), v(x + 2, 2.2, 0)
		state.wheel.turn = v(0, 0, frame() * 0.2)
		follow()
	end,
}
