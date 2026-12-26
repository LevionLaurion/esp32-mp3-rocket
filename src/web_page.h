// speakerrocket - Weboberflaeche, als eine Seite im Flash
//
// Eine einzige HTML-Seite ohne externe Abhaengigkeiten; sie spricht die
// JSON-API in main.cpp an (/api/status, /api/cmd, /api/settings,
// /api/stats). Das Logbuch (/api/log) ist unten verlinkt. Zum Pruefen am Rechner den Text zwischen den Klammern
// von R"html( ... )html" in eine Datei speichern.

#pragma once
#include <pgmspace.h>

static const char WEB_PAGE[] PROGMEM = R"html(<!doctype html>
<html lang="de"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>speakerrocket</title>
<style>
:root{--bg:#111318;--card:#1b1f27;--txt:#e8eaf0;--mut:#8b93a5;--acc:#ffc233;--acc2:#4fb0ff;--ok:#5ad38a;--warn:#ff8a4c;--line:#2a3040}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--txt);font:16px/1.45 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif}
header{display:flex;align-items:baseline;justify-content:space-between;padding:14px 18px;border-bottom:1px solid var(--line)}
h1{margin:0;font-size:20px;letter-spacing:.02em}
h1 small{color:var(--mut);font-weight:400;font-size:13px;margin-left:8px}
#netz{color:var(--mut);font-size:13px}
main{max-width:560px;margin:0 auto;padding:12px 12px 40px}
section{background:var(--card);border-radius:12px;padding:14px 16px;margin:12px 0}
h2{margin:0 0 10px;font-size:13px;font-weight:600;color:var(--mut);text-transform:uppercase;letter-spacing:.08em}
.zeile{display:flex;justify-content:space-between;align-items:center;gap:10px;margin:6px 0}
.gross{font-size:28px;font-weight:600}
.mut{color:var(--mut)}
.balken{height:8px;background:#2a3040;border-radius:4px;overflow:hidden;margin:8px 0 4px}
.balken div{height:100%;background:var(--acc);width:0;transition:width .4s}
button{background:#262c38;color:var(--txt);border:1px solid var(--line);border-radius:10px;padding:10px 14px;font-size:16px;cursor:pointer;min-width:48px}
button:active{background:#333b4a}
button.akt{background:var(--acc);color:#221a00;border-color:var(--acc)}
button.haupt{flex:1}
.tasten{display:flex;gap:8px;margin-top:10px;align-items:center}
.folgen{display:flex;flex-wrap:wrap;gap:6px;margin:8px 0}
#fAlben{display:flex;flex-wrap:wrap;gap:6px 14px;justify-content:flex-end}
#fAlben label{display:inline-flex;align-items:center;gap:5px;margin:0;white-space:nowrap}
#fAlben input{width:auto}
.folgen button{min-width:42px;padding:8px 0}
select,input{background:#0f1218;color:var(--txt);border:1px solid var(--line);border-radius:8px;padding:8px 10px;font-size:16px;width:100%}
select{width:auto;min-width:120px}
label{display:block;margin:10px 0 4px;font-size:14px;color:var(--mut)}
.zwei{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.drei{display:grid;grid-template-columns:2fr 1fr 1fr;gap:10px}
.hinweis{color:var(--warn);font-size:14px;margin-top:8px;min-height:1.2em}
.wetter{display:flex;align-items:center;gap:16px}
.wetter .temp{font-size:34px;font-weight:600}
.wetter .txt{color:var(--mut);font-size:14px}
.tag{display:grid;grid-template-columns:52px 1fr 48px;gap:8px;align-items:center;font-size:14px;margin:3px 0}
.tag .b{height:10px;background:#2a3040;border-radius:5px;overflow:hidden}
.tag .b div{height:100%;background:var(--acc2)}
.tag .n{text-align:right;color:var(--mut)}
.msg{font-size:14px;color:var(--ok);margin-left:10px}
table{width:100%;border-collapse:collapse;font-size:14px}
td{padding:4px 0;border-bottom:1px solid var(--line)}
td:last-child{text-align:right;color:var(--mut)}
</style></head><body>
<header><h1>speakerrocket<small>Musikbox</small></h1><span id="netz">…</span></header>
<main>

<section>
<h2>Jetzt</h2>
<div class="zeile"><span class="gross" id="zustand">…</span><span class="mut" id="uhr"></span></div>
<div class="zeile"><span>Album <select id="album"></select></span><span class="mut" id="folgeNr"></span></div>
<div class="folgen" id="folgen"></div>
<div class="mut" id="titel" style="font-size:14px;word-break:break-all"></div>
<div class="balken"><div id="fort"></div></div>
<div class="zeile mut" style="font-size:14px"><span id="rest"></span><span>Lautst&auml;rke <b id="vol"></b>/12<span id="volSp"></span></span></div>
<div class="tasten">
<button class="haupt" data-do="toggle" id="btToggle">&#9654;</button>
<button class="haupt" data-do="next">&#9654;&#9654;</button>
<button data-do="voldown">&minus;</button>
<button data-do="volup">+</button>
<button data-do="volsperre" id="btVolSperre" title="Lautst&auml;rke an der Box sperren">&#128274;</button>
</div>
<div class="hinweis" id="sperre"></div>
</section>

<section>
<h2>Wetter</h2>
<div class="wetter"><span class="temp" id="wTemp">–</span><div><div id="wText">noch keine Daten</div><div class="txt" id="wInfo"></div></div></div>
</section>

<section>
<h2>Karten</h2>
<div class="zeile"><span>Zuletzt aufgelegt</span><b id="kUid">&ndash;</b></div>
<div class="tasten">
<button class="haupt" data-karte="spiel">Spielkarte</button>
<button class="haupt" data-karte="wetter">Wetterkarte</button>
<button class="haupt" data-karte="rennen">Rennkarte</button>
<button class="haupt" data-karte="burg">Burgkarte</button>
<button class="haupt" data-karte="steine">Steinekarte</button>
<button class="haupt" data-karte="lava">Lavalampe</button>
<button class="haupt" data-karte="feuer">Lagerfeuer</button>
<button class="haupt" data-karte="musik">Musik</button>
</div>
<div class="zeile"><span style="white-space:nowrap">Als Figur für</span><span id="fAlben"></span></div>
<div class="tasten"><button class="haupt" id="fSetzen">Figur speichern</button></div>
<div class="hinweis" id="kMsg"></div>
<table id="karten"></table>
<table id="figuren"></table>
<div class="mut" style="font-size:14px;margin-top:8px">Karte auflegen, dann hier festlegen, was sie tut. Jede andere Karte startet die Musik, abnehmen pausiert. Eine Figur (etwa je Künstler) spielt nur ihre Alben: aufgelegt das zuletzt gehörte weiter, Wischen blättert durch ihre Alben. Keine Alben angehakt = wieder normale Musikkarte.</div>
</section>

<section>
<h2>Regeln</h2>
<form id="frm">
<div class="zwei">
<div><label>H&ouml;rdauer je Tag (Minuten, 0&nbsp;=&nbsp;ohne Limit)</label><input name="maxMin" type="number" min="0" max="1440" required></div>
<div><label>Lautst&auml;rke h&ouml;chstens (1&ndash;12)</label><input name="volMax" type="number" min="1" max="12" required></div>
</div>
<div class="zwei">
<div><label>Ruhezeit von</label><input name="ruheVon" type="time" required></div>
<div><label>bis (gleich&nbsp;=&nbsp;keine Ruhezeit)</label><input name="ruheBis" type="time" required></div>
</div>
<label>Wetteranzeige nach Sekunden ohne Wiedergabe (0&nbsp;=&nbsp;nie)</label>
<input name="idleSek" type="number" min="0" max="3600" required>
<div class="drei">
<div><label>Ort (Anzeigename)</label><input name="ort" maxlength="23"></div>
<div><label>Breite</label><input name="lat" type="number" step="any" min="-90" max="90" required></div>
<div><label>L&auml;nge</label><input name="lon" type="number" step="any" min="-180" max="180" required></div>
</div>
<div style="margin-top:14px"><button type="submit">Speichern</button><span class="msg" id="frmMsg"></span></div>
</form>
</section>

<section>
<h2>Statistik</h2>
<div class="zeile"><span>Heute geh&ouml;rt</span><b id="heute">–</b></div>
<div id="tage" style="margin:10px 0"></div>
<table id="alben"></table>
<div class="zeile mut" style="font-size:14px;margin-top:10px"><span>Meistgeh&ouml;rte Folge</span><span id="top">–</span></div>
<div style="margin-top:12px"><button id="reset">Statistik l&ouml;schen</button></div>
</section>

<div class="mut" style="text-align:center;font-size:13px"><a href="/api/log" style="color:var(--mut)">Logbuch</a></div>
</main>
<script>
const $=id=>document.getElementById(id);
const WMO={0:"klar",1:"überwiegend klar",2:"teils bewölkt",3:"bedeckt",45:"Nebel",48:"Reifnebel",51:"leichter Niesel",53:"Niesel",55:"starker Niesel",56:"gefrierender Niesel",57:"gefrierender Niesel",61:"leichter Regen",63:"Regen",65:"starker Regen",66:"gefrierender Regen",67:"gefrierender Regen",71:"leichter Schneefall",73:"Schneefall",75:"starker Schneefall",77:"Schneegriesel",80:"leichte Schauer",81:"Schauer",82:"starke Schauer",85:"Schneeschauer",86:"starke Schneeschauer",95:"Gewitter",96:"Gewitter mit Hagel",99:"Gewitter mit Hagel"};
const ZUST={bereit:"Bereit",laeuft:"Läuft",pause:"Pause"};
const KART={spiel:"Spielkarte",wetter:"Wetterkarte",rennen:"Rennkarte",burg:"Burgkarte",steine:"Steinekarte",lava:"Lavalampe",feuer:"Lagerfeuer",musik:"Musik"};
const SPERRE=["","Genug für heute – die Box pausiert bis morgen.","Ruhezeit – die Box pausiert."];
const WT=["So","Mo","Di","Mi","Do","Fr","Sa"];
let st=null,albumsGez="",folgenGez="",figurGez="";
const mmss=s=>Math.floor(s/60)+":"+String(s%60).padStart(2,"0");
const hm=m=>String(Math.floor(m/60)).padStart(2,"0")+":"+String(m%60).padStart(2,"0");
const min2txt=m=>m>=60?Math.floor(m/60)+" h "+(m%60)+" min":m+" min";

async function api(pfad,body){
  const o=body?{method:"POST",body:new URLSearchParams(body)}:{};
  const r=await fetch(pfad,o);
  const j=await r.json().catch(()=>({}));
  if(!r.ok)throw new Error(j.fehler||("HTTP "+r.status));
  return j;
}

function zeige(s){
  st=s;
  $("netz").textContent=s.wlan.verbunden?("WLAN "+s.wlan.rssi+" dBm · "+s.wlan.ip):"kein WLAN";
  $("uhr").textContent=s.zeit?s.zeit+(s.idle?" · Wetteranzeige":""):"keine Uhrzeit";
  $("zustand").textContent=s.trackCount?ZUST[s.zustand]+(s.schlaf?" · Einschlafen":""):"SD-Fehler";
  $("kUid").textContent=s.nfc&&s.nfc.uid?s.nfc.uid:"–";
  $("karten").innerHTML=(s.karten||[]).map(k=>`<tr><td>${k.uid}</td><td>${KART[k.art]||k.art}</td></tr>`).join("")||'<tr><td class="mut">noch keine Steuerkarten</td><td></td></tr>';
  $("figuren").innerHTML=(s.figuren||[]).map(f=>`<tr><td>${f.uid}</td><td>Figur: ${f.alben.join(", ")}</td></tr>`).join("");
  const gk=s.albums.join("|")+"#"+(s.nfc&&s.nfc.uid||"");
  if(gk!==figurGez){figurGez=gk;
    const u=s.nfc&&s.nfc.uid, f=(s.figuren||[]).find(x=>x.uid===u), hat=f?f.alben:[];
    $("fAlben").innerHTML=s.albums.map(a=>`<label><input type="checkbox" value="${a}"${hat.includes(a)?" checked":""}> ${a}</label>`).join("");}
  $("btToggle").innerHTML=s.zustand==="laeuft"?"&#10074;&#10074;":"&#9654;";
  const ak=s.albums.join("|");
  if(ak!==albumsGez){albumsGez=ak;$("album").innerHTML=s.albums.map((a,i)=>`<option value="${i}">${a}</option>`).join("")||"<option>–</option>";}
  $("album").value=s.album;
  $("folgeNr").textContent=s.trackCount?`Folge ${s.track+1} von ${s.trackCount}`:"keine Folgen";
  const fk=s.trackCount+"/"+s.track;
  if(fk!==folgenGez){folgenGez=fk;$("folgen").innerHTML=Array.from({length:s.trackCount},(_,i)=>`<button data-track="${i}" class="${i===s.track?"akt":""}">${i+1}</button>`).join("");}
  $("titel").textContent=s.trackName||"";
  $("fort").style.width=(s.len?100-100*s.rest/s.len:0)+"%";
  $("rest").textContent=s.trackCount?"noch "+mmss(s.rest):"";
  $("vol").textContent=s.vol;
  $("btVolSperre").classList.toggle("akt",!!s.volSperre);
  $("volSp").textContent=s.volSperre?" · an der Box gesperrt":"";
  $("sperre").textContent=SPERRE[s.sperre]||"";
  const w=s.wetter;
  if(w.gueltig){
    $("wTemp").textContent=Math.round(w.temp)+"°";
    $("wText").textContent=(WMO[w.code]||"Code "+w.code)+" · "+Math.round(w.tmin)+"° / "+Math.round(w.tmax)+"°";
    $("wInfo").textContent=(s.ort||"")+" · vor "+w.alterMin+" min"+(w.fehler?" · zuletzt: "+w.fehler:"");
  }else{
    $("wTemp").textContent="–";$("wText").textContent="noch keine Wetterdaten";$("wInfo").textContent=w.fehler||"";
  }
  $("heute").textContent=min2txt(s.heuteMin);
}

async function status(){try{zeige(await api("/api/status"));}catch(e){$("netz").textContent="keine Verbindung";}}

document.querySelectorAll("[data-do]").forEach(b=>b.onclick=async()=>{
  try{zeige(await api("/api/cmd",{do:b.dataset.do}));}catch(e){$("sperre").textContent=e.message;}
});
$("folgen").onclick=async e=>{const b=e.target.closest("[data-track]");if(!b)return;
  try{zeige(await api("/api/cmd",{do:"track",n:b.dataset.track}));}catch(err){$("sperre").textContent=err.message;}};
document.querySelectorAll("[data-karte]").forEach(b=>b.onclick=async()=>{
  $("kMsg").textContent="";
  if(!st||!st.nfc||!st.nfc.uid){$("kMsg").textContent="Erst eine Karte auflegen.";return;}
  try{zeige(await api("/api/cmd",{do:"karte",art:b.dataset.karte}));}catch(e){$("kMsg").textContent=e.message;}
});
$("fSetzen").onclick=async()=>{
  $("kMsg").textContent="";
  if(!st||!st.nfc||!st.nfc.uid){$("kMsg").textContent="Erst eine Karte auflegen.";return;}
  const al=[...$("fAlben").querySelectorAll("input:checked")].map(x=>x.value).join(",");
  try{figurGez="";zeige(await api("/api/cmd",{do:"figur",alben:al}));$("kMsg").textContent=al?"Figur gespeichert.":"Wieder normale Musikkarte.";}catch(e){$("kMsg").textContent=e.message;}
};
$("album").onchange=async()=>{try{zeige(await api("/api/cmd",{do:"album",n:$("album").value}));}catch(e){$("sperre").textContent=e.message;}};

function fuelle(c){
  const f=$("frm").elements;
  f.maxMin.value=c.maxMin;f.volMax.value=c.volMax;f.ruheVon.value=hm(c.ruheVon);f.ruheBis.value=hm(c.ruheBis);
  f.idleSek.value=c.idleSek;f.ort.value=c.ort;f.lat.value=c.lat;f.lon.value=c.lon;
}
async function settings(){try{fuelle(await api("/api/settings"));}catch(e){}}
$("frm").onsubmit=async e=>{
  e.preventDefault();const f=e.target.elements;
  const t2m=t=>{const[h,m]=t.split(":").map(Number);return h*60+m;};
  const body={maxMin:f.maxMin.value,volMax:f.volMax.value,ruheVon:t2m(f.ruheVon.value),ruheBis:t2m(f.ruheBis.value),
    idleSek:f.idleSek.value,ort:f.ort.value,lat:f.lat.value,lon:f.lon.value};
  $("frmMsg").textContent="…";
  try{fuelle(await api("/api/settings",body));$("frmMsg").textContent="gespeichert";}
  catch(err){$("frmMsg").textContent=err.message;$("frmMsg").style.color="var(--warn)";return;}
  $("frmMsg").style.color="";setTimeout(()=>$("frmMsg").textContent="",2500);
};

function zeigeStat(s){
  const mx=Math.max(1,...s.tage.map(t=>t.min));
  $("tage").innerHTML=s.tage.map(t=>{
    const d=t.datum?new Date(t.datum):null;
    const lbl=d?WT[d.getDay()]+" "+d.getDate()+".":"?";
    return `<div class="tag"><span class="mut">${lbl}</span><div class="b"><div style="width:${100*t.min/mx}%"></div></div><span class="n">${t.min} min</span></div>`;
  }).join("")||'<div class="mut">noch nichts gehört</div>';
  $("alben").innerHTML=s.alben.map(a=>`<tr><td>${a.name}</td><td>${min2txt(a.min)}</td></tr>`).join("");
  $("top").textContent=s.top?`${s.top.album} · Folge ${s.top.folge} · ${min2txt(s.top.min)}`:"–";
}
async function stats(){try{zeigeStat(await api("/api/stats"));}catch(e){}}
$("reset").onclick=async()=>{if(!confirm("Statistik wirklich löschen?"))return;try{zeigeStat(await api("/api/stats/reset",{ok:1}));}catch(e){}};

status();settings();stats();
setInterval(status,2000);setInterval(stats,60000);
</script>
</body></html>
)html";
