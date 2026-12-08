'use strict';

const fs = require('fs');
const path = require('path');

const DEFAULTS = {
    lastWindow: null,
    discordClientId: '',
    discordRedirectPort: 53682,
    gameDir: '',
    reduceMotion: false,
    startBackendWithGame: true,
    startMinimized: false,
};

let dataDir = null;
let cache = null;

function filePath() {
    return path.join(dataDir, 'settings.json');
}

function init(dir) {
    dataDir = dir;

    try {
        fs.mkdirSync(dir, { recursive: true });
    } catch {
        /* ignore */
    }
}

function load() {
    if (cache) return cache;

    try {
        const raw = fs.readFileSync(filePath(), 'utf8');
        cache = { ...DEFAULTS, ...JSON.parse(raw) };
    } catch {
        cache = { ...DEFAULTS };
    }

    return cache;
}

function save(next) {
    cache = next;

    try {
        fs.writeFileSync(filePath(), JSON.stringify(next, null, 2), 'utf8');
    } catch {
        /* ignore */
    }

    return cache;
}

function patch(changes) {
    const current = load();

    return save({ ...current, ...changes });
}

function get(key) {
    return load()[key];
}

module.exports = { init, load, save, patch, get, DEFAULTS };
