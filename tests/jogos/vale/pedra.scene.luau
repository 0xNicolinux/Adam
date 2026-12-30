-- Duas pedras meio enterradas.
return {
	objects = {
		{ "look", "body", kind = "fixed", shape = "sphere", size = vector.create(1.5, 0, 0), model = "sphere", at = vector.create(0, 0.1, 0),
			scale = vector.create(1.6, 1.4, 1.5), image = "rocha.png", relief = "rocha_relevo.png" },
		{ "look", model = "sphere", at = vector.create(1.1, 0, 0.3), scale = vector.create(0.8, 0.7, 0.9), image = "rocha.png", relief = "rocha_relevo.png" },
	},
}
