const fs = require("fs");
const path = require("path");

const ROOT = path.join(__dirname, "..", "..");
const CONFIG_FILE = path.join(ROOT, "Config", "catalog_config.json");
const STATE_FILE = path.join(ROOT, "Config", "shop_state.json");
const PATHS_FILE = path.join(ROOT, "Config", "shop_paths.json");

// Where the game dumped its cosmetic item definitions (type|name|rarity|art).
// The launcher writes Config/shop_paths.json on install; FUSE_GAME_DIR overrides.
function dumpFile() {
    const candidates = [];

    if (process.env.FUSE_GAME_DIR) {
        candidates.push(path.join(process.env.FUSE_GAME_DIR, "FortniteGame", "Binaries", "Win64", "Cosmetics.txt"));
    }

    try {
        const paths = JSON.parse(fs.readFileSync(PATHS_FILE, "utf8"));

        if (paths.gameDir) {
            candidates.push(path.join(paths.gameDir, "FortniteGame", "Binaries", "Win64", "Cosmetics.txt"));
        }
    } catch {
        /* not configured */
    }

    for (const candidate of candidates) {
        if (fs.existsSync(candidate)) return candidate;
    }

    return null;
}

// How many of each type rotate into the daily shop.
const COUNTS = {
    AthenaCharacter: 24,
    AthenaPickaxe: 16,
    AthenaGlider: 8,
    AthenaItemWrap: 3,
};

// Standard item shop prices per rarity (EFortRarity: 0 rare-ish .. 6 series).
// Researched values: outfits 800/1200/1500/2000, tools+gliders 500/800/1200/1500,
// wraps 300/500/700/700.
const PRICES = {
    AthenaCharacter: { 0: 800, 1: 800, 2: 1200, 3: 1500, 4: 2000, 5: 2000, 6: 1500 },
    AthenaPickaxe: { 0: 500, 1: 500, 2: 800, 3: 1200, 4: 1500, 5: 1500, 6: 800 },
    AthenaGlider: { 0: 500, 1: 500, 2: 800, 3: 1200, 4: 1500, 5: 1500, 6: 800 },
    AthenaItemWrap: { 0: 300, 1: 300, 2: 500, 3: 700, 4: 700, 5: 700, 6: 500 },
};

function todayKey() {
    return new Date().toISOString().slice(0, 10);
}

// deterministic PRNG so the same day always rolls the same shop
function mulberry32(a) {
    return function () {
        a |= 0;
        a = (a + 0x6d2b79f5) | 0;
        let t = Math.imul(a ^ (a >>> 15), 1 | a);
        t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
        return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
    };
}

function parseDump() {
    const DUMP_FILE = dumpFile();

    if (!DUMP_FILE) return null;

    const pools = {};

    for (const type of Object.keys(COUNTS)) pools[type] = [];

    const lines = fs.readFileSync(DUMP_FILE, "utf8").split(/\r?\n/);

    for (const line of lines) {
        const parts = line.split("|");
        if (parts.length < 3) continue;

        const [type, name, rarity, asset] = parts;

        if (!pools[type] || !name) continue;

        // skip non-purchasable / debug entries
        if (/random|test|dev|default|placeholder|template|master|_LOD/i.test(name)) continue;
        if (/CID_NPC|_NPC_|_Bot_|_Boss_/i.test(name)) continue;
        if (!/^(CID_|Pickaxe_|Glider_|Wrap_)/.test(name)) continue;

        const r = parseInt(rarity, 10);
        if (Number.isNaN(r) || r < 0) continue;

        pools[type].push({ name, rarity: r, asset: asset || "" });
    }

    return pools;
}

function buildConfig(day, pools) {
    const rand = mulberry32(parseInt(day.replace(/-/g, ""), 10));
    const out = {};
    let n = 1;

    for (const type of Object.keys(COUNTS)) {
        const pool = pools[type].slice();

        for (let i = pool.length - 1; i > 0; i--) {
            const j = Math.floor(rand() * (i + 1));
            [pool[i], pool[j]] = [pool[j], pool[i]];
        }

        // prefer items that actually have shop art, so the tile never renders blank
        const withArt = pool.filter((p) => p.asset && p.asset.length > 0);
        const picks = (withArt.length >= COUNTS[type] ? withArt.slice(0, COUNTS[type]) : pool.slice(0, COUNTS[type]));

        for (const pick of picks) {
            const templateId = `${type}:${pick.name}`;
            const table = PRICES[type];
            const price = table[pick.rarity] !== undefined ? table[pick.rarity] : table[3];

            out[`daily${n}`] = {
                itemGrants: [templateId],
                displayAssetPath: pick.asset || "",
                NewDisplayAssetPath: pick.asset || "",
                price,
            };

            n++;
        }
    }

    return out;
}

function ensureDailyShop() {
    const day = todayKey();

    try {
        if (fs.existsSync(STATE_FILE)) {
            const state = JSON.parse(fs.readFileSync(STATE_FILE, "utf8"));
            if (state.day === day && fs.existsSync(CONFIG_FILE)) return false;
        }
    } catch (e) {
        // fall through and regenerate
    }

    const pools = parseDump();

    if (!pools) {
        console.log("[shop] no Cosmetics.txt dump yet, keeping current catalog config");
        return false;
    }

    const config = buildConfig(day, pools);
    const total = Object.keys(config).length;

    if (total === 0) {
        console.log("[shop] dump produced no usable items, keeping current catalog config");
        return false;
    }

    fs.writeFileSync(CONFIG_FILE, JSON.stringify(config, null, 4));
    fs.writeFileSync(STATE_FILE, JSON.stringify({ day, generated: new Date().toISOString(), offers: total }, null, 2));

    console.log(`[shop] rolled ${total} offers for ${day}`);
    return true;
}

// next UTC midnight, so the "ends in" timer on the shop reads like a real daily
function nextResetIso() {
    const now = new Date();
    const next = new Date(Date.UTC(now.getUTCFullYear(), now.getUTCMonth(), now.getUTCDate() + 1, 0, 0, 0, 0));
    return next.toISOString().replace(/\.\d{3}Z$/, ".000Z");
}

module.exports = { ensureDailyShop, nextResetIso };
