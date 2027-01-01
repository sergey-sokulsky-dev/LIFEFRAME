#pragma once
// Общий стиль веб-страниц BIOS и Live Studio. Цвета совпадают с сайтом проекта.
#define LF_WEB_CSS R"css(
:root{--night:#0e0e0d;--panel:#0e0e0d;--line:#333331;--ink:#efeee8;--muted:#acaca7;--red:#e0261c}
*{box-sizing:border-box}
body{margin:0;padding:18px 14px 40px;background:var(--night) radial-gradient(900px 420px at 80% -10%,rgba(224,38,28,.22),transparent) no-repeat;color:var(--ink);font:15px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
.shell{max-width:980px;margin:0 auto}
.narrow{max-width:480px}
.hero{background:var(--red);color:#0e0e0d;border-radius:22px;padding:22px 24px;margin-bottom:16px}
.hero h1{margin:0;font-size:34px;line-height:1;font-weight:900;letter-spacing:-.01em}
.hero p{margin:8px 0 0;font-weight:600}
.cells{display:flex;gap:4px;margin-top:16px}
.cells i{flex:1;max-width:14px;aspect-ratio:1;border-radius:2px;border:1.5px solid #0e0e0d}
.cells i:nth-child(-n+9){background:#0e0e0d}
.cells i:nth-child(10){background:var(--ink);border-color:var(--ink)}
.card{background:var(--panel);border:1px solid var(--line);border-radius:18px;padding:20px;margin-bottom:14px}
.card h2{margin:0 0 4px;font-size:18px}
.sub{color:var(--muted);font-size:13px;margin:0 0 10px}
label{display:block;font-size:13px;font-weight:700;margin:14px 0 6px}
input[type=text],input[type=date],input[type=password],input:not([type]),select,input[type=file]{width:100%;padding:11px 12px;border-radius:12px;border:1px solid var(--line);background:var(--night);color:var(--ink);font:inherit;color-scheme:dark}
input[type=range]{width:100%;accent-color:var(--ink)}
input:focus-visible,select:focus-visible,button:focus-visible,.btn:focus-visible{outline:3px solid var(--ink);outline-offset:2px}
button,.btn{display:block;width:100%;margin-top:14px;padding:13px;border:0;border-radius:12px;background:var(--ink);color:#0e0e0d;font:800 15px system-ui,sans-serif;text-align:center;text-decoration:none;cursor:pointer}
button:disabled{opacity:.55;cursor:wait}
.btn-sec{background:#2f2f2d;color:var(--ink)}
.btn-red,.btn-danger{background:var(--red);color:#0e0e0d}
.tiles{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.tile{border-radius:14px;padding:12px 14px;background:#2a2a28;min-width:0}
.tile span{display:block;font-size:12px;font-weight:700;opacity:.75}
.tile strong{display:block;font-size:18px;font-weight:900;overflow-wrap:anywhere}
.tile.wide{grid-column:1/-1}
.tile.red{background:var(--red);color:#0e0e0d}
.tile.lime{background:var(--ink);color:#0e0e0d}
.tile.cyan{background:var(--ink);color:#0e0e0d}
.tile.paper{background:var(--ink);color:#0e0e0d}
.err{background:#0e0e0d;border:1px solid var(--red);border-radius:12px;padding:11px 14px;margin-bottom:14px}
.nets{max-height:220px;overflow-y:auto;border:1px solid var(--line);border-radius:12px}
.net{display:flex;justify-content:space-between;width:100%;margin:0;padding:11px 14px;border-radius:0;border-bottom:1px solid var(--line);background:transparent;color:var(--ink);font-weight:600;cursor:pointer}
.rssi{color:var(--muted);font-weight:500;font-size:12px}
.step{display:inline-grid;place-items:center;width:26px;height:26px;margin-right:8px;border-radius:50%;background:var(--ink);color:var(--night);font-size:13px;font-weight:900}
)css"

// Второй слой стиля: добавляется после стилей страницы.
#define LF_WEB_SKIN R"css(
/* Оформление «бумага и чернила»: подключается последним в Live Studio и BIOS. */
body{background:#0e0e0d;letter-spacing:.002em}
.topbar{background:#0e0e0d;color:var(--ink);border:1px solid var(--line);border-radius:16px;flex-wrap:wrap;position:relative}
.topbar-brand h1{display:flex;align-items:center;gap:10px;font-size:22px;letter-spacing:.06em}
.topbar-brand h1::before{content:'';width:18px;height:18px;border-radius:4px;background:var(--red)}
.ico,.pw-eye{filter:grayscale(1)}
.topbar-brand h1::after{content:'Public Beta';white-space:nowrap;font-size:10px;letter-spacing:0;padding:4px 8px 4px 9px;border-radius:20px;border:1px solid var(--red);color:var(--red);line-height:1}
.topbar-meta{color:var(--muted);font-weight:600}
.online-dot{background:#efeee8;box-shadow:0 0 0 3px rgba(239,238,232,.18)}
.btn-top-save{background:#2f2f2d;color:var(--ink)}
.btn-top-save.dirty{background:var(--red);color:#0e0e0d;box-shadow:none}
.btn-top-boot{background:#2f2f2d;color:var(--ink)}
.card{background:#0e0e0d;border-color:#2b2b29;border-radius:14px}
.card h2{font-size:19px;letter-spacing:-.01em;margin-bottom:8px}
input[type=text],input[type=date],input[type=password],input:not([type]),select{border-radius:8px;border-color:#3b3b39}
input:focus,select:focus{border-color:var(--ink);outline:0}
/* своя стрелка списка: с отступом от края, одинаково во всех браузерах */
select{-webkit-appearance:none;appearance:none;padding-right:38px;text-overflow:ellipsis;cursor:pointer;background-image:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='12' height='8' fill='none' stroke='%23a9abb5' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'%3E%3Cpath d='M1.5 1.5 6 6l4.5-4.5'/%3E%3C/svg%3E");background-repeat:no-repeat;background-position:right 14px center}
button,.btn{border-radius:8px;background:var(--ink);color:#0e0e0d;transition:filter .15s,transform .08s}
button:active,.btn:active{transform:translateY(1px)}
.btn-sec,.stage-tools button,.m-nav button{background:#2b2b29;color:var(--ink)}
.btn-red,.btn-danger{background:var(--red);color:#0e0e0d}
#btn-save{background:var(--red);color:#0e0e0d}
.btn-mini{background:#3c3c3a;color:var(--ink)}
.chk{border-radius:8px}
.tiles{gap:8px}
.tile,.tile.red,.tile.lime,.tile.cyan,.tile.paper{background:#0e0e0d;color:var(--ink);border-radius:8px;border-left:3px solid #41413f}
.tile span{opacity:1;color:var(--muted)}
.tile.red{border-left-color:var(--red)}.tile.lime{border-left-color:var(--ink)}.tile.cyan{border-left-color:var(--ink)}.tile.paper{border-left-color:var(--ink)}
.step{border-radius:6px;background:var(--red);color:#0e0e0d}
.hero{background:#0e0e0d;color:var(--ink);border:1px solid var(--line);border-top:4px solid var(--red);border-radius:14px}
.epd-frame{border-radius:12px;background:linear-gradient(145deg,#30302e,#0e0e0d 45%);padding:12px}
.dropzone{border-radius:10px}
@media(max-width:899px){
  .m-nav{gap:4px;background:rgba(14,14,13,.95)}
  .m-nav button{background:transparent;color:var(--muted);min-height:48px;justify-content:center;font-size:12px}
  .m-nav button .ico{display:none}
  .m-nav button::before{content:'';width:10px;height:10px;border-radius:2px;background:#41413f}
  .m-nav button[aria-selected="true"]{background:#0e0e0d;color:var(--ink)}
  .m-nav button[aria-selected="true"]::before{background:var(--red)}
}
/* «Плакат»: тот же язык, что на сайте — прямые углы, крупный шрифт, чёрный, белый, красный */
body{background:#0e0e0d;font-family:Inter,-apple-system,BlinkMacSystemFont,"Segoe UI",sans-serif}
.topbar{border:0;border-radius:0;background:#0e0e0d;padding-bottom:8px}
.topbar-brand h1{font-size:26px;font-weight:900;letter-spacing:-.02em}
.topbar-brand h1::before{border-radius:0;background:var(--red);width:16px;height:16px}
.topbar-brand h1::after{border-color:#efeee8;color:#efeee8}
.hero{border:0;border-radius:0;background:#e0261c;color:#efeee8;padding:28px 22px}
.hero h1{font-size:clamp(40px,11vw,60px);letter-spacing:-.06em;line-height:.9}
.hero .cells i{border-radius:0;border-color:#efeee8}
.hero .cells i:nth-child(-n+9){background:#efeee8}
.hero .cells i:nth-child(10){background:#0e0e0d;border-color:#0e0e0d}
.card{border:0;border-top:3px solid #efeee8;border-radius:0;background:transparent;padding:18px 2px 22px;margin-bottom:10px}
.card h2{font-size:26px;font-weight:880;letter-spacing:-.045em;line-height:1.05}
label{font-size:14px}
input[type=text],input[type=date],input[type=password],input:not([type]),select,input[type=file]{border:0;border-bottom:2px solid #efeee8;border-radius:0;background-color:#0e0e0d;padding-left:2px;font-size:17px;font-weight:700}
select{padding-right:38px}
input:focus,select:focus{border-color:#e0261c}
button,.btn,.btn-sec,.btn-mini,.btn-top-save,.btn-top-boot,.stage-tools button{border-radius:0;font-weight:800}
.btn-sec,.btn-top-boot,.stage-tools button,.btn-mini{background:transparent;color:#efeee8;box-shadow:inset 0 0 0 2px #efeee8}
.chk,.dropzone,.nets,.err,.acc{border-radius:0}
.topbar [hidden]{display:none}
.chk input{accent-color:#e0261c}
.tile,.tile.red,.tile.lime,.tile.cyan,.tile.paper{border-radius:0;border-left:0;border-top:2px solid #41413f;background:transparent;padding:10px 0}
.tile.red{border-top-color:#e0261c}.tile.lime,.tile.cyan,.tile.paper{border-top-color:#efeee8}
.tile strong{font-size:24px;letter-spacing:-.04em}
.step{border-radius:0}
.online-dot{border-radius:0}
/* превью в корпусе настоящих пропорций: 121,8 × 187,1 мм, рамка 11,8 мм */
.epd-frame{position:relative;display:block;width:100%;max-width:447px;margin:0 auto;aspect-ratio:1218/1871;padding:0;border-radius:0;background:#1b1b1a;box-shadow:0 30px 50px -20px #000}
.epd-frame canvas{position:absolute;left:9.69%;top:6.31%;width:80.62%;height:87.39%;max-width:none;border-radius:0}
@media(max-width:899px){.epd-frame{max-width:min(360px,86vw)}}
button,.btn{transition:background-color .15s,color .15s,box-shadow .15s,transform .08s}
button:hover:not(:disabled),.btn:hover{background:#e0261c;color:#efeee8;box-shadow:inset 0 0 0 2px #e0261c}
.btn-red:hover:not(:disabled),.btn-danger:hover:not(:disabled),.btn-top-save.dirty:hover:not(:disabled){background:#efeee8;color:#0e0e0d;box-shadow:inset 0 0 0 2px #efeee8}
.m-nav button:hover:not(:disabled){box-shadow:none}
.net{border-radius:0}.net:hover{background:#e0261c}
)css"

// Памятка для владельца: одна и та же в BIOS и в Live Studio, простыми словами.
#define LF_WEB_MEMO \
    "<details class='acc' open><summary>Что показывает экран</summary><div class='acc-body'>" \
    "<strong>Сверху прожитое, снизу эта неделя.</strong> Клетка — это неделя, квадрат — это день. " \
    "Красное — это сейчас: на сетке эта неделя, внизу этот день." \
    "</div></details>" \
    "<details class='acc'><summary>Зачем этот экран</summary><div class='acc-body'>" \
    "<strong>Вы не тратите жизнь, вы её пишете.</strong><br>Экран знает только время, а смысл знаете только вы.<br><br>" \
    "Чёрное уже высохло: его можно помнить, но не переписать. Красное ещё свежее: здесь можно что-то изменить. " \
    "Белое это чистый лист, конец которого никто не знает.<br><br>" \
    "Пока эта неделя красная у вас, она красная и у тех, кого вы любите." \
    "</div></details>" \
    "<details class='acc'><summary>Нужно ли что-то делать</summary><div class='acc-body'>" \
    "Нет. Экран меняется сам, обновления приходят сами. От аккумулятора иногда нужна только зарядка." \
    "</div></details>" \
    "<details class='acc'><summary>Как обновляется устройство</summary><div class='acc-body'>" \
    "Само. Новая версия приложения или BIOS сначала проходит пробный запуск, а если не справилась, остаётся прежняя. " \
    "Обновить сразу можно кнопкой «Проверить обновления». Пока идёт обновление, не отключайте питание." \
    "</div></details>" \
    "<details class='acc'><summary>На экране «Зарядите»</summary><div class='acc-body'>" \
    "Аккумулятор почти пуст. Подключите кабель USB-C: календарь вернётся сам, обычно за пару минут." \
    "</div></details>" \
    "<details class='acc'><summary>Сменили роутер или пароль Wi-Fi</summary><div class='acc-body'>" \
    "1. Выключите и снова включите питание.<br>2. Подождите около 4 минут: на экране появится QR-код.<br>" \
    "3. Отсканируйте его телефоном и введите новый Wi-Fi и пароль устройства." \
    "</div></details>" \
    "<details class='acc'><summary>Забыли пароль устройства</summary><div class='acc-body'>" \
    "1. Выключите роутер.<br>2. Выключите и включите питание устройства.<br>" \
    "3. Когда появится QR-код, включите роутер, отсканируйте код и придумайте новый пароль." \
    "</div></details>" \
    "<details class='acc'><summary>Цвета бледные или экран пустой</summary><div class='acc-body'>" \
    "Проверьте, что питание подключено, и подождите минуту. Если собирали сами, " \
    "оба переключателя на плате (<strong>S1</strong> и <strong>S2</strong>) должны стоять в положении <strong>ON</strong>." \
    "</div></details>"
