"""
**forge_guard.py — never overwrite a hand-edited Widget Blueprint with its layout spec.**

`forge.py uibake` (and any project script that re-applies `.layout` specs to existing WBPs) asks this guard first.
A WBP is *not* baked when any of these is true (only `--overwrite` gets past 2 and 3; nothing gets past 1):

  1. its name is in the hand-edited list (default `Config/UI/HandEdited.txt`, one name per line, `#` comments) — the asset is the
     source of truth, fix it in the editor. Commit that file so every machine respects it
  2. the `.uasset` changed after the tool last baked it (sha1 differs from the bake record — someone saved it in the editor)
  3. there is no bake record for it — the tool cannot know whether a human touched it; check, then `--overwrite` once

Why: in the project this came from, one "re-apply all specs" run (120 WBPs) wiped a designer's hand-tuned layouts. People fix small
things directly in the designer to save time — those WBPs must not be silently rebuilt from text.

    python forge_guard.py status [WBP…]     mark WBP…     unmark WBP…     accept WBP… (treat the current asset as tool-baked)

Paths are configurable (`configure(...)` from a wrapper, or environment): `FORGE_HAND_EDITED` (hand list), `FORGE_UIBAKE_RECORD`
(bake record, default `Saved/Forge/UIBake/baked.json` — per machine, not committed), `FORGE_WIDGET_DIRS` (`;`-separated folders under
the project to look for `<WBP>.uasset`, default: search all of `Content/`). Standard library only — editor Python can import it too.
"""
import glob
import hashlib
import json
import os
import sys
import time


def _find_root():
    if os.environ.get("FORGE_PROJECT"):
        p = os.path.abspath(os.environ["FORGE_PROJECT"])
        return os.path.dirname(p) if p.endswith(".uproject") else p
    for start in (os.getcwd(), os.path.dirname(os.path.abspath(__file__))):
        d = os.path.abspath(start)
        while True:
            if glob.glob(os.path.join(d, "*.uproject")):
                return d
            parent = os.path.dirname(d)
            if parent == d:
                break
            d = parent
    return os.path.abspath(os.getcwd())


ROOT = _find_root()
HAND_LIST = os.environ.get("FORGE_HAND_EDITED") or os.path.join(ROOT, "Config", "UI", "HandEdited.txt")
BAKED = os.environ.get("FORGE_UIBAKE_RECORD") or os.path.join(ROOT, "Saved", "Forge", "UIBake", "baked.json")
WIDGET_DIRS = [d for d in (os.environ.get("FORGE_WIDGET_DIRS") or "").split(";") if d]
# 안내 문구에 찍을 명령(감싸는 프로젝트가 제 이름으로 바꾼다 — 예: `python Tools/wbp_guard.py`)
CLI = "python forge_guard.py"
_found = {}


def configure(root=None, hand_list=None, baked=None, widget_dirs=None, cli=None):
    """Wrappers (a project's own tool script) call this once before using the guard."""
    global ROOT, HAND_LIST, BAKED, WIDGET_DIRS, CLI
    if root:
        ROOT = os.path.abspath(root)
    if hand_list:
        HAND_LIST = hand_list
    if baked:
        BAKED = baked
    if widget_dirs is not None:
        WIDGET_DIRS = list(widget_dirs)
    if cli:
        CLI = cli
    _found.clear()


def uasset(name):
    """`<Project>/Content/…/<name>.uasset` — the configured folders first, then a search of Content/ (cached)."""
    for d in WIDGET_DIRS:
        p = os.path.join(ROOT, d, name + ".uasset")
        if os.path.exists(p):
            return p
    if name not in _found:
        hits = glob.glob(os.path.join(ROOT, "Content", "**", name + ".uasset"), recursive=True)
        _found[name] = hits[0] if hits else os.path.join(ROOT, WIDGET_DIRS[0] if WIDGET_DIRS else "Content", name + ".uasset")
    return _found[name]


def sha1(path):
    h = hashlib.sha1()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def hand_list():
    try:
        with open(HAND_LIST, encoding="utf-8") as f:
            return {l.split("#", 1)[0].strip() for l in f if l.split("#", 1)[0].strip()}
    except OSError:
        return set()


def load_baked():
    try:
        with open(BAKED, encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return {}


def _rel(path):
    try:
        return os.path.relpath(path, ROOT)
    except ValueError:
        return path


def reason(name):
    """Why this WBP must not be overwritten (None = safe to bake)."""
    if name in hand_list():
        return f"listed in {_rel(HAND_LIST)} (hand-edited — the asset is the source of truth, edit it in the editor)"
    path = uasset(name)
    if not os.path.exists(path):
        return None  # 새로 만드는 것 — 덮을 것이 없다
    rec = load_baked().get(name)
    if not rec:
        return "no bake record — cannot tell whether it was edited in the designer. If it was not, --overwrite once (then the hash guards it)"
    if rec.get("sha1") != sha1(path):
        return (f"changed since the tool baked it at {rec.get('time', '?')} (saved in the editor) — "
                f"if hand-edited: `{CLI} mark {name}`, if it may be overwritten: --overwrite")
    return None


def record(name, how="bake"):
    """Call right after the tool saved this WBP — remembers its hash so a later editor save is noticed."""
    path = uasset(name)
    if not os.path.exists(path):
        return
    data = load_baked()
    data[name] = {"sha1": sha1(path), "time": time.strftime("%Y-%m-%d %H:%M:%S"), "how": how}
    os.makedirs(os.path.dirname(BAKED), exist_ok=True)
    with open(BAKED, "w", encoding="utf-8") as f:
        json.dump(data, f, ensure_ascii=False, indent=1, sort_keys=True)


def set_mark(names, on):
    current = hand_list()
    try:
        with open(HAND_LIST, encoding="utf-8") as f:
            lines = f.read().splitlines()
    except OSError:
        lines = ["# Hand-edited Widget Blueprints — the asset is the source of truth; uibake / relayout never overwrite these (forge_guard.py)",
                 "# one name per line, text after # is a note"]
    for n in names:
        if on and n not in current:
            lines.append(f"{n}  # {time.strftime('%Y-%m-%d')}")
        if not on:
            lines = [l for l in lines if l.split("#", 1)[0].strip() != n]
    os.makedirs(os.path.dirname(HAND_LIST), exist_ok=True)
    with open(HAND_LIST, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")


def main(argv, normalize=None):
    """CLI. `normalize` turns a short name into the WBP name (default: add `WBP_`)."""
    if not argv or argv[0] not in ("status", "mark", "unmark", "accept"):
        print(__doc__)
        return 1
    normalize = normalize or (lambda n: n if n.startswith("WBP_") else "WBP_" + n)
    verb, names = argv[0], [normalize(n) for n in argv[1:]]
    if verb == "status":
        for n in names or sorted(set(load_baked()) | hand_list()):
            r = reason(n)
            print(f"{n}: {'keep — ' + r if r else 'ok to bake'}")
    elif verb in ("mark", "unmark"):
        set_mark(names, verb == "mark")
        print(f"{verb}: {' '.join(names)} -> {_rel(HAND_LIST)}")
    elif verb == "accept":
        for n in names:
            record(n, "accept")
        print(f"accept: {' '.join(names)} — the current asset now counts as tool-baked")
    return 0


if __name__ == "__main__":
    # 파이프로 나갈 때(에이전트 셸) 윈도 기본 인코딩(cp949)은 기호에서 깨진다 — UTF-8로
    if hasattr(sys.stdout, "reconfigure") and not sys.stdout.isatty():
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    sys.exit(main(sys.argv[1:]))
