// Not Meow: the little window behind the toolbar button.
'use strict';
let estado = null, sitios = [];
const $ = id => document.getElementById(id);

function hora(seg) {
  const d = new Date(seg * 1000);
  return `${d.getHours()}:${String(d.getMinutes()).padStart(2, '0')}`;
}
function tapando() { return !!(estado && estado.conectado && estado.app && estado.bloquea); }

// One pixel of the art, in CSS pixels, the same size as in the app.
document.documentElement.style.setProperty('--p', `${NM.pixel(window.devicePixelRatio, screen.availHeight)}px`);
let gatos = null;
fetch('gatos/gatos.json').then(r => r.json()).then(g => { gatos = g; pintar(); }).catch(() => {});

function sentado(cara) {
  const quien = (estado && estado.gato) || 'misifus';
  const m = gatos && gatos[`${quien}_sentado_${cara}`];
  const el = $('gato');
  if (!m) return;
  el.style.width = `calc(${m.w} * var(--p))`; el.style.height = `calc(${m.h} * var(--p))`;
  el.style.backgroundImage = `url("gatos/${quien}_sentado_${cara}.png")`;
  el.style.backgroundSize = '100% 100%';
}

function pintar() {
  const tx = NM.TEXTOS[NM.idioma(estado)];
  document.documentElement.lang = NM.idioma(estado);
  const c = $('conexion');
  let clase, icono, cara, dos;
  if (!estado || !estado.conectado) { clase = 'mal'; icono = 'huella'; cara = 'sorpresa'; dos = tx.sinHost; }
  else if (!estado.app) { clase = 'mal'; icono = 'huella'; cara = 'sueno'; dos = tx.sinApp; }
  else if (estado.bloquea) { clase = 'tapando'; icono = 'candado'; cara = 'molesto'; dos = tx.tapando(estado.pendientes || 0); }
  else if (estado.pausa_hasta) { clase = 'quieto'; icono = 'timer'; cara = 'neutral'; dos = tx.pausa(hora(estado.pausa_hasta)); }
  else if (estado.en_horario === false) { clase = 'quieto'; icono = 'huella'; cara = 'sueno'; dos = tx.fuera; }
  else { clase = 'libre'; icono = 'listo'; cara = 'contento'; dos = tx.libre; }
  const conectada = estado && estado.conectado && estado.app;
  c.className = conectada ? 'bien' : 'mal';
  c.textContent = conectada ? tx.conectada : tx.desconectada;
  $('estado').className = `tarjeta ${clase}`;
  $('estado-icono').onload = function () { this.style.width = `calc(${this.naturalWidth} * var(--p))`; this.style.height = `calc(${this.naturalHeight} * var(--p))`; };
  $('estado-icono').src = `iconos/${icono}.png`;
  $('estado-que').textContent = dos[0];
  $('estado-detalle').textContent = dos[1];
  sentado(cara);

  $('t-sitios').textContent = tx.sitios;
  $('t-sugeridos').textContent = tx.sugeridos;
  $('agregar').textContent = tx.agregar;
  $('campo').placeholder = tx.ejemplo;
  const lista = $('lista'); lista.textContent = '';
  if (!sitios.length) { const li = document.createElement('li'); li.className = 'vacio'; li.textContent = tx.ninguno; lista.appendChild(li); }
  for (const s of sitios) {
    const li = document.createElement('li'); li.className = 'tarjeta';
    const nombre = document.createElement('span'); nombre.textContent = s;
    const b = document.createElement('button'); b.className = 'quitar'; b.title = tx.quitar; b.setAttribute('aria-label', `${tx.quitar} ${s}`);
    b.disabled = tapando();
    const candado = document.createElement('img'); candado.src = 'iconos/candado.png'; candado.alt = '';
    candado.style.width = 'calc(14 * var(--p))'; candado.style.height = 'calc(12 * var(--p))';
    b.appendChild(candado);
    b.addEventListener('click', () => guardar(sitios.filter(x => x !== s)));
    li.append(nombre, b); lista.appendChild(li);
  }
  $('aviso').hidden = !(tapando() && sitios.length);
  $('aviso').textContent = tx.bloqueado;
  const vieja = !!(estado && estado.conectado && estado.app && NM.vieja(estado.version, chrome.runtime.getManifest().version));
  $('vieja').hidden = !vieja;
  if (vieja) $('vieja').textContent = tx.vieja(estado.version);
  const sug = $('sugeridos'); sug.textContent = '';
  const quedan = NM.SUGERIDOS.filter(x => !sitios.includes(x));
  $('t-sugeridos').hidden = !quedan.length;
  for (const s of quedan) {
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
