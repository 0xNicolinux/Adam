-- Usa todos os tipos de campo. É a cena da prova de estado, não um modelo de jogo.
return {
	state = { score = 0, best = entity, phase = "calm" },
	body = { at = vector.zero, speed = vector.zero },
	boat = { hp = 3, target = entity, name = "" },
	shot = { left = 0, owner = entity },
	wet = { since = 0 },
	sinking = { fast = false },
}
