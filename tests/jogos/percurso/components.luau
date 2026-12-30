-- A prova da física: escada, rampa, caixa, corda, plataformas e parede, em 3D (atrás) e em 2D (na frente).
return {
	state = { arrived = 0 },
	-- Anda sozinho para a direita; na faixa 3D, também de um lado para o outro.
	runner = { lane = 0.0, hurry = 4.0, waits = 0, done = false },
	shuttle = { home = vector.zero, sway = vector.zero },
}
