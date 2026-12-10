<div align="center">

[English](../../README.md) · [한국어](../../README.ko.md) · [日本語](README.ja.md) · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md) · [Español](README.es.md) · [Português (Brasil)](README.pt-BR.md) · [Deutsch](README.de.md) · [Français](README.fr.md) · **Русский**

<img src="../images/intro_banner.ru.svg" width="820" alt="Anvil: Плагин для Unreal Engine. Создавайте карты и UI вместе с ИИ-агентом">

# Anvil

**Добавьте плагин в проект Unreal и работайте в редакторе, общаясь с ИИ-агентом, которым вы уже пользуетесь.**

UI сохраняется как **Widget Blueprint**, карты — как **.umap**, числа — как **значения по умолчанию в Blueprint**. Плагин также создаёт и правит ассеты, узлы Blueprint и акторов.

Внутри Anvil нет ИИ. Нужен агент, который умеет писать файлы и выполнять команды, например Claude Code.

[![Unreal Engine 5.5](https://img.shields.io/badge/Unreal_Engine-5.5-0E1128?logo=unrealengine&logoColor=white)](../../README.md#install)
[![Version 2.1](https://img.shields.io/badge/version-2.1-E2431E)](../../README.md#new-in-21-2026-12)
[![License: MIT](https://img.shields.io/badge/license-MIT-3DA639)](../../LICENSE)
[![Discord](https://img.shields.io/badge/Discord-5865F2?logo=discord&logoColor=white)](https://discord.gg/fQasmAYw9D)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-FF5E5B?logo=ko-fi&logoColor=white)](https://ko-fi.com/zip_yogurt)

</div>

---

<img src="../images/anim_level.ru.svg" width="820" alt="Попросите, и агент построит карту через Anvil">

## Кто что делает

| | Задача |
| --- | --- |
| **Вы** | Говорите, что нужно: «сделай небольшую карту для двух команд» |
| **ИИ-агент (Claude Code и др.)** | Пишет спецификации и команды Anvil, читает результат и исправляет |
| **Anvil (плагин Unreal)** | Выполняет команды в редакторе, сохраняет ассеты и возвращает логи, цифры и скриншоты |

Можно работать и без агента: через консоль или окно Anvil (Tools ▸ Anvil).

## Что он умеет

| Модуль | Назначение |
| --- | --- |
| **WidgetBuilderEditor** | Создаёт Widget Blueprint из классов виджетов C++ и файлов `.layout`. Дальше их можно править в UMG |
| **ForgeUILive** | После сохранения `.layout` запущенная игра обновляет виджет примерно за 0,1 с. Не входит в сборки Test / Shipping |
| **LevelBuilder** | Строит карты по текстовой спецификации (`.lvl`) и измеряет линии обзора, пешие расстояния, укрытия и равенство команд |
| **ForgeData** | Хранит числа множества Blueprint в одном текстовом файле, а в конце записывает их в сами Blueprint |
| **ForgeEditor** | Работает с ассетами, графами Blueprint и акторами. Здесь же окно Anvil и файл запросов для запуска редактора без участия человека |

## Быстрый старт

```bash
cd <Project>/Plugins
git clone https://github.com/O3O-2022/Anvil.git Forge      # папка должна называться Forge
cd .. && python Plugins/Forge/Tools/forge.py build         # сам находит UE 5.5 и .uproject
```

Откройте в редакторе **Tools ▸ Anvil** или введите в консоли:

```
Forge.Help                  ; все команды
Forge.Asset.List /Game      ; какие ассеты есть в проекте
LB.Build Crossroads         ; строит карту по спецификации
LB.Check Crossroads         ; обзор, маршруты, укрытия, равенство команд
WB.AutoAll XY               ; Widget Blueprint для каждого класса виджета C++ с именем на XY
```

### Работа с Claude Code

Скопируйте [`Claude/skills/forge`](../../Claude/skills/forge/SKILL.md) в папку `.claude/skills/` вашего проекта. Оттуда агент узнаёт, как пользоваться командами (файл написан на корейском).

### Требования

Unreal Engine 5.5, редактор для Windows (Win64), проект на C++ и Python.

## Сделано с Anvil

Кадры из настоящей игры, которая сейчас в разработке. Подписи на картинках на английском.

<img src="../images/intro_spec.jpg" width="820" alt="Downtown.lvl">

<img src="../images/intro_check.jpg" width="820" alt="LB.Check Crossroads">

<img src="../images/intro_rooms.jpg" width="820" alt="furnish=">

Каждая строка файла разметки ставит на экран одну часть, а в конце всё сохраняется как Widget Blueprint.

<img src="../images/anim_ui.svg" width="820" alt="WBP_MapSelect">

## Подробнее

- Все команды, настройки и список изменений — в [английском README](../../README.md).
- Вопросы и ошибки: [Discord](https://discord.gg/fQasmAYw9D)
- Поддержать проект: [Ko-fi](https://ko-fi.com/zip_yogurt)
- Нашли ошибку в переводе? Создайте [issue](https://github.com/O3O-2022/Anvil/issues).
