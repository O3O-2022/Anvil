<div align="center">

[English](../../README.md) · [한국어](../../README.ko.md) · [日本語](README.ja.md) · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md) · **Español** · [Português (Brasil)](README.pt-BR.md) · [Deutsch](README.de.md) · [Français](README.fr.md) · [Русский](README.ru.md)

<img src="../images/intro_banner.es.svg" width="820" alt="Anvil: Plugin para Unreal Engine. Crea mapas y UI con tu agente de IA">

# Anvil

**Añade este plugin a tu proyecto de Unreal y trabaja en el editor conversando con el agente de IA que ya usas.**

La UI se guarda como **Widget Blueprints**, los mapas como **.umap** y los valores como **valores por defecto de Blueprint**. También crea y edita assets, nodos de Blueprint y actores.

Anvil no incluye ninguna IA. Necesitas un agente que pueda escribir archivos y ejecutar comandos, como Claude Code.

[![Unreal Engine 5.5](https://img.shields.io/badge/Unreal_Engine-5.5-0E1128?logo=unrealengine&logoColor=white)](../../README.md#install)
[![Version 2.1](https://img.shields.io/badge/version-2.1-E2431E)](../../README.md#new-in-21-2026-12)
[![License: MIT](https://img.shields.io/badge/license-MIT-3DA639)](../../LICENSE)
[![Discord](https://img.shields.io/badge/Discord-5865F2?logo=discord&logoColor=white)](https://discord.gg/fQasmAYw9D)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-FF5E5B?logo=ko-fi&logoColor=white)](https://ko-fi.com/zip_yogurt)

</div>

---

<img src="../images/anim_level.es.svg" width="820" alt="Pídelo y tu agente crea el mapa con Anvil">

## Quién hace qué

| | Tarea |
| --- | --- |
| **Tú** | Dices lo que quieres: «haz un mapa pequeño para dos equipos» |
| **Agente de IA (Claude Code, etc.)** | Escribe las specs y los comandos de Anvil, lee los resultados y corrige |
| **Anvil (el plugin de Unreal)** | Ejecuta los comandos dentro del editor, guarda los assets y devuelve registros, cifras y capturas |

También puedes usarlo sin agente, desde la consola o la ventana de trabajo (Tools ▸ Anvil).

## Qué puede hacer

| Módulo | Función |
| --- | --- |
| **WidgetBuilderEditor** | Crea Widget Blueprints a partir de clases de widget en C++ y archivos `.layout`. Después puedes seguir editándolos en UMG |
| **ForgeUILive** | Al guardar un `.layout`, el juego en ejecución actualiza ese widget en unos 0,1 s. No se incluye en builds Test / Shipping |
| **LevelBuilder** | Construye mapas a partir de una spec de texto (`.lvl`) y mide líneas de visión, distancias a pie, coberturas y equilibrio entre equipos |
| **ForgeData** | Reúne los valores de muchos Blueprints en un solo archivo de texto y al final los escribe en los Blueprints |
| **ForgeEditor** | Maneja assets, grafos de Blueprint y actores. Incluye la ventana de trabajo y el archivo de peticiones para ejecutar el editor sin supervisión |

## Inicio rápido

```bash
cd <Project>/Plugins
git clone https://github.com/O3O-2022/Anvil.git Forge      # la carpeta debe llamarse Forge
cd .. && python Plugins/Forge/Tools/forge.py build         # encuentra UE 5.5 y tu .uproject
```

Abre el editor y ve a **Tools ▸ Anvil**, o escribe en la consola:

```
Forge.Help                  ; todos los comandos
Forge.Asset.List /Game      ; qué assets hay en el proyecto
LB.Build Crossroads         ; construye el mapa de la spec
LB.Check Crossroads         ; visión, rutas, coberturas y equilibrio
WB.AutoAll XY               ; un Widget Blueprint por cada clase de widget C++ que empiece por XY
```

### Uso con Claude Code

Copia [`Claude/skills/forge`](../../Claude/skills/forge/SKILL.md) en la carpeta `.claude/skills/` de tu proyecto. Ahí el agente aprende a usar los comandos (la skill está escrita en coreano).

### Requisitos

Unreal Engine 5.5, editor para Windows (Win64), un proyecto C++ y Python.

## Hecho con Anvil

Imágenes de un juego real en desarrollo. Los textos de las imágenes están en inglés.

<img src="../images/intro_spec.jpg" width="820" alt="Downtown.lvl">

<img src="../images/intro_check.jpg" width="820" alt="LB.Check Crossroads">

<img src="../images/intro_rooms.jpg" width="820" alt="furnish=">

Cada línea del archivo de layout coloca una pieza de la pantalla; al final se guarda como Widget Blueprint.

<img src="../images/anim_ui.svg" width="820" alt="WBP_MapSelect">

## Más información

- Todos los comandos, ajustes y novedades están en el [README en inglés](../../README.md).
- Preguntas y errores: [Discord](https://discord.gg/fQasmAYw9D)
- Apoya el proyecto: [Ko-fi](https://ko-fi.com/zip_yogurt)
- ¿Ves un error de traducción? Abre un [issue](https://github.com/O3O-2022/Anvil/issues).
