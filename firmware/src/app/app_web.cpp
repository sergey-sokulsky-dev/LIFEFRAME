#include "app_web.h"

#include <Arduino.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_task_wdt.h>
#include <sys/time.h>
#include <time.h>

#include "app_config.h"
#include "battery_monitor.h"
#include "common/device_auth.h"
#include "common/github_ota.h"
#include "common/storage.h"
#include "common/timezones.h"
#include "common/web_theme.h"

namespace {

WebServer server(80);
Calendar::LifeStats currentStats{};
Storage::LifeConfig currentConfig{};

std::function<void(const Storage::LifeConfig&)> configCallback;
std::function<void()> refreshCallback;
std::function<void()> enterBiosCallback;

bool pendingEnterBios = false;
unsigned long enterBiosAtMs = 0;

String jsonEscape(const String& in) {
    String out;
    out.reserve(in.length() + 8);
    for (size_t i = 0; i < in.length(); ++i) {
        char c = in[i];
        if (c == '"' || c == '\\') {
            out += '\\';
        }
        if (static_cast<uint8_t>(c) >= 0x20) {
            out += c;
        }
    }
    return out;
}

const char kEditorHtml[] PROGMEM = R"rawliteral(
<!DOCTYPE html><html lang="ru"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<title>LIFEFRAME — Live Studio</title>
<style>)rawliteral" LF_WEB_CSS R"rawliteral(
/* ── Полноценный десктопный режим (>= 900px) ── */
.shell{max-width:1240px}
.topbar{display:flex;align-items:center;justify-content:space-between;gap:16px;background:var(--red);color:#0e0e0d;border-radius:22px;padding:18px 22px;margin-bottom:18px}
.topbar-brand{min-width:0}
.topbar-brand h1{margin:0;font-size:30px;line-height:1;font-weight:900;letter-spacing:-.02em}
.topbar-meta{display:flex;align-items:center;gap:8px;margin-top:6px;font-size:13px;font-weight:700}
.online-dot{display:inline-block;width:8px;height:8px;border-radius:50%;background:#0e0e0d;box-shadow:0 0 0 3px rgba(14,14,13,.22);transition:background .25s}
.online-dot.warn{background:#e0261c;box-shadow:0 0 0 3px rgba(224,38,28,.35)}
.topbar-actions{display:flex;align-items:center;gap:10px}
.btn-top-save{width:auto;margin:0;padding:11px 18px;border-radius:12px;background:#0e0e0d;color:var(--ink);font-size:14px;white-space:nowrap}
.btn-top-save.dirty{background:var(--ink);color:#0e0e0d;box-shadow:0 0 0 2px #0e0e0d}
.btn-top-save:hover{filter:brightness(1.12)}
.layout{display:grid;grid-template-columns:minmax(340px,420px) 1fr;gap:20px;align-items:start}
.stage{position:sticky;top:16px;text-align:center}
.epd-frame{display:inline-block;padding:14px 14px 18px;background:#0e0e0d;border-radius:20px;box-shadow:0 24px 50px rgba(14,14,13,.55),0 0 0 1px var(--line)}
canvas{display:block;width:100%;max-width:360px;height:auto;border-radius:3px}
.stage-meta{margin:8px 0 0;font-size:12px;color:var(--muted)}
.tz-row{display:flex;gap:8px;align-items:stretch}
.tz-row select{flex:1;min-width:0}
.tz-row button{width:auto;margin:0;padding:0 14px;font-size:13px;white-space:nowrap}
.meter{height:5px;border-radius:99px;background:rgba(239,238,232,.1);overflow:hidden;margin-top:7px}
.meter i{display:block;height:100%;border-radius:99px;background:var(--ink);transition:width .35s}
.tiles .tile strong{font-variant-numeric:tabular-nums;font-size:19px}
.copy-row{display:flex;align-items:center;justify-content:space-between;gap:8px}
.btn-mini{width:auto;margin:0;padding:9px 12px;border-radius:8px;background:rgba(239,238,232,.1);color:var(--ink);font-size:11px;font-weight:700}
.acc{border:1px solid var(--line);border-radius:12px;background:var(--night);margin-top:8px;overflow:hidden}
.acc summary{padding:11px 13px;font-weight:700;font-size:13px;cursor:pointer;list-style:none;display:flex;justify-content:space-between;align-items:center}
.acc summary::-webkit-details-marker{display:none}
.acc summary::after{content:'▸';color:var(--muted);transition:transform .2s}
.acc[open] summary::after{transform:rotate(90deg);color:var(--ink)}
.acc .acc-body{padding:0 13px 12px;font-size:13px;color:var(--muted);line-height:1.5}
.acc code{background:#2b2b29;color:var(--ink);padding:1px 5px;border-radius:5px;font-size:12px}
.doc-links{display:flex;flex-wrap:wrap;gap:8px;margin-top:10px}
.doc-links a{flex:1;min-width:120px;margin:0;padding:9px 10px;font-size:12px}
.dropzone{display:block;margin-top:10px;padding:16px 12px;border:2px dashed var(--line);border-radius:14px;background:var(--night);text-align:center;cursor:pointer;transition:border-color .2s,background .2s}
.dropzone.over{border-color:var(--ink);background:#0e0e0d}
.dropzone strong{display:block;font-size:13px;color:var(--ink)}
.dropzone span{display:block;margin-top:4px;font-size:12px;color:var(--muted)}
.ota-prog{display:none;margin-top:10px}
.ota-prog .meter{height:8px;margin-top:4px}
.ota-prog .meter i{background:var(--ink)}
.panels{display:flex;flex-direction:column;gap:0}
h3{margin:22px 0 4px;font-size:18px;font-weight:850;letter-spacing:-.03em;color:var(--ink)}
.more summary{padding:14px 13px;font-size:15px}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:12px}
.checks{display:grid;grid-template-columns:repeat(auto-fit,minmax(195px,1fr));gap:10px;margin-top:14px}
.chk{display:flex;align-items:center;gap:10px;margin:0;padding:8px 10px;border-radius:12px;background:var(--night);border:1px solid var(--line);font-weight:600;cursor:pointer}
.chk input{appearance:none;flex:none;width:38px;height:22px;margin:0;border-radius:20px;background:#40403e;position:relative;cursor:pointer}
.chk input::after{content:'';position:absolute;top:3px;left:3px;width:16px;height:16px;border-radius:50%;background:var(--ink);transition:left .15s}
.chk input:checked{background:var(--red)}
.chk input:checked::after{left:19px}
.upd-bar{display:none;margin-bottom:14px;padding:14px;border-radius:14px;background:#0e0e0d;border:1px solid var(--ink)}
.toast{display:none;position:fixed;top:16px;left:50%;transform:translateX(-50%);z-index:90;max-width:92vw;padding:12px 18px;border-radius:14px;background:var(--ink);color:#0e0e0d;font-weight:800;text-align:center;box-shadow:0 14px 34px rgba(14,14,13,.5)}
.save-row{display:grid;grid-template-columns:1fr auto;gap:10px;margin-top:14px}
.save-row button{margin-top:0}
.m-nav{display:none}

/* ── Нативный мобильный режим (< 900px) ── */
@media(max-width:899px){
  body{padding:10px 10px calc(86px + env(safe-area-inset-bottom))}
  .topbar{padding:12px 14px;border-radius:16px;margin-bottom:12px}
  .topbar-brand h1{font-size:21px}
  .topbar-meta{font-size:12px;margin-top:3px}
  .btn-top-save{padding:9px 13px;font-size:13px;border-radius:10px}
  .layout{display:block}
  .stage{position:static}
  .epd-frame{padding:10px 10px 13px;border-radius:16px}
  canvas{max-width:min(310px,78vw)}
  .card{padding:15px;border-radius:16px;margin-bottom:12px}
  .card h2{font-size:17px;margin-bottom:6px}
  .grid2{grid-template-columns:1fr;gap:8px}
  .checks{grid-template-columns:1fr;gap:8px}
  .chk{padding:11px 12px;min-height:46px}
  input[type=text],input[type=date],select{font-size:16px;min-height:46px}
  .save-row{grid-template-columns:1fr}
  .desk-only{display:none!important}
  /* Переключение экранов по нижней навигации */
  .m-pane{display:none}
  body[data-tab="preview"] .m-pane[data-pane="preview"],
  body[data-tab="poster"]  .m-pane[data-pane="poster"],
  body[data-tab="device"]  .m-pane[data-pane="device"]{display:block}
  .m-nav{display:grid;grid-template-columns:repeat(3,1fr);gap:4px;position:fixed;left:0;right:0;bottom:0;z-index:80;padding:8px 8px calc(8px + env(safe-area-inset-bottom));background:rgba(14,14,13,.92);backdrop-filter:blur(14px);-webkit-backdrop-filter:blur(14px);border-top:1px solid var(--line)}
  .m-nav button{margin:0;padding:7px 4px;border-radius:12px;background:transparent;color:var(--muted);font:700 11px/1.2 system-ui,sans-serif;display:flex;flex-direction:column;align-items:center;gap:3px}
  .m-nav button .ico{font-size:18px;line-height:1}
  .m-nav button[aria-selected="true"]{background:#2b2b29;color:var(--ink)}
}
)rawliteral" LF_WEB_SKIN R"rawliteral(
</style></head><body data-tab="preview">
<div id="toast" class="toast"></div>
<div class="shell">
  <header class="topbar">
    <div class="topbar-brand">
      <h1>LIFEFRAME</h1>
      <div class="topbar-meta"><i id="net-dot" class="online-dot" aria-hidden="true"></i><span id="sub-info">Загружаю настройки…</span></div>
    </div>
    <div class="topbar-actions">
      <button id="btn-save-top" class="btn-top-save" type="button" onclick="saveConfig()" hidden>Сохранить</button>
    </div>
  </header>

  <div id="upd-bar" class="upd-bar">
    <strong id="upd-text">Доступно обновление</strong>
    <button type="button" onclick="installUpdate()">Обновить сейчас</button>
  </div>

  <div class="layout">
    <div class="stage m-pane" data-pane="preview">
      <div class="epd-frame"><canvas id="epd" width="480" height="800"></canvas></div>
      <p class="stage-meta">Сверху прожитое, снизу эта неделя. Клетка — это неделя, квадрат — это день.</p>
      <p class="stage-meta">Красное — это сейчас: эта неделя и сегодня.</p>
      <p class="stage-meta">Вы не тратите жизнь, вы её пишете. Красное ещё не высохло. Чёрное уже не переписать.</p>
    </div>

    <div class="panels">
      <div class="card m-pane" data-pane="poster">
        <h2>Настройки</h2>
        <p class="sub">Изменения сразу видны на превью. На самом экране они появятся после кнопки «Сохранить».</p>
        <div class="grid2">
          <div>
            <label for="f-birth">Дата рождения</label>
            <input id="f-birth" type="date" value="1996-10-25">
          </div>
        </div>

        <label for="f-tz">Часовой пояс</label>
        <p id="tz-auto" class="sub" style="margin:0" hidden></p>
        <div id="tz-manual">
          <p class="sub" style="margin:0">Устройство не смогло определить пояс само: выберите его.</p>
          <div class="tz-row">
            <select id="f-tz"></select>
            <button type="button" class="btn-sec" onclick="detectTz()">Как в телефоне</button>
          </div>
        </div>

        <div id="time-manual" hidden>
          <label for="f-time">Дата и время</label>
          <p class="sub" style="margin:0">Точное время из интернета не получено. Задайте его сами: оно держится, пока есть питание.</p>
          <div class="tz-row">
            <input id="f-time" type="datetime-local">
            <button type="button" class="btn-sec" onclick="saveTime()">Задать</button>
          </div>
        </div>

        <h3>Аккумулятор</h3>
        <p class="sub" style="margin:0">Режим выбирается сам. С кабелем устройство всегда на связи. От аккумулятора засыпает и меняет экран раз в день, на закате и на восходе, а ниже 30% раз в неделю, без квадратов дней. Спящее устройство эту страницу не открывает: подключите USB-C. Около 10% на экране появится просьба зарядить.</p>
        <div class="grid2">
          <div><label for="f-hour">Когда менять экран</label><select id="f-hour"></select></div>
        </div>
        <h3>Обновления</h3>
        <p class="sub" style="margin:0">Приложение и BIOS обновляются сами. Не хотите ждать: кнопка «Проверить обновления» ставит новое сразу.</p>
        <label for="f-upd">Как часто проверять обновления</label>
        <select id="f-upd"><option value="1">Раз в день</option><option value="7">Раз в неделю</option><option value="30">Раз в месяц</option></select>

        <div class="save-row">
          <button id="btn-save" onclick="saveConfig()">Сохранить и показать на экране</button>
          <button id="btn-reset-cfg" class="btn-sec" type="button" onclick="resetPosterConfig()">Сбросить</button>
        </div>
      </div>

      <div class="card m-pane" data-pane="device">
        <h2>Устройство</h2>
        <div class="tiles">
          <div class="tile"><span>Заряд аккумулятора</span><strong id="val-battery">–</strong><div class="meter"><i id="bar-bat" style="width:0%"></i></div></div>
          <div class="tile"><span>Сигнал Wi-Fi</span><strong id="val-rssi">–</strong><div class="meter"><i id="bar-rssi" style="width:0%"></i></div></div>
          <div class="tile wide"><span>Смена дня на экране</span><strong id="val-next">в 00:00</strong></div>
          <div class="tile wide"><span>IP-адрес</span><div class="copy-row"><strong id="val-ip">–</strong><button type="button" class="btn-mini" onclick="copyIp(this)">Копировать</button></div></div>
        </div>
        <div class="grid2">
          <form method="POST" action="/refresh"><input type="hidden" name="csrf_token" value="__CSRF__"><button class="btn-sec" type="submit">Перерисовать экран</button></form>
          <button id="btn-upd" class="btn-sec" type="button" onclick="checkUpdate(true)">Проверить обновления</button>
        </div>
        <details class="acc more"><summary>Имя в сети и пароль</summary><div class="acc-body">
          <h3>Имя в сети</h3>
          <p class="sub">Адрес Live Studio: http://<strong id="host-now">lifeframe</strong>.local. Латинские буквы, цифры и дефис.</p>
          <div class="grid2"><input id="d-host" type="text" maxlength="32" autocomplete="off" aria-label="Новое имя в сети"><button type="button" class="btn-sec" onclick="saveHost()">Сменить имя</button></div>
          <h3>Пароль администратора</h3>
          <p class="sub">Не короче 8 символов. После смены браузер попросит войти заново.</p>
          <div class="grid2"><input id="d-pw1" type="password" autocomplete="new-password" placeholder="Новый пароль" aria-label="Новый пароль"><input id="d-pw2" type="password" autocomplete="new-password" placeholder="Ещё раз" aria-label="Новый пароль ещё раз"></div>
          <button type="button" class="btn-sec" onclick="savePassword()">Сменить пароль</button>
        </div></details>
        <details class="acc more"><summary>Дополнительно</summary><div class="acc-body">
          <h3>Обновление из файла</h3>
          <p class="sub">Выберите файл .bin: устройство установит его и вернётся на эту страницу.</p>
          <label id="app-dropzone" class="dropzone" for="app-fw">
            <strong id="app-fw-name">Нажмите или перетащите .bin сюда</strong>
            <span id="app-fw-meta">lifeframe-app-v….bin, до 2.37 МБ</span>
          </label>
          <input id="app-fw" type="file" accept=".bin" hidden onchange="onPickAppBin()">
          <div id="app-ota-prog" class="ota-prog">
            <span id="app-ota-txt" class="sub">Подготовка…</span>
            <div class="meter"><i id="app-ota-bar" style="width:0%"></i></div>
          </div>
                    <button id="btn-app-ota" type="button" onclick="startSeamlessOta()">Установить из файла</button>
          <h3>Служебное меню</h3>
          <p class="sub">Устройство перезагрузится в BIOS: прошивка, сеть и сброс.</p>
          <form method="POST" action="/enter-bios"><input type="hidden" name="csrf_token" value="__CSRF__"><button class="btn-sec" type="submit">Служебное меню (BIOS)</button></form>
          <div class="tiles">
          <div class="tile"><span>Свободная память</span><strong id="val-ram">–</strong><div class="meter"><i id="bar-ram" style="width:0%"></i></div></div>
          <div class="tile"><span>Время работы</span><strong id="val-uptime">–</strong></div>
          </div>
        </div></details>
        <div style="margin-top:16px">
          <h2 style="font-size:15px">Памятка LIFEFRAME</h2>
)rawliteral" LF_WEB_MEMO R"rawliteral(
          <div class="doc-links">
            <a class="btn btn-sec" href="https://github.com/sergey-sokulsky-dev/LIFEFRAME/blob/main/README.md" target="_blank" rel="noopener">О проекте</a>
            <a class="btn btn-sec" href="https://github.com/sergey-sokulsky-dev/LIFEFRAME/blob/main/docs/FAQ.md" target="_blank" rel="noopener">Частые вопросы</a>
            <a class="btn btn-sec" href="https://github.com/sergey-sokulsky-dev/LIFEFRAME/blob/main/docs/TROUBLESHOOTING.md" target="_blank" rel="noopener">Если что-то не так</a>
          </div>
        </div>
      </div>
    </div>
  </div>
</div>

<nav class="m-nav" aria-label="Навигация">
  <button type="button" data-tab-btn="preview" aria-selected="true" onclick="setTab('preview')"><span class="ico">🖼</span><span>Экран</span></button>
  <button type="button" data-tab-btn="poster" aria-selected="false" onclick="setTab('poster')"><span class="ico">✏️</span><span>Настройки</span></button>
  <button type="button" data-tab-btn="device" aria-selected="false" onclick="setTab('device')"><span class="ico">⚙️</span><span>Устройство</span></button>
</nav>
<script>
let deviceToday={y:2026,m:12,d:24};
let appVer="-";
let batteryReading=null;
let zones=[];

// Рисует экран 480x800 по тем же координатам, что app_display.cpp:
// сверху прожитое (клетка это неделя), снизу эта неделя (квадрат это день).
function drawPoster(cv,c,now){
  const ctx=cv.getContext('2d');
  const clamp=(v,a,b)=>Math.max(a,Math.min(b,v));
  const civil=(y,m,d)=>Date.UTC(y,m-1,d)/864e5;
  const td=civil(now.y,now.m,now.d);
  let age=now.y-c.by;
  if(now.m<c.bm||(now.m===c.bm&&now.d<c.bd))age--;
  age=Math.max(0,age);
  const since=Math.max(0,td-civil(c.by+age,c.bm,c.bd));
  const curCol=clamp(Math.floor(since/7),0,51);
  const lived=td<civil(c.by,c.bm,c.bd)?0:age*52+curCol;

  const bg=c.dark?'#0e0e0d':'#efeee8',fg=c.dark?'#efeee8':'#0e0e0d',acc='#e0261c';
  const rect=(x,y,w,h,col)=>{ctx.fillStyle=col;ctx.fillRect(x,y,w,h)};
  rect(0,0,480,800,bg);

  const week=c.pwr!==2,top=20,bottom=week?682:772;
  const count=Math.min(lived,18000)+1;
  let pitch=32,gap,cols,rows;
  for(;;pitch--){
    gap=Math.max(2,Math.floor((pitch*28+50)/100));
    cols=Math.floor(448/pitch);rows=Math.ceil(count/cols);
    if(pitch<=4||rows*pitch-gap<=bottom-top)break;
  }
  const n=pitch-gap,gx=Math.floor((480-(cols*pitch-gap))/2),gy=top+Math.floor((bottom-top-(rows*pitch-gap))/2);
  const at=i=>[gx+(i%cols)*pitch,gy+Math.floor(i/cols)*pitch];
  for(let i=0;i<count-1;i++)rect(...at(i),n,n,fg);
  const [x,y]=at(count-1);
  if(n>=11)rect(x,y,n,n,acc);
  else{const mx=x+Math.floor(n/2),my=y+Math.floor(n/2);rect(mx-7,my-7,15,15,bg);rect(mx-6,my-6,13,13,acc);}

  if(week){
    const today=(td+3)%7;
    for(let i=0;i<7;i++){
      const x=33+i*60;
      if(i<today)rect(x,716,53,53,fg);
      else if(i===today)rect(x,716,53,53,acc);
      else{rect(x,716,53,53,fg);rect(x+3,719,47,47,bg);}
    }
  }
  // Заряд появляется только тогда, когда устройство пора подключить.
  const bat=batteryReading;
  if(bat&&(bat.state==='low'||bat.state==='critical')){
    ctx.font='500 17px "Fira Sans",system-ui,sans-serif';ctx.fillStyle=acc;ctx.textAlign='center';
    ctx.fillText('АКБ '+bat.percent+'% '+(bat.state==='critical'?'!!':'!'),240,793);
  }
  return {age,livedWks:lived};
}
function readForm(){
  const b=(document.getElementById('f-birth').value||'1996-10-25').split('-').map(Number);
  const num=(id,def)=>parseInt(document.getElementById(id).value,10)||def;
  return {
    by: b[0]||1996, bm: b[1]||10, bd: b[2]||25,
    tz: document.getElementById('f-tz').value,
    dark: false,
    pwr: serverMode,
    hour: num('f-hour',0),
    upd: num('f-upd',1)
  };
}

let savedSnapshot='';
function markDirty(){
  const dirty=!!savedSnapshot&&JSON.stringify(readForm())!==savedSnapshot;
  const bt=document.getElementById('btn-save-top');
  if(bt&&!bt.disabled){bt.classList.toggle('dirty',dirty);bt.textContent='Сохранить';bt.hidden=!dirty;}
}
function fmtUptime(s){
  const d=Math.floor(s/86400),h=Math.floor((s%86400)/3600),m=Math.floor((s%3600)/60),r=s%60;
  if(d>0)return d+' д '+h+' ч';
  if(h>0)return h+' ч '+String(m).padStart(2,'0')+' м';
  if(m>0)return m+' м '+String(r).padStart(2,'0')+' с';
  return r+' с';
}
function rssiMeta(dbm){
  if(dbm>=-58)return{label:'Отличный',pct:100};
  if(dbm>=-70)return{label:'Хороший',pct:75};
  if(dbm>=-80)return{label:'Средний',pct:48};
  return{label:'Слабый',pct:22};
}
function updateNextRefresh(){
  const n=new Date(),hr=parseInt(document.getElementById('f-hour').value,10)||0;
  const mid=new Date(n.getFullYear(),n.getMonth(),n.getDate(),hr,0,0);
  if(mid<=n)mid.setDate(mid.getDate()+1);
  const mins=Math.max(1,Math.round((mid-n)/60000));
  const h=Math.floor(mins/60),m=mins%60;
  const el=document.getElementById('val-next');
  if(el)el.textContent=serverMode===2?'раз в неделю':'через '+(h>0?(h+' ч '+m+' м'):(m+' м'));
}
function copyIp(btn){
  const ip=document.getElementById('val-ip').textContent.trim();
  if(!ip||ip==='–')return;
  if(navigator.clipboard)navigator.clipboard.writeText('http://'+ip).catch(()=>{});
  const old=btn.textContent;btn.textContent='✓';setTimeout(()=>{btn.textContent=old;},1500);
}
function detectTz(){
  const iana=(Intl.DateTimeFormat().resolvedOptions().timeZone||'');
  const city=iana.split('/').pop();
  const zone=zones.find(z=>z[2].split(' ').indexOf(city)>=0);
  if(!zone){showToast('Не нашёл ваш пояс: выберите из списка.');return;}
  document.getElementById('f-tz').value=zone[0];
  markDirty();
  showToast('Часовой пояс: '+zone[1]);
}

function renderPreview(){
  const c=readForm();
  drawPoster(document.getElementById('epd'),c,deviceToday);
  markDirty();
}

async function loadState(){
  const r=await fetch('/api/config');
  const d=await r.json();
  // Пока устройство не знает даты, превью берёт её из телефона.
  const phone=new Date();
  deviceToday=d.ty>=2024?{y:d.ty,m:d.tm,d:d.td}:{y:phone.getFullYear(),m:phone.getMonth()+1,d:phone.getDate()};
  appVer=d.ver||'-';
  document.getElementById('sub-info').textContent='Приложение v'+appVer+' · '+d.host+'.local';
  document.getElementById('host-now').textContent=d.host;
  document.getElementById('d-host').value=d.host;
  document.getElementById('val-ip').textContent=d.ip;
  document.getElementById('f-birth').value=
    String(d.by).padStart(4,'0')+'-'+String(d.bm).padStart(2,'0')+'-'+String(d.bd).padStart(2,'0');
  zones=d.zones;
  const tzList=document.getElementById('f-tz');
  tzList.replaceChildren(...zones.map(z=>new Option(z[1],z[0])));
  tzList.value=d.tz;
  const two=n=>String(n).padStart(2,'0');
  document.getElementById('f-birth').max=deviceToday.y+'-'+two(deviceToday.m)+'-'+two(deviceToday.d);
  showClock(d);
  serverMode=d.pwr;
  ['hour','upd'].forEach(k=>{document.getElementById('f-'+k).value=String(d[k]);});
  savedSnapshot=JSON.stringify(readForm());
  renderPreview();
  updateNextRefresh();
}

let toastTimer=null;
let serverMode=0; // режим питания выбирает устройство

// Ручные поля появляются, только когда устройство не справилось само.
function showClock(d){
  const zone=zones.find(z=>z[0]===d.tz);
  const auto=document.getElementById('tz-auto');
  auto.textContent='Определён сам: '+(zone?zone[1]:d.tz)+'.';
  auto.hidden=!d.tzauto;
  document.getElementById('tz-manual').hidden=!!d.tzauto;
  document.getElementById('time-manual').hidden=!!d.clock;
  const n=new Date(),two=v=>String(v).padStart(2,'0');
  const field=document.getElementById('f-time');
  if(!field.value)field.value=n.getFullYear()+'-'+two(n.getMonth()+1)+'-'+two(n.getDate())+'T'+two(n.getHours())+':'+two(n.getMinutes());
}
async function saveTime(){
  const ms=new Date(document.getElementById('f-time').value).getTime();
  if(!ms){showToast('Укажите дату и время.');return;}
  try{
    await postForm('/api/time',{epoch:Math.floor(ms/1000)});
    showToast('Время задано. Экран обновляется около 15 секунд.');
    setTimeout(loadState,20000);
  }catch(e){showToast('Не удалось задать время.');}
}
function showToast(msg){
  const t=document.getElementById('toast');
  t.textContent=msg;
  t.style.display='block';
  clearTimeout(toastTimer);
  toastTimer=setTimeout(()=>{t.style.display='none';},4200);
}
function setTab(tab){
  document.body.dataset.tab=tab;
  document.querySelectorAll('.m-nav button[data-tab-btn]').forEach(b=>{
    b.setAttribute('aria-selected',String(b.dataset.tabBtn===tab));
  });
  window.scrollTo({top:0,behavior:'smooth'});
}

async function saveConfig(){
  const btn=document.getElementById('btn-save');
  const btnTop=document.getElementById('btn-save-top');
  btn.disabled=true;btn.textContent='Сохраняем и обновляем E-Paper...';
  if(btnTop){btnTop.disabled=true;btnTop.textContent='Сохраняю…';}
  const c=readForm();
  const body=new URLSearchParams({
    by:c.by, bm:c.bm, bd:c.bd, tz:c.tz,
    hour:c.hour, upd:c.upd,
    csrf_token:'__CSRF__'
  });
  try{
    const res=await fetch('/api/config',{method:'POST',headers:{'X-CSRF-Token':'__CSRF__'},body});
    if(res.ok){
      savedSnapshot=JSON.stringify(readForm());
      markDirty();
      showToast('Сохранено. Экран обновляется около 15 секунд.');
    }else{
      showToast('Ошибка сохранения: HTTP '+res.status);
    }
  }catch(e){
    showToast('Нет связи с устройством.');
  }finally{
    btn.disabled=false;btn.textContent='Сохранить и показать на экране';
    if(btnTop){btnTop.disabled=false;markDirty();}
  }
}

async function resetPosterConfig(){
  if(!confirm('Сбросить дату рождения и настройки экрана? Wi-Fi и пароль останутся.'))return;
  const btn=document.getElementById('btn-reset-cfg');
  btn.disabled=true;btn.textContent='Сбрасываем...';
  try{
    const body=new URLSearchParams({csrf_token:'__CSRF__'});
    const res=await fetch('/api/config/reset',{method:'POST',headers:{'X-CSRF-Token':'__CSRF__'},body});
    if(res.ok){
      await loadState();
      showToast('Настройки сброшены. Экран обновляется около 15 секунд.');
    }else{
      showToast('Ошибка сброса: HTTP '+res.status);
    }
  }catch(e){
    showToast('Нет связи с устройством.');
  }finally{
    btn.disabled=false;btn.textContent='Сбросить';
  }
}

['f-birth'].forEach(id=>{
  document.getElementById(id).addEventListener('input',renderPreview);
});
['f-tz','f-upd'].forEach(id=>{
  document.getElementById(id).addEventListener('change',renderPreview);
});

(function(){
  const h=document.getElementById('f-hour');
  for(let i=0;i<24;i++)h.add(new Option(String(i).padStart(2,'0')+':00',i));
  h.addEventListener('change',()=>{renderPreview();updateNextRefresh();});
})();

setInterval(()=>{
  if(window._otaBusy)return;
  fetch('/api/status').then(r=>r.json()).then(d=>{
    const dot=document.getElementById('net-dot');
    if(dot)dot.classList.remove('warn');
    const battery=document.getElementById('val-battery');
    const bbar=document.getElementById('bar-bat');
    const prevBat=JSON.stringify(batteryReading);
    batteryReading=d.battery_available?{percent:d.battery_percent,millivolts:d.battery_mv,state:d.battery_state||'discharging',label:d.battery_label||'от АКБ'}:null;
    const batChanged=JSON.stringify(batteryReading)!==prevBat;
    if(d.battery_available){
      const st=d.battery_state||'discharging';
      const ico=(st==='low'||st==='critical')?'⚠ ':'';
      let extra=d.battery_label||'от АКБ';
      if((st==='discharging'||st==='low'||st==='critical')&&d.battery_est_min>0){
        const eh=Math.floor(d.battery_est_min/60),em=d.battery_est_min%60;
        extra+=' · ~'+(eh>0?(eh+' ч '+em+' м'):(em+' м'));
      }
      battery.textContent=ico+d.battery_percent+'% · '+(d.battery_mv/1000).toFixed(2)+' В · '+extra;
      if(bbar){
        bbar.style.width=d.battery_percent+'%';
        bbar.style.background=(st==='critical'||st==='low')?'var(--red)':'var(--ink)';
      }
    }else{
      battery.textContent='от USB-C';
      if(bbar){bbar.style.width='100%';bbar.style.background='var(--line)';}
    }
    const rm=rssiMeta(d.rssi);
    document.getElementById('val-rssi').textContent=rm.label+' ('+d.rssi+' дБм)';
    const br=document.getElementById('bar-rssi');if(br)br.style.width=rm.pct+'%';
    document.getElementById('val-ram').textContent=d.free_ram_kb+' КБ';
    const bm=document.getElementById('bar-ram');if(bm)bm.style.width=Math.min(100,Math.round(d.free_ram_kb/320*100))+'%';
    document.getElementById('val-uptime').textContent=fmtUptime(d.uptime_s);
    updateNextRefresh();
    const dayChanged=d.ty>=2024&&(d.ty!==deviceToday.y||d.tm!==deviceToday.m||d.td!==deviceToday.d);
    if(dayChanged)deviceToday={y:d.ty,m:d.tm,d:d.td};
    if(batChanged||dayChanged)renderPreview();
  }).catch(()=>{
    const dot=document.getElementById('net-dot');
    if(dot)dot.classList.add('warn');
  });
},2000);

loadState();
setTimeout(()=>checkUpdate(false),3000);

async function checkUpdate(manual){
  const btn=document.getElementById('btn-upd');
  const bar=document.getElementById('upd-bar');
  const txt=document.getElementById('upd-text');
  if(manual){btn.disabled=true;btn.textContent='Проверяем GitHub...';}
  try{
    const d=await (await fetch('/api/github/check')).json();
    const what=d.ok?[d.update_available?'приложение v'+d.version:'',d.bios_available?'BIOS v'+d.bios_version:''].filter(Boolean).join(' и '):'';
    if(what){
      txt.textContent='Доступно обновление: '+what;
      bar.style.display='block';
      if(manual)await installUpdate();
    }else if(manual){
      showToast(d.ok?('У вас последняя версия (v'+d.version+').'):('GitHub: '+(d.error||'нет релизов')));
    }
  }catch(e){
    if(manual){showToast('Не удалось проверить обновления.');}
  }finally{
    if(manual){btn.disabled=false;btn.textContent='Проверить обновления';}
  }
}

async function postForm(url,data){
  data.csrf_token='__CSRF__';
  const res=await fetch(url,{method:'POST',headers:{'X-CSRF-Token':'__CSRF__'},body:new URLSearchParams(data)});
  if(!res.ok)throw new Error((await res.text())||('HTTP '+res.status));
}
async function installUpdate(){
  try{await postForm('/api/update/install',{});showToast('Устанавливаем обновление. Откройте страницу через 2–3 минуты.');}
  catch(e){showToast('Не получилось: '+e.message);}
}
async function saveHost(){
  const name=document.getElementById('d-host').value.trim().toLowerCase();
  if(!/^[a-z0-9]([a-z0-9-]{0,30}[a-z0-9])?$/.test(name)){showToast('Только латинские буквы, цифры и дефис (не в начале и не в конце).');return;}
  try{
    await postForm('/api/host',{name});
    document.getElementById('host-now').textContent=name;
    showToast('Готово. Новый адрес: http://'+name+'.local');
  }catch(e){showToast('Не получилось: '+e.message);}
}
async function savePassword(){
  const a=document.getElementById('d-pw1').value,b=document.getElementById('d-pw2').value;
  if(a.length<8){showToast('Пароль не короче 8 символов.');return;}
  if(a!==b){showToast('Пароли не совпадают.');return;}
  try{
    await postForm('/api/password',{password:a});
    alert('Пароль изменён. Войдите заново: логин admin и новый пароль.');
    location.reload();
  }catch(e){showToast('Не получилось: '+e.message);}
}

function onPickAppBin(){
  const f=document.getElementById('app-fw').files[0];
  if(!f)return;
  document.getElementById('app-fw-name').textContent=f.name;
  const kb=Math.round(f.size/1024);
  const ok=/\.bin$/i.test(f.name)&&f.size>1024&&f.size<=2490368;
  document.getElementById('app-fw-meta').textContent=ok?('Готов к установке · '+kb+' КБ'):('Нужен .bin до 2432 КБ ('+kb+' КБ)');
}
(function(){
  const dz=document.getElementById('app-dropzone'),inp=document.getElementById('app-fw');
  if(!dz||!inp)return;
  ['dragenter','dragover'].forEach(ev=>dz.addEventListener(ev,e=>{e.preventDefault();dz.classList.add('over');}));
  ['dragleave','drop'].forEach(ev=>dz.addEventListener(ev,e=>{e.preventDefault();dz.classList.remove('over');}));
  dz.addEventListener('drop',e=>{if(e.dataTransfer&&e.dataTransfer.files.length){inp.files=e.dataTransfer.files;onPickAppBin();}});
})();
async function waitDeviceMode(targetMode,maxWaitMs){
  const start=Date.now();
  while(Date.now()-start<maxWaitMs){
    try{
      const r=await fetch('/api/status',{cache:'no-store'});
      if(r.ok){
        const d=await r.json();
        if(d.mode===targetMode)return d;
      }
    }catch(e){}
    await new Promise(res=>setTimeout(res,1500));
  }
  return null;
}
async function startSeamlessOta(){
  const f=document.getElementById('app-fw').files[0];
  if(!f){showToast('Сначала выберите файл прошивки .bin');return;}
  if(!/\.bin$/i.test(f.name)){showToast('Разрешены только файлы .bin');return;}
  if(f.size>2490368){showToast('Файл слишком большой для раздела ota_0 (макс. 2.37 МБ)');return;}
  const btn=document.getElementById('btn-app-ota');
  const pr=document.getElementById('app-ota-prog');
  const txt=document.getElementById('app-ota-txt');
  const bar=document.getElementById('app-ota-bar');
  window._otaBusy=true;
  btn.disabled=true;btn.textContent='Обновление...';
  pr.style.display='block';bar.style.width='8%';
  txt.textContent='Шаг 1/3: Переключаем плату в служебный режим BIOS…';
  try{
    const eb=new URLSearchParams({csrf_token:'__CSRF__'});
    await fetch('/enter-bios',{method:'POST',headers:{'X-CSRF-Token':'__CSRF__'},body:eb}).catch(()=>{});
    await new Promise(res=>setTimeout(res,3500));
    bar.style.width='18%';
    txt.textContent='Шаг 1/3: Ожидание готовности BIOS…';
    const bios=await waitDeviceMode('bios',45000);
    if(!bios||!bios.csrf){
      throw new Error('BIOS не ответил (обновите BIOS по USB один раз до последней версии).');
    }
    txt.textContent='Шаг 2/3: Загрузка '+f.name+' (0%)…';
    await new Promise((resolve,reject)=>{
      const fd=new FormData();
      fd.append('firmware',f,f.name);
      const xhr=new XMLHttpRequest();
      xhr.open('POST','/update?csrf_token='+encodeURIComponent(bios.csrf),true);
      xhr.upload.onprogress=ev=>{
        if(ev.lengthComputable){
          const p=Math.round(ev.loaded/ev.total*100);
          bar.style.width=Math.round(20+p*0.65)+'%';
          txt.textContent=p<100?('Шаг 2/3: Загрузка прошивки ('+p+'%)…'):'Шаг 2/3: Запись во Flash и проверка…';
        }
      };
      xhr.onload=()=>{if(xhr.status>=200&&xhr.status<300)resolve();else reject(new Error('Ошибка OTA: HTTP '+xhr.status));};
      xhr.onerror=()=>reject(new Error('Обрыв связи при загрузке .bin'));
      xhr.send(fd);
    });
    bar.style.width='90%';
    txt.textContent='Шаг 3/3: Перезапуск LIFEFRAME и перерисовка E-Paper…';
    await new Promise(res=>setTimeout(res,4000));
    const app=await waitDeviceMode('app',60000);
    bar.style.width='100%';
    if(app){
      txt.textContent='Готово! Открываем обновлённую Live Studio…';
      setTimeout(()=>window.location.reload(),800);
    }else{
      txt.textContent='Прошивка загружена. Обновите страницу через пару секунд.';
      btn.disabled=false;btn.textContent='Установить из файла';
      window._otaBusy=false;
    }
  }catch(err){
    window._otaBusy=false;
    btn.disabled=false;btn.textContent='Установить из файла';
    txt.textContent='Ошибка: '+(err&&err.message?err.message:'не удалось обновить');
    showToast(txt.textContent);
  }
}
</script></body></html>
)rawliteral";

unsigned long lastUserActivityMs = 0;

void markActivity() {
    lastUserActivityMs = millis();
}

void handleRoot() {
    if (!DeviceAuth::requireAuth(server)) {
        return;
    }
    markActivity();
    const String token = DeviceAuth::getCsrfToken();
    server.sendHeader("Cache-Control", "no-store");
    server.setContentLength(CONTENT_LENGTH_UNKNOWN);
    server.send(200, "text/html; charset=utf-8", "");
    // Страница большая: отправляем по частям прямо из Flash, не копируя в RAM.
    // Пустой кусок завершает ответ, поэтому нулевую длину пропускаем.
    const char* rest = kEditorHtml;
    while (const char* mark = strstr(rest, "__CSRF__")) {
        if (mark > rest) server.sendContent(rest, mark - rest);
        server.sendContent(token);
        rest = mark + strlen("__CSRF__");
    }
    if (*rest) server.sendContent(rest, strlen(rest));
    server.sendContent("");
}

bool clockIsSet() {
    return time(nullptr) >= 1700000000L;
}

// Время от человека: нужно, только когда NTP недоступен. Как только интернет вернётся, NTP поправит.
void handleApiTime() {
    if (!DeviceAuth::requireAuth(server) || !DeviceAuth::verifyCsrf(server)) {
        return;
    }
    markActivity();
    const long long epoch = atoll(server.arg("epoch").c_str());
    if (epoch < 1735689600LL || epoch > 4102444800LL) { // 2025..2100
        server.send(400, "text/plain; charset=utf-8", "Неверное время");
        return;
    }
    const struct timeval tv = {static_cast<time_t>(epoch), 0};
    settimeofday(&tv, nullptr);
    server.send(200, "application/json", "{\"ok\":true}");
    if (refreshCallback) {
        refreshCallback();
    }
}

void handleApiConfigGet() {
    if (!DeviceAuth::requireAuth(server)) {
        return;
    }
    markActivity();
    String json = "{";
    json += "\"ver\":\"" + String(AppConfig::APP_VERSION_STR) + "\",";
    json += "\"ip\":\"" + WiFi.localIP().toString() + "\",";
    json += "\"by\":" + String(currentConfig.birthYear) + ",";
    json += "\"bm\":" + String(currentConfig.birthMonth) + ",";
    json += "\"bd\":" + String(currentConfig.birthDay) + ",";
    json += "\"tz\":\"" + jsonEscape(currentConfig.tz) + "\",";
    json += "\"tzauto\":" + String(currentConfig.tzAuto ? "true" : "false") + ",";
    json += "\"clock\":" + String(clockIsSet() ? "true" : "false") + ",";
    json += "\"pwr\":" + String(BatteryMonitor::autoMode(BatteryMonitor::read(), false)) + ",";
    json += "\"hour\":" + String(currentConfig.refreshHour) + ",";
    json += "\"upd\":" + String(currentConfig.updateDays) + ",";
    json += "\"host\":\"" + Storage::loadHostname() + "\",";
    json += "\"zones\":[";
    for (const TimeZones::Zone& z : TimeZones::ALL) {
        if (&z != TimeZones::ALL) json += ",";
        json += "[\"" + String(z.posix) + "\",\"" + z.label + "\",\"" + z.cities + "\"]";
    }
    json += "],";
    json += "\"ty\":" + String(currentStats.today.year) + ",";
    json += "\"tm\":" + String(currentStats.today.month) + ",";
    json += "\"td\":" + String(currentStats.today.day);
    json += "}";
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", json);
}

void handleApiConfigPost() {
    if (!DeviceAuth::requireAuth(server) || !DeviceAuth::verifyCsrf(server)) {
        return;
    }
    markActivity();
    Storage::LifeConfig cfg = currentConfig;

    if (server.hasArg("by"))   cfg.birthYear = server.arg("by").toInt();
    if (server.hasArg("bm"))   cfg.birthMonth = server.arg("bm").toInt();
    if (server.hasArg("bd"))   cfg.birthDay = server.arg("bd").toInt();
    if (server.hasArg("tz") && !cfg.tzAuto) {
        const String tz = server.arg("tz");
        if (TimeZones::isKnown(tz.c_str())) {
            if (tz != cfg.tz) { // выбрали другой пояс: прежнее место уже не годится
                cfg.latitude = Storage::kNoPlace;
                cfg.longitude = Storage::kNoPlace;
            }
            cfg.tz = tz;
        }
    }
    if (server.hasArg("hour"))  cfg.refreshHour = static_cast<uint8_t>(server.arg("hour").toInt());
    if (server.hasArg("upd"))   cfg.updateDays = static_cast<uint8_t>(server.arg("upd").toInt());

    if (cfg.birthYear < 1900) cfg.birthYear = 1900;
    if (cfg.birthYear > 2100) cfg.birthYear = 2100;
    if (cfg.birthMonth < 1 || cfg.birthMonth > 12) cfg.birthMonth = 1;
    {
        static const int kDaysInMonth[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        const bool leap = (cfg.birthYear % 4 == 0 && cfg.birthYear % 100 != 0) || (cfg.birthYear % 400 == 0);
        int maxDay = kDaysInMonth[cfg.birthMonth - 1] + ((leap && cfg.birthMonth == 2) ? 1 : 0);
        if (cfg.birthDay < 1) cfg.birthDay = 1;
        if (cfg.birthDay > maxDay) cfg.birthDay = maxDay;
    }
    if (cfg.refreshHour > 23) cfg.refreshHour = 0;
    if (cfg.updateDays != 7 && cfg.updateDays != 30) cfg.updateDays = 1;

    currentConfig = cfg;
    Storage::saveLifeConfig(cfg);
    server.send(200, "application/json", "{\"ok\":true}");

    if (configCallback) {
        configCallback(cfg);
    }
}

void handleApiConfigReset() {
    if (!DeviceAuth::requireAuth(server) || !DeviceAuth::verifyCsrf(server)) {
        return;
    }
    markActivity();
    Storage::LifeConfig def{};
    if (currentConfig.tzAuto) { // найденный пояс сбрасывать незачем
        def.tz = currentConfig.tz;
        def.tzAuto = true;
        def.latitude = currentConfig.latitude;
        def.longitude = currentConfig.longitude;
    }
    currentConfig = def;
    Storage::saveLifeConfig(def);
    server.send(200, "application/json", "{\"ok\":true}");

    if (configCallback) {
        configCallback(def);
    }
}

void handleApiGithubCheck() {
    if (!DeviceAuth::requireAuth(server)) {
        return;
    }
    markActivity();
    esp_task_wdt_reset();
    GithubOta::ReleaseInfo rel;
    String json = "{";
    if (GithubOta::fetchLatestRelease(rel)) {
        bool avail = GithubOta::isNewerVersion(rel.version, AppConfig::APP_VERSION_STR);
        json += "\"ok\":true,";
        json += "\"version\":\"" + jsonEscape(rel.version) + "\",";
        json += "\"size\":" + String(rel.size) + ",";
        json += "\"update_available\":" + String(avail ? "true" : "false") + ",";
        const bool bios = Storage::biosSupportsAutoUpdate() && GithubOta::isNewBios(rel);
        json += "\"bios_available\":" + String(bios ? "true" : "false") + ",";
        json += "\"bios_version\":\"" + jsonEscape(rel.biosVersion) + "\"";
    } else {
        json += "\"ok\":false,\"error\":\"" + jsonEscape(rel.error) + "\"";
    }
    json += "}";
    esp_task_wdt_reset();
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json; charset=utf-8", json);
}

void handleApiHost() {
    if (!DeviceAuth::requireAuth(server) || !DeviceAuth::verifyCsrf(server)) {
        return;
    }
    markActivity();
    const String name = server.arg("name");
    if (!Storage::saveHostname(name)) {
        server.send(400, "text/plain; charset=utf-8", "Недопустимое имя");
        return;
    }
    server.send(200, "application/json", "{\"ok\":true}");
    MDNS.end();
    if (MDNS.begin(name.c_str())) {
        MDNS.addService("http", "tcp", 80);
    }
}

// Проверяет пароль на устройстве; сохраняется только его Digest-хеш.
void handleApiPassword() {
    if (!DeviceAuth::requireAuth(server) || !DeviceAuth::verifyCsrf(server)) {
        return;
    }
    markActivity();
    const String password = server.arg("password");
    if (!DeviceAuth::isAdminPasswordLongEnough(password)) {
        server.send(400, "text/plain; charset=utf-8", "Пароль должен содержать не меньше 8 символов.");
        return;
    }
    if (!DeviceAuth::setAdminPassword(password)) {
        server.send(500, "text/plain; charset=utf-8", "Не удалось сохранить пароль.");
        return;
    }
    server.send(200, "application/json", "{\"ok\":true}");
}

// «Установить сейчас»: просим BIOS поставить свежий выпуск и перезагружаемся в него.
void handleApiUpdateInstall() {
    if (!DeviceAuth::requireAuth(server) || !DeviceAuth::verifyCsrf(server)) {
        return;
    }
    markActivity();
    if (!Storage::biosSupportsAutoUpdate()) {
        server.send(409, "text/plain; charset=utf-8", "Прошейте BIOS по USB");
        return;
    }
    const BatteryMonitor::Status bat = BatteryMonitor::read();
    if (bat.available && bat.millivolts < BatteryMonitor::kUsbMv && bat.percent < BatteryMonitor::kSaveBelow) {
        server.send(409, "text/plain; charset=utf-8", "Заряд меньше 30%: подключите USB-C и повторите");
        return;
    }
    esp_task_wdt_reset();
    GithubOta::ReleaseInfo rel;
    const bool fetched = GithubOta::fetchLatestRelease(rel);
    esp_task_wdt_reset();
    const bool bios = fetched && GithubOta::isNewBios(rel);
    if (!bios && (!fetched || !GithubOta::isNewerVersion(rel.version, AppConfig::APP_VERSION_STR))) {
        server.send(409, "text/plain; charset=utf-8", "Новой версии нет или GitHub не отвечает");
        return;
    }
    if (bios) {
        // BIOS поставит новый BIOS и следом свежее приложение.
        Storage::saveBiosRequest(rel.biosVersion);
        server.send(200, "application/json", "{\"ok\":true}");
        pendingEnterBios = true;
        enterBiosAtMs = millis() + 800;
        return;
    }
    Storage::UpdateState st;
    Storage::loadUpdateState(st);
    st.pending = rel.version;
    st.bad = "";
    st.installed = false;
    Storage::saveUpdateState(st);
    server.send(200, "application/json", "{\"ok\":true}");
    pendingEnterBios = true;
    enterBiosAtMs = millis() + 800;
}

void handleApiStatus() {
    if (!DeviceAuth::requireAuth(server)) {
        return;
    }
    const BatteryMonitor::Status battery = BatteryMonitor::read();
    String json = "{";
    json += "\"mode\":\"app\",";
    json += "\"rssi\":" + String(WiFi.RSSI()) + ",";
    json += "\"battery_available\":" + String(battery.available ? "true" : "false") + ",";
    json += "\"battery_percent\":" + String(battery.percent) + ",";
    json += "\"battery_mv\":" + String(battery.millivolts) + ",";
    json += "\"battery_est_min\":" + String(battery.estMinutes) + ",";
    json += "\"battery_state\":\"" + String(BatteryMonitor::stateCode(battery.state)) + "\",";
    json += "\"battery_label\":\"" + String(BatteryMonitor::stateLabel(battery.state)) + "\",";
    json += "\"free_ram_kb\":" + String(ESP.getFreeHeap() / 1024) + ",";
    json += "\"uptime_s\":" + String(millis() / 1000) + ",";
    json += "\"ty\":" + String(currentStats.today.year) + ",";
    json += "\"tm\":" + String(currentStats.today.month) + ",";
    json += "\"td\":" + String(currentStats.today.day);
    json += "}";
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", json);
}

void handleRefresh() {
    if (!DeviceAuth::requireAuth(server) || !DeviceAuth::verifyCsrf(server)) {
        return;
    }
    markActivity();
    server.sendHeader("Location", "/", true);
    server.send(302, "text/plain", "");
    if (refreshCallback) {
        refreshCallback();
    }
}

void handleEnterBios() {
    if (!DeviceAuth::requireAuth(server) || !DeviceAuth::verifyCsrf(server)) {
        return;
    }
    String html = F(
        "<!DOCTYPE html><html lang='ru'><head><meta charset='utf-8'>"
        "<meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<title>LIFEFRAME — вход в BIOS</title><style>" LF_WEB_CSS LF_WEB_SKIN "</style></head><body>"
        "<div class='shell narrow'><header class='hero'><h1>LIFEFRAME</h1><p>Перезагрузка в BIOS…</p></header>"
        "<div class='card'><p class='sub' id='st'>Ожидаем запуск BIOS…</p>"
        "<a class='btn' href='/'>Открыть служебное меню</a></div>"
        "<script>"
        "var sec=0,st=document.getElementById('st');"
        "setTimeout(function poll(){"
        "sec+=2;if(st)st.textContent='Ожидаем BIOS ('+sec+' с)...';"
        "fetch('/api/status',{cache:'no-store'}).then(function(r){"
        "if(r.ok||r.status===401){window.location.replace('/');}"
        "else{setTimeout(poll,2000);}"
        "}).catch(function(){setTimeout(poll,2000);});"
        "},4000);"
        "</script></div></body></html>"
    );
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "text/html; charset=utf-8", html);

    pendingEnterBios = true;
    enterBiosAtMs = millis() + 800;
}

} // namespace

namespace AppWeb {

void start(const Calendar::LifeStats& initialStats,
           const Storage::LifeConfig& initialConfig,
           std::function<void(const Storage::LifeConfig&)> onConfigChanged,
           std::function<void()> onRefreshRequest,
           std::function<void()> onEnterBiosRequest) {
    currentStats = initialStats;
    currentConfig = initialConfig;
    configCallback = std::move(onConfigChanged);
    refreshCallback = std::move(onRefreshRequest);
    enterBiosCallback = std::move(onEnterBiosRequest);

    const String host = Storage::loadHostname();
    if (MDNS.begin(host.c_str())) {
        MDNS.addService("http", "tcp", 80);
        Serial.printf("APP: mDNS active -> http://%s.local\n", host.c_str());
    }

    server.on("/", HTTP_GET, handleRoot);
    server.on("/api/config", HTTP_GET, handleApiConfigGet);
    server.on("/api/config", HTTP_POST, handleApiConfigPost);
    server.on("/api/config/reset", HTTP_POST, handleApiConfigReset);
    server.on("/api/time", HTTP_POST, handleApiTime);
    server.on("/api/status", HTTP_GET, handleApiStatus);
    server.on("/api/github/check", HTTP_GET, handleApiGithubCheck);
    server.on("/api/host", HTTP_POST, handleApiHost);
    server.on("/api/password", HTTP_POST, handleApiPassword);
    server.on("/api/update/install", HTTP_POST, handleApiUpdateInstall);
    server.on("/refresh", HTTP_POST, handleRefresh);
    server.on("/enter-bios", HTTP_POST, handleEnterBios);
    static const char* kCollectHeaders[] = {"X-CSRF-Token", "Authorization"};
    server.collectHeaders(kCollectHeaders, 2);
    server.onNotFound([]() {
        server.sendHeader("Location", "/", true);
        server.send(302, "text/plain", "");
    });
    server.begin();
    Serial.printf("APP: Live Studio active -> http://%s\n", WiFi.localIP().toString().c_str());
}

void updateState(const Calendar::LifeStats& stats, const Storage::LifeConfig& cfg) {
    currentStats = stats;
    currentConfig = cfg;
}

unsigned long lastActivityMs() {
    return lastUserActivityMs;
}

void handleClient() {
    server.handleClient();
    if (pendingEnterBios && static_cast<long>(millis() - enterBiosAtMs) >= 0) {
        pendingEnterBios = false;
        if (enterBiosCallback) {
            enterBiosCallback();
        }
    }
}

} // namespace AppWeb
