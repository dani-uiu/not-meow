// Not Meow: the cat on a forbidden website. Runs in every page, and only does
// something when the page is one of your sites and the app says to cover.
'use strict';
(() => {
  if (window.top !== window || window.__notMeow) return;   // once per page, even when added again
  window.__notMeow = true;
  // One art pixel in CSS pixels: a whole number of screen pixels, like the app's own cover.
  const S = Math.max(1, Math.floor(2 * (window.devicePixelRatio || 1) + 0.5)) / (window.devicePixelRatio || 1);
  const px = n => `${n * S}px`;
  let host = location.hostname;
  let estado = null, sitios = [], gatos = null, gatoPuesto = null;
  let raiz = null, sombra = null, animando = null, vigila = null;

  const P = NM.PALETA;
  const tela = 'data:image/svg+xml,' + encodeURIComponent(
    `<svg xmlns="http://www.w3.org/2000/svg" width="6" height="6" shape-rendering="crispEdges"><rect width="6" height="6" fill="${P.contorno}"/>` +
    `<rect width="1" height="1" fill="${P.sombra}"/><rect x="3" y="3" width="1" height="1" fill="${P.sombra}"/></svg>`);
  // the app's corners: one art pixel cut off each
  const esquinas = `polygon(${px(1)} 0, calc(100% - ${px(1)}) 0, 100% ${px(1)}, 100% calc(100% - ${px(1)}), calc(100% - ${px(1)}) 100%, ${px(1)} 100%, 0 calc(100% - ${px(1)}), 0 ${px(1)})`;
  const CSS = `
    :host { all: initial; }
    .velo { position: fixed; inset: 0; z-index: 2147483647; display: flex; align-items: center; justify-content: center;
      background: ${P.contorno} url("${tela}") 0 0 / ${px(6)} ${px(6)}; image-rendering: pixelated;
      font: normal ${px(10)}/${px(11)} 'Not Meow Pixel', ui-monospace, monospace; color: ${P.contorno};
      -webkit-font-smoothing: none; font-smooth: never; cursor: default; user-select: none; }
    .lugar { position: relative; margin-top: ${px(40)}; }
    /* the same card the app puts over a covered app */
    .tarjeta { position: relative; width: ${px(236)}; max-width: calc(100vw - ${px(16)}); box-sizing: border-box; background: ${P.contorno};
      padding: ${px(1)}; clip-path: ${esquinas}; }
    .dentro { background: ${P.nata}; box-shadow: inset 0 ${px(-2)} 0 ${P.hueso}; padding-bottom: ${px(10)}; }
    .banda { background: ${P.acento}; box-shadow: inset 0 ${px(1)} 0 ${P.oreja}, inset 0 ${px(-1)} 0 ${P.contorno};
      padding: ${px(5)} ${px(30)} ${px(5)} ${px(9)}; color: ${P.nata}; }
    h1 { margin: 0; font: inherit; color: ${P.nata}; overflow-wrap: anywhere; }
    .cuerpo { padding: ${px(7)} ${px(9)} 0; }
    p { margin: 0; color: ${P.contorno}; }
    ul { margin: ${px(3)} 0 0; padding: 0; list-style: none; }
    li { position: relative; padding-left: ${px(10)}; height: ${px(12)}; color: ${P.contorno}; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
    li::before { content: ""; position: absolute; left: ${px(2)}; top: ${px(4)}; width: ${px(3)}; height: ${px(3)}; background: ${P.acento}; }
    li.mas { color: ${P.ciruela}; }
    li.mas::before { display: none; }
    hr { border: 0; height: ${px(1)}; background: ${P.hueso}; margin: ${px(6)} 0 ${px(5)}; }
    .pie { color: ${P.ciruela}; margin-bottom: ${px(8)}; }
    button { all: unset; cursor: pointer; display: inline-flex; align-items: center; height: ${px(18)}; box-sizing: border-box; padding: 0 ${px(10)} ${px(1)};
      font: inherit; background: ${P.acento}; color: ${P.nata}; clip-path: ${esquinas};
      box-shadow: inset 0 0 0 ${px(1)} ${P.contorno}, inset 0 ${px(2)} 0 0 ${P.oreja}, inset 0 ${px(-2)} 0 0 ${P.peligro}; }
    button:hover { filter: brightness(1.04); }
    button:active { transform: translateY(${px(1)}); }
    button:focus-visible { outline: ${px(1)} solid ${P.nata}; outline-offset: ${px(1)}; }
    .gato { position: absolute; right: ${px(10)}; image-rendering: pixelated; background-repeat: no-repeat; pointer-events: auto; cursor: pointer; z-index: 1; }
  `;

  function sitioBonito() { return host.replace(/^www\./, ''); }

  // The app's own pixel letters. Loaded from bytes so the page's rules on fonts do not get in the way.
  let letra = null;
  function cargarLetra() {
    if (!letra) letra = fetch(chrome.runtime.getURL('letra.ttf')).then(r => r.arrayBuffer())
      .then(b => { const f = new FontFace('Not Meow Pixel', b); document.fonts.add(f); return f.load(); }).catch(() => null);
    return letra;
  }

  async function cargarGatos() {
    if (gatos) return gatos;
    try { gatos = await (await fetch(chrome.runtime.getURL('gatos/gatos.json'))).json(); } catch (e) { gatos = {}; }
    return gatos;
  }

  function animar(el, quien, nombre, luego) {
    const m = gatos && gatos[`${quien}_${nombre}`];
    if (!m) return;
    clearTimeout(animando);
    el.style.width = `${m.w * S}px`; el.style.height = `${m.h * S}px`;
    el.style.top = `${(-(m.ay || m.h) + 2) * S}px`;
    el.style.backgroundImage = `url("${chrome.runtime.getURL(`gatos/${quien}_${nombre}.png`)}")`;
    el.style.backgroundSize = `${m.w * m.n * S}px ${m.h * S}px`;
    let f = 0;
    const paso = () => {
      el.style.backgroundPosition = `${-f * m.w * S}px 0`;
      const espera = m.ms[f] || 300;
      f++;
      if (f >= m.n) {
        if (luego) { animando = setTimeout(luego, espera); return; }
        f = 0;
      }
      animando = setTimeout(paso, espera);
    };
    paso();
  }

  function llenar(t) {
    const tx = NM.TEXTOS[NM.idioma(estado)];
    const quien = (estado && estado.gato) || 'misifus';
    const tareas = (estado && estado.tareas) || [];
    const n = (estado && estado.pendientes) || tareas.length;
    t.querySelector('h1').textContent = tx.sobre(NM.NOMBRES[quien] || 'Misifus', sitioBonito());
    t.querySelector('.quedan').textContent = tx.quedan(n);
    const ul = t.querySelector('ul');
    ul.textContent = '';
    for (const titulo of tareas) { const li = document.createElement('li'); li.textContent = titulo; ul.appendChild(li); }
    if (n > tareas.length) { const li = document.createElement('li'); li.className = 'mas'; li.textContent = tx.mas(n - tareas.length); ul.appendChild(li); }
    t.querySelector('.pie').textContent = tx.seVa(n);
    t.querySelector('button').textContent = tx.cerrar;
  }

  function callar() {                         // nothing keeps playing under the cat
    for (const m of document.querySelectorAll('video, audio')) if (!m.paused) { try { m.pause(); } catch (e) { /* ignore */ } }
  }
  function teclas(e) {
    if (!raiz) return;
    if (e.ctrlKey || e.metaKey || e.altKey) return;      // closing the tab, switching tabs and the like still work
    const dentro = e.composedPath && e.composedPath().includes(raiz);
    if (dentro && (e.key === 'Enter' || e.key === ' ' || e.key === 'Tab')) return;
    e.stopImmediatePropagation(); e.preventDefault();
  }

  async function poner() {
    if (raiz) {
      llenar(sombra);
      if ((estado && estado.gato || 'misifus') !== gatoPuesto) echarGato(true);   // you picked another cat in the app
      if (!raiz.isConnected) document.documentElement.appendChild(raiz);
      return;
    }
    await Promise.all([cargarGatos(), cargarLetra()]);
    if (raiz || !NM.tapar(estado, sitios, host)) return;
    raiz = document.createElement('not-meow-gato');
    sombra = raiz.attachShadow({ mode: 'closed' });
    // built from elements, not from markup: nothing from the page or the app is ever read as HTML
    const el = (tag, clase, hijos = []) => { const e = document.createElement(tag); if (clase) e.className = clase; e.append(...hijos); return e; };
    const estilo = document.createElement('style'); estilo.textContent = CSS;
    const boton = el('button'); boton.type = 'button';
    const velo = el('div', 'velo', [el('div', 'lugar', [
      el('div', 'gato'),
      el('div', 'tarjeta', [el('div', 'dentro', [
        el('div', 'banda', [el('h1')]),
        el('div', 'cuerpo', [el('p', 'quedan'), el('ul'), el('hr'), el('p', 'pie'), boton]),
      ])]),
    ])]);
    velo.setAttribute('role', 'dialog'); velo.setAttribute('aria-modal', 'true');
    velo.querySelector('.gato').setAttribute('aria-hidden', 'true');
    sombra.append(estilo, velo);
    llenar(sombra);
    const gato = sombra.querySelector('.gato');
    echarGato(false);
    const molestar = () => animar(gato, gatoPuesto, 'molesto', () => animar(gato, gatoPuesto, 'echado'));
    gato.addEventListener('click', molestar);
    sombra.querySelector('.velo').addEventListener('click', e => { if (e.target.classList.contains('velo')) molestar(); });
    sombra.querySelector('button').addEventListener('click', () => chrome.runtime.sendMessage({ tipo: 'cerrar' }));
    document.documentElement.appendChild(raiz);
    const doc = document.documentElement;
    if (!doc.hasAttribute('data-not-meow-overflow')) doc.setAttribute('data-not-meow-overflow', doc.style.overflow || '');
    doc.style.overflow = 'hidden';
    window.addEventListener('keydown', teclas, true);
    window.addEventListener('keypress', teclas, true);
    callar();
    vigila = setInterval(() => { callar(); if (raiz && !raiz.isConnected) document.documentElement.appendChild(raiz); }, 500);
    document.documentElement.setAttribute('data-not-meow', 'tapado');
  }

  // The cat of the app, arriving (first time) or just lying down (after you change cats).
  function echarGato(yaEstaba) {
    const gato = sombra && sombra.querySelector('.gato');
    if (!gato) return;
    const quien = (estado && estado.gato) || 'misifus';
    gatoPuesto = quien;
    document.documentElement.setAttribute('data-not-meow-gato', quien);
    const echar = () => animar(gato, quien, 'echado');
    if (yaEstaba) echar(); else animar(gato, quien, 'llegar', echar);
  }

  function quitar() {
    if (!raiz) return;
    clearTimeout(animando); clearInterval(vigila);
    raiz.remove(); raiz = null; sombra = null; gatoPuesto = null;
    const doc = document.documentElement;
    if (!document.querySelector('not-meow-gato') && doc.hasAttribute('data-not-meow-overflow')) {
      doc.style.overflow = doc.getAttribute('data-not-meow-overflow');
      doc.removeAttribute('data-not-meow-overflow');
    }
    window.removeEventListener('keydown', teclas, true);
    window.removeEventListener('keypress', teclas, true);
    document.documentElement.removeAttribute('data-not-meow');
    document.documentElement.removeAttribute('data-not-meow-gato');
  }

  function aplicar() { host = location.hostname; if (NM.tapar(estado, sitios, host)) poner(); else quitar(); }

  // Is this copy still tied to the extension? After the extension updates, the old copy in an
  // open page stops hearing anything; it steps aside and the new copy takes over.
  function viva() { try { return !!(chrome.runtime && chrome.runtime.id); } catch (e) { return false; } }
  let latido = null;
  function leer() {
    if (!viva()) { apagar(); return; }
    chrome.storage.local.get(['estado', 'sitios']).then(r => { estado = r.estado || null; sitios = r.sitios || []; aplicar(); }).catch(() => {});
  }
  function escuchar(cambios, area) {
    if (area !== 'local') return;
    if (cambios.estado) estado = cambios.estado.newValue || null;
    if (cambios.sitios) sitios = cambios.sitios.newValue || [];
    aplicar();
  }
  function alVolver() { if (!document.hidden) leer(); }
  function apagar() {
    quitar(); clearInterval(latido);
    document.removeEventListener('visibilitychange', alVolver);
    window.removeEventListener('pageshow', leer);
    window.removeEventListener('popstate', aplicar);
    window.__notMeow = false;
  }
  leer();
  chrome.storage.onChanged.addListener(escuchar);
  document.addEventListener('visibilitychange', alVolver);      // a tab you come back to
  window.addEventListener('pageshow', leer);                     // a page brought back with Back
  window.addEventListener('popstate', aplicar);
  latido = setInterval(() => { if (!viva()) apagar(); }, 2000);
})();
