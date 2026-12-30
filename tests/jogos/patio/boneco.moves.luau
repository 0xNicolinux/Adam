-- O que o boneco faz em cada situação. As regras só mudam a velocidade dele e, para golpear, plays.
local v = vector.create
local limbs = {
	{ bone = "hips", tip = "spine", radius = 0.1, mass = 12 },
	{ bone = "spine", tip = "neck", radius = 0.13, mass = 24, swing = 0.5, twist = 0.4, firm = 2 },
	{ bone = "head", reach = v(0, 0.12, 0), radius = 0.1, mass = 5, swing = 0.6, twist = 0.7 },
}
for _, side in { "L", "R" } do
	table.insert(limbs, { bone = `arm.{side}`, tip = `forearm.{side}`, radius = 0.05, mass = 3, swing = 1.5, twist = 0.8 })
	table.insert(limbs, { bone = `forearm.{side}`, tip = `hand.{side}`, radius = 0.04, mass = 2, hinge = v(1, 0, 0), least = -2.4, most = 0 })
	table.insert(limbs, { bone = `thigh.{side}`, tip = `shin.{side}`, radius = 0.075, mass = 9, swing = 1.1, twist = 0.3 })
	table.insert(limbs, { bone = `shin.{side}`, tip = `foot.{side}`, radius = 0.055, mass = 4, hinge = v(1, 0, 0), least = 0, most = 2.4 })
	table.insert(limbs, { bone = `foot.{side}`, reach = v(0, -0.03, 0.12), radius = 0.045, mass = 1, swing = 0.5, twist = 0.2 })
end

return {
	ground = {
		{ clip = "idle" },
		{ clip = "walk", speed = 1.5 },
		{ clip = "run", speed = 5 },
	},
	rise = "jump",
	fall = "fall",
	land = "land",
	plays = { slash = { clip = "slash", above = "spine" } },
	limbs = limbs,
}
