--!strict
local v = vector.create

return {
	start = function()
		scenes.open("fase.scene.luau")
		state.hero = scenes.find("hero")
		state.eye, state.toward = state.hero.at + v(3, 3, 21), state.hero.at + v(3, 2, 0)
	end,
	step = function()
		local hero = state.hero
		-- Pula quando um passo adiante há algo mais alto que um degrau, ou um vão.
		local ahead = hero.at + v(1.1, 0, 0)
		local wall = physics.cast(hero.at - v(0, 0.3, 0), ahead - v(0, 0.3, 0))
		local lift = hero.speed.y
		if hero.grounded and wall and wall.normal.y < 0.5 then lift = 8.6 end
		hero.speed = v(if hero.at.x < 118 then 6 else 0, lift, 0)
		state.eye = vector.lerp(state.eye, hero.at + v(3, 3, 21), 0.08)
		state.toward = v(state.eye.x, state.eye.y - 1, 0)
	end,
}
