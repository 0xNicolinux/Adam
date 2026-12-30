-- speed é a velocidade em que o pé desenhado não escorrega.
return {
	ground = {
		{ clip = "idle" },
		{ clip = "walk", speed = 1.2 },
		{ clip = "run", speed = 3.9 },
	},
	rise = "jump",
	fall = "fall",
	land = "land",
	plays = { zap = "zap" },
}
