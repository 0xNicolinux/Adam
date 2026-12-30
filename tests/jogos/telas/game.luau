--!strict
local lasts = 180

local languages = { pt = "en", en = "pt" }

local function open(name, grabs)
	state.screen = name
	print("TELA", name)
	for _, panel in each("panel") do
		panel:destroy()
	end
	spawn("panel", { document = name .. ".rml", grabs = grabs, layer = 1 })
	if name == "pause" then
		spawn("panel", { document = "game.rml" })
	end
end

local function play()
	state.clock, state.points = lasts, 0
	open("game", false)
end

local back = {
	options = function() open("menu", true) end,
	game = function() open("pause", true) end,
	pause = function() open("game", false) end,
}

return {
	start = function()
		if state.language == "" then state.language = "pt" end
		state.eye = vector.create(0, 1.6, 7)
		state.toward = vector.create(0, 1, 0)
		state.sunFrom = vector.create(-0.5, 0.7, 0.5)
		state.backdrop = vector.create(0.1, 0.35, 0.5)
		spawn("look", { model = "box", at = vector.create(0, -0.25, 0), scale = vector.create(9, 0.5, 6), tint = vector.create(0.8, 0.6, 0.35) })
		for i = 0, 4 do
			spawn("look", { model = i % 2 == 0 and "sphere" or "ring", at = vector.create(i * 1.4 - 2.8, 0.6, 0), tint = vector.create(0.9 - i * 0.15, 0.3 + i * 0.1, 0.35) })
		end
		for i, label in { "wind", "tide", "current" } do
			spawn("spot", { label = label, gust = i * 0.3 })
		end
		open("menu", true)
	end,
	step = function(input)
		if input.play then play() end
		if input.menu then open("menu", true) end
		if input.options then open("options", true) end
		if input.resume then open("game", false) end
		if input.quit then state.quit = true end
		if input.volume then state.volume = input.volume end
		if input.language then state.language = languages[state.language] end
		if input.letters then state.textSize = input.letters end
		if input.vibrates ~= nil then state.vibration = input.vibrates and 1 or 0 end
		if input.back and back[state.screen] then back[state.screen]() end
		if state.screen == "game" then
			state.clock -= 1
			if input.jump and not state.jumping then state.points += 10 end
			state.jumping = input.jump == true
			if state.clock <= 0 then
				state.best = math.max(state.best, state.points)
				open("end", true)
			end
		end
	end,
}
