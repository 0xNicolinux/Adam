# Serviços Lua para jogos 2D

A API em [src/core/api](../src/core/api) está disponível em `step(s,input)`, inclusive no modo restrito. O jogo escolhe a ordem dos serviços. Eles não avançam quando o agente apenas consulta o estado ou captura uma imagem.

Mantenha em `s` tudo que deve aparecer no histórico e no replay. Use valores que sobrevivam ao ciclo Lua → JSON → Lua. Não guarde funções, referências circulares ou tabelas com chaves numéricas e textuais misturadas. Para ausências, prefira omitir o campo. Uma tabela vazia vira objeto JSON.

## Exemplo mínimo

Crie um projeto com `python3 tools/adam.py new games/teste --brief build/briefing.json`. Substitua a função de game.lua pelo código abaixo. Em um segundo simulado o quadrado salta do vermelho para o amarelo e emite partículas. O desenho delas exige o segundo trecho.

```lua
function step(s,input)
  local actor=adam.find(s,"actor")
  if s.frame==0 then
    s.fx={seed=123,capacity=48}
    s.camera={x=480,y=270,zoom=1}
    actor.color="ff4540"
    adam.schedule(s,"pulse",60,"spark",12,60)
  end
  adam.particles(s.fx)
  local events=adam.poll(s)
  for n=1,#events do
    local evt=events[n]
    if evt.name=="spark" then
      actor.color="ffbb22"
      adam.burst(s.fx,evt.data,{
        x=actor.x+actor.w/2, y=actor.y+actor.h/2,
        speed=180, gravity=260, life=40, size=4, color=0xffbb22
      })
    end
  end
  s.screen={adam.project(s.camera,actor.x,actor.y)}
  return s
end
```

O arquivo opcional draw.lua pode ler diretamente as posições acima. As partículas usam coordenadas de tela neste exemplo, pois a câmera está centralizada e o zoom é 1.

```lua
function draw(s)
  box(0,0,960,540,0x151931)
  local a=s.entities[1]
  local screen=s.screen or {a.x,a.y}
  box(screen[1],screen[2],a.w,a.h,a.color=="ffbb22" and 0xffbb22 or 0xff4540)
  local particles=(s.fx and s.fx.particles) or {}
  for n=1,#particles do
    local p=particles[n]
    box(p.x,p.y,p.size,p.size,p.color)
  end
end
```

Valide com `build/adam --game games/teste --restricted --headless --frames 75 --shot build/spark.bmp`. A primeira chamada de step lê frame zero e a engine incrementa o contador depois de executar a função. Portanto, o primeiro evento acima aparece no estado retornado pelo passo 61.

## Eventos e temporizadores

| Função | Contrato |
|---|---|
| `adam.emit(s,name,data)` | Coloca um evento em s.events. data é opcional. |
| `adam.schedule(s,id,delay,name,data,period)` | Programa evento em s.frame + delay. Uma nova chamada com o mesmo id substitui o timer. delay é inteiro não negativo. period é opcional e precisa ser inteiro positivo. |
| `adam.cancel(s,id)` | Remove um timer e devolve verdadeiro se o encontrou. |
| `adam.poll(s)` | Entrega a fila de eventos na ordem de emissão, seguida pelos timers vencidos na ordem de registro. Cada item contém name, frame, data opcional e timer quando agendado. |

Chame poll uma vez por passo. Eventos emitidos durante o consumo entram no próximo lote. Se o jogo pular consultas, um timer repetitivo vencido emite uma única vez e volta à cadência original. Use nomes textuais estáveis nos eventos e timers. A fila e os timers são visíveis em `--trace`.

## Animação, interpolação e câmera

- `adam.animation({frames={"a","b","c"},ticks=3,loop=false},tick)` devolve o valor, índice Lua e indicador de término. tick começa em zero. Com três passos por imagem, a última aparece em 6 e o término ocorre em 9. O último valor permanece visível. O padrão é repetir com ticks=1.
- `adam.tween(a,b,elapsed,duration,easing)` interpola dois números. elapsed e duration usam a mesma unidade. A duração deve ser positiva. O resultado para nos extremos. Curvas disponíveis incluem linear, smooth, in e out.
- `adam.project(cam,x,y)` e `adam.unproject(cam,x,y)` transformam pares de coordenadas entre mundo e tela. cam.x e cam.y são o centro no mundo. O zoom deve ser positivo e usa 1 por padrão. cam.w e cam.h têm padrão 960 × 540. Multiplique larguras e alturas pelo zoom ao desenhar.
- `adam.follow(cam,x,y,blend,bounds)` move o centro em direção ao alvo. O fator varia de 0 a 1 e o padrão 1 acompanha imediatamente. A região opcional `{x=0,y=0,w=2000,h=800}` limita o movimento. Se o mapa for menor que a janela, a câmera centraliza o mapa no eixo correspondente.

## Partículas e sorteios

`adam.random(stream)` retorna um número entre 0 e 1, excluindo os extremos. O gerador Park–Miller atualiza stream.seed, um inteiro entre 1 e 2147483646. Use fluxos distintos para efeitos, itens e comportamento dos inimigos. Sem seed explícita, a sequência começa em 1.

`adam.burst(fx,count,options)` cria até count partículas e devolve quantas couberam. O limite fx.capacity vale 128 por padrão. O lote mais antigo é preservado. As opções incluem posição x/y, speed em unidades por segundo, variation como amplitude relativa da dispersão de velocidade, angle e spread em radianos, gravity no eixo Y, life em passos, size e color. Valores padrão geram uma explosão circular de partículas brancas por 30 passos.

`adam.particles(fx)` avança o conjunto em 1/60 s, preserva a ordem dos sobreviventes, descarta expiradas e devolve a quantidade ativa. Ao esvaziar, remove fx.particles. Ao desenhar, use `fx.particles or {}`.

## Busca de caminhos

`adam.path(grid,sx,sy,gx,gy)` usa busca em largura com custo uniforme e quatro vizinhos. A grade é retangular, indexada por grid[y][x] a partir de 1. A célula livre é 0. A resposta contém pontos `{x=...,y=...}` do início ao destino, inclusive. Uma coordenada inválida, célula bloqueada ou destino inalcançável produz nil. Empates priorizam direita, baixo, esquerda e cima.

Recalcule quando o alvo ou o mapa mudar. A busca custa tempo e memória proporcionais ao número de células. No modo restrito, uma busca extensa pode exceder o orçamento de instruções. Divida mapas grandes em regiões. Expanda obstáculos previamente para considerar o raio do personagem.

## Colisão contínua de retângulos

Dê as posições pela quina superior esquerda. As paredes são uma lista ordenada de retângulos estáticos. O deslocamento dx/dy é para o passo inteiro, em unidades do mundo.

- `adam.sweep(e,dx,dy,walls)` consulta o primeiro contato no segmento. Devolve nil ou `{id,index,t,x,y,nx,ny}`. t é a fração percorrida. x/y são a posição da quina de e no impacto. nx/ny são a normal da parede. Empates preservam a primeira parede da lista.
- `adam.raycast(x,y,dx,dy,walls)` faz a mesma consulta para um ponto. Use destino menos origem como deslocamento.
- `adam.slide(e,dx,dy,walls)` altera a posição, desliza pela tangente, zera a componente normal de velocidade quando existe body e devolve até dois contatos. Use `adam.slide(e,e.body.vx/60,e.body.vy/60,walls)` em lugar de mover duas vezes.

O teste ignora trajetórias tangentes e penetrações iniciais. Corrija sobreposições com `adam.resolve` antes do movimento. Não há rotação nem movimento relativo de dois obstáculos dinâmicos. Consulte [os testes](../tests/services.py) para colisões rápidas, quinas, repetição de eventos, câmera e replay por lotes.
