<div align="center">

# Forge

**글자와 명령으로 언리얼 게임을 짓는다.**
에디터 플러그인 하나 — 배치 명세로 위젯 · 글자 명세로 레벨(게임플레이 검사까지) · 텍스트 수치표 · 엔진 조작(애셋 · 블루프린트 기본값과 **노드**
· 액터). 전부 콘솔 명령이고, 사람 없이 에디터를 부리는 부탁 파일, 탭 달린 작업대 창이 있다.

UE 5.5 · Win64 · C++ · 게임 모듈을 모름 · [English](README.md)

<img src="Docs/images/forge_balance.png" width="720" alt="Forge 작업대 — 무기 수치 탭">

</div>

---

## 왜

에디터 작업은 클릭이다. 클릭은 리뷰도 diff도 다음 브랜치에서 되풀이도 안 되고 — AI 에이전트가 할 수도 없다. Forge는 에디터를 **원본이 글자인 명령**으로 바꾼다.

- **원본은 글자 파일**(`Config/UI/*.layout` · `Config/Levels/*.lvl` · `Config/Balance/*.ini`) — 한 줄 고치고 다시 짓는다. 커밋 · 리뷰가 된다
- **모든 일은 함수 하나**를 세 길로 — 콘솔 명령 · 작업대 버튼 · 부탁 파일의 한 줄. 셋이 어긋날 수 없다
- **사람 없이** — 부탁 파일에 명령을 적고 에디터를 띄우고 로그를 읽는다. CI · 스크립트 · AI(Claude Code 등)가 에디터를 부린다
- **놓기가 아니라 검사** — 레벨 빌더는 맵이 *싸울 만한가*를 잰다: 시야선 · 걸어서 거리 · 엄폐 · 트인 곳 · 팀 공정성 — 그리고 그림으로

## 모듈

| 모듈 | 종류 | 하는 일 | 명령 |
| --- | --- | --- | --- |
| **WidgetBuilderEditor** | 에디터 | C++ 부모로 위젯 블루프린트: `BindWidget`을 찾아 같은 위젯을 넣고, 버튼 이벤트를 잇고, `.layout` 명세로 배치 · 가독성 검사 · 사진 | `WB.*` |
| **LevelBuilder** | 런타임 | 글자 레벨 명세 → 복제되는 블록아웃 → 게임플레이 분석 + 위에서 본 열지도 | `LB.*` · `?Level=` |
| **ForgeData** | 런타임 | 텍스트 덮어쓰기 표 — 클래스 절 × 구조체 멤버 경로. 런타임에 적용, 주석 · 순서를 지키며 고침 | — |
| **ForgeEditor** | 에디터 | 엔진 조작 · 작업대 창(도구 ▸ Forge) · 부탁 파일 | `Forge.*` |

위젯 · 레벨 명세의 모양과 명령 표는 [README.md](README.md)와 같다.

<img src="Docs/images/level_check_map.png" width="560" alt="레벨 검사 — 시야선 열지도와 동선">

## 사람 없이 — 부탁 파일

`Saved/ForgeRequest.txt`를 적고 에디터를 `-unattended -nosplash -nopause`로 띄우면, 다 뜬 뒤 한 줄씩 치고 `Saved/Forge/request.log`에 남기고 닫는다.

```bash
python Plugins/Forge/Tools/forge.py env        # 엔진 · 프로젝트 찾기(경로를 적지 않는다)
python Plugins/Forge/Tools/forge.py build      # 에디터 빌드 — 오류 · 경고만
python Plugins/Forge/Tools/forge.py run "Forge.BP.Nodes BP_Rifle * Reload" "Forge.BP.Compile BP_Rifle"
python Plugins/Forge/Tools/forge.py py Content/Python/make_things.py 인자
```

## Claude Code와 쓰기

[`Claude/skills/forge`](Claude/skills/forge/SKILL.md)를 프로젝트의 `.claude/skills/`에 복사한다 — 어떤 명령이 무엇을 하는지, 에디터를 사람 없이 부리는 법, 함정
(따옴표 · BOM · Live Coding이 빌드를 막음 · 끄면 안 되는 에디터)이 적혀 있다.

## 설치

1. 이 폴더를 `<프로젝트>/Plugins/Forge`로(또는 git 서브모듈)
2. 프로젝트 파일을 다시 만들고 에디터 빌드(`forge.py build`)
3. **프로젝트 설정 ▸ 플러그인 ▸ Widget Builder** — *Default Prefix*(C++ 클래스 접두어) · *Default Folder*. **▸ Forge** — 수치표 · 부탁 파일
4. **도구 ▸ Forge**

---

<sub>지금은 비공개. **CombatBox**(UE 5.5 전쟁 샌드박스)를 만들며 나왔다. 공개 전에 라이선스를 정한다 — 그때까지 모든 권리 보유.</sub>
