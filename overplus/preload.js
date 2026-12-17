const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('overlayAPI', {
  onGsi(callback) {
    ipcRenderer.on('gsi', (_event, data) => callback(data));
  },
  onRoshan(callback) {
    ipcRenderer.on('rosh', () => callback());
  }
});
