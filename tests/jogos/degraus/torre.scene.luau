-- Um pedaço de 48 m da fase, contado a partir do meio dele.
return {
	objects = {
		{ "look", called = "blocks", model = "torre.map.luau", at = vector.create(-24, 0, 0) },
		{ "body", kind = "fixed", shape = "mesh", solid = "torre.map.luau", at = vector.create(-24, 0, 0) },
		{ "body", kind = "fixed", shape = "mesh", solid = "torre.map.luau#ledges", at = vector.create(-24, 0, 0) },
		{ "scene", sceneFile = "tocha.scene.luau", at = vector.create(9.2, 7, -0.4) },
		{ "scene", sceneFile = "tocha.scene.luau", at = vector.create(16.5, 13, -0.4) },
		{ "scene", sceneFile = "caixa.scene.luau", at = vector.create(-6, 8.5, 0) },
		{ "scene", sceneFile = "caixa.scene.luau", at = vector.create(-5, 8.5, 0) },
		{ "scene", sceneFile = "caixa.scene.luau", at = vector.create(-5.5, 9.5, 0) },
	},
}
