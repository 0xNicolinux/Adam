--!strict
local names = { "Aurora", "Maré", "Coral" }

local function launch()
	spawn("drift", "boat", {
		place = vector.create(random(-20, 20), 0, random(-20, 20)),
		name = names[random(1, #names)],
	})
end

local function start()
	for _ = 1, 40 do
		launch()
	end
end

local function aim(boat, boats)
	if boat.target:alive() and boat.target ~= boat then
		return
	end
	boat.target = boats[random(1, #boats)]
end

local function sail(input)
	local boats = each("boat", "drift")
	local wind = if input.right then 0.02 elseif input.left then -0.02 else 0
	for _, boat in boats do
		aim(boat, boats)
		local toward = boat.target.place - boat.place
		boat.pace = boat.pace * 0.98 + toward * 0.0005 + vector.create(wind, 0, 0)
		boat.place += boat.pace
		if random() < 0.03 then
			spawn("drift", "shot", { place = boat.place, pace = toward * 0.05, left = 40, owner = boat })
		end
	end
end

local function hit(boat, shot)
	boat.hp -= 1
	if boat.hp == 1 and not boat:has("sinking") then
		boat:add("sinking")
		boat.fast = random() < 0.5
	end
	if boat:has("wet") then
		boat:remove("wet")
	else
		boat:add("wet")
		boat.since = frame()
	end
	if boat.hp <= 0 then
		boat:destroy()
		state.score += 1
		if shot.owner:alive() then
			state.best = shot.owner
		end
	end
	shot:destroy()
end

local function shoot()
	for _, shot in each("shot", "drift") do
		shot.place += shot.pace
		shot.left -= 1
		if shot.left <= 0 then
			shot:destroy()
			continue
		end
		for _, boat in each("boat", "drift") do
			if boat ~= shot.owner and vector.magnitude(boat.place - shot.place) < 1 then
				hit(boat, shot)
				break
			end
		end
	end
end

return {
	start = start,
	step = function(input)
		sail(input)
		shoot()
		if #each("boat") < 40 then
			launch()
		end
		state.phase = if state.score > 30 then "storm" elseif input.fire then "alarm" else "calm"
	end,
}
