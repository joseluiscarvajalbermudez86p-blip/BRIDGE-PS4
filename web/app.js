'use strict';
const $ = id => document.getElementById(id);
let token = null, timer = null;
try { token = sessionStorage.getItem('token'); } catch (e) {}

function setToken(t) {
  token = t;
  try { t ? sessionStorage.setItem('token', t) : sessionStorage.removeItem('token'); } catch (e) {}
}

function show() {
  $('pair').hidden = !!token;
  $('panel').hidden = !token;
  clearTimeout(timer);
  if (token) { refresh(); tab(current); }
}

async function api(path, options = {}) {
  options.headers = token ? { Authorization: 'Bearer ' + token } : {};
  options.signal = AbortSignal.timeout ? AbortSignal.timeout(20000) : undefined;
  const res = await fetch(path, options);
  if (res.status === 401 && token) { setToken(null); show(); }
  if (!res.ok) throw new Error((await res.json()).error);
  return res.json();
}

function item(list, text) {
  const li = document.createElement('li');
  li.textContent = text;
  list.appendChild(li);
}

async function refresh() {
  try {
    const s = await api('/api/status');
    const stats = [['Firmware', s.firmware || 'No disponible'], ['Dirección IP', s.ip + ':' + s.port],
      ['Servidor activo', Math.floor(s.uptime / 60) + ' min'], ['Sesiones', s.sessions]];
    $('stats').replaceChildren(...stats.map(([k, v]) => {
      const d = document.createElement('div'), h = document.createElement('h2'), b = document.createElement('strong');
      d.className = 'card'; h.textContent = k; b.textContent = v; d.append(h, b);
      return d;
    }));
    const log = await api('/api/log');
    $('log').replaceChildren();
    log.lines.slice(-10).reverse().forEach(l => item($('log'), l));
    if (current === 'files') await jobs();
    $('state').textContent = '● Conectado';
    $('state').className = '';
  } catch (e) {
    $('state').textContent = '● Sin conexión con la PS4';
    $('state').className = 'off';
  }
  if (token) { clearTimeout(timer); timer = setTimeout(refresh, 3000); }
}

$('pair').onsubmit = async e => {
  e.preventDefault();
  $('msg').textContent = '';
  try {
    const r = await api('/api/pair', { method: 'POST', body: JSON.stringify({ pin: $('pin').value }) });
    setToken(r.token);
    $('pin').value = '';
    show();
  } catch (err) {
    $('msg').textContent = err.message === 'wrong_pin' ? 'PIN incorrecto.' :
      err.message === 'locked' ? 'Demasiados intentos. Espera 30 segundos y usa el PIN nuevo.' :
      'No se pudo conectar.';
  }
};

$('probe').onclick = async () => {
  try {
    const r = await api('/api/probe');
    $('folders').replaceChildren();
    r.folders.forEach(f => item($('folders'), (f.readable ? '✅ ' : '⛔ ') + f.path));
  } catch (e) {}
};

// ---- Pestañas, archivos, PKG, galería y red
let current = 'home', roots = [], cwd = '', clip = null, entries = [], uploading = false;
const pending = [];
const q = o => new URLSearchParams(o).toString().replace(/\+/g, '%20');
const size = n => n < 1024 ? n + ' B' : n < 1048576 ? (n / 1024).toFixed(1) + ' KB' :
  n < 1073741824 ? (n / 1048576).toFixed(1) + ' MB' : (n / 1073741824).toFixed(2) + ' GB';
const ERRORS = { exists: 'Ya existe algo con ese nombre.', forbidden: 'No está permitido en esta carpeta.',
  not_empty: 'La carpeta no está vacía.', not_found: 'No se encontró.', queue_full: 'La cola está llena.',
  busy: 'Ese archivo ya se está recibiendo.', io: 'La PS4 no pudo hacer la operación.' };
const writable = () => roots.some(r => r.writable && (cwd === r.path || cwd.startsWith(r.path + '/')));

function el(tag, props = {}, ...kids) {
  const e = Object.assign(document.createElement(tag), props);
  e.append(...kids);
  return e;
}
const btn = (text, onclick) => el('button', { type: 'button', textContent: text, onclick });

async function tab(name) {
  current = name;
  for (const b of document.querySelectorAll('nav button')) {
    b.classList.toggle('on', b.dataset.tab === name);
    $('tab-' + b.dataset.tab).hidden = b.dataset.tab !== name;
  }
  if (name === 'home') return;
  try {
    if (name === 'net') return await network();
    if (!roots.length) {
      roots = (await api('/api/roots')).roots;
      $('root').replaceChildren(...roots.map(r => el('option', { value: r.path, textContent: r.path })));
      cwd = roots.length ? roots[0].path : '';
    }
    if (!cwd) { $('path').textContent = 'La consola no permite abrir ninguna carpeta.'; return; }
    if (name === 'files') await browse();
    if (name === 'pkg') await packages();
    if (name === 'media') await gallery();
  } catch (e) {}
}

async function act(route, params) {
  try { await api('/api/' + route + '?' + q(params), { method: 'POST' }); }
  catch (e) { alert(ERRORS[e.message] || 'No se pudo completar.'); }
  await browse();
}

async function download(path) {
  try {
    const r = await api('/api/ticket?' + q({ path }), { method: 'POST' });
    el('a', { href: r.url, download: path.split('/').pop() }).click();
  } catch (e) { alert('No se pudo descargar.'); }
}

async function browse(search) {
  if (!cwd) return;
  $('path').textContent = cwd;
  $('uploadbox').hidden = !writable();
  $('newdir').hidden = !writable();
  try {
    entries = (await api(search ? '/api/search?' + q({ path: cwd, q: search }) : '/api/files?' + q({ path: cwd }))).entries;
  } catch (e) { entries = []; }
  render();
  clipboard();
}

function render() {
  const key = $('sort').value;
  entries.sort((a, b) => b.dir - a.dir || (key === 'name' ? a.name.localeCompare(b.name) : b[key] - a[key]));
  $('total').textContent = entries.length + ' elementos · ' + size(entries.reduce((s, e) => s + e.size, 0)) + ' en archivos';
  $('list').replaceChildren(...entries.map(e => {
    const name = el('span', { className: 'name', textContent: (e.dir ? '📁 ' : '📄 ') + e.name });
    const info = el('small', { textContent: (e.dir ? 'Carpeta' : size(e.size)) + ' · ' + new Date(e.time * 1000).toLocaleString() });
    const li = el('li', {}, name, info);
    name.onclick = () => { if (e.dir) { cwd = e.path; $('q').value = ''; browse(); } };
    if (!e.dir) li.append(btn('Descargar', () => download(e.path)), btn('Copiar', () => { clip = { path: e.path, name: e.name, move: false }; clipboard(); }));
    if (writable()) li.append(
      btn('Mover', () => { clip = { path: e.path, name: e.name, move: true }; clipboard(); }),
      btn('Renombrar', () => {
        const n = prompt('Nombre nuevo', e.name);
        if (n && n !== e.name && !n.includes('/')) act('move', { path: e.path, to: e.path.slice(0, -e.name.length) + n });
      }),
      btn('Borrar', () => { if (confirm('¿Borrar "' + e.name + '"? No se puede deshacer.')) act('delete', { path: e.path }); }));
    return li;
  }));
}

function clipboard() {
  $('clip').hidden = !clip;
  if (!clip) return;
  const paste = btn('Pegar aquí', async () => {
    const c = clip; clip = null;
    await act(c.move ? 'move' : 'copy', { path: c.path, to: cwd + '/' + c.name });
  });
  paste.hidden = !writable();
  $('clip').replaceChildren((clip.move ? 'Mover: ' : 'Copiar: ') + clip.name + ' ', paste, btn('Cancelar', () => { clip = null; clipboard(); }));
}

async function jobs() {
  const r = await api('/api/jobs');
  $('jobs').replaceChildren(...r.jobs.map(j => el('li', {}, j.to + ' · ' + j.state,
    el('progress', { max: j.total || 1, value: j.done }))));
}

// Cola de subidas: una a la vez y reanudando lo que ya llegó
async function pump() {
  if (uploading || !pending.length) return;
  uploading = true;
  const { file, path, li } = pending.shift();
  const label = li.firstChild, bar = li.lastChild;
  try {
    const offset = (await api('/api/upload?' + q({ path }))).offset;
    const from = offset <= file.size ? offset : 0;
    await new Promise((ok, fail) => {
      const x = new XMLHttpRequest(), start = Date.now();
      x.open('POST', '/api/upload?' + q({ path, offset: from }));
      x.setRequestHeader('Authorization', 'Bearer ' + token);
      x.upload.onprogress = ev => {
        const sent = from + ev.loaded, speed = ev.loaded / ((Date.now() - start) / 1000 || 1);
        bar.value = sent;
        label.textContent = file.name + ' · ' + size(sent) + ' de ' + size(file.size) + ' · ' + size(Math.round(speed)) + '/s';
      };
      x.onload = () => x.status === 200 ? ok() : fail(new Error(JSON.parse(x.responseText).error));
      x.onerror = () => fail(new Error('network'));
      x.send(file.slice(from));
    });
    bar.value = file.size;
    label.textContent = file.name + ' · listo';
  } catch (e) {
    label.textContent = file.name + ' · ' + (ERRORS[e.message] || 'Se cortó. Vuelve a elegir el archivo para continuar.');
  }
  uploading = false;
  if (current === 'files') await browse();
  pump();
}

async function packages() {
  const list = (await api('/api/search?' + q({ path: cwd, ext: '.pkg' }))).entries;
  $('pkgs').replaceChildren(...list.map(e => {
    const info = el('small', { textContent: size(e.size) + ' · ' + e.path });
    const title = el('strong', { textContent: e.name });
    api('/api/pkginfo?' + q({ path: e.path })).then(i => {
      title.textContent = i.title || e.name;
      info.textContent = [i.titleId, i.version, size(e.size), e.path].filter(Boolean).join(' · ');
    }).catch(() => {});
    return el('li', {}, title, info, btn('Descargar', () => download(e.path)),
      btn('Copiar', () => { clip = { path: e.path, name: e.name, move: false }; tab('files'); }));
  }));
  if (!list.length) $('pkgs').append(el('li', { textContent: 'No hay archivos PKG aquí.' }));
}

async function gallery() {
  const found = [];
  for (const ext of ['.png', '.jpg', '.jpeg'])
    found.push(...(await api('/api/search?' + q({ path: cwd, ext }))).entries);
  found.sort((a, b) => b.time - a.time);
  $('gallery').replaceChildren();
  if (!found.length) $('gallery').textContent = 'No hay imágenes aquí.';
  // De una en una: la consola atiende pocas conexiones a la vez
  for (const e of found.slice(0, 40)) {
    if (current !== 'media') return;
    const r = await api('/api/ticket?' + q({ path: e.path }), { method: 'POST' });
    const img = el('img', { alt: e.name, title: e.name + ' · ' + size(e.size), onclick: () => download(e.path) });
    $('gallery').append(img);
    await new Promise(done => { img.onload = img.onerror = done; img.src = r.url; });
  }
}

async function network() {
  const n = await api('/api/network');
  const rows = [['IP', n.ip], ['Máscara', n.mask], ['Puerta de enlace', n.gateway], ['Conexión', n.wifi ? 'Wi-Fi' : 'Cable']];
  if (n.wifi) rows.push(['Red', n.ssid], ['Señal', n.signal < 0 ? '' : n.signal + '%']);
  $('netinfo').replaceChildren(...rows.map(([k, v]) => el('li', { textContent: k + ': ' + (v || 'No disponible') })));
}

async function speedTest() {
  $('test').disabled = true;
  $('results').replaceChildren(el('li', { textContent: 'Midiendo...' }));
  const auth = { Authorization: 'Bearer ' + token };
  try {
    const times = [];
    for (let i = 0; i < 5; i++) { const t = performance.now(); await api('/api/ping'); times.push(performance.now() - t); }
    let t = performance.now();
    const down = await (await fetch('/api/speed', { headers: auth })).arrayBuffer();
    const d = down.byteLength / ((performance.now() - t) / 1000);
    t = performance.now();
    const up = await fetch('/api/sink', { method: 'POST', headers: auth, body: new Uint8Array(4 << 20) });
    if (!up.ok) throw new Error();
    const u = (4 << 20) / ((performance.now() - t) / 1000);
    $('results').replaceChildren(
      el('li', { textContent: 'Latencia: ' + Math.round(times.sort((a, b) => a - b)[2]) + ' ms' }),
      el('li', { textContent: 'PS4 → este equipo: ' + size(Math.round(d)) + '/s' }),
      el('li', { textContent: 'Este equipo → PS4: ' + size(Math.round(u)) + '/s' }),
      el('li', { textContent: 'Es la velocidad de tu red local, no la de internet.' }));
  } catch (e) { $('results').replaceChildren(el('li', { textContent: 'No se pudo medir.' })); }
  $('test').disabled = false;
}

document.querySelectorAll('nav button').forEach(b => b.onclick = () => tab(b.dataset.tab));
$('root').onchange = () => { cwd = $('root').value; browse(); };
$('up').onclick = () => { if (!roots.some(r => r.path === cwd)) { cwd = cwd.slice(0, cwd.lastIndexOf('/')); browse(); } };
$('newdir').onclick = () => { const n = prompt('Nombre de la carpeta'); if (n && !n.includes('/')) act('mkdir', { path: cwd + '/' + n }); };
$('q').onchange = () => browse($('q').value);
$('sort').onchange = render;
$('test').onclick = speedTest;
$('upload').onchange = () => {
  for (const file of $('upload').files) {
    const li = el('li', {}, el('span', { textContent: file.name + ' · en cola' }), el('progress', { max: file.size || 1, value: 0 }));
    $('queue').append(li);
    pending.push({ file, path: cwd + '/' + file.name, li });
  }
  $('upload').value = '';
  pump();
};

$('logout').onclick = async () => {
  try { await api('/api/logout', { method: 'POST' }); } catch (e) {}
  setToken(null);
  show();
};

show();
