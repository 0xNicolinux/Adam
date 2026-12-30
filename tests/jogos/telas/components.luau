-- A prova da interface: um menu inteiro, que dá para jogar só com o controle.
return {
	-- screen: menu, options, game, pause ou end.
	state = { screen = "menu", clock = 0, points = 0, jumping = false },
	kept = { best = 0 },
	spot = { label = "", gust = 0 },
}
