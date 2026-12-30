-- De 128 a 256 m do vale, contado a partir do meio.
return {
	objects = {
		{ "look", "body", called = "ground", model = "curva.terrain.luau", kind = "fixed", shape = "mesh", solid = "curva.terrain.luau", at = vector.create(-64, 0, -64) },
		{ "scene", sceneFile = "pinheiro.scene.luau", at = vector.create(-35.72, 5.41, -10.65), turn = vector.create(0, 4.42, 0) },
		{ "scene", sceneFile = "pedra.scene.luau", at = vector.create(-29.07, 4.56, 1.4), turn = vector.create(0, 3.39, 0) },
		{ "scene", sceneFile = "pedra.scene.luau", at = vector.create(-13.15, 4.15, -8.05), turn = vector.create(0, 5.77, 0) },
		{ "scene", sceneFile = "pedra.scene.luau", at = vector.create(-35.23, 4.43, -9.29), turn = vector.create(0, 0.7, 0) },
		{ "scene", sceneFile = "pinheiro.scene.luau", at = vector.create(6.17, 3.85, -31.05), turn = vector.create(0, 4.91, 0) },
	},
}
