// Not Meow: the cat on a forbidden website. Runs in every page, and only does
// something when the page is one of your sites and the app says to cover.
'use strict';
(() => {
  if (window.top !== window) return;
  const S = 4;                                  // screen pixels per art pixel
  const host = location.hostname;
  let estado = null, sitios = [], gatos = null;
  let raiz = null, sombra = null, animando = null, vigila = null, overflowViejo = null;

  const P = NM.PALETA;
  const CSS = `
    :host { all: initial; }
    .velo { position: fixed; inset: 0; z-index: 2147483647; display: flex; align-items: center; justify-content: center;
      background-color: rgba(84, 58, 66, 0.95);
      background-image: radial-gradient(circle, ${P.sombra} 1.6px, transparent 1.8px); background-size: 16px 16px;
      font-family: 'Not Meow Pixel', ui-monospace, monospace; font-weight: normal; color: ${P.contorno};
      -webkit-font-smoothing: none; font-smooth: never;
      cursor: default; user-select: none; }
    .lugar { position: relative; margin-top: 120px; }
    .marco { background: ${P.contorno}; padding: 4px;
      clip-path: polygon(8px 0, calc(100% - 8px) 0, 100% 8px, 100% calc(100% - 8px), calc(100% - 8px) 100%, 8px 100%, 0 calc(100% - 8px), 0 8px); }
    .tarjeta { width: 456px; max-width: calc(100vw - 48px); box-sizing: border-box; background: ${P.nata}; padding: 22px 26px 22px;
      box-shadow: inset 0 -6px 0 ${P.hueso};
      clip-path: polygon(6px 0, calc(100% - 6px) 0, 100% 6px, 100% calc(100% - 6px), calc(100% - 6px) 100%, 6px 100%, 0 calc(100% - 6px), 0 6px); }
    h1 { margin: 0 0 14px; font-size: 30px; line-height: 39px; font-weight: normal; color: ${P.contorno}; }
    p { margin: 0 0 8px; font-size: 20px; line-height: 28px; color: ${P.contorno}; }
    ul { margin: 0 0 14px; padding: 0; list-style: none; }
    li { font-size: 20px; line-height: 28px; padding: 6px 12px; margin: 0 0 6px; background: ${P.papel}; color: ${P.contorno};
      box-shadow: inset 4px 0 0 ${P.acento}; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
    li.mas { background: none; box-shadow: none; padding: 0 2px; color: ${P.ciruela}; }
    .pie { color: ${P.ciruela}; font-size: 20px; line-height: 28px; margin-bottom: 18px; }
    button { all: unset; cursor: pointer; display: inline-block; font: normal 20px/28px 'Not Meow Pixel', ui-monospace, monospace;
      background: ${P.acento}; color: ${P.nata}; padding: 9px 18px 12px; box-shadow: inset 0 -4px 0 ${P.peligro};
      clip-path: polygon(4px 0, calc(100% - 4px) 0, 100% 4px, 100% calc(100% - 4px), calc(100% - 4px) 100%, 4px 100%, 0 calc(100% - 4px), 0 4px); }
    button:hover { filter: brightness(1.05); }
    button:active { box-shadow: inset 0 -2px 0 ${P.peligro}; transform: translateY(2px); }
    .gato { position: absolute; left: 34px; image-rendering: pixelated; background-repeat: no-repeat; pointer-events: auto; cursor: pointer; }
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
    el.style.top = `${-(m.ay || m.h) * S + 4}px`;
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
    if (raiz) { llenar(sombra); if (!raiz.isConnected) document.documentElement.appendChild(raiz); return; }
    await Promise.all([cargarGatos(), cargarLetra()]);
    if (raiz || !NM.tapar(estado, sitios, host)) return;
    raiz = document.createElement('not-meow-gato');
    sombra = raiz.attachShadow({ mode: 'closed' });
    sombra.innerHTML = `<style>${CSS}</style>
      <div class="velo" role="dialog" aria-modal="true">
        <div class="lugar">
          <div class="gato" aria-hidden="true"></div>
          <div class="marco"><div class="tarjeta">
            <h1></h1><p class="quedan"></p><ul></ul><p class="pie"></p><button type="button"></button>
          </div></div>
        </div>
      </div>`;
    llenar(sombra);
    const quien = (estado && estado.gato) || 'misifus';
    const gato = sombra.querySelector('.gato');
    const echar = () => animar(gato, quien, 'echado');
    animar(gato, quien, 'llegar', echar);
    const molestar = () => animar(gato, quien, 'molesto', echar);
    gato.addEventListener('click', molestar);
    sombra.querySelector('.velo').addEventListener('click', e => { if (e.target.classList.contains('velo')) molestar(); });
    sombra.querySelector('button').addEventListener('click', () => chrome.runtime.sendMessage({ tipo: 'cerrar' }));
    document.documentElement.appendChild(raiz);
    overflowViejo = document.documentElement.style.overflow;
    document.documentElement.style.overflow = 'hidden';
    window.addEventListener('keydown', teclas, true);
    window.addEventListener('keypress', teclas, true);
    callar();
    vigila = setInterval(() => { callar(); if (raiz && !raiz.isConnected) document.documentElement.appendChild(raiz); }, 500);
    document.documentElement.setAttribute('data-not-meow', 'tapado');
  }

  function quitar() {
    if (!raiz) return;
    clearTimeout(animando); clearInterval(vigila);
    raiz.remove(); raiz = null; sombra = null;
    document.documentElement.style.overflow = overflowViejo || '';
    window.removeEventListener('keydown', teclas, true);
    window.removeEventListener('keypress', teclas, true);
    document.documentElement.removeAttribute('data-not-meow');
  }

  function aplicar() { if (NM.tapar(estado, sitios, host)) poner(); else quitar(); }

  chrome.storage.local.get(['estado', 'sitios']).then(r => { estado = r.estado || null; sitios = r.sitios || []; aplicar(); });
  chrome.storage.onChanged.addListener((cambios, area) => {
    if (area !== 'local') return;
    if (cambios.estado) estado = cambios.estado.newValue || null;
    if (cambios.sitios) sitios = cambios.sitios.newValue || [];
    aplicar();
  });
})();
