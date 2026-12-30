--!strict
-- Duas pilhas de dez caixas, uma em 3D e outra em 2D, precisam ficar de pé por 60 segundos.
local function pile(x, flat)
	for level = 1, 10 do
		spawn("body", "crate", { at = vector.create(x, level - 0.5, 0), flat = flat, level = level })
	end
end

local function straight(crate: Entity)
	local side = vector.create(crate.at.x, 0, crate.at.z)
	if not crate.flat then
		side -= vector.create(10, 0, 0)
	else
		assert(crate.at.z == 0 and crate.turn.x == 0 and crate.turn.y == 0, "a pilha 2D saiu do plano")
	end
	assert(vector.magnitude(side) < 0.1, `a caixa {crate.level} andou {vector.magnitude(side)} m`)
	assert(math.abs(crate.at.y - (crate.level - 0.5)) < 0.05, `a caixa {crate.level} está em {crate.at.y} m`)
	assert(vector.magnitude(crate.turn) < 0.05, `a caixa {crate.level} girou {vector.magnitude(crate.turn)}`)
end

return {
	start = function()
		spawn("body", { kind = "fixed", at = vector.create(0, -0.5, 0), size = vector.create(60, 1, 60) })
		pile(0, true)
		pile(10, false)
	end,
	step = function()
		-- Mexer na gravidade acorda todos. Dormindo, qualquer pilha fica de pé.
		state.gravity = vector.create(0, if frame() % 2 == 0 then -9.81 else -9.8, 0)
		for _, crate in each("crate") do
			straight(crate)
		end
	end,
}
