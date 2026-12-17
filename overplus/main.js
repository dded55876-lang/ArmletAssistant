const { app, BrowserWindow, globalShortcut, screen } = require('electron');
const http = require('http');
const path = require('path');

let win = null;
let visible = true;
let gsiServer = null;

function createWindow() {
  const { bounds } = screen.getPrimaryDisplay();
  win = new BrowserWindow({
    x: bounds.x,
    y: bounds.y,
    width: bounds.width,
    height: bounds.height,
    transparent: true,
    frame: false,
    alwaysOnTop: true,
    focusable: false,
    skipTaskbar: true,
    hasShadow: false,
    resizable: false,
    webPreferences: {
      preload: path.join(__dirname, 'preload.js'),
      nodeIntegration: false,
      contextIsolation: true,
      sandbox: true
    }
  });

  win.setAlwaysOnTop(true, 'screen-saver');
  win.setIgnoreMouseEvents(true, { forward: true });
  win.loadFile(path.join(__dirname, 'overlay.html'));
  win.on('closed', () => { win = null; });
}

function startGSI() {
  gsiServer = http.createServer((req, res) => {
    if (req.method !== 'POST' || req.url !== '/gsi') {
      res.writeHead(404);
      res.end();
      return;
    }

    let body = '';
    req.setEncoding('utf8');
    req.on('data', chunk => {
      body += chunk;
      if (body.length > 1024 * 1024) req.destroy();
    });
    req.on('end', () => {
      try {
        const data = JSON.parse(body);
        if (win && !win.isDestroyed()) win.webContents.send('gsi', data);
        res.writeHead(200, { 'Content-Type': 'text/plain' });
        res.end('ok');
      } catch {
        res.writeHead(400);
        res.end('invalid json');
      }
    });
  });

  gsiServer.on('error', err => {
    console.error('Electron overlay GSI bridge error:', err.message);
  });
  gsiServer.listen(3001, '127.0.0.1', () => {
    console.log('Overlay bridge listening on 127.0.0.1:3001');
  });
}

app.whenReady().then(() => {
  createWindow();
  startGSI();

  globalShortcut.register('F8', () => {
    if (win && !win.isDestroyed()) win.webContents.send('rosh');
  });
  globalShortcut.register('F9', () => {
    if (!win || win.isDestroyed()) return;
    visible = !visible;
    if (visible) win.showInactive();
    else win.hide();
  });
  globalShortcut.register('F10', () => app.quit());
});

app.on('will-quit', () => {
  globalShortcut.unregisterAll();
  if (gsiServer) gsiServer.close();
});
