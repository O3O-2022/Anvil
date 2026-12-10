<div align="center">

[English](../../README.md) · [한국어](../../README.ko.md) · [日本語](README.ja.md) · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md) · [Español](README.es.md) · [Português (Brasil)](README.pt-BR.md) · [Deutsch](README.de.md) · **Français** · [Русский](README.ru.md)

<img src="../images/intro_banner.fr.svg" width="820" alt="Anvil: Plugin pour Unreal Engine. Créez maps et UI avec votre agent IA">

# Anvil

**Ajoutez ce plugin à votre projet Unreal et travaillez dans l'éditeur en discutant avec l'agent IA que vous utilisez déjà.**

L'UI est enregistrée en **Widget Blueprints**, les maps en **.umap** et les valeurs en **valeurs par défaut de Blueprint**. Il crée et modifie aussi des assets, des nœuds de Blueprint et des acteurs.

Anvil ne contient aucune IA. Il vous faut un agent capable d'écrire des fichiers et d'exécuter des commandes, comme Claude Code.

[![Unreal Engine 5.5](https://img.shields.io/badge/Unreal_Engine-5.5-0E1128?logo=unrealengine&logoColor=white)](../../README.md#install)
[![Version 2.1](https://img.shields.io/badge/version-2.1-E2431E)](../../README.md#new-in-21-2026-12)
[![License: MIT](https://img.shields.io/badge/license-MIT-3DA639)](../../LICENSE)
[![Discord](https://img.shields.io/badge/Discord-5865F2?logo=discord&logoColor=white)](https://discord.gg/fQasmAYw9D)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-FF5E5B?logo=ko-fi&logoColor=white)](https://ko-fi.com/zip_yogurt)

</div>

---

<img src="../images/anim_level.fr.svg" width="820" alt="Demandez, et votre agent crée la map avec Anvil">

## Qui fait quoi

| | Rôle |
| --- | --- |
| **Vous** | Dites ce que vous voulez : « fais une petite map pour deux équipes » |
| **Agent IA (Claude Code, etc.)** | Écrit les specs et les commandes Anvil, lit les résultats et corrige |
| **Anvil (le plugin Unreal)** | Exécute les commandes dans l'éditeur, enregistre les assets et renvoie journaux, mesures et captures d'écran |

Il s'utilise aussi sans agent, depuis la console ou la fenêtre de travail (Tools ▸ Anvil).

## Ce qu'il sait faire

| Module | Fonction |
| --- | --- |
| **WidgetBuilderEditor** | Crée des Widget Blueprints à partir de classes de widgets C++ et de fichiers `.layout`. Vous pouvez ensuite continuer dans UMG |
| **ForgeUILive** | Dès qu'un `.layout` est enregistré, le jeu en cours met à jour le widget en 0,1 s environ. Absent des builds Test / Shipping |
| **LevelBuilder** | Construit des maps à partir d'une spec texte (`.lvl`) et mesure lignes de vue, distances à pied, couvertures et équité entre équipes |
| **ForgeData** | Regroupe les valeurs de nombreux Blueprints dans un seul fichier texte, puis les écrit dans les Blueprints |
| **ForgeEditor** | Manipule assets, graphes de Blueprint et acteurs. Comprend aussi la fenêtre de travail et le fichier de requêtes pour lancer l'éditeur sans surveillance |

## Démarrage rapide

```bash
cd <Project>/Plugins
git clone https://github.com/O3O-2022/Anvil.git Forge      # le dossier doit s'appeler Forge
cd .. && python Plugins/Forge/Tools/forge.py build         # trouve UE 5.5 et votre .uproject
```

Ouvrez l'éditeur puis **Tools ▸ Anvil**, ou tapez dans la console :

```
Forge.Help                  ; toutes les commandes
Forge.Asset.List /Game      ; les assets présents dans le projet
LB.Build Crossroads         ; construit la map de la spec
LB.Check Crossroads         ; vues, trajets, couvertures, équité
WB.AutoAll XY               ; un Widget Blueprint par classe de widget C++ commençant par XY
```

### Avec Claude Code

Copiez [`Claude/skills/forge`](../../Claude/skills/forge/SKILL.md) dans le dossier `.claude/skills/` de votre projet. L'agent y apprend à utiliser les commandes (le skill est rédigé en coréen).

### Prérequis

Unreal Engine 5.5, éditeur Windows (Win64), un projet C++ et Python.

## Réalisé avec Anvil

Images d'un vrai jeu en développement. Les textes des images sont en anglais.

<img src="../images/intro_spec.jpg" width="820" alt="Downtown.lvl">

<img src="../images/intro_check.jpg" width="820" alt="LB.Check Crossroads">

<img src="../images/intro_rooms.jpg" width="820" alt="furnish=">

Chaque ligne du fichier de layout place un élément de l'écran ; le tout est enregistré en Widget Blueprint.

<img src="../images/anim_ui.svg" width="820" alt="WBP_MapSelect">

## En savoir plus

- Toutes les commandes, les réglages et les nouveautés sont dans le [README anglais](../../README.md).
- Questions et bugs: [Discord](https://discord.gg/fQasmAYw9D)
- Soutenir le projet: [Ko-fi](https://ko-fi.com/zip_yogurt)
- Une erreur de traduction ? Ouvrez une [issue](https://github.com/O3O-2022/Anvil/issues).
