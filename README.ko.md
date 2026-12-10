<div align="center">

[English](README.md) · **한국어** · [日本語](Docs/i18n/README.ja.md) · [简体中文](Docs/i18n/README.zh-CN.md) · [繁體中文](Docs/i18n/README.zh-TW.md) · [Español](Docs/i18n/README.es.md) · [Português (Brasil)](Docs/i18n/README.pt-BR.md) · [Deutsch](Docs/i18n/README.de.md) · [Français](Docs/i18n/README.fr.md) · [Русский](Docs/i18n/README.ru.md)

<img src="Docs/images/intro_banner.ko.svg" width="820" alt="Anvil, 언리얼 엔진 플러그인. AI 에이전트와 함께 맵과 UI를 만들어요">

# Anvil

**언리얼 프로젝트에 넣으면, 쓰던 AI 에이전트와 대화하며 에디터 작업을 할 수 있는 플러그인입니다.**
UI는 **위젯 블루프린트**로, 맵은 **.umap**으로, 수치는 **블루프린트 기본값**으로 저장됩니다. 에셋 · 블루프린트 노드 · 액터도 만들고 고칩니다.
Anvil 안에 AI가 들어 있지는 않습니다. Claude Code처럼 파일을 쓰고 명령을 실행하는 에이전트를 따로 준비해 주세요.

UE 5.5 · Win64 · C++ · 게임 모듈을 모름

[![Unreal Engine 5.5](https://img.shields.io/badge/Unreal_Engine-5.5-0E1128?logo=unrealengine&logoColor=white)](#설치)
[![Version 2.1](https://img.shields.io/badge/version-2.1-E2431E)](#21에서-새로-생긴-것-2026-12)
[![License: MIT](https://img.shields.io/badge/license-MIT-3DA639)](LICENSE)
[![Discord](https://img.shields.io/badge/Discord-참여-5865F2?logo=discord&logoColor=white)](https://discord.gg/fQasmAYw9D)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-후원-FF5E5B?logo=ko-fi&logoColor=white)](https://ko-fi.com/zip_yogurt)

</div>

---

<img src="Docs/images/anim_level.ko.svg" width="820" alt="움직이는 그림: 맵을 부탁하면 에이전트가 스펙을 쓰고, Anvil 검사가 긴 시야선을 찾고, 벽 한 줄을 더해 통과한다">

## 누가 무엇을 하나

| | 하는 일 |
| --- | --- |
| **나** | 원하는 것을 말합니다. "두 팀이 싸울 작은 맵을 만들어 줘" |
| **AI 에이전트**(Claude Code 등) | 스펙 파일과 Anvil 명령을 쓰고, 결과를 읽고 고칩니다 |
| **Anvil**(언리얼 플러그인) | 에디터 안에서 명령을 실행해 에셋으로 저장하고 로그 · 숫자 · 사진을 돌려줍니다 |

에이전트 없이 콘솔이나 작업대 창(도구 ▸ Anvil)에서 직접 써도 됩니다.

<img src="Docs/images/intro_loop.ko.jpg" width="820" alt="명령 네 줄을 적은 부탁 파일, 돌아온 로그, 에디터가 찍은 사진">

## 왜

AI 에이전트는 언리얼 에디터를 클릭할 수 없습니다. 대신 파일을 쓰고, 명령을 실행하고, 결과를 읽을 수 있습니다.
Anvil은 에디터 작업을 바로 그 방식으로 바꿉니다. 사람은 원하는 것을 말하고 에이전트가 실행합니다. 직접 보거나 손보고 싶을 때는 작업대 창을 열면 됩니다.

- **원본은 글자 파일**(`Config/UI/*.layout` · `Config/Levels/*.lvl` · `Config/Balance/*.ini`). 한 줄 고치고 다시 짓습니다. 커밋 · 리뷰가 됩니다
- **모든 일은 함수 하나**를 세 길로 부릅니다: 콘솔 명령 · 작업대 버튼 · 부탁 파일의 한 줄. 셋이 어긋날 수 없습니다
- **사람 없이**: 부탁 파일에 명령을 적고 에디터를 띄우고 로그를 읽습니다. CI · 스크립트 · AI(Claude Code 등)가 에디터를 부립니다
- **놓기가 아니라 검사**: 레벨 빌더는 맵이 *싸울 만한가*를 잽니다(시야선 · 걸어서 거리 · 엄폐 · 트인 곳 · 팀 공정성). 그리고 그림으로 보여 줍니다

## 어느 프로젝트에서나

Anvil은 게임을 모릅니다. 클래스는 리플렉션으로 찾고, 게임에 딸린 것은 전부 설정입니다.

| 만드는 것 | Anvil이 주는 것 | 정할 것 |
| --- | --- | --- |
| UMG 화면이 있는 모든 게임 | C++ 위젯 부모 + 글자 배치로 위젯 블루프린트 | 클래스 접두어 · 폴더 |
| 슈터 · 아레나 · MOBA · 생존 · 협동 맵 | 글자로 블록아웃, 시야선 · 길 · 엄폐 · 공정성 검사 | 명세의 종류(`Base` · `Objective` · `Cover` · 직접 만든 것)마다 세울 액터 클래스 |
| RPG 아이템 · 적 · 탈것 · 카드 · 강화 | 모든 블루프린트 × 고른 구조체 칸을 한 표로, 원본은 글자 | 기반 클래스 · 구조체 속성 · 칸 |
| 무엇이든 | 에셋 · 블루프린트 그래프 · 액터 조작을 콘솔 · 스크립트 · AI 에이전트로 | 없음 |

넷을 다 쓸 필요는 없습니다. 콘솔과 부탁 파일만 써도 됩니다.

## 빠른 시작

```bash
cd <프로젝트>/Plugins
git clone https://github.com/O3O-2022/Anvil.git Forge      # 폴더 이름을 Forge로 두면 옛 스크립트가 그대로 돈다
cd .. && python Plugins/Forge/Tools/forge.py build         # UE 5.5와 .uproject를 스스로 찾는다
```

에디터를 열고 **도구 ▸ Anvil**, 또는 콘솔에:

```
Forge.Help                               ; 모든 명령을 묶음별로
Forge.Asset.List /Game                   ; 프로젝트에 있는 것
LB.Build Crossroads                      ; Config/Levels/Crossroads.lvl을 블록아웃으로 세운다
LB.Check Crossroads                      ; 시야선 · 길 · 엄폐 · 공정성 → Saved/LevelBuilder/
WB.AutoAll XY                            ; XY로 시작하는 C++ 위젯 부모마다 위젯 블루프린트
```

에디터 없이도: `python Plugins/Forge/Tools/forge.py level plot Crossroads`가 스펙을 위에서 본 그림으로 그립니다.

<img src="Docs/images/anvil_spec_to_plan.png" width="820" alt="왼쪽 레벨 스펙, 오른쪽 그것으로 그린 평면도">

## 2.1에서 새로 생긴 것(2026-12)

출시 중인 게임에서 세 주 동안 만든 맵 도구를 다시 담았습니다. 전부 스펙 줄마다 켜는 것이고 게임을 모릅니다 — 가구 · 등 · 길가 소품은
**프로젝트 설정 ▸ Level Builder**에서 내 메쉬 이름에 잇습니다.

| 영역 | 무엇 | 스펙 |
| --- | --- | --- |
| 거리 | 포장길에 **인도 · 연석 · 횡단보도 · 신호등 · 가로등 · 표지 · 세운 차 · 정류장** | `Level … streets=on` · 길마다 `Platform … mat=Asphalt class=main\|local\|alley\|none sidewalk=1.5 parking=0.2 lights=off` |
| 실내 | 건물 쓰임대로 방을 채웁니다 — 창고 · 막사 · 집 · 사무실 · 학교 · 병원 · 가게 · 교회 · 공장 · 차고 …, 문 앞은 비웁니다 | `Building … floors(2) furnish=barracks` |
| 실제 같은 겉모습 | 박공 · 모임 · 평 지붕, 처마 · 굴뚝 · 발코니 · 가게 앞 · 캐노피 · 필로티, 반원 막사 · 빌라 · 아파트 | `Building … type=quonset` · `Trim … pitch(20)` |
| 실내 등 | 방마다 그림자 없는 천장 등 하나(방이 수백 개여도 가볍게), `lb.InteriorLights 0`으로 끕니다 | 프로젝트 설정 ▸ *Light Lumens* |
| 칠한 땅 | 게임 안 편집기가 깎고 칠한 땅을 스펙 옆 PNG 둘로(글자 수 MB 대신) | `Terrain … overlay=<이름> paintmats=Grass,Dirt` |
| 물 · 기둥 | 맵 전체 물을 절대 높이로, 가는 기둥은 내비메시에 구멍을 안 냅니다 | `absz` · 소품 *Affect Navigation* |
| 작업대 | 스펙 · 블루프린트 찾기 칸, 색으로 가른 검사 보고서(경고 주황 · 오류 빨강), 이름이 안 잘리는 고정 너비 수치표 칸 + 가로 스크롤, 칸이 맞는 에셋 목록, 따로 떼어 빨갛게 한 지우기, 제목 줄의 판 번호 · 도움말 | 도구 ▸ Anvil |
| 위젯 빌더 | 5천 줄 에디터 파일을 주제별로 나눴습니다(core · theme · frame · check · layout · auto · shot · skin) — 명령은 같고 빌드는 빠릅니다 | — |

<img src="Docs/images/anvil_level_gallery.png" width="820" alt="레벨 스펙 넷의 평면도: 거리, 마을, 8km 숲 맵, 작은 전장">

## Anvil로 만든 것

아래는 전부 이 플러그인으로 짓고 있는 실제 게임입니다 — 글자 스펙으로 세운 맵, `furnish=`로 채운 방, `.layout` 명세로 만든 화면.

<img src="Docs/images/intro_spec.ko.jpg" width="820" alt="시가지 레벨 스펙의 일부와 그것으로 세운 게임 속 맵">

<img src="Docs/images/intro_check.ko.jpg" width="820" alt="Crossroads 검사: 드러난 정도 지도와 잰 숫자">

<img src="Docs/images/intro_rooms.ko.jpg" width="820" alt="furnish= 한 단어로 채운 방 여섯">

<img src="Docs/images/anim_ui.ko.svg" width="820" alt="움직이는 그림: 배치 파일 한 줄마다 화면 조각이 놓이고 WBP_MapSelect 위젯 블루프린트로 저장된다">

<img src="Docs/images/intro_maps.ko.jpg" width="820" alt="하늘에서 본 공장과 농촌 맵">

## 새 기능: 출시 게임에서 옮겨 온 도구(2026-11)

이 플러그인을 만든 게임 안에서 자란 것들을, 게임을 모르는 Forge 기능으로 옮겼습니다.

| 분야 | 무엇 | 쓰는 법 |
| --- | --- | --- |
| UI | **UI Live** — `.layout`을 저장하면 떠 있는 게임의 그 위젯이 0.1초 안에 다시 짜입니다(WBP 다시 만들기 · 게임 다시 띄우기 없음) | `forge.py uilive WBP_X` · `Forge.UILive` — [UI Live](#ui-live-명세를-고치면-바로-보입니다) |
| UI | 명세 한 줄 · 칸 값 **규칙 한 벌** — 굽기와 미리보기가 같이 씁니다(구운 것 = 미리보기, 픽셀 차 1) | `ForgeUILive/Public/ForgeLayoutRules.h` |
| UI | **한 번에 굽기 + 문지기** — 디자이너에서 손본 WBP는 거절 | `forge.py uibake` · `forge.py guard` · `forge_guard.py` |
| UI | 사진 한 장 모음(줄 × 해상도) | `forge.contact_sheet()` |
| 레벨 | 에디터 없이 스펙 **배치도**(대칭 펼침 · 숲 · 길 · 엄폐 · 거점) | `forge.py level plot <스펙>` |
| 레벨 | **엄폐 간격** — 거점 사이 줄을 step m마다 찍어 reach m 안에 엄폐가 있나 | `forge.py level gaps <스펙> --reach=60 --step=300` |
| 레벨 | **빈 들판 채우기**: 빈 점에 엄폐 무리 · 간격이 제각각인 숲 · 산울타리 · 돌담 밭둑 그물과 흙길 | `level fill-cover` · `level forests` · `level fields`(저마다 제 `# @…-begin/-end` 칸만 다시 씀, 다시 돌려도 같음) |
| 레벨 | 흙길 부품 → 땅 칠(`Patch … road=dirt`, 길 내비는 그대로) | `forge.py level roads <스펙…>` |
| 레벨 | **스펙을 진짜 맵으로 굳히기**(움직이는 낮빛 · 레벨 빌더 하나 · 게임 액터를 맵에 저장) — `--force` · `--backup` 없이는 안 덮음 | `forge.py level make <스펙>` |
| 레벨 | 지금 스펙으로 **게임 액터 다시 굳히기**(손으로 옮긴 것 같으면 건너뜀) · 굳힌 액터 한 종류 옮기기 · 지우기 | `level rebake` · `level move` · `level remove` |
| 갈고리 | 게임만 아는 것은 게임에: 미리보기 내용 · 테마 · 런타임 `style=`(`FForgeUILive::Hooks()`), 생성기가 쓰는 소품 이름(`Config/Levels/LevelTools.json`), 맵마다 빛 · PlayerStart · 게임 모드(`forge_levels.make_level(…, lighting=, after_bake=, game_mode=)`) | — |

## 2.0에서 새로 생긴 것

| | |
| --- | --- |
| **자동 완성** | 두 글자를 치고 **Tab**을 누르면 맞는 명령을 차례로 넣습니다(`Forge.*` · `WB.*` · `LB.*`가 먼저, 다음이 엔진 명령) |
| **명령 기록** | **↑ / ↓**로 전에 친 명령을 다시 부릅니다. 에디터를 껐다 켜도 남습니다. **Esc**는 줄 비우기 |
| **줄 거르기** | 검색 칸에 치는 대로 콘솔 출력을 거릅니다 |
| **영어 · 한국어** | 에디터 언어를 따릅니다. `Forge.Lang en\|ko\|auto`로 바꿉니다. 표는 `Resources/Lang/en.tsv`(다시 빌드 없이 고칩니다) |
| **마지막 탭 기억** | 창을 다시 열면 마지막에 쓴 탭으로 |
| **`Forge.Show`** | `Forge.Show level Crossroads` · `bp BP_Rifle` · `assets /Game/UI`. 콘솔에서 찾은 것을 그 탭으로 바로 엽니다 |
| **`Forge.Asset.SetAll`** | 폴더 안 한 클래스의 에셋 전부에 같은 속성 값. `dry`를 붙이면 바뀔 것만 봅니다. 저장은 끝에 한 번, 되돌리기도 한 번 |
| **`Forge.Batch`** | 한 줄에 여러 명령: `Forge.Batch A \| B \| wait 2 \| C`. 콘솔이나 에디터의 `-ExecCmds`에서 |

<img src="Docs/images/anvil_console.gif" width="820" alt="콘솔: Tab 자동 완성, 다음에 한꺼번에 바꾸기 미리보기">

## 모듈

| 모듈 | 종류 | 하는 일 | 명령 |
| --- | --- | --- | --- |
| **WidgetBuilderEditor** | 에디터 | C++ 부모로 위젯 블루프린트를 만듭니다: `BindWidget`을 찾아 같은 위젯을 넣고, 버튼 이벤트를 잇고, `.layout` 명세로 배치 · 가독성 검사 · 사진 | `WB.*` |
| **LevelBuilder** | 런타임 | 글자 레벨 명세 → 복제되는 블록아웃 → 게임플레이 분석 + 위에서 본 열지도 | `LB.*` · `?Level=` |
| **ForgeData** | 런타임 | 텍스트 덮어쓰기 표: 클래스 이름으로 나눈 절 × 구조체 멤버 경로. 런타임에 얹고, 주석 · 차례를 지키며 고칩니다 | — |
| **ForgeEditor** | 에디터 | 엔진 조작, 작업대 창(도구 ▸ Anvil), 부탁 파일 실행기 | `Forge.*` |
| **ForgeUILive** | 개발 도구 | 바로 보며 고치기: `.layout`을 저장하면 떠 있는 게임의 그 위젯이 0.1초 안에 다시 짜입니다. 위젯 빌더가 굽는 명세 한 줄 규칙(`ForgeLayoutRules.h`)도 여기 있습니다. **Test · Shipping 빌드에는 안 들어갑니다** | `Forge.UILive` · `-ForgeUILive=` |

> 비공개였을 때 이름이 **Forge**였습니다. 모듈 이름과 `Forge.*` 명령은 그대로 둡니다. 쓰던 프로젝트 · 스크립트 · 부탁 파일이 그대로 돕니다.

### 명세로 위젯

```
Canvas
  TitleText @TopCenter pos(0,70) align(0.5,0) style=Title center
  MapList @LeftFill pos(60,180) size(520,0) …
```

`WB.AutoAll <접두어>`는 그 접두어의 C++ 위젯 부모마다 위젯 블루프린트를 만들고, 묶인 위젯을 다 넣고, `Config/UI/<클래스>.layout`(들여쓰기 = 트리)대로 배치해 저장합니다.
`WB.ShotPie`는 진짜 PIE 화면을 1920×1080으로 찍습니다.

<img src="Docs/images/widget_from_spec.png" width="640" alt="글자 명세로 배치한 위젯">

### UI Live: 명세를 고치면 바로 보입니다

여백 하나 고칠 때마다 위젯 블루프린트를 다시 입히고 게임을 새로 띄우면 몇 분씩 듭니다. UI Live는 게임 하나를 띄워 두고, 명세를 저장할 때마다
그 위젯을 **제자리에서** 다시 짭니다. WBP 에셋은 끝에 한 번 구울 때까지 안 건드립니다.

```bash
python Plugins/Forge/Tools/forge.py uilive WBP_KillBanner           # 게임을 띄우고(빈 맵) 위젯을 연다
#   … Config/UI/<C++ 부모>.layout을 고쳐 저장 → 0.1초 안에 다시 짜인다
python Plugins/Forge/Tools/forge.py uilive shot --res 1920x1080,2560x1600   # 사진 → Saved/UILive/
python Plugins/Forge/Tools/forge.py uibake WBP_KillBanner           # 다 고쳤으면 에셋에 한 번 굽는다(헤드리스 에디터)
```

- **굽는 규칙과 같습니다.** 명세 뜯기와 칸 값(`@앵커` · `pos` · `size` · `pad` · `fill` · `margin` …)은 `ForgeLayoutRules` 한 곳에 있고, 위젯 빌더와
  미리보기가 같은 함수를 씁니다 — 본 대로 구워집니다.
- **사람이 손본 WBP는 안 덮습니다.** `uibake`는 먼저 `forge_guard.py`에 묻습니다. `Config/UI/HandEdited.txt`에 적힌 것 · 마지막으로 구운 뒤 에디터에서
  저장된 것(해시가 다름) · 도구가 구운 적 없는 것은 굽지 않습니다(확인한 뒤 `--overwrite` 한 번). 적기: `forge.py guard mark WBP_X`.
- **빌드를 막지 않습니다.** `forge.py build`가 떠 있는 엔진에 비켜 달라고 하고, 빌드가 끝나면 같은 위젯을 연 채 돌아옵니다. 에디터에서 그 WBP를
  저장해도 다시 띄웁니다(떠 있는 게임은 에셋을 다시 못 읽습니다). 20분 쉬면 내립니다.
- **게임 갈고리.** 이 모듈은 게임을 모릅니다. 게임 모듈의 개발용 파일에서 `FForgeUILive::Hooks()`를 채웁니다: `FillPreview`(빈 위젯에 가짜 내용) ·
  `AfterApply`(테마 다시 칠하기) · `ApplyStyle`(`style=`을 런타임에) · `WidgetFolders` · `LayoutDir`. 모듈이 있는 빌드에서만 기댑니다:

  ```csharp
  if (Target.bBuildDeveloperTools) { PrivateDependencyModuleNames.Add("ForgeUILive"); PrivateDefinitions.Add("WITH_FORGE_UILIVE=1"); }
  else { PrivateDefinitions.Add("WITH_FORGE_UILIVE=0"); }
  ```
- **내 띄우기 도구에.** 스크립트에서 `UILiveHost`를 물려받아(빌드 차례 · 띄울 플래그 · 이름 줄임 · 내 굽기 스크립트) `forge.run_uilive(host, args)` ·
  `forge.run_uibake(host, args)`를 부릅니다.
- 아무 게임 · PIE 판의 콘솔에서도 됩니다: `Forge.UILive open WBP_X` · `reload` · `shot` · `res 2560x1600` · `list` · `close`.

### 명세로 레벨, 판정까지

```
Level Crossroads size(120,80) mirror=point walls(6)
Base team=0 at(-54,-30) radius(4)
Objective B at(0,0) radius(9)
Cover high at(-14,-11) size(1.5,1.5)
```

`LB.Check <이름|all>`은 보고서와 지도를 냅니다: 시야선 열지도 · 본진에서 거점까지 걷는 길 · 엄폐 · 드러난 땅 · 대칭과 공정성.
`LB.Build`는 에디터에서나 런타임(`?Level=<이름>`)에 블록아웃을 세웁니다. 명세 글자만 복제되고, 손님 쪽이 같은 벽을 짓습니다.

<img src="Docs/images/anvil_tab1.png" width="820" alt="레벨 탭: 검사 보고서와 지도">

### 글자로 된 수치표

블루프린트 클래스 이름으로 나눈 텍스트 파일이 런타임에 구조체 값을 덮습니다. 작업대는 블루프린트 × 칸을 한 표로 보여 주고, 고치면 주석을 지키며 파일에 적습니다.
내보낼 때는 `Balance.Bake`가 값을 블루프린트에 굽습니다.

<img src="Docs/images/anvil_tab2.png" width="820" alt="수치 탭">

### 엔진 조작: `Forge.Help`

| 묶음 | 명령 |
| --- | --- |
| 에셋 | `Asset.List <폴더> [클래스]` · `Find` · `Create <클래스> <경로>` · `Duplicate` · `Rename`(참조가 따라갑니다) · `Delete [force]` · `Get/Set <경로> <속성 경로> <값>` · **`SetAll <폴더> <클래스> <속성 경로> <값> [dry]`** · `Save` · `Refs` · `Open` |
| 블루프린트 | `BP.Create <부모> <경로>` · `BP.Defaults` · `BP.Set <bp> Stats.Combat.Damage 30` · `BP.Vars` · `BP.AddVar` · `BP.Graphs` · `BP.Nodes <bp> [그래프\|*] [거르기]` · `BP.Pin <bp> <노드> <핀> <값>` · `BP.AddCall <bp> <그래프> <클래스.함수>` · `BP.AddEvent` · `BP.Link <bp> #3:then #5:execute` · `BP.Unlink` · `BP.DeleteNode` · `BP.Compile` · `BP.Save` · `BP.Open` |
| 액터 · 레벨 | `Actor.List` · `Actor.Spawn <클래스\|bp> x y z [yaw] [이름표]` · `Actor.Delete` · `Actor.Get/Set <이름표> <속성 경로> <값>` · `Actor.Move` · `Actor.Select` · `Level.Open` · `Level.Save` |
| 수치표 | `Balance.Show [bp]` · `Balance.Set <bp> <칸> <값>` · `Balance.Bake` · `Balance.Import` |
| 그 밖 | `Run <파일>` · **`Batch <명령> \| <명령> …`** · **`Lang <en\|ko\|auto\|reload>`** · **`Show <level\|bp\|assets> <이름>`** · `Shot <탭> [이름]` · `ShotWindow [이름]` |

쓰는 명령은 트랜잭션이라 Ctrl+Z가 됩니다. 노드는 `#번호`(`BP.Nodes`가 보여 줍니다)나 GUID 앞 8자로 가리킵니다.

<img src="Docs/images/anvil_tab3.png" width="820" alt="블루프린트 탭: 클래스 기본값 · 노드 · 핀">

## 사람 없이: 부탁 파일

`Saved/ForgeRequest.txt`를 적고 에디터를 `-unattended -nosplash -nopause`로 띄웁니다. 다 뜨면 줄을 차례로 돌리고, 결과를 모두
`Saved/Forge/request.log`에 적고 닫습니다(`stay` 줄이 있으면 안 닫습니다).

```
wait 25                          ; 에셋 레지스트리가 다 훑을 때까지
Forge.BP.Nodes BP_Rifle * Reload
Forge.BP.Pin BP_Rifle #12 NewValue 30
Forge.BP.Compile BP_Rifle
Forge.BP.Save BP_Rifle
Forge.Show bp BP_Rifle
Forge.Shot 3 rifle_after         ; 작업대를 Saved/Forge/ 에 찍는다
```

함께 든 명령줄 도구(파이썬 표준 라이브러리만, 엔진 · 프로젝트를 스스로 찾습니다):

```bash
python Plugins/Forge/Tools/forge.py env
python Plugins/Forge/Tools/forge.py build
python Plugins/Forge/Tools/forge.py run "Forge.Asset.List /Game/UI" "WB.AutoAll XY"
python Plugins/Forge/Tools/forge.py py Content/Python/make_things.py arg1
python Plugins/Forge/Tools/forge.py uilive WBP_X     # 바로 보며 고치기(UI Live)
python Plugins/Forge/Tools/forge.py uibake WBP_X     # 명세를 WBP에 굽기 — 손본 것은 거절
python Plugins/Forge/Tools/forge.py guard status     # 손본 WBP 문지기
```

## Claude Code와 함께

[`Claude/skills/forge`](Claude/skills/forge/SKILL.md)를 프로젝트의 `.claude/skills/`에 베낍니다. 어느 명령이 무엇을 하는지, 에디터를 사람 없이 띄우는 법,
함정(따옴표 · BOM · 빌드를 막는 `Live Coding` · 닫으면 안 되는 에디터)을 에이전트에게 알려 줍니다.

## 설치

1. 이 폴더를 `<프로젝트>/Plugins/Forge`에 베낍니다(`git clone https://github.com/O3O-2022/Anvil.git Plugins/Forge`나 서브모듈도 됩니다)
2. 프로젝트 파일을 다시 만들고 에디터 타깃을 빌드합니다(`python Plugins/Forge/Tools/forge.py build`)
3. **프로젝트 설정 ▸ 플러그인 ▸ Widget Builder**: *Default Prefix*(C++ 클래스 접두어) · *Default Folder*.
   **프로젝트 설정 ▸ 플러그인 ▸ Forge**: 수치표 원본 · 부탁 파일
4. **도구 ▸ Anvil**을 엽니다

필요한 것: UE 5.5, Win64 에디터, `ProceduralMeshComponent`(플러그인이 켭니다).

## 설정

```ini
[/Script/WidgetBuilderEditor.WidgetBuilderSettings]
DefaultPrefix=XY                 ; 이것으로 시작하는 C++ 위젯 부모
DefaultFolder=/Game/UI/Widgets
+IconFolders=/Game/UI/Icons      ; 위젯 이름으로 아이콘을 찾는다(HealthIcon → T_Icon_Health)
PreviewMap=/Game/Maps/Empty      ; WB.ShotPie 배경(비우면 지금 맵)

[/Script/ForgeEditor.ForgeSettings]
BalanceFile=Config/Balance/Overrides.ini
BalanceBaseClass=/Script/MyGame.MyWeaponBase
BalanceStructProperty=Stats
RequestFile=Saved/ForgeRequest.txt
+ConsoleLogCategories=LogMyGame  ; 작업대 콘솔 탭에 보일 로그
```

## 함께하기

- **Discord**: 질문 · 버그 · 만든 것 자랑 → https://discord.gg/fQasmAYw9D
- **Ko-fi**: Anvil이 시간을 아껴 줬다면 → https://ko-fi.com/zip_yogurt

---

## 라이선스

[MIT](LICENSE) — 상업 · 무료 게임에 넣고, 고치고, 출시해도 됩니다. 크레딧 한 줄은 반갑지만 필수는 아닙니다.

<sub><b>CombatBox</b>(UE 5.5 전쟁 샌드박스) 안에서 자라, 어느 프로젝트에서나 쓰게 떼어 냈습니다. 레벨 그림은 그 게임의 실제 맵입니다.</sub>
