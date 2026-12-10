<div align="center">

[English](../../README.md) · [한국어](../../README.ko.md) · [日本語](README.ja.md) · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md) · [Español](README.es.md) · [Português (Brasil)](README.pt-BR.md) · **Deutsch** · [Français](README.fr.md) · [Русский](README.ru.md)

<img src="../images/intro_banner.de.svg" width="820" alt="Anvil: Plugin für Unreal Engine. Baue Maps und UI mit deinem KI-Agenten">

# Anvil

**Füge dieses Plugin deinem Unreal-Projekt hinzu und erledige Editor-Arbeit im Gespräch mit dem KI-Agenten, den du schon nutzt.**

UI wird als **Widget Blueprint** gespeichert, Maps als **.umap** und Werte als **Blueprint-Standardwerte**. Auch Assets, Blueprint-Nodes und Actors lassen sich anlegen und bearbeiten.

In Anvil selbst steckt keine KI. Du brauchst einen Agenten, der Dateien schreiben und Befehle ausführen kann, zum Beispiel Claude Code.

[![Unreal Engine 5.5](https://img.shields.io/badge/Unreal_Engine-5.5-0E1128?logo=unrealengine&logoColor=white)](../../README.md#install)
[![Version 2.1](https://img.shields.io/badge/version-2.1-E2431E)](../../README.md#new-in-21-2026-12)
[![License: MIT](https://img.shields.io/badge/license-MIT-3DA639)](../../LICENSE)
[![Discord](https://img.shields.io/badge/Discord-5865F2?logo=discord&logoColor=white)](https://discord.gg/fQasmAYw9D)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-FF5E5B?logo=ko-fi&logoColor=white)](https://ko-fi.com/zip_yogurt)

</div>

---

<img src="../images/anim_level.de.svg" width="820" alt="Sag es deinem Agenten: Er baut die Map mit Anvil">

## Wer macht was

| | Aufgabe |
| --- | --- |
| **Du** | Sagst, was du willst: „Bau eine kleine Map für zwei Teams“ |
| **KI-Agent (Claude Code usw.)** | Schreibt Specs und Anvil-Befehle, liest die Ergebnisse und bessert nach |
| **Anvil (das Unreal-Plugin)** | Führt die Befehle im Editor aus, speichert die Assets und liefert Logs, Messwerte und Screenshots zurück |

Es geht auch ohne Agenten, direkt über die Konsole oder das Werkbank-Fenster (Tools ▸ Anvil).

## Was es kann

| Modul | Funktion |
| --- | --- |
| **WidgetBuilderEditor** | Erstellt Widget Blueprints aus C++-Widget-Klassen und `.layout`-Dateien. Danach kannst du sie in UMG weiterbearbeiten |
| **ForgeUILive** | Nach dem Speichern einer `.layout`-Datei aktualisiert das laufende Spiel das Widget in etwa 0,1 s. Nicht in Test-/Shipping-Builds enthalten |
| **LevelBuilder** | Baut Maps aus einer Text-Spec (`.lvl`) und misst Sichtlinien, Laufwege, Deckung und Fairness zwischen den Teams |
| **ForgeData** | Verwaltet die Werte vieler Blueprints in einer Textdatei und schreibt sie am Ende in die Blueprints |
| **ForgeEditor** | Bearbeitet Assets, Blueprint-Graphen und Actors. Enthält auch das Werkbank-Fenster und die Auftragsdatei für unbeaufsichtigte Läufe |

## Schnellstart

```bash
cd <Project>/Plugins
git clone https://github.com/O3O-2022/Anvil.git Forge      # der Ordner muss Forge heißen
cd .. && python Plugins/Forge/Tools/forge.py build         # findet UE 5.5 und deine .uproject
```

Öffne im Editor **Tools ▸ Anvil** oder gib in der Konsole ein:

```
Forge.Help                  ; alle Befehle
Forge.Asset.List /Game      ; welche Assets im Projekt liegen
LB.Build Crossroads         ; baut die Map aus der Spec
LB.Check Crossroads         ; Sichtlinien, Wege, Deckung, Fairness
WB.AutoAll XY               ; ein Widget Blueprint je C++-Widget-Klasse, die mit XY beginnt
```

### Mit Claude Code verwenden

Kopiere [`Claude/skills/forge`](../../Claude/skills/forge/SKILL.md) in den Ordner `.claude/skills/` deines Projekts. Dort liest der Agent nach, wie die Befehle funktionieren (der Skill ist auf Koreanisch geschrieben).

### Voraussetzungen

Unreal Engine 5.5, Windows-Editor (Win64), ein C++-Projekt und Python.

## Mit Anvil gebaut

Bilder aus einem echten Spiel in Entwicklung. Die Texte in den Bildern sind auf Englisch.

<img src="../images/intro_spec.jpg" width="820" alt="Downtown.lvl">

<img src="../images/intro_check.jpg" width="820" alt="LB.Check Crossroads">

<img src="../images/intro_rooms.jpg" width="820" alt="furnish=">

Jede Zeile der Layout-Datei setzt ein Stück des Bildschirms; am Ende wird alles als Widget Blueprint gespeichert.

<img src="../images/anim_ui.svg" width="820" alt="WBP_MapSelect">

## Mehr dazu

- Alle Befehle, Einstellungen und Neuerungen stehen im [englischen README](../../README.md).
- Fragen und Fehler: [Discord](https://discord.gg/fQasmAYw9D)
- Projekt unterstützen: [Ko-fi](https://ko-fi.com/zip_yogurt)
- Übersetzungsfehler gefunden? Eröffne gern ein [Issue](https://github.com/O3O-2022/Anvil/issues).
