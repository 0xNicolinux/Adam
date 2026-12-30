-- A ruína no meio do caminho, com quatro tochas nos lugares marcados.
return {
	objects = {
		{ "look", "body", called = "walls", model = "ruina.map.luau", kind = "fixed", shape = "mesh", solid = "ruina.map.luau" },
		{ "scene", sceneFile = "tocha.scene.luau", at = vector.create(3.2, 2.2, 2.2) },
		{ "scene", sceneFile = "tocha.scene.luau", at = vector.create(10.8, 2.2, 2.2) },
		{ "scene", sceneFile = "tocha.scene.luau", at = vector.create(3.2, 2.2, 7.8), with = { flame = { localAt = vector.create(0, 0.2, -0.9) } } },
		{ "scene", sceneFile = "tocha.scene.luau", at = vector.create(10.8, 2.2, 7.8), with = { flame = { localAt = vector.create(0, 0.2, -0.9) } } },
	},
}
