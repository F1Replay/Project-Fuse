const fuse = window.fuse;

const el = (selector, root = document) => root.querySelector(selector);
const els = (selector, root = document) => [...root.querySelectorAll(selector)];

const state = {
    auth: null,
    runtime: null,
    settings: null,
    info: null,
    validation: null,
    logs: [],
};

const MAX_LOG_LINES = 220;

// ------------------------------------------------------------------ helpers

function formatDate(value) {
    if (!value) return '—';

    try {
        return new Date(value).toLocaleString(undefined, {
            dateStyle: 'medium',
            timeStyle: 'short',
        });
    } catch {
        return '—';
    }
}

function setScreen(name) {
    document.body.dataset.screen = name;
    el('#screen-login').hidden = name !== 'login';
    el('#screen-app').hidden = name !== 'app';
    el('#titlebar').hidden = false;
}

function setLoginState(message, isError = false) {
    const node = el('#login-state');
    node.textContent = message;
    node.classList.toggle('is-error', Boolean(isError));
}

function setBusy(busy) {
    el('#discord-btn').classList.toggle('is-busy', busy);
    el('#discord-btn').disabled = busy;
}

function setDot(node, mode) {
    node.classList.remove('is-on', 'is-off', 'is-warn');
    node.classList.add(mode);
}

function pushLog(entry) {
    state.logs.push(entry);

    if (state.logs.length > MAX_LOG_LINES) {
        state.logs.splice(0, state.logs.length - MAX_LOG_LINES);
    }

    const output = el('#log-output');

    if (output) {
        const stamp = new Date(entry.at || Date.now()).toLocaleTimeString();
        output.textContent += `${stamp}  [${entry.scope}] ${entry.message}\n`;
        output.scrollTop = output.scrollHeight;
    }
}

// -------------------------------------------------------------------- views

const views = ['home', 'library', 'ranked', 'news', 'settings'];

function showView(name) {
    if (!views.includes(name)) return;

    els('.tab').forEach((tab) => tab.classList.toggle('is-active', tab.dataset.view === name));
    els('.view').forEach((view) => view.classList.toggle('is-active', view.id === `view-${name}`));
}

// --------------------------------------------------------------------- auth

function renderAuth(status) {
    state.auth = status;

    const user = status.user;

    if (status.state === 'authenticated' && user) {
        setScreen('app');
        renderProfile(user, status);
        renderSettingsAuth(status);
        return;
    }

    if (status.state === 'unauthenticated' || status.state === 'error' || status.state === 'expired') {
        setScreen('login');
    }

    renderSettingsAuth(status);

    switch (status.state) {
        case 'authorizing':
            setBusy(true);
            setLoginState('Opening Discord in your browser...');
            break;
        case 'waiting':
            setBusy(true);
            setLoginState('Waiting for you to approve Fuse in Discord...');
            break;
        case 'refreshing':
            setBusy(true);
            setLoginState('Refreshing your session...');
            break;
        case 'expired':
            setBusy(false);
            setLoginState('Your session expired. Sign in again to continue.', true);
            break;
        case 'error':
            setBusy(false);
            setLoginState(status.error || 'Discord sign-in failed. Please try again.', true);
            break;
        default:
            setBusy(false);

            if (!status.configured) {
                setLoginState(
                    'No Discord application ID set. Open Settings once you have one, or set FUSE_DISCORD_CLIENT_ID.',
                    true
                );
            } else {
                setLoginState('Sign in to continue to your library.');
            }
    }
}

function renderProfile(user, status) {
    const avatar = el('#profile-avatar');
    const name = el('#profile-name');

    name.textContent = user.globalName || user.username;
    avatar.style.backgroundImage = user.avatar ? `url("${user.avatar}")` : '';

    el('#menu-name').textContent = user.globalName || user.username;
    el('#menu-id').textContent = `@${user.username}`;
    el('#menu-status').textContent = status.expiresAt
        ? `Session valid until ${formatDate(status.expiresAt)}`
        : 'Connected to Discord';
}

function renderSettingsAuth(status) {
    const labels = {
        unauthenticated: 'Not connected',
        authorizing: 'Opening Discord...',
        waiting: 'Waiting for approval...',
        refreshing: 'Refreshing...',
        authenticated: 'Connected',
        expired: 'Session expired',
        error: 'Sign-in error',
    };

    el('#settings-auth').textContent = labels[status.state] || status.state;
    el('#settings-user-id').textContent = status.user ? status.user.id : '—';
    el('#settings-scopes').textContent = status.scopes || '—';
    el('#settings-expiry').textContent = formatDate(status.expiresAt);
}

// ------------------------------------------------------------------ runtime

function renderRuntime(runtime) {
    state.runtime = runtime;

    const heroStatus = el('#hero-status');

    heroStatus.classList.toggle('is-error', Boolean(runtime.lastError));
    heroStatus.textContent = runtime.lastError
        ? runtime.lastError
        : runtime.game.running
            ? 'Session active - host and client are running.'
            : 'Ready. Play installs the runtime if needed, then starts the session.';
}

// ------------------------------------------------------------------ settings

function applySettings(settings) {
    state.settings = settings;

    document.body.dataset.reduced = settings.reduceMotion ? 'true' : 'false';
    el('#reduce-motion').checked = Boolean(settings.reduceMotion);
    el('#auto-backend').checked = settings.startBackendWithGame !== false;
    el('#client-id').value = settings.discordClientId || '';
    el('#redirect-port').value = settings.discordRedirectPort || 53682;
    el('#redirect-hint').textContent = `http://127.0.0.1:${settings.discordRedirectPort || 53682}/callback`;
}

async function saveDiscordSettings() {
    const clientId = el('#client-id').value.trim();
    const port = Number(el('#redirect-port').value) || 53682;

    const settings = await fuse.settings.set({ discordClientId: clientId, discordRedirectPort: port });

    applySettings(settings);

    const status = await fuse.auth.status();
    renderAuth(status);

    renderBuild(await fuse.build.inspect());
    renderLeaderboard(await fuse.leaderboard.list());
}

// -------------------------------------------------------------------- build

function renderSteps(steps) {
    const node = el('#build-steps');

    if (!steps || steps.length === 0) {
        node.hidden = true;
        return;
    }

    node.hidden = false;
    node.innerHTML = '';

    for (const step of steps) {
        const chip = document.createElement('span');
        const failed = String(step.result).startsWith('failed');

        chip.className = `step ${failed ? 'step--fail' : 'step--ok'}`;
        chip.textContent = `${step.step}: ${step.result}`;
        node.appendChild(chip);
    }
}

function renderBuild(inspection) {
    const pill = el('#build-pill');
    const path = el('#build-path');

    if (!inspection || !inspection.ok) {
        pill.textContent = 'Not configured';
        path.textContent =
            (inspection && inspection.reason) ||
            'Point Fuse at your Fortnite 19.10 folder. Play installs the runtime there and launches it.';
        return;
    }

    pill.textContent = inspection.installed ? 'Ready' : 'Build found';
    path.textContent = inspection.gameDir;

    const diagInstall = el('#diag-install');

    if (diagInstall) {
        diagInstall.textContent = inspection.gameDir;
    }

    const libraryStatus = el('#library-status');

    if (libraryStatus) {
        libraryStatus.textContent = inspection.installed
            ? `Installed - ${inspection.gameDir}`
            : `Build found - ${inspection.gameDir}`;
    }

    el('#hero-status').classList.remove('is-error');
    el('#hero-status').textContent = inspection.installed
        ? 'Runtime installed. Play starts the session.'
        : 'Build found. Play installs the runtime first.';
}

async function pickBuild() {
    const inspection = await fuse.build.pick();

    if (!inspection) return;

    renderBuild(inspection);
}

// -------------------------------------------------------------- leaderboard

function renderLeaderboard(data) {
    const board = el('#board-body');
    const mini = el('#mini-board');

    board.innerHTML = '';
    mini.innerHTML = '';

    if (!data.players.length) {
        board.innerHTML = '<tr><td colspan="7" class="board__empty">No matches recorded yet - play a session and results land here.</td></tr>';
        mini.innerHTML = '<li class="mini-board__empty">No matches recorded yet.</li>';
        return;
    }

    for (const player of data.players) {
        const row = document.createElement('tr');
        row.innerHTML = `
            <td>${player.rank}</td>
            <td>${player.name}</td>
            <td>${player.points}</td>
            <td>${player.wins}</td>
            <td>${player.kills}</td>
            <td>${player.matches}</td>
            <td>${player.vbucksEarned}</td>
        `;
        board.appendChild(row);
    }

    for (const player of data.players.slice(0, 3)) {
        const item = document.createElement('li');
        item.innerHTML = `
            <span class="mini-board__rank">${player.rank}</span>
            <span class="mini-board__name">${player.name}</span>
            <span class="mini-board__pts">${player.points}</span>
        `;
        mini.appendChild(item);
    }
}

// --------------------------------------------------------------------- boot

async function boot() {
    state.info = await fuse.app.info();
    state.settings = await fuse.settings.get();

    applySettings(state.settings);

    el('#diag-version').textContent = `${state.info.name} ${state.info.version} - Electron ${state.info.electron}`;
    el('#diag-runtime').textContent = `Node ${state.info.node} - Chromium ${state.info.chrome}`;

    const status = await fuse.auth.status();
    renderAuth(status);

    renderBuild(await fuse.build.inspect());
    renderLeaderboard(await fuse.leaderboard.list());

    if (status.state === 'authenticated') {
        renderRuntime(await fuse.runtime.status());
    }

    fuse.leaderboard.onUpdate((payload) => {
        if (payload?.view) renderLeaderboard(payload.view);

        const entry = payload?.entry;

        if (!entry) return;

        const earned = payload.vbucks ? ` ? +${entry.vbucks} V-Bucks` : '';
        const place = `#${entry.player.matches ? entry.player.matches : ''}`;

        el('#hero-status').classList.remove('is-error');
        el('#hero-status').textContent =
            `${entry.player.name} placed ${place}, ${entry.player.kills} kills ? +${entry.gained} pts${earned}`;
    });

    fuse.auth.onStatus(renderAuth);
    fuse.runtime.onState(renderRuntime);
    fuse.runtime.onLog((entry) => {
        pushLog(entry);
        followLaunchLog(entry);
    });

    el('#log-output').textContent = '';
}

// ------------------------------------------------------------------- wiring

el('#discord-btn').addEventListener('click', async () => {
    el('#discord-btn').classList.remove('is-shake');

    const status = await fuse.auth.start();

    if (status.state === 'error') {
        el('#discord-btn').classList.add('is-shake');
    }
});

els('.tab').forEach((tab) => tab.addEventListener('click', () => showView(tab.dataset.view)));

el('#profile-btn').addEventListener('click', (event) => {
    event.stopPropagation();

    const menu = el('#profile-menu');
    const open = menu.hidden;

    menu.hidden = !open;
    el('#profile-btn').setAttribute('aria-expanded', String(open));
});

document.addEventListener('click', () => {
    el('#profile-menu').hidden = true;
    el('#profile-btn').setAttribute('aria-expanded', 'false');
});

el('#profile-menu').addEventListener('click', async (event) => {
    const action = event.target.closest('[data-action]')?.dataset.action;

    if (action === 'logout') {
        const status = await fuse.auth.logout();
        renderAuth(status);
    }

    if (action === 'settings') {
        showView('settings');
    }
});

// ------------------------------------------------------------------ launching
// The whole start takes 1-2 minutes (DLL copy, backend, headless host, client),
// so the button carries the state and a clock while it happens.
let launchClock = null;
let launchStartedAt = 0;
let launchMessage = '';

function paintLaunch() {
    const elapsed = Math.floor((Date.now() - launchStartedAt) / 1000);
    const clock = `${Math.floor(elapsed / 60)}:${String(elapsed % 60).padStart(2, '0')}`;

    el('#hero-status').textContent = `${launchMessage} - ${clock}`;
}

function setLaunching(active, message) {
    const button = el('#play-btn');

    button.classList.toggle('is-launching', active);
    button.disabled = active;
    el('#play-label').textContent = active ? 'Launching' : 'Play';

    if (!active) {
        clearInterval(launchClock);
        launchClock = null;
        return;
    }

    launchMessage = message || 'Launching';

    if (!launchClock) {
        launchStartedAt = Date.now();
        launchClock = setInterval(paintLaunch, 500);
    }

    paintLaunch();
}

// the injector narrates its stages; surface them instead of a dead button
function followLaunchLog(entry) {
    if (!el('#play-btn').classList.contains('is-launching')) return;

    const message = String(entry.message || '');

    if (message.includes('backend already listening') || message.includes('backend up')) {
        launchMessage = 'Backend up ? starting server';
    } else if (message.includes('launch [host]') || message.includes('[host] pid')) {
        launchMessage = 'Server starting';
    } else if (message.includes('injecting reboot_dll') || message.includes('waiting 14s')) {
        launchMessage = 'Server up ? launching game';
    } else if (message.includes('launch [game]') || message.includes('[game] pid')) {
        launchMessage = 'Game launching (this is the slow part)';
    } else if (message.includes('supervising')) {
        launchMessage = 'Game window coming up';

        clearTimeout(followLaunchLog.done);
        followLaunchLog.done = setTimeout(() => setLaunching(false), 45000);
    } else {
        return;
    }

    paintLaunch();
}

async function installAndPlay() {
    el('#hero-status').classList.remove('is-error');
    setLaunching(true, 'Preparing the build');

    try {
        const install = await fuse.build.install();

        if (!install.ok) {
            setLaunching(false);
            el('#hero-status').classList.add('is-error');
            el('#hero-status').textContent = install.reason || 'Install failed.';
            return;
        }

        renderSteps(install.steps);

        setLaunching(true, 'Starting backend and server');

        const runtime = await fuse.runtime.launch();

        if (runtime.lastError) {
            setLaunching(false);
            el('#hero-status').classList.add('is-error');
            el('#hero-status').textContent = runtime.lastError;
            return;
        }

        renderRuntime(runtime);
        setLaunching(true, 'Waiting for the game');
    } catch (err) {
        setLaunching(false);
        el('#hero-status').classList.add('is-error');
        el('#hero-status').textContent = err.message;
    }
}

el('#play-btn').addEventListener('click', installAndPlay);

el('#library-play').addEventListener('click', () => el('#play-btn').click());

el('#stop-btn').addEventListener('click', async () => {
    setLaunching(false);
    renderRuntime(await fuse.runtime.stop());
});

el('#logout-btn').addEventListener('click', async () => {
    const status = await fuse.auth.logout();
    renderAuth(status);
});

el('#refresh-session').addEventListener('click', async () => {
    const status = await fuse.auth.refresh();
    renderAuth(status);
});

el('#save-discord').addEventListener('click', saveDiscordSettings);

el('#reduce-motion').addEventListener('change', async (event) => {
    const settings = await fuse.settings.set({ reduceMotion: event.target.checked });
    applySettings(settings);
});

el('#auto-backend').addEventListener('change', async (event) => {
    const settings = await fuse.settings.set({ startBackendWithGame: event.target.checked });
    applySettings(settings);
});

el('#build-choose').addEventListener('click', pickBuild);

el('#build-install').addEventListener('click', async () => {
    const result = await fuse.build.install();

    if (result.ok) {
        renderSteps(result.steps);
        renderBuild(await fuse.build.inspect());
        el('#hero-status').textContent = 'Runtime installed. Play starts the session.';
    } else {
        el('#hero-status').classList.add('is-error');
        el('#hero-status').textContent = result.reason || 'Install failed.';
    }
});

el('#clear-board').addEventListener('click', async () => {
    renderLeaderboard(await fuse.leaderboard.clear());
});

els('[data-view-jump]').forEach((button) => {
    button.addEventListener('click', () => showView(button.dataset.viewJump));
});

// soft pointer-follow sheen on every glass surface
document.addEventListener('mousemove', (event) => {
    if (document.body.dataset.reduced === 'true') return;

    const target = event.target.closest('.glass');

    if (!target) return;

    const rect = target.getBoundingClientRect();

    target.style.setProperty('--mx', `${((event.clientX - rect.left) / rect.width) * 100}%`);
    target.style.setProperty('--my', `${((event.clientY - rect.top) / rect.height) * 100}%`);
}, { passive: true });

els('[data-win]').forEach((button) => {
    button.addEventListener('click', () => {
        const action = button.dataset.win;

        if (action === 'minimize') fuse.window.minimize();
        if (action === 'maximize') fuse.window.toggleMaximize();
        if (action === 'close') fuse.window.close();
    });
});

// keyboard: escape closes the dropdown
document.addEventListener('keydown', (event) => {
    if (event.key === 'Escape') {
        el('#profile-menu').hidden = true;
        el('#profile-btn').setAttribute('aria-expanded', 'false');
    }
});

const params = new URLSearchParams(location.search);

// dev hook: `--demo=launching` renders the launching state for screenshots
if (params.get('demo') === 'launching') {
    setTimeout(() => setLaunching(true, 'Game launching (this is the slow part)'), 300);
}

const initialView = params.get('view');

if (initialView) {
    showView(initialView);
}

boot().catch((err) => {
    setScreen('login');
    setLoginState(`Launcher failed to initialise: ${err.message}`, true);
});
