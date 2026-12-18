// Not Meow: the extension's background. It keeps a line open to the Not Meow
// app on this computer and writes what the cat is doing where the pages see it.
'use strict';
const HOST = 'dev.daniui.notmeow';
let linea = null;

function guardar(estado) {
  chrome.storage.local.set({ estado });
  const tapa = estado.conectado && estado.app && estado.bloquea;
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

chrome.runtime.onInstalled.addListener(() => chrome.alarms.create('reintentar', { periodInMinutes: 0.5 }));
chrome.runtime.onStartup.addListener(conectar);
chrome.alarms.onAlarm.addListener(conectar);
chrome.runtime.onMessage.addListener((m, quien, responder) => {
  if (m && m.tipo === 'cerrar' && quien.tab) chrome.tabs.remove(quien.tab.id);
  if (m && m.tipo === 'reconectar') { conectar(); responder(true); }
});
conectar();
