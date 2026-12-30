-- Uma caixa solta, pronta para repetir.
return {
	objects = {
		{ "look", "body", called = "crate", model = "box", size = vector.one, tint = vector.create(0.3, 0.16, 0.06), mass = 12, flat = true },
		{ "look", "child", parent = "crate", model = "box", localAt = vector.create(0, 0, 0), scale = vector.create(1.04, 0.16, 1.04), tint = vector.create(0.1, 0.05, 0.025) },
	},
}
