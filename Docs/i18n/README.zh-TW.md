<div align="center">

[English](../../README.md) · [한국어](../../README.ko.md) · [日本語](README.ja.md) · [简体中文](README.zh-CN.md) · **繁體中文** · [Español](README.es.md) · [Português (Brasil)](README.pt-BR.md) · [Deutsch](README.de.md) · [Français](README.fr.md) · [Русский](README.ru.md)

<img src="../images/intro_banner.zh-TW.svg" width="820" alt="Anvil: Unreal Engine 外掛程式. 和你的 AI 代理一起製作地圖與 UI">

# Anvil

**把它放進 Unreal 專案，就能一邊和你慣用的 AI 代理對話，一邊完成編輯器工作。**

UI 會存成 **Widget Blueprint**，地圖存成 **.umap**，數值存成 **Blueprint 預設值**。也能建立和修改資產、Blueprint 節點與 Actor。

Anvil 本身不含 AI。請自備能寫檔案、能執行指令的代理，例如 Claude Code。

[![Unreal Engine 5.5](https://img.shields.io/badge/Unreal_Engine-5.5-0E1128?logo=unrealengine&logoColor=white)](../../README.md#install)
[![Version 2.1](https://img.shields.io/badge/version-2.1-E2431E)](../../README.md#new-in-21-2026-12)
[![License: MIT](https://img.shields.io/badge/license-MIT-3DA639)](../../LICENSE)
[![Discord](https://img.shields.io/badge/Discord-5865F2?logo=discord&logoColor=white)](https://discord.gg/fQasmAYw9D)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-FF5E5B?logo=ko-fi&logoColor=white)](https://ko-fi.com/zip_yogurt)

</div>

---

<img src="../images/anim_level.zh-TW.svg" width="820" alt="說出需求，代理就用 Anvil 做出地圖">

## 各自的分工

| | 負責的事 |
| --- | --- |
| **你** | 說出想要什麼：「做一張兩隊對戰的小地圖」 |
| **AI 代理（Claude Code 等）** | 撰寫規格檔與 Anvil 指令，讀取結果並修正 |
| **Anvil（Unreal 外掛程式）** | 在編輯器裡執行指令、儲存資產，並回傳記錄、數值和截圖 |

不用代理也可以，直接在主控台或工作台視窗（Tools ▸ Anvil）操作。

## 能做什麼

| 模組 | 內容 |
| --- | --- |
| **WidgetBuilderEditor** | 依 C++ 元件類別和 `.layout` 檔產生 Widget Blueprint，之後可以在 UMG 裡繼續編輯 |
| **ForgeUILive** | 儲存 `.layout` 後，執行中的遊戲約 0.1 秒就會更新該元件。不包含在 Test / Shipping 版本中 |
| **LevelBuilder** | 依文字規格（`.lvl`）建造地圖，並測量視線、步行距離、掩體和雙方公平性 |
| **ForgeData** | 用一個文字檔管理眾多 Blueprint 的數值，確定後寫入 Blueprint |
| **ForgeEditor** | 操作資產、Blueprint 圖表和 Actor。工作台視窗和用於無人執行的請求檔也在這裡 |

## 快速開始

```bash
cd <Project>/Plugins
git clone https://github.com/O3O-2022/Anvil.git Forge      # 資料夾名稱請用 Forge
cd .. && python Plugins/Forge/Tools/forge.py build         # 自動尋找 UE 5.5 和 .uproject
```

開啟編輯器，選擇 **Tools ▸ Anvil**，或在主控台輸入：

```
Forge.Help                  ; 所有指令
Forge.Asset.List /Game      ; 專案裡有哪些資產
LB.Build Crossroads         ; 依規格建造地圖
LB.Check Crossroads         ; 檢查視線、路線、掩體和公平性
WB.AutoAll XY               ; 為每個以 XY 開頭的 C++ 元件類別產生 Widget Blueprint
```

### 搭配 Claude Code 使用

把 [`Claude/skills/forge`](../../Claude/skills/forge/SKILL.md) 複製到專案的 `.claude/skills/`。代理會從這裡了解指令用法（該技能檔以韓文撰寫）。

### 需求

Unreal Engine 5.5、Windows（Win64）編輯器、C++ 專案、Python。

## 用 Anvil 製作的內容

以下畫面來自一款開發中的真實遊戲，圖中說明為英文。

<img src="../images/intro_spec.jpg" width="820" alt="Downtown.lvl">

<img src="../images/intro_check.jpg" width="820" alt="LB.Check Crossroads">

<img src="../images/intro_rooms.jpg" width="820" alt="furnish=">

版面檔每寫一行，畫面上就放好一個部件，最後存成 Widget Blueprint。

<img src="../images/anim_ui.svg" width="820" alt="WBP_MapSelect">

## 更多內容

- 所有指令、設定和更新紀錄請看[英文版 README](../../README.md)。
- 提問、回報問題: [Discord](https://discord.gg/fQasmAYw9D)
- 支持作者: [Ko-fi](https://ko-fi.com/zip_yogurt)
- 如果翻譯有不妥之處，歡迎在 [Issue](https://github.com/O3O-2022/Anvil/issues) 告訴我們。
