"""
**레벨 스펙을 위에서 본 그림으로** — 에디터 없이(콘텐츠가 없는 기계에서도) 맵 배치를 본다.

    python Plugins/Forge/Tools/Levels/plot_spec.py Woods [Factory …] [--out 폴더] [--zoom 가운데x,가운데y,가로,세로] [--notes 글파일] [--suffix 꼬리]

`Config/Levels/<이름>.lvl`을 읽어 대칭(`mirror=x · y · point`)까지 펼쳐 그린다 → `Saved/LevelBuilder/<이름>_plan<꼬리>.png`.
큰 맵은 전체 그림에서 건물이 점이 된다 — `--zoom`으로 한 구역만. `--notes`는 줄마다 `x y 글`(사람에게 보일 때 구역 이름표).
숲 구역(초록) · 길(판) · 물 · 건물(가구 종류 글자) · 벽 · 엄폐(낮은 노랑 · 높은 주황) · 거점(원 · 이름) · 본진 · 기관총 · 소품(점).

레벨 빌더의 검사(`LB.Check` — 시야선 · 걸어서 거리 · 공정성)를 대신하지 않는다. 그건 엔진이 실제 모양으로 잰다 — 이것은 **배치를 눈으로 보는** 것뿐이다.
건물 안(계단 · 칸막이 · 가구)은 안 펼친다(엔진 쪽 코드) — 겉 네모만.
"""
import math
import os
import re
import sys

import matplotlib

matplotlib.use("Agg")
import matplotlib.patches as patches  # noqa: E402
import matplotlib.pyplot as plt  # noqa: E402

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lvl_project  # noqa: E402

ROOT = lvl_project.ROOT
CALL = re.compile(r"^(\w+)\(([^)]*)\)$")


def parse(path):
    level = {"size": (60.0, 40.0), "mirror": "", "name": os.path.splitext(os.path.basename(path))[0]}
    shapes = []
    with open(path, encoding="utf-8") as f:
        for raw in f:
            line = raw.split("#", 1)[0].strip()
            if not line:
                continue
            tokens = line.split()
            kind = tokens[0].lower()
            shape = {"kind": kind, "at": (0.0, 0.0), "size": None, "rot": 0.0, "z": 0.0, "props": {}, "words": [], "radius": 0.0}
            for t in tokens[1:]:
                m = CALL.match(t)
                if m:
                    nums = [float(x) for x in m.group(2).split(",") if x.strip()]
                    key = m.group(1).lower()
                    if key == "at":
                        shape["at"] = (nums[0], nums[1])
                    elif key == "size":
                        shape["size"] = tuple(nums)
                    elif key in ("rot", "yaw"):
                        shape["rot"] = nums[0]
                    elif key == "z":
                        shape["z"] = nums[0]
                    elif key == "radius":
                        shape["radius"] = nums[0]
                    elif key in ("floors",):
                        shape["props"]["floors"] = nums[0]
                    elif key == "hole" and len(nums) >= 2:
                        # 구멍 난 벽(대기열 33) — 바닥부터 뚫린 틈만 위에서 보인다(밑 높이가 0)
                        shape.setdefault("holes", []).append((nums[0], nums[1], nums[2] if len(nums) >= 3 else 0.0))
                    elif key == "broken":
                        shape["props"]["broken"] = nums[0]
                    continue
                if "=" in t:
                    k, v = t.split("=", 1)
                    shape["props"][k.lower()] = v
                    continue
                shape["words"].append(t)
            if kind == "level":
                level["size"] = shape["size"][:2] if shape["size"] else level["size"]
                level["mirror"] = shape["props"].get("mirror", "")
                level["floor"] = shape["props"].get("floor", "")
                continue
            if kind == "terrain":
                level["terrain"] = True
                continue
            shapes.append(shape)
    return level, shapes


def mirrored(shape, mode):
    x, y = shape["at"]
    out = dict(shape)
    out["props"] = dict(shape["props"])
    if mode == "x":
        out["at"] = (-x, y)
        out["rot"] = 180.0 - shape["rot"]
    elif mode == "y":
        out["at"] = (x, -y)
        out["rot"] = -shape["rot"]
    elif mode == "point":
        out["at"] = (-x, -y)
        out["rot"] = shape["rot"] + 180.0
    if "mirrorname" in shape["props"]:
        out["props"]["name"] = shape["props"]["mirrorname"]
    out["mirrored"] = True
    return out


def on_axis(shape, mode):
    x, y = shape["at"]
    return (mode == "x" and abs(x) < 0.01) or (mode == "y" and abs(y) < 0.01) or (mode == "point" and abs(x) < 0.01 and abs(y) < 0.01)


def rect(ax, center, size, rot, **kw):
    w, d = size[0], size[1]
    r = patches.Rectangle((-w / 2, -d / 2), w, d, **kw)
    t = matplotlib.transforms.Affine2D().rotate_deg(rot).translate(*center) + ax.transData
    r.set_transform(t)
    ax.add_patch(r)


def draw(name, out_dir, zoom=None, notes=None, suffix=""):
    path = lvl_project.spec_path(name)
    level, shapes = parse(path)
    mode = level["mirror"]
    everything = []
    for s in shapes:
        everything.append(s)
        if mode and "nomirror" not in [w.lower() for w in s["words"]] and not on_axis(s, mode):
            everything.append(mirrored(s, mode))

    W, H = level["size"]
    view_w, view_h = (zoom[2], zoom[3]) if zoom else (W, H)
    scale = 14.0 / max(view_w, view_h)
    fig, ax = plt.subplots(figsize=(max(6.0, view_w * scale) + 1.5, max(5.0, view_h * scale) + 1.0), dpi=110)
    ground = {"Grass": "#56663f", "Dirt": "#6b5a3d", "Sand": "#a89567", "Metal": "#4b4d4f", "Asphalt": "#3d3d3d"}.get(level.get("floor", ""), "#4a4f45")
    ax.add_patch(patches.Rectangle((-W / 2, -H / 2), W, H, color=ground, zorder=0))

    order = {"mountains": 0, "forest": 1, "platform": 2, "actor": 3, "wall": 4, "block": 4, "cover": 5, "building": 6, "tower": 6, "prop": 7, "mounted": 8, "base": 9, "objective": 9}
    for s in sorted(everything, key=lambda s: order.get(s["kind"], 5)):
        k = s["kind"]
        at, rot = s["at"], s["rot"]
        size = s["size"] or (1, 1)
        if k == "mountains":
            # 산맥 구역 — 둥근 네모의 안쪽(산이 다 솟는 곳)만 옅은 갈색. 실제 능선은 잡음이라 엔진 사진(`mapshot`)으로 본다
            rect(ax, at, (size[0] * 0.8, size[1] * 0.8), rot, color="#7a6a55", alpha=0.45, zorder=0.5, lw=0)
            peak = size[2] if len(size) > 2 else 0
            ax.text(at[0], at[1], f"산 {peak:.0f}m", color="#e8dcc8", fontsize=7, ha="center", va="center", zorder=2)
        elif k == "forest":
            rect(ax, at, size, rot, color="#1f3d1a", alpha=0.75, zorder=1, lw=0)
            dens = s["props"].get("density", "")
            ax.text(at[0], at[1], f"숲 {dens}" if dens else "숲", color="#9fc58f", fontsize=7, ha="center", va="center", zorder=2)
        elif k == "platform":
            mat = s["props"].get("mat", "")
            col = {"Dirt": "#8a7550", "Asphalt": "#2c2c2c", "Wood": "#7a5a35", "Metal": "#5d6164"}.get(mat, "#666666")
            rect(ax, at, size, rot, color=col, zorder=2 if s["z"] < 0.5 else 5, alpha=0.95 if s["z"] < 0.5 else 0.6, lw=0)
        elif k == "actor" and s["words"] and s["words"][0].lower() == "water":
            w = float(s["props"].get("width", 10)) if "width" in s["props"] else 10.0
            ln = float(s["props"].get("length", 10)) if "length" in s["props"] else 10.0
            rect(ax, at, (w, ln), rot, color="#2f6f8f", alpha=0.85, zorder=2, lw=0)
        elif k == "wall" and (s.get("holes") or "broken" in s["props"] or "ruin" in [w.lower() for w in s["words"]]):
            # 무너진 · 구멍 난 벽 — 바닥 틈은 비우고, 무너진 벽은 옅게(위에서 보면 높이를 모른다)
            length = size[0]
            gaps = sorted((u - w / 2, u + w / 2) for u, w, z in s.get("holes", []) if z <= 0.01)
            cuts, a = [], -length / 2
            for g0, g1 in gaps:
                if g0 > a:
                    cuts.append((a, min(g0, length / 2)))
                a = max(a, g1)
            if a < length / 2:
                cuts.append((a, length / 2))
            ruined = "broken" in s["props"] or "ruin" in [w.lower() for w in s["words"]]
            c, sn = math.cos(math.radians(rot)), math.sin(math.radians(rot))
            for a0, a1 in cuts:
                mid = (a0 + a1) / 2
                rect(ax, (at[0] + c * mid, at[1] + sn * mid), (a1 - a0, size[1]), rot, color="#b7b2a4" if ruined else "#9a9a92", zorder=4, lw=0)
        elif k in ("wall", "block"):
            rect(ax, at, size, rot, color="#9a9a92" if k == "wall" else "#7d7f82", zorder=4, lw=0)
        elif k == "cover":
            high = "high" in [w.lower() for w in s["words"]]
            rect(ax, at, size, rot, color="#e08a2c" if high else "#e7cf4a", zorder=5, lw=0)
        elif k in ("building", "tower"):
            floors = int(s["props"].get("floors", 2 if k == "building" else 8))
            rect(ax, at, size, rot, facecolor="#c9c1ad", edgecolor="#2b2b2b", zorder=6, lw=1.2)
            furnish = s["props"].get("furnish", "")
            label = f"{floors}F" + (f"\n{furnish}" if furnish else "")
            ax.text(at[0], at[1], label, color="#222", fontsize=6, ha="center", va="center", zorder=7)
        elif k == "prop":
            ax.plot(at[0], at[1], "o", ms=2.2, color="#d9d2c0", zorder=7)
        elif k == "mounted":
            ax.plot(at[0], at[1], "^", ms=7, color="#ff3b30", zorder=8)
        elif k == "base":
            team = int(s["props"].get("team", 0))
            if s.get("mirrored") and mode:
                team = 1 - team
            col = "#3a7bd5" if team == 0 else "#d5453a"
            ax.add_patch(patches.Circle(at, max(s["radius"], 4) + 6, color=col, alpha=0.5, zorder=9))
            ax.text(at[0], at[1], f"본진 {team}", color="white", fontsize=8, ha="center", va="center", zorder=10, weight="bold")
        elif k == "objective":
            nm = s["props"].get("name") or (s["words"][0] if s["words"] else "?")
            ax.add_patch(patches.Circle(at, max(s["radius"], 4), fill=False, edgecolor="#ffd60a", lw=2, zorder=9))
            ax.text(at[0], at[1], nm, color="#ffd60a", fontsize=11, ha="center", va="center", zorder=10, weight="bold")
        elif k == "actor":
            kind = s["words"][0] if s["words"] else ""
            if kind.lower() == "mine":
                # 지뢰는 수십 개라 이름표 없이 — 대전차는 크게
                anti_tank = s["props"].get("bantitank", "").lower() == "true"
                ax.plot(at[0], at[1], "x", ms=5 if anti_tank else 3, mew=1.2, color="#ff2d55", zorder=8)
                continue
            ax.plot(at[0], at[1], "s", ms=4, color="#8ecae6", zorder=8)
            ax.text(at[0], at[1] + 3, kind, color="#8ecae6", fontsize=5, ha="center", zorder=8)

    for x, y, text in notes or []:
        ax.text(x, y, text, color="white", fontsize=8, ha="center", va="center", zorder=11, weight="bold",
                bbox=dict(boxstyle="round,pad=0.25", fc="#000000", ec="none", alpha=0.72))

    if zoom:
        ax.set_xlim(zoom[0] - zoom[2] / 2, zoom[0] + zoom[2] / 2)
        ax.set_ylim(zoom[1] - zoom[3] / 2, zoom[1] + zoom[3] / 2)
    else:
        ax.set_xlim(-W / 2, W / 2)
        ax.set_ylim(-H / 2, H / 2)
    ax.set_aspect("equal")
    ax.set_title(f"{name} — {W:.0f} × {H:.0f} m" + (f" · mirror={mode}" if mode else ""), fontsize=11)
    ax.tick_params(labelsize=7)
    os.makedirs(out_dir, exist_ok=True)
    out = os.path.join(out_dir, f"{name}_plan{suffix}.png")
    fig.tight_layout()
    fig.savefig(out)
    plt.close(fig)
    print(out)


def main():
    args = sys.argv[1:]
    out_dir = os.path.join(ROOT, "Saved", "LevelBuilder")
    if "--out" in args:
        out_dir = args[args.index("--out") + 1]
        del args[args.index("--out"):args.index("--out") + 2]
    # 한글 이름표 — 윈도에는 맑은 고딕이 있다(없으면 네모로 나와도 그림은 선다).
    for font in ("Malgun Gothic", "AppleGothic", "NanumGothic"):
        try:
            matplotlib.font_manager.findfont(font, fallback_to_default=False)
            plt.rcParams["font.family"] = font
            break
        except Exception:
            continue
    zoom, notes, suffix = None, None, ""
    if "--zoom" in args:
        zoom = [float(v) for v in args[args.index("--zoom") + 1].split(",")]
        del args[args.index("--zoom"):args.index("--zoom") + 2]
    if "--suffix" in args:
        suffix = args[args.index("--suffix") + 1]
        del args[args.index("--suffix"):args.index("--suffix") + 2]
    if "--notes" in args:
        with open(args[args.index("--notes") + 1], encoding="utf-8") as f:
            notes = [(float(p[0]), float(p[1]), p[2].replace("\\n", "\n")) for p in (ln.strip().split(None, 2) for ln in f) if len(p) == 3]
        del args[args.index("--notes"):args.index("--notes") + 2]
    plt.rcParams["axes.unicode_minus"] = False  # 맑은 고딕에 유니코드 빼기 글자가 없어 눈금이 네모로 나왔다
    for name in args or ["Woods"]:
        draw(name, out_dir, zoom, notes, suffix)


if __name__ == "__main__":
    main()
