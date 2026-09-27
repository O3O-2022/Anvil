<div align="center">

# Forge

**Build an Unreal game from text and commands.**
One editor plugin: widgets from layout specs · levels from text specs with gameplay checks · text balance tables · and engine operations
(assets, Blueprint defaults **and graph nodes**, actors) — all as console commands, a request-file runner for unattended editor
sessions, and a tabbed workbench window.

UE 5.5 · Win64 · C++ · no game-module dependency · [한국어](README.ko.md)

<img src="Docs/images/forge_balance.png" width="720" alt="Forge workbench — balance table tab">

</div>

---

## Why

Editor work is clicks. Clicks can't be reviewed, diffed, repeated on the next branch — or done by an AI agent.
Forge turns the editor into **commands with text sources**:

- **The source is a text file** (`Config/UI/*.layout`, `Config/Levels/*.lvl`, `Config/Balance/*.ini`). Change a line, rebuild; commit and review it.
- **Every operation is one function** reachable three ways — a console command, a button in the workbench, and a line in a request file.
  They can't disagree.
- **Unattended.** Write commands into a request file, start the editor, read the log. CI, scripts and AI agents (Claude Code, etc.) drive the editor
  without a human at the keyboard.
- **Checks, not just placement.** The level builder measures whether a map is *worth fighting on* — sight lines, walking distance, cover, open ground,
  team fairness — and draws it.

## Modules

| Module | Type | What it does | Commands |
| --- | --- | --- | --- |
| **WidgetBuilderEditor** | Editor | Widget Blueprints from C++ parents: finds every `BindWidget`, inserts the matching widget, wires button events, lays it out from a `.layout` spec, checks readability, screenshots it | `WB.*` |
| **LevelBuilder** | Runtime | Text level spec → replicated blockout → gameplay analysis + top-down heat map | `LB.*` · `?Level=` |
| **ForgeData** | Runtime | Text override tables: class-keyed sections × struct member paths, applied at runtime, edited without losing comments or order | — |
| **ForgeEditor** | Editor | Engine operations, the workbench window (Tools ▸ Forge), the request-file runner | `Forge.*` |

### Widgets from specs

```
Canvas
  TitleText @TopCenter pos(0,70) align(0.5,0) style=Title center
  MapList @LeftFill pos(60,180) size(520,0) …
```

`WB.AutoAll <Prefix>` builds a Widget Blueprint for every C++ widget parent with that prefix, inserts all bound widgets, lays them out from
`Config/UI/<Class>.layout` (indentation = tree) and saves. `WB.ShotPie` photographs the real play-in-editor viewport at 1920×1080.

<img src="Docs/images/widget_from_spec.png" width="640" alt="A widget laid out from a text spec">

### Levels from specs — with a verdict

```
Level Crossroads size(120,80) mirror=point walls(6)
Base team=0 at(-54,-30) radius(4)
Objective B at(0,0) radius(9)
Cover high at(-14,-11) size(1.5,1.5)
```

`LB.Check <name|all>` → report + map: sight-line heat, walking routes base → objectives, cover, exposed ground, symmetry and fairness.
`LB.Build` raises the blockout in the editor or at runtime (`?Level=<name>` — only the spec text replicates; clients build the same walls).

<img src="Docs/images/level_check_map.png" width="640" alt="Level check: sight-line heat map and routes">

### Engine operations — `Forge.Help`

| Group | Commands |
| --- | --- |
| Assets | `Asset.List <folder> [class]` · `Find` · `Create <class> <path>` · `Duplicate` · `Rename` (follows references) · `Delete [force]` · `Get/Set <path> <property path> <value>` · `Save` · `Refs` · `Open` |
| Blueprints | `BP.Create <parent> <path>` · `BP.Defaults` · `BP.Set <bp> Stats.Combat.Damage 30` · `BP.Vars` · `BP.AddVar` · `BP.Graphs` · `BP.Nodes <bp> [graph\|*] [filter]` · `BP.Pin <bp> <node> <pin> <value>` · `BP.AddCall <bp> <graph> <Class.Function>` · `BP.AddEvent` · `BP.Link <bp> #3:then #5:execute` · `BP.Unlink` · `BP.DeleteNode` · `BP.Compile` · `BP.Save` · `BP.Open` |
| Actors · levels | `Actor.List` · `Actor.Spawn <class\|bp> x y z [yaw] [label]` · `Actor.Delete` · `Actor.Get/Set <label> <property path> <value>` · `Actor.Move` · `Actor.Select` · `Level.Open` · `Level.Save` |
| Balance tables | `Balance.Show [bp]` · `Balance.Set <bp> <column> <value>` · `Balance.Bake` · `Balance.Import` |
| Misc | `Run <file>` · `Shot <tab> [name]` |

Write commands are transactions (Ctrl+Z works). Nodes are addressed by `#index` (from `BP.Nodes`) or the first 8 characters of their GUID.

<img src="Docs/images/forge_asset.png" width="640" alt="Forge workbench — asset tab">

## Unattended — the request file

Write `Saved/ForgeRequest.txt`, start the editor with `-unattended -nosplash -nopause`. After loading it runs the lines, logs every result to
`Saved/Forge/request.log` and closes.

```
wait 25                          ; let the asset registry finish
Forge.BP.Nodes BP_Rifle * Reload
Forge.BP.Pin BP_Rifle #12 NewValue 30
Forge.BP.Compile BP_Rifle
Forge.BP.Save BP_Rifle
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

1. Copy this folder to `<Project>/Plugins/Forge` (or add it as a git submodule).
2. Regenerate project files and build the editor target (`python Plugins/Forge/Tools/forge.py build`).
3. **Project Settings ▸ Plugins ▸ Widget Builder** — set *Default Prefix* (your C++ class prefix) and *Default Folder*.
   **Project Settings ▸ Plugins ▸ Forge** — balance table source, request file.
4. Open **Tools ▸ Forge**.

Requires: UE 5.5, Win64 editor, `ProceduralMeshComponent` (enabled by the plugin).

## Settings

```ini
[/Script/WidgetBuilderEditor.WidgetBuilderSettings]
DefaultPrefix=XY                 ; C++ widget parents that start with this
DefaultFolder=/Game/UI/Widgets
+IconFolders=/Game/UI/Icons      ; icons matched by widget name (HealthIcon → T_Icon_Health)
PreviewMap=/Game/Maps/Empty      ; WB.ShotPie background (empty = current map)

[/Script/ForgeEditor.ForgeSettings]
BalanceFile=Config/Balance/Weapons.ini
BalanceBaseClass=/Script/MyGame.MyWeaponBase
BalanceStructProperty=Stats
RequestFile=Saved/ForgeRequest.txt
+ConsoleLogCategories=LogMyGame  ; shown in the workbench console tab
```

---

<sub>Private for now. Made while building **CombatBox** (UE 5.5 war sandbox). License to be decided before any public release — until then, all rights reserved.</sub>
