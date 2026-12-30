-- De 256 a 384 m do vale. Os quatro pedaços saem da mesma imagem e emendam sem divisa.
return {
	heights = "relevo.png",
	size = vector.create(512, 36, 128),
	cut = { 256, 0, 128, 128 },
	paint = "pintura.png",
	layers = {
		{ image = "grama.png", relief = "grama_relevo.png", scale = 5 },
		{ image = "terra.png", relief = "terra_relevo.png", scale = 4, paint = 1 },
		{ image = "rocha.png", relief = "rocha_relevo.png", scale = 9, slope = { 34, 46 } },
	},
}
