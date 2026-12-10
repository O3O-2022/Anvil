<div align="center">

[English](../../README.md) · [한국어](../../README.ko.md) · [日本語](README.ja.md) · **简体中文** · [繁體中文](README.zh-TW.md) · [Español](README.es.md) · [Português (Brasil)](README.pt-BR.md) · [Deutsch](README.de.md) · [Français](README.fr.md) · [Русский](README.ru.md)

<img src="../images/intro_banner.zh-CN.svg" width="820" alt="Anvil: 虚幻引擎插件. 和你的 AI 智能体一起制作地图与 UI">

# Anvil

**把它放进虚幻引擎项目，就能一边和你常用的 AI 智能体对话，一边完成编辑器工作。**

UI 保存为**控件蓝图**，地图保存为 **.umap**，数值保存为**蓝图默认值**。还可以创建和修改资产、蓝图节点和 Actor。

Anvil 本身不含 AI。请自备能写文件、能执行命令的智能体，例如 Claude Code。

[![Unreal Engine 5.5](https://img.shields.io/badge/Unreal_Engine-5.5-0E1128?logo=unrealengine&logoColor=white)](../../README.md#install)
[![Version 2.1](https://img.shields.io/badge/version-2.1-E2431E)](../../README.md#new-in-21-2026-12)
[![License: MIT](https://img.shields.io/badge/license-MIT-3DA639)](../../LICENSE)
[![Discord](https://img.shields.io/badge/Discord-5865F2?logo=discord&logoColor=white)](https://discord.gg/fQasmAYw9D)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-FF5E5B?logo=ko-fi&logoColor=white)](https://ko-fi.com/zip_yogurt)

</div>

---

<img src="../images/anim_level.zh-CN.svg" width="820" alt="说出需求，智能体就用 Anvil 做出地图">

## 各自的分工

| | 负责的事 |
| --- | --- |
| **你** | 说出想要什么：“做一张两队对战的小地图” |
| **AI 智能体（Claude Code 等）** | 编写规格文件和 Anvil 命令，读取结果并修正 |
| **Anvil（虚幻引擎插件）** | 在编辑器里执行命令、保存资产，并返回日志、数值和截图 |

不用智能体也可以，直接在控制台或工作台窗口（Tools ▸ Anvil）里操作。

## 能做什么

| 模块 | 内容 |
| --- | --- |
| **WidgetBuilderEditor** | 根据 C++ 控件类和 `.layout` 文件生成控件蓝图，之后可以在 UMG 里继续编辑 |
| **ForgeUILive** | 保存 `.layout` 后，运行中的游戏约 0.1 秒就会更新该控件。不包含在 Test / Shipping 版本中 |
| **LevelBuilder** | 根据文本规格（`.lvl`）搭建地图，并测量视线、步行距离、掩体和双方公平性 |
| **ForgeData** | 用一个文本文件管理众多蓝图的数值，确定后写入蓝图 |
| **ForgeEditor** | 操作资产、蓝图图表和 Actor。工作台窗口和用于无人值守运行的请求文件也在这里 |

## 快速开始

```bash
cd <Project>/Plugins
git clone https://github.com/O3O-2022/Anvil.git Forge      # 文件夹名请用 Forge
cd .. && python Plugins/Forge/Tools/forge.py build         # 自动查找 UE 5.5 和 .uproject
```

打开编辑器，选择 **Tools ▸ Anvil**，或在控制台输入：

```
Forge.Help                  ; 全部命令
Forge.Asset.List /Game      ; 项目里有哪些资产
LB.Build Crossroads         ; 按规格搭建地图
LB.Check Crossroads         ; 检查视线、路线、掩体和公平性
WB.AutoAll XY               ; 为每个以 XY 开头的 C++ 控件类生成控件蓝图
```

### 配合 Claude Code 使用

把 [`Claude/skills/forge`](../../Claude/skills/forge/SKILL.md) 复制到项目的 `.claude/skills/`。智能体会从这里了解命令用法（该技能文件用韩语编写）。

### 运行要求

虚幻引擎 5.5、Windows（Win64）编辑器、C++ 项目、Python。

## 用 Anvil 制作的内容

以下画面来自一款正在开发的真实游戏，图中说明为英文。

<img src="../images/intro_spec.jpg" width="820" alt="Downtown.lvl">

<img src="../images/intro_check.jpg" width="820" alt="LB.Check Crossroads">

<img src="../images/intro_rooms.jpg" width="820" alt="furnish=">

布局文件每写一行，界面上就放好一个部件，最后保存为控件蓝图。

<img src="../images/anim_ui.svg" width="820" alt="WBP_MapSelect">

## 更多内容

- 全部命令、设置和更新记录请看[英文版 README](../../README.md)。
- 提问、反馈问题: [Discord](https://discord.gg/fQasmAYw9D)
- 支持作者: [Ko-fi](https://ko-fi.com/zip_yogurt)
- 如果翻译有不妥之处，欢迎在 [Issue](https://github.com/O3O-2022/Anvil/issues) 中告诉我们。
