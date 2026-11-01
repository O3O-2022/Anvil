<div align="center">

<img src="Docs/images/anvil_banner.png" width="820" alt="Anvil — build an Unreal game from text and commands">

# Anvil

**Build an Unreal game from text and commands.**
One editor plugin: widgets from layout specs · levels from text specs with gameplay checks · text balance tables · engine operations
(assets, Blueprint defaults **and graph nodes**, actors). Everything is a console command, a request-file runner drives the editor unattended,
and a tabbed workbench window puts it all one click away.

UE 5.5 · Win64 · C++ · no game-module dependency · [한국어](README.ko.md)

[![Discord](https://img.shields.io/badge/Discord-join-5865F2?logo=discord&logoColor=white)](https://discord.gg/PTPV93Zd59)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-support-FF5E5B?logo=ko-fi&logoColor=white)](https://ko-fi.com/zip_yogurt)

<img src="Docs/images/anvil_tabs.gif" width="820" alt="Anvil workbench — the six tabs">

</div>

---

## Why

Editor work is clicks. Clicks can't be reviewed, diffed, repeated on the next branch, or done by an AI agent.
Anvil turns the editor into **commands with text sources**:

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
```

## Using it with Claude Code

Copy [`Claude/skills/forge`](Claude/skills/forge/SKILL.md) into your project's `.claude/skills/`. The skill tells the agent which command does
what, how to run the editor unattended, and the traps (quoting, BOMs, `Live Coding` blocking builds, editors it must not close).

## Install

1. Copy this folder to `<Project>/Plugins/Forge` (or add it as a git submodule at that path).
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

- **Discord**: questions, bug reports, show what you built → https://discord.gg/PTPV93Zd59
- **Ko-fi**: if Anvil saves you time → https://ko-fi.com/zip_yogurt

---

<sub>Born inside **CombatBox** (a UE 5.5 sandbox), then cut loose so any project can use it. See [LICENSE](LICENSE).</sub>
