'use strict';

const { app, BrowserWindow, ipcMain, shell, screen, dialog } = require('electron');
const path = require('path');
const fs = require('fs');

const config = require('./modules/config');
const auth = require('./modules/auth');
const processes = require('./modules/processes');
const installer = require('./modules/installer');
const leaderboard = require('./modules/leaderboard');

const isDev = process.argv.includes('--dev');

/** @type {BrowserWindow | null} */
let mainWindow = null;

function createWindow() {
    const store = config.load();

    const { width, height } = screen.getPrimaryDisplay().workAreaSize;

    mainWindow = new BrowserWindow({
        width: Math.min(1280, Math.round(width * 0.86)),
        height: Math.min(820, Math.round(height * 0.9)),
        minWidth: 980,
        minHeight: 640,
        show: false,
        frame: false,
        backgroundColor: '#090A0F',
        icon: path.join(__dirname, 'assets', 'brand', 'fuse.ico'),
        titleBarStyle: 'hidden',
        trafficLightPosition: { x: 16, y: 18 },
        webPreferences: {
            preload: path.join(__dirname, 'preload.js'),
            contextIsolation: true,
            nodeIntegration: false,
            sandbox: false,
            spellcheck: false,
        },
    });

    const viewArg = process.argv.find((arg) => arg.startsWith('--view='));
    const demoArg = process.argv.find((arg) => arg.startsWith('--demo='));

    const query = {};

    if (viewArg) query.view = viewArg.split('=')[1];
    if (demoArg) query.demo = demoArg.split('=')[1];

    mainWindow.loadFile(
        path.join(__dirname, 'renderer', 'index.html'),
        Object.keys(query).length ? { query } : undefined
    );

    mainWindow.once('ready-to-show', () => {
        mainWindow.show();

        // test hook: `--capture` renders the current page to a PNG and exits,
        // which works even while the window is behind a fullscreen game.
        if (process.argv.includes('--capture')) {
            setTimeout(async () => {
                try {
                    const image = await mainWindow.webContents.capturePage();
                    fs.writeFileSync(
                        process.env.FUSE_CAPTURE || path.join(process.cwd(), 'capture.png'),
                        image.toPNG()
                    );
                } catch (err) {
                    console.error('capture failed', err);
                }

                app.exit(0);
            }, 3500);
        }

        if (isDev) {
            mainWindow.webContents.openDevTools({ mode: 'detach' });
        }

        if (store.lastWindow?.maximized) {
            mainWindow.maximize();
        }
    });

    const persistBounds = () => {
        if (!mainWindow || mainWindow.isDestroyed()) return;

        // minimised windows report -32000 bounds; persisting those makes the next
        // launch open off-screen.
        if (mainWindow.isMinimized() || mainWindow.isFullScreen()) return;

        const bounds = mainWindow.getBounds();

        if (bounds.x < -10000 || bounds.y < -10000) return;

        config.patch({
            lastWindow: {
                x: bounds.x,
                y: bounds.y,
                width: bounds.width,
                height: bounds.height,
                maximized: mainWindow.isMaximized(),
            },
        });
    };

    mainWindow.on('resize', persistBounds);
    mainWindow.on('move', persistBounds);
    mainWindow.on('closed', () => {
        mainWindow = null;
    });

    // Never let the renderer navigate away or open new windows.
    mainWindow.webContents.setWindowOpenHandler(({ url }) => {
        if (/^https?:\/\//i.test(url)) {
            shell.openExternal(url);
        }

        return { action: 'deny' };
    });

    mainWindow.webContents.on('will-navigate', (event, url) => {
        if (!url.startsWith('file://')) {
            event.preventDefault();

            if (/^https?:\/\//i.test(url)) {
                shell.openExternal(url);
            }
        }
    });
}

function broadcast(channel, payload) {
    if (mainWindow && !mainWindow.isDestroyed()) {
        mainWindow.webContents.send(channel, payload);
    }
}

// ---------------------------------------------------------------- single instance

app.setAppUserModelId('ProjectFuse.Launcher');

const gotLock = app.requestSingleInstanceLock();

if (!gotLock) {
    app.quit();
} else {
    app.on('second-instance', () => {
        if (mainWindow) {
            if (mainWindow.isMinimized()) mainWindow.restore();
            mainWindow.focus();
        }
    });

    app.whenReady().then(() => {
        config.init(app.getPath('userData'));
        leaderboard.init(app.getPath('userData'));
        startMatchResults();
        auth.init({
            getWindow: () => mainWindow,
            dataDir: app.getPath('userData'),
        });
        processes.init({
            projectRoot: path.resolve(__dirname, '..', '..'),
            settings: config,
            onLog: (entry) => broadcast('runtime:log', entry),
            onState: (state) => broadcast('runtime:state', state),
        });

        createWindow();

        app.on('activate', () => {
            if (BrowserWindow.getAllWindows().length === 0) createWindow();
        });
    });

    app.on('window-all-closed', () => {
        processes.stopAll();
        if (process.platform !== 'darwin') app.quit();
    });

    app.on('before-quit', () => {
        if (resultsTimer) clearInterval(resultsTimer);
        processes.stopAll();
    });
}

// ---------------------------------------------------------------- IPC

ipcMain.handle('app:info', () => ({
    name: 'Project Fuse',
    version: app.getVersion(),
    electron: process.versions.electron,
    chrome: process.versions.chrome,
    node: process.versions.node,
    platform: process.platform,
    dev: isDev,
}));

ipcMain.handle('window:minimize', () => mainWindow?.minimize());
ipcMain.handle('window:toggle-maximize', () => {
    if (!mainWindow) return false;

    if (mainWindow.isMaximized()) mainWindow.unmaximize();
    else mainWindow.maximize();

    return mainWindow.isMaximized();
});
ipcMain.handle('window:close', () => mainWindow?.close());
ipcMain.handle('window:is-maximized', () => Boolean(mainWindow?.isMaximized()));

ipcMain.handle('settings:get', () => config.load());
ipcMain.handle('settings:set', (_event, patch) => config.patch(patch ?? {}));

ipcMain.handle('auth:status', () => auth.getStatus());
ipcMain.handle('auth:start', () => auth.start());
ipcMain.handle('auth:cancel', () => auth.cancel());
ipcMain.handle('auth:logout', () => auth.logout());
ipcMain.handle('auth:refresh', () => auth.refresh());

ipcMain.handle('build:pick', async () => {
    const result = await dialog.showOpenDialog(mainWindow, {
        title: 'Select your Fortnite 19.10 folder',
        properties: ['openDirectory'],
        buttonLabel: 'Use this build',
    });

    if (result.canceled || result.filePaths.length === 0) return null;

    const inspection = installer.inspectBuild(result.filePaths[0]);

    if (inspection.ok) {
        config.patch({ gameDir: inspection.gameDir, runtimeConfig: path.join(inspection.gameDir, 'ProjectFuse', 'fuse.config.json') });
    }

    return inspection;
});

ipcMain.handle('build:inspect', () => {
    const store = config.load();

    if (store.gameDir) return installer.inspectBuild(store.gameDir);

    // first run: adopt the build the repo config already points at
    try {
        const repoConfig = JSON.parse(
            fs.readFileSync(path.resolve(__dirname, '..', '..', 'config.json'), 'utf8')
        );

        if (repoConfig.fortnite_exe && fs.existsSync(repoConfig.fortnite_exe)) {
            const root = path.dirname(path.dirname(path.dirname(path.dirname(repoConfig.fortnite_exe))));
            const inspection = installer.inspectBuild(root);

            if (inspection.ok) {
                config.patch({ gameDir: inspection.gameDir });
            }

            return inspection;
        }
    } catch {
        /* no repo config */
    }

    return installer.inspectBuild('');
});

ipcMain.handle('build:install', () => {
    const store = config.load();
    const result = installer.installBuild(store.gameDir || '', app.getPath('userData'));

    if (result.ok) {
        config.patch({
            gameDir: result.gameDir,
            runtimeConfig: result.configPath,
        });
    }

    return result;
});

// ------------------------------------------------------------- match results
// The host dll writes one JSON file when a match ends (placement + kills) and
// then exits so the supervisor brings the server back up. This picks the file
// up, scores it on the leaderboard and credits V-Bucks.
let resultsTimer = null;
let lastMatchId = null;

function matchResultPath() {
    return path.join(
        process.env.LOCALAPPDATA || app.getPath('userData'),
        'ProjectFuse',
        'match_result.json'
    );
}

function creditVbucks(amount) {
    if (!amount) return null;

    const profilePath = path.resolve(
        __dirname, '..', '..', 'backend', 'lawinserver', 'profiles', 'common_core.json'
    );

    try {
        const raw = fs.readFileSync(profilePath, 'utf8').replace(/^\uFEFF/, '');
        const profile = JSON.parse(raw);
        const items = profile.items || {};

        // lawin keys V-Bucks as "Currency" with templateId Currency:MtxPurchased
        const key = Object.keys(items).find((name) => {
            const entry = items[name] || {};

            return String(entry.templateId || '').toLowerCase() === 'currency:mtxpurchased' ||
                name.toLowerCase() === 'currency' ||
                name.toLowerCase() === 'currency:mtxpurchased';
        });

        if (!key) return null;

        const before = Number(items[key].quantity) || 0;

        items[key].quantity = before + amount;

        fs.writeFileSync(profilePath, JSON.stringify(profile, null, 2), 'utf8');

        return { before, after: items[key].quantity };
    } catch {
        return null;
    }
}

function fuseLog(message) {
    try {
        fs.appendFileSync(path.join(require('os').tmpdir(), 'fuse-watch.log'), new Date().toISOString() + ' ' + message + '\n');
    } catch {
        /* ignore */
    }
}

function pollMatchResult() {
    let result;

    try {
        result = JSON.parse(fs.readFileSync(matchResultPath(), 'utf8'));
    } catch {
        return;
    }

    const id = String(result.matchId || result.at || '');

    if (!id || id === lastMatchId) return;

    lastMatchId = id;

    const status = auth.getStatus();
    const user = status?.user;

    if (!user) return;

    const recorded = leaderboard.record({
        discordId: user.id,
        name: user.globalName || user.username || result.name || 'Player',
        avatar: user.avatar || null,
        place: Number(result.place) || 100,
        kills: Number(result.kills) || 0,
        won: Boolean(result.won),
        at: new Date(Number(result.at) || Date.now()).toISOString(),
    });

    const vbucks = recorded ? creditVbucks(recorded.vbucks) : null;

    fuseLog('match recorded: ' + JSON.stringify(recorded));

    broadcast('leaderboard:update', {
        entry: recorded,
        vbucks,
        view: leaderboard.list(),
    });
}

function startMatchResults() {
    try {
        fs.mkdirSync(path.dirname(matchResultPath()), { recursive: true });
    } catch {
        /* ignore */
    }

    // ignore whatever is lying around from the previous session
    try {
        lastMatchId = String(JSON.parse(fs.readFileSync(matchResultPath(), 'utf8')).matchId || '');
    } catch {
        lastMatchId = null;
    }

    resultsTimer = setInterval(pollMatchResult, 2000);
}

ipcMain.handle('leaderboard:list', () => leaderboard.list());
ipcMain.handle('leaderboard:record', (_event, result) => leaderboard.record(result));
ipcMain.handle('leaderboard:clear', () => leaderboard.clear());

ipcMain.handle('runtime:status', () => processes.getState());
ipcMain.handle('runtime:launch', () => processes.launch());
ipcMain.handle('runtime:stop', () => processes.stopAll());
ipcMain.handle('runtime:validate', () => processes.validateGame());

ipcMain.handle('shell:open-external', (_event, url) => {
    if (typeof url === 'string' && /^https?:\/\//i.test(url)) {
        return shell.openExternal(url);
    }

    return false;
});

// auth module pushes state changes to the renderer
// Keep the in-game display name in sync with the Discord account.
function applyIngameName(user) {
    if (!user) return;

    const name = (user.globalName || user.username || '').trim();

    if (!name) return;

    const iniPath = path.resolve(__dirname, '..', '..', 'backend', 'lawinserver', 'Config', 'config.ini');

    try {
        let ini = fs.readFileSync(iniPath, 'utf8');
        const before = ini;

        ini = ini.replace(/^bUseConfigDisplayName=.*$/m, 'bUseConfigDisplayName=true');
        ini = ini.replace(/^displayName=.*$/m, `displayName=${name}`);

        if (ini !== before) {
            fs.writeFileSync(iniPath, ini, 'utf8');
            console.log(`[fuse] in-game name set to ${name}`);
        }
    } catch {
        /* lawin not installed next to the launcher - ignore */
    }
}

auth.on('status', (status) => {
    broadcast('auth:status', status);

    if (status.state === 'authenticated') {
        applyIngameName(status.user);
    }
});
