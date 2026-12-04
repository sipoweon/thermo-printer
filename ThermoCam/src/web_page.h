// Handy-Seite (eine Datei, ohne externe Abhängigkeiten). Aufbau wie die Kamera:
// Tabs Kamera / Looks / Vom Handy / Einstellungen. Die Einstellungen beschreibt der Server in
// /api/state, die Seite baut daraus die Bedienelemente – neue Einstellungen brauchen also
// nur einen Eintrag in web.cpp (Gruppe bestimmt den Platz, siehe PLACE unten).
#pragma once

static const char kPage[] = R"HTML(<!doctype html>
<html lang="de"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover,user-scalable=no">
<meta name="color-scheme" content="dark">
<meta name="theme-color" content="#121214">
<meta name="mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-status-bar-style" content="black-translucent">
<meta name="apple-mobile-web-app-title" content="ThermoCam">
<link rel="manifest" href="/manifest.json">
<link rel="apple-touch-icon" href="/icon.png">
<title>ThermoCam</title>
<style>
:root{--bg:#121214;--bar:#28292e;--bar2:#34353b;--line:#3a3b42;--text:#ebebeb;--dim:#8c8e96;--acc:#ffb000;
--ok:#3cc85a;--err:#f0463c;--blue:#4696ff;--paper:#eeeae0;--nav:64px}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent;-webkit-user-select:none;user-select:none}
html,body{background:var(--bg);margin:0;height:100%}
body{color:var(--text);font:16px/1.35 -apple-system,system-ui,"Segoe UI",Roboto,sans-serif;overscroll-behavior:none}
main{max-width:560px;margin:0 auto;padding:calc(10px + env(safe-area-inset-top)) 14px calc(var(--nav) + 24px + env(safe-area-inset-bottom))}
section{display:none}section.on{display:block;animation:fade .18s}
@keyframes fade{from{opacity:0}to{opacity:1}}
h2{font-size:13px;font-weight:600;color:var(--dim);margin:22px 8px 8px;letter-spacing:.02em}
.card{background:var(--bar);border-radius:18px;padding:4px 16px}
.row{display:flex;align-items:center;justify-content:space-between;gap:12px;min-height:56px;border-bottom:1px solid var(--line);padding:8px 0}
.row:last-child{border-bottom:0}
.row.col{display:block;padding:12px 0}
.row.col>.lab{margin-bottom:10px}
.lab{color:var(--text)}
.val{color:var(--acc);font-weight:600;font-variant-numeric:tabular-nums;min-width:46px;text-align:center}
/* − / + wie an der Kamera */
.step{display:flex;align-items:center;gap:6px;flex:none}
.step button,.rnd{width:40px;height:40px;border-radius:50%;border:0;background:var(--bar2);color:var(--text);
font-size:24px;line-height:1;display:flex;align-items:center;justify-content:center;padding:0}
.step button:active,.rnd:active,.qb:active,.btn:active,.seg button:active{filter:brightness(1.35)}
.seg{display:grid;grid-auto-flow:column;grid-auto-columns:1fr;background:#1d1e22;border-radius:12px;padding:3px;gap:3px}
.seg.many{grid-auto-flow:row;grid-template-columns:repeat(3,1fr)}
.seg button{min-width:0;border:0;background:transparent;color:var(--text);padding:10px 8px;
border-radius:9px;font:inherit;font-size:14px}
.seg button.on{background:var(--acc);color:#141414;font-weight:600}
.sw{width:52px;height:31px;border-radius:16px;background:#4a4b52;position:relative;border:0;flex:none}
.sw::after{content:"";position:absolute;top:3px;left:3px;width:25px;height:25px;border-radius:50%;background:#fff;transition:left .15s}
.sw.on{background:var(--acc)}.sw.on::after{left:24px}
input[type=text]{width:100%;background:#1d1e22;border:1px solid var(--line);border-radius:12px;color:var(--text);
font:inherit;padding:11px 12px;outline:none;-webkit-user-select:text;user-select:text}
input[type=text]:focus{border-color:var(--acc)}
.btns{display:grid;grid-template-columns:1fr 1fr;gap:8px;padding:12px 0}
.btn{border:0;border-radius:14px;padding:14px 8px;background:var(--bar2);color:var(--text);font:inherit;font-size:15px;
text-align:center;text-decoration:none;display:block}
.btn.main{background:var(--acc);color:#141414;font-weight:700}
.btn.wide{grid-column:1/-1}.btn.warn{color:var(--err)}.btn:disabled{opacity:.45}
.hint{color:var(--dim);font-size:13px;padding:10px 4px}
/* Kamera-Tab */
.pill{display:flex;align-items:center;gap:10px;background:var(--bar);border-radius:999px;padding:11px 18px;margin:6px auto 0;width:max-content;max-width:100%}
#dot{width:10px;height:10px;border-radius:50%;background:var(--acc);flex:none}
#stx{white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
#msg{color:var(--dim);font-size:14px;text-align:center;min-height:20px;margin-top:8px}
.look{display:flex;align-items:center;justify-content:space-between;margin:26px 0 8px}
.look .rnd{width:54px;height:54px;font-size:30px}
#lname{font-size:22px;font-weight:600;color:var(--acc);text-align:center}
.dots{display:flex;justify-content:center;gap:7px;margin-top:8px}
.dots i{width:7px;height:7px;border-radius:50%;background:var(--bar2)}.dots i.on{background:var(--acc)}
#ldith{color:var(--dim);font-size:13px;text-align:center;margin-top:4px}
.evc{display:flex;align-items:center;justify-content:space-between;gap:4px;margin:18px auto 6px;width:236px;
background:var(--bar);border-radius:999px;padding:5px}
.evc .rnd{width:46px;height:46px}
.evm{display:flex;align-items:center;gap:8px}
.evm svg{width:24px;height:24px;stroke:var(--acc);fill:none;stroke-width:2;stroke-linecap:round}
.evm .val{font-size:20px;min-width:34px;text-align:left}
.evl{color:var(--dim);font-size:12px;text-align:center}
.zseg{width:236px;margin:14px auto 0}
.fh{color:var(--dim);font-size:12.5px;margin-top:3px;line-height:1.35}
.row>.fh{flex-basis:100%;margin-top:-4px}.row.wrap{flex-wrap:wrap}
.row.off .lab{color:var(--dim)}.row.off .step,.row.off .seg,.row.off .sw{opacity:.35;pointer-events:none}
#shoot{display:block;margin:26px auto 8px;width:104px;height:104px;border-radius:50%;border:5px solid var(--text);
background:transparent;padding:6px}
#shoot span{display:block;width:100%;height:100%;border-radius:50%;background:var(--acc);transition:transform .1s}
#shoot:active span{transform:scale(.88)}
.quick{display:grid;grid-template-columns:repeat(3,1fr);gap:10px;margin-top:22px}
.qb{border:0;background:var(--bar);color:var(--text);border-radius:16px;padding:12px 4px 10px;font:inherit;font-size:13px;
line-height:1.2;text-align:center;display:flex;flex-direction:column;align-items:center;gap:6px}
.qb svg{width:24px;height:24px;stroke:var(--acc);fill:none;stroke-width:2;stroke-linecap:round;stroke-linejoin:round}
#sdline{color:var(--dim);font-size:13px;text-align:center;margin-top:16px}
#pv{display:none;width:100%;border-radius:8px;background:var(--paper);margin-top:12px;image-rendering:pixelated}
input[type=file]{display:none}
.pr{display:flex;justify-content:space-between;align-items:center;width:100%;text-align:left;margin-top:8px}
.pr small{color:var(--dim)}
/* Tab-Leiste */
nav{position:fixed;left:0;right:0;bottom:0;z-index:10;background:rgba(24,24,27,.94);backdrop-filter:blur(14px);
-webkit-backdrop-filter:blur(14px);border-top:1px solid #2a2b30;padding-bottom:env(safe-area-inset-bottom)}
nav div{max-width:560px;margin:0 auto;display:grid;grid-template-columns:repeat(4,1fr);height:var(--nav)}
nav button{border:0;background:none;color:var(--dim);font:inherit;font-size:11px;display:flex;flex-direction:column;
align-items:center;justify-content:center;gap:4px}
nav svg{width:25px;height:25px;fill:none;stroke:currentColor;stroke-width:1.8;stroke-linecap:round;stroke-linejoin:round}
nav button.on{color:var(--acc)}
#off{position:fixed;inset:0;background:rgba(10,10,12,.95);display:none;align-items:center;justify-content:center;
text-align:center;padding:30px;font-size:17px;z-index:30}
</style></head><body>
<main>

<section id="t-cam">
  <div class="pill"><div id="dot"></div><div id="stx">Verbinde …</div></div>
  <div id="msg"></div>
  <div class="look">
    <button class="rnd" id="lprev" aria-label="Voriger Look">‹</button>
    <div><div id="lname">–</div><div class="dots" id="ldots"></div><div id="ldith"></div></div>
    <button class="rnd" id="lnext" aria-label="Nächster Look">›</button>
  </div>
  <div class="evc"><button class="rnd" id="evm" aria-label="Dunkler">−</button>
    <div class="evm"><svg viewBox="0 0 24 24"><circle cx="12" cy="12" r="4"/><path d="M12 2v2M12 20v2M2 12h2M20 12h2M4.9 4.9l1.4 1.4M17.7 17.7l1.4 1.4M4.9 19.1l1.4-1.4M17.7 6.3l1.4-1.4"/></svg><div class="val" id="evv">0</div></div>
    <button class="rnd" id="evp" aria-label="Heller">+</button></div>
  <div class="evl">Belichtung: dunkler − / + heller</div>
  <div class="seg zseg" id="zseg"><button data-z="0">1×</button><button data-z="1">2× Zoom</button></div>
  <button id="shoot" data-a="shoot" aria-label="Foto auslösen"><span></span></button>
  <div class="quick">
    <button class="qb" data-a="again"><svg viewBox="0 0 24 24"><path d="M4 12a8 8 0 0 1 14-5.3M20 4v5h-5M20 12a8 8 0 0 1-14 5.3M4 20v-5h5"/></svg>Letztes Bild drucken</button>
    <button class="qb" data-a="feed"><svg viewBox="0 0 24 24"><path d="M6 3h12v8H6zM12 14v7M8 17l4 4 4-4"/></svg>Papier vorschieben</button>
    <button class="qb" data-a="test"><svg viewBox="0 0 24 24"><rect x="4" y="4" width="16" height="16" rx="2"/><path d="M4 12h16M12 4v16"/></svg>Testdruck</button>
  </div>
  <div id="sdline"></div>
</section>

<section id="t-look">
  <h2>Look</h2>
  <div class="seg" id="lookseg"></div>
  <div class="hint">Vier Plätze für die Kamera (‹ ›). Raster wählen, einstellen, die Wirkung siehst du live im Sucher. Der Name folgt dem Raster, bis du selbst einen vergibst.</div>
  <div class="card" id="lookcard"></div>
  <div class="btns"><button class="btn wide" id="lreset">Look zurücksetzen</button></div>
</section>

<section id="t-druck">
  <h2>Bild vom Handy drucken</h2>
  <div class="card">
    <div class="row col"><div class="lab">Querformat-Fotos längs drucken
      <div class="fh">Längs = um 90° gedreht über die ganze Papierlänge, also deutlich größer. Hochformat-Fotos bleiben, wie sie sind.</div></div>
      <div class="seg" id="rot"><button class="on" data-v="1">Längs (groß)</button><button data-v="0">Quer (klein)</button></div>
      <canvas id="pv"></canvas></div>
    <div class="btns">
      <label class="btn" for="file" id="pick">Foto wählen</label>
      <input type="file" id="file" accept="image/*">
      <button class="btn main" id="up" disabled>Drucken</button>
    </div>
    <div class="hint" id="upmsg" style="color:var(--acc);padding-top:0"></div>
  </div>
  <div class="hint">Gerastert wird auf der Kamera – mit dem aktiven Look.</div>
</section>

<section id="t-set">
  <div id="setcards"></div>
  <h2>Drucker</h2>
  <div class="card"><div id="plist"></div><div id="protorow"></div>
    <div class="btns"><button class="btn" id="scan">Drucker suchen</button><button class="btn" data-a="forget">Vergessen</button></div></div>
  <h2>Gerät</h2>
  <div class="card"><div class="btns">
    <button class="btn" data-a="wifioff">WLAN beenden</button>
    <button class="btn warn" data-a="off" data-q="Kamera ausschalten?">Ausschalten</button>
  </div></div>
  <div class="hint" id="fshint"></div>
</section>

</main>

<nav><div>
  <button data-t="cam"><svg viewBox="0 0 24 24"><path d="M3 8a2 2 0 0 1 2-2h2.5l1.5-2h6l1.5 2H19a2 2 0 0 1 2 2v10a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/><circle cx="12" cy="13" r="4"/></svg>Kamera</button>
  <button data-t="look"><svg viewBox="0 0 24 24"><circle cx="12" cy="12" r="9"/><path d="M12 3v18M12 7h5M12 11h7M12 15h7M12 19h4"/></svg>Looks</button>
  <button data-t="druck"><svg viewBox="0 0 24 24"><path d="M7 9V3h10v6M7 17H5a2 2 0 0 1-2-2v-4a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2v4a2 2 0 0 1-2 2h-2"/><rect x="7" y="14" width="10" height="7"/></svg>Vom Handy</button>
  <button data-t="set"><svg viewBox="0 0 24 24"><path d="M4 6h10M18 6h2M4 12h4M12 12h8M4 18h12M20 18h0"/><circle cx="16" cy="6" r="2"/><circle cx="10" cy="12" r="2"/><circle cx="18" cy="18" r="2"/></svg>Einstellungen</button>
</div></nav>

<div id="off"><div>Verbindung beendet.<br><br><span style="color:var(--dim)">Zum erneuten Verbinden auf der Kamera<br>Menü → „Handy“.</span></div></div>

<script>
const $=s=>document.querySelector(s),$$=s=>document.querySelectorAll(s);
const ctl={};let S=null,built=false,fails=0;
async function api(p,o){const r=await fetch(p,Object.assign({cache:'no-store'},o||{}));return r.json()}
function el(h){const d=document.createElement('div');d.innerHTML=h.trim();return d.firstChild}
function txt(f,v){if(f.o)return f.o[v];let s=f.d?(v/f.d).toFixed(1):''+v;if(f.min<0&&v>0)s='+'+s;return s+(f.u||'')}
function store(k,v){try{localStorage.setItem(k,v)}catch(e){}}
function load(k){try{return localStorage.getItem(k)}catch(e){return null}}

// ---- Tabs
let tab='cam';
function showTab(t){tab=t;$$('section').forEach(s=>s.classList.toggle('on',s.id==='t-'+t));
  $$('nav button').forEach(b=>b.classList.toggle('on',b.dataset.t===t));store('tab',t);window.scrollTo(0,0);}
$$('nav button').forEach(b=>b.onclick=()=>showTab(b.dataset.t));

// ---- Vollbild (Android/Chrome; am iPhone: "Zum Home-Bildschirm")
const standalone=matchMedia('(display-mode: standalone),(display-mode: fullscreen)').matches||navigator.standalone;
function goFull(){const d=document.documentElement;
  if(standalone||document.fullscreenElement||!document.fullscreenEnabled||!d.requestFullscreen)return;
  d.requestFullscreen({navigationUI:'hide'}).catch(()=>{})}
document.addEventListener('click',goFull,{once:true,capture:true});
if(!standalone&&!document.fullscreenEnabled)$('#fshint').textContent='Tipp: Teilen → „Zum Home-Bildschirm“ – dann startet die Seite als App im Vollbild, solange das Handy mit dem Kamera-WLAN verbunden ist.';

// ---- Bedienelemente aus der Feldbeschreibung
function stepper(f){const w=el('<div class="step"><button>−</button><div class="val"></div><button>+</button></div>');
  const [m,p]=w.querySelectorAll('button'),v=w.querySelector('.val');
  const go=d=>{const c=ctl[f.k],n=Math.max(f.min,Math.min(f.max,c.v+d*(f.s||1)));if(n!==c.v)send(f,n)};
  m.onclick=()=>go(-1);p.onclick=()=>go(1);return {w,set(x){v.textContent=txt(f,x)}}}
// Erklärung: in Spalten-Zeilen unter dem Namen, sonst als eigene Zeile unter Name und Regler
function lab(r,f){const l=r.firstChild;l.textContent=f.l;if(!f.h)return;
  const h=document.createElement('div');h.className='fh';h.textContent=f.h;
  if(r.classList.contains('col'))l.append(h);else{r.classList.add('wrap');r.hint=h}}
function fin(r){if(r.hint)r.append(r.hint);return r}
function row(f){
  if(f.t){const r=el('<div class="row col"><div class="lab"></div></div>');lab(r,f);
    const i=el('<input type="text" maxlength="15" autocomplete="off" enterkeyhint="done">');r.append(i);
    i.onchange=()=>{const v=i.value.trim();if(v&&v!==ctl[f.k].v)sendText(f,v)};i.onkeydown=e=>{if(e.key==='Enter')i.blur()};
    return [r,{set(v){if(document.activeElement!==i)i.value=v}}]}
  if(f.b){const r=el('<div class="row"><div class="lab"></div><button class="sw"></button></div>');lab(r,f);
    const b=r.lastChild;b.onclick=()=>send(f,ctl[f.k].v?0:1);return [fin(r),{set(v){b.classList.toggle('on',!!v)}}]}
  if(f.o){const r=el('<div class="row col"><div class="lab"></div><div class="seg"></div></div>');lab(r,f);
    const s=r.lastChild;if(f.o.length>4)s.classList.add('many');const bs=f.o.map((n,i)=>{const b=document.createElement('button');b.textContent=n;b.onclick=()=>send(f,i);s.append(b);return b});
    return [r,{set(v){bs.forEach((b,i)=>b.classList.toggle('on',i==v))},opts(o){bs.forEach((b,i)=>b.textContent=o[i])}}]}
  const r=el('<div class="row"><div class="lab"></div></div>');lab(r,f);const st=stepper(f);r.append(st.w);return [fin(r),st]}

// Wo welches Feld landet: Looks-Tab, eigene Stellen, sonst Einstellungen nach Gruppe
const SKIP={preset:1,exposure:1};const SPECIAL={protocol:'#protorow'};
const TITLE={Bild:'Bild & Druck',Druck:'Bild & Druck'};
function build(fields){
  const sc=$('#setcards');const cards={};
  for(const f of fields){
    if(SKIP[f.k]){ctl[f.k]={f,set(){}};continue}
    const [r,c]=row(f);c.f=f;c.row=r;c.hint=r.querySelector('.fh');ctl[f.k]=c;
    if(f.g==='Looks'){$('#lookcard').append(r);continue}
    if(SPECIAL[f.k]){$(SPECIAL[f.k]).append(r);continue}
    const t=TITLE[f.g]||f.g;
    if(!cards[t]){sc.append(el('<h2>'+t+'</h2>'));cards[t]=el('<div class="card"></div>');sc.append(cards[t]);
      if(t==='SD-Karte'){cards[t].sd=el('<div class="hint" id="sdx"></div>');}}
    cards[t].append(r);
  }
  const sd=cards['SD-Karte'];if(sd){sd.append(sd.sd);const b=el('<div class="btns"><button class="btn wide">Karte prüfen</button></div>');sd.append(b);
    b.firstChild.onclick=async()=>{try{await api('/api/do?a=sdcheck')}catch(e){};setTimeout(poll,1500)}}
}
async function sendText(f,v){ctl[f.k].v=v;try{show(await api('/api/set?k='+f.k+'&s='+encodeURIComponent(v)))}catch(e){}}
async function send(f,v){const c=ctl[f.k];c.v=v;c.set(v);try{show(await api('/api/set?k='+f.k+'&v='+v))}catch(e){}}

// ---- Zustand anzeigen
const COL={Bereit:'var(--ok)',Druckt:'var(--blue)',Aus:'var(--dim)'};
function show(s){S=s;
  if(!built){build(s.f);built=true}
  const F={};for(const f of s.f){F[f.k]=f;const c=ctl[f.k];if(!c)continue;
    if(c.v!==f.v||c.oj!==JSON.stringify(f.o)){c.v=f.v;c.set(f.v);if(f.o&&c.opts){c.oj=JSON.stringify(f.o);c.opts(f.o)}}
    if(c.row){c.row.classList.toggle('off',!!f.x);if(c.hint&&f.h&&c.hint.textContent!==f.h)c.hint.textContent=f.h}}
  // Look (wie an der Kamera)
  const pf=F.preset;if(pf){$('#lname').textContent=pf.o[pf.v];
    $('#ldots').innerHTML=pf.o.map((_,i)=>'<i class="'+(i==pf.v?'on':'')+'"></i>').join('');
    const seg=$('#lookseg');if(seg.childNodes.length!==pf.o.length)seg.innerHTML=pf.o.map((_,i)=>'<button data-i="'+i+'"></button>').join('');
    seg.querySelectorAll('button').forEach((b,i)=>{b.textContent=pf.o[i];b.classList.toggle('on',i==pf.v);b.onclick=()=>send(pf,i)})}
  if(F.dither)$('#ldith').textContent=F.dither.o[F.dither.v];
  if(F.exposure)$('#evv').textContent=txt(F.exposure,F.exposure.v);
  if(F.zoom)$$('#zseg button').forEach(b=>b.classList.toggle('on',+b.dataset.z===F.zoom.v));
  const p=s.p;let t=p.st;if(p.name)t=p.name+' · '+p.st;
  if(p.st==='Druckt'&&p.pr>=0)t+=' '+p.pr+'%';if(p.q>0)t+=' · '+p.q+' wartet';if(p.bat>=0)t+=' · Akku '+p.bat+'%';else if(p.low)t+=' · Akku schwach!';
  $('#stx').textContent=t;$('#dot').style.background=COL[p.st]||'var(--acc)';$('#msg').textContent=p.msg||'';
  $('#sdline').textContent=s.sd?'SD-Karte: '+s.sd:'';const sx=$('#sdx');if(sx)sx.textContent='Ordner ThermoCam · '+(s.sd||'?');
}
async function poll(){try{show(await api('/api/state'));fails=0}catch(e){if(++fails>3)$('#stx').textContent='Keine Verbindung zur Kamera'}}
setInterval(poll,1500);poll();
function stepKey(k,d){if(!S)return;const f=S.f.find(x=>x.k===k);if(!f)return;const c=ctl[k];
  let n=c.v+d;if(k==='preset')n=(n+f.o.length)%f.o.length;else n=Math.max(f.min,Math.min(f.max,n));send(f,n)}
$('#lprev').onclick=()=>stepKey('preset',-1);$('#lnext').onclick=()=>stepKey('preset',1);
$$('#zseg button').forEach(b=>b.onclick=()=>{const f=S&&S.f.find(x=>x.k==='zoom');if(f)send(f,+b.dataset.z)});
$('#evm').onclick=()=>stepKey('exposure',-1);$('#evp').onclick=()=>stepKey('exposure',1);
$('#lreset').onclick=async()=>{const n=$('#lname').textContent||'Look';
  if(!confirm('Bildeinstellungen von „'+n+'“ auf Werkswerte zurücksetzen? Ein selbst vergebener Name bleibt.'))return;
  try{await api('/api/do?a=resetlook')}catch(e){};poll()};
$$('[data-a]').forEach(b=>b.onclick=async()=>{
  if(b.dataset.q&&!confirm(b.dataset.q))return;
  b.disabled=true;setTimeout(()=>b.disabled=false,700);
  try{await api('/api/do?a='+b.dataset.a)}catch(e){}
  if(b.dataset.a==='wifioff'||b.dataset.a==='off'){$('#off').style.display='flex';return}
  poll()});

// ---- Drucker suchen
let scanT=0;
async function listPrinters(){
  const r=await api('/api/printers');const L=$('#plist');L.innerHTML='';
  r.list.forEach((p,i)=>{const b=el('<button class="btn pr"><span></span><small>'+p.rssi+' dBm</small></button>');b.firstChild.textContent=(p.likely?'✓ ':'')+p.name;
    b.onclick=async()=>{await api('/api/choose?i='+i);L.innerHTML='<div class="hint">Verbinde mit '+p.name+' …</div>'};L.append(b)});
  if(r.running){$('#scan').disabled=true;$('#scan').textContent='Suche läuft …';scanT=setTimeout(listPrinters,700)}
  else{$('#scan').disabled=false;$('#scan').textContent='Drucker suchen';if(!r.list.length)L.innerHTML='<div class="hint">Nichts gefunden.</div>'}}
$('#scan').onclick=async()=>{clearTimeout(scanT);await api('/api/do?a=scan');setTimeout(listPrinters,300)};

// ---- Bild vom Handy drucken
const W=384,MAXH=1600;let img=null,rot=1,gray=null,gh=0;
$('#rot').querySelectorAll('button').forEach(b=>b.onclick=()=>{rot=+b.dataset.v;
  $('#rot').querySelectorAll('button').forEach(x=>x.classList.toggle('on',x===b));render()});
$('#file').onchange=e=>{const f=e.target.files[0];if(!f)return;const im=new Image();
  im.onload=()=>{img=im;render()};im.src=URL.createObjectURL(f)};
function render(){
  if(!img)return;const turn=rot&&img.width>img.height;
  const sw=turn?img.height:img.width,sh=turn?img.width:img.height;
  gh=Math.min(MAXH,Math.max(8,Math.round(W*sh/sw)));
  const cv=$('#pv');cv.width=W;cv.height=gh;const g=cv.getContext('2d');
  g.fillStyle='#fff';g.fillRect(0,0,W,gh);g.save();
  const s=W/sw;g.translate(W/2,gh/2);if(turn)g.rotate(Math.PI/2);
  g.drawImage(img,-img.width*s/2,-img.height*s/2,img.width*s,img.height*s);g.restore();
  const d=g.getImageData(0,0,W,gh),p=d.data;gray=new Uint8Array(4+W*gh);
  gray[0]=W&255;gray[1]=W>>8;gray[2]=gh&255;gray[3]=gh>>8;
  for(let i=0,j=4;i<p.length;i+=4,j++){const v=(p[i]*77+p[i+1]*150+p[i+2]*29)>>8;gray[j]=v;p[i]=p[i+1]=p[i+2]=v}
  g.putImageData(d,0,0);cv.style.display='block';$('#up').disabled=false;$('#upmsg').textContent=''}
$('#up').onclick=async()=>{if(!gray)return;const b=$('#up');b.disabled=true;b.textContent='Sende …';let m;
  try{const fd=new FormData();fd.append('img',new Blob([gray],{type:'application/octet-stream'}),'bild.raw');
    const r=await fetch('/api/print',{method:'POST',body:fd,cache:'no-store'});
    const j=await r.json().catch(()=>({ok:0,err:'Antwort '+r.status}));m=j.ok?'Gesendet ✓':(j.err||'Fehler')}
  catch(e){m='Fehler: '+(e&&e.message||e)}
  b.textContent=m;$('#upmsg').textContent=m.startsWith('Gesendet')?'':m;
  setTimeout(()=>{b.textContent='Drucken';b.disabled=false},2500);poll()};
$('#pick').onclick=()=>{setTimeout(()=>{if(!img)$('#upmsg').textContent='Öffnet sich keine Fotoauswahl? Dann läuft die Seite in einem Mini-Fenster – den zweiten QR-Code auf der Kamera scannen oder 192.168.4.1 in Safari/Chrome eingeben.'},4000)};

showTab(['cam','look','druck','set'].includes(load('tab'))?load('tab'):'cam');
</script></body></html>)HTML";

// Für "Zum Home-Bildschirm" / App-Installation: Vollbild ohne Browserleiste
static const char kManifest[] = R"JSON({"name":"ThermoCam","short_name":"ThermoCam","start_url":"/","scope":"/",
"display":"fullscreen","display_override":["fullscreen","standalone"],"orientation":"portrait",
"background_color":"#121214","theme_color":"#121214",
"icons":[{"src":"/icon.png","sizes":"192x192","type":"image/png","purpose":"any maskable"}]})JSON";
