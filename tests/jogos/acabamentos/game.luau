local v = vector.create
return { start = function()
state.eye = v(0,2.2,6.5) state.toward = v(0,1,0) state.lens = 45
state.sunFrom = v(0.5,0.7,0.5) state.sunLight = v(3,2.8,2.5) state.skyLight = v(0.4,0.5,0.7) state.groundLight = v(0.2,0.18,0.15)
state.dome = true state.zenith = v(0.08,0.25,0.6) state.backdrop = v(0.6,0.7,0.8)
spawn("look", { model="box", at=v(0,-0.1,0), scale=v(14,0.2,10), tint=v(0.25,0.25,0.28), gloss=0.92 })
spawn("look", { model="box", at=v(0,1.5,-3), scale=v(9,3,0.2), tint=v(0.8,0.3,0.2) })
for i = 0, 5 do
  spawn("look", { model="sphere", at=v(-3.25+i*1.3,0.55,0.6), scale=v(1.1,1.1,1.1), tint=v(0.7,0.15,0.12), gloss=i/5 })
  spawn("look", { model="sphere", at=v(-3.25+i*1.3,0.55,-1), scale=v(1.1,1.1,1.1), tint=v(1,0.77,0.34), gloss=i/5, metal=1 })
end
spawn("look", { model="box", at=v(-2.2,1.6,-2.2), scale=v(0.6,0.6,0.6), tint=v(0.2,0.6,1), glow=3 })
spawn("look", { model="cylinder", at=v(4.3,1,0), scale=v(0.5,2,0.5), tint=v(0.2,0.7,0.3) })
spawn("lamp", { at=v(2.5,2.4,1.5), light=v(1,0.8,0.6), power=6, reach=7 })
end, step = function() end }
