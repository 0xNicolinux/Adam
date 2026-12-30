-- Uma árvore de formas simples, pronta para repetir.
return {
	objects = {
		{ "look", "body", called = "trunk", kind = "fixed", shape = "cylinder", size = vector.create(0.5, 3, 0.5), model = "cylinder",
			at = vector.create(0, 1.5, 0), scale = vector.create(0.5, 3, 0.5), tint = vector.create(0.13, 0.07, 0.035) },
		{ "look", "child", called = "low", parent = "trunk", model = "sphere", localAt = vector.create(0, 1.6, 0), scale = vector.create(3.6, 2.6, 3.6), tint = vector.create(0.05, 0.14, 0.035) },
		{ "look", "child", called = "middle", parent = "trunk", model = "sphere", localAt = vector.create(0.2, 3, 0.1), scale = vector.create(2.8, 2.3, 2.8), tint = vector.create(0.06, 0.17, 0.04) },
		{ "look", "child", called = "top", parent = "trunk", model = "sphere", localAt = vector.create(0, 4.3, 0), scale = vector.create(1.8, 2, 1.8), tint = vector.create(0.08, 0.2, 0.045) },
	},
}
