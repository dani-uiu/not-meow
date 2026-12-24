// Not Meow: what the page cover and the little window share.
'use strict';
var NM = (() => {
  const PALETA = {
    noche: '#1F1A24', sombra: '#34283A', contorno: '#543A42', ciruela: '#7A6870', hueso: '#E0D5C5',
    papel: '#F3ECDF', nata: '#FBF6EA', blanco: '#FFFDF8', acento: '#DC6250', peligro: '#A8433A', hoja: '#5C8A5C', oreja: '#F2A4A4', vainilla: '#FCE4C2',
  };
  const NOMBRES = { misifus: 'Misifus', triki: 'Triki', dami: 'Dami', luna: 'Luna', higgs: 'Higgs', molly: 'Molly', felix: 'Felix', pulga: 'Pulga', panpan: 'Pan-Pan', biscuit: 'Biscuit' };
  const SUGERIDOS = ['youtube.com', 'tiktok.com', 'instagram.com', 'x.com', 'reddit.com', 'facebook.com', 'netflix.com', 'twitch.tv'];

  // "https://www.YouTube.com/watch?v=1" -> "youtube.com"; null if it does not look like a website.
  function sitio(texto) {
    let s = String(texto || '').trim().toLowerCase();
    s = s.replace(/^[a-z]+:\/\//, '').replace(/[\/?#:].*$/, '').replace(/^\*\./, '').replace(/^www\./, '').replace(/\.$/, '');
    if (!s || s.length > 253) return null;
    if (!/^[a-z0-9-]+(\.[a-z0-9-]+)*$/.test(s)) return null;
    if (!s.includes('.') && s !== 'localhost') return null;
    return s;
  }
  // Is this host one of the sites, or inside one (m.youtube.com inside youtube.com)?
  function coincide(host, sitios) {
    const h = String(host || '').toLowerCase().replace(/^www\./, '').replace(/\.$/, '');
    return (sitios || []).some(s => h === s || h.endsWith('.' + s));
  }
  // Should this page be covered now?
  function tapar(estado, sitios, host) {
    return !!(estado && estado.conectado && estado.app && estado.bloquea && coincide(host, sitios));
  }
  function idioma(estado) {
    if (estado && (estado.idioma === 'es' || estado.idioma === 'en')) return estado.idioma;
    return (navigator.language || 'es').toLowerCase().startsWith('es') ? 'es' : 'en';
  }
  const TEXTOS = {
    es: {
      sobre: (gato, sitio) => `${gato} está echado sobre ${sitio}`,
      quedan: n => n === 1 ? 'Te queda una tarea antes de volver aquí:' : `Te quedan ${n} tareas antes de volver aquí:`,
      mas: n => n === 1 ? 'y una más' : `y ${n} más`,
      seVa: n => n === 1 ? 'Cuando la termines en Not Meow, el gato se va solo.' : 'Cuando las termines en Not Meow, el gato se va solo.',
      cerrar: 'Cerrar pestaña',
      // la ventanita: cada estado es [lo que pasa, el detalle]
      conectada: 'Conectada',
      desconectada: 'Sin conexión',
      sinApp: ['Not Meow está cerrado', 'Ábrelo para que el gato cuide estos sitios.'],
      sinHost: ['Not Meow no aparece', 'Instálalo y ábrelo una vez; después vuelve a abrir esta ventanita.'],
      tapando: n => ['El gato está tapando', n === 1 ? 'Tienes una tarea pendiente.' : `Tienes ${n} tareas pendientes.`],
      libre: ['Libre por ahora', 'No tienes tareas que cuenten.'],
      fuera: ['Fuera del horario de oficina', 'El gato descansa.'],
      pausa: h => ['El gato se hizo a un lado', `Vuelve a las ${h}.`],
      sitios: 'Sitios donde se echa el gato',
      ninguno: 'Todavía no hay sitios. Agrega uno o elige de los sugeridos.',
      agregar: 'Agregar',
      ejemplo: 'ej. youtube.com',
      noSitio: 'Eso no parece un sitio. Escribe algo como youtube.com.',
      quitar: 'Quitar',
      bloqueado: 'Mientras el gato tapa no puedes quitar sitios.',
      vieja: v => `La app ya va en la ${v}. Baja la extensión nueva de la página de versiones para que todo siga funcionando.`,
      sugeridos: 'Sugeridos',
    },
    en: {
      sobre: (gato, sitio) => `${gato} is lying on ${sitio}`,
      quedan: n => n === 1 ? 'You have one task left before you come back here:' : `You have ${n} tasks left before you come back here:`,
      mas: n => n === 1 ? 'and one more' : `and ${n} more`,
      seVa: n => n === 1 ? 'When you finish it in Not Meow, the cat leaves by itself.' : 'When you finish them in Not Meow, the cat leaves by itself.',
      cerrar: 'Close tab',
      conectada: 'Connected',
      desconectada: 'Not connected',
      sinApp: ['Not Meow is closed', 'Open it so the cat looks after these sites.'],
      sinHost: ['Not Meow isn\u2019t installed', 'Install it and open it once, then open this window again.'],
      tapando: n => ['The cat is covering', n === 1 ? 'You have one task to do.' : `You have ${n} tasks to do.`],
      libre: ['Free for now', 'No tasks count yet.'],
      fuera: ['Outside office hours', 'The cat is resting.'],
      pausa: h => ['The cat stepped aside', `It comes back at ${h}.`],
      sitios: 'Sites where the cat lies down',
      ninguno: 'No sites yet. Add one or pick from the suggestions.',
      agregar: 'Add',
      ejemplo: 'for example youtube.com',
      noSitio: 'That doesn\u2019t look like a site. Type something like youtube.com.',
      quitar: 'Remove',
      bloqueado: 'While the cat is covering you can\u2019t remove sites.',
      vieja: v => `The app is already on ${v}. Get the new extension from the releases page so everything keeps working.`,
      sugeridos: 'Suggestions',
    },
  };
  // How big one pixel of the art is, in CSS pixels. The app picks a whole number of
  // screen pixels per art pixel (two when the screen has room for it), so the
  // extension does the same: its words come out the same size as the app's and stay sharp.
  function pixel(dpr, alto) {
    dpr = dpr || 1;
    let k = Math.max(1, Math.floor(2 * dpr + 0.5));
    while (k > 1 && 400 * k > (alto - 60) * dpr) k--;
    return k / dpr;
  }
  // The app and the extension go together while their first two numbers match (0.3.0 and 0.3.2).
  function serie(v) { return String(v || '').replace(/^v/, '').split('.').slice(0, 2).join('.'); }
  function vieja(appVersion, mia) { return !!appVersion && serie(appVersion) !== serie(mia); }
  return { vieja, PALETA, NOMBRES, SUGERIDOS, TEXTOS, sitio, coincide, tapar, idioma, pixel };
})();
if (typeof module !== 'undefined') module.exports = NM;
