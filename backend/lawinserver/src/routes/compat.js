const Express = require("express");
const express = Express.Router();

// Compatibility endpoints for Chapter 3 (19.x) clients.
//
// LawinServerV1 predates these routes. The C3 client calls them during login
// and, when they 404, it parks at "Fetching dynamic content" because the
// profile token never validates. Everything here is either a 204 (fire and
// forget) or an empty list shape the client already tolerates.

// --- profile token ------------------------------------------------------
// The one that actually gates login.
express.post("/fortnite/api/game/v2/profileToken/verify/:accountId", async (req, res) => {
    res.status(204).end();
});

express.post("/fortnite/api/game/v2/profileToken/verify/*", async (req, res) => {
    res.status(204).end();
});

// --- social profile service --------------------------------------------
express.put("/profile/languages", async (req, res) => {
    res.status(204).end();
});

express.put("/profile/play_region", async (req, res) => {
    res.status(204).end();
});

express.put("/profile/privacy_settings", async (req, res) => {
    res.status(204).end();
});

// --- recent players / interactions -------------------------------------
express.get("/friends/api/v1/:accountId/recent/fortnite", async (req, res) => {
    res.json([]);
});

express.get("/api/v2/interactions/aggregated/Fortnite/:accountId", async (req, res) => {
    res.json({ friends: [] });
});

express.get("/api/v2/interactions/latest/Fortnite/:accountId", async (req, res) => {
    res.json({ friends: [] });
});

// --- avatars ------------------------------------------------------------
// The client asks for avatars by account id and renders a fallback if the
// list is empty; an id-shaped entry is better than none.
express.get("/v1/avatar/fortnite/ids", async (req, res) => {
    const raw = req.query.accountIds || "";
    const ids = String(raw).split(",").filter(Boolean);

    res.json(ids.map((accountId) => ({
        accountId: accountId,
        avatarId: accountId
    })));
});

express.get("/v1/avatar/fortnite/ids/:accountId", async (req, res) => {
    res.json({
        accountId: req.params.accountId,
        avatarId: req.params.accountId
    });
});

module.exports = express;
