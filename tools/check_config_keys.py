#!/usr/bin/env python3
"""Config lint: every PlayerbotDungeonSim.* key the code reads must be documented in the .conf.dist,
and every documented key must be read by the code. Needs no build.

Usage: python3 tools/check_config_keys.py
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CONF = ROOT / "conf" / "mod_playerbot_dungeon_sim.conf.dist"

# Old key names that are still read as a fallback and are deliberately not documented.
LEGACY_KEYS = {
    "PlayerbotDungeonSim.PersonalLoot.ItemsPerBoss",   # renamed to ItemsPerKill
}

KEY = r"PlayerbotDungeonSim\.[A-Za-z0-9_.]+"


def main() -> int:
    read = set()
    for path in sorted((ROOT / "src").rglob("*.cpp")):
        read |= set(re.findall(r'"(' + KEY + r')"', path.read_text(encoding="utf-8")))
    documented = set(re.findall(r"^\s*(" + KEY + r")\s*=", CONF.read_text(encoding="utf-8"), re.M))

    undocumented = sorted(read - documented - LEGACY_KEYS)
    unused = sorted(documented - read)
    for key in undocumented:
        print(f"ERROR: {key} is read by the code but missing from {CONF.name}")
    for key in unused:
        print(f"ERROR: {key} is documented in {CONF.name} but never read by the code")
    if undocumented or unused:
        return 1
    print(f"config keys check: OK ({len(read)} keys read, {len(documented)} documented, {len(LEGACY_KEYS)} legacy alias)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
