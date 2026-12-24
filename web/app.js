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
  if (token) refresh();
}

async function api(path, options = {}) {
  options.headers = token ? { Authorization: 'Bearer ' + token } : {};
  options.signal = AbortSignal.timeout ? AbortSignal.timeout(6000) : undefined;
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

$('logout').onclick = async () => {
  try { await api('/api/logout', { method: 'POST' }); } catch (e) {}
  setToken(null);
  show();
};

show();
