-- Uma tocha de parede: o cabo, a chama e a luz dela, presos uns aos outros.
return {
	objects = {
		{ "look", called = "handle", model = "cylinder", scale = vector.create(0.12, 0.6, 0.12), tint = vector.create(0.25, 0.16, 0.1) },
		{ "look", "child", called = "wick", parent = "handle", localAt = vector.create(0, 0.38, 0), model = "sphere", scale = vector.create(0.22, 0.3, 0.22), tint = vector.create(1, 0.55, 0.2), glow = 6 },
		{ "lamp", "child", called = "flame", parent = "wick", localAt = vector.create(0, 0.2, 0.9), light = vector.create(1, 0.6, 0.3), power = 14, reach = 11 },
	},
}
