<div align="center">

**English** · [한국어](README.ko.md) · [日本語](Docs/i18n/README.ja.md) · [简体中文](Docs/i18n/README.zh-CN.md) · [繁體中文](Docs/i18n/README.zh-TW.md) · [Español](Docs/i18n/README.es.md) · [Português (Brasil)](Docs/i18n/README.pt-BR.md) · [Deutsch](Docs/i18n/README.de.md) · [Français](Docs/i18n/README.fr.md) · [Русский](Docs/i18n/README.ru.md)

<img src="Docs/images/intro_banner.svg" width="820" alt="Anvil, an Unreal Engine plugin. Build maps and UI with your AI agent">

# Anvil

**Add this plugin to your Unreal project and do editor work by talking to the AI agent you already use.**
UI is saved as **Widget Blueprints**, maps as **.umap**, numbers as **Blueprint defaults**. It also creates and edits assets, Blueprint nodes and actors.
There is no AI inside Anvil. Bring an agent that can write files and run commands, such as Claude Code.

UE 5.5 · Win64 · C++ · no game-module dependency

[![Unreal Engine 5.5](https://img.shields.io/badge/Unreal_Engine-5.5-0E1128?logo=unrealengine&logoColor=white)](#install)
[![Version 2.1](https://img.shields.io/badge/version-2.1-E2431E)](#new-in-21-2026-12)
[![License: MIT](https://img.shields.io/badge/license-MIT-3DA639)](LICENSE)
[![Discord](https://img.shields.io/badge/Discord-join-5865F2?logo=discord&logoColor=white)](https://discord.gg/fQasmAYw9D)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-support-FF5E5B?logo=ko-fi&logoColor=white)](https://ko-fi.com/zip_yogurt)

</div>

---

<img src="Docs/images/anim_level.svg" width="820" alt="Animated: you ask for a map, the agent writes a spec, the Anvil check finds a long sight line, one wall line fixes it">

## Who does what

| | Job |
| --- | --- |
| **You** | Say what you want: "make a small map for two teams" |
| **AI agent** (Claude Code, etc.) | Writes the spec files and Anvil commands, reads the results, fixes what is wrong |
| **Anvil** (the Unreal plugin) | Runs the commands inside the editor, saves the assets, returns logs, numbers and screenshots |

You can also use it without an agent, from the console or the workbench window (Tools ▸ Anvil).

<img src="Docs/images/intro_loop.jpg" width="820" alt="A request file with four commands, the log that came back, and the screenshot the editor took">

## Why

An AI agent can't click through the Unreal editor. It can write files, run commands and read what comes back.
Anvil turns editor work into exactly that. You say what you want, the agent does the typing, and the workbench window is there when you want to look or adjust something yourself.

- **The source is a text file** (`Config/UI/*.layout`, `Config/Levels/*.lvl`, `Config/Balance/*.ini`). Change a line, rebuild; commit and review it.
- **Every operation is one function** reachable three ways: a console command, a button in the workbench, and a line in a request file.
  They can't disagree.
- **Unattended.** Write commands into a request file, start the editor, read the log. CI, scripts and AI agents (Claude Code, etc.) drive the editor
  without a human at the keyboard.
- **Checks, not just placement.** The level builder measures whether a map is *worth fighting on* (sight lines, walking distance, cover, open ground,
  team fairness) and draws it.

## Works in any project

Anvil knows nothing about your game. It finds classes by reflection, and everything game-specific is a setting:

| You make | Anvil gives you | You set |
| --- | --- | --- |
| Any game with UMG screens | Widget Blueprints built from your C++ widget parents + text layouts | your class prefix and folder |
| Shooters, arena, MOBA, survival, co-op maps | Blockouts from text, plus sight-line, route, cover and fairness checks | which actor class each spec kind (`Base`, `Objective`, `Cover`, custom ones) spawns |
| RPG items, enemies, vehicles, cards, upgrades | One editable table of every Blueprint × the struct fields you choose, kept in text | the base class, the struct property, the columns |
| Anything | Asset, Blueprint-graph and actor operations from the console, scripts or an AI agent | nothing |

Nothing needs all four. Use the console and the request file alone if that's all you want.

## Quick start

```bash
cd <YourProject>/Plugins
git clone https://github.com/O3O-2022/Anvil.git Forge      # the folder name keeps old scripts working
cd .. && python Plugins/Forge/Tools/forge.py build         # finds UE 5.5 and your .uproject by itself
```

Open the editor, then **Tools ▸ Anvil** — or type in the console:

```
Forge.Help                               ; every command, grouped
Forge.Asset.List /Game                   ; what is in the project
LB.Build Crossroads                      ; raise Config/Levels/Crossroads.lvl as a blockout
LB.Check Crossroads                      ; sight lines, routes, cover, fairness → Saved/LevelBuilder/
WB.AutoAll XY                            ; a Widget Blueprint for every C++ widget parent named XY*
```

Without the editor at all: `python Plugins/Forge/Tools/forge.py level plot Crossroads` draws a spec from above.

<img src="Docs/images/anvil_spec_to_plan.png" width="820" alt="A level spec on the left, the plan view it produces on the right">

## New in 2.1 (2026-12)

Three more weeks of a shipping game's map work, folded back in. Every piece is opt-in per spec line, and none of it knows your game —
furniture, lamps and street props are names you map to your own meshes in **Project Settings ▸ Level Builder**.

| Area | What | Spec |
| --- | --- | --- |
| Streets | Paved roads grow **sidewalks, curbs, crossings, traffic lights, street lamps, signs, parked cars and bus stops** | `Level … streets=on` · per road `Platform … mat=Asphalt class=main\|local\|alley\|none sidewalk=1.5 parking=0.2 lights=off` |
| Interiors | Rooms filled by building use — warehouse, barracks, house, office, school, clinic, shop, church, factory, garage … — doors kept clear | `Building … floors(2) furnish=barracks` |
| Real-world shells | Gable, hip and parapet roofs, eaves, chimneys, balconies, storefronts, canopies, pilotis; quonset huts, villas, apartment blocks | `Building … type=quonset` · `Trim … pitch(20)` |
| Interior lights | One shadowless ceiling light per room, so hundreds of rooms stay cheap; `lb.InteriorLights 0` turns them off | Project Settings ▸ *Light Lumens* |
| Painted terrain | Heights and paint layers from an in-game editor ride next to the spec as two PNGs instead of megabytes of text | `Terrain … overlay=<name> paintmats=Grass,Dirt` |
| Water · poles | Map-wide water at an absolute height; thin poles that don't punch holes in the navmesh | `absz` · prop *Affect Navigation* |
| Workbench | Search boxes for specs and Blueprints, color-coded check reports (warnings orange, errors red), fixed-width balance columns with sideways scroll so names stop truncating, aligned asset columns, a red Delete set apart, version and Help in the title bar | Tools ▸ Anvil |
| Widget Builder | The 5,000-line editor file split by topic (core · theme · frame · check · layout · auto · shot · skin) — same commands, faster rebuilds | — |

<img src="Docs/images/anvil_level_gallery.png" width="820" alt="Plan views of four level specs: streets, a village, an 8 km forest map, a small arena">

## Made with Anvil

All of this comes from a real game built on this plugin: maps from text specs, rooms filled by `furnish=`, screens from `.layout` specs.

<img src="Docs/images/intro_spec.jpg" width="820" alt="Part of the Downtown level spec next to the map it builds in the game">

<img src="Docs/images/intro_check.jpg" width="820" alt="LB.Check on Crossroads: exposure map and the measured numbers">

<img src="Docs/images/intro_rooms.jpg" width="820" alt="Six rooms furnished with furnish=apartment, office, clinic, shop, warehouse, barracks">

<img src="Docs/images/anim_ui.svg" width="820" alt="Animated: each layout line places a piece of the screen, then it is saved as the WBP_MapSelect Widget Blueprint">

<img src="Docs/images/intro_maps.jpg" width="820" alt="Two maps from the air: factory and farmland">

## New: tools moved in from a shipping game (2026-11)

These grew inside the game this plugin was built for and are now game-agnostic parts of Forge.

| Area | What | How |
| --- | --- | --- |
| UI | **UI Live** — save a `.layout`, the running game rebuilds that widget in ~0.1 s (no WBP rebuild, no restart) | `forge.py uilive WBP_X` · `Forge.UILive` — [UI Live](#ui-live-edit-a-spec-see-it-at-once) |
| UI | **One rule set** for spec lines and slot values, shared by the bake and the live preview (baked = preview, max 1 px noise) | `ForgeUILive/Public/ForgeLayoutRules.h` |
| UI | **Bake once, guarded** — refuses WBPs that were hand-edited in the designer | `forge.py uibake` · `forge.py guard` · `forge_guard.py` |
| UI | Screenshot contact sheet (rows × resolutions) | `forge.contact_sheet()` |
| Levels | **Plan view** of a spec without the editor (mirrors unfolded, forests · roads · cover · objectives) | `forge.py level plot <spec>` |
| Levels | **Cover gaps** — every *step* m along the lines between objectives, is there cover within *reach* m? | `forge.py level gaps <spec> --reach=60 --step=300` |
| Levels | **Fill the empty field**: cover clusters on the gaps · forests of uneven spacing · hedgerow/stone-wall field networks with dirt tracks | `level fill-cover` · `level forests` · `level fields` (each rewrites only its own `# @…-begin/-end` block; deterministic) |
| Levels | Dirt-road parts → ground paint (`Patch … road=dirt`, still a road for navigation) | `forge.py level roads <spec…>` |
| Levels | **Bake a spec into a real map** (movable daylight, one Level Builder instance, gameplay actors saved in the map); never overwrites without `--force`/`--backup` | `forge.py level make <spec>` |
| Levels | **Re-bake gameplay actors** from the current spec, skipping maps where actors look hand-moved; move / remove one kind of baked actor | `level rebake` · `level move` · `level remove` |
| Hooks | Game-only parts stay in the game: preview data, theme, `style=` at runtime (`FForgeUILive::Hooks()`); prop names the generators write (`Config/Levels/LevelTools.json`); lighting presets, PlayerStart, game mode (`forge_levels.make_level(…, lighting=, after_bake=, game_mode=)`) | — |

## What's new in 2.0

| | |
| --- | --- |
| **Console autocomplete** | Type two letters, press **Tab** to cycle every matching command (`Forge.*`, `WB.*`, `LB.*` first, then the engine's). |
| **Command history** | **↑ / ↓** recall earlier commands, and the history survives editor restarts. **Esc** clears the line. |
| **Line filter** | A search box filters the console output as you type. |
| **English · 한국어** | Follows the editor language; switch with `Forge.Lang en\|ko\|auto`. The table is `Resources/Lang/en.tsv`, editable without a rebuild. |
| **Remembers your tab** | The workbench reopens on the tab you used last. |
| **`Forge.Show`** | `Forge.Show level Crossroads` · `bp BP_Rifle` · `assets /Game/UI` opens the workbench right on what you found in the console. |
| **`Forge.Asset.SetAll`** | One property, one value, every asset of a class in a folder. Add `dry` to preview the change first. Saves once at the end, as a single undo step. |
| **`Forge.Batch`** | Several commands on one line: `Forge.Batch A \| B \| wait 2 \| C`. Handy from the console or the editor's `-ExecCmds`. |

<img src="Docs/images/anvil_console.gif" width="820" alt="Console: Tab autocomplete, then a dry-run bulk property edit">

## Modules

| Module | Type | What it does | Commands |
| --- | --- | --- | --- |
| **WidgetBuilderEditor** | Editor | Widget Blueprints from C++ parents: finds every `BindWidget`, inserts the matching widget, wires button events, lays it out from a `.layout` spec, checks readability, screenshots it | `WB.*` |
| **LevelBuilder** | Runtime | Text level spec → replicated blockout → gameplay analysis + top-down heat map | `LB.*` · `?Level=` |
| **ForgeData** | Runtime | Text override tables: class-keyed sections × struct member paths, applied at runtime, edited without losing comments or order | — |
| **ForgeEditor** | Editor | Engine operations, the workbench window (Tools ▸ Anvil), the request-file runner | `Forge.*` |
| **ForgeUILive** | DeveloperTool | Live layout preview: save a `.layout`, the running game rebuilds that widget in ~0.1 s. Also holds the spec-line rules the Widget Builder bakes with (`ForgeLayoutRules.h`). **Not in Test/Shipping builds** | `Forge.UILive` · `-ForgeUILive=` |

> The plugin was called **Forge** while it was private. The module names and the `Forge.*` commands keep that name, so existing projects,
> scripts and request files keep working.

### Widgets from specs

```
Canvas
  TitleText @TopCenter pos(0,70) align(0.5,0) style=Title center
  MapList @LeftFill pos(60,180) size(520,0) …
```

`WB.AutoAll <Prefix>` builds a Widget Blueprint for every C++ widget parent with that prefix, inserts all bound widgets, lays them out from
`Config/UI/<Class>.layout` (indentation = tree) and saves. `WB.ShotPie` photographs the real play-in-editor viewport at 1920×1080.

<img src="Docs/images/widget_from_spec.png" width="640" alt="A widget laid out from a text spec">

### UI Live: edit a spec, see it at once

Rebuilding a Widget Blueprint and restarting the game for every spacing tweak costs minutes. UI Live keeps one game running and rebuilds the
widget **in place** whenever its spec is saved — the WBP asset is not touched until you bake once at the end.

```bash
python Plugins/Forge/Tools/forge.py uilive WBP_KillBanner           # start a game (empty map), open the widget
#   … edit and save Config/UI/<C++ parent>.layout → the widget is rebuilt in ~0.1 s
python Plugins/Forge/Tools/forge.py uilive shot --res 1920x1080,2560x1600   # pictures → Saved/UILive/
python Plugins/Forge/Tools/forge.py uibake WBP_KillBanner           # bake the spec into the asset once (headless editor)
```

- **Same rules as the bake.** Spec parsing and slot values (`@anchors` · `pos` · `size` · `pad` · `fill` · `margin` …) live in one place,
  `ForgeLayoutRules`, used by both the Widget Builder and the live preview — what you see is what gets baked.
- **Hand-edited WBPs are safe.** `uibake` asks `forge_guard.py` first and refuses a WBP that is listed in `Config/UI/HandEdited.txt`, was saved
  in the editor after its last bake (hash differs), or was never baked by the tool (`--overwrite` once after checking). `forge.py guard mark WBP_X`.
- **Builds are not blocked.** `forge.py build` asks the live engine to step aside and it comes back with the same widgets after the build.
  It also restarts when you save the WBP in the editor (a running game cannot reload an asset), and stops after 20 idle minutes.
- **Game hooks.** The module knows nothing about your game. Fill `FForgeUILive::Hooks()` from a non-shipping file of your game module:
  `FillPreview` (fake data for an empty widget), `AfterApply` (re-apply your theme), `ApplyStyle` (`style=` at runtime), `WidgetFolders`, `LayoutDir`.
  Depend on the module only where it exists:

  ```csharp
  if (Target.bBuildDeveloperTools) { PrivateDependencyModuleNames.Add("ForgeUILive"); PrivateDefinitions.Add("WITH_FORGE_UILIVE=1"); }
  else { PrivateDefinitions.Add("WITH_FORGE_UILIVE=0"); }
  ```
- **Your own launcher.** Subclass `UILiveHost` in your script (build slots, launch flags, name shortcuts, your own bake script) and call
  `forge.run_uilive(host, args)` / `forge.run_uibake(host, args)`.
- The console works in any game or PIE session too: `Forge.UILive open WBP_X` · `reload` · `shot` · `res 2560x1600` · `list` · `close`.

### Levels from specs, with a verdict

```
Level Crossroads size(120,80) mirror=point walls(6)
Base team=0 at(-54,-30) radius(4)
Objective B at(0,0) radius(9)
Cover high at(-14,-11) size(1.5,1.5)
```

`LB.Check <name|all>` writes a report and a map: sight-line heat, walking routes from base to objectives, cover, exposed ground, symmetry and fairness.
`LB.Build` raises the blockout in the editor or at runtime (`?Level=<name>`). Only the spec text replicates, and clients build the same walls.

<img src="Docs/images/anvil_tab1.png" width="820" alt="Level tab: check report and map">

### Balance tables in text

A text file keyed by Blueprint class overrides struct members at runtime. The workbench shows every Blueprint × column, edits write back to the
text file without losing comments, and `Balance.Bake` stamps the values into the Blueprints when you ship.

<img src="Docs/images/anvil_tab2.png" width="820" alt="Balance tab">

### Engine operations: `Forge.Help`

| Group | Commands |
| --- | --- |
| Assets | `Asset.List <folder> [class]` · `Find` · `Create <class> <path>` · `Duplicate` · `Rename` (follows references) · `Delete [force]` · `Get/Set <path> <property path> <value>` · **`SetAll <folder> <class> <property path> <value> [dry]`** · `Save` · `Refs` · `Open` |
| Blueprints | `BP.Create <parent> <path>` · `BP.Defaults` · `BP.Set <bp> Stats.Combat.Damage 30` · `BP.Vars` · `BP.AddVar` · `BP.Graphs` · `BP.Nodes <bp> [graph\|*] [filter]` · `BP.Pin <bp> <node> <pin> <value>` · `BP.AddCall <bp> <graph> <Class.Function>` · `BP.AddEvent` · `BP.Link <bp> #3:then #5:execute` · `BP.Unlink` · `BP.DeleteNode` · `BP.Compile` · `BP.Save` · `BP.Open` |
| Actors · levels | `Actor.List` · `Actor.Spawn <class\|bp> x y z [yaw] [label]` · `Actor.Delete` · `Actor.Get/Set <label> <property path> <value>` · `Actor.Move` · `Actor.Select` · `Level.Open` · `Level.Save` |
| Balance tables | `Balance.Show [bp]` · `Balance.Set <bp> <column> <value>` · `Balance.Bake` · `Balance.Import` |
| Misc | `Run <file>` · **`Batch <cmd> \| <cmd> …`** · **`Lang <en\|ko\|auto\|reload>`** · **`Show <level\|bp\|assets> <name>`** · `Shot <tab> [name]` · `ShotWindow [name]` |

Write commands are transactions (Ctrl+Z works). Nodes are addressed by `#index` (from `BP.Nodes`) or the first 8 characters of their GUID.

<img src="Docs/images/anvil_tab3.png" width="820" alt="Blueprint tab: class defaults, nodes, pins">

## Unattended: the request file

Write `Saved/ForgeRequest.txt` and start the editor with `-unattended -nosplash -nopause`. Once it has loaded, the editor runs the lines, logs every
result to `Saved/Forge/request.log` and closes (add a `stay` line to keep it open).

```
wait 25                          ; let the asset registry finish
Forge.BP.Nodes BP_Rifle * Reload
Forge.BP.Pin BP_Rifle #12 NewValue 30
Forge.BP.Compile BP_Rifle
Forge.BP.Save BP_Rifle
Forge.Show bp BP_Rifle
Forge.Shot 3 rifle_after         ; photograph the workbench into Saved/Forge/
```

Or with the bundled CLI (standard-library Python, finds the engine and project by itself):

```bash
python Plugins/Forge/Tools/forge.py env
python Plugins/Forge/Tools/forge.py build
python Plugins/Forge/Tools/forge.py run "Forge.Asset.List /Game/UI" "WB.AutoAll XY"
python Plugins/Forge/Tools/forge.py py Content/Python/make_things.py arg1
python Plugins/Forge/Tools/forge.py uilive WBP_X     # live layout preview (see UI Live)
python Plugins/Forge/Tools/forge.py uibake WBP_X     # bake specs into WBPs, hand-edited ones refused
python Plugins/Forge/Tools/forge.py guard status     # the hand-edited guard
```

## Using it with Claude Code

Copy [`Claude/skills/forge`](Claude/skills/forge/SKILL.md) into your project's `.claude/skills/`. The skill tells the agent which command does
what, how to run the editor unattended, and the traps (quoting, BOMs, `Live Coding` blocking builds, editors it must not close).

## Install

1. Copy this folder to `<Project>/Plugins/Forge` (or `git clone https://github.com/O3O-2022/Anvil.git Plugins/Forge`, or a submodule at that path).
2. Regenerate project files and build the editor target (`python Plugins/Forge/Tools/forge.py build`).
3. **Project Settings ▸ Plugins ▸ Widget Builder**: set *Default Prefix* (your C++ class prefix) and *Default Folder*.
   **Project Settings ▸ Plugins ▸ Forge**: balance table source, request file.
4. Open **Tools ▸ Anvil**.

Requires UE 5.5, the Win64 editor, and `ProceduralMeshComponent` (the plugin enables it).

## Settings

```ini
[/Script/WidgetBuilderEditor.WidgetBuilderSettings]
DefaultPrefix=XY                 ; C++ widget parents that start with this
DefaultFolder=/Game/UI/Widgets
+IconFolders=/Game/UI/Icons      ; icons matched by widget name (HealthIcon → T_Icon_Health)
PreviewMap=/Game/Maps/Empty      ; WB.ShotPie background (empty = current map)

[/Script/ForgeEditor.ForgeSettings]
BalanceFile=Config/Balance/Overrides.ini
BalanceBaseClass=/Script/MyGame.MyWeaponBase
BalanceStructProperty=Stats
RequestFile=Saved/ForgeRequest.txt
+ConsoleLogCategories=LogMyGame  ; shown in the workbench console tab
```

## Community

- **Discord**: questions, bug reports, show what you built → https://discord.gg/fQasmAYw9D
- **Ko-fi**: if Anvil saves you time → https://ko-fi.com/zip_yogurt

---

## License

[MIT](LICENSE) — use it in commercial and free games, change it, ship it. A credit line is welcome, not required.

<sub>Born inside **CombatBox** (a UE 5.5 war sandbox), then cut loose so any project can use it. The level pictures are real maps from that game.</sub>
