# 거점 사이 엄폐 간격(대기열 947 통과 기준 — "거점 사이 300m마다 엄폐물이 있다"). 엔진 없이 스펙만 읽는다.
#   python Plugins/Forge/Tools/Levels/cover_gaps.py Borderland [--reach 60] [--step 300]
# 거점 · 본진을 서로 이은 곧은 줄(가까운 짝만 — 각 거점에서 가장 가까운 셋)을 step m마다 찍어, 그 점에서 reach m 안에 엄폐
# (엄폐 · 벽 · 건물 · 탑 · 덩어리 · 숲 구역 · 부딪히는 소품)가 있나 본다. 거점 원 안은 거점이 엄폐라 건너뛴다.
import math
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lvl_project  # noqa: E402  스펙 폴더 · 소품 이름(프로젝트마다 다르다 — `LevelTools.json`)

ROOT = lvl_project.ROOT
# 엄폐로 치는 소품(부딪히는 것) — 소품 이름은 게임의 소품 목록에서 온다
SOLID_PROPS = set(lvl_project.PALETTE["solid_props"])


def nums(text, key):
    m = re.search(rf"\b{key}\(([^)]*)\)", text, re.I)
    return [float(v) for v in m.group(1).split(",")] if m else None


def load(name):
    mirror = ""
    goals, cover = [], []
    with open(lvl_project.spec_path(name), encoding="utf-8") as f:
        for raw in f:
            line = raw.split("#", 1)[0].strip()
            if not line:
                continue
            word = line.split()[0].lower()
            if word == "level":
                m = re.search(r"\bmirror=(\w+)", line, re.I)
                mirror = m.group(1).lower() if m else ""
                continue
            at = nums(line, "at")
            if not at:
                continue
            items = []
            if word in ("objective", "base"):
                r = (nums(line, "radius") or [30])[0]
                label = line.split()[1] if word == "objective" else "Base"
                items.append(("goal", at[0], at[1], r, label))
            elif word in ("cover", "wall", "building", "tower", "block"):
                size = nums(line, "size") or [2, 2]
                items.append(("cover", at[0], at[1], math.hypot(size[0], size[1] if len(size) > 1 else size[0]) * 0.5, word))
            elif word == "forest":
                size = nums(line, "size") or [40, 40]
                items.append(("cover", at[0], at[1], min(size[0], size[1]) * 0.5, "forest"))
            elif word == "prop" and line.split()[1] in SOLID_PROPS:
                items.append(("cover", at[0], at[1], 1.0, line.split()[1]))
            for it in items:
                outs = [it]
                if mirror == "x" and abs(it[1]) > 0.01 and "nomirror" not in line:
                    outs.append((it[0], -it[1], it[2], it[3], it[4] + "'"))
                elif mirror == "point" and (abs(it[1]) > 0.01 or abs(it[2]) > 0.01) and "nomirror" not in line:
                    outs.append((it[0], -it[1], -it[2], it[3], it[4] + "'"))
                for o in outs:
                    (goals if o[0] == "goal" else cover).append(o)
    return goals, cover


def gaps(name, reach=60.0, step=300.0):
    """(줄을 이은 두 거점, x, y, 가장 가까운 엄폐까지 m) 목록과 잰 점 수."""
    goals, cover = load(name)
    on_land = land_test(name)  # 바다 위 점은 엄폐를 바라지 않는다
    pairs = set()
    for i, g in enumerate(goals):
        near = sorted((math.hypot(g[1] - h[1], g[2] - h[2]), j) for j, h in enumerate(goals) if j != i)[:3]
        for _, j in near:
            pairs.add(tuple(sorted((i, j))))
    fails, total = [], 0
    for i, j in sorted(pairs):
        a, b = goals[i], goals[j]
        length = math.hypot(b[1] - a[1], b[2] - a[2])
        n = int(length // step)
        for k in range(1, n + 1):
            t = k * step / length
            if t >= 1:
                break
            x, y = a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t
            if any(math.hypot(x - g[1], y - g[2]) < g[3] for g in goals) or not on_land(x, y):
                continue
            total += 1
            d = min(max(0.0, math.hypot(x - c[1], y - c[2]) - c[3]) for c in cover)
            if d > reach:
                fails.append((a[4], b[4], x, y, d))
    return fails, total


def main():
    name = next((a for a in sys.argv[1:] if not a.startswith("--")), "Borderland")
    reach = float(next((a.split("=")[1] for a in sys.argv if a.startswith("--reach=")), 60))
    step = float(next((a.split("=")[1] for a in sys.argv if a.startswith("--step=")), 300))
    fails, total = gaps(name, reach, step)
    print(f"COVERGAP {name} points={total} fail={len(fails)} (reach {reach:.0f}m, step {step:.0f}m)")
    for f in fails:
        print(f"COVERGAP gap {f[0]}-{f[1]} at({f[2]:.0f},{f[3]:.0f}) nearest={f[4]:.0f}m")



def base_pad(name):
    """본진 둘레 비울 거리(m) — 맵 큰 변의 6%를 40 ~ 150m 안으로. 8km · 4km 맵은 150m, 1km 골짜기는 60m(150m면 맵의 3분의 1이 빈다)."""
    with open(lvl_project.spec_path(name), encoding="utf-8") as f:
        for raw in f:
            if raw.lower().startswith("level"):
                size = nums(raw, "size") or [1000, 1000]
                return max(40.0, min(150.0, max(size) * 0.06))
    return 150.0


def land_test(name):
    """뭍인가(x, y) — 바다를 판(`dig`) 네모 안이면 바다, 그 안의 섬(`Island` 타원, 기슭 빼고 마른 땅)이면 뭍. 판 곳이 없는 맵은 늘 뭍.
    거점 사이 곧은 줄이 바다를 건너는 섬 · 해안 맵에서 바다 위에 엄폐 무리를 놓지 않게(대기열 947)."""
    digs, islands, mirror = [], [], ""
    with open(lvl_project.spec_path(name), encoding="utf-8") as f:
        for raw in f:
            line = raw.split("#", 1)[0].strip()
            if line.lower().startswith("level"):
                m = re.search(r"\bmirror=(\w+)", line, re.I)
                mirror = m.group(1).lower() if m else ""
                continue
            at = nums(line, "at")
            if not at:
                continue
            rot = (nums(line, "rot") or [0.0])[0]
            if line.lower().startswith("island"):
                size = nums(line, "size") or [100, 100]
                islands.append((at[0], at[1], size[0] / 2, size[1] / 2, rot))
            elif re.search(r"\bdig\(", line):
                size = nums(line, "size")
                w = re.search(r"Width=([\d.]+)", line)
                l = re.search(r"Length=([\d.]+)", line)
                if w and l:
                    size = [float(w.group(1)), float(l.group(1))]
                if size:
                    digs.append((at[0], at[1], size[0] / 2, size[1] / 2, rot))
    def twin(items):
        out = list(items)
        for x, y, a, b, r in items:
            if mirror == "x" and abs(x) > 0.01:
                out.append((-x, y, a, b, 180 - r))
            elif mirror == "point" and (abs(x) > 0.01 or abs(y) > 0.01):
                out.append((-x, -y, a, b, r + 180))
        return out
    digs, islands = twin(digs), twin(islands)

    def local(px, py, x, y, r):
        c, s = math.cos(math.radians(r)), math.sin(math.radians(r))
        dx, dy = px - x, py - y
        return dx * c + dy * s, -dx * s + dy * c

    def on_land(px, py):
        for x, y, a, b, r in islands:
            u, v = local(px, py, x, y, r)
            if (u / a) ** 2 + (v / b) ** 2 < 0.85:
                return True
        for x, y, a, b, r in digs:
            u, v = local(px, py, x, y, r)
            if abs(u) < a + 5 and abs(v) < b + 5:
                return False
        return True
    return on_land


if __name__ == "__main__":
    main()
