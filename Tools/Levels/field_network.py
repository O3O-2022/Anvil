# 거점 사이 싸움 띠를 **밭둑 그물**로 나눈다(대기열 947 — 사용자 2026-11-16 "맵이 너무 비어 있고 뻥 뚫려 있는데 길은 좁아서
# 개노잼 싸움, 도로나 길목도 섬세하게").
#   python Plugins/Forge/Tools/Levels/field_network.py <맵> [--band=160] [--field=120] [--angle=0] [--keep=0.62] [--walls] [--style=hedge|stone|sand] [--dry]
#
# 이웃 거점(가까운 셋)을 이은 줄마다 폭 band m 띠를 밭(field m 안팎, 줄 방향으로 돌린 네모)으로 나누고, 밭 가장자리에
# 산울타리(높은 엄폐 — 눈을 막는다) · 돌담(낮은 엄폐 — 앉아서 숨는다) 토막을 놓는다. 토막 사이 틈(4 ~ 12m)이 사람 · 탈것이 지나는 길목이다.
# 밭 가운데로 갈래 흙길(땅 칠 `Patch` — 내비 · 그리기 비용 없음, 바퀴 자국처럼)을 하나씩 내 큰길 하나에 싸움이 몰리지 않게 한다.
# 모양은 전부 `ground`(땅을 안 누르고 언덕을 따라 앉는다 — 레벨 빌더 `bGround`). 스펙의 `# @field-network-begin` ~ `-end`를 다시 쓴다.
# 피하는 곳: 거점 원 + 25m, 본진 150m, 길 · 건물 · 벽 · 물 둘레 8m, 숲 구역 안. 대칭 맵(mirror=x)은 서쪽만 적는다.
import math
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cover_gaps  # noqa: E402

BEGIN, END = "# @field-network-begin", "# @field-network-end"


def h01(*v):
    n = 2166136261
    for x in v:
        n = ((n ^ (int(x * 13.7) & 0xFFFFFFFF)) * 16777619) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((n ^ (n >> 16)) & 0xFFFF) / 65535.0


def load_blocks(name):
    """(x, y, 반폭, 반높이, 돌린 도) 네모들 — 길 · 건물 · 벽 · 물 · 숲. 대칭 짝까지."""
    rects, mirror = [], ""
    with open(cover_gaps.lvl_project.spec_path(name), encoding="utf-8") as f:
        inside = False
        for raw in f:
            if raw.startswith(BEGIN):
                inside = True
            if raw.startswith(END):
                inside = False
                continue
            if inside:
                continue
            line = raw.split("#", 1)[0].strip()
            if line.lower().startswith("level"):
                m = re.search(r"\bmirror=(\w+)", line, re.I)
                mirror = m.group(1).lower() if m else ""
                continue
            word = line.split()[0].lower() if line else ""
            at = cover_gaps.nums(line, "at")
            if not at:
                continue
            rot = (cover_gaps.nums(line, "rot") or [0.0])[0]
            if word in ("platform", "building", "tower", "wall", "block", "cover") or (word == "patch" and "road=" in line):  # 흙길은 칠(대기열 955)
                size = cover_gaps.nums(line, "size") or [4, 4]
                pad = 8.0
                rects.append((at[0], at[1], size[0] / 2 + pad, (size[1] if len(size) > 1 else size[0]) / 2 + pad, rot))
            elif word == "forest":
                size = cover_gaps.nums(line, "size") or [40, 40]
                rects.append((at[0], at[1], size[0] / 2, size[1] / 2, rot))
            elif word == "actor" and "Water" in line:
                w = re.search(r"Width=([\d.]+)", line)
                l = re.search(r"Length=([\d.]+)", line)
                rects.append((at[0], at[1], (float(w.group(1)) if w else 20) / 2 + 10, (float(l.group(1)) if l else 20) / 2 + 10, rot))
            elif word in ("prop",) and line.split()[1] in cover_gaps.lvl_project.PALETTE["blocking_props"]:
                rects.append((at[0], at[1], 6, 6, 0))
    out = list(rects)
    if mirror == "x":
        out += [(-x, y, hx, hy, 180 - r) for x, y, hx, hy, r in rects]
    elif mirror == "point":
        out += [(-x, -y, hx, hy, r + 180) for x, y, hx, hy, r in rects]
    return out, mirror


def in_rect(px, py, r):
    x, y, hx, hy, rot = r
    c, s = math.cos(math.radians(rot)), math.sin(math.radians(rot))
    dx, dy = px - x, py - y
    return abs(dx * c + dy * s) < hx and abs(-dx * s + dy * c) < hy


def blocked(px, py, rects, goals, base=150.0):
    for g in goals:
        pad = base if g[4].startswith("Base") else g[3] + 25.0
        if math.hypot(px - g[1], py - g[2]) < pad:
            return True
    return any(in_rect(px, py, r) for r in rects)


def write_block(path, lines):
    text = open(path, encoding="utf-8", newline="").read()
    nl = "\r\n" if "\r\n" in text else "\n"
    body = nl.join([BEGIN, "# 대기열 947 — `field_network.py`(Forge)가 쓴다(손으로 고치면 다음에 덮인다)"] + lines + [END])
    if BEGIN in text:
        a = text.index(BEGIN)
        b = text.index(END) + len(END)
        text = text[:a] + body + text[b:]
    else:
        text = text.rstrip("\r\n") + nl + nl + body + nl
    open(path, "w", encoding="utf-8", newline="").write(text)


def seg_dist(px, py, a, b):
    ax, ay, bx, by = a[1], a[2], b[1], b[2]
    vx, vy = bx - ax, by - ay
    t = max(0.0, min(1.0, ((px - ax) * vx + (py - ay) * vy) / max(vx * vx + vy * vy, 1e-6)))
    return math.hypot(px - ax - vx * t, py - ay - vy * t)


def main():
    name = next((a for a in sys.argv[1:] if not a.startswith("--")), "Borderland")
    band = float(next((a.split("=", 1)[1] for a in sys.argv if a.startswith("--band=")), 160))
    field = float(next((a.split("=", 1)[1] for a in sys.argv if a.startswith("--field=")), 120))
    angle = float(next((a.split("=", 1)[1] for a in sys.argv if a.startswith("--angle=")), 0))
    # 둑을 세울 변의 몫 — 큰 맵은 그리기 호출(조각 수에 따라 는다)을 5% 안에 두려고 낮춘다(Borderland 0.45)
    keep = float(next((a.split("=", 1)[1] for a in sys.argv if a.startswith("--keep=")), 0.62))
    # 둑 종류 — hedge(산울타리, 기본) · stone(돌담만 — 바위 땅) · sand(모래주머니만 — 사막 · 참호). 맵 결에 맞게(사막에 산울타리는 이상하다)
    style = next((a.split("=", 1)[1] for a in sys.argv if a.startswith("--style=")), "hedge")
    path = cover_gaps.lvl_project.spec_path(name)
    goals, _ = cover_gaps.load(name)
    rects, mirror = load_blocks(name)
    base = cover_gaps.base_pad(name)
    on_land = cover_gaps.land_test(name)
    pairs = set()
    for i, g in enumerate(goals):
        near = sorted((math.hypot(g[1] - h[1], g[2] - h[2]), j) for j, h in enumerate(goals) if j != i)[:3]
        for _, j in near:
            pairs.add(tuple(sorted((i, j))))
    pairs = [(goals[i], goals[j]) for i, j in sorted(pairs)]
    size = [1000.0, 1000.0]
    with open(path, encoding="utf-8") as f:
        for raw in f:
            if raw.lower().startswith("level"):
                size = cover_gaps.nums(raw, "size") or size
                break
    """
    **한 방향 밭 격자**(맵 전체 — `--angle` 도, 기본 길과 나란히 0도). 거점 짝마다 제 방향으로 밭을 깔았더니 둑이 엉킨 실처럼 보였다
    (2026-11-16 Valley 배치도). 진짜 밭은 한 고장에서 방향이 같다. 칸 경계를 잡음으로 조금씩 밀어 바둑판이 아니게 하고, 싸움 띠(거점을 이은
    줄에서 band m 안)에 든 칸만 둑을 세운다. 이웃 칸이 둑 하나를 나눠 쓴다(같은 줄에 둑 두 줄이 서지 않게).
    """
    c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
    half = max(size) * 0.75
    n = int(half // field) + 1

    def to_world(u, v):
        return u * c - v * s, u * s + v * c

    def jitter(iu, iv):
        # 격자 점을 칸 크기 25%까지 민다 — 밭 크기가 제각각
        return (h01(iu, iv, 31) - 0.5) * field * 0.5, (h01(iu, iv, 32) - 0.5) * field * 0.5

    def corner(iu, iv):
        ju, jv = jitter(iu, iv)
        return to_world(iu * field + ju, iv * field + jv)

    def active(iu, iv):
        # 칸 (iu, iv)의 가운데가 싸움 띠 안 · 맵 안인가
        u, v = (iu + 0.5) * field, (iv + 0.5) * field
        x, y = to_world(u, v)
        if abs(x) > size[0] / 2 - 15 or abs(y) > size[1] / 2 - 15:
            return False
        return any(seg_dist(x, y, a, b) < band for a, b in pairs)

    # 갈래 흙길을 먼저 낸다 — 둑은 길을 따라 서야 뜻이 읽힌다(아래)
    track_lines, track_segs = make_tracks(pairs, band, field, mirror, goals, on_land)
    import fill_field_cover  # noqa: E402 — 길(포장 · 흙길 `road=`) 줄
    lane_segs = track_segs + [(f[0], f[1], f[2], f[3]) for f in fill_field_cover.linear_features(name) if f[5] == "road"]

    def by_lane(x, y, ux, uy):
        # 밭 변이 길 · 흙 자국과 **나란히**(15도 안쪽 — cos 0.75) 밭 0.4칸 안 — 길을 따라가는 울타리(산울타리 길). 가까이만 보면 길 둘레 밭 변이
        # 다 걸려 거의 모든 변이 남았다(Borderland 2,200토막)
        for a in lane_segs:
            if seg_dist(x, y, (0, a[0], a[1]), (0, a[2], a[3])) < field * 0.4:
                dx, dy = a[2] - a[0], a[3] - a[1]
                n = math.hypot(dx, dy) or 1.0
                if abs(ux * dx / n + uy * dy / n) > 0.75:
                    return True
        return False

    lines, segs = ["# 밭둑 그물 — 한 방향 격자, 싸움 띠 안 칸만 · 길 · 흙 자국을 낀 밭 변은 이어진 둑(문 틈 하나)"], 0
    for iu in range(-n, n + 1):
        for iv in range(-n, n + 1):
            for edge in (0, 1):  # 0 = 칸 아래 변(iu → iu+1), 1 = 칸 왼 변(iv → iv+1)
                if edge == 0:
                    p0, p1 = corner(iu, iv), corner(iu + 1, iv)
                    near = active(iu, iv) or active(iu, iv - 1)
                else:
                    p0, p1 = corner(iu, iv), corner(iu, iv + 1)
                    near = active(iu, iv) or active(iu - 1, iv)
                if not near:
                    continue
                # **뜻 있는 둑만**(대기열 955 — 사용자 "의미없는 풀때기 … 배치도 알 수 없고"): 길 · 흙 자국을 낀 밭 변은 거의 다(85%), 그 밖의
                # 들판 변은 keep의 35%만. 예전엔 모든 변을 같은 몫으로 토막 내 들판에 초록 상자가 흩뿌려진 듯 보였다
                mx, my = (p0[0] + p1[0]) * 0.5, (p0[1] + p1[1]) * 0.5
                el = math.hypot(p1[0] - p0[0], p1[1] - p0[1]) or 1.0
                lane_edge = by_lane(mx, my, (p1[0] - p0[0]) / el, (p1[1] - p0[1]) / el)
                if h01(iu, iv, edge, 41) > (0.85 if lane_edge else keep * 0.35):
                    continue
                # 산울타리 한 종류 — 돌담을 섞으면 들판 칸마다 소품 종류가 하나 더 생겨 그리기 묶음이 늘었다(Borderland +7%, 2026-11-16).
                # `--walls`면 40%를 돌담으로(작은 맵 · 그리기 여유가 있을 때)
                hedge = style == "hedge" and ("--walls" not in sys.argv or h01(iu, iv, edge, 42) < 0.6)
                dx, dy = p1[0] - p0[0], p1[1] - p0[1]
                span = math.hypot(dx, dy)
                ux, uy = dx / span, dy / span
                rot = math.degrees(math.atan2(uy, ux)) % 360
                t, k = 3.0, 0
                # 이어진 둑 — 변마다 문 틈 하나(밭 드나드는 자리, 6m) · 나머지는 18m 토막을 1m 틈으로(한 줄로 읽히고 상자 하나가 너무 길지 않게)
                gate = span * (0.25 + 0.5 * h01(iu, iv, edge, 43))
                while t < span - 8:
                    seg = 18.0
                    gap = 1.0
                    if t <= gate < t + seg + gap:
                        seg = max(4.0, gate - t)
                        gap = 6.0
                    elif t > gate + 6.0 and h01(iu, iv, edge, k, 6) < 0.1:
                        gap = 5.0  # 무너진 자리 — 가끔
                    mid = t + seg / 2
                    sx, sy = p0[0] + ux * mid, p0[1] + uy * mid
                    k += 1
                    t += seg + gap
                    # 흙 자국을 가로지르지 않게 — 토막 두 끝 · 가운데가 자국에서 4m 밖
                    ends = [(sx + ux * e * seg * 0.5, sy + uy * e * seg * 0.5) for e in (-1, 0, 1)]
                    on_track = any(seg_dist(ex, ey, (0, a[0], a[1]), (0, a[2], a[3])) < 4.5 for a in track_segs for ex, ey in ends)
                    if (mirror in ("x", "point") and sx > -3.0) or on_track or blocked(sx, sy, rects, goals, base) or not on_land(sx, sy):
                        continue
                    if hedge:
                        lines.append(f"Cover high at({sx:.0f},{sy:.0f}) size({seg:.0f},1.2,2.2) rot({rot:.0f}) mat=Wood ground")  # 2.2m — 기본 3m는 담처럼 컸다
                    else:
                        # 낮은 둑의 재질 — 돌담(`Rock`) · 모래주머니(`Sand`, 참호 · 사막 맵 `--style=sand`)
                        wall = "Sand" if style == "sand" else "Rock"
                        lines.append(f"Cover low at({sx:.0f},{sy:.0f}) size({seg:.0f},0.8) rot({rot:.0f}) mat={wall} ground")
                    segs += 1
    lines += track_lines
    tracks = len(track_lines)
    print(f"FIELDNET {name} segments={segs} track_patches={tracks} lines={len(lines)}")
    if "--dry" not in sys.argv:
        write_block(path, lines)


def make_tracks(pairs, band, field, mirror, goals, on_land):
    """갈래 흙길 — 거점 짝마다 줄에서 band의 35%만큼 비켜 굽이치는 흙 자국(땅 칠만 — 내비 · 그리기 없음). (스펙 줄, 마디 (x0, y0, x1, y1) — 대칭 짝까지)"""
    lines, segs_out = [], []
    for pi, (a, b) in enumerate(pairs):
        if mirror in ("x", "point") and (a[1] + b[1]) * 0.5 > 1.0:
            continue
        length = math.hypot(b[1] - a[1], b[2] - a[2])
        if length < 2 * field:
            continue
        ux, uy = (b[1] - a[1]) / length, (b[2] - a[2]) / length
        nx, ny = -uy, ux
        side = 1 if h01(pi, 7) > 0.5 else -1
        m = max(2, int(length // 60))
        for k in range(m):
            t0, t1 = k / m, (k + 1) / m
            w0 = math.sin(t0 * math.pi * 3 + pi) * band * 0.18 + side * band * 0.35 * math.sin(t0 * math.pi)
            w1 = math.sin(t1 * math.pi * 3 + pi) * band * 0.18 + side * band * 0.35 * math.sin(t1 * math.pi)
            x0, y0 = a[1] + ux * length * t0 + nx * w0, a[2] + uy * length * t0 + ny * w0
            x1, y1 = a[1] + ux * length * t1 + nx * w1, a[2] + uy * length * t1 + ny * w1
            mx, my = (x0 + x1) / 2, (y0 + y1) / 2
            if (mirror in ("x", "point") and mx > -2.0) or any(math.hypot(mx - g[1], my - g[2]) < g[3] for g in goals) or not on_land(mx, my):
                continue
            seg_len = math.hypot(x1 - x0, y1 - y0) + 3
            lines.append(f"Patch at({mx:.0f},{my:.0f}) size({seg_len:.0f},5) rot({math.degrees(math.atan2(y1 - y0, x1 - x0)):.0f}) mat=Dirt edge=2.5")
            segs_out.append((x0, y0, x1, y1))
            if mirror == "x":
                segs_out.append((-x0, y0, -x1, y1))
            elif mirror == "point":
                segs_out.append((-x0, -y0, -x1, -y1))
    return lines, segs_out


if __name__ == "__main__":
    main()
