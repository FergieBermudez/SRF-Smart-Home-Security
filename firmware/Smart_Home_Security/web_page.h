// =====================================================================
//  SRF Smart Home Security - web_page.h
//  The website the ESP32 sends to the phone. It asks /api/status every
//  second and updates the page. Works in Safari on iPhone.
//  Tip: Safari -> Share -> "Add to Home Screen" = it looks like an app.
// =====================================================================
#pragma once
#include <Arduino.h>

const char WEB_PAGE[] PROGMEM = R"HTML(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-status-bar-style" content="black-translucent">
<meta name="apple-mobile-web-app-title" content="SRF Security">
<meta name="theme-color" content="#0f172a">
<title>SRF Smart Home Security</title>
<style>
  :root{--bg:#0f172a;--card:#1e293b;--line:#334155;--text:#e2e8f0;--mut:#94a3b8;
        --ok:#22c55e;--warn:#f59e0b;--bad:#ef4444;--blue:#3b82f6}
  *{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
  body{margin:0;background:var(--bg);color:var(--text);
       font:15px -apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif;
       padding:env(safe-area-inset-top) 12px 24px}
  header{display:flex;justify-content:space-between;align-items:center;padding:14px 2px 8px}
  h1{font-size:19px;margin:0}
  h2{font-size:13px;letter-spacing:.06em;text-transform:uppercase;color:var(--mut);margin:0 0 8px}
  .dot{width:10px;height:10px;border-radius:50%;background:var(--bad);display:inline-block;margin-right:6px}
  .dot.on{background:var(--ok)}
  .small{font-size:12px;color:var(--mut)}
  .card{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:14px;margin:10px 0}
  #mode{font-size:26px;font-weight:700;margin:2px 0}
  #banner.DISARMED{border-color:var(--line)}
  #banner.ARMED{border-color:var(--ok)}
  #banner.EXIT_DELAY,#banner.ENTRY_DELAY{border-color:var(--warn)}
  #banner.ALARM{border-color:var(--bad);background:#450a0a;animation:blink 1s infinite}
  @keyframes blink{50%{background:#7f1d1d}}
  .row{display:flex;gap:8px;margin-top:10px}
  input{flex:1;min-width:0;font-size:18px;padding:12px;border-radius:10px;border:1px solid var(--line);
        background:#0b1220;color:var(--text);text-align:center;letter-spacing:.3em}
  button{flex:1;font-size:16px;font-weight:600;padding:12px;border:0;border-radius:10px;color:#fff}
  .arm{background:var(--ok)} .dis{background:var(--blue)} .sil{background:#64748b}
  #msg{min-height:18px;margin-top:8px;font-size:13px}
  .cam{width:100%;border-radius:10px;background:#000;min-height:180px;display:block}
  .grid{display:grid;grid-template-columns:1fr 1fr;gap:8px}
  .s{background:#0b1220;border:1px solid var(--line);border-radius:10px;padding:10px}
  .s .n{font-size:12px;color:var(--mut)}
  .s .v{font-size:16px;font-weight:600;margin-top:3px}
  .s.alert{border-color:var(--bad)} .s.alert .v{color:var(--bad)}
  .s.good .v{color:var(--ok)}
  ul{list-style:none;margin:0;padding:0}
  li{padding:7px 0;border-bottom:1px solid var(--line);font-size:13px}
  li span{color:var(--mut);margin-right:8px}
</style>
</head>
<body>
<header>
  <div><h1>SRF Smart Home Security</h1><div class="small">Team 22 &middot; CDA4630</div></div>
  <div class="small"><span id="wdot" class="dot"></span><span id="conn">offline</span></div>
</header>

<div id="banner" class="card DISARMED">
  <h2>System</h2>
  <div id="mode">...</div>
  <div id="detail" class="small"></div>
  <div class="row"><input id="code" type="password" inputmode="numeric" placeholder="code" autocomplete="off"></div>
  <div class="row">
    <button class="arm" onclick="send('arm')">Arm</button>
    <button class="dis" onclick="send('disarm')">Disarm</button>
    <button class="sil" onclick="send('silence')">Silence</button>
  </div>
  <div id="msg"></div>
</div>

<div class="card">
  <h2>Camera (front door)</h2>
  <img id="cam" class="cam" alt="Camera offline - check the ESP32-CAM is on the same WiFi">
  <div class="small" id="camtxt"></div>
</div>

<div class="card"><h2>Room 1 &middot; Living room / Kitchen</h2><div class="grid" id="z1"></div></div>
<div class="card"><h2>Room 2 &middot; Bedroom / Bathroom</h2><div class="grid" id="z2"></div></div>
<div class="card"><h2>Outside</h2><div class="grid" id="z3"></div></div>
<div class="card"><h2>Outputs</h2><div class="grid" id="z4"></div></div>
<div class="card"><h2>Last events</h2><ul id="events"></ul></div>

<script>
const $=id=>document.getElementById(id);
let camSet=false, fails=0;

function tile(name,val,state){ // state: 'alert' | 'good' | ''
  return `<div class="s ${state||''}"><div class="n">${name}</div><div class="v">${val}</div></div>`;
}
function yes(b,on,off){return b?on:off}

function render(d){
  $('banner').className='card '+d.mode;
  $('mode').textContent=d.modeText;
  let det='';
  if(d.countdown>0) det='Countdown: '+d.countdown+' s';
  if(d.mode==='ALARM') det='Triggered by: '+d.alarmReason;
  $('detail').textContent=det;
  $('wdot').className='dot on'; $('conn').textContent='online';

  if(!camSet && d.camIp){ $('cam').src='http://'+d.camIp+':81/stream'; camSet=true;
    $('camtxt').textContent='http://'+d.camIp; }

  const s=d.sensors;
  $('z1').innerHTML=
    tile('Motion (PIR)',yes(s.pir,'MOTION','clear'),s.pir?'alert':'good')+
    tile('Temperature',s.temp.toFixed(1)+' &deg;C',s.temp>=d.heatAlarm?'alert':'')+
    tile('Gas / smoke',s.gasReady?s.gas:'warming up...',s.gasAlarm?'alert':'')+
    tile('Flame',yes(s.flame,'FIRE!','none'),s.flame?'alert':'good')+
    tile('Panic button',yes(s.panic,'PRESSED','ok'),s.panic?'alert':'good');
  $('z2').innerHTML=
    tile('Sound',yes(s.sound,'NOISE','quiet'),s.sound?'alert':'good')+
    tile('Water leak',yes(s.water,'WATER!','dry'),s.water?'alert':'good')+
    tile('Safe (accel.)',yes(s.safeMoved,'MOVED','still'),s.safeMoved?'alert':'good')+
    tile('Accel X / Y',s.ax+' / '+s.ay,'');
  $('z3').innerHTML=
    tile('Front door',yes(s.door,'OPEN','closed'),s.door?'alert':'good')+
    tile('Laser beam',yes(s.laserBroken,'BROKEN','ok')+' ('+s.laser+')',s.laserBroken?'alert':'good')+
    tile('Door mat',yes(s.mat,'STEPPED','empty'),s.mat?'alert':'good')+
    tile('Ultrasonic',s.dist<0?'--':s.dist+' cm',s.distClose?'alert':'')+
    tile('Garage IR',yes(s.sharpClose,'OBJECT','clear')+' ('+s.sharp+')',s.sharpClose?'alert':'good')+
    tile('Last RFID card',s.rfid||'--','')+
    tile('Keypad','last key: '+(s.key||'--'),'');
  const o=d.outputs;
  $('z4').innerHTML=
    tile('Siren',yes(o.siren,'ON','off'),o.siren?'alert':'')+
    tile('Door lock',yes(o.locked,'LOCKED','unlocked'),o.locked?'good':'')+
    tile('Fan',yes(o.fan,'ON','off'),'')+
    tile('Uptime',Math.floor(d.uptime/60)+' min','');
  $('events').innerHTML=d.events.map(e=>`<li><span>${e.t}</span>${e.m}</li>`).join('')||'<li>No events yet</li>';
}

async function poll(){
  try{
    const r=await fetch('/api/status',{cache:'no-store'});
    render(await r.json()); fails=0;
  }catch(e){
    if(++fails>2){ $('wdot').className='dot'; $('conn').textContent='offline'; }
  }
  setTimeout(poll,1000);
}

async function send(cmd){
  const code=$('code').value;
  try{
    const r=await fetch('/api/'+cmd,{method:'POST',
      headers:{'Content-Type':'application/x-www-form-urlencoded'},
      body:'code='+encodeURIComponent(code)});
    const t=await r.text();
    $('msg').style.color=r.ok?'#22c55e':'#ef4444';
    $('msg').textContent=t;
    if(r.ok) $('code').value='';
  }catch(e){ $('msg').style.color='#ef4444'; $('msg').textContent='No connection'; }
}
poll();
</script>
</body>
</html>
)HTML";
