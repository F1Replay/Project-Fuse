'use strict';

const fs = require('fs');
const path = require('path');

// Arena-style scoring for the launcher leaderboard.
// Points are hype-flavoured, not the in-game arena numbers.
const SCORING = {
    kill: 10,
    win: 60,
    placement: {
        1: 60, // same as a win, kept explicit for clarity
        2: 45,
        3: 35,
        4: 25,
        5: 25,
        6: 15,
        7: 15,
        8: 15,
        9: 15,
        10: 15,
        default: 5,
    },
    // Launcher-side economy, mirrored from the server rules.
    vbucksPerKill: 100,
    vbucksPerWin: 300,
};

let dataDir = null;
let cache = null;

function filePath() {
    return path.join(dataDir, 'leaderboard.json');
}

function init(dir) {
    dataDir = dir;

    try {
        fs.mkdirSync(dir, { recursive: true });
    } catch {
        /* ignore */
    }
}

function blank() {
    return { version: 1, players: {}, matches: [] };
}

function load() {
    if (cache) return cache;

    try {
        cache = JSON.parse(fs.readFileSync(filePath(), 'utf8'));
    } catch {
        cache = blank();
    }

    return cache;
}

function save() {
    try {
        fs.writeFileSync(filePath(), JSON.stringify(cache, null, 2), 'utf8');
    } catch {
        /* ignore */
    }
}

function placementPoints(place) {
    const table = SCORING.placement;

    return table[place] ?? table.default;
}

/**
 * Applies one finished match.
 * result: { discordId, name, avatar, place, kills, won, at }
 */
function record(result) {
    if (!result || !result.discordId) return null;

    const data = load();
    const id = String(result.discordId);

    const player = data.players[id] ?? {
        id,
        name: result.name || 'Player',
        avatar: result.avatar || null,
        matches: 0,
        wins: 0,
        kills: 0,
        points: 0,
        vbucksEarned: 0,
        bestPlace: null,
        lastMatchAt: null,
    };

    const kills = Math.max(0, Math.min(99, Number(result.kills) || 0));
    const place = Math.max(1, Math.min(100, Number(result.place) || 100));
    const won = Boolean(result.won) || place === 1;

    const gained = kills * SCORING.kill + placementPoints(place) + (won ? 30 : 0);
    const vbucks = kills * SCORING.vbucksPerKill + (won ? SCORING.vbucksPerWin : 0);

    player.name = result.name || player.name;
    player.avatar = result.avatar || player.avatar;
    player.matches += 1;
    player.wins += won ? 1 : 0;
    player.kills += kills;
    player.points += gained;
    player.vbucksEarned += vbucks;
    player.bestPlace = player.bestPlace === null ? place : Math.min(player.bestPlace, place);
    player.lastMatchAt = result.at || new Date().toISOString();

    data.players[id] = player;

    data.matches.unshift({
        id,
        name: player.name,
        place,
        kills,
        won,
        gained,
        vbucks,
        at: player.lastMatchAt,
    });

    data.matches = data.matches.slice(0, 50);

    save();

    return { player, gained, vbucks };
}

function list() {
    const data = load();

    const players = Object.values(data.players)
        .sort((a, b) => b.points - a.points || b.wins - a.wins || b.kills - a.kills)
        .map((player, index) => ({ ...player, rank: index + 1 }));

    return {
        players,
        recent: data.matches.slice(0, 12),
        scoring: SCORING,
    };
}

function clear() {
    cache = blank();
    save();

    return list();
}

module.exports = { init, record, list, clear, load, SCORING };
