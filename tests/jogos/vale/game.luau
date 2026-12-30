--!strict
local v = vector.create

-- O meio do caminho, o mesmo de tests/ferramentas/fases.py.
local function trail(x) return 64 + 17 * math.sin(x / 47) + 7 * math.sin(x / 19 + 1) end

local function follow(hero, share)
	local x = hero.at.x
	local eye = v(x - 6.5, hero.at.y + 2.6, trail(x - 6.5))
	local toward = v(x + 8, hero.at.y + 0.6, trail(x + 8))
	state.eye = vector.lerp(state.eye, eye, share)
	state.toward = vector.lerp(state.toward, toward, share)
end

return {
	start = function()
		scenes.open("fase.scene.luau")
		state.hero = scenes.find("hero")
		follow(state.hero, 1)
	end,
	step = function()
		local hero = state.hero
		local ahead = v(hero.at.x + 2, 0, trail(hero.at.x + 2)) - v(hero.at.x, 0, hero.at.z)
		local pace = if hero.at.x < 500 then 7 else 0
		local go = vector.normalize(ahead) * pace
		hero.speed = v(go.x, hero.speed.y, go.z)
		follow(hero, 0.1)
	end,
}
