<div align="center">

<img src="Docs/images/anvil_banner.png" width="820" alt="Anvil — 글자와 명령으로 언리얼 게임을 짓는다">

# Anvil

**글자와 명령으로 언리얼 게임을 짓는다.**
에디터 플러그인 하나: 배치 명세로 위젯, 글자 명세로 레벨(게임플레이 검사까지), 텍스트 수치표, 엔진 조작(애셋 · 블루프린트 기본값과 **노드** · 액터).
전부 콘솔 명령이고, 사람 없이 에디터를 부리는 부탁 파일과 탭 달린 작업대 창이 있다.

UE 5.5 · Win64 · C++ · 게임 모듈을 모름 · [English](README.md)

[![Unreal Engine 5.5](https://img.shields.io/badge/Unreal_Engine-5.5-0E1128?logo=unrealengine&logoColor=white)](#설치)
[![Version 2.1](https://img.shields.io/badge/version-2.1-F0A030)](#21에서-새로-생긴-것-2026-12)
[![License: MIT](https://img.shields.io/badge/license-MIT-3DA639)](LICENSE)
[![Discord](https://img.shields.io/badge/Discord-참여-5865F2?logo=discord&logoColor=white)](https://discord.gg/jHMqFSDtq)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-후원-FF5E5B?logo=ko-fi&logoColor=white)](https://ko-fi.com/zip_yogurt)

<img src="Docs/images/anvil_hero.svg" width="820" alt="레벨 스펙이 한 줄씩 써지면 맵 조각이 나타나고 LB.Check가 판정하는 애니메이션">

<img src="Docs/images/anvil_tabs.gif" width="820" alt="Anvil 작업대 — 여섯 탭">

</div>

---

## 왜

에디터 작업은 클릭이다. 클릭은 리뷰도 diff도 안 되고, 다음 브랜치에서 되풀이할 수도, AI 에이전트가 할 수도 없다. Anvil은 에디터를 **원본이 글자인 명령**으로 바꾼다.

- **원본은 글자 파일**(`Config/UI/*.layout` · `Config/Levels/*.lvl` · `Config/Balance/*.ini`). 한 줄 고치고 다시 짓는다. 커밋 · 리뷰가 된다
- **모든 일은 함수 하나**를 세 길로 부른다: 콘솔 명령 · 작업대 버튼 · 부탁 파일의 한 줄. 셋이 어긋날 수 없다
- **사람 없이**: 부탁 파일에 명령을 적고 에디터를 띄우고 로그를 읽는다. CI · 스크립트 · AI(Claude Code 등)가 에디터를 부린다
- **놓기가 아니라 검사**: 레벨 빌더는 맵이 *싸울 만한가*를 잰다(시야선 · 걸어서 거리 · 엄폐 · 트인 곳 · 팀 공정성). 그리고 그림으로 보여 준다

## 어느 프로젝트에서나

Anvil은 게임을 모른다. 클래스는 리플렉션으로 찾고, 게임에 딸린 것은 전부 설정이다.

| 만드는 것 | Anvil이 주는 것 | 정할 것 |
| --- | --- | --- |
| UMG 화면이 있는 모든 게임 | C++ 위젯 부모 + 글자 배치로 위젯 블루프린트 | 클래스 접두어 · 폴더 |
| 슈터 · 아레나 · MOBA · 생존 · 협동 맵 | 글자로 블록아웃, 시야선 · 길 · 엄폐 · 공정성 검사 | 명세의 종류(`Base` · `Objective` · `Cover` · 직접 만든 것)마다 세울 액터 클래스 |
| RPG 아이템 · 적 · 탈것 · 카드 · 강화 | 모든 블루프린트 × 고른 구조체 칸을 한 표로, 원본은 글자 | 기반 클래스 · 구조체 속성 · 칸 |
| 무엇이든 | 에셋 · 블루프린트 그래프 · 액터 조작을 콘솔 · 스크립트 · AI 에이전트로 | 없음 |

넷을 다 쓸 필요는 없다. 콘솔과 부탁 파일만 써도 된다.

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

에디터 없이도: `python Plugins/Forge/Tools/forge.py level plot Crossroads`가 스펙을 위에서 본 그림으로 그린다.

<img src="Docs/images/anvil_spec_to_plan.png" width="820" alt="왼쪽 레벨 스펙, 오른쪽 그것으로 그린 평면도">

## 2.1에서 새로 생긴 것(2026-12)

출시 중인 게임에서 세 주 동안 만든 맵 도구를 다시 담았다. 전부 스펙 줄마다 켜는 것이고 게임을 모른다 — 가구 · 등 · 길가 소품은
**프로젝트 설정 ▸ Level Builder**에서 내 메쉬 이름에 잇는다.

| 영역 | 무엇 | 스펙 |
| --- | --- | --- |
| 거리 | 포장길에 **인도 · 연석 · 횡단보도 · 신호등 · 가로등 · 표지 · 세운 차 · 정류장** | `Level … streets=on` · 길마다 `Platform … mat=Asphalt class=main\|local\|alley\|none sidewalk=1.5 parking=0.2 lights=off` |
| 실내 | 건물 쓰임대로 방을 채운다 — 창고 · 막사 · 집 · 사무실 · 학교 · 병원 · 가게 · 교회 · 공장 · 차고 …, 문 앞은 비운다 | `Building … floors(2) furnish=barracks` |
| 실제 같은 겉모습 | 박공 · 모임 · 평 지붕, 처마 · 굴뚝 · 발코니 · 가게 앞 · 캐노피 · 필로티, 반원 막사 · 빌라 · 아파트 | `Building … type=quonset` · `Trim … pitch(20)` |
| 실내 등 | 방마다 그림자 없는 천장 등 하나(방이 수백 개여도 가볍게), `lb.InteriorLights 0`으로 끈다 | 프로젝트 설정 ▸ *Light Lumens* |
| 칠한 땅 | 게임 안 편집기가 깎고 칠한 땅을 스펙 옆 PNG 둘로(글자 수 MB 대신) | `Terrain … overlay=<이름> paintmats=Grass,Dirt` |
| 물 · 기둥 | 맵 전체 물을 절대 높이로, 가는 기둥은 내비메시에 구멍을 안 낸다 | `absz` · 소품 *Affect Navigation* |
| 작업대 | 스펙 · 블루프린트 찾기 칸, 색으로 가른 검사 보고서(경고 주황 · 오류 빨강), 이름이 안 잘리는 고정 너비 수치표 칸 + 가로 스크롤, 칸이 맞는 에셋 목록, 따로 떼어 빨갛게 한 지우기, 제목 줄의 판 번호 · 도움말 | 도구 ▸ Anvil |
| 위젯 빌더 | 5천 줄 에디터 파일을 주제별로 나눴다(core · theme · frame · check · layout · auto · shot · skin) — 명령은 같고 빌드는 빠르다 | — |

<img src="Docs/images/anvil_level_gallery.png" width="820" alt="레벨 스펙 넷의 평면도: 거리, 마을, 8km 숲 맵, 작은 전장">

## Anvil로 만든 것

아래는 전부 이 플러그인으로 짓고 있는 실제 게임이다 — 글자 스펙으로 세운 맵, `furnish=`로 채운 방, `.layout` 명세로 만든 화면.

<img src="Docs/images/anvil_spec_to_game.jpg" width="820" alt="시가지: 글자 스펙, 평면도, 게임 안에서 세운 맵">

<img src="Docs/images/anvil_maps.jpg" width="820" alt="하늘에서 본 맵 셋: 시가지, 공장, 농촌">

<img src="Docs/images/anvil_interiors.jpg" width="820" alt="종류대로 가구를 채운 건물 안: 아파트, 사무실, 진료소, 가게, 창고, 막사, 교회">

<img src="Docs/images/anvil_ui.jpg" width="820" alt="게임 화면 둘과 그것을 만든 배치 명세">

## 새 기능: 출시 게임에서 옮겨 온 도구(2026-11)

이 플러그인을 만든 게임 안에서 자란 것들을, 게임을 모르는 Forge 기능으로 옮겼다.

| 분야 | 무엇 | 쓰는 법 |
| --- | --- | --- |
| UI | **UI Live** — `.layout`을 저장하면 떠 있는 게임의 그 위젯이 0.1초 안에 다시 짜인다(WBP 다시 만들기 · 게임 다시 띄우기 없음) | `forge.py uilive WBP_X` · `Forge.UILive` — [UI Live](#ui-live-명세를-고치면-바로-보인다) |
| UI | 명세 한 줄 · 칸 값 **규칙 한 벌** — 굽기와 미리보기가 같이 쓴다(구운 것 = 미리보기, 픽셀 차 1) | `ForgeUILive/Public/ForgeLayoutRules.h` |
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
| **자동 완성** | 두 글자를 치고 **Tab**을 누르면 맞는 명령을 차례로 넣는다(`Forge.*` · `WB.*` · `LB.*`가 먼저, 다음이 엔진 명령) |
| **명령 기록** | **↑ / ↓**로 전에 친 명령을 다시 부른다. 에디터를 껐다 켜도 남는다. **Esc**는 줄 비우기 |
| **줄 거르기** | 검색 칸에 치는 대로 콘솔 출력을 거른다 |
| **영어 · 한국어** | 에디터 언어를 따른다. `Forge.Lang en\|ko\|auto`로 바꾼다. 표는 `Resources/Lang/en.tsv`(다시 빌드 없이 고친다) |
| **마지막 탭 기억** | 창을 다시 열면 마지막에 쓴 탭으로 |
| **`Forge.Show`** | `Forge.Show level Crossroads` · `bp BP_Rifle` · `assets /Game/UI`. 콘솔에서 찾은 것을 그 탭으로 바로 연다 |
| **`Forge.Asset.SetAll`** | 폴더 안 한 클래스의 에셋 전부에 같은 속성 값. `dry`를 붙이면 바뀔 것만 본다. 저장은 끝에 한 번, 되돌리기도 한 번 |
| **`Forge.Batch`** | 한 줄에 여러 명령: `Forge.Batch A \| B \| wait 2 \| C`. 콘솔이나 에디터의 `-ExecCmds`에서 |

<img src="Docs/images/anvil_console.gif" width="820" alt="콘솔: Tab 자동 완성, 다음에 한꺼번에 바꾸기 미리보기">

## 모듈

| 모듈 | 종류 | 하는 일 | 명령 |
| --- | --- | --- | --- |
| **WidgetBuilderEditor** | 에디터 | C++ 부모로 위젯 블루프린트를 만든다: `BindWidget`을 찾아 같은 위젯을 넣고, 버튼 이벤트를 잇고, `.layout` 명세로 배치 · 가독성 검사 · 사진 | `WB.*` |
| **LevelBuilder** | 런타임 | 글자 레벨 명세 → 복제되는 블록아웃 → 게임플레이 분석 + 위에서 본 열지도 | `LB.*` · `?Level=` |
| **ForgeData** | 런타임 | 텍스트 덮어쓰기 표: 클래스 이름으로 나눈 절 × 구조체 멤버 경로. 런타임에 얹고, 주석 · 차례를 지키며 고친다 | — |
| **ForgeEditor** | 에디터 | 엔진 조작, 작업대 창(도구 ▸ Anvil), 부탁 파일 실행기 | `Forge.*` |
| **ForgeUILive** | 개발 도구 | 바로 보며 고치기: `.layout`을 저장하면 떠 있는 게임의 그 위젯이 0.1초 안에 다시 짜인다. 위젯 빌더가 굽는 명세 한 줄 규칙(`ForgeLayoutRules.h`)도 여기 있다. **Test · Shipping 빌드에는 안 들어간다** | `Forge.UILive` · `-ForgeUILive=` |

> 비공개였을 때 이름이 **Forge**였다. 모듈 이름과 `Forge.*` 명령은 그대로 둔다. 쓰던 프로젝트 · 스크립트 · 부탁 파일이 그대로 돈다.

### 명세로 위젯

```
Canvas
  TitleText @TopCenter pos(0,70) align(0.5,0) style=Title center
  MapList @LeftFill pos(60,180) size(520,0) …
```

`WB.AutoAll <접두어>`는 그 접두어의 C++ 위젯 부모마다 위젯 블루프린트를 만들고, 묶인 위젯을 다 넣고, `Config/UI/<클래스>.layout`(들여쓰기 = 트리)대로 배치해 저장한다.
`WB.ShotPie`는 진짜 PIE 화면을 1920×1080으로 찍는다.

<img src="Docs/images/widget_from_spec.png" width="640" alt="글자 명세로 배치한 위젯">

### UI Live: 명세를 고치면 바로 보인다

여백 하나 고칠 때마다 위젯 블루프린트를 다시 입히고 게임을 새로 띄우면 몇 분씩 든다. UI Live는 게임 하나를 띄워 두고, 명세를 저장할 때마다
그 위젯을 **제자리에서** 다시 짠다. WBP 에셋은 끝에 한 번 구울 때까지 안 건드린다.

```bash
python Plugins/Forge/Tools/forge.py uilive WBP_KillBanner           # 게임을 띄우고(빈 맵) 위젯을 연다
#   … Config/UI/<C++ 부모>.layout을 고쳐 저장 → 0.1초 안에 다시 짜인다
python Plugins/Forge/Tools/forge.py uilive shot --res 1920x1080,2560x1600   # 사진 → Saved/UILive/
python Plugins/Forge/Tools/forge.py uibake WBP_KillBanner           # 다 고쳤으면 에셋에 한 번 굽는다(헤드리스 에디터)
```

- **굽는 규칙과 같다.** 명세 뜯기와 칸 값(`@앵커` · `pos` · `size` · `pad` · `fill` · `margin` …)은 `ForgeLayoutRules` 한 곳에 있고, 위젯 빌더와
  미리보기가 같은 함수를 쓴다 — 본 대로 구워진다.
- **사람이 손본 WBP는 안 덮는다.** `uibake`는 먼저 `forge_guard.py`에 묻는다. `Config/UI/HandEdited.txt`에 적힌 것 · 마지막으로 구운 뒤 에디터에서
  저장된 것(해시가 다름) · 도구가 구운 적 없는 것은 굽지 않는다(확인한 뒤 `--overwrite` 한 번). 적기: `forge.py guard mark WBP_X`.
- **빌드를 막지 않는다.** `forge.py build`가 떠 있는 엔진에 비켜 달라고 하고, 빌드가 끝나면 같은 위젯을 연 채 돌아온다. 에디터에서 그 WBP를
  저장해도 다시 띄운다(떠 있는 게임은 에셋을 다시 못 읽는다). 20분 쉬면 내린다.
- **게임 갈고리.** 이 모듈은 게임을 모른다. 게임 모듈의 개발용 파일에서 `FForgeUILive::Hooks()`를 채운다: `FillPreview`(빈 위젯에 가짜 내용) ·
  `AfterApply`(테마 다시 칠하기) · `ApplyStyle`(`style=`을 런타임에) · `WidgetFolders` · `LayoutDir`. 모듈이 있는 빌드에서만 기댄다:

  ```csharp
  if (Target.bBuildDeveloperTools) { PrivateDependencyModuleNames.Add("ForgeUILive"); PrivateDefinitions.Add("WITH_FORGE_UILIVE=1"); }
  else { PrivateDefinitions.Add("WITH_FORGE_UILIVE=0"); }
  ```
- **내 띄우기 도구에.** 스크립트에서 `UILiveHost`를 물려받아(빌드 차례 · 띄울 플래그 · 이름 줄임 · 내 굽기 스크립트) `forge.run_uilive(host, args)` ·
  `forge.run_uibake(host, args)`를 부른다.
- 아무 게임 · PIE 판의 콘솔에서도 된다: `Forge.UILive open WBP_X` · `reload` · `shot` · `res 2560x1600` · `list` · `close`.

### 명세로 레벨, 판정까지

```
Level Crossroads size(120,80) mirror=point walls(6)
Base team=0 at(-54,-30) radius(4)
Objective B at(0,0) radius(9)
Cover high at(-14,-11) size(1.5,1.5)
```

`LB.Check <이름|all>`은 보고서와 지도를 낸다: 시야선 열지도 · 본진에서 거점까지 걷는 길 · 엄폐 · 드러난 땅 · 대칭과 공정성.
`LB.Build`는 에디터에서나 런타임(`?Level=<이름>`)에 블록아웃을 세운다. 명세 글자만 복제되고, 손님 쪽이 같은 벽을 짓는다.

<img src="Docs/images/anvil_tab1.png" width="820" alt="레벨 탭: 검사 보고서와 지도">

### 글자로 된 수치표

블루프린트 클래스 이름으로 나눈 텍스트 파일이 런타임에 구조체 값을 덮는다. 작업대는 블루프린트 × 칸을 한 표로 보여 주고, 고치면 주석을 지키며 파일에 적는다.
내보낼 때는 `Balance.Bake`가 값을 블루프린트에 굽는다.

<img src="Docs/images/anvil_tab2.png" width="820" alt="수치 탭">

### 엔진 조작: `Forge.Help`

| 묶음 | 명령 |
| --- | --- |
| 에셋 | `Asset.List <폴더> [클래스]` · `Find` · `Create <클래스> <경로>` · `Duplicate` · `Rename`(참조가 따라간다) · `Delete [force]` · `Get/Set <경로> <속성 경로> <값>` · **`SetAll <폴더> <클래스> <속성 경로> <값> [dry]`** · `Save` · `Refs` · `Open` |
| 블루프린트 | `BP.Create <부모> <경로>` · `BP.Defaults` · `BP.Set <bp> Stats.Combat.Damage 30` · `BP.Vars` · `BP.AddVar` · `BP.Graphs` · `BP.Nodes <bp> [그래프\|*] [거르기]` · `BP.Pin <bp> <노드> <핀> <값>` · `BP.AddCall <bp> <그래프> <클래스.함수>` · `BP.AddEvent` · `BP.Link <bp> #3:then #5:execute` · `BP.Unlink` · `BP.DeleteNode` · `BP.Compile` · `BP.Save` · `BP.Open` |
| 액터 · 레벨 | `Actor.List` · `Actor.Spawn <클래스\|bp> x y z [yaw] [이름표]` · `Actor.Delete` · `Actor.Get/Set <이름표> <속성 경로> <값>` · `Actor.Move` · `Actor.Select` · `Level.Open` · `Level.Save` |
| 수치표 | `Balance.Show [bp]` · `Balance.Set <bp> <칸> <값>` · `Balance.Bake` · `Balance.Import` |
| 그 밖 | `Run <파일>` · **`Batch <명령> \| <명령> …`** · **`Lang <en\|ko\|auto\|reload>`** · **`Show <level\|bp\|assets> <이름>`** · `Shot <탭> [이름]` · `ShotWindow [이름]` |

쓰는 명령은 트랜잭션이라 Ctrl+Z가 된다. 노드는 `#번호`(`BP.Nodes`가 보여 준다)나 GUID 앞 8자로 가리킨다.

<img src="Docs/images/anvil_tab3.png" width="820" alt="블루프린트 탭: 클래스 기본값 · 노드 · 핀">

## 사람 없이: 부탁 파일

`Saved/ForgeRequest.txt`를 적고 에디터를 `-unattended -nosplash -nopause`로 띄운다. 다 뜨면 줄을 차례로 돌리고, 결과를 모두
`Saved/Forge/request.log`에 적고 닫는다(`stay` 줄이 있으면 안 닫는다).

```
wait 25                          ; 에셋 레지스트리가 다 훑을 때까지
Forge.BP.Nodes BP_Rifle * Reload
Forge.BP.Pin BP_Rifle #12 NewValue 30
Forge.BP.Compile BP_Rifle
Forge.BP.Save BP_Rifle
Forge.Show bp BP_Rifle
Forge.Shot 3 rifle_after         ; 작업대를 Saved/Forge/ 에 찍는다
```

함께 든 명령줄 도구(파이썬 표준 라이브러리만, 엔진 · 프로젝트를 스스로 찾는다):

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

[`Claude/skills/forge`](Claude/skills/forge/SKILL.md)를 프로젝트의 `.claude/skills/`에 베낀다. 어느 명령이 무엇을 하는지, 에디터를 사람 없이 띄우는 법,
함정(따옴표 · BOM · 빌드를 막는 `Live Coding` · 닫으면 안 되는 에디터)을 에이전트에게 알려 준다.

## 설치

1. 이 폴더를 `<프로젝트>/Plugins/Forge`에 베낀다(`git clone https://github.com/O3O-2022/Anvil.git Plugins/Forge`나 서브모듈도 된다)
2. 프로젝트 파일을 다시 만들고 에디터 타깃을 빌드한다(`python Plugins/Forge/Tools/forge.py build`)
3. **프로젝트 설정 ▸ 플러그인 ▸ Widget Builder**: *Default Prefix*(C++ 클래스 접두어) · *Default Folder*.
   **프로젝트 설정 ▸ 플러그인 ▸ Forge**: 수치표 원본 · 부탁 파일
4. **도구 ▸ Anvil**을 연다

필요한 것: UE 5.5, Win64 에디터, `ProceduralMeshComponent`(플러그인이 켠다).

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

- **Discord**: 질문 · 버그 · 만든 것 자랑 → https://discord.gg/jHMqFSDtq
- **Ko-fi**: Anvil이 시간을 아껴 줬다면 → https://ko-fi.com/zip_yogurt

---

## 라이선스

[MIT](LICENSE) — 상업 · 무료 게임에 넣고, 고치고, 출시해도 된다. 크레딧 한 줄은 반갑지만 필수는 아니다.

<sub><b>CombatBox</b>(UE 5.5 전쟁 샌드박스) 안에서 자라, 어느 프로젝트에서나 쓰게 떼어 냈다. 레벨 그림은 그 게임의 실제 맵이다.</sub>
