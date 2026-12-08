'use strict';

const { contextBridge, ipcRenderer } = require('electron');

const invoke = (channel, payload) => ipcRenderer.invoke(channel, payload);

contextBridge.exposeInMainWorld('fuse', {
    app: {
        info: () => invoke('app:info'),
    },
    window: {
        minimize: () => invoke('window:minimize'),
        toggleMaximize: () => invoke('window:toggle-maximize'),
        close: () => invoke('window:close'),
        isMaximized: () => invoke('window:is-maximized'),
    },
    settings: {
        get: () => invoke('settings:get'),
        set: (patch) => invoke('settings:set', patch),
    },
    auth: {
        status: () => invoke('auth:status'),
        start: () => invoke('auth:start'),
        cancel: () => invoke('auth:cancel'),
        logout: () => invoke('auth:logout'),
        refresh: () => invoke('auth:refresh'),
        onStatus: (handler) => {
            const listener = (_event, status) => handler(status);
            ipcRenderer.on('auth:status', listener);
            return () => ipcRenderer.removeListener('auth:status', listener);
        },
    },
    leaderboard: {
        list: () => invoke('leaderboard:list'),
        record: (result) => invoke('leaderboard:record', result),
        clear: () => invoke('leaderboard:clear'),
        onUpdate: (handler) => {
            const listener = (_event, payload) => handler(payload);
            ipcRenderer.on('leaderboard:update', listener);
            return () => ipcRenderer.removeListener('leaderboard:update', listener);
        },
    },
    build: {
        pick: () => invoke('build:pick'),
        inspect: () => invoke('build:inspect'),
        install: () => invoke('build:install'),
    },
    runtime: {
        status: () => invoke('runtime:status'),
        launch: () => invoke('runtime:launch'),
        stop: () => invoke('runtime:stop'),
        validate: () => invoke('runtime:validate'),
        onLog: (handler) => {
            const listener = (_event, entry) => handler(entry);
            ipcRenderer.on('runtime:log', listener);
            return () => ipcRenderer.removeListener('runtime:log', listener);
        },
        onState: (handler) => {
            const listener = (_event, state) => handler(state);
            ipcRenderer.on('runtime:state', listener);
            return () => ipcRenderer.removeListener('runtime:state', listener);
        },
    },
    openExternal: (url) => invoke('shell:open-external', url),
});
