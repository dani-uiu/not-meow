// Not Meow: the extension's background. It keeps a line open to the Not Meow
// app on this computer and writes what the cat is doing where the pages see it.
'use strict';
// Chrome runs this as a service worker and loads comun.js here; Firefox lists comun.js before it.
if (typeof importScripts === 'function') importScripts('comun.js');
const HOST = 'dev.daniui.notmeow';
let linea = null;
let tapaba = false;

// Pages that were already open when the extension arrived or was updated have no
// cat in them yet (Chrome only adds it to pages that load afterwards), so put it
// there now. A page that already has one ignores the second.
async function meterGato(soloSitios) {
  let sitios = null;
  if (soloSitios) sitios = (await chrome.storage.local.get('sitios')).sitios || [];
  const pestanas = await chrome.tabs.query({});
  for (const t of pestanas) {
    if (!t.id || t.discarded || !/^https?:/.test(t.url || '')) continue;
    if (sitios && !NM.coincide(new URL(t.url).hostname, sitios)) continue;
    chrome.scripting.executeScript({ target: { tabId: t.id }, files: ['comun.js', 'tapar.js'] }).catch(() => {});
  }
}

function guardar(estado) {
  chrome.storage.local.set({ estado });
  const tapa = !!(estado.conectado && estado.app && estado.bloquea);
  if (tapa && !tapaba) meterGato(true);
  tapaba = tapa;
  chrome.action.setBadgeText({ text: tapa && estado.pendientes ? String(estado.pendientes) : '' });
  chrome.action.setBadgeBackgroundColor({ color: '#DC6250' });
}

function conectar() {
  if (linea) return;
  try {
    linea = chrome.runtime.connectNative(HOST);
  } catch (e) {
    linea = null;
    guardar({ conectado: false, app: false, bloquea: false, error: String(e && e.message || e) });
    return;
  }
  linea.onMessage.addListener(m => guardar(Object.assign({}, m, { conectado: true, recibido: Date.now() })));
  linea.onDisconnect.addListener(() => {
    const error = chrome.runtime.lastError ? chrome.runtime.lastError.message : '';
    linea = null;
    guardar({ conectado: false, app: false, bloquea: false, error });
  });
}

chrome.runtime.onInstalled.addListener(() => { chrome.alarms.create('reintentar', { periodInMinutes: 0.5 }); meterGato(false); });
chrome.storage.onChanged.addListener((c, area) => { if (area === 'local' && c.sitios && tapaba) meterGato(true); });
chrome.runtime.onStartup.addListener(conectar);
chrome.alarms.onAlarm.addListener(conectar);
chrome.runtime.onMessage.addListener((m, quien, responder) => {
  if (m && m.tipo === 'cerrar' && quien.tab) chrome.tabs.remove(quien.tab.id);
  if (m && m.tipo === 'reconectar') { conectar(); responder(true); }
});
conectar();
