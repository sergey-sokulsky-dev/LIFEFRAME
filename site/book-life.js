// Книга: прожитое в клетках по введённой дате, время чтения, размер шрифта и стрелки ← →.
(() => {
  const root = document.documentElement;
  const get = k => { try { return localStorage.getItem(k); } catch (e) { return null; } };
  const set = (k, v) => { try { localStorage.setItem(k, v); } catch (e) { /* не запоминаем */ } };
  const chapters = [...document.querySelectorAll('.ch')];

  chapters.forEach(ch => {
    const words = ch.textContent.trim().split(/\s+/).length;
    const note = document.createElement('p');
    note.className = 'ch-time';
    note.textContent = Math.max(1, Math.round(words / 170)) + ' мин чтения';
    ch.querySelector('h3').after(note);
  });

  const size = document.createElement('button');
  size.type = 'button';
  size.textContent = 'Аа';
  size.title = 'Размер текста';
  const big = on => { root.dataset.big = on ? '1' : ''; size.setAttribute('aria-pressed', String(on)); };
  size.setAttribute('aria-label', 'Аа, крупный текст');
  big(get('lf-book-big') === '1');
  size.addEventListener('click', () => { const on = root.dataset.big !== '1'; big(on); set('lf-book-big', on ? '1' : '0'); });
  const theme = document.getElementById('theme');
  if (theme) theme.before(size);

  addEventListener('keydown', e => {
    if ((e.key !== 'ArrowLeft' && e.key !== 'ArrowRight') || e.altKey || e.metaKey || e.ctrlKey || e.target.closest('input,textarea,select')) return;
    let i = -1;
    chapters.forEach((c, k) => { if (c.getBoundingClientRect().top < innerHeight / 3) i = k; });
    const next = chapters[Math.min(chapters.length - 1, Math.max(0, i + (e.key === 'ArrowRight' ? 1 : -1)))];
    if (next) { e.preventDefault(); next.scrollIntoView(); }
  });

  const date = document.getElementById('you-date');
  const box = document.getElementById('you');
  if (!date || !box) return;
  const cv = document.createElement('canvas');
  cv.className = 'life';
  cv.hidden = true;
  cv.setAttribute('role', 'img');
  const tip = document.createElement('p');
  tip.className = 'life-tip';
  tip.hidden = true;
  box.append(cv, tip);
  const g = cv.getContext('2d');
  if (!g) return;
  let lived = 0, raf = 0, step = 0;

  const draw = (shown) => {
    const w = cv.clientWidth, dpr = Math.min(devicePixelRatio || 1, 2);
    // тот же подбор клеток, что на экране: подряд, без разбивки на годы
    let pitch = 32, cols = 14, rows = 1;
    for (;; pitch--) {
      const gap = Math.max(2, Math.floor((pitch * 28 + 50) / 100));
      cols = Math.floor(448 / pitch);
      rows = Math.ceil((lived + 1) / cols);
      if (pitch <= 4 || rows * pitch - gap <= 662) break;
    }
    step = w / cols;
    cv.width = w * dpr; cv.height = step * rows * dpr;
    cv.style.height = step * rows + 'px';
    g.setTransform(dpr, 0, 0, dpr, 0, 0);
    const ink = getComputedStyle(root).getPropertyValue('--ink').trim();
    for (let i = 0; i <= Math.min(shown, lived); i++) {
      const x = (i % cols) * step, y = Math.floor(i / cols) * step, s = step * .72;
      if (i === lived) { g.fillStyle = '#e0261c'; g.fillRect(x - step * .2, y - step * .2, step * 1.15, step * 1.15); }
      else { g.fillStyle = ink; g.fillRect(x, y, s, s); }
    }
  };
  const show = () => {
    cancelAnimationFrame(raf);
    const [y, m, d] = date.value.split('-').map(Number);
    const now = new Date();
    const today = Date.UTC(now.getFullYear(), now.getMonth(), now.getDate());
    if (!y || y < 1900 || Date.UTC(y, m - 1, d) > today) { cv.hidden = tip.hidden = true; return; }
    let age = now.getFullYear() - y;
    if (now.getMonth() + 1 < m || (now.getMonth() + 1 === m && now.getDate() < d)) age--;
    const week = Math.min(51, Math.floor((today - Date.UTC(y + age, m - 1, d)) / 6048e5));
    lived = age * 52 + week;
    cv.hidden = tip.hidden = false;
    const text = 'Ваша жизнь в клетках: клетка — это неделя.';
    tip.textContent = text;
    cv.setAttribute('aria-label', text);
    cv.dataset.text = text;
    if (matchMedia('(prefers-reduced-motion: reduce)').matches) return draw(lived);
    const t0 = performance.now();
    const tick = t => {
      const k = Math.min(1, (t - t0) / 1600);
      draw(Math.round(lived * (1 - (1 - k) ** 3)));
      if (k < 1) raf = requestAnimationFrame(tick);
    };
    raf = requestAnimationFrame(tick);
  };
  date.addEventListener('input', show);
  const redraw = () => { if (!cv.hidden) { cancelAnimationFrame(raf); draw(lived); } };
  addEventListener('resize', redraw);
  if (theme) theme.addEventListener('click', () => requestAnimationFrame(redraw));
})();
