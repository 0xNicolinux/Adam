-- Um pedaço de 48 m da fase, contado a partir do meio dele.
return {
	objects = {
		{ "look", called = "blocks", model = "campo.map.luau", at = vector.create(-24, 0, 0) },
		{ "body", kind = "fixed", shape = "mesh", solid = "campo.map.luau", at = vector.create(-24, 0, 0) },
		{ "body", kind = "fixed", shape = "mesh", solid = "campo.map.luau#ledges", at = vector.create(-24, 0, 0) },
		{ "scene", sceneFile = "caixa.scene.luau", at = vector.create(-1.5, 3.5, 0) },
		{ "scene", sceneFile = "caixa.scene.luau", at = vector.create(-1.5, 4.5, 0) },
		{ "scene", sceneFile = "caixa.scene.luau", at = vector.create(16.5, 8.5, 0) },
	},
}
