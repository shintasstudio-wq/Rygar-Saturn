-- Diagnostic capture only: leave the sound CPU and chips unmodified.
local machine=manager.machine
local main=machine.devices[':maincpu'].spaces['program']
local audio=machine.devices[':soundcpu'].spaces['program']
local rom=machine.memory.regions[':maincpu']
rom:write_u8(0,0xf3);rom:write_u8(1,0x18);rom:write_u8(2,0xfe)
local out=assert(io.open(assert(os.getenv('RYGAR_AUDIO_LOG')),'w'))
local frame=0
rygar_audio_taps={}
local function tap(space,first,last,label)
 rygar_audio_taps[#rygar_audio_taps+1]=space:install_write_tap(first,last,label,function(address,data,mask)
  if not machine:side_effects_disabled() then
   out:write(string.format('%.9f %s %04X %02X\n',machine.time:as_double(),label,address,data&255))
  end
 end)
end
tap(audio,0x8000,0x8001,'OPL')
tap(audio,0xc000,0xe000,'ADPCM')
tap(audio,0xf000,0xf000,'ACK')
local command=tonumber(os.getenv('RYGAR_AUDIO_COMMAND') or '0',16)
local seconds=tonumber(os.getenv('RYGAR_AUDIO_SECONDS') or '3')
emu.register_frame_done(function()
 frame=frame+1
 if frame==60 then
  out:write(string.format('%.9f COMMAND F806 %02X\n',machine.time:as_double(),command))
  main:write_u8(0xf806,command)
 end
 if frame>=math.ceil((seconds+1)*60) then out:flush();machine:exit() end
end)
emu.register_stop(function()out:close()end)
