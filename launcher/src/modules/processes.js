'use strict';

const { spawn, execFile } = require('child_process');
const fs = require('fs');
const path = require('path');
const net = require('net');

const config = require('./config');

const state = {
    backend: { running: false, pid: null, startedAt: null },
    game: { running: false, pid: null, startedAt: null },
    lastError: null,
};

let projectRoot = null;
let settingsRef = null;
let backendProcess = null;
let injectorProcess = null;
let onLog = () => {};
let onState = () => {};

function init(options) {
    projectRoot = options.projectRoot;
    settingsRef = options.settings || null;
    onLog = options.onLog || onLog;
    onState = options.onState || onState;
}

function emitState() {
    onState(getState());
}

function getState() {
    return JSON.parse(JSON.stringify(state));
}

function log(scope, message) {
    onLog({
        scope,
        message: String(message).replace(/\r?\n$/, ''),
        at: new Date().toISOString(),
    });
}

// ------------------------------------------------------------------ helpers

function readInjectorConfig() {
    // installed runtime first (build/ProjectFuse/fuse.config.json), then the
    // repo config.json used during development.
    const installed = settingsRef?.get?.('runtimeConfig');

    const candidates = [installed, path.join(projectRoot, 'config.json')].filter(Boolean);

    for (const configPath of candidates) {
        try {
            return JSON.parse(fs.readFileSync(configPath, 'utf8'));
        } catch {
            /* try next */
        }
    }

    return null;
}

function portOpen(port, host = '127.0.0.1', timeout = 400) {
    return new Promise((resolve) => {
        const socket = new net.Socket();
        let settled = false;

        const done = (result) => {
            if (settled) return;
            settled = true;
            socket.destroy();
            resolve(result);
        };

        socket.setTimeout(timeout);
        socket.once('connect', () => done(true));
        socket.once('timeout', () => done(false));
        socket.once('error', () => done(false));
        socket.connect(port, host);
    });
}

function commandExists(command) {
    return new Promise((resolve) => {
        execFile('where', [command], { windowsHide: true }, (err) => resolve(!err));
    });
}

// The MSI ships its own interpreters (runtime\node.exe, runtime\python\python.exe)
// so a machine without Node.js or Python still works. PATH is the dev fallback.
function bundledPath(...parts) {
    if (!projectRoot) return null;

    const candidate = path.join(projectRoot, 'runtime', ...parts);

    return fs.existsSync(candidate) ? candidate : null;
}

function nodeBinary() {
    return bundledPath('node.exe') || (process.platform === 'win32' ? 'node.exe' : 'node');
}

function pythonBinary() {
    if (process.platform === 'win32') {
        return bundledPath('python', 'python.exe') || 'python';
    }

    return bundledPath('python', 'bin', 'python3') || 'python3';
}

function spawnLogged(scope, command, args, options = {}) {
    const child = spawn(command, args, {
        cwd: options.cwd || projectRoot,
        windowsHide: options.windowsHide ?? true,
        env: { ...process.env, ...(options.env || {}) },
    });

    const relay = (stream) => {
        let buffer = '';

        stream.on('data', (chunk) => {
            buffer += chunk.toString('utf8');

            const lines = buffer.split(/\r?\n/);
            buffer = lines.pop() ?? '';

            for (const line of lines) {
                if (line.trim()) log(scope, line.trim());
            }
        });
    };

    relay(child.stdout);
    relay(child.stderr);

    child.on('exit', (code) => log(scope, `process exited with code ${code}`));
    child.on('error', (err) => log(scope, `spawn error: ${err.message}`));

    return child;
}

// ------------------------------------------------------------------ backend

async function startBackend() {
    if (state.backend.running) return true;

    const cfg = readInjectorConfig();
    const backend = cfg?.backend;

    if (!backend?.cwd) {
        log('backend', 'no backend configuration found in config.json');
        return false;
    }

    if (await portOpen(backend.port || 3551)) {
        log('backend', `already listening on ${backend.port || 3551}`);
        state.backend.running = true;
        emitState();
        return true;
    }

    backendProcess = spawnLogged('backend', nodeBinary(), splitArgs(backend.cmd || 'index.js'), {
        cwd: backend.cwd,
    });

    state.backend.running = true;
    state.backend.pid = backendProcess.pid;
    state.backend.startedAt = Date.now();
    emitState();

    backendProcess.on('exit', () => {
        state.backend.running = false;
        state.backend.pid = null;
        emitState();
    });

    // wait for the port to answer so the game does not race the backend
    for (let attempt = 0; attempt < 40; attempt += 1) {
        if (await portOpen(backend.port || 3551)) {
            log('backend', 'ready');
            return true;
        }

        await new Promise((resolve) => setTimeout(resolve, 250));
    }

    log('backend', 'did not become ready in time');
    return false;
}

function splitArgs(commandLine) {
    return String(commandLine)
        .match(/"[^"]+"|\S+/g)
        ?.map((part) => part.replace(/^"|"$/g, '')) ?? [];
}

// ------------------------------------------------------------------ game

async function validateGame() {
    const cfg = readInjectorConfig();
    const exe = cfg?.fortnite_exe;

    if (!exe) {
        return { ok: false, reason: 'No game executable configured.' };
    }

    if (!fs.existsSync(exe)) {
        return { ok: false, reason: `Game executable not found at ${exe}` };
    }

    const stats = fs.statSync(exe);

    return {
        ok: true,
        path: exe,
        size: stats.size,
        modifiedAt: stats.mtime.toISOString(),
        dlls: Object.entries(cfg?.dlls ?? {}).map(([key, value]) => ({
            key,
            path: value,
            present: fs.existsSync(value),
        })),
    };
}

async function launch() {
    if (state.game.running) {
        log('game', 'game already running');
        return getState();
    }

    state.lastError = null;

    const validation = await validateGame();

    if (!validation.ok) {
        state.lastError = validation.reason;
        log('game', validation.reason);
        emitState();
        return getState();
    }

    for (const dll of validation.dlls) {
        if (!dll.present) {
            log('game', `warning: ${dll.key} missing at ${dll.path}`);
        }
    }

    if (config.get('startBackendWithGame')) {
        await startBackend();
    }

    const python = pythonBinary();

    if (python === 'python' && !(await commandExists('python'))) {
        state.lastError = 'Python was not found - reinstall Project Fuse.';
        log('game', state.lastError);
        emitState();
        return getState();
    }

    const installedConfig = settingsRef?.get?.('runtimeConfig');
    const injectorDir = installedConfig ? path.dirname(installedConfig) : projectRoot;

    injectorProcess = spawnLogged('game', python, ['custom_injector.py'], {
        cwd: injectorDir,
        windowsHide: true,
    });

    state.game.running = true;
    state.game.pid = injectorProcess.pid;
    state.game.startedAt = Date.now();
    emitState();

    injectorProcess.on('exit', (code) => {
        state.game.running = false;
        state.game.pid = null;

        if (code !== 0) {
            state.lastError = `Injector exited with code ${code}.`;
        }

        emitState();
    });

    return getState();
}

function stopAll() {
    const kill = (child, label) => {
        if (!child || child.killed) return;

        try {
            if (process.platform === 'win32') {
                spawn('taskkill', ['/pid', String(child.pid), '/T', '/F'], { windowsHide: true });
            } else {
                child.kill('SIGTERM');
            }

            log(label, 'stopped');
        } catch {
            /* ignore */
        }
    };

    kill(injectorProcess, 'game');
    kill(backendProcess, 'backend');

    injectorProcess = null;
    backendProcess = null;

    state.game.running = false;
    state.backend.running = false;
    emitState();
}

module.exports = { init, getState, launch, stopAll, validateGame, startBackend };
