// Einstellungsseite fürs Handy (eine Datei, ohne externe Abhängigkeiten).
// Die Einstellungen selbst beschreibt der Server in /api/state, die Seite baut daraus
// die Bedienelemente – neue Einstellungen brauchen also nur einen Eintrag in web.cpp.
#pragma once

static const char kPage[] = R"HTML(<!doctype html>
<html lang="de"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="color-scheme" content="dark">
<title>ThermoCam</title>
<style>
:root{--bg:#121214;--card:#1e1f23;--line:#2c2d33;--text:#ececec;--dim:#8c8e96;--acc:#ffb000;
--paper:#eeeae0;--ok:#3cc85a;--err:#f0463c;--blue:#4696ff}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html{background:var(--bg)}
body{margin:0 auto;max-width:520px;color:var(--text);font:16px/1.35 -apple-system,system-ui,"Segoe UI",Roboto,sans-serif;
padding:14px 14px calc(40px + env(safe-area-inset-bottom))}
header{display:flex;align-items:center;justify-content:space-between;margin:2px 2px 12px}
h1{font-size:21px;margin:0;letter-spacing:.01em}
h1 b{color:var(--acc)}
h2{font-size:12px;font-weight:600;text-transform:uppercase;letter-spacing:.09em;color:var(--dim);margin:24px 6px 8px}
.card{background:var(--card);border-radius:14px;padding:2px 14px}
.row{padding:12px 0;border-bottom:1px solid var(--line)}
.row:last-child{border-bottom:0}
.lab{display:flex;justify-content:space-between;align-items:baseline;margin-bottom:8px}
.val{color:var(--acc);font-variant-numeric:tabular-nums;font-weight:600}
input[type=text]{width:100%;background:#2a2b30;border:1px solid var(--line);border-radius:10px;color:var(--text);
font:inherit;padding:10px 12px;outline:none}
input[type=text]:focus{border-color:var(--acc)}
input[type=range]{width:100%;accent-color:var(--acc);height:30px;margin:0}
.seg{display:flex;flex-wrap:wrap;background:#2a2b30;border-radius:10px;padding:3px;gap:3px}
.seg button{flex:1 1 auto;min-width:60px;border:0;background:transparent;color:var(--text);padding:9px 6px;
border-radius:8px;font:inherit;font-size:14px}
.seg button.on{background:var(--acc);color:#141414;font-weight:600}
.tog{display:flex;justify-content:space-between;align-items:center}
.sw{width:52px;height:31px;border-radius:16px;background:#3a3b41;position:relative;border:0;flex:none}
.sw::after{content:"";position:absolute;top:3px;left:3px;width:25px;height:25px;border-radius:50%;background:#fff;transition:left .15s}
.sw.on{background:var(--acc)}.sw.on::after{left:24px}
.btns{display:grid;grid-template-columns:1fr 1fr;gap:8px;padding:12px 0}
.btn{border:0;border-radius:12px;padding:13px 8px;background:#2f3036;color:var(--text);font:inherit;font-size:15px}
.btn:active{filter:brightness(1.3)}
.btn.main{grid-column:1/-1;background:var(--acc);color:#141414;font-weight:700;font-size:18px;padding:16px}
.btn.wide{grid-column:1/-1}
.btn.warn{color:var(--err)}
.btn:disabled{opacity:.45}
#st{display:flex;align-items:center;gap:10px;padding:14px 0 4px}
#dot{width:11px;height:11px;border-radius:50%;background:var(--acc);flex:none}
#stx{flex:1}
#msg{color:var(--dim);font-size:14px;min-height:20px;padding:2px 0 0 21px}
#pv{display:none;width:100%;border-radius:6px;background:var(--paper);margin-top:10px;image-rendering:pixelated}
.hint{color:var(--dim);font-size:13px;padding:2px 0 10px}
.pr{display:flex;justify-content:space-between;align-items:center;width:100%;text-align:left;margin-top:8px}
.pr small{color:var(--dim)}
#off{position:fixed;inset:0;background:rgba(10,10,12,.92);display:none;align-items:center;justify-content:center;
text-align:center;padding:30px;font-size:17px}
input[type=file]{display:none}
#gal{display:grid;grid-template-columns:repeat(3,1fr);gap:6px;padding-top:12px}
#gal:empty{display:none}
#gal img{width:100%;aspect-ratio:1;object-fit:cover;border-radius:8px;background:#2a2b30;display:block}
#view{position:fixed;inset:0;background:var(--bg);display:none;flex-direction:column;align-items:center;
justify-content:center;padding:16px 14px calc(16px + env(safe-area-inset-bottom));gap:10px;z-index:5;overflow-y:auto}
#view img{max-width:100%;max-height:calc(100vh - 290px);min-height:0;object-fit:contain;border-radius:6px;background:#2a2b30}
#view .btns{width:100%;max-width:520px}
#view a.btn{text-align:center;text-decoration:none}
#vt{color:var(--dim);font-size:14px}
</style></head><body>
<header><h1>Thermo<b>Cam</b></h1></header>

<div class="card">
  <div id="st"><div id="dot"></div><div id="stx">Verbinde …</div></div>
  <div id="msg"></div>
  <div class="btns">
    <button class="btn main" data-a="shoot">Foto auslösen</button>
    <button class="btn" data-a="again">Nochmal drucken</button>
    <button class="btn" data-a="test">Testdruck</button>
    <button class="btn wide" data-a="feed">Papier vorschieben</button>
  </div>
</div>

<div id="set"></div>

<h2>Fotos auf der SD-Karte</h2>
<div class="card">
  <div id="gal"></div>
  <div class="hint" id="gmsg" style="padding-top:12px">Fotos der Kamera ansehen und aufs Handy speichern.</div>
  <div class="btns" style="padding-top:0"><button class="btn wide" id="gload">Fotos anzeigen</button></div>
</div>

<h2>Bild vom Handy drucken</h2>
<div class="card">
  <div class="row">
    <div class="lab"><span>Querformat-Bilder drehen</span></div>
    <div class="seg" id="rot"><button class="on" data-v="1">Ja (größer)</button><button data-v="0">Nein</button></div>
    <canvas id="pv"></canvas>
  </div>
  <div class="btns">
    <label class="btn" for="file" id="pick" style="text-align:center">Foto wählen</label>
    <input type="file" id="file" accept="image/*">
    <button class="btn" id="up" disabled>Drucken</button>
  </div>
  <div class="hint" id="upmsg" style="color:var(--acc)"></div>
  <div class="hint">Gerastert wird auf der Kamera – mit dem aktiven Look.</div>
</div>

<h2>Drucker</h2>
<div class="card">
  <div id="plist"></div>
  <div class="btns">
    <button class="btn" id="scan">Drucker suchen</button>
    <button class="btn" data-a="forget">Vergessen</button>
  </div>
</div>

<h2>Gerät</h2>
<div class="card"><div class="btns">
  <button class="btn" data-a="wifioff">WLAN beenden</button>
  <button class="btn warn" data-a="off" data-q="Kamera ausschalten?">Ausschalten</button>
</div></div>

<div id="view"><div id="vt"></div><img id="vimg" alt="">
  <div class="btns">
    <a class="btn main" id="vsave" download>Foto speichern</a>
    <a class="btn" id="vprint" download>Druckbild speichern</a>
    <button class="btn" id="vclose">Schließen</button>
  </div>
  <div class="hint" style="text-align:center">iPhone: Bild lange drücken → „Zu Fotos hinzufügen“.<br>„Speichern“ legt die Datei unter Downloads/Dateien ab.</div>
</div>

<div id="off"><div>Verbindung beendet.<br><br><span style="color:var(--dim)">Zum erneuten Verbinden auf der Kamera<br>Menü → „Handy“.</span></div></div>

<script>
const $=s=>document.querySelector(s);
const ctl={};let built=false,fails=0;
async function api(p,o){const r=await fetch(p,Object.assign({cache:'no-store'},o||{}));return r.json()}
function txt(f,v){if(f.o)return f.o[v];let s=f.d?(v/f.d).toFixed(1):''+v;if(f.min<0&&v>0)s='+'+s;return s+(f.u||'')}
function el(h){const d=document.createElement('div');d.innerHTML=h.trim();return d.firstChild}
function build(fields){
  const root=$('#set');let card=null,grp='',sdCard=null,lookCard=null;
  for(const f of fields){
    if(f.g!==grp){grp=f.g;root.append(el('<h2>'+grp+'</h2>'));card=el('<div class="card"></div>');root.append(card);
      if(grp==='Looks')card.append(el('<div class="hint" style="padding-top:12px">Drei Looks für den schnellen Wechsel an der Kamera mit den Pfeiltasten&nbsp;‹&nbsp;›. Alle Regler in diesem Block gehören zum gewählten Look.</div>'));
      if(grp==='Looks')lookCard=card;
      if(grp==='SD-Karte')sdCard=card}
    const r=el('<div class="row"></div>');card.append(r);let c;
    if(f.t){
      r.append(el('<div class="lab"><span>'+f.l+'</span></div>'));
      const i=el('<input type="text" maxlength="15" autocomplete="off">');r.append(i);
      const go=()=>{if(i.value.trim()&&i.value!==c.v)sendText(f,i.value.trim())};
      i.onchange=go;i.onkeydown=e=>{if(e.key==='Enter')i.blur()};
      c={set(v){if(document.activeElement!==i)i.value=v}};
    }else if(f.b){
      r.append(el('<div class="tog"><span>'+f.l+'</span><button class="sw"></button></div>'));
      const b=r.querySelector('.sw');b.onclick=()=>send(f,c.v?0:1);
      c={set(v){b.classList.toggle('on',!!v)}};
    }else if(f.o){
      r.append(el('<div class="lab"><span>'+f.l+'</span></div>'));const s=el('<div class="seg"></div>');r.append(s);
      const bs=f.o.map((n,i)=>{const b=document.createElement('button');b.textContent=n;b.onclick=()=>send(f,i);s.append(b);return b});
      c={set(v){bs.forEach((b,i)=>b.classList.toggle('on',i==v))},opts(o){bs.forEach((b,i)=>b.textContent=o[i])},oj:JSON.stringify(f.o)};
    }else{
      r.append(el('<div class="lab"><span>'+f.l+'</span><span class="val"></span></div>'));
      const i=el('<input type="range" min="'+f.min+'" max="'+f.max+'" step="'+(f.s||1)+'">');r.append(i);
      const vl=r.querySelector('.val');let t=0,touched=0;
      i.oninput=()=>{touched=Date.now();vl.textContent=txt(f,+i.value);clearTimeout(t);t=setTimeout(()=>send(f,+i.value),120)};
      c={set(v){if(Date.now()-touched>1500)i.value=v;vl.textContent=txt(f,+i.value)}};
    }
    c.f=f;ctl[f.k]=c;
  }
  if(lookCard){const bb=el('<div class="btns"><button class="btn">Look zurücksetzen</button></div>');lookCard.append(bb);
    bb.firstChild.onclick=async()=>{const n=ctl.name&&ctl.name.v||'Look';
      if(!confirm('Bildeinstellungen von „'+n+'“ auf Werkswerte zurücksetzen? Der Name bleibt.'))return;
      try{await api('/api/do?a=resetlook')}catch(e){};poll()}}
  if(sdCard){sdCard.append(el('<div class="hint" style="padding-top:12px">Jedes Foto landet im Ordner <b>ThermoCam</b>: farbig als JPG, mit „Foto+Druck“ zusätzlich das gedruckte Schwarzweißbild als BMP. <span id="sdx"></span></div>'));
    const bb=el('<div class="btns"><button class="btn">Karte prüfen</button></div>');sdCard.append(bb);
    bb.firstChild.onclick=async()=>{try{await api('/api/do?a=sdcheck')}catch(e){};setTimeout(poll,1500)}}
}
async function sendText(f,v){ctl[f.k].v=v;
  try{show(await api('/api/set?k='+f.k+'&s='+encodeURIComponent(v)))}catch(e){}}
async function send(f,v){const c=ctl[f.k];c.v=v;c.set(v);
  try{show(await api('/api/set?k='+f.k+'&v='+v))}catch(e){}}
const COL={Bereit:'var(--ok)',Druckt:'var(--blue)'};
function show(s){
  if(!built){build(s.f);built=true}
  for(const f of s.f){const c=ctl[f.k];if(!c)continue;
    if(c.v!==f.v){c.v=f.v;c.set(f.v)}
    if(f.o&&c.opts){const j=JSON.stringify(f.o);if(j!==c.oj){c.oj=j;c.opts(f.o)}}}
  const p=s.p;let t=p.st;if(p.name)t+=' · '+p.name+(p.fam?' ('+p.fam+')':'');
  if(p.st==='Druckt'&&p.pr>=0)t+=' · '+p.pr+'%';if(p.q>0)t+=' · '+p.q+' in Warteschlange';if(p.bat>=0)t+=' · Akku '+p.bat+'%';else if(p.low)t+=' · Akku schwach!';
  const sx=$('#sdx');if(sx)sx.textContent='Status: '+(s.sd||'?')+'.';
  $('#stx').textContent=t;$('#dot').style.background=COL[p.st]||'var(--acc)';$('#msg').textContent=p.msg||'';
}
async function poll(){try{show(await api('/api/state'));fails=0}catch(e){if(++fails>3)$('#stx').textContent='Keine Verbindung zur Kamera'}}
setInterval(poll,1500);poll();
document.querySelectorAll('[data-a]').forEach(b=>b.onclick=async()=>{
  if(b.dataset.q&&!confirm(b.dataset.q))return;
  b.disabled=true;setTimeout(()=>b.disabled=false,700);
  try{await api('/api/do?a='+b.dataset.a)}catch(e){}
  if(b.dataset.a==='wifioff'||b.dataset.a==='off'){$('#off').style.display='flex';return}
  poll();
});
// ---- Drucker suchen
let scanT=0;
async function listPrinters(){
  const r=await api('/api/printers');const L=$('#plist');L.innerHTML='';
  r.list.forEach((p,i)=>{const b=el('<button class="btn pr"><span>'+(p.likely?'✓ ':'')+p.name+'</span><small>'+p.rssi+' dBm</small></button>');
    b.onclick=async()=>{await api('/api/choose?i='+i);L.innerHTML='<div class="hint" style="padding-top:12px">Verbinde mit '+p.name+' …</div>'};L.append(b)});
  if(r.running){$('#scan').disabled=true;$('#scan').textContent='Suche läuft …';scanT=setTimeout(listPrinters,700)}
  else{$('#scan').disabled=false;$('#scan').textContent='Drucker suchen';if(!r.list.length)L.innerHTML='<div class="hint" style="padding-top:12px">Nichts gefunden.</div>'}
}
$('#scan').onclick=async()=>{clearTimeout(scanT);await api('/api/do?a=scan');setTimeout(listPrinters,300)};
// ---- Bild vom Handy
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
  g.putImageData(d,0,0);cv.style.display='block';$('#up').disabled=false;$('#upmsg').textContent='';
}
$('#up').onclick=async()=>{if(!gray)return;const b=$('#up');b.disabled=true;b.textContent='Sende …';
  let m;
  try{const fd=new FormData();fd.append('img',new Blob([gray],{type:'application/octet-stream'}),'bild.raw');
    const r=await fetch('/api/print',{method:'POST',body:fd,cache:'no-store'});
    const j=await r.json().catch(()=>({ok:0,err:'Antwort '+r.status}));
    m=j.ok?'Gesendet ✓':(j.err||'Fehler')}
  catch(e){m='Fehler: '+(e&&e.message||e)}
  b.textContent=m;$('#upmsg').textContent=m.startsWith('Gesendet')?'':m;
  setTimeout(()=>{b.textContent='Drucken';b.disabled=false},2500);poll()};
$('#pick').onclick=()=>{setTimeout(()=>{if(!img)$('#upmsg').textContent='Öffnet sich keine Fotoauswahl? Dann läuft die Seite in einem Mini-Fenster – den QR-Code auf der Kamera mit der Kamera-App scannen oder 192.168.4.1 in Safari/Chrome eingeben.'},4000)};
// ---- Fotos von der SD-Karte
let photos=[],shown=0;const PAGE=18;let loadQ=[],loading=false;
function nextThumb(){if(loading||!loadQ.length)return;loading=true;const im=loadQ.shift();
  const done=()=>{loading=false;nextThumb()};im.onload=done;im.onerror=done;im.src=im.dataset.src}
function more(){
  const g=$('#gal');const end=Math.min(photos.length,shown+PAGE);
  for(;shown<end;shown++){const v=photos[shown],n=Math.abs(v);
    const im=document.createElement('img');im.alt='IMG_'+n;im.dataset.src='/photo?n='+n;
    im.onclick=()=>openView(n,v<0);g.append(im);loadQ.push(im)}
  nextThumb();
  const b=$('#gload');if(shown<photos.length){b.textContent='Weitere Fotos ('+(photos.length-shown)+')';b.style.display=''}else b.style.display='none';
}
$('#gload').onclick=async()=>{const b=$('#gload');
  if(shown&&shown<photos.length){more();return}
  b.disabled=true;b.textContent='Lade Liste …';
  try{const r=await api('/api/photos');
    if(!r.ok){$('#gmsg').textContent='SD-Karte: '+(r.sd||'nicht bereit');b.textContent='Nochmal versuchen';b.disabled=false;return}
    photos=r.n;shown=0;loadQ=[];$('#gal').innerHTML='';
    $('#gmsg').textContent=photos.length?photos.length+' Fotos, neueste zuerst. Antippen zum Speichern.':'Noch keine Fotos auf der Karte.';
    if(photos.length)more();else b.style.display='none'}
  catch(e){$('#gmsg').textContent='Liste konnte nicht geladen werden.';b.textContent='Nochmal versuchen'}
  b.disabled=false};
function openView(n,hasPrint){const id=String(n).padStart(4,'0');
  $('#vt').textContent='IMG_'+id+'.jpg';$('#vimg').src='/photo?n='+n;
  $('#vsave').href='/photo?n='+n+'&dl=1';$('#vsave').setAttribute('download','IMG_'+id+'.jpg');
  const p=$('#vprint');p.style.display=hasPrint?'':'none';p.href='/photo?n='+n+'&p=1&dl=1';p.setAttribute('download','IMG_'+id+'_druck.bmp');
  $('#view').style.display='flex'}
$('#vclose').onclick=()=>{$('#view').style.display='none';$('#vimg').removeAttribute('src')};
</script></body></html>)HTML";
