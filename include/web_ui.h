#pragma once
#include <Arduino.h>

// The settings page, served by the clock itself.
static const char WEB_UI[] PROGMEM = R"TIDELANTERN(
<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="theme-color" content="#081620"><title>TideLantern</title>
<style>
:root{color-scheme:dark;--bg:#081620;--card:#0f222f;--line:#24414f;--ink:#eef6f8;--muted:#93aab5;--accent:#6fdbe4;--gold:#ffce84;--field:#0a1a25}
*{box-sizing:border-box}[hidden]{display:none!important}
body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.5 system-ui,-apple-system,"Segoe UI",sans-serif}
.wrap{max-width:620px;margin:auto;padding:0 16px}
header{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:18px 16px 10px}
h1{font-size:1.3rem;margin:0;letter-spacing:-.02em}
#status{font-size:12px;color:var(--muted);border:1px solid var(--line);border-radius:99px;padding:4px 11px}
#status.on{color:#9fe0b0;border-color:#346b50}
nav{position:sticky;top:0;z-index:2;background:var(--bg);border-bottom:1px solid var(--line)}
nav .wrap{display:flex;gap:2px}
nav button{flex:1;background:none;border:0;border-bottom:3px solid transparent;border-radius:0;color:var(--muted);padding:12px 2px;font-size:14px}
nav button[aria-selected=true]{color:var(--ink);border-bottom-color:var(--accent)}
main{padding-top:16px;padding-bottom:110px}
.card{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:18px;margin-bottom:14px}
h2{font-size:12px;text-transform:uppercase;letter-spacing:.12em;color:var(--muted);margin:0 0 12px}
label{display:block;font-size:14px;font-weight:600;margin:12px 0 5px}
input,select,button{font:inherit}
input,select{width:100%;min-height:46px;padding:10px 12px;color:var(--ink);background:var(--field);border:1px solid var(--line);border-radius:10px}
input:focus-visible,select:focus-visible,button:focus-visible{outline:2px solid var(--accent);outline-offset:2px}
button{min-height:44px;padding:10px 16px;border:0;border-radius:10px;background:var(--accent);color:#06222a;font-weight:700;cursor:pointer}
button.quiet,.result{background:#1b3645;color:var(--ink)}
button.wide{width:100%;margin-top:12px}
.two{display:grid;grid-template-columns:1fr 1fr;gap:12px}
.sw{display:flex;align-items:center;justify-content:space-between;gap:14px;font-weight:400;padding:11px 0;margin:0;border-top:1px solid var(--line)}
.sw b{display:block;font-size:15px}.sw small,p,.hint{color:var(--muted);font-size:13px;margin:6px 0 0}
.sw input{width:22px;height:22px;min-height:0;flex:none;accent-color:var(--accent)}
.hero{text-align:center;padding:24px 18px}
.hero .big{font-size:3.1rem;font-weight:800;line-height:1.1;color:var(--gold)}
.hero .name{font-size:1.15rem;font-weight:700}
canvas{width:100%;height:auto;display:block;background:var(--field);border-radius:10px}
dl{display:grid;grid-template-columns:auto 1fr;gap:8px 16px;margin:0;font-size:14px}dt{color:var(--muted)}dd{margin:0;text-align:right;overflow-wrap:anywhere}
.msg{font-size:13px;color:var(--muted);margin-top:10px}.msg.bad{color:#f4a79d}
.setup{border-color:var(--gold)}
.result{display:block;width:100%;text-align:left;margin-top:6px;font-weight:500}
details summary{cursor:pointer;color:var(--muted);font-size:14px;margin-top:12px}
#savebar{position:fixed;left:0;right:0;bottom:0;background:#0c1e2a;border-top:1px solid var(--line);padding:12px 0 calc(12px + env(safe-area-inset-bottom))}
#savebar .wrap{display:flex;align-items:center;gap:12px}#saveMsg{flex:1;margin:0}
footer{color:var(--muted);font-size:12px;text-align:center;padding:14px}
.rule{margin-top:10px}
@media(max-width:420px){.two{grid-template-columns:1fr}}
</style></head><body>
<header class="wrap"><h1>TideLantern</h1><span id="status">Connecting…</span></header>
<nav><div class="wrap" role="tablist"><button type="button" role="tab" data-tab="home">Home</button><button type="button" role="tab" data-tab="water">Waterway</button><button type="button" role="tab" data-tab="screens">Screens</button><button type="button" role="tab" data-tab="clock">Clock</button><button type="button" role="tab" data-tab="wifi">Wi-Fi</button></div></nav>
<main class="wrap">
<section data-panel="home" hidden>
<div class="card hero"><div class="name" id="site">TideLantern</div><p id="nextLabel">Waiting for the tides</p><div class="big" id="nextTime">—</div><p id="nextHeight"></p></div>
<div class="card "><h2>Tides, next two days</h2><canvas id="curve" width="560" height="200" role="img" aria-label="Tide curve"></canvas><p id="curveNote">Smoothed between predicted highs and lows. Not a measured water level and not for navigation.</p></div>
<div class="card "><h2>Right now</h2><dl><dt>Wind</dt><dd id="wind">—</dd><dt>Waves</dt><dd id="waves">—</dd><dt>Sea</dt><dd id="sea">—</dd><dt>Air</dt><dd id="air">—</dd><dt>Address</dt><dd id="address">—</dd></dl></div>
</section>
<section data-panel="water" hidden>
<div class="card "><h2>Find your spot</h2><label for="search">Town, harbor or marina</label><input id="search" maxlength="100" placeholder="Friday Harbor, WA"><button type="button" class="wide quiet" id="searchBtn">Search</button><div id="results"></div><p>Search uses © OpenStreetMap contributors (Nominatim).</p></div>
<div class="card "><h2>Your waterway</h2><label for="siteName">Name shown on the screen</label><input id="siteName" maxlength="64">
<label for="station">NOAA tide station</label><select id="station"></select><p id="stationHelp">Tides can differ a lot between nearby inlets, so check the station is the right water.</p><label class="sw"><span><b>Estimate tides elsewhere</b><small>Outside NOAA coverage, use a computer model. It is rougher than a tide station and is labeled MODEL.</small></span><input type="checkbox" id="modelTides"></label><details><summary>Coordinates and station ID</summary><div class="two"><div><label for="lat">Latitude</label><input id="lat" type="number" step="0.00001" min="-90" max="90"></div><div><label for="lon">Longitude</label><input id="lon" type="number" step="0.00001" min="-180" max="180"></div></div><label for="manual">NOAA station ID</label><input id="manual" maxlength="10"><button type="button" class="wide quiet" id="useId">Use this station</button></details></div>
</section>
<section data-panel="screens" hidden>
<div class="card "><h2>Right screen</h2><div><label for="view">Shows</label><select id="view"><option value="11">My rotation</option><option value="2">Harbor gauge</option><option value="0">Tide graph</option><option value="1">Wind and sea</option><option value="3">Air and sea temperature</option><option value="4">Best low tides</option><option value="5">Moon and tides</option><option value="6">Daylight</option><option value="7">Barometer</option><option value="8">Go times</option><option value="9">Tide pool</option><option value="10">Live tide</option></select></div><div id="rotWrap"><p>Tick the views to include. They play in this order.</p><label class="sw"><span><b>Tide graph</b><small>Next high or low and the curve</small></span><input type="checkbox" id="r0"></label><label class="sw"><span><b>Wind and sea</b><small>Wind, gusts, waves, sea temperature</small></span><input type="checkbox" id="r1"></label><label class="sw"><span><b>Harbor gauge</b><small>The dial fills and empties with the tide</small></span><input type="checkbox" id="r2"></label><label class="sw"><span><b>Air and sea temperature</b></span><input type="checkbox" id="r3"></label><label class="sw"><span><b>Best low tides</b><small>The week’s lowest daylight lows</small></span><input type="checkbox" id="r4"></label><label class="sw"><span><b>Moon and tides</b><small>Whether bigger or smaller tides are coming</small></span><input type="checkbox" id="r5"></label><label class="sw"><span><b>Daylight</b><small>First light, sunrise, sunset</small></span><input type="checkbox" id="r6"></label><label class="sw"><span><b>Barometer</b><small>Pressure and its three hour trend</small></span><input type="checkbox" id="r7"></label><label class="sw"><span><b>Go times</b><small>When the tide suits your beach walk or boat</small></span><input type="checkbox" id="r8"></label><label class="sw"><span><b>Tide pool</b><small>Creatures appear as the water drops</small></span><input type="checkbox" id="r9"></label><label class="sw"><span><b>Live tide</b><small>Live sensor against the forecast</small></span><input type="checkbox" id="r10"></label><div><label for="rotateSeconds">Change every</label><select id="rotateSeconds"><option value="10">10 seconds</option><option value="15">15 seconds</option><option value="20">20 seconds</option><option value="30">30 seconds</option><option value="45">45 seconds</option><option value="60">60 seconds</option></select></div></div></div>
<div class="card "><h2>Go times</h2><p>Say what you like to do and the tide it needs. The Go times view counts down to the next daylight chance.</p><div class="rule"><label class="sw"><span><b>Watch for tide 1</b></span><input type="checkbox" id="goOn0"></label><label for="goName0">What you want to do</label><input id="goName0" maxlength="16" list="ideas"><div class="two"><div><label for="goAbove0">When the tide is</label><select id="goAbove0"><option value="0">Below</option><option value="1">Above</option></select></div><div><label for="goLevel0">Height (<span class="unit">ft</span>)</label><input id="goLevel0" type="number" step="0.1"></div></div></div><div class="rule"><label class="sw"><span><b>Watch for tide 2</b></span><input type="checkbox" id="goOn1"></label><label for="goName1">What you want to do</label><input id="goName1" maxlength="16" list="ideas"><div class="two"><div><label for="goAbove1">When the tide is</label><select id="goAbove1"><option value="0">Below</option><option value="1">Above</option></select></div><div><label for="goLevel1">Height (<span class="unit">ft</span>)</label><input id="goLevel1" type="number" step="0.1"></div></div></div><datalist id="ideas"><option>Beach walk</option><option>Tide pooling</option><option>Clamming</option><option>Boat launch</option><option>Kayaking</option><option>Fishing</option></datalist><p>Heights are those of your tide predictions. Check the real water before you rely on it.</p></div>
<div class="card "><h2>Surprises</h2><label class="sw"><span><b>Big tide moments</b><small>The right screen changes at each turn of the tide and for the week’s biggest tides</small></span><input type="checkbox" id="moments"></label><div><label for="visitors">Harbor visitors</label><select id="visitors"><option value="0">Automatic by season</option><option value="1">None</option><option value="2">Show the whale now</option><option value="3">Show fireworks now</option><option value="4">Show boat lights now</option></select></div><p>Visitors appear with the Living harbor face. They are decoration, not sightings.</p></div>
<div class="card "><h2>Look</h2><div><label for="clockFace">Clock face</label><select id="clockFace"><option value="0">Living harbor</option><option value="1">Tide dial</option><option value="2">Ship’s clock</option><option value="3">Simple</option></select></div><p id="faceNote"></p><div><label for="scheme">Colors, both screens</label><select id="scheme"><option value="0">Full color</option><option value="1">Amber lantern</option><option value="2">Night red</option></select></div><label class="sw"><span><b>Animation</b><small>Moving water, boat, crab, stars and more</small></span><input type="checkbox" id="motion"></label><div><label for="units">Measurements</label><select id="units"><option value="0">Feet and Fahrenheit</option><option value="1">Meters and Celsius</option></select></div></div>
<div class="card "><h2>Screen alignment</h2><p>Turn a picture slightly if a screen sits crooked in your housing. Right means clockwise.</p><div class="two"><div><label for="tiltLeft">Left screen</label><select id="tiltLeft"><option value="-10">10° left</option><option value="-9">9° left</option><option value="-8">8° left</option><option value="-7">7° left</option><option value="-6">6° left</option><option value="-5">5° left</option><option value="-4">4° left</option><option value="-3">3° left</option><option value="-2">2° left</option><option value="-1">1° left</option><option value="0">Straight</option><option value="1">1° right</option><option value="2">2° right</option><option value="3">3° right</option><option value="4">4° right</option><option value="5">5° right</option><option value="6">6° right</option><option value="7">7° right</option><option value="8">8° right</option><option value="9">9° right</option><option value="10">10° right</option></select></div><div><label for="tiltRight">Right screen</label><select id="tiltRight"><option value="-10">10° left</option><option value="-9">9° left</option><option value="-8">8° left</option><option value="-7">7° left</option><option value="-6">6° left</option><option value="-5">5° left</option><option value="-4">4° left</option><option value="-3">3° left</option><option value="-2">2° left</option><option value="-1">1° left</option><option value="0">Straight</option><option value="1">1° right</option><option value="2">2° right</option><option value="3">3° right</option><option value="4">4° right</option><option value="5">5° right</option><option value="6">6° right</option><option value="7">7° right</option><option value="8">8° right</option><option value="9">9° right</option><option value="10">10° right</option></select></div></div></div>
</section>
<section data-panel="clock" hidden>
<div class="card "><h2>Time and date</h2><div class="two"><div><label for="clock24">Time</label><select id="clock24"><option value="0">12 hour</option><option value="1">24 hour</option></select></div><div><label for="dateStyle">Date</label><select id="dateStyle"><option value="0">December 27</option><option value="1">12/27/2026</option><option value="2">27/12/2026</option><option value="3">2026-12-27</option></select></div></div><div><label for="tzStyle">Time zone label</label><select id="tzStyle"><option value="0">Short name (PST)</option><option value="1">UTC offset</option><option value="2">Hidden</option></select></div><label class="sw"><span><b>Show seconds</b><small>A dot travels round the edge</small></span><input type="checkbox" id="seconds"></label><label class="sw"><span><b>Leading zero</b><small>07:05 instead of 7:05</small></span><input type="checkbox" id="leadingZero"></label><label class="sw"><span><b>Weather on the clock</b><small>Air temperature and sky above the time</small></span><input type="checkbox" id="clockWeather"></label><p>The time zone follows your waterway.</p></div>
<div class="card "><h2>Night mode</h2><label class="sw"><span><b>Dim at night</b><small>Both screens</small></span><input type="checkbox" id="nightOn"></label><div id="nightWrap"><div class="two"><div><label for="nightStart">From</label><input id="nightStart" type="time"></div><div><label for="nightEnd">Until</label><input id="nightEnd" type="time"></div></div><div><label for="nightLevel">Brightness</label><select id="nightLevel"><option value="0">Dim</option><option value="1">Very dim</option><option value="2">Screens off</option></select></div></div></div>
</section>
<section data-panel="wifi" hidden>
<div class="card "><h2>Wi-Fi</h2><p id="wifiNow"></p><button type="button" class="wide quiet" id="scan">Scan for networks</button><div id="networks"></div><form id="wifiForm"><label for="ssid">Network name</label><input id="ssid" maxlength="32" required autocomplete="off"><label for="password">Wi-Fi password</label><input id="password" type="password" maxlength="63" autocomplete="new-password"><label class="sw"><span><b>Show password</b></span><input type="checkbox" id="showPw"></label><button class="wide">Save and connect</button></form><div class="msg" id="wifiMsg" role="status">Only 2.4 GHz networks work.</div></div>
<div class="card "><h2>Page password</h2><p>Optional. Keeps others on your Wi-Fi from changing the clock. You sign in with the name <b>tide</b>. Forgotten it? Hold the BOOT button on the board for five seconds.</p><label for="pagePw">New password</label><input id="pagePw" type="password" maxlength="32" autocomplete="new-password"><button type="button" class="wide" id="setPw">Save password</button><button type="button" class="wide quiet" id="clearPw" hidden>Remove password</button><div class="msg" id="pwMsg" role="status"></div></div>
</section>
</main>
<footer>TideLantern <span id="version"></span> · NOAA CO-OPS · Open-Meteo · © OpenStreetMap contributors<br>For information only. Not for navigation or safety decisions.</footer>
<div id="savebar" hidden><div class="wrap"><div class="msg" id="saveMsg" role="status"></div><button type="button" id="save">Save</button></div></div>
<script>
'use strict';
const $=id=>document.getElementById(id);
const CATALOG='https://tikishark777.github.io/TideLantern/tide-stations.json';
let stations=[{id:'9447130',name:'Seattle, WA',lat:47.6026,lon:-122.3393},{id:'9446484',name:'Tacoma, WA',lat:47.2667,lon:-122.4133},{id:'9444900',name:'Port Townsend, WA',lat:48.1117,lon:-122.7597},{id:'9449880',name:'Friday Harbor, WA',lat:48.5453,lon:-123.0125},{id:'9414290',name:'San Francisco, CA',lat:37.8063,lon:-122.4659},{id:'8518750',name:'The Battery, NY',lat:40.7006,lon:-74.0142}];
let state=null,dirty=false;
const PLAIN=['siteName','lat','lon','station','view','rotateSeconds','clockFace','scheme','goName0','goName1','goAbove0','goAbove1','goLevel0','goLevel1','visitors','units','tiltLeft','tiltRight','clock24','dateStyle','tzStyle','nightStart','nightEnd','nightLevel'];
const CHECKS=['modelTides','motion','seconds','leadingZero','clockWeather','nightOn','goOn0','goOn1','moments'];
function say(id,text,bad){$(id).textContent=text;$(id).classList.toggle('bad',!!bad)}
async function api(url,body){
  const o={cache:'no-store'};
  if(body){o.method='POST';o.headers={'Content-Type':'application/x-www-form-urlencoded','X-Tide':'1'};o.body=new URLSearchParams(body)}
  const r=await fetch(url,o);
  const d=await r.json().catch(()=>({error:r.status===401?'Reload the page to sign in':'The clock did not answer properly'}));
  if(!r.ok||d.error)throw Error(d.error||'Error '+r.status);
  return d;
}
function tab(name){
  document.querySelectorAll('[data-panel]').forEach(p=>p.hidden=p.dataset.panel!==name);
  document.querySelectorAll('[data-tab]').forEach(b=>b.setAttribute('aria-selected',b.dataset.tab===name));
  $('savebar').hidden=name==='home'||name==='wifi';
}
function km(a,b,c,d){const r=x=>x*Math.PI/180,q=Math.sin(r(c-a)/2)**2+Math.cos(r(a))*Math.cos(r(c))*Math.sin(r(d-b)/2)**2;return 12742*Math.asin(Math.min(1,Math.sqrt(q)))}
// Offers the nearest stations; keeps `chosen` selected, or picks the closest.
function fillStations(chosen,auto){
  const lat=Number($('lat').value),lon=Number($('lon').value),sel=$('station');
  const list=stations.map(s=>({...s,far:km(lat,lon,s.lat,s.lon)})).sort((a,b)=>a.far-b.far).filter(s=>s.far<=200).slice(0,10);
  const add=(v,t)=>{const o=document.createElement('option');o.value=v;o.textContent=t;sel.appendChild(o)};
  sel.replaceChildren();add('','No NOAA station');
  list.forEach(s=>add(s.id,s.name+' · '+Math.round(s.far)+' km'));
  if(chosen&&!list.some(s=>s.id===chosen)){const s=stations.find(s=>s.id===chosen);add(chosen,s?s.name:'Station '+chosen)}
  sel.value=auto?(list.length&&list[0].far<=80?list[0].id:''):chosen;
  $('manual').value=sel.value;
  $('stationHelp').textContent=list.length?'Tides can differ a lot between nearby inlets, so check the station is the right water.':'No NOAA station within 200 km. Leave this on "No NOAA station" to use the estimate below.';
}
const FACES=['A harbor that follows your real sky, weather and tide.','The next twelve hours of tide wrap around the rim. H and L mark high and low water.','A brass clock with hands and a small tide dial.','Large time, date and weather, with the next tide.'];
function showParts(){$('faceNote').textContent=FACES[$('clockFace').value];$('rotWrap').hidden=$('view').value!=='11';$('nightWrap').hidden=!$('nightOn').checked}
let shownUnits=0;
function fill(d){
  (d.go||[]).forEach((g,i)=>{d['goOn'+i]=g.on;d['goName'+i]=g.name;d['goAbove'+i]=g.above?1:0;d['goLevel'+i]=g.level});
  shownUnits=d.units;document.querySelectorAll('.unit').forEach(u=>u.textContent=d.units?'m':'ft');
  for(const k of PLAIN)if(k!=='station')$(k).value=d[k];
  $('clock24').value=d.clock24?'1':'0';
  for(const k of CHECKS)$(k).checked=!!d[k];
  for(let i=0;i<11;i++)$('r'+i).checked=!!(d.rotation&(1<<i));
  fillStations(d.station,false);showParts();
}
function curve(events){
  const c=$('curve'),x=c.getContext('2d'),w=c.width,h=c.height;x.clearRect(0,0,w,h);x.font='20px system-ui';x.fillStyle='#93aab5';
  if(!events||events.length<2){x.fillText('No tide data yet',20,h/2);return}
  const t0=events[0].epoch,t1=events[events.length-1].epoch,v=events.map(e=>e.height),lo=Math.min(...v),hi=Math.max(...v);
  const px=t=>8+(t-t0)/(t1-t0)*(w-16),py=y=>h-30-(y-lo)/((hi-lo)||1)*(h-55);
  x.strokeStyle='#6fdbe4';x.lineWidth=3;x.beginPath();
  for(let j=0;j+1<events.length;j++){const a=events[j],b=events[j+1];for(let k=0;k<=24;k++){const f=k/24,X=px(a.epoch+(b.epoch-a.epoch)*f),Y=py(a.height+(b.height-a.height)*(1-Math.cos(Math.PI*f))/2);(j||k)?x.lineTo(X,Y):x.moveTo(X,Y)}}
  x.stroke();
  const now=Date.now()/1000;
  if(now>t0&&now<t1){x.strokeStyle='#ffce84';x.setLineDash([6,6]);x.beginPath();x.moveTo(px(now),6);x.lineTo(px(now),h-6);x.stroke();x.setLineDash([]);x.fillStyle='#ffce84';x.fillText('now',Math.min(w-45,px(now)+6),h-8)}
}
function show(d){
  $('status').textContent=d.connected?'Connected':'Setup mode';$('status').classList.toggle('on',d.connected);
  $('site').textContent=d.siteName;
  $('nextLabel').textContent=d.nextKind?'Next '+d.nextKind.toLowerCase()+' tide'+(d.modelled?' (model estimate)':''):'No tide data yet';
  $('nextTime').textContent=d.nextTime||'—';$('nextHeight').textContent=d.nextHeight||'';
  for(const k of ['wind','waves','sea','air'])$(k).textContent=d[k]||'—';
  $('address').textContent=d.connected?d.ip+'  ·  tidelantern.local':'192.168.4.1';
  $('wifiNow').textContent=d.connected?'Connected to '+d.network+'.':'Choose your home network and enter its password.';
  $('clearPw').hidden=!d.locked;$('version').textContent=d.version;
  curve(d.events);
}
async function load(first){
  try{const d=await api('/api/state');state=d;show(d);if(first||!dirty)fill(d);
    if(first){tab(d.connected?'home':'wifi')}
  }catch(e){$('status').textContent='No answer';$('status').classList.remove('on');if(first){tab('home');setTimeout(()=>load(true),5000)}}
}
async function save(){
  const body={};
  for(const k of PLAIN)body[k]=$(k).value;
  for(const k of CHECKS)body[k]=$(k).checked?'1':'0';
  let mask=0;for(let i=0;i<11;i++)if($('r'+i).checked)mask|=1<<i;
  body.rotation=mask;
  $('save').disabled=true;
  try{const d=await api('/api/settings',body);dirty=false;say('saveMsg',d.message);setTimeout(()=>load(false),700);setTimeout(()=>load(false),6000)}
  catch(e){say('saveMsg',e.message,true)}
  finally{$('save').disabled=false}
}
document.querySelectorAll('[data-tab]').forEach(b=>b.addEventListener('click',()=>tab(b.dataset.tab)));
for(const id of PLAIN.concat(CHECKS,[0,1,2,3,4,5,6,7,8,9,10].map(i=>'r'+i)))$(id).addEventListener('change',()=>{dirty=true;say('saveMsg','Changes not saved yet');showParts()});
for(const id of ['lat','lon'])$(id).addEventListener('change',()=>fillStations($('station').value,true));
$('station').addEventListener('change',()=>$('manual').value=$('station').value);
$('useId').addEventListener('click',()=>{const id=$('manual').value.trim();if(id&&!/^[a-zA-Z0-9]{5,10}$/.test(id)){say('saveMsg','A station ID is 5 to 10 letters or numbers',true);return}fillStations(id,false);dirty=true;say('saveMsg','Changes not saved yet')});
$('save').addEventListener('click',save);
$('units').addEventListener('change',()=>{const u=Number($('units').value);if(u===shownUnits)return;
  for(const i of [0,1]){const e=$('goLevel'+i);if(e.value!=='')e.value=(Number(e.value)*(u?0.3048:1/0.3048)).toFixed(1)}
  shownUnits=u;document.querySelectorAll('.unit').forEach(x=>x.textContent=u?'m':'ft')});
$('searchBtn').addEventListener('click',async()=>{
  const q=$('search').value.trim(),box=$('results');box.replaceChildren();
  if(q.length<3){box.textContent='Type at least three letters.';return}
  $('searchBtn').disabled=true;box.textContent='Searching…';
  try{
    const list=await api('/api/search?q='+encodeURIComponent(q));box.replaceChildren();
    if(!list.length)box.textContent='Nothing found. Try a nearby town.';
    list.forEach(p=>{const b=document.createElement('button');b.type='button';b.className='result';b.textContent=p.display_name;
      b.addEventListener('click',()=>{$('siteName').value=p.display_name.split(',').slice(0,2).join(',').slice(0,64);$('lat').value=Number(p.lat).toFixed(5);$('lon').value=Number(p.lon).toFixed(5);fillStations('',true);box.replaceChildren();dirty=true;say('saveMsg','Check the station, then press Save')});
      box.appendChild(b)});
  }catch(e){box.textContent=e.message}
  finally{$('searchBtn').disabled=false}
});
$('search').addEventListener('keydown',e=>{if(e.key==='Enter'){e.preventDefault();$('searchBtn').click()}});
$('scan').addEventListener('click',async()=>{
  const box=$('networks');box.textContent='Scanning…';$('scan').disabled=true;
  try{
    const d=await api('/api/wifi/scan');box.replaceChildren();
    d.networks.sort((a,b)=>b.rssi-a.rssi).forEach(n=>{const b=document.createElement('button');b.type='button';b.className='result';b.textContent=n.ssid+(n.rssi>-60?' · strong':n.rssi>-72?' · good':' · weak');
      b.addEventListener('click',()=>{$('ssid').value=n.ssid;$('password').value='';$('password').focus()});box.appendChild(b)});
    if(!d.networks.length)box.textContent='No networks found. Type the name below.';
  }catch(e){box.textContent=e.message}
  finally{$('scan').disabled=false}
});
$('showPw').addEventListener('change',()=>$('password').type=$('showPw').checked?'text':'password');
$('wifiForm').addEventListener('submit',async e=>{e.preventDefault();
  try{const d=await api('/api/wifi',{ssid:$('ssid').value,password:$('password').value});say('wifiMsg',d.message)}catch(err){say('wifiMsg',err.message,true)}});
async function password(value){
  try{const d=await api('/api/password',{password:value});$('pagePw').value='';say('pwMsg',d.message);setTimeout(()=>load(false),800)}catch(e){say('pwMsg',e.message,true)}
}
$('setPw').addEventListener('click',()=>{if($('pagePw').value.length<6){say('pwMsg','Use at least 6 characters',true);return}password($('pagePw').value)});
$('clearPw').addEventListener('click',()=>password(''));
fetch(CATALOG).then(r=>r.json()).then(d=>{if(d.stations&&d.stations.length>100){stations=d.stations;if(state&&!dirty)fillStations(state.station,false)}}).catch(()=>{});
load(true);
setInterval(()=>load(false),30000);
</script></body></html>
)TIDELANTERN";
