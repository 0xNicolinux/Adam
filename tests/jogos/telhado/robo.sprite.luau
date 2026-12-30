-- O robô, desenhado por tests/ferramentas/folha.py. Cada movimento é a coluna e a linha do primeiro quadro.
return {
	image = "robo.png",
	relief = "robo_relevo.png",
	cell = 48,
	tall = 1.92,
	foot = 3,
	middle = -2,
	clips = {
		idle = { 0, 0, count = 4, rate = 4 },
		walk = { 0, 1, count = 8, rate = 10.7 },
		run = { 0, 2, count = 8, rate = 16 },
		jump = { 0, 3, count = 2, rate = 10 },
		fall = { 2, 3, count = 2, rate = 8 },
		land = { 4, 3, count = 3, rate = 14 },
		zap = { 0, 4, count = 5, rate = 14 },
	},
}
