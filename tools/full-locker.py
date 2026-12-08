"""Fills the athena profile with every cosmetic listed in the client's dump.

    python tools/full-locker.py <athena.json> <Cosmetics.txt>

Existing items are left alone; missing ones are cloned from a same-kind
template so the attributes match what 19.10 expects.
"""

import copy
import json
import sys
import uuid


def load_dump(path):
    by_type = {}

    with open(path, encoding="utf-8", errors="ignore") as handle:
        for line in handle:
            parts = line.strip().split("|")

            if len(parts) < 2:
                continue

            kind, name = parts[0].strip(), parts[1].strip()

            if not kind or not name:
                continue

            by_type.setdefault(kind, []).append(name)

    return by_type


def template_for(items, kind):
    for item in items.values():
        template = str(item.get("templateId", ""))

        if template.startswith(kind + ":"):
            return item

    return None


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 1

    profile_path, dump_path = sys.argv[1], sys.argv[2]

    profile = json.load(open(profile_path, encoding="utf-8"))
    items = profile.setdefault("items", {})

    have = set()

    for item in items.values():
        have.add(str(item.get("templateId", "")))

    dump = load_dump(dump_path)
    added = 0

    for kind, names in dump.items():
        template = template_for(items, kind)

        if not template:
            print(f"no template for {kind}, skipping {len(names)} entries")
            continue

        for name in names:
            template_id = f"{kind}:{name}"

            if template_id in have:
                continue

            item = copy.deepcopy(template)
            item["templateId"] = template_id
            item["quantity"] = 1

            attributes = item.setdefault("attributes", {})
            attributes["item_seen"] = True
            attributes["variants"] = []
            attributes["favorite"] = False
            attributes.pop("template_id", None)

            items[uuid.uuid4().hex.upper()] = item
            have.add(template_id)
            added += 1

    profile["rvn"] = int(profile.get("rvn", 0)) + 1
    profile["commandRevision"] = int(profile.get("commandRevision", 0)) + 1

    with open(profile_path, "w", encoding="utf-8") as handle:
        json.dump(profile, handle, separators=(",", ":"))

    print(f"items: {len(items)} (added {added})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
