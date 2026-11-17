# 흙길 부품(`Platform … mat=Dirt` 얇은 판)을 **땅 칠**(`Patch … mat=Dirt road=dirt`)로 바꾼다(대기열 955 — 사용자 2026-11-16 "흙길은 그냥
# 페인팅으로 하고 파트는 빼버려, 도로라면 파트 같은 걸 넣고").
#   python Plugins/Forge/Tools/Levels/dirt_roads_to_paint.py <맵…> [--dry]
#
# 포장 도로(아스팔트)는 부품 그대로. 높이 뜬 판(z > 0.5 · 두께 0.5m 넘음 — 다리 · 단)은 길이 아니라 그대로 둔다.
# `road=dirt` — 레벨 빌더가 `navroads=on` 맵에서 이 칠을 길 띠 내비로 본다(부품이 빠져도 AI가 흙길로 다닌다). `nav=off` 같은 다른 이름=값은 옮긴다.
# 칠의 가장자리(edge)는 길 폭에 맞춘다 — 좁은 길(5m)에 넓은 번짐이면 얼룩이 되고, 넓은 길에 좁은 번짐이면 칼로 자른 띠가 된다.
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lvl_project  # noqa: E402

ROOT = lvl_project.ROOT


def convert(line):
    body, sep, comment = line.partition("#")
    s = body.strip()
    if not re.match(r"^Platform\b", s) or not re.search(r"\bmat=Dirt\b", s):
        return None
    z = re.search(r"\bz\(([-\d.]+)\)", s)
    h = re.search(r"\bh\(([\d.]+)\)", s)
    if (z and float(z.group(1)) > 0.5) or (h and float(h.group(1)) > 0.5):
        return None
    at = re.search(r"\bat\([^)]*\)", s).group(0)
    size = re.search(r"\bsize\(([\d.]+),([\d.]+)", s)
    w, l = float(size.group(1)), float(size.group(2))
    rot = re.search(r"\brot\([^)]*\)", s)
    extra = [t for t in s.split() if "=" in t and not t.startswith("mat=")]
    edge = max(1.5, min(4.0, min(w, l) * 0.3))
    out = f"Patch {at} size({size.group(1)},{size.group(2)})" + (f" {rot.group(0)}" if rot else "")
    out += f" mat=Dirt edge={edge:g} road=dirt" + "".join(" " + t for t in extra)
    if sep:
        out += "  #" + comment.rstrip("\r\n")
    return out


def main():
    names = [a for a in sys.argv[1:] if not a.startswith("--")]
    for name in names:
        path = lvl_project.spec_path(name)
        text = open(path, encoding="utf-8", newline="").read()
        nl = "\r\n" if "\r\n" in text else "\n"
        lines = text.split(nl)
        n = 0
        for i, line in enumerate(lines):
            new = convert(line)
            if new:
                lines[i] = new
                n += 1
        print(f"DIRTROADS {name} converted={n}")
        if n and "--dry" not in sys.argv:
            open(path, "w", encoding="utf-8", newline="").write(nl.join(lines))


if __name__ == "__main__":
    main()
