-- O vale inteiro: a luz, o ar da manhã e os quatro pedaços. A neblina esconde os que ainda não foram abertos.
return {
	state = {
		lens = 55,
		dome = true,
		haze = 48,
		clouds = 0.35,
		sunFrom = vector.create(-0.55, 0.5, 0.45),
		sunLight = vector.create(3.4, 2.7, 1.9),
		skyLight = vector.create(0.3, 0.38, 0.5),
		groundLight = vector.create(0.12, 0.11, 0.07),
		backdrop = vector.create(0.62, 0.68, 0.72),
		zenith = vector.create(0.1, 0.26, 0.55),
		exposure = 0.85,
	},
	objects = {
		{ "scene", called = "mouth", sceneFile = "foz.scene.luau", at = vector.create(64, 0, 64), openWithin = 330 },
		{ "scene", called = "bend", sceneFile = "curva.scene.luau", at = vector.create(192, 0, 64), openWithin = 330 },
		{ "scene", called = "gorge", sceneFile = "garganta.scene.luau", at = vector.create(320, 0, 64), openWithin = 330 },
		{ "scene", called = "lookout", sceneFile = "mirante.scene.luau", at = vector.create(448, 0, 64), openWithin = 330 },
		{ "walker", "look", called = "hero", shape = "capsule", size = vector.create(0.6, 1.8, 0), model = "capsule", scale = vector.create(0.6, 0.6, 0.6),
			at = vector.create(8, 4.62, 73.8), mass = 70, tint = vector.create(0.6, 0.09, 0.03) },
	},
}
