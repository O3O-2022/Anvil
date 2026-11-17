"""
**Where the level specs are, and the project's prop palette** — shared by the engine-free level tools in this folder
(`cover_gaps.py` · `fill_field_cover.py` · `fill_forests.py` · `field_network.py` · `dirt_roads_to_paint.py` · `plot_spec.py`).

- Project root: `FORGE_PROJECT` (a `.uproject` or its folder), else the nearest folder with a `*.uproject` above the current folder or this file.
- Spec folder: `FORGE_LEVEL_DIR`, else `<Project>/Config/Levels` (the Level Builder default).
- **Prop palette** — the generators write `Prop <Name>` lines, and prop names come from *your* Level Builder prop list
  (Project Settings ▸ Level Builder ▸ Props). Put the names your project uses in `<spec folder>/LevelTools.json`; keys you leave out keep the
  defaults below (the names the tools were first written with — change them if your props are called differently):

      {"rock": "Rock", "bush": "Bush", "tree_broad": "TreeBroad", "tree_pine": "TreePine",
       "solid_props": ["Jersey", "Hesco", …],          props that count as cover (cover_gaps)
       "blocking_props": ["Hesco", "Jersey", …]}        props hedgerows keep clear of (field_network)

Standard library only.
"""
import glob
import json
import os


def _find_root():
    env = os.environ.get("FORGE_PROJECT")
    if env:
        env = os.path.abspath(env)
        return os.path.dirname(env) if env.endswith(".uproject") else env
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
LEVEL_DIR = os.environ.get("FORGE_LEVEL_DIR") or os.path.join(ROOT, "Config", "Levels")

DEFAULT_PALETTE = {
    "rock": "Rock",
    "bush": "Bush",
    "tree_broad": "TreeBroad",
    "tree_pine": "TreePine",
    "solid_props": ["Jersey", "Hesco", "Sandbags", "Tank", "Boulder", "Rock", "FallenLog", "Tires", "Crate", "CrateLong", "Pallets",
                    "TreeBroad", "TreePine", "Spruce", "Birch"],
    "blocking_props": ["Hesco", "Jersey", "Tank", "PipeRack"],
}


def _load_palette():
    palette = dict(DEFAULT_PALETTE)
    try:
        with open(os.path.join(LEVEL_DIR, "LevelTools.json"), encoding="utf-8") as f:
            palette.update(json.load(f))
    except (OSError, ValueError):
        pass
    return palette


PALETTE = _load_palette()


def spec_path(name):
    """`Borderland` · `Borderland.lvl` · a path → the spec file."""
    if os.path.sep in name or "/" in name:
        return name if name.endswith(".lvl") else name + ".lvl"
    return os.path.join(LEVEL_DIR, name if name.endswith(".lvl") else name + ".lvl")


def saved_dir(*parts):
    return os.path.join(ROOT, "Saved", *parts)
