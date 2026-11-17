# 큰 맵의 빈 들판에 **나무 간격이 제각각인 숲**을 채운다(대기열 955 — 사용자 2026-11-16 "보더랜드 나무지형이 부족, 빈공간에 넣어주는데
# 나무의 간격도 넓거나 좁게").
#   python Plugins/Forge/Tools/Levels/fill_forests.py <맵> [--cell=450] [--keep=0.7] [--dry]
#
# 맵을 cell m 칸으로 나눠(칸마다 자리를 잡음으로 민다) 비어 있는 칸에 숲 하나 — 종류는 자리 해시로:
#   빽빽한 숲(헥타르당 230그루 · 작게) · 듬성한 숲(80그루) · 나무 몇 그루 선 들(25그루 · 넓게). 숲 테두리는 레벨 빌더가 잡음 덩어리로 흔든다.
# 비워 둘 곳: 기존 숲 둘레 120m · 거점 원 + 80m · 본진 둘레 · 건물 · 벽 둘레 30m · 길 · 흙 자국 · 산울타리(숲 네모가 닿으면 줄인다, 못 줄이면 건너뜀).
# **싸움 띠(거점을 이은 줄 80m 안)는 비운다** — 거점 사이 교전 거리가 숲에 묻히면 저격 · 탈것 싸움이 사라진다(사용자 947 "길목").
# 스펙의 `# @forest-fill-begin` ~ `-end`를 다시 쓴다. 대칭 맵(mirror=x/point)은 서쪽만.
import math
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cover_gaps  # noqa: E402
import fill_field_cover  # noqa: E402

BEGIN, END = "# @forest-fill-begin", "# @forest-fill-end"
KINDS = [
    # (이름, 비율, 크기 m 범위, 헥타르당 나무, 빈터, 나무 크기, 덤불 몫)
    ("빽빽한 숲", 0.35, (120, 260), 230, 0.12, 1.35, 1.0),
    ("듬성한 숲", 0.40, (200, 380), 80, 0.3, 1.45, 0.7),
    ("나무 선 들", 0.25, (260, 460), 25, 0.45, 1.6, 0.35),
]


def h01(*v):
    n = 2166136261
    for x in v:
        n = ((n ^ (int(x * 13.7) & 0xFFFFFFFF)) * 16777619) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((n ^ (n >> 16)) & 0xFFFF) / 65535.0


def write_block(path, lines):
    text = open(path, encoding="utf-8", newline="").read()
    nl = "\r\n" if "\r\n" in text else "\n"
    body = nl.join([BEGIN, "# 대기열 955 — `fill_forests.py`(Forge)가 쓴다(손으로 고치면 다음에 덮인다)"] + lines + [END])
    if BEGIN in text:
        a = text.index(BEGIN)
        b = text.index(END) + len(END)
        text = text[:a] + body + text[b:]
    else:
        text = text.rstrip("\r\n") + nl + nl + body + nl
    open(path, "w", encoding="utf-8", newline="").write(text)


def main():
    name = next((a for a in sys.argv[1:] if not a.startswith("--")), "Borderland")
    cell = float(next((a.split("=", 1)[1] for a in sys.argv if a.startswith("--cell=")), 450))
    keep = float(next((a.split("=", 1)[1] for a in sys.argv if a.startswith("--keep=")), 0.7))
    path = cover_gaps.lvl_project.spec_path(name)
    write_block(path, [])  # 옛 블록을 빼고 빈 곳을 잰다
    text = open(path, encoding="utf-8").read()
    mirror = re.search(r"(?m)^Level\b.*\bmirror=(\w+)", text)
    mirror = mirror.group(1).lower() if mirror else ""
    size = cover_gaps.nums(re.search(r"(?m)^Level\b.*", text).group(0), "size")
    goals, _ = cover_gaps.load(name)
    base_pad = cover_gaps.base_pad(name) + 100.0
    on_land = cover_gaps.land_test(name)
    feats = fill_field_cover.linear_features(name)
    # 기존 숲 · 건물 네모(대칭 짝까지)
    forests, solids = [], []
    for raw in text.splitlines():
        line = raw.split("#", 1)[0].strip()
        word = line.split()[0].lower() if line else ""
        at, sz = cover_gaps.nums(line, "at"), cover_gaps.nums(line, "size")
        if not at or not sz:
            continue
        item = (at[0], at[1], sz[0] / 2, (sz[1] if len(sz) > 1 else sz[0]) / 2)
        twins = [item]
        if mirror == "x" and "nomirror" not in line:
            twins.append((-at[0], at[1], item[2], item[3]))
        elif mirror == "point" and "nomirror" not in line:
            twins.append((-at[0], -at[1], item[2], item[3]))
        if word == "forest":
            forests += twins
        elif word in ("building", "tower", "wall", "block") or (word == "platform" and "Asphalt" not in line):
            solids += twins
    pairs = set()
    for i, g in enumerate(goals):
        for _, j in sorted((math.hypot(g[1] - h[1], g[2] - h[2]), j) for j, h in enumerate(goals) if j != i)[:3]:
            pairs.add(tuple(sorted((i, j))))

    def lane_dist(x, y):
        best = 1e9
        for i, j in pairs:
            a, b = goals[i], goals[j]
            vx, vy = b[1] - a[1], b[2] - a[2]
            t = max(0.0, min(1.0, ((x - a[1]) * vx + (y - a[2]) * vy) / max(vx * vx + vy * vy, 1e-6)))
            best = min(best, math.hypot(x - a[1] - vx * t, y - a[2] - vy * t))
        return best

    def clear(x, y, hx, hy, rot, roads_only=False):
        # 네모(돌린) 안이나 둘레에 걸리는 것이 없나
        c, s = math.cos(math.radians(rot)), math.sin(math.radians(rot))
        r = math.hypot(hx, hy)
        if abs(x) + hx > size[0] / 2 - 40 or abs(y) + hy > size[1] / 2 - 40:
            return False
        for g in goals:
            pad = base_pad if g[4].startswith("Base") else g[3] + 80.0
            if math.hypot(x - g[1], y - g[2]) < pad + r * 0.8:
                return False
        for fx, fy, fhx, fhy in forests:
            if abs(x - fx) < hx + fhx + 120 and abs(y - fy) < hy + fhy + 120:
                return False
        for bx, by, bhx, bhy in solids:
            if abs(x - bx) < hx + bhx + 30 and abs(y - by) < hy + bhy + 30:
                return False
        # 길 · 흙 자국 · 산울타리 — 네모 안 표본점이 줄에서 8m 안이면 걸림
        for f in feats:
            if roads_only and f[5] != "road":
                continue  # 띠 안 나무 무리 — 밭둑 · 흙 자국 옆 나무는 밭 모퉁이 나무로 읽힌다
            mx, my = (f[0] + f[2]) / 2, (f[1] + f[3]) / 2
            if math.hypot(mx - x, my - y) > r + math.hypot(f[2] - f[0], f[3] - f[1]) / 2 + 20:
                continue
            for u in (-1.0, -0.5, 0.0, 0.5, 1.0):
                for v in (-1.0, -0.5, 0.0, 0.5, 1.0):
                    px, py = x + (u * hx) * c - (v * hy) * s, y + (u * hx) * s + (v * hy) * c
                    if fill_field_cover.seg_near(px, py, f)[0] < 8.0 + max(hx, hy) * 0.25:
                        return False
        return all(on_land(x + u * hx, y + v * hy) for u in (-1, 1) for v in (-1, 1))

    lines, counts = [], {k[0]: 0 for k in KINDS}
    n = int(max(size) / 2 // cell) + 1
    for iy in range(-n, n + 1):
        for ix in range(-n, 1 if mirror in ("x", "point") else n + 1):
            if h01(ix, iy, 7) > keep:
                continue
            x = ix * cell + (h01(ix, iy, 1) - 0.5) * cell * 0.6
            y = iy * cell + (h01(ix, iy, 2) - 0.5) * cell * 0.6
            if mirror in ("x", "point") and x > -150:
                continue
            pick, acc = h01(ix, iy, 3), 0.0
            for kind in KINDS:
                acc += kind[1]
                if pick <= acc:
                    break
            label, _, (lo, hi), dens, gaps, scale, under = kind
            in_lane = lane_dist(x, y) < 80
            if in_lane:
                # 싸움 띠 안은 **나무 선 들**만 · 작게 · 칸 80%만 — 시야는 트이고 숨을 나무는 있게. 띠를 아예 비웠더니 거점 사이
                # 들판이 그대로 비어 보였다(955 첫 판, 2m · 100m 사진이 숲 넣기 전과 같았다)
                if h01(ix, iy, 8) > 0.8:
                    continue
                label, _, (lo, hi), dens, gaps, scale, under = KINDS[2]
                lo, hi = lo * 0.5, hi * 0.6
            w = lo + (hi - lo) * h01(ix, iy, 4)
            hgt = lo + (hi - lo) * h01(ix, iy, 5)
            rot = int(h01(ix, iy, 6) * 180)
            placed = False
            for shrink in (1.0, 0.75, 0.55, 0.4):
                if clear(x, y, w * shrink / 2, hgt * shrink / 2, rot, in_lane):
                    w, hgt, placed = w * shrink, hgt * shrink, True
                    break
            if not placed:
                continue
            lines.append(f"# {label}({x:.0f},{y:.0f})")
            lines.append(f"Forest at({x:.0f},{y:.0f}) size({w:.0f},{hgt:.0f}) rot({rot}) density={dens} gaps={gaps} treescale={scale}"
                         f" undergrowth_ratio={under}")
            forests.append((x, y, w / 2, hgt / 2))
            if mirror == "x":
                forests.append((-x, y, w / 2, hgt / 2))
            elif mirror == "point":
                forests.append((-x, -y, w / 2, hgt / 2))
            counts[label] += 1
    print(f"FORESTFILL {name} " + " · ".join(f"{k} {v}" for k, v in counts.items()))
    if "--dry" not in sys.argv:
        write_block(path, lines)


if __name__ == "__main__":
    main()
