-- Mesa de cartas: arraste (mouse) ou escolha carta e destino (teclado/controle).
-- Cartas são tabelas {id, n}; monte, mão, descarte e pilhas são listas.
local function deal(s)
  s.deck, s.hand, s.discard = {}, {}, {}
  for copy = 1, 3 do
    for n = 1, 9 do s.deck[#s.deck+1] = {id="c" .. n .. "_" .. copy, n=n} end
  end
  s.rng = {seed=s.seed}
  adam.shuffle(s.deck, s.rng)
  s.piles = { {sum=0, cards=0}, {sum=0, cards=0}, {sum=0, cards=0} }
  s.closed, s.left, s.plays, s.picked = 0, s.swaps, 0, nil
  s.menu, s.drag = {}, {}
  adam.deal(s.deck, s.hand, s.handSize, s.discard, s.rng)
end

local function layout(s)
  s.slots, s.zones = {}, {}
  for i, card in ipairs(s.hand) do
    s.slots[i] = {id=card.id, x=250 + (i-1)*120, y=330, w=100, h=130}
  end
  for i = 1, #s.piles do
    s.zones[i] = {id="p" .. i, x=190 + (i-1)*160, y=110, w=130, h=160}
  end
  s.zones[#s.zones+1] = {id="trash", x=710, y=110, w=130, h=160}
end

local function fits(s, card, zone)
  if zone == "trash" then return s.left > 0 end
  local pile = s.piles[tonumber(zone:sub(2))]
  return pile ~= nil and pile.sum + card.n <= s.target
end

local function canMove(s)
  for _, card in ipairs(s.hand) do
    for _, zone in ipairs(s.zones) do
      if fits(s, card, zone.id) then return true end
    end
  end
  return false
end

local function play(s, id, zone)
  for i, card in ipairs(s.hand) do
    if card.id == id then
      if not zone or not fits(s, card, zone) then adam.tone(s, 160) return end
      table.remove(s.hand, i)
      s.discard[#s.discard+1] = card
      s.plays = s.plays + 1
      adam.tone(s, 440)
      if zone == "trash" then s.left = s.left - 1
      else
        local pile = s.piles[tonumber(zone:sub(2))]
        pile.sum, pile.cards = pile.sum + card.n, pile.cards + 1
        if pile.sum == s.target then
          pile.sum, pile.cards, s.closed = 0, 0, s.closed + 1
          adam.tone(s, 880, {duration=0.3})
        end
      end
      adam.deal(s.deck, s.hand, 1, s.discard, s.rng)
      return
    end
  end
end

function step(s, input)
  if not s.hand then deal(s) end
  local tap = adam.edges(s, input)
  if tap.restart then deal(s) s.phase = "play" end
  layout(s)
  if s.phase == "title" then
    s.buttons = {{id="start", x=380, y=300, w=200, h=50}}
    if adam.menu(s.menu, s.buttons, tap, input) then s.phase, s.menu = "play", {} end
    return s
  end
  if s.phase ~= "play" then return s end

  local dropped, zone = adam.drag(s.drag, tap, input, s.slots, s.zones)
  if dropped and zone then play(s, dropped, zone) s.picked = nil end
  -- o mouse usa arrastar; o menu atende teclado e controle
  local keys = {left=tap.left, right=tap.right, up=tap.up, down=tap.down,
                action=tap.action, start=tap.start}
  local targets = {}
  for _, list in ipairs({s.zones, s.slots}) do
    for _, r in ipairs(list) do targets[#targets+1] = r end
  end
  s.menu.focus = s.menu.focus or (s.slots[1] and s.slots[1].id)
  local chosen = adam.menu(s.menu, targets, keys)
  if tap.secondary then s.picked = nil end
  if chosen then
    if chosen == "trash" or chosen:sub(1, 1) == "p" then
      if s.picked then play(s, s.picked, chosen) s.picked = nil end
    else s.picked = chosen end
  end
  layout(s)

  if s.closed >= s.goal then
    s.phase = "won"
    adam.record(s, "melhor", s.plays, "min")
  elseif not canMove(s) then s.phase = "lost" end
  return s
end
