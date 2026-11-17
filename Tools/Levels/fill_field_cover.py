# 거점 사이 빈 들판에 **땅을 안 누르는 엄폐 무리**를 놓는다(대기열 947 ①).
#   python Plugins/Forge/Tools/Levels/fill_field_cover.py <맵> [--reach=60] [--step=300] [--extra="x,y;x,y"]
#
# 스펙의 `# @field-cover-begin` ~ `# @field-cover-end` 사이를 다시 쓴다(없으면 끝에 붙인다). `cover_gaps.py`가 빈 점을 내면 그 자리에
# 무리 하나 — 바위 더미 · 쓰러진 통나무 · 버려진 방벽 · 작은 숲(1/4씩, 자리 해시로 골라 다시 돌려도 같다). 빈 점이 없어질 때까지 몇 바퀴.
# **건물 · 엄폐 상자 · 벽을 안 쓰는 까닭**: 레벨 빌더는 그것들 둘레 `clear` m의 땅을 높이 0으로 누른다(곱하기) — 언덕(±35m) 위 들판에
# 두면 지름 120m 웅덩이가 팬다. 소품 · 숲은 땅 위에 앉고 안 누른다(Ironpass 스펙 "높은 곳은 소품만으로"와 같은 약속).
# 대칭 맵(`mirror=x`)은 서쪽(x < 0)만 적고 축 위 점은 서쪽으로 조금 비켜 짝이 생기게 둔다.
import math
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cover_gaps  # noqa: E402

BEGIN, END = "# @field-cover-begin", "# @field-cover-end"
# 소품 이름은 게임의 소품 목록에서 — `LevelTools.json`(lvl_project.py)
P_ROCK, P_BUSH = cover_gaps.lvl_project.PALETTE["rock"], cover_gaps.lvl_project.PALETTE["bush"]
P_TREE_BROAD, P_TREE_PINE = cover_gaps.lvl_project.PALETTE["tree_broad"], cover_gaps.lvl_project.PALETTE["tree_pine"]


def h01(x, y, k=0):
    n = (int(x * 7.31) * 374761393 + int(y * 3.17) * 668265263 + k * 2246822519) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((n ^ (n >> 16)) & 0xFFFF) / 65535.0


def cluster(x, y, forest_only=False):
    # 들판 한가운데 바위 더미 · 외딴 나무 · 돌무더기 담(0 ~ 2)은 대기열 955에서 뺐다(사용자 "왜 거기 있는지 모를 배치") — 길 옆은 `lane_cluster`
    kind = 3 if forest_only else int(h01(x, y) * 4) % 4
    r = int(h01(x, y, 1) * 180)
    c, s = math.cos(math.radians(r)), math.sin(math.radians(r))

    def at(dx, dy):
        return f"at({x + dx * c - dy * s:.0f},{y + dx * s + dy * c:.0f})"
    # 소품은 빈 땅 흩기(`GroundSets` 풀밭 = TreeBroad · TreePine · Bush · Rock)와 같은 종류만 — 소품 층은 종류 × 1km 칸마다 그리기 묶음
    # 하나라, 들판 칸에 없던 종류(통나무 · 방벽 · 상자 …)를 섞으면 칸마다 묶음이 늘었다(첫 판 Borderland 그리기 호출 +7~9%, 2026-11-16).
    if kind == 0:
        return [f"# 바위 더미({x:.0f},{y:.0f})",
                f"Prop {P_ROCK} {at(0, 0)} rot({r}) scale(2.8)", f"Prop {P_ROCK} {at(4, 2)} rot({r + 70}) scale(2.0)",
                f"Prop {P_ROCK} {at(-3, 3)} rot({r + 140}) scale(1.6)", f"Prop {P_ROCK} {at(2, -3)} rot({r}) scale(1.2)",
                f"Prop {P_BUSH} {at(-5, -1)} rot(0)", f"Prop {P_BUSH} {at(6, 4)} rot(90)"]
    if kind == 1:
        return [f"# 외딴 나무와 바위({x:.0f},{y:.0f})",
                f"Prop {P_TREE_BROAD} {at(0, 0)} rot({r}) scale(1.3)", f"Prop {P_ROCK} {at(-3, -2)} rot({r}) scale(2.2)",
                f"Prop {P_ROCK} {at(2.5, -3)} rot({r + 50}) scale(1.6)", f"Prop {P_BUSH} {at(3, 3)} rot(0)",
                f"Prop {P_BUSH} {at(-4, 2)} rot(30)", f"Prop {P_BUSH} {at(1, 5)} rot(60)"]
    if kind == 2:
        return [f"# 돌무더기 담({x:.0f},{y:.0f})",
                f"Prop {P_ROCK} {at(-4.5, 0)} rot({r}) scale(1.8)", f"Prop {P_ROCK} {at(-1.5, 0.3)} rot({r + 40}) scale(2.0)",
                f"Prop {P_ROCK} {at(1.5, -0.2)} rot({r + 90}) scale(1.9)", f"Prop {P_ROCK} {at(4.5, 0.2)} rot({r + 130}) scale(1.7)",
                f"Prop {P_BUSH} {at(0, 2.5)} rot(0)", f"Prop {P_BUSH} {at(6.5, 1.5)} rot(45)"]
    return [f"# 작은 숲({x:.0f},{y:.0f})",
            f"Forest at({x:.0f},{y:.0f}) size(40,32) rot({r}) density=140 gaps=0.1 treescale=1.2 props={P_TREE_BROAD},{P_TREE_PINE},{P_TREE_BROAD} undergrowth={P_BUSH},{P_ROCK} undergrowth_ratio=0.6"]

def linear_features(name):
    """**줄 꼴 지형지물**(대기열 955 ②) — 포장 길(`Platform … mat=Asphalt` 얇은 판) · 흙길 · 밭 사이 흙 자국(`Patch … mat=Dirt`) · 산울타리
    (`Cover high … ground`). (x0, y0, x1, y1, 반폭 m, 종류 road|track|hedge) — 대칭 짝까지."""
    path = cover_gaps.lvl_project.spec_path(name)
    text = open(path, encoding="utf-8").read()
    mirror = re.search(r"(?m)^Level\b.*\bmirror=(\w+)", text)
    mirror = mirror.group(1).lower() if mirror else ""
    out = []
    for raw in text.splitlines():
        line = raw.split("#", 1)[0].strip()
        kind = None
        if re.match(r"^Platform\b", line) and "mat=Asphalt" in line:
            z, h = cover_gaps.nums(line, "z"), cover_gaps.nums(line, "h")
            if not ((z and z[0] > 0.5) or (h and h[0] > 0.5)):
                kind = "road"
        elif re.match(r"^Patch\b", line) and "mat=Dirt" in line:
            kind = "road" if "road=" in line else "track"
        elif re.match(r"^Cover high\b", line) and line.endswith("ground"):
            kind = "hedge"
        if not kind:
            continue
        at, size = cover_gaps.nums(line, "at"), cover_gaps.nums(line, "size")
        if not at or not size or len(size) < 2:
            continue
        rot = (cover_gaps.nums(line, "rot") or [0.0])[0]
        w, l = size[0], size[1]
        if l > w:  # 긴 쪽이 줄 방향
            rot, w, l = rot + 90.0, l, w
        c, s = math.cos(math.radians(rot)), math.sin(math.radians(rot))
        segs = [(at[0] - c * w / 2, at[1] - s * w / 2, at[0] + c * w / 2, at[1] + s * w / 2)]
        if mirror == "x" and "nomirror" not in line:
            segs.append((-segs[0][0], segs[0][1], -segs[0][2], segs[0][3]))
        elif mirror == "point" and "nomirror" not in line:
            segs.append(tuple(-v for v in segs[0]))
        for x0, y0, x1, y1 in segs:
            out.append((x0, y0, x1, y1, l * 0.5, kind))
    return out


def seg_near(px, py, f):
    """(거리 m − 반폭, 줄 위 가장 가까운 점, 줄 방향 단위)"""
    x0, y0, x1, y1, half, _ = f
    dx, dy = x1 - x0, y1 - y0
    ll = dx * dx + dy * dy
    t = 0.0 if ll < 1e-6 else max(0.0, min(1.0, ((px - x0) * dx + (py - y0) * dy) / ll))
    qx, qy = x0 + dx * t, y0 + dy * t
    n = math.sqrt(ll) or 1.0
    return math.hypot(px - qx, py - qy) - half, (qx, qy), (dx / n, dy / n)


def on_way(px, py, feats, margin=2.5):
    # 길 · 흙길 위(반폭 + margin) — 그 위에는 아무것도 안 세운다
    return any(f[5] != "hedge" and seg_near(px, py, f)[0] < margin for f in feats)


def lane_feature(x, y, feats, blocks, reach=90.0):
    """빈 점(x, y)에서 가장 가까운 줄(길 · 흙 자국 · 산울타리) 옆 — 길과 나란히 세울 자리 (가운데 x, y, 줄 방향 ux, uy, 줄 종류) 또는 None.
    **왜 길 옆인가**: 들판 한가운데 바위 더미 · 덤불(예전 이 스크립트)은 사용자가 "왜 거기 있는지 모를 배치"라 했다(2026-11-16). 진짜 시골은
    길가에 돌담 · 방풍 나무 줄이 서고 밭 경계를 따라 울타리가 간다 — 엄폐가 길과 밭의 결을 따라가면 읽힌다."""
    best = None
    for f in feats:
        d, q, u = seg_near(x, y, f)
        if d < reach and (best is None or d < best[0]):
            best = (d, q, u, f)
    if best is None:
        return None
    d, (qx, qy), (ux, uy), f = best
    nx, ny = -uy, ux
    if (x - qx) * nx + (y - qy) * ny < 0:  # 빈 점 쪽 길섶
        nx, ny = -nx, -ny
    off = f[4] + (6.0 if f[5] != "hedge" else 4.0)
    for slide in (0.0, 12.0, -12.0, 24.0, -24.0):
        cx, cy = qx + nx * off + ux * slide, qy + ny * off + uy * slide
        if not any(abs(cx - bx) < hx - 26 and abs(cy - by) < hy - 26 for bx, by, hx, hy in blocks) and not on_way(cx, cy, feats):
            return cx, cy, ux, uy, f[5]
    return None


def lane_cluster(x, y, ux, uy, kind, feats):
    """길섶 무리 — 길과 나란히. 흙 자국 · 산울타리 옆은 돌담(밭 경계), 큰길 옆은 나무 줄(방풍림)이나 돌담(자리 해시)."""
    rot = math.degrees(math.atan2(uy, ux)) % 360
    nx, ny = -uy, ux
    pick = h01(x, y, 3)
    lines = []

    def put(text, along, side=0.0):
        px, py = x + ux * along + nx * side, y + uy * along + ny * side
        if on_way(px, py, feats, 1.5):
            return
        lines.append(text.format(at=f"at({px:.0f},{py:.0f})"))
    if kind == "road" and pick < 0.5:
        lines.append(f"# 길가 나무 줄({x:.0f},{y:.0f})")
        for k, along in enumerate((-12, -4, 4, 12)):
            put("Prop " + P_TREE_BROAD + " {at} rot(" + f"{int(rot + k * 70) % 360}" + ") scale(" + f"{1.1 + 0.25 * h01(x, y, k + 5):.2f}" + ")", along)
        for k, along in enumerate((-8, 0, 8)):
            put("Prop " + P_BUSH + " {at} rot(" + f"{int(rot + k * 50) % 360}" + ")", along, 1.0)
    else:
        lines.append(f"# 길섶 돌담({x:.0f},{y:.0f})")
        for k, along in enumerate((-9, -5.5, -2, 1.5, 5, 8.5)):
            put("Prop " + P_ROCK + " {at} rot(" + f"{int(rot + k * 40) % 360}" + ") scale(" + f"{1.6 + 0.4 * h01(x, y, k + 9):.2f}" + ")", along)
    return lines


def platforms(name):
    out = []
    path = cover_gaps.lvl_project.spec_path(name)
    sy = -1.0 if "mirror=point" in open(path, encoding="utf-8").read() else 1.0  # 점 대칭 짝은 y도 뒤집힌다
    with open(path, encoding="utf-8") as f:
        for raw in f:
            line = raw.split("#", 1)[0].strip()
            if re.match(r"^Base\b", line):
                at = cover_gaps.nums(line, "at")
                if at:  # 본진 — 탈것 · 헬기장 · 출격 자리
                    pad = cover_gaps.base_pad(name)
                    out.append((at[0], at[1], pad, pad))
                    out.append((-at[0], at[1] * sy, pad, pad))
                continue
            if re.match(r"^(Platform|Building|Tower|Wall|Block|Actor Water)\b", line):
                at, size = cover_gaps.nums(line, "at"), cover_gaps.nums(line, "size") or [10, 10]
                if line.startswith("Actor"):
                    w = re.search(r"Width=([\d.]+)", line)
                    l = re.search(r"Length=([\d.]+)", line)
                    size = [float(w.group(1)) if w else 20, float(l.group(1)) if l else 20]
                if at:
                    # 30m — 작은 숲(40m)이 길 가장자리에 걸치지 않게(14m였을 때 고속도로 4m 앞까지 나무가 섰다)
                    out.append((at[0], at[1], size[0] * 0.5 + 30, (size[1] if len(size) > 1 else size[0]) * 0.5 + 30))
                    out.append((-at[0], at[1] * sy, out[-1][2], out[-1][3]))
    return out


def clear_spot(x, y, blocks):
    # 넓어지는 고리(30m씩, 고리마다 여덟 방향) — 못 찾으면 None(그 점은 건너뛴다. 길 위에 세우느니 비워 둔다)
    for k in range(48):
        r = 30.0 * (k // 8)
        px, py = x + r * math.cos(k * math.pi / 4), y + r * math.sin(k * math.pi / 4)
        if not any(abs(px - bx) < hx and abs(py - by) < hy for bx, by, hx, hy in blocks):
            return px, py
    return None


def write_block(path, lines):
    text = open(path, encoding="utf-8", newline="").read()
    nl = "\r\n" if "\r\n" in text else "\n"
    body = nl.join([BEGIN, "# 대기열 947 — `fill_field_cover.py`(Forge)가 쓴다(손으로 고치면 다음에 덮인다)"] + lines + [END])
    if BEGIN in text:
        a = text.index(BEGIN)
        b = text.index(END) + len(END)
        text = text[:a] + body + text[b:]
    else:
        text = text.rstrip("\r\n") + nl + nl + body + nl
    open(path, "w", encoding="utf-8", newline="").write(text)


def main():
    name = next((a for a in sys.argv[1:] if not a.startswith("--")), "Borderland")
    reach = float(next((a.split("=", 1)[1] for a in sys.argv if a.startswith("--reach=")), 60))
    step = float(next((a.split("=", 1)[1] for a in sys.argv if a.startswith("--step=")), 300))
    extra = next((a.split("=", 1)[1] for a in sys.argv if a.startswith("--extra=")), "")
    path = cover_gaps.lvl_project.spec_path(name)
    text = open(path, encoding="utf-8").read()
    # 좌우(`x`) · 점(`point`) 대칭 — 둘 다 서쪽(x < 0)이 원본이고 레벨 빌더가 짝을 세운다(점 대칭의 짝은 (-x, -y))
    point = "mirror=point" in text
    mirror = "mirror=x" in text or point
    blocks = platforms(name)
    spots = [tuple(float(v) for v in p.split(",")) for p in extra.split(";") if p.strip()]
    write_block(path, [])
    feats = linear_features(name)  # 무리를 지운 뒤 — 길 · 흙 자국 · 산울타리만
    lanes = []  # (x, y, ux, uy, 종류) — 길섶 무리
    for round_ in range(6):
        fails, total = cover_gaps.gaps(name, reach, step)
        print(f"FIELDCOVER round {round_} points={total} gaps={len(fails)} spots={len(spots)}")
        new = 0
        for (_, _, x, y, _) in fails:
            if mirror and x > 0.5:
                x, y = (-x, -y) if point else (-x, y)  # 짝 줄의 점이 서쪽에서 안 찍힌 경우(줄 길이가 step으로 안 나뉘면 양쪽 점이 대칭이 아니다) — 서쪽 짝 자리에
            if mirror and abs(x) <= 0.5:
                x = -20.0
            # 길섶 자리가 빈 점에서 reach 안이어야 빈 점이 메워진다(더 먼 길 옆에 세우면 다음 바퀴에 같은 빈 점이 또 나와 맴돌았다)
            lane = lane_feature(x, y, feats, blocks, reach - 15.0)
            if lane is not None:
                lx, ly = lane[0], lane[1]
                if mirror and lx > -3.0:
                    lane = None  # 축 너머 짝 쪽 — 서쪽 짝이 따로 잡힌다
                elif any(math.hypot(lx - s[0], ly - s[1]) < 60 for s in lanes):
                    lane = None  # 그 길섶엔 이미 무리가 있는데도 비었다 — 숲으로
            if lane is not None:
                lanes.append(lane)
                new += 1
                continue
            # 90m 안에 길도 밭 경계도 없는 들판 — 작은 숲(숲 가장자리는 잡음 모양이라 덩어리로 읽힌다)
            spot = clear_spot(x, y, blocks)
            if spot is None:
                continue
            x, y = spot
            if any(math.hypot(x - sx, y - sy) < 90 for sx, sy in spots):
                continue
            spots.append((x, y))
            new += 1
        lines = []
        for lane in lanes:
            lines += lane_cluster(*lane, feats)
        for sx, sy in spots:
            lines += cluster(sx, sy, forest_only=True)
        write_block(path, lines)
        if new == 0:
            break
    fails, total = cover_gaps.gaps(name, reach, step)
    print(f"FIELDCOVER done points={total} gaps={len(fails)} clusters={len(spots)}")
    for f in fails:
        print(f"FIELDCOVER left {f[0]}-{f[1]} at({f[2]:.0f},{f[3]:.0f}) nearest={f[4]:.0f}m")


if __name__ == "__main__":
    main()
