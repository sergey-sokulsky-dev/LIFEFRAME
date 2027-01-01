(() => {
  const $ = s => document.querySelector(s);
  const INK = '#0e0e0d', PAPER = '#efeee8', RED = '#e0261c';
  const calm = matchMedia('(prefers-reduced-motion: reduce)');
  const clamp = (v, a, b) => Math.max(a, Math.min(b, v));
  const smooth = t => t * t * (3 - 2 * t);
  const between = (p, a, b) => smooth(clamp((p - a) / (b - a), 0, 1));
  const civil = (y, m, d) => Date.UTC(y, m - 1, d) / 864e5;
  const store = { get() { try { return JSON.parse(localStorage.getItem('lifeframe-v3')) || {}; } catch { return {}; } }, set(v) { try { localStorage.setItem('lifeframe-v3', JSON.stringify(v)); } catch {} } };

  /* состояние: одно на весь сайт */
  const saved = store.get();
  const state = { birth: '1996-10-25', ...saved };
  const now = new Date();
  const today = { y: now.getFullYear(), m: now.getMonth() + 1, d: now.getDate() };
  const td = civil(today.y, today.m, today.d);

  // та же арифметика, что в прошивке: 52 клетки на год жизни, от дня рождения
  const life = () => {
    const [by, bm, bd] = state.birth.split('-').map(Number);
    let age = today.y - by;
    if (today.m < bm || (today.m === bm && today.d < bd)) age--;
    age = Math.max(0, age);
    const since = Math.max(0, td - civil(by + age, bm, bd));
    const week = Math.min(51, Math.floor(since / 7));
    const lived = age * 52 + week;
    return { by, bm, bd, age, week, lived, day: (td + 3) % 7 };
  };
  let L = life();

  /* ---------- 1. мир из клеток ---------- */
  const world = $('#world'), ctx = world.getContext('2d');
  const section = $('#life'), intro = $('.intro'), tally = $('.tally');
  const says = [...document.querySelectorAll('.say')];
  let W = 0, H = 0, grid, born = performance.now(), flashAt = -1e9, visible = true, frame = 0;

  const layout = () => {
    const k = Math.min(devicePixelRatio || 1, 2);
    W = world.clientWidth; H = world.clientHeight;
    world.width = W * k; world.height = H * k; ctx.setTransform(k, 0, 0, k, 0, 0);
    const gut = parseFloat(getComputedStyle(intro).left) || 20;
    const top = intro.offsetTop + intro.offsetHeight + 22;
    const bottom = H - tally.offsetHeight - 38;
    // прожитые клетки идут подряд и занимают всё место
    const count = L.lived + 1, w = W - gut * 2, h = Math.max(1, bottom - top);
    let p = 40, cols, rows;
    for (;; p -= .25) {
      cols = Math.max(1, Math.floor(w / p)); rows = Math.ceil(count / cols);
      if (p <= 2 || rows * p <= h) break;
    }
    grid = { cols, px: p, py: p, x: (W - cols * p) / 2, y: top + Math.max(0, (h - rows * p) / 2) };
    draw();
  };
  // клетка i -> левый верхний угол в спокойном состоянии
  const home = i => [grid.x + (i % grid.cols) * grid.px, grid.y + Math.floor(i / grid.cols) * grid.py];
  const progress = () => calm.matches ? 0 : clamp(-section.getBoundingClientRect().top / Math.max(1, section.offsetHeight - H), 0, 1);

  function draw() {
    if (!grid) return;
    const t = performance.now(), p = progress();
    const appear = calm.matches ? 1 : clamp((t - born) / 2200, 0, 1);
    const zoom = between(p, .06, .56), split = between(p, .54, .72);
    const { px, py } = grid;
    const [hx, hy] = home(L.lived);
    const cx = hx + px / 2, cy = hy + py / 2;
    // камера летит в текущую неделю
    const target = Math.min(W * .84, H * .46) / (Math.min(px, py) * .74);
    const s = Math.pow(target, zoom);
    const ox = cx + (W / 2 - cx) * smooth(Math.min(1, zoom * 1.7)), oy = cy + (H / 2 - cy) * smooth(Math.min(1, zoom * 1.7));
    const size = Math.min(px, py) * .74;

    ctx.fillStyle = INK; ctx.fillRect(0, 0, W, H);
    const edge = smooth(appear) * (L.lived + 1);
    const rest = 1 - split; // соседние недели гаснут, пока открываются дни
    for (let i = 0; i < L.lived && i < edge; i++) {
      const [x, y] = home(i);
      const X = ox + (x + px / 2 - cx) * s, Y = oy + (y + py / 2 - cy) * s, n = size * s;
      if (X < -n || X > W + n || Y < -n || Y > H + n) continue;
      ctx.globalAlpha = rest;
      ctx.fillStyle = PAPER; ctx.fillRect(X - n / 2, Y - n / 2, n, n);
    }
    ctx.globalAlpha = 1;
    if (appear > .96) {
      const beat = calm.matches ? 0 : (Math.sin(t / 420) + 1) / 2;
      const n = size * s * (1 + (1 - zoom) * .5);
      if (zoom < .2) {
        ctx.strokeStyle = RED; ctx.lineWidth = 1.5; ctx.globalAlpha = (1 - zoom * 5) * (1 - beat);
        const r = n * (1.4 + beat * 2.6); ctx.strokeRect(ox - r / 2, oy - r / 2, r, r); ctx.globalAlpha = 1;
      }
      if (split <= 0) { ctx.fillStyle = RED; ctx.fillRect(ox - n / 2, oy - n / 2, n, n); }
      else {
        // неделя распадается на семь дней
        const narrow = W < 700, across = narrow ? 4 : 7, gap = narrow ? 10 : 16, drop = gap + 28;
        const lines = Math.ceil(7 / across);
        const room = says[1].offsetTop - 64; // место между шапкой и подписью
        const day = Math.max(24, Math.min((Math.min(W * .88, 1100) - gap * (across - 1)) / across, H * .17, (room - lines * drop) / lines));
        const names = ['вс', 'пн', 'вт', 'ср', 'чт', 'пт', 'сб'];
        const first = new Date(today.y, today.m - 1, today.d - L.day);
        for (let i = 0; i < 7; i++) {
          const row = Math.floor(i / across), inRow = row === lines - 1 ? 7 - across * row : across;
          const tx = W / 2 - (inRow * day + (inRow - 1) * gap) / 2 + (i % across) * (day + gap);
          const ty = 64 + (room - lines * (day + drop)) / 2 + row * (day + drop);
          const sx = ox - n / 2 + (i * n) / 7, sy = oy - n / 2;
          const X = sx + (tx - sx) * split, Y = sy + (ty - sy) * split, w = n / 7 + (day - n / 7) * split, h = n + (day - n) * split;
          // как на экране: прошедшие дни закрашены, сегодняшний красный целиком, остальные пустые
          const col = i === L.day ? RED : PAPER;
          ctx.globalAlpha = 1 - split; ctx.fillStyle = RED; ctx.fillRect(X, Y, w, h); // сплошная клетка уступает дням
          ctx.globalAlpha = split; ctx.fillStyle = col;
          if (i <= L.day) ctx.fillRect(X, Y, w, h);
          ctx.strokeStyle = col; ctx.lineWidth = 2; ctx.strokeRect(X + 1, Y + 1, w - 2, h - 2);
          ctx.globalAlpha = 1;
          if (split > .7) {
            ctx.globalAlpha = (split - .7) / .3; ctx.fillStyle = PAPER; ctx.textAlign = 'center';
            ctx.font = '700 14px system-ui,sans-serif';
            ctx.fillText(names[new Date(first.getFullYear(), first.getMonth(), first.getDate() + i).getDay()], X + w / 2, Y + h + 22);
            ctx.globalAlpha = 1;
          }
        }
      }
    }
    // перерисовка, как у настоящей электронной бумаги
    const f = (t - flashAt) / 500;
    if (f >= 0 && f < 1 && !calm.matches) {
      ctx.globalCompositeOperation = 'difference';
      ctx.globalAlpha = f < .4 ? 1 : (1 - f) / .6;
      ctx.fillStyle = PAPER; ctx.fillRect(0, grid.y - 8, W, H - grid.y + 8);
      ctx.globalAlpha = 1; ctx.globalCompositeOperation = 'source-over';
    }
    const fade = 1 - between(p, .02, .14);
    intro.style.opacity = tally.style.opacity = fade;
    intro.style.visibility = fade ? '' : 'hidden';
    says[0].style.opacity = between(p, .3, .38) * (1 - between(p, .48, .55));
    says[1].style.opacity = between(p, .72, .8) * (1 - between(p, .88, .93));
    says[2].style.opacity = between(p, .9, .96);
  }
  const loop = () => { draw(); frame = visible && !calm.matches ? requestAnimationFrame(loop) : 0; };
  new IntersectionObserver(([e]) => { visible = e.isIntersecting; if (visible && !frame) loop(); }).observe(section);
  addEventListener('resize', layout);

  /* ---------- 2. слова проявляются, как чернила ---------- */
  const words = [];
  for (const p of document.querySelectorAll('.why [data-ink]')) {
    const frag = document.createDocumentFragment();
    for (const node of p.childNodes) {
      const red = node.nodeName === 'EM';
      for (const part of node.textContent.split(/([ \n]+)/)) {
        if (!part) continue;
        if (!part.trim()) { frag.append(' '); continue; }
        const w = Object.assign(document.createElement('span'), { className: red ? 'w red' : 'w', textContent: part });
        words.push(w); frag.append(w);
      }
    }
    p.replaceChildren(frag);
  }

  /* ---------- 3. предмет на столе ---------- */
  const poster = $('#preview-canvas'), frameEl = $('.frame');
  const render = () => {
    drawPoster(poster, { by: L.by, bm: L.bm, bd: L.bd, dark: false }, today);
  };
  const counters = () => {
    world.setAttribute('aria-label', 'Сверху прожитое, снизу эта неделя. Клетка — это неделя, квадрат — это день.');
  };
  const update = relayout => {
    L = life(); store.set(state); counters();
    flashAt = performance.now();
    relayout ? layout() : draw();
    frameEl.classList.remove('flash'); void frameEl.offsetWidth; frameEl.classList.add('flash');
    setTimeout(render, calm.matches ? 0 : 210);
  };
  const dates = [...document.querySelectorAll('[data-birth]')];
  const max = `${today.y}-${String(today.m).padStart(2, '0')}-${String(today.d).padStart(2, '0')}`;
  for (const input of dates) {
    input.max = max; input.value = state.birth;
    input.addEventListener('change', () => {
      const v = input.value;
      if (!/^\d{4}-\d\d-\d\d$/.test(v) || v < '1900-01-01' || v > max) return;
      state.birth = v; dates.forEach(d => { d.value = v; }); update(true);
    });
  }
  if (matchMedia('(hover: hover)').matches && !calm.matches) {
    const wall = $('.wall');
    wall.addEventListener('pointermove', e => { const r = frameEl.getBoundingClientRect(); frameEl.style.setProperty('--ry', clamp((e.clientX - r.left - r.width / 2) / r.width, -1, 1) * 9 + 'deg'); frameEl.style.setProperty('--rx', clamp((r.top + r.height / 2 - e.clientY) / r.height, -1, 1) * 6 + 'deg'); });
    wall.addEventListener('pointerleave', () => { frameEl.style.setProperty('--rx', '0deg'); frameEl.style.setProperty('--ry', '0deg'); });
  }

  /* ---------- прокрутка ---------- */
  let queued = false;
  const onScroll = () => {
    if (queued) return;
    queued = true;
    requestAnimationFrame(() => {
      queued = false;
      $('.progress').style.transform = `scaleX(${scrollY / Math.max(1, document.documentElement.scrollHeight - innerHeight)})`;
      const why = $('.why').getBoundingClientRect();
      const on = Math.round(words.length * clamp((innerHeight * .82 - why.top) / (why.height - innerHeight * .25), 0, 1));
      words.forEach((w, i) => w.classList.toggle('on', i < on));
    });
  };
  addEventListener('scroll', onScroll, { passive: true });

  /* ---------- сборка, прошивка, помощь ---------- */
  $('#load-flasher').addEventListener('click', () => {
    const box = $('#flasher');
    if (!('serial' in navigator)) { box.innerHTML = '<p class="warn">Этот браузер не умеет прошивать по USB. Откройте страницу на компьютере в Chrome или Edge по адресу с https.</p>'; return; }
    box.innerHTML = '<p role="status">Загружаю инструмент прошивки…</p>';
    const t = document.createElement('script');
    t.type = 'module'; t.src = 'https://unpkg.com/esp-web-tools@10/dist/web/install-button.js?module';
    t.onload = () => { box.innerHTML = '<esp-web-install-button manifest="firmware/manifest.json"><button slot="activate" type="button">Прошить BIOS</button><span slot="unsupported">Откройте сайт в Chrome или Edge.</span><span slot="not-allowed">Для прошивки откройте сайт по HTTPS.</span></esp-web-install-button>'; };
    t.onerror = () => { box.innerHTML = '<p class="warn">Не удалось загрузить инструмент. Проверьте интернет и обновите страницу.</p>'; };
    document.head.append(t);
  });
  const ask = $('#ask'), topic = $('#ask-topic'), text = $('#ask-text'), status = $('#ask-status');
  ask.addEventListener('submit', e => {
    e.preventDefault();
    const q = new URLSearchParams({ title: `Помощь: ${topic.value}`, body: text.value });
    open(`https://github.com/sergey-sokulsky-dev/LIFEFRAME/issues/new?${q}`, '_blank', 'noopener');
    status.textContent = 'Черновик открыт в новой вкладке.';
  });
  $('#ask-copy').addEventListener('click', async () => {
    try { await navigator.clipboard.writeText(`${topic.value}\n\n${text.value}`); status.textContent = 'Текст скопирован.'; }
    catch { status.textContent = 'Не получилось скопировать. Выделите текст вручную.'; }
  });

  /* ---------- большое имя из клеток ---------- */
  const glyphs = { L: '10000 10000 10000 10000 10000 10000 11111', I: '111 010 010 010 010 010 111', F: '11111 10000 10000 11110 10000 10000 10000', E: '11111 10000 10000 11110 10000 10000 11111', R: '11110 10001 10001 11110 10100 10010 10001', A: '01110 10001 10001 11111 10001 10001 10001', M: '10001 11011 10101 10101 10001 10001 10001' };
  const mark = $('.mark'), mc = mark.getContext('2d'), name = 'LIFEFRAME';
  const cols = [...name].reduce((n, ch) => n + glyphs[ch].split(' ')[0].length + 1, -1);
  mark.width = cols * 20; mark.height = 7 * 20; mark.style.aspectRatio = `${cols}/7`;
  let x = 0;
  [...name].forEach((ch, k) => {
    const rows = glyphs[ch].split(' ');
    rows.forEach((row, y) => [...row].forEach((bit, i) => { if (bit === '1') { mc.fillStyle = k === name.length - 1 && y === 6 && i === 4 ? RED : PAPER; mc.fillRect((x + i) * 20 + 1, y * 20 + 1, 18, 18); } }));
    x += rows[0].length + 1;
  });

  counters(); layout(); render(); onScroll(); loop();
  document.fonts?.ready.then(() => { layout(); render(); });
})();
