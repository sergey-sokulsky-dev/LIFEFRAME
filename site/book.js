(() => {
  // Хранилище может быть недоступно — книга читается и без него.
  const get = k => { try { return localStorage.getItem(k); } catch (e) { return null; } };
  const set = (k, v) => { try { localStorage.setItem(k, v); } catch (e) { /* не запоминаем */ } };

  const theme = document.getElementById('theme');
  const paint = paper => {
    document.documentElement.dataset.theme = paper ? 'paper' : 'night';
    theme.textContent = paper ? 'Ночь' : 'Бумага';
    theme.setAttribute('aria-pressed', String(paper));
  };
  paint(get('lf-book-theme') === 'paper');
  theme.addEventListener('click', () => {
    const paper = document.documentElement.dataset.theme !== 'paper';
    paint(paper);
    set('lf-book-theme', paper ? 'paper' : 'night');
  });

  const chapters = [...document.querySelectorAll('.ch')];
  const cells = chapters.map(ch => {
    const c = document.createElement('i');
    c.style.setProperty('--c', ch.closest('.part').style.getPropertyValue('--c'));
    document.getElementById('cells').append(c);
    return c;
  });

  const resume = document.getElementById('resume');
  const last = get('lf-book-at');
  if (last && chapters.some(c => c.id === last)) { resume.href = '#' + last; resume.hidden = false; }

  // Текущая глава — последняя, чей заголовок поднялся выше трети окна.
  let current = -1, queued = false;
  const update = () => {
    queued = false;
    let i = -1;
    chapters.forEach((c, k) => { if (c.getBoundingClientRect().top < innerHeight / 3) i = k; });
    if (i === current) return;
    current = i;
    cells.forEach((c, k) => { c.className = k < i ? 'read' : k === i ? 'now' : ''; });
    document.getElementById('cells').setAttribute('aria-label', 'Глава ' + (i + 1) + ' из ' + chapters.length);
    if (i >= 0) set('lf-book-at', chapters[i].id);
  };
  addEventListener('scroll', () => { if (!queued) { queued = true; requestAnimationFrame(update); } }, { passive: true });
  update();

  const date = document.getElementById('you-date');
  const out = document.getElementById('you-out');
  date.addEventListener('input', () => {
    const [y, m, d] = date.value.split('-').map(Number);
    const now = new Date();
    const today = Date.UTC(now.getFullYear(), now.getMonth(), now.getDate());
    const ok = y >= 1900 && Date.UTC(y, m - 1, d) <= today;
    out.textContent = ok ? 'Вот ваши недели.' : 'Введите дату, и здесь появятся ваши недели.';
  });

  const boxes = [...document.querySelectorAll('.ritual input')];
  boxes.forEach(b => b.addEventListener('change', () => {
    document.getElementById('ritual-out').textContent = boxes.every(x => x.checked) ? 'Готово. Хорошей недели.' : '';
  }));

  // Обложка: недели подряд, красная клетка идёт за курсором.
  const weeks = document.querySelector('.weeks');
  if (weeks) {
    const g = weeks.getContext('2d');
    let hot = 60;
    const draw = () => {
      const w = weeks.clientWidth, k = Math.min(devicePixelRatio || 1, 2), cols = 32, step = w / cols, rows = 6;
      weeks.width = w * k; weeks.height = step * rows * k; g.setTransform(k, 0, 0, k, 0, 0);
      const style = getComputedStyle(document.documentElement);
      for (let i = 0; i <= hot; i++) {
        g.fillStyle = i === hot ? '#e0261c' : style.getPropertyValue('--ink').trim();
        g.fillRect((i % cols) * step, Math.floor(i / cols) * step, step * .74, step * .74);
      }
    };
    weeks.addEventListener('pointermove', e => {
      const r = weeks.getBoundingClientRect(), step = r.width / 32;
      hot = Math.min(191, Math.floor((e.clientY - r.top) / step) * 32 + Math.floor((e.clientX - r.left) / step));
      draw();
    });
    addEventListener('resize', draw);
    theme.addEventListener('click', draw);
    draw();
  }
})();
