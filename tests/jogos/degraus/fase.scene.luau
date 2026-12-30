-- A fase inteira: a luz, a câmera e os três pedaços, que só existem com a câmera por perto.
return {
	state = {
		lens = 32,
		sunFrom = vector.create(-0.5, 1, 0.7),
		sunLight = vector.create(3, 2.7, 2.2),
		skyLight = vector.create(0.3, 0.4, 0.55),
		groundLight = vector.create(0.14, 0.12, 0.08),
		backdrop = vector.create(0.5, 0.72, 0.9),
	},
	objects = {
		{ "scene", called = "field", sceneFile = "campo.scene.luau", openWithin = 58 },
		{ "scene", called = "cave", sceneFile = "caverna.scene.luau", at = vector.create(48, 0, 0), openWithin = 58 },
		{ "scene", called = "tower", sceneFile = "torre.scene.luau", at = vector.create(96, 0, 0), openWithin = 58 },
		{ "walker", "look", called = "hero", shape = "capsule", size = vector.create(0.7, 1.7, 0), flat = true, model = "capsule",
			scale = vector.create(0.7, 0.567, 0.7), at = vector.create(-20, 4, 0), mass = 60, pushForce = 400, tint = vector.create(0.6, 0.09, 0.03) },
	},
}
