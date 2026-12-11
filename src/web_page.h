#pragma once
// Settings page served at "/". Talks to /api/* (see net.cpp).

#include <pgmspace.h>

static const char kWebPage[] PROGMEM = R"HTML(<!doctype html>
<html lang="uk"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Кубик-таймер</title>
<style>
:root{--bg:#f2f5f6;--fg:#15212a;--mut:#5e6c76;--card:#fff;--line:#d3dbe0;--acc:#0b7a75;--bad:#c62828}
@media (prefers-color-scheme:dark){:root{--bg:#0f1519;--fg:#e2e9ed;--mut:#93a2ac;--card:#172128;--line:#2c3a43;--acc:#3cc8bf;--bad:#ff6b6b}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--fg);font:15px/1.5 system-ui,sans-serif}
main{max-width:860px;margin:0 auto;padding:18px 16px 60px;display:grid;gap:16px}
h1{margin:0;font-size:1.5rem}h2{margin:0 0 10px;font-size:1.05rem}
section{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:14px 16px}
.row{display:grid;grid-template-columns:repeat(auto-fit,minmax(170px,1fr));gap:10px 14px}
label{display:grid;gap:3px;font-size:13px;color:var(--mut)}
input,select,button{font:inherit;color:var(--fg);background:var(--bg);border:1px solid var(--line);border-radius:7px;padding:6px 8px;min-width:0}
input[type=color]{padding:2px;height:36px}
button{cursor:pointer;background:var(--acc);border-color:var(--acc);color:#fff;font-weight:600}
button.sec{background:transparent;color:var(--fg);border-color:var(--line);font-weight:500}
button.bad{background:var(--bad);border-color:var(--bad)}
table{width:100%;border-collapse:collapse}td,th{padding:6px 4px;border-top:1px solid var(--line);text-align:left;font-size:14px}
th{color:var(--mut);font-weight:500;border-top:0}
.live{display:grid;grid-template-columns:repeat(auto-fit,minmax(150px,1fr));gap:8px}
.live div{font-variant-numeric:tabular-nums}.live b{display:block;font-size:1.15rem}
.hint{color:var(--mut);font-size:13px;margin:8px 0 0}.bar{position:sticky;bottom:0;display:flex;gap:10px;align-items:center;padding:10px 0}
#msg{font-size:14px}.cur{background:color-mix(in srgb,var(--acc) 18%,transparent)}
.scroll{overflow-x:auto}
</style></head><body><main>
<header><h1>Кубик-таймер</h1><div class="hint" id="fw"></div></header>

<section><h2>Зараз</h2><div class="live">
<div>Режим<b id="sRole">—</b></div><div>Грань знизу (вісь)<b id="sAxis">—</b></div>
<div>Час<b id="sTime">—</b></div><div>Батарея<b id="sBatt">—</b></div>
<div>Акселерометр, g<b id="sAcc">—</b></div><div>Wi-Fi<b id="sWifi">—</b></div></div></section>

<section><h2>Грані</h2>
<p class="hint">Калібрування: поклади куб на потрібну грань, дочекайся, поки «Грань знизу» покаже вісь, і натисни «Записати» в рядку цієї ролі. Потім, не знімаючи куб з грані, вибери поворот: екран повертається одразу, обери той, де цифри стоять рівно.</p>
<div class="scroll"><table><thead><tr><th>Роль</th><th>Вісь</th><th>Поворот</th><th>Відлік, с</th><th></th></tr></thead><tbody id="faces"></tbody></table></div>
</section>

<section><h2>Розпізнавання граней</h2><div class="row">
<label>Макс. нахил від осі, °<input id="d_maxAngle" type="number" step="1"></label>
<label>Утримувати грань, мс<input id="d_stableMs" type="number" step="50"></label>
<label>Екраном донизу до сну, мс<input id="d_standbyMs" type="number" step="100"></label>
</div></section>

<section><h2>Секундомір: жести</h2><div class="row">
<label>Початок жесту: нахил, °<input id="g_tiltStart" type="number" step="1"></label>
<label>Початок жесту: поштовх, g<input id="g_jerkStart" type="number" step="0.05"></label>
<label>Спокій: нахил менше, °<input id="g_tiltRest" type="number" step="1"></label>
<label>Старт/стоп: нахил від, °<input id="g_tiltToggle" type="number" step="1"></label>
<label>Скидання: ривок від, g<input id="g_lift" type="number" step="0.05"></label>
<label>Час заспокоєння, мс<input id="g_settleMs" type="number" step="50"></label>
<label>Макс. тривалість жесту, мс<input id="g_timeoutMs" type="number" step="100"></label>
<label>Після скидання<select id="g_resetKeepsRunning"><option value="false">зупинитись</option><option value="true">рахувати далі з 0</option></select></label>
</div></section>

<section><h2>Вібрація</h2>
<p class="hint">Номери ефектів DRV2605L через кому, до 8 штук. 1–123 — ефект бібліотеки ERM (1 клік, 10 подвійний клік, 12 потрійний, 14 сильне гудіння, 47 гудіння, 118 довге). 128+N — пауза N×10 мс.</p>
<div class="row" id="haptics"></div></section>

<section><h2>Дисплей</h2><div class="row">
<label>Відлік: початок<input id="c_timerStart" type="color"></label>
<label>Відлік: кінець<input id="c_timerEnd" type="color"></label>
<label>Секундомір іде<input id="c_stopwatch" type="color"></label>
<label>Секундомір на паузі<input id="c_paused" type="color"></label>
<label>Яскравість, %<input id="c_brightness" type="number" min="5" max="100"></label>
</div></section>

<section><h2>Живлення</h2><div class="row">
<label>Корекція напруги ×<input id="p_battCal" type="number" step="0.005"></label>
<label>Мало заряду, В<input id="p_lowV" type="number" step="0.01"></label>
<label>Вимкнення, В<input id="p_cutoffV" type="number" step="0.01"></label>
<label>Поріг пробудження, mg<input id="p_wakeMg" type="number" step="16"></label>
<label>Заснути без руху, хв (0 — ніколи)<input id="p_idleSleepMin" type="number" min="0"></label>
<label>Вимкнути Wi-Fi без запитів, хв (0 — ніколи)<input id="p_wifiIdleOffMin" type="number"></label>
</div><p class="hint">Корекція: зміряй мультиметром напругу акумулятора і підбери множник, щоб «Батарея» показувала те саме.</p></section>

<div class="bar"><button id="save">Зберегти</button><span id="msg"></span></div>

<section><h2>Wi-Fi і оновлення</h2><div class="row">
<label>Мережа (SSID)<input id="n_ssid"></label>
<label>Пароль мережі<input id="n_pass" type="password" placeholder="без змін"></label>
<label>Ім'я в мережі<input id="n_hostname"></label>
<label>Пароль точки доступу (≥ 8)<input id="n_apPass" type="password" placeholder="без змін"></label>
<label>Пароль OTA і /update<input id="n_otaPass" type="password" placeholder="без змін"></label>
</div>
<p class="hint">Після збереження куб перезавантажиться. Якщо мережа недоступна 15 с, куб піднімає точку доступу CubeTimer-XXXX (адреса 192.168.4.1).</p>
<div class="bar" style="position:static;flex-wrap:wrap"><button id="saveNet">Зберегти Wi-Fi</button>
<a href="/update"><button class="sec" type="button">Оновити прошивку (.bin)</button></a>
<button class="sec" id="reboot">Перезавантажити</button><button class="bad" id="factory">Скинути все</button></div>
</section>
</main>
<script>
const ROLES=[["standby","Сон (екран донизу)"],["stopwatch","Секундомір (екран догори)"],["timer1","Відлік 1"],["timer2","Відлік 2"],["timer3","Відлік 3"],["timer4","Відлік 4"]];
const AX=["+X","-X","+Y","-Y","+Z","-Z"];
const HAP=[["start","Старт"],["stop","Стоп"],["reset","Скидання"],["minute","Кожна хвилина"],["timerZero","Відлік дійшов до 0"],["faceChange","Зміна грані"]];
let cfg=null;const $=id=>document.getElementById(id);
function msg(t,bad){$("msg").textContent=t;$("msg").style.color=bad?"var(--bad)":"var(--mut)"}
async function api(p,o){const r=await fetch(p,o);if(!r.ok){let e="HTTP "+r.status;try{e=(await r.json()).error||e}catch(_){}throw new Error(e)}return r.status==204?null:r.json()}
function buildFaces(){const tb=$("faces");tb.innerHTML="";ROLES.forEach(([k,n],i)=>{const tr=document.createElement("tr");tr.id="r_"+k;
const ax=`<select id="fa_${k}">${AX.map((a,j)=>`<option value="${j}">${a}</option>`).join("")}</select>`;
const rot=`<select id="fr_${k}">${[0,90,180,270].map((d,j)=>`<option value="${j}">${d}°</option>`).join("")}</select>`;
const t=i>=2?`<input id="ft_${k}" type="number" min="1" style="width:90px">`:"";
tr.innerHTML=`<td>${n}</td><td>${ax}</td><td>${rot}</td><td>${t}</td><td><button class="sec" data-cal="${k}">Записати</button></td>`;tb.appendChild(tr)});
ROLES.forEach(([k])=>$("fr_"+k).onchange=async e=>{try{fill(await api("/api/config",{method:"POST",body:JSON.stringify({faces:{[k]:{rot:Number(e.target.value)}}})}));msg("Поворот застосовано")}catch(er){msg(er.message,true)}});
tb.querySelectorAll("[data-cal]").forEach(b=>b.onclick=async()=>{try{const r=await api("/api/calibrate?role="+b.dataset.cal,{method:"POST"});fill(r);msg("Грань записано")}catch(e){msg(e.message,true)}});
const h=$("haptics");h.innerHTML="";HAP.forEach(([k,n])=>{const l=document.createElement("label");l.innerHTML=`${n}<span style="display:flex;gap:6px"><input id="h_${k}" style="flex:1"><button class="sec" data-hap="${k}" type="button">▶</button></span>`;h.appendChild(l)});
h.querySelectorAll("[data-hap]").forEach(b=>b.onclick=()=>api("/api/haptic",{method:"POST",body:JSON.stringify({seq:parseSeq($("h_"+b.dataset.hap).value)})}).catch(e=>msg(e.message,true)))}
function parseSeq(s){return s.split(/[\s,;]+/).map(Number).filter(n=>n>0&&n<=255).slice(0,8)}
function fill(r){cfg=r.config;const c=cfg;ROLES.forEach(([k],i)=>{$("fa_"+k).value=c.faces[k].axis;$("fr_"+k).value=c.faces[k].rot;if(i>=2)$("ft_"+k).value=c.timers[i-2]});
for(const k in c.detect)if($("d_"+k))$("d_"+k).value=c.detect[k];for(const k in c.gesture)if($("g_"+k))$("g_"+k).value=String(c.gesture[k]);
HAP.forEach(([k])=>$("h_"+k).value=(c.haptic[k]||[]).join(", "));for(const k in c.display)if($("c_"+k))$("c_"+k).value=c.display[k];
for(const k in c.power)if($("p_"+k))$("p_"+k).value=c.power[k];const n=r.net;$("n_ssid").value=n.ssid;$("n_hostname").value=n.hostname}
function num(id){return Number($(id).value)}
function collect(){const c={faces:{},timers:[],detect:{},gesture:{},haptic:{},display:{},power:{}};
ROLES.forEach(([k],i)=>{c.faces[k]={axis:num("fa_"+k),rot:num("fr_"+k)};if(i>=2)c.timers.push(num("ft_"+k))});
for(const k in cfg.detect)c.detect[k]=num("d_"+k);for(const k in cfg.gesture)c.gesture[k]=k=="resetKeepsRunning"?$("g_"+k).value=="true":num("g_"+k);
HAP.forEach(([k])=>c.haptic[k]=parseSeq($("h_"+k).value));for(const k in cfg.display)c.display[k]=k=="brightness"?num("c_"+k):$("c_"+k).value;
for(const k in cfg.power)c.power[k]=num("p_"+k);return c}
$("save").onclick=async()=>{const c=collect();const ax=ROLES.map(([k])=>c.faces[k].axis);if(new Set(ax).size!=6){msg("Кожна роль має мати свою вісь",true);return}
try{fill(await api("/api/config",{method:"POST",body:JSON.stringify(c)}));msg("Збережено")}catch(e){msg(e.message,true)}};
$("saveNet").onclick=async()=>{const b={ssid:$("n_ssid").value,hostname:$("n_hostname").value};["pass","apPass","otaPass"].forEach(k=>{const v=$("n_"+k).value;if(v)b[k]=v});
try{await api("/api/net",{method:"POST",body:JSON.stringify(b)});msg("Збережено, куб перезавантажується")}catch(e){msg(e.message,true)}};
$("reboot").onclick=()=>api("/api/reboot",{method:"POST"}).then(()=>msg("Перезавантаження"));
$("factory").onclick=()=>{if($("factory").dataset.sure){api("/api/factory-reset",{method:"POST"}).then(()=>msg("Налаштування скинуто"))}else{$("factory").dataset.sure=1;$("factory").textContent="Точно? Натисни ще раз"}};
function fmt(ms){const s=Math.floor(ms/1000);return Math.floor(s/60)+":"+String(s%60).padStart(2,"0")}
async function poll(){try{const s=await api("/api/state");const rn=Object.fromEntries(ROLES);$("sRole").textContent=rn[s.role]||"—";
$("sAxis").textContent=s.liveAxis>=0?s.liveAxisName+" → "+(rn[s.liveRole]||"не призначена"):"рухається";
$("sTime").textContent=s.role=="stopwatch"||s.role.startsWith("timer")?fmt(s.timeMs)+(s.running?" ▶":" ❚❚"):"—";
$("sBatt").textContent=s.battV.toFixed(2)+" В · "+s.battPct+"%";$("sAcc").textContent=s.accel.map(v=>v.toFixed(2)).join(" ");
$("sWifi").textContent=(s.wifi.sta?s.wifi.ssid+" ("+s.wifi.rssi+" dBm)":s.wifi.ap?"точка доступу":"—")+" · "+s.wifi.ip;$("fw").textContent="Прошивка "+s.fw;
document.querySelectorAll("#faces tr").forEach(tr=>tr.classList.toggle("cur",tr.id=="r_"+s.liveRole))}catch(e){$("sRole").textContent="немає зв'язку"}}
buildFaces();api("/api/config").then(fill).catch(e=>msg(e.message,true));poll();setInterval(poll,1000);
</script></body></html>)HTML";
