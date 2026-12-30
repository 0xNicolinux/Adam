<p align="center"><img src="docs/media/abertura.jpg" alt="A maçã da Adam, desenhada com letras, mordida e acesa por dentro" width="640"></p>

# Adam

Engine de jogos 2D, 2.5D e 3D, escrita em C++ com Vulkan. As regras do jogo são em [Luau](https://luau.org), as fases e as telas são arquivos de texto, e tudo muda com o jogo aberto.

**[Fazer o primeiro jogo](docs/guia.md)** · [Funções](docs/api.md) · [Campos](docs/campos.md) · [Imagens, modelos e sons](docs/assets.md) · [Como a engine funciona](docs/decisoes/README.md)

![Uma sala antiga de pedra, com sol entrando pelas janelas, mesa, cadeiras e barris](docs/media/vitrine.jpg)

| 2D | 2.5D |
|---|---|
| ![Uma gruta em pixel art, com tochas, cristais, um tanque de água e um robô](docs/media/gruta.jpg) | ![Uma vila em miniatura ao anoitecer, com casas, postes, um riacho e um robô em pixel art](docs/media/maquete.jpg) |

*Três cenas feitas na Adam, capturadas direto da engine.*

## O que ela faz

- **2D e 3D na mesma cena.** Um sprite recebe o mesmo sol, as mesmas lâmpadas e a mesma sombra que um modelo.
- **Luz calculada na hora:** luz que rebate, reflexos, neblina com volume, céu com nuvens e partículas.
- **Água** parada, de rio e um mar com ondas que quebram, onde as coisas boiam.
- **Física 2D e 3D,** com personagem que sobe escada e rampa, juntas e inimigos que acham o caminho.
- **Personagens** com ossos ou sprites, que misturam os movimentos conforme andam.
- **Fases grandes:** cenas, mapas de blocos e terrenos que abrem e fecham conforme a câmera anda, e podem ser escavados durante a partida.
- **Telas** parecidas com HTML e CSS, com teclado, mouse e controle, em várias línguas.
- **Som** com lugar, eco e música em camadas.
- **Shaders do próprio jogo,** em [Slang](https://shader-slang.org).
- **Salvar em qualquer ponto.** A partida inteira cabe em um arquivo e continua idêntica, o que também permite gravar partidas e usá-las como teste.

## Compilar

O sistema principal é o Linux. Você precisa de CMake 3.28, Ninja, Clang 20 e Python 3.11, ou mais novos, e de uma placa de vídeo com Vulkan 1.3. As bibliotecas são baixadas sozinhas.

```sh
git clone https://github.com/0xNicolinux/Adam.git
cd Adam
cmake --preset release
cmake --build build/release
```

O executável fica em `build/release/adam`. Nos exemplos abaixo, ele aparece só como `adam`.

No Windows, use o preset `windows` em um terminal do Visual Studio com o Clang. O suporte ainda é experimental e não foi conferido em um computador de verdade.

## Começar um jogo

```sh
adam --new ../meu-jogo     # cria um projeto pequeno que já roda
adam ../meu-jogo           # abre o jogo; F1 mostra o inspetor
```

Com o jogo aberto, salve qualquer arquivo e veja a mudança na hora. Este é um passo de `game.luau`, em que o herói anda e pega moedas:

```lua
step = function(input)
	local hero = state.hero
	hero.speed = vector.create((input.steer or 0) * 4, hero.speed.y, 0)
	for _, hit in hits() do
		if hit.second:has("coin") then hit.second:destroy() end
	end
end
```

Quando estiver pronto:

```sh
adam ../meu-jogo --check                                  # joga as partidas gravadas e confere
adam ../meu-jogo --pack ../entrega --name "Meu Jogo"      # uma pasta pronta para entregar
```

Quem recebe a pasta não precisa instalar nada. Todo jogo abre com a [abertura da Adam](docs/decisoes/abertura.md). `adam --help` lista o resto.

## O repositório

| Pasta | Conteúdo |
|---|---|
| `src/` | a engine, dividida em módulos; [camadas.toml](camadas.toml) diz qual usa qual |
| `docs/` | guia, referência e o motivo de cada escolha |
| `tools/` | sprites a partir do Blender e do Aseprite, e o que gera a abertura |
| `tests/` | os testes e as cenas que eles jogam |
| `scripts/` | conferência e pacote da engine |

Para mexer na engine, `bash scripts/check.sh` compila e roda todos os testes.

## Licença

A Adam é [MIT](LICENSE): use em jogos gratuitos ou vendidos. As bibliotecas que ela usa e as licenças delas estão em [decisões](docs/decisoes/README.md), e `adam --licenses` mostra os textos.

A sala da primeira imagem usa modelos e texturas da [Poly Haven](https://polyhaven.com), em CC0. O som da abertura usa gravações CC0 da [VCSL](https://github.com/sgossner/VCSL) e de [strangehorizon](https://archive.org/details/710593-strangehorizon-giltbronze-rain-2-13nov-2023), e as letras são da [JetBrains Mono](https://www.jetbrains.com/lp/mono/), sob a OFL.
