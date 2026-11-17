---
name: forge
description: 언리얼 에디터를 명령으로 부린다(Forge 플러그인) — 블루프린트 기본값 · 노드 · 핀 고치기, 애셋 만들기 · 옮기기, 액터 · 레벨, 위젯을 명세로 짓기, 레벨 명세 검사. 에디터를 사람 없이 띄워 명령을 칠 때 읽는다
---

# Forge로 에디터 부리기

에디터 안의 거의 모든 일을 **콘솔 명령 한 줄**로 한다. 사람이 클릭하던 것을 스크립트 · 에이전트가 할 수 있고, 결과가 로그로 남는다.
명령 목록: 에디터 콘솔 `Forge.Help` · `WB.Help` · `LB.Help` — 추측하지 말고 먼저 찍는다.

## 길 셋 — 고르는 법

| 길 | 언제 | 어떻게 |
| --- | --- | --- |
| **부탁 파일** | 에디터 명령(`Forge.*` · `WB.*` · `LB.*`)을 사람 없이 | `python Plugins/Forge/Tools/forge.py run "<명령>" …` — 에디터를 띄워 치고 `Saved/Forge/request.log`를 보여 주고 닫는다 |
| **헤드리스 파이썬** | 애셋을 대량으로 만들 때(창이 필요 없는 일) | `forge.py py <스크립트> [인자]` — 스크립트 안에서 `unreal.SystemLibrary.execute_console_command(None, "Forge.…")`도 된다 |
| **사용자가 띄운 에디터** | 사용자가 보고 있을 때 | 사용자에게 명령을 알려 준다. **그 에디터를 끄지 않는다** |

## 자주 쓰는 것

```
Forge.BP.Nodes <bp> * <거르기>          노드 목록(#번호 · GUID 앞 8자) — 고치기 전에 먼저
Forge.BP.Pin <bp> #12 <핀> <값>          입력 핀 기본값
Forge.BP.AddCall <bp> <그래프> <클래스.함수>  →  Forge.BP.Link <bp> #3:then #5:execute
Forge.BP.DeleteNode <bp> #7             →  Forge.BP.Compile <bp>  →  Forge.BP.Save <bp>
Forge.BP.Set <bp> Stats.Combat.Damage 30   클래스 기본값(구조체 경로)
Forge.Asset.Create <클래스> <경로> · Duplicate · Rename(참조 따라감) · Delete(쓰는 곳이 있으면 거절)
Forge.Actor.Spawn <클래스|bp> x y z [yaw] [이름표] · Actor.Set <이름표> Mesh.RelativeScale3D 1,1,2
WB.AutoAll <접두어> · WB.RelayoutAll · WB.CheckAll · WB.ShotPie <접두어>
LB.Check <이름|all> · LB.Build <이름>
```

## UI 배치 고치기 — UI Live(늘 이쪽부터)

위젯 배치(`Config/UI/<C++ 부모>.layout`)를 고칠 때는 WBP를 다시 입히고 게임을 새로 띄우지 않는다. 게임 하나를 띄워 두고 저장마다 0.1초에 다시 짜인다:

```bash
python Plugins/Forge/Tools/forge.py uilive WBP_X          # 엔진이 없으면 띄우고(처음 35 ~ 65초) 연다 · --live = 게임이 띄운 것 · --raw = 구운 WBP 그대로
python Plugins/Forge/Tools/forge.py uilive shot --res 1920x1080,2560x1600   # 사진 → Saved/UILive/ (해상도가 정말 바뀐 뒤 찍는다)
python Plugins/Forge/Tools/forge.py uibake WBP_X          # 다 고친 뒤 한 번 굽는다 — 손본 WBP는 거절(`forge.py guard status`)
```

- 미리보기와 굽기는 같은 규칙 함수(`ForgeUILive/Public/ForgeLayoutRules.h`)를 쓴다 — 칸 규칙을 고치면 거기만 고친다
- `uibake`가 거절하면 **덮지 않는다**: 손본 목록(`Config/UI/HandEdited.txt`) · 구운 뒤 에디터에서 저장됨 · 기록 없음. 손본 적 없음을 확인했을 때만 `--overwrite`
- 개발 전용 모듈(`DeveloperTool`) — 게임 모듈은 `Target.bBuildDeveloperTools`일 때만 기대고, 갈고리(`FForgeUILive::Hooks()`)는 `#if WITH_FORGE_UILIVE` 안에
- 감시는 `forge.py build`가 오면 엔진을 내렸다가 빌드 뒤 같은 창으로 돌아온다. 기록 `Saved/Forge/UILive/`(`events.txt` · `engine.log` · `supervisor.log`)

## 레벨 스펙 · 맵 — `forge.py level`

```bash
python Plugins/Forge/Tools/forge.py level plot <스펙>               # 배치도 PNG(엔진 없이) → Saved/LevelBuilder/
python Plugins/Forge/Tools/forge.py level gaps <스펙>               # 거점 사이 300m마다 60m 안 엄폐 — 빈 점이 있으면 fill-cover
python Plugins/Forge/Tools/forge.py level fill-cover|forests|fields <스펙> [--dry]   # 제 `# @…-begin/-end` 칸만 다시 쓴다
python Plugins/Forge/Tools/forge.py level make <스펙> [--force|--backup]           # 스펙 → 맵(있으면 안 덮음)
python Plugins/Forge/Tools/forge.py level rebake <맵> [--check]     # 스펙을 고친 뒤 게임 액터만 다시 굳힌다(맵 통째 --force는 손질을 지운다)
```

- 생성기가 쓰는 소품 이름은 프로젝트 것 — `Config/Levels/LevelTools.json`(rock · bush · tree_broad · tree_pine · solid_props · blocking_props)
- 맵마다 빛 · PlayerStart · 게임 모드 같은 게임 것은 감싸는 스크립트가 `forge_levels.make_level(…, lighting=, after_bake=, game_mode=)`로 건다

**노드를 고친 뒤에는 반드시 `BP.Compile` → `BP.Save`.** 저장 안 하면 에디터를 닫을 때 사라진다. 고친 뒤 `BP.Nodes`로 다시 찍어 확인한다.

## 함정

| 함정 | 사실 |
| --- | --- |
| 부탁 파일 인코딩 | **BOM 없이** 쓴다(PowerShell `Set-Content`는 BOM을 붙여 첫 줄이 명령으로 안 읽힌다) — `forge.py run`이 알아서 한다 |
| `py "스크립트 인자"` | 스크립트와 인자를 따옴표로 한 번 더 싸면 **조용히 아무것도 안 돈다** |
| 에디터가 안 닫힘 | 애셋 검증 창 등으로 `quit` 뒤에도 남을 수 있다 — **내가 띄운 것만**(명령줄로 확인하고) 끈다 |
| 빌드가 막힘 | 에디터가 떠 있으면 Live Coding이 빌드를 막는다. 메시지에 `error`가 없어 grep에 안 걸린다 — `forge.py build`는 따로 건진다 |
| 헤드리스에서 죽는 것 | 편집기 창을 여는 명령(`WB.Create`)은 `-run=pythonscript`에서 죽는다 — 부탁 파일(창 있는 에디터)로 |
| 에디터가 막 뜬 직후 | 애셋 레지스트리가 다 안 훑었으면 이름으로 못 찾는다 — 부탁 파일 첫 줄 `wait 25` |
| `WB.AutoAll` | 이미 있는 위젯 블루프린트도 명세대로 **다시 짠다**(디자이너에서 손본 배치가 사라진다) |
