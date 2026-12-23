-- Um toque = um turno. O guarda persegue pelo caminho mais curto a cada dois turnos.
-- H herói, G guarda, k chave, D porta. Clique num piso para andar até ele.
local function load(s)
  local map = s.levels[s.level]
  local mark = function(ch) return adam.marks(map, 1, ch)[1] end
  local function cell(m) return {col=m.col, row=m.row} end
  s.hero, s.guard = cell(mark("H")), cell(mark("G"))
  s.key, s.door = cell(mark("k")), cell(mark("D"))
  s.has, s.turn, s.phase, s.route = false, 0, "play", nil
end

local function open(s, col, row)
  local line = s.levels[s.level][row]
  return line ~= nil and line:sub(col, col) ~= "#" and line:sub(col, col) ~= ""
end

local function same(a, b) return a.col == b.col and a.row == b.row end

local function caught(s)
  s.phase = "caught"
  adam.tone(s, 1, {wave="noise", duration=0.25, release=0.2, volume=0.4})
end

local function turn(s, col, row)
  if not open(s, col, row) then return end
  s.hero = {col=col, row=row}
  s.turn = s.turn + 1
  adam.tone(s, 300)
  if not s.has and same(s.hero, s.key) then
    s.has = true
    adam.tone(s, 880)
  end
  if s.has and same(s.hero, s.door) then
    adam.tone(s, 1040, {duration=0.4})
    if s.level < #s.levels then
      s.level = s.level + 1
      load(s)
    else s.phase = "won" end
    return
  end
  if same(s.hero, s.guard) then return caught(s) end
  if s.turn % 2 == 0 then
    local path = adam.path(adam.grid(s.levels[s.level]), s.guard.col, s.guard.row, s.hero.col, s.hero.row)
    if path and path[2] then s.guard = {col=path[2].x, row=path[2].y} end
    if same(s.hero, s.guard) then caught(s) end
  end
end

function step(s, input)
  if not s.hero then load(s) end
  local tap = adam.edges(s, input)
  if tap.restart then
    if s.phase == "won" then s.level = 1 end
    load(s)
  end
  if s.phase == "play" then
    local col, row = s.hero.col, s.hero.row
    if tap.left then s.route = nil turn(s, col-1, row)
    elseif tap.right then s.route = nil turn(s, col+1, row)
    elseif tap.up then s.route = nil turn(s, col, row-1)
    elseif tap.down then s.route = nil turn(s, col, row+1)
    elseif tap.click then
      local tx = math.floor((input.pointerX - 160) / 64) + 1
      local ty = math.floor((input.pointerY - 60) / 64) + 1
      if open(s, tx, ty) then s.route, s.wait = {tx, ty}, 0 end
    end
    if s.route then
      s.wait = s.wait - 1
      if s.wait <= 0 then
        local path = adam.path(adam.grid(s.levels[s.level]), s.hero.col, s.hero.row, s.route[1], s.route[2])
        if path and path[2] then
          s.wait = 10
          turn(s, path[2].x, path[2].y)
        else s.route = nil end
      end
    end
  end
  local hero = adam.find(s, "hero")
  hero.x, hero.y = 160 + (s.hero.col-1)*64, 60 + (s.hero.row-1)*64
  return s
end
