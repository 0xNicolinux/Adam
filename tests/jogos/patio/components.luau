-- A prova de regras e movimento em 3D: um boneco atravessa um pátio, e três outros dão a volta em tudo atrás dele.
-- As regras só dizem aonde ir, a que velocidade e quando golpear.
return {
	state = { hero = entity, foe = entity, stage = 0, felled = 0, rest = 0 },
	chaser = {},
}
