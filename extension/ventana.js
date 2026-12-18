// Not Meow: the little window behind the toolbar button.
'use strict';
let estado = null, sitios = [];
const $ = id => document.getElementById(id);

function hora(seg) {
  const d = new Date(seg * 1000);
  return `${d.getHours()}:${String(d.getMinutes()).padStart(2, '0')}`;
}
function tapando() { return !!(estado && estado.conectado && estado.app && estado.bloquea); }

function pintar() {
  const tx = NM.TEXTOS[NM.idioma(estado)];
  document.documentElement.lang = NM.idioma(estado);
  const c = $('conexion'), a = $('ahora');
  c.className = ''; a.textContent = '';
  if (!estado || !estado.conectado) { c.className = 'mal'; c.textContent = tx.sinHost; }
  else if (!estado.app) { c.className = 'mal'; c.textContent = tx.sinApp; }
  else {
    c.className = 'bien'; c.textContent = tx.conectada;
    if (estado.bloquea) a.textContent = tx.tapando(estado.pendientes || 0);
    else if (estado.pausa_hasta) a.textContent = tx.pausa(hora(estado.pausa_hasta));
    else if (estado.en_horario === false) a.textContent = tx.fuera;
    else a.textContent = tx.libre;
  }
  $('t-sitios').textContent = tx.sitios;
  $('t-sugeridos').textContent = tx.sugeridos;
  $('agregar').textContent = tx.agregar;
  $('campo').placeholder = tx.ejemplo;
  const lista = $('lista'); lista.textContent = '';
  if (!sitios.length) { const li = document.createElement('li'); li.className = 'vacio'; li.textContent = tx.ninguno; lista.appendChild(li); }
  for (const s of sitios) {
    const li = document.createElement('li');
    const nombre = document.createElement('span'); nombre.textContent = s;
    const b = document.createElement('button'); b.className = 'quitar'; b.textContent = tx.quitar; b.disabled = tapando();
    b.addEventListener('click', () => guardar(sitios.filter(x => x !== s)));
    li.append(nombre, b); lista.appendChild(li);
  }
  $('aviso').hidden = !(tapando() && sitios.length);
  $('aviso').textContent = tx.bloqueado;
  const sug = $('sugeridos'); sug.textContent = '';
  for (const s of NM.SUGERIDOS.filter(x => !sitios.includes(x))) {
    const b = document.createElement('button'); b.className = 'chip'; b.textContent = '+ ' + s;
    b.addEventListener('click', () => guardar(sitios.concat([s])));
    sug.appendChild(b);
  }
}

function guardar(nuevos) {
  // while the cat covers, sites can be added but not removed
  if (tapando() && sitios.some(s => !nuevos.includes(s))) return;
  sitios = Array.from(new Set(nuevos));
  chrome.storage.local.set({ sitios });
  pintar();
}

$('nuevo').addEventListener('submit', e => {
  e.preventDefault();
  const s = NM.sitio($('campo').value);
  const tx = NM.TEXTOS[NM.idioma(estado)];
  $('error').hidden = !!s; $('error').textContent = s ? '' : tx.noSitio;
  if (!s) return;
  $('campo').value = '';
  guardar(sitios.concat([s]));
});

chrome.storage.local.get(['estado', 'sitios']).then(r => { estado = r.estado || null; sitios = r.sitios || []; pintar(); });
chrome.storage.onChanged.addListener((c, area) => {
  if (area !== 'local') return;
  if (c.estado) estado = c.estado.newValue || null;
  if (c.sitios) sitios = c.sitios.newValue || [];
  pintar();
});
chrome.runtime.sendMessage({ tipo: 'reconectar' }).catch(() => {});
