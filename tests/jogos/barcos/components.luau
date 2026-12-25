-- Usa todos os tipos de campo. É a cena da prova de estado, não um modelo de jogo.
return {
	state = { score = 0, best = entity, phase = "calm" },
	drift = { place = vector.zero, pace = vector.zero },
	boat = { hp = 3, target = entity, name = "" },
	shot = { left = 0, owner = entity },
	wet = { since = 0 },
	sinking = { fast = false },
}
