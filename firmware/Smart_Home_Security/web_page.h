// =====================================================================
//  SRF Smart Home Security - web_page.h
//  The website the ESP32 sends to the phone (security control panel).
//  Edit the readable copy in web/index.html, then paste it between the
//  R"HTML( and )HTML" lines below.
//  Tip: Safari -> Share -> "Add to Home Screen" = it looks like an app.
// =====================================================================
#pragma once
#include <Arduino.h>

const char WEB_PAGE[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-status-bar-style" content="black-translucent">
<meta name="apple-mobile-web-app-title" content="SRF Security">
<meta name="theme-color" content="#05080f">
<title>SRF Security</title>
<style>
:root{--bg:#05080f;--panel:#0b1220;--panel2:#0f1a2e;--line:#1c2a44;--text:#e6edf7;--mut:#7d8ba3;
--cyan:#22d3ee;--ok:#22c55e;--warn:#f59e0b;--bad:#ef4444;--mono:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html,body{margin:0;background:var(--bg);color:var(--text);font:15px -apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif}
body{padding:calc(env(safe-area-inset-top) + 8px) 12px 28px;
background-image:linear-gradient(rgba(34,211,238,.04) 1px,transparent 1px),linear-gradient(90deg,rgba(34,211,238,.04) 1px,transparent 1px);
background-size:24px 24px}
.wrap{max-width:560px;margin:0 auto}
.top{display:flex;align-items:center;gap:10px;padding:6px 2px 12px}
.logo{width:34px;height:34px}
.brand{flex:1}.brand b{display:block;font-size:16px;letter-spacing:.18em}
.brand span{font-size:11px;color:var(--mut);letter-spacing:.08em}
.pill{font:600 11px var(--mono);padding:5px 9px;border-radius:99px;border:1px solid var(--line);color:var(--mut);display:flex;align-items:center;gap:6px}
.pill i{width:7px;height:7px;border-radius:50%;background:var(--bad);display:inline-block}
.pill.on{color:var(--ok);border-color:rgba(34,197,94,.4)}.pill.on i{background:var(--ok);box-shadow:0 0 8px var(--ok)}
.panel{background:linear-gradient(180deg,var(--panel2),var(--panel));border:1px solid var(--line);border-radius:18px;padding:16px;margin:12px 0;position:relative;overflow:hidden}
.h{display:flex;justify-content:space-between;align-items:center;margin:0 0 12px;font:600 11px var(--mono);letter-spacing:.16em;color:var(--mut);text-transform:uppercase}
.h em{font-style:normal;color:var(--cyan)}
.hero{display:flex;align-items:center;gap:16px}
.ring{width:132px;height:132px;flex:none;position:relative}
.ring svg{width:100%;height:100%;transform:rotate(-90deg)}
.ring .trk{stroke:var(--line)}.ring .bar{transition:stroke-dashoffset .6s,stroke .4s}
.ring .mid{position:absolute;inset:0;display:flex;flex-direction:column;align-items:center;justify-content:center}
.ring .ic{font-size:34px;line-height:1}.ring .cd{font:700 13px var(--mono);color:var(--mut);margin-top:4px}
.state{flex:1;min-width:0}
.state .lbl{font:600 11px var(--mono);letter-spacing:.16em;color:var(--mut)}
.state .mode{font-size:28px;font-weight:800;letter-spacing:.04em;margin:2px 0 4px}
.state .sub{font-size:13px;color:var(--mut)}
.ARMED .mode{color:var(--ok)}.EXIT_DELAY .mode,.ENTRY_DELAY .mode{color:var(--warn)}.ALARM .mode{color:var(--bad)}
.alarmbar{display:none;margin-top:14px;padding:12px;border-radius:12px;background:rgba(239,68,68,.12);border:1px solid rgba(239,68,68,.5);color:#fecaca;font-weight:600}
.ALARM .alarmbar{display:block;animation:flash 1s infinite}
@keyframes flash{50%{background:rgba(239,68,68,.28)}}
.panel.ALARM{border-color:rgba(239,68,68,.6);box-shadow:0 0 30px rgba(239,68,68,.25)}
.panel.ARMED{border-color:rgba(34,197,94,.45)}
.pin{display:flex;justify-content:center;gap:12px;margin:4px 0 14px}
.pin span{width:14px;height:14px;border-radius:50%;border:2px solid var(--line)}
.pin span.f{background:var(--cyan);border-color:var(--cyan);box-shadow:0 0 10px var(--cyan)}
.pad{display:grid;grid-template-columns:repeat(3,1fr);gap:10px}
.pad button,.acts button{font:600 20px -apple-system,sans-serif;color:var(--text);background:#0a1426;border:1px solid var(--line);border-radius:14px;padding:14px 0}
.pad button:active,.acts button:active{transform:scale(.96);border-color:var(--cyan)}
.pad .s{font-size:14px;color:var(--mut)}
.acts{display:grid;grid-template-columns:1fr 1fr 1fr;gap:10px;margin-top:12px}
.acts button{font-size:14px;letter-spacing:.1em;padding:14px 0}
.acts .arm{background:rgba(34,197,94,.14);border-color:rgba(34,197,94,.5);color:#86efac}
.acts .dis{background:rgba(34,211,238,.12);border-color:rgba(34,211,238,.5);color:#a5f3fc}
.acts .sil{background:rgba(245,158,11,.12);border-color:rgba(245,158,11,.5);color:#fcd34d}
#msg{min-height:18px;margin-top:10px;font:12px var(--mono);text-align:center}
.cam{position:relative;border-radius:12px;overflow:hidden;background:#000;aspect-ratio:4/3}
.cam img{width:100%;height:100%;object-fit:cover;display:block}
.cam .ns{position:absolute;inset:0;display:flex;align-items:center;justify-content:center;flex-direction:column;gap:6px;font:700 14px var(--mono);letter-spacing:.2em;color:#64748b;
background:repeating-linear-gradient(0deg,#0b0f17 0 2px,#111827 2px 4px)}
.cam .ov{position:absolute;left:10px;right:10px;top:8px;display:flex;justify-content:space-between;font:600 11px var(--mono);color:#fff;text-shadow:0 1px 2px #000}
.live{display:flex;align-items:center;gap:6px}.live i{width:8px;height:8px;border-radius:50%;background:var(--bad);animation:blink 1s infinite}
@keyframes blink{50%{opacity:.2}}
.cam .scan{position:absolute;inset:0;background:linear-gradient(transparent 50%,rgba(0,0,0,.12) 50%);background-size:100% 4px;pointer-events:none}
.map svg{width:100%;height:auto;display:block}
.zone{fill:rgba(34,211,238,.04);stroke:#1f3b57;stroke-width:1.5}
.zone.hot{fill:rgba(239,68,68,.12);stroke:rgba(239,68,68,.7)}
.zl{font:600 9px var(--mono);fill:#5b6b85;letter-spacing:.12em}
.sd{fill:var(--ok)}.sd.a{fill:var(--bad)}
.halo{fill:none;stroke:var(--bad);stroke-width:2;opacity:0}
.sd.a+.halo{animation:ping 1.2s infinite;transform-box:fill-box;transform-origin:center}
@keyframes ping{0%{opacity:.9;transform:scale(1)}100%{opacity:0;transform:scale(2.6)}}
.sl{font:8.5px -apple-system,sans-serif;fill:#9fb0c9}
.laser{stroke:var(--bad);stroke-width:1.5;stroke-dasharray:4 3;opacity:.8}
.laser.off{stroke:#334155}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.c{background:#08101f;border:1px solid var(--line);border-radius:14px;padding:11px 12px;display:flex;gap:10px;align-items:center}
.c .e{font-size:22px;width:28px;text-align:center}
.c .t{min-width:0}.c .n{font-size:11px;color:var(--mut);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.c .v{font:700 14px var(--mono);margin-top:2px;color:var(--ok)}
.c.a{border-color:rgba(239,68,68,.6);background:rgba(239,68,68,.08)}.c.a .v{color:var(--bad)}
.c.w .v{color:var(--warn)}.c.i .v{color:var(--text)}
.zh{font:600 10px var(--mono);letter-spacing:.16em;color:var(--cyan);margin:14px 2px 8px}
.zh:first-of-type{margin-top:0}
.meter{margin:8px 0 14px}.meter .r{display:flex;justify-content:space-between;font-size:12px;color:var(--mut);margin-bottom:6px}
.meter .r b{font:700 13px var(--mono);color:var(--text)}
.track{height:10px;border-radius:99px;background:#08101f;border:1px solid var(--line);position:relative;overflow:hidden}
.fill{height:100%;border-radius:99px;background:var(--ok);transition:width .6s,background .6s}
.mark{position:absolute;top:-2px;bottom:-2px;width:2px;background:#fff;opacity:.6}
.outs{display:grid;grid-template-columns:repeat(3,1fr);gap:10px}
.o{text-align:center;padding:12px 6px;border-radius:14px;background:#08101f;border:1px solid var(--line)}
.o .e{font-size:24px}.o .n{font-size:11px;color:var(--mut);margin-top:4px}.o .v{font:700 12px var(--mono);margin-top:2px}
.o.on{border-color:rgba(34,211,238,.5)}.o.on .v{color:var(--cyan)}.o.al{border-color:rgba(239,68,68,.6)}.o.al .v{color:var(--bad)}
.log{font:12px/1.55 var(--mono);background:#03060c;border:1px solid var(--line);border-radius:12px;padding:10px 12px;max-height:260px;overflow:auto}
.log div{white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.log .t{color:#4b5b75;margin-right:8px}.log .al{color:#fca5a5}.log .wn{color:#fcd34d}.log .ok{color:#86efac}.log .nm{color:#a8b6cc}
.foot{text-align:center;font:11px var(--mono);color:#3b4a63;margin-top:18px;letter-spacing:.12em}
.demo{display:none;font:600 10px var(--mono);color:#000;background:var(--warn);padding:3px 8px;border-radius:6px;letter-spacing:.1em}
</style>
</head>
<body>
<div class="wrap">

<div class="top">
  <svg class="logo" viewBox="0 0 40 40" aria-hidden="true"><path d="M20 3 L35 9 V19 C35 28 28.5 34.5 20 37 C11.5 34.5 5 28 5 19 V9 Z" fill="none" stroke="#22d3ee" stroke-width="2.5"/><path d="M13 20 L18 25 L28 14" fill="none" stroke="#22d3ee" stroke-width="3" stroke-linecap="round" stroke-linejoin="round"/></svg>
  <div class="brand"><b>SRF SECURITY</b><span>TEAM 22 &middot; SMART HOME</span></div>
  <span class="demo" id="demo">DEMO</span>
  <div class="pill" id="conn"><i></i><span id="clock">OFFLINE</span></div>
</div>

<div class="panel DISARMED" id="hero">
  <div class="h">System status <em id="upt">--</em></div>
  <div class="hero">
    <div class="ring">
      <svg viewBox="0 0 120 120"><circle class="trk" cx="60" cy="60" r="52" fill="none" stroke-width="9"/>
      <circle class="bar" id="ringbar" cx="60" cy="60" r="52" fill="none" stroke="#7d8ba3" stroke-width="9" stroke-linecap="round" stroke-dasharray="326.7" stroke-dashoffset="0"/></svg>
      <div class="mid"><div class="ic" id="ic">&#128275;</div><div class="cd" id="cd"></div></div>
    </div>
    <div class="state">
      <div class="lbl">MODE</div>
      <div class="mode" id="mode">...</div>
      <div class="sub" id="sub">Connecting to the house...</div>
    </div>
  </div>
  <div class="alarmbar" id="alarmbar">&#9888; ALARM</div>
</div>

<div class="panel">
  <div class="h">Control panel <em>enter code</em></div>
  <div class="pin" id="pin"><span></span><span></span><span></span><span></span></div>
  <div class="pad" id="pad">
    <button>1</button><button>2</button><button>3</button>
    <button>4</button><button>5</button><button>6</button>
    <button>7</button><button>8</button><button>9</button>
    <button class="s" data-k="c">CLEAR</button><button>0</button><button class="s" data-k="b">&#9003;</button>
  </div>
  <div class="acts">
    <button class="arm" onclick="send('arm')">ARM</button>
    <button class="dis" onclick="send('disarm')">DISARM</button>
    <button class="sil" onclick="send('silence')">SILENCE</button>
  </div>
  <div id="msg"></div>
</div>

<div class="panel">
  <div class="h">CAM-01 &middot; Front door <em id="camip"></em></div>
  <div class="cam">
    <img id="cam" alt="">
    <div class="ns" id="ns"><div>NO SIGNAL</div><div style="font-size:10px;letter-spacing:.1em">check ESP32-CAM WiFi</div></div>
    <div class="scan"></div>
    <div class="ov"><span class="live"><i></i>LIVE</span><span id="camts">--:--:--</span></div>
  </div>
</div>

<div class="panel map">
  <div class="h">House map <em id="alerts">0 alerts</em></div>
  <svg viewBox="0 0 360 250" id="map">
    <rect x="4" y="4" width="352" height="242" rx="14" fill="none" stroke="#1f3b57" stroke-dasharray="5 5"/>
    <text class="zl" x="14" y="20">OUTSIDE</text>
    <rect class="zone" id="zone1" x="34" y="34" width="168" height="160" rx="6"/>
    <rect class="zone" id="zone2" x="202" y="34" width="112" height="160" rx="6"/>
    <rect class="zone" id="zoneG" x="318" y="60" width="32" height="100" rx="4"/>
    <text class="zl" x="44" y="50">ROOM 1</text>
    <text class="zl" x="212" y="50">ROOM 2</text>
    <text class="zl" x="322" y="74" style="font-size:7px">GAR</text>
    <rect x="96" y="190" width="40" height="8" rx="2" fill="#05080f" stroke="#22d3ee" stroke-width="1"/>
    <line class="laser off" id="laserline" x1="202" y1="120" x2="202" y2="180"/>
    <g id="dots"></g>
  </svg>
</div>

<div class="panel">
  <div class="h">Sensors <em>15 online</em></div>
  <div class="zh">ROOM 1 &middot; LIVING ROOM / KITCHEN</div><div class="grid" id="z1"></div>
  <div class="zh">ROOM 2 &middot; BEDROOM / BATHROOM</div><div class="grid" id="z2"></div>
  <div class="zh">OUTSIDE &middot; PERIMETER</div><div class="grid" id="z3"></div>
</div>

<div class="panel">
  <div class="h">Environment</div>
  <div class="meter"><div class="r"><span>&#127777; Temperature</span><b id="tv">--</b></div><div class="track"><div class="fill" id="tf"></div><div class="mark" id="tm"></div></div></div>
  <div class="meter"><div class="r"><span>&#128168; Gas / smoke (MQ-2)</span><b id="gv">--</b></div><div class="track"><div class="fill" id="gf"></div><div class="mark" id="gm"></div></div></div>
  <div class="outs" id="outs"></div>
</div>

<div class="panel">
  <div class="h">Event log <em>last 10</em></div>
  <div class="log" id="log"></div>
</div>

<div class="foot">SRF SMART HOME SECURITY &middot; CDA4630 &middot; ESP32</div>
</div>

<script>
var $=function(id){return document.getElementById(id)};
var code='', camSet=false, fails=0, last=null;
var DEMO = location.protocol==='https:' || location.search.indexOf('demo')>=0;
var GAS_MAX=2000, HEAT=50, FAN=30;

/* ---------- PIN pad ---------- */
$('pad').addEventListener('click',function(e){
  var b=e.target.closest('button'); if(!b) return;
  var k=b.getAttribute('data-k');
  if(k==='c') code=''; else if(k==='b') code=code.slice(0,-1); else if(code.length<8) code+=b.textContent;
  drawPin();
});
function drawPin(){
  var n=Math.max(4,code.length), h='';
  for(var i=0;i<n;i++) h+='<span'+(i<code.length?' class="f"':'')+'></span>';
  $('pin').innerHTML=h;
}
function say(t,ok){ $('msg').style.color=ok?'#86efac':'#fca5a5'; $('msg').textContent=t; }

/* ---------- Map dots: [key, x, y, label, zone] ---------- */
var DOTS=[
 ['pir',80,96,'Motion','1'],['temp',150,82,'Temp','1'],['gasAlarm',172,150,'Gas','1'],['flame',128,128,'Flame','1'],['panic',60,165,'Panic','1'],
 ['sound',236,90,'Sound','2'],['water',290,170,'Water','2'],['safeMoved',286,92,'Safe','2'],['laserBroken',210,150,'Laser','2'],
 ['door',116,186,'Door','O'],['mat',116,214,'Mat','O'],['distClose',60,222,'Ultrasonic','O'],['keypad',160,222,'Keypad','O'],['rfid',236,222,'RFID','O'],['sharpClose',334,118,'IR','G']
];
(function(){
  var h='';
  DOTS.forEach(function(d){
    h+='<circle class="sd" id="d_'+d[0]+'" cx="'+d[1]+'" cy="'+d[2]+'" r="5"/><circle class="halo" cx="'+d[1]+'" cy="'+d[2]+'" r="5"/>';
    var lx=d[1]+8, anchor='start'; if(d[1]>300){lx=d[1];anchor='middle';}
    h+='<text class="sl" x="'+lx+'" y="'+(d[1]>300?d[2]+18:d[2]+3)+'" text-anchor="'+anchor+'">'+d[3]+'</text>';
  });
  $('dots').innerHTML=h;
})();

/* ---------- Cards ---------- */
function card(e,n,v,st){ return '<div class="c '+(st||'')+'"><div class="e">'+e+'</div><div class="t"><div class="n">'+n+'</div><div class="v">'+v+'</div></div></div>'; }
function out(e,n,v,st){ return '<div class="o '+(st||'')+'"><div class="e">'+e+'</div><div class="n">'+n+'</div><div class="v">'+v+'</div></div>'; }
function B(x,on,off){ return x?on:off; }
function A(x){ return x?'a':''; }

var ICON={DISARMED:'&#128275;',EXIT_DELAY:'&#9203;',ARMED:'&#128274;',ENTRY_DELAY:'&#9203;',ALARM:'&#128680;'};
var COLOR={DISARMED:'#7d8ba3',EXIT_DELAY:'#f59e0b',ARMED:'#22c55e',ENTRY_DELAY:'#f59e0b',ALARM:'#ef4444'};
var SUB={DISARMED:'Only safety sensors are watching (fire, gas, water, panic).',EXIT_DELAY:'Leave the house now.',
 ARMED:'All 15 sensors are watching. Door is locked.',ENTRY_DELAY:'Front door opened - enter the code!',ALARM:'Siren on. Phone alert sent.'};

function render(d){
  last=d;
  var s=d.sensors, o=d.outputs;
  /* hero */
  $('hero').className='panel '+d.mode;
  $('mode').textContent=d.mode.replace('_',' ');
  $('sub').textContent=SUB[d.mode]||'';
  $('ic').innerHTML=ICON[d.mode]||'';
  var tot=d.mode==='EXIT_DELAY'?(d.exitDelay||15):(d.entryDelay||15);
  var frac=(d.countdown>0)?d.countdown/tot:1;
  $('ringbar').style.stroke=COLOR[d.mode]; $('ringbar').style.strokeDashoffset=(326.7*(1-frac)).toFixed(1);
  $('cd').textContent=d.countdown>0?d.countdown+'s':'';
  $('alarmbar').innerHTML='&#9888; '+(d.alarmReason||'ALARM');
  $('upt').textContent='UP '+Math.floor(d.uptime/3600)+'h '+Math.floor(d.uptime/60)%60+'m';

  /* camera */
  if(!camSet && d.camIp && !DEMO){ camSet=true; $('camip').textContent=d.camIp;
    $('cam').onload=function(){ $('ns').style.display='none'; };
    $('cam').onerror=function(){ $('ns').style.display='flex'; };
    $('cam').src='http://'+d.camIp+':81/stream'; }

  /* map */
  var flags={pir:s.pir,temp:s.temp>=HEAT,gasAlarm:s.gasAlarm,flame:s.flame,panic:s.panic,sound:s.sound,water:s.water,safeMoved:s.safeMoved,
    laserBroken:s.laserBroken,door:s.door,mat:s.mat,distClose:s.distClose,keypad:false,rfid:false,sharpClose:s.sharpClose};
  var zoneHot={'1':false,'2':false,'O':false,'G':false}, n=0;
  DOTS.forEach(function(dd){ var on=!!flags[dd[0]]; $('d_'+dd[0]).setAttribute('class','sd'+(on?' a':'')); if(on){zoneHot[dd[4]]=true;n++;} });
  $('zone1').setAttribute('class','zone'+(zoneHot['1']?' hot':''));
  $('zone2').setAttribute('class','zone'+(zoneHot['2']?' hot':''));
  $('zoneG').setAttribute('class','zone'+(zoneHot['G']?' hot':''));
  $('laserline').setAttribute('class','laser'+(s.laserBroken?' off':''));
  $('alerts').textContent=n+(n===1?' alert':' alerts');

  /* cards */
  $('z1').innerHTML=
    card('&#128694;','Motion (PIR)',B(s.pir,'MOTION','clear'),A(s.pir))+
    card('&#127777;','Temperature',s.temp.toFixed(1)+'&deg;C',s.temp>=HEAT?'a':(s.temp>=FAN?'w':'i'))+
    card('&#128168;','Gas / smoke',s.gasReady?s.gas:'warming',s.gasAlarm?'a':(s.gasReady?'i':'w'))+
    card('&#128293;','Flame',B(s.flame,'FIRE!','none'),A(s.flame))+
    card('&#127384;','Panic button',B(s.panic,'PRESSED','ready'),A(s.panic));
  $('z2').innerHTML=
    card('&#128266;','Sound',B(s.sound,'NOISE','quiet'),A(s.sound))+
    card('&#128167;','Water leak',B(s.water,'WATER!','dry'),A(s.water))+
    card('&#128477;','Safe (tilt)',B(s.safeMoved,'MOVED','still'),A(s.safeMoved))+
    card('&#128294;','Laser beam',B(s.laserBroken,'BROKEN','intact'),A(s.laserBroken));
  $('z3').innerHTML=
    card('&#128682;','Front door',B(s.door,'OPEN','closed'),s.door?'w':'')+
    card('&#128099;','Door mat',B(s.mat,'STEPPED','empty'),s.mat?'w':'')+
    card('&#128225;','Ultrasonic',s.dist<0?'--':s.dist+' cm',s.distClose?'w':'i')+
    card('&#128664;','Garage IR',B(s.sharpClose,'OBJECT','clear'),s.sharpClose?'w':'')+
    card('&#128290;','Keypad','key '+(s.key||'-'),'i')+
    card('&#128179;','RFID','card '+(s.rfid?s.rfid.slice(0,8):'-'),'i');

  /* environment */
  var tp=Math.min(100,Math.max(0,s.temp/60*100)); $('tf').style.width=tp+'%'; $('tf').style.background=s.temp>=HEAT?'#ef4444':(s.temp>=FAN?'#f59e0b':'#22c55e'); $('tm').style.left=(FAN/60*100)+'%';
  $('tv').innerHTML=s.temp.toFixed(1)+'&deg;C';
  var gp=Math.min(100,s.gas/4095*100); $('gf').style.width=gp+'%'; $('gf').style.background=s.gasAlarm?'#ef4444':(s.gas>=GAS_MAX*0.7?'#f59e0b':'#22c55e'); $('gm').style.left=(GAS_MAX/4095*100)+'%';
  $('gv').textContent=s.gasReady?s.gas:'warming up';
  $('outs').innerHTML=
    out('&#128226;','Siren',B(o.siren,'ON','off'),o.siren?'al':'')+
    out(o.locked?'&#128274;':'&#128275;','Door lock',B(o.locked,'LOCKED','open'),o.locked?'on':'')+
    out('&#127744;','Fan',B(o.fan,'ON','off'),o.fan?'on':'');

  /* log */
  $('log').innerHTML=(d.events||[]).map(function(e){
    var c=/ALARM|Too many/.test(e.m)?'al':(/Warning|Wrong|Also/.test(e.m)?'wn':(/ARMED|Disarmed|started/.test(e.m)?'ok':'nm'));
    return '<div><span class="t">'+e.t+'</span><span class="'+c+'">'+e.m+'</span></div>';
  }).join('')||'<div class="nm">No events yet</div>';
}

/* ---------- Talking to the ESP32 ---------- */
function setConn(on){ $('conn').className='pill'+(on?' on':''); }
setInterval(function(){
  var t=new Date(), s=('0'+t.getHours()).slice(-2)+':'+('0'+t.getMinutes()).slice(-2)+':'+('0'+t.getSeconds()).slice(-2);
  $('camts').textContent=s; if($('conn').className.indexOf('on')>0) $('clock').textContent=s;
},1000);

function poll(){
  if(DEMO){ render(demoTick()); setConn(true); setTimeout(poll,1000); return; }
  fetch('/api/status',{cache:'no-store'}).then(function(r){return r.json();}).then(function(d){
    render(d); fails=0; setConn(true);
  }).catch(function(){
    if(++fails>2){ setConn(false); $('clock').textContent='OFFLINE'; }
  }).then(function(){ setTimeout(poll,1000); });
}

function send(cmd){
  if(DEMO){ say(demoCmd(cmd),true); code=''; drawPin(); return; }
  fetch('/api/'+cmd,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'code='+encodeURIComponent(code)})
  .then(function(r){ return r.text().then(function(t){ say(t,r.ok); if(r.ok){code='';drawPin();} }); })
  .catch(function(){ say('No connection to the house',false); });
}

/* ---------- Demo mode (only for previews, never on the ESP32) ---------- */
var D=null;
function demoInit(){
  D={mode:'DISARMED',modeText:'Disarmed',countdown:0,alarmReason:'',uptime:5400,camIp:'192.168.1.60',events:[],t0:Date.now(),
     sensors:{temp:24.5,gas:640,gasReady:true,gasAlarm:false,pir:false,flame:false,sound:false,water:false,door:false,panic:false,mat:false,
       laser:2900,laserBroken:false,sharp:900,sharpClose:false,dist:120,distClose:false,ax:1850,ay:1840,safeMoved:false,rfid:'',key:''},
     outputs:{siren:false,locked:false,fan:false}};
  dlog('System started'); dlog('Disarmed (website)');
}
function dlog(m){ var t=new Date(); D.events.unshift({t:('0'+t.getHours()).slice(-2)+':'+('0'+t.getMinutes()).slice(-2)+':'+('0'+t.getSeconds()).slice(-2),m:m}); D.events=D.events.slice(0,10); }
function dmode(m,cd){ D.mode=m; D.countdown=cd||0; }
function demoTick(){
  if(!D) demoInit();
  var s=D.sensors; D.uptime++;
  s.temp=+(24+Math.sin(Date.now()/9000)*2+Math.random()*0.3).toFixed(1);
  s.gas=Math.round(600+Math.random()*120); s.dist=Math.round(90+Math.random()*60);
  s.pir=Math.random()<0.08; s.sound=Math.random()<0.04;
  if(D.mode==='EXIT_DELAY'){ D.countdown--; if(D.countdown<=0){ dmode('ARMED'); D.outputs.locked=true; dlog('System ARMED'); } }
  else if(D.mode==='ARMED' && Math.random()<0.06){ s.door=true; dmode('ENTRY_DELAY',15); dlog('Front door opened - enter code'); }
  else if(D.mode==='ENTRY_DELAY'){ D.countdown--; if(D.countdown<=0){ dmode('ALARM'); D.alarmReason='Front door opened, no code entered'; D.outputs.siren=true; dlog('ALARM: '+D.alarmReason); } }
  else if(D.mode==='ARMED' && Math.random()<0.05){ s.mat=true; dlog('Warning: Someone stepped on the door mat'); }
  else { s.mat=false; }
  if(D.mode==='DISARMED'||D.mode==='EXIT_DELAY') s.door=false;
  D.outputs.fan=s.temp>=FAN;
  return D;
}
function demoCmd(c){
  if(code!=='1234') return 'Wrong code (demo code is 1234)';
  if(c==='arm'){ if(D.mode!=='DISARMED') return 'Already armed'; dmode('EXIT_DELAY',15); dlog('Arming (website) - 15 s to leave'); return 'Arming - leave now'; }
  if(c==='disarm'){ if(D.mode==='DISARMED') return 'Already disarmed'; dmode('DISARMED'); D.alarmReason=''; D.outputs.siren=false; D.outputs.locked=false; D.sensors.door=false; dlog('Disarmed (website)'); return 'Disarmed'; }
  D.outputs.siren=false; dlog('Siren silenced (website)'); return 'Siren off';
}
if(DEMO){ $('demo').style.display='inline-block'; $('camip').textContent='demo'; $('ns').firstChild.textContent='DEMO - NO CAMERA'; }
drawPin(); poll();
</script>
</body>
</html>
)HTML";
