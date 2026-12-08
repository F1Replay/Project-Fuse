'use strict';

const { EventEmitter } = require('events');
const crypto = require('crypto');
const http = require('http');
const fs = require('fs');
const path = require('path');
const { shell, safeStorage } = require('electron');

const config = require('./config');

const DISCORD_AUTHORIZE = 'https://discord.com/oauth2/authorize';
const DISCORD_TOKEN = 'https://discord.com/api/v10/oauth2/token';
const DISCORD_ME = 'https://discord.com/api/v10/users/@me';
const SCOPES = ['identify'];

const SESSION_FILE = 'session.bin';
const STATE_TTL_MS = 10 * 60 * 1000;

const emitter = new EventEmitter();

let dataDir = null;
let pending = null; // { verifier, state, server, port, createdAt }
let session = null;
let lastError = null;
let statusState = 'unauthenticated';

function init(options) {
    dataDir = options.dataDir;
    session = readSession();

    if (session) {
        statusState = isExpired(session) ? 'expired' : 'authenticated';
    }

    setStatus(statusState);
}

function emitStatus() {
    emitter.emit('status', getStatus());
}

function setStatus(state, error = null) {
    statusState = state;
    lastError = error;
    emitStatus();
}

function on(event, handler) {
    emitter.on(event, handler);
}

// ------------------------------------------------------------------ storage

function sessionPath() {
    return path.join(dataDir, SESSION_FILE);
}

function canEncrypt() {
    try {
        return safeStorage.isEncryptionAvailable();
    } catch {
        return false;
    }
}

function readSession() {
    try {
        const raw = fs.readFileSync(sessionPath());
        const decoded = canEncrypt() ? safeStorage.decryptString(raw) : raw.toString('utf8');

        return JSON.parse(decoded);
    } catch {
        return null;
    }
}

function writeSession(value) {
    try {
        const json = JSON.stringify(value);

        if (canEncrypt()) {
            fs.writeFileSync(sessionPath(), safeStorage.encryptString(json));
        } else {
            fs.writeFileSync(sessionPath(), json, 'utf8');
        }
    } catch {
        /* ignore */
    }
}

function clearSession() {
    try {
        fs.unlinkSync(sessionPath());
    } catch {
        /* ignore */
    }
}

// ------------------------------------------------------------------ helpers

function base64url(buffer) {
    return buffer
        .toString('base64')
        .replace(/\+/g, '-')
        .replace(/\//g, '_')
        .replace(/=+$/, '');
}

function createVerifier() {
    return base64url(crypto.randomBytes(48)); // 64 chars
}

function createChallenge(verifier) {
    return base64url(crypto.createHash('sha256').update(verifier).digest());
}

function clientId() {
    return (
        process.env.FUSE_DISCORD_CLIENT_ID ||
        config.get('discordClientId') ||
        ''
    ).trim();
}

function redirectUri(port) {
    return `http://127.0.0.1:${port}/callback`;
}

function isExpired(value) {
    if (!value?.expiresAt) return false;

    return Date.now() > value.expiresAt - 60 * 1000;
}

function publicUser(user) {
    if (!user) return null;

    return {
        id: user.id,
        username: user.username,
        globalName: user.global_name || null,
        discriminator: user.discriminator || '0',
        avatar: user.avatar
            ? `https://cdn.discordapp.com/avatars/${user.id}/${user.avatar}.${user.avatar.startsWith('a_') ? 'gif' : 'png'}?size=256`
            : null,
        bannerColor: user.banner_color || null,
    };
}

// ------------------------------------------------------------------ flow

async function start() {
    if (pending) {
        cancel();
    }

    const id = clientId();

    if (!id) {
        setStatus('error', 'No Discord application ID configured. Add one in Settings.');
        return getStatus();
    }

    const port = Number(config.get('discordRedirectPort')) || 53682;
    const verifier = createVerifier();
    const challenge = createChallenge(verifier);
    const state = base64url(crypto.randomBytes(24));

    setStatus('authorizing');

    return new Promise((resolve) => {
        let settled = false;

        const server = http.createServer((req, res) => {
            const url = new URL(req.url, `http://127.0.0.1:${port}`);

            if (url.pathname !== '/callback') {
                res.writeHead(404).end('Not found');
                return;
            }

            const returnedState = url.searchParams.get('state');
            const code = url.searchParams.get('code');
            const error = url.searchParams.get('error');

            const respond = (title, message) => {
                res.writeHead(200, { 'Content-Type': 'text/html; charset=utf-8' });
                res.end(`<!doctype html><html><head><meta charset="utf-8"><title>${title}</title>
<style>
  :root { color-scheme: dark }
  body { margin:0; height:100vh; display:grid; place-items:center;
         background:radial-gradient(120% 120% at 20% 0%, #1a1530 0%, #090A0F 60%);
         font-family:'Segoe UI Variable','Segoe UI',system-ui,sans-serif; color:#EDECF5 }
  .card { padding:44px 52px; border-radius:22px; text-align:center;
          background:rgba(255,255,255,0.06); border:1px solid rgba(255,255,255,0.12);
          backdrop-filter: blur(22px); box-shadow:0 30px 80px rgba(0,0,0,0.45) }
  h1 { margin:0 0 10px; font-size:20px; letter-spacing:-0.01em }
  p { margin:0; color:rgba(237,236,245,0.62); font-size:14px }
  .dot { width:34px; height:34px; margin:0 auto 18px; border-radius:11px;
         background:linear-gradient(160deg,#8B7CFF,#5f4fd8) }
</style></head><body><div class="card"><div class="dot"></div>
<h1>${title}</h1><p>${message}</p></div></body></html>`);
            };

            if (error) {
                respond('Authorization cancelled', 'You can close this tab and try again in Fuse.');

                if (!settled) {
                    settled = true;
                    cleanup();
                    setStatus('error', `Discord returned: ${error}`);
                    resolve(getStatus());
                }
                return;
            }

            if (!returnedState || returnedState !== state) {
                respond('Invalid state', 'The authorization response did not match. Please try again.');

                if (!settled) {
                    settled = true;
                    cleanup();
                    setStatus('error', 'Authorization state mismatch. Please try again.');
                    resolve(getStatus());
                }
                return;
            }

            respond('You are signed in', 'You can close this tab and return to Fuse.');

            if (!settled) {
                settled = true;
                cleanup();
                exchangeCode({ code, verifier, port, id })
                    .then(() => resolve(getStatus()))
                    .catch((err) => {
                        setStatus('error', err.message || 'Token exchange failed.');
                        resolve(getStatus());
                    });
            }
        });

        const cleanup = () => {
            try {
                server.close();
            } catch {
                /* ignore */
            }

            if (pending && pending.server === server) {
                pending = null;
            }
        };

        server.on('error', (err) => {
            cleanup();
            setStatus('error', `Could not open the login callback on port ${port}: ${err.message}`);
            resolve(getStatus());
        });

        server.listen(port, '127.0.0.1', () => {
            pending = { verifier, state, server, port, createdAt: Date.now() };

            const authorizeUrl = new URL(DISCORD_AUTHORIZE);
            authorizeUrl.searchParams.set('client_id', id);
            authorizeUrl.searchParams.set('response_type', 'code');
            authorizeUrl.searchParams.set('redirect_uri', redirectUri(port));
            authorizeUrl.searchParams.set('scope', SCOPES.join(' '));
            authorizeUrl.searchParams.set('state', state);
            authorizeUrl.searchParams.set('code_challenge', challenge);
            authorizeUrl.searchParams.set('code_challenge_method', 'S256');
            authorizeUrl.searchParams.set('prompt', 'consent');

            shell.openExternal(authorizeUrl.toString());

            setStatus('waiting');
        });

        // safety: if the browser never comes back, do not hang forever
        const timeout = setTimeout(() => {
            if (settled) return;

            settled = true;
            cleanup();
            setStatus('error', 'Authorization timed out. Please try again.');
            resolve(getStatus());
        }, STATE_TTL_MS);

        server.on('close', () => clearTimeout(timeout));
    });
}

async function exchangeCode({ code, verifier, port, id }) {
    if (!code) {
        throw new Error('Discord did not return an authorization code.');
    }

    const body = new URLSearchParams({
        client_id: id,
        grant_type: 'authorization_code',
        code,
        redirect_uri: redirectUri(port),
        code_verifier: verifier,
    });

    const response = await fetch(DISCORD_TOKEN, {
        method: 'POST',
        headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
        body,
    });

    if (!response.ok) {
        const text = await response.text().catch(() => '');
        throw new Error(`Token exchange failed (${response.status}). ${text}`.trim());
    }

    const token = await response.json();

    const user = await fetchUser(token.access_token);

    session = {
        accessToken: token.access_token,
        refreshToken: token.refresh_token || null,
        scope: token.scope || SCOPES.join(' '),
        tokenType: token.token_type || 'Bearer',
        expiresAt: Date.now() + (Number(token.expires_in) || 3600) * 1000,
        user: publicUser(user),
        rawUser: user,
        createdAt: Date.now(),
    };

    writeSession(session);
    setStatus('authenticated');
}

async function fetchUser(accessToken) {
    const response = await fetch(DISCORD_ME, {
        headers: { Authorization: `Bearer ${accessToken}` },
    });

    if (!response.ok) {
        throw new Error(`Could not load your Discord profile (${response.status}).`);
    }

    return response.json();
}

async function refresh() {
    if (!session?.refreshToken) {
        setStatus('expired', 'Your session expired. Please sign in again.');
        return getStatus();
    }

    setStatus('refreshing');

    try {
        const body = new URLSearchParams({
            client_id: clientId(),
            grant_type: 'refresh_token',
            refresh_token: session.refreshToken,
        });

        const response = await fetch(DISCORD_TOKEN, {
            method: 'POST',
            headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
            body,
        });

        if (!response.ok) {
            throw new Error(`Refresh failed (${response.status}).`);
        }

        const token = await response.json();

        session = {
            ...session,
            accessToken: token.access_token,
            refreshToken: token.refresh_token || session.refreshToken,
            expiresAt: Date.now() + (Number(token.expires_in) || 3600) * 1000,
        };

        writeSession(session);
        setStatus('authenticated');
    } catch (err) {
        clearSession();
        session = null;
        setStatus('expired', err.message || 'Session expired.');
    }

    return getStatus();
}

function cancel() {
    if (pending) {
        try {
            pending.server.close();
        } catch {
            /* ignore */
        }

        pending = null;
    }

    if (statusState === 'authorizing' || statusState === 'waiting' || statusState === 'refreshing') {
        setStatus(session ? 'authenticated' : 'unauthenticated');
    }

    return getStatus();
}

function logout() {
    cancel();
    clearSession();
    session = null;
    setStatus('unauthenticated');
    return getStatus();
}

function getStatus() {
    const configured = Boolean(clientId());

    return {
        state: statusState,
        configured,
        error: lastError,
        user: session ? session.user : null,
        expiresAt: session?.expiresAt ?? null,
        scopes: session?.scope ?? null,
        redirectPort: Number(config.get('discordRedirectPort')) || 53682,
    };
}

async function ensureFresh() {
    if (!session) return getStatus();

    if (isExpired(session)) {
        return refresh();
    }

    return getStatus();
}

module.exports = {
    init,
    start,
    cancel,
    logout,
    refresh,
    getStatus,
    ensureFresh,
    on,
};
