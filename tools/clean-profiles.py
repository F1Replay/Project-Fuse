"""Turns a used LawinServer profile set into a fresh one for a release.

The server ships its profiles as plain JSON, so whatever the last player did
(locker, stats, purchases, V-Bucks) is baked in. This strips it back to an
empty account that still has the structure the client expects.

    python tools/clean-profiles.py <profiles-dir>
"""

import json
import os
import shutil
import sys
from datetime import datetime, timezone

# items that must survive the wipe: the locker itself, emptied
KEEP_TEMPLATES = {"cosmeticlocker:cosmeticlocker_athena"}

# athena stat values for a fresh account
ATHENA_RESET = {
    "accountLevel": 1,
    "level": 1,
    "book_level": 1,
    "book_xp": 0,
    "book_purchased": False,
    "battlestars": 0,
    "battlestars_season_total": 0,
    "style_points": 0,
    "alien_style_points": 0,
    "lifetime_wins": 0,
    "season_match_boost": 1,
    "season_friend_match_boost": 1,
    "mfa_reward_claimed": False,
    "past_seasons": [],
    "purchased_bp_offers": [],
    "party_assist_quest": "",
    "pinned_quest": "",
}


def now():
    return datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%S.") + \
        f"{datetime.now(timezone.utc).microsecond // 1000:03d}Z"


def empty_locker(item):
    slots = (item.get("attributes") or {}).get("locker_slots_data", {}).get("slots", {})

    for slot in slots.values():
        slot["items"] = [""]
        slot.pop("activeVariants", None)


def clean_athena(profile):
    items = profile.get("items") or {}
    kept = {}

    for key, item in items.items():
        template = str(item.get("templateId", "")).lower()

        if template in KEEP_TEMPLATES:
            empty_locker(item)
            kept[key] = item

    profile["items"] = kept

    stats = profile.setdefault("stats", {}).setdefault("attributes", {})
    stats.update(ATHENA_RESET)
    stats["loadouts"] = list(kept.keys())
    stats["active_loadout_index"] = 0
    stats["quest_manager"] = {"dailyLoginInterval": now(), "dailyQuestRerolls": 1}

    profile["rvn"] = 1
    profile["commandRevision"] = 1
    profile["updated"] = now()


def clean_common_core(profile):
    stats = profile.setdefault("stats", {}).setdefault("attributes", {})

    for key in ("mtx_purchase_history", "gift_history", "ban_history", "daily_purchases",
                "monthly_purchases", "in_app_purchases", "mtx_affiliate"):
        stats.pop(key, None)

    stats["mtx_affiliate"] = ""
    stats["allowed_to_receive_gifts"] = True
    stats["allowed_to_send_gifts"] = True
    stats["mfa_enabled"] = False
    stats["current_mtx_platform"] = "EpicPC"
    stats["inventory_limit_bonus"] = 0

    for key, item in (profile.get("items") or {}).items():
        if str(item.get("templateId", "")).lower().startswith("currency:"):
            item["quantity"] = 0

    profile["rvn"] = 1
    profile["commandRevision"] = 1
    profile["updated"] = now()


def clean_stw(profile):
    """Save the World is disabled in this build - keep the files parseable."""
    profile["items"] = {}

    stats = profile.setdefault("stats", {}).setdefault("attributes", {})
    stats["inventory_limit_bonus"] = 0
    stats.pop("daily_rewards", None)
    stats.pop("collection_book", None)

    profile["rvn"] = 1
    profile["commandRevision"] = 1
    profile["updated"] = now()


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 1

    root = sys.argv[1]
    backup = root.rstrip("\\/") + "-backup-" + datetime.now().strftime("%Y%m%d-%H%M%S")

    shutil.copytree(root, backup)
    print("backup:", backup)

    for name in os.listdir(root):
        if not name.endswith(".json"):
            # .bak files from older edits do not belong in a release
            os.remove(os.path.join(root, name))
            continue

        path = os.path.join(root, name)
        profile = json.load(open(path, encoding="utf-8"))
        profile_id = profile.get("profileId", name[:-5])

        if profile_id == "athena":
            clean_athena(profile)
        elif profile_id == "common_core":
            clean_common_core(profile)
        elif profile_id in ("profile0", "campaign", "theater0", "outpost0", "metadata",
                            "collections", "collection_book_people0",
                            "collection_book_schematics0", "common_public", "creative"):
            clean_stw(profile)
        else:
            print("skip", name)
            continue

        with open(path, "w", encoding="utf-8") as handle:
            json.dump(profile, handle, indent=2)

        print(f"{profile_id}: items={len(profile['items'])}")

    return 0


if __name__ == "__main__":
    sys.exit(main())
