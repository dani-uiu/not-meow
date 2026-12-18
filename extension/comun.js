// Not Meow: what the page cover and the little window share.
'use strict';
var NM = (() => {
  const PALETA = {
    noche: '#1F1A24', sombra: '#34283A', contorno: '#543A42', ciruela: '#7A6870', hueso: '#E0D5C5',
    papel: '#F3ECDF', nata: '#FBF6EA', blanco: '#FFFDF8', acento: '#DC6250', peligro: '#A8433A', hoja: '#5C8A5C', oreja: '#F2A4A4',
  };
  const NOMBRES = { misifus: 'Misifus', triki: 'Triki', dami: 'Dami', luna: 'Luna', higgs: 'Higgs', molly: 'Molly' };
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
      // la ventanita
      conectada: 'Conectada con Not Meow',
      sinApp: 'Not Meow está cerrado en tu computadora. Ábrelo para que el gato cuide estos sitios.',
      sinHost: 'Not Meow no aparece en tu computadora. Instálalo y ábrelo una vez; después vuelve a abrir esta ventanita.',
      tapando: n => n === 1 ? 'El gato está tapando: tienes una tarea pendiente.' : `El gato está tapando: tienes ${n} tareas pendientes.`,
      libre: 'Libre por ahora: no tienes tareas que cuenten.',
      fuera: 'Fuera del horario de oficina: el gato descansa.',
      pausa: h => `El gato se hizo a un lado hasta las ${h}.`,
      sitios: 'Sitios donde se echa el gato',
      ninguno: 'Todavía no hay sitios. Agrega uno o elige de los sugeridos.',
      agregar: 'Agregar',
      ejemplo: 'ej. youtube.com',
      noSitio: 'Eso no parece un sitio. Escribe algo como youtube.com.',
      quitar: 'Quitar',
      bloqueado: 'Mientras el gato tapa no puedes quitar sitios.',
      sugeridos: 'Sugeridos',
    },
    en: {
      sobre: (gato, sitio) => `${gato} is lying on ${sitio}`,
      quedan: n => n === 1 ? 'You have one task left before you come back here:' : `You have ${n} tasks left before you come back here:`,
      mas: n => n === 1 ? 'and one more' : `and ${n} more`,
      seVa: n => n === 1 ? 'When you finish it in Not Meow, the cat leaves by itself.' : 'When you finish them in Not Meow, the cat leaves by itself.',
      cerrar: 'Close tab',
      conectada: 'Connected to Not Meow',
      sinApp: 'Not Meow is closed on your computer. Open it so the cat looks after these sites.',
      sinHost: 'Not Meow doesn\u2019t show up on your computer. Install it and open it once, then open this window again.',
      tapando: n => n === 1 ? 'The cat is covering: you have one task to do.' : `The cat is covering: you have ${n} tasks to do.`,
      libre: 'Free for now: no tasks count yet.',
      fuera: 'Outside office hours: the cat is resting.',
      pausa: h => `The cat stepped aside until ${h}.`,
      sitios: 'Sites where the cat lies down',
      ninguno: 'No sites yet. Add one or pick from the suggestions.',
      agregar: 'Add',
      ejemplo: 'for example youtube.com',
      noSitio: 'That doesn\u2019t look like a site. Type something like youtube.com.',
      quitar: 'Remove',
      bloqueado: 'While the cat is covering you can\u2019t remove sites.',
      sugeridos: 'Suggestions',
    },
  };
  return { PALETA, NOMBRES, SUGERIDOS, TEXTOS, sitio, coincide, tapar, idioma };
})();
if (typeof module !== 'undefined') module.exports = NM;
