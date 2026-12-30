--!strict
local v = vector.create

return {
	start = function()
		state.eye, state.toward, state.lens = v(0, 215, 160), v(30, 165, -200), 55
		state.sunFrom, state.sunLight, state.skyLight = v(0.5, 0.4, -0.75), v(3, 2.5, 1.9), v(0.35, 0.5, 0.8)
		state.groundLight, state.dome = v(0.2, 0.2, 0.16), true
		state.zenith, state.backdrop, state.haze = v(0.12, 0.3, 0.7), v(0.6, 0.72, 0.85), 2500
		state.clouds = 0
		state.cloudThick, state.cloudBase, state.cloudTop, state.cloudCover, state.cloudShadow = 0.05, 60, 230, 0.68, 0.7
		spawn("look", { model = "box", at = v(0, -1, -600), scale = v(3000, 2, 3000), tint = v(0.25, 0.4, 0.2) })
		-- Uma torre baixa, uma que sai da camada e uma perto, que as nuvens cobrem em parte.
		for _, one in { { -90, 90, -160 }, { 60, 260, -240 }, { 150, 170, -90 } } do
			spawn("look", { model = "box", at = v(one[1], one[2] / 2, one[3]), scale = v(26, one[2], 26), tint = v(0.7, 0.45, 0.35) })
		end
	end,
	step = function() end,
}
