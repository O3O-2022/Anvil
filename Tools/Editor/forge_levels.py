"""
**Level Builder in the editor — bake a spec into a real map, re-bake its gameplay actors, move or remove baked actors.**
Editor Python (`import unreal`), runs headless: `python Plugins/Forge/Tools/forge.py level make|rebake|move|remove …` or
`UnrealEditor-Cmd <project> -run=pythonscript -script="Plugins/Forge/Tools/Editor/forge_levels.py make Range --force"`.

    make <spec…> [--force | --backup] [--dest=/Game/Levels]   spec (`Config/Levels/<name>.lvl`) → `/Game/Levels/<name>.umap`: daylight (movable —
                                                              never baked, specs change too often), one Level Builder instance, gameplay actors
                                                              baked into the map (outliner `LevelBuilder/<kind>`). An existing map is never
                                                              overwritten without `--force` (or `--backup` keeps it as `<name>_Old`)
    rebake <map…> [--check] [--old=<folder>]                  delete the baked `LevelBuilder/…` actors and bake them again from the *current*
                                                              spec file. With `--old` (`<map>_before.lvl` files) actors that are on neither the
                                                              old spec spot are taken as hand-moved and that map is skipped. `--check` = report only
    move <map> <class word> <x m> <y m> [<class> <x> <y> …]   move baked actors (x · y only — height and rotation stay)
    remove <map> <class word> [<class word> …]                delete baked actors whose class name contains the word

Why: a map baked once is where people hand-tune things, so re-baking the whole map from the spec would wipe that — these make the small
changes (a moved base, a removed vehicle) without touching anything else.

**Game hooks** — a project wrapper imports this module and passes functions: `after_bake(spec, map_path)` (e.g. a PlayerStart on the team-0
spawn, extra assets), `game_mode` (class path for the world settings), `lighting` (per-spec sun · fog), `log_tag`.
"""
import os
import re
import sys

import unreal

MAP_DIR = "/Game/Levels"
_TAG = ["[ForgeLevels]"]


def log(text):
    unreal.log(f"{_TAG[0]} {text}")


def warn(text):
    unreal.log_warning(f"{_TAG[0]} {text}")


def error(text):
    unreal.log_error(f"{_TAG[0]} {text}")


def spawn(cls, location=(0, 0, 0), rotation=(0, 0, 0), label=None, folder="Lighting"):
    actor = unreal.EditorLevelLibrary.spawn_actor_from_class(cls, unreal.Vector(*location), unreal.Rotator(*rotation))
    if label:
        actor.set_actor_label(label)
    if folder:
        actor.set_folder_path(folder)
    return actor


def daylight(preset=None):
    """Movable sun · sky atmosphere · real-time sky light · height fog · unbound post volume. `preset` keys: pitch · yaw · intensity ·
    color (linear rgb) · fog · fog_color.

    Without a sky light the shade goes dead and the fog turns the screen milky (the first empty maps had only sun · atmosphere · fog)."""
    preset = preset or {}
    sun = spawn(unreal.DirectionalLight, (0, 0, 2000), (0, preset.get("pitch", -42.0), preset.get("yaw", 35.0)), "Sun")
    light = sun.get_component_by_class(unreal.DirectionalLightComponent)
    light.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    light.set_editor_property("intensity", preset.get("intensity", 8.0))
    if "color" in preset:
        r, g, b = [int(round(255 * c ** (1 / 2.2))) for c in preset["color"]]
        light.set_editor_property("light_color", unreal.Color(r=r, g=g, b=b, a=255))
    light.set_editor_property("atmosphere_sun_light", True)
    light.set_editor_property("dynamic_shadow_distance_movable_light", 20000.0)
    spawn(unreal.SkyAtmosphere, (0, 0, 0), label="SkyAtmosphere")
    sky = spawn(unreal.SkyLight, (0, 0, 500), label="SkyLight")
    sky_light = sky.get_component_by_class(unreal.SkyLightComponent)
    sky_light.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    sky_light.set_editor_property("real_time_capture", True)
    fog = spawn(unreal.ExponentialHeightFog, (0, 0, -100), label="HeightFog")
    fog_comp = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    fog_comp.set_editor_property("fog_density", preset.get("fog", 0.004))
    fog_comp.set_editor_property("fog_height_falloff", 0.2)
    if "fog_color" in preset:
        fog_comp.set_editor_property("fog_inscattering_luminance", unreal.LinearColor(*preset["fog_color"], 1.0))
    post = spawn(unreal.PostProcessVolume, (0, 0, 0), label="PostProcess")
    post.set_editor_property("unbound", True)


def player_start_on(spawn_class_name, team_property="team_index", team=0, folder="LevelBuilder/Base"):
    """A PlayerStart on the first baked spawn actor of that class/team — play-in-editor needs one. Returns the start (or None)."""
    for actor in unreal.EditorLevelLibrary.get_all_level_actors():
        if actor.get_class().get_name() == spawn_class_name and actor.get_editor_property(team_property) == team:
            at = actor.get_actor_location()
            start = spawn(unreal.PlayerStart, (at.x, at.y, at.z), (0, 0, 0), f"PlayerStart_Team{team}", folder)
            start.set_editor_property("player_start_tag", str(team))
            return start
    return None


def make_level(spec, dest=MAP_DIR, force=False, backup=False, lighting=None, after_bake=None, game_mode=None):
    """One spec → one saved map. Returns the map path, or None when skipped / failed."""
    spec_ref = spec
    name = spec.replace("\\", "/").rsplit("/", 1)[-1]
    if name.endswith(".lvl"):
        name = name[:-4]
    path = f"{dest}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        if backup:
            old = f"{path}_Old"
            n = 2
            while unreal.EditorAssetLibrary.does_asset_exist(old):
                old = f"{path}_Old{n}"
                n += 1
            if not unreal.EditorAssetLibrary.duplicate_asset(path, old):
                error(f"{path} → {old} 복사 실패")
                return None
            unreal.EditorAssetLibrary.save_asset(old, only_if_is_dirty=False)
            if not unreal.EditorAssetLibrary.delete_asset(path):
                error(f"{path} 원본을 못 지웠다(복사본 {old}은 남았다)")
                return None
            log(f"예전 맵은 {old}")
        elif force:
            unreal.EditorAssetLibrary.delete_asset(path)
        else:
            warn(f"{path} 이미 있다 — 덮어쓰려면 --force, 예전 것을 남기려면 --backup")
            return None
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not les.new_level(path):
        error(f"{path} 새 레벨을 못 만들었다")
        return None
    world = unreal.EditorLevelLibrary.get_editor_world()

    (lighting or (lambda _spec: daylight()))(name)

    instance = spawn(unreal.LevelBuilderInstance, (0, 0, 0), label=f"LevelBuilder_{name}", folder="LevelBuilder")
    instance.set_editor_property("spec_name", spec_ref)
    baked = instance.bake_gameplay_actors()
    log(f"스펙 {name}: 게임 액터 {baked}개 굳힘")

    if after_bake:
        after_bake(name, path)
    if game_mode:
        world.get_world_settings().set_editor_property("default_game_mode", unreal.load_class(None, game_mode))

    if not les.save_current_level():
        error(f"{path} 저장 실패")
        return None
    counts = {}
    for actor in unreal.EditorLevelLibrary.get_all_level_actors():
        cls = actor.get_class().get_name()
        counts[cls] = counts.get(cls, 0) + 1
    log(f"{path} 저장 — " + ", ".join(f"{k} {v}" for k, v in sorted(counts.items())))
    return path


def spec_points(path):
    """The gameplay lines' spots (Base · Objective · Actor · Mounted, metres) of a spec file — mirrored twins included."""
    if not os.path.exists(path):
        return None
    mirror, pts = "", []
    for raw in open(path, encoding="utf-8"):
        line = raw.split("#", 1)[0].strip()
        if line.lower().startswith("level"):
            m = re.search(r"\bmirror=(\w+)", line)
            mirror = m.group(1) if m else ""
        if not re.match(r"^(Base|Objective|Actor|Mounted)\b", line):
            continue
        m = re.search(r"\bat\(([-\d.]+),([-\d.]+)\)", line)
        if not m:
            continue
        x, y = float(m.group(1)), float(m.group(2))
        pts.append((x, y))
        if "nomirror" in line:
            continue
        if mirror == "x" and abs(x) > 0.01:
            pts.append((-x, y))
        elif mirror == "point" and (abs(x) > 0.01 or abs(y) > 0.01):
            pts.append((-x, -y))
        elif mirror == "y" and abs(y) > 0.01:
            pts.append((x, -y))
    return pts


def rebake_gameplay(names, check=False, old_dir="", after_bake=None, map_dir=MAP_DIR):
    """Baked maps keep their gameplay actors and the instance does not respawn them at play time (`bSpawnGameplayActors` off — or there
    would be two). So a Base added to the spec never showed up in play. This deletes the `LevelBuilder/…` actors and bakes them again."""
    for name in names:
        world = unreal.EditorLoadingAndSavingUtils.load_map(f"{map_dir}/{name}")
        insts = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.LevelBuilderInstance)
        if not insts:
            warn(f"{name}: 레벨 빌더 없음")
            continue
        inst = insts[0]
        # 맵 밖 배경(`LevelBuilder/Backdrop` — 게임 쪽 스크립트가 따로 놓는다)은 게임 액터가 아니다 — 지우면 굳히기가 다시 세우지 않아 배경이 사라졌다(2026-12-04)
        baked = [a for a in unreal.EditorLevelLibrary.get_all_level_actors()
                 if str(a.get_folder_path()).startswith("LevelBuilder/") and str(a.get_folder_path()) != "LevelBuilder/Backdrop"]
        kinds = {}
        for a in baked:
            k = str(a.get_folder_path()).split("/", 1)[1]
            kinds[k] = kinds.get(k, 0) + 1
        warn(f"{name}: 굳힌 게임 액터 {len(baked)}개 — " + " · ".join(f"{k} {v}" for k, v in sorted(kinds.items())))
        old = spec_points(f"{old_dir}/{name}_before.lvl") if old_dir else None
        if old is not None:
            loc0 = inst.get_actor_location()
            moved = []
            for a in baked:
                if str(a.get_folder_path()).endswith("/Door"):
                    continue
                p = a.get_actor_location()
                x, y = (p.x - loc0.x) / 100.0, (p.y - loc0.y) / 100.0
                if not any(abs(x - ox) < 2.0 and abs(y - oy) < 2.0 for ox, oy in old):
                    moved.append(f"{a.get_actor_label()}({x:.0f},{y:.0f})")
            warn(f"{name}: 옛 스펙 자리에 없는 액터 {len(moved)}개 {moved[:8]}")
            if moved and not check:
                warn(f"{name}: 손질 의심 — 건너뜀")
                continue
        if check:
            continue
        for a in baked:
            a.destroy_actor()
        # 맵에 저장된 스펙 글자가 아니라 지금 파일로 — 안 부르면 옛 글자로 굳혔다(본진이 빠지고 문 수가 줄었다, CombatBox 2026-11-16)
        inst.reload()
        count = inst.bake_gameplay_actors()
        if after_bake:
            after_bake(name, f"{map_dir}/{name}")
        unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
        warn(f"{name}: 다시 굳혔다 — {count}개")


def move_actors(level, moves, map_dir=MAP_DIR):
    """`moves` = [(class word, x m, y m)] — height and rotation stay."""
    if not unreal.EditorLoadingAndSavingUtils.load_map(f"{map_dir}/{level}"):
        warn(f"{level} 못 엶")
        return
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    changed = False
    for cls, x, y in moves:
        hits = [a for a in actors if cls.lower() in a.get_class().get_name().lower()]
        if not hits:
            warn(f"{level}: {cls} 없음")
            continue
        for a in hits:
            old = a.get_actor_location()
            a.set_actor_location(unreal.Vector(x * 100.0, y * 100.0, old.z), False, False)
            warn(f"{level}: {a.get_actor_label()} ({old.x / 100:.0f}, {old.y / 100:.0f}) → ({x:.0f}, {y:.0f}) m · 높이 {old.z:.0f} 그대로")
            changed = True
    if changed:
        unreal.EditorLoadingAndSavingUtils.save_current_level()
        warn(f"{level} 저장")


def remove_actors(level, words, map_dir=MAP_DIR):
    words = [w.lower() for w in words]
    if not unreal.EditorLoadingAndSavingUtils.load_map(f"{map_dir}/{level}"):
        warn(f"{level} 못 엶")
        return
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    gone = []
    for a in sub.get_all_level_actors():
        name = a.get_class().get_name().lower()
        if any(w in name for w in words):
            gone.append(f"{a.get_actor_label()}({a.get_class().get_name()})")
            sub.destroy_actor(a)
    if gone:
        unreal.EditorLoadingAndSavingUtils.save_current_level()
    warn(f"{level}: 지움 {len(gone)} — {', '.join(gone) if gone else '없음'}")


def set_log_tag(tag):
    _TAG[0] = tag


def cli(argv):
    words = [a for a in argv if not a.startswith("--")]
    flags = [a for a in argv if a.startswith("--")]
    opt = lambda key, default="": next((f.split("=", 1)[1] for f in flags if f.startswith(f"--{key}=")), default)  # noqa: E731
    if not words:
        warn(__doc__)
        return
    verb, rest = words[0], words[1:]
    if verb == "make":
        dest = opt("dest", MAP_DIR).rstrip("/")
        for spec in rest:
            make_level(spec, dest, force="--force" in flags, backup="--backup" in flags)
    elif verb == "rebake":
        rebake_gameplay(rest, check="--check" in flags, old_dir=opt("old"), map_dir=opt("dir", MAP_DIR))
    elif verb == "move":
        move_actors(rest[0], [(rest[i], float(rest[i + 1]), float(rest[i + 2])) for i in range(1, len(rest) - 2, 3)], opt("dir", MAP_DIR))
    elif verb == "remove":
        remove_actors(rest[0], rest[1:], opt("dir", MAP_DIR))
    else:
        warn(f"모르는 명령 {verb} — make · rebake · move · remove")


if __name__ == "__main__":
    cli(sys.argv[1:])
