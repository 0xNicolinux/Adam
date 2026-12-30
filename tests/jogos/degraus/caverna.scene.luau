-- Um pedaço de 48 m da fase, contado a partir do meio dele.
return {
	objects = {
		{ "look", called = "blocks", model = "caverna.map.luau", at = vector.create(-24, 0, 0) },
		{ "body", kind = "fixed", shape = "mesh", solid = "caverna.map.luau", at = vector.create(-24, 0, 0) },
		{ "body", kind = "fixed", shape = "mesh", solid = "caverna.map.luau#ledges", at = vector.create(-24, 0, 0) },
		{ "scene", sceneFile = "tocha.scene.luau", at = vector.create(-16, 7, -0.4) },
		{ "scene", sceneFile = "tocha.scene.luau", at = vector.create(-5, 7.5, -0.4) },
		{ "scene", sceneFile = "tocha.scene.luau", at = vector.create(6, 6.5, -0.4), with = { flame = { light = vector.create(0.3, 0.7, 1) }, wick = { tint = vector.create(0.3, 0.7, 1) } } },
		{ "scene", sceneFile = "tocha.scene.luau", at = vector.create(18, 8, -0.4) },
		{ "scene", sceneFile = "caixa.scene.luau", at = vector.create(-9.5, 4.5, 0) },
		{ "scene", sceneFile = "caixa.scene.luau", at = vector.create(12, 5.5, 0) },
	},
}
