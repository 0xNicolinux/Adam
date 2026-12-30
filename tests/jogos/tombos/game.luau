--!strict
local up = vector.create(0, 1, 0)
local side = vector.create(1, 0, 0)

local function limb(doll, base, at, size)
	return spawn("body", "part", { at = base + at, shape = "capsule", size = size, mass = 4, owner = doll })
end

local function tie(doll, from, to, fromPin, toPin, values)
	local joint = spawn("joint", "part", { from = from, to = to, fromPin = fromPin, toPin = toPin, owner = doll })
	for name, value in values do
		joint[name] = value
	end
end

local cone = { link = "cone", swing = 0.8, twist = 0.4, strength = 30 }
local knee = { link = "hinge", fromAxis = side, toAxis = side, swing = 1.4, strength = 20 }

local function ragdoll(base)
	local doll = spawn("doll")
	local chest = spawn("body", "part", { at = base, size = vector.create(0.4, 0.6, 0.25), mass = 30, owner = doll })
	local head = spawn("body", "part", {
		at = base + vector.create(0, 0.45, 0), shape = "sphere", size = vector.create(0.26, 0, 0), mass = 5, owner = doll,
	})
	tie(doll, chest, head, up * 0.3, up * -0.15, cone)
	for _, x in { -0.27, 0.27 } do
		local arm = limb(doll, base, vector.create(x, 0, 0), vector.create(0.12, 0.55, 0))
		tie(doll, chest, arm, vector.create(x, 0.25, 0), up * 0.25, cone)
	end
	for _, x in { -0.12, 0.12 } do
		local thigh = limb(doll, base, vector.create(x, -0.55, 0), vector.create(0.16, 0.45, 0))
		local shin = limb(doll, base, vector.create(x, -1, 0), vector.create(0.13, 0.45, 0))
		tie(doll, chest, thigh, vector.create(x, -0.32, 0), up * 0.23, cone)
		tie(doll, thigh, shin, up * -0.225, up * 0.225, knee)
	end
end

local function door()
	local post = spawn("body", { kind = "fixed", at = vector.create(-4, 1, 0), size = vector.create(0.2, 2, 0.2) })
	local leaf = spawn("body", { at = vector.create(-3.3, 1.05, 0), size = vector.create(1, 1.9, 0.08), mass = 8 })
	spawn("joint", {
		from = post, to = leaf, link = "hinge", swing = 1.5,
		fromPin = vector.create(0.15, 0, 0), toPin = vector.create(-0.55, -0.05, 0),
	})
end

local function start()
	spawn("body", { kind = "fixed", at = vector.create(0, -0.5, 0), size = vector.create(40, 1, 40), friction = 0.8 })
	spawn("body", "lift", { kind = "moved", at = vector.create(3, 0.3, 0), size = vector.create(2, 0.2, 2) })
	spawn("body", { at = vector.create(3, 1, 0), size = vector.create(0.6, 0.6, 0.6) })
	for i = 1, 6 do
		spawn("body", { at = vector.create(6, i * 0.5 - 0.25, 0), size = vector.create(0.5, 0.5, 0.5), flat = true })
	end
	door()
	ragdoll(vector.create(0, 3, 0))
end

local function throw()
	local from = vector.create(random() * 4 - 2, 2 + random(), 8)
	local angle = random() * 0.4 - 0.2
	spawn("body", "ball", {
		shape = "sphere", size = vector.create(0.5, 0, 0), mass = 6, bounce = 0.4, at = from, born = frame(),
		speed = vector.create(math.sin(angle), 0.1, -math.cos(angle)) * 14,
	})
end

-- O que é do boneco sai com ele. Um pouco antes, um membro se solta.
local function retire(doll)
	doll.fallen += 1
	for _, part in each("part") do
		if part.owner == doll and (doll.fallen == 200 or doll.fallen == 150 and part:has("joint") and part.link == "hinge") then
			part:destroy()
		end
	end
	if doll.fallen == 200 then
		doll:destroy()
	end
end

local function count()
	for _, hit in hits() do
		state.hitCount += 1
		state.hardest = math.max(state.hardest, hit.impact)
	end
	state.bodies = #each("body")
end

return {
	start = start,
	step = function()
		if frame() % 100 == 50 then
			state.wave += 1
			ragdoll(vector.create(random(-2, 2), 3, random(-1, 1)))
		end
		if frame() % 12 == 0 then
			throw()
		end
		for _, ball in each("ball") do
			if frame() - ball.born > 90 then
				ball:destroy()
			end
		end
		for _, lift in each("lift") do
			lift.speed = up * math.cos(frame() / 30)
		end
		for _, doll in each("doll") do
			retire(doll)
		end
		count()
	end,
}
