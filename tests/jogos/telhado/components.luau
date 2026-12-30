-- A prova de regras e movimento em 2D: um robô foge por um telhado e besouros vão atrás dele em volta de tudo.
-- As regras só mudam velocidades e plays; quem escolhe cada quadro é a engine.
return {
	state = { hero = entity, prey = entity, zapped = 0 },
	bug = {},
}
