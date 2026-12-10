<div align="center">

[English](../../README.md) · [한국어](../../README.ko.md) · **日本語** · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md) · [Español](README.es.md) · [Português (Brasil)](README.pt-BR.md) · [Deutsch](README.de.md) · [Français](README.fr.md) · [Русский](README.ru.md)

<img src="../images/intro_banner.ja.svg" width="820" alt="Anvil: Unreal Engine プラグイン. AI エージェントと一緒にマップと UI を作ろう">

# Anvil

**Unreal プロジェクトに入れると、普段使っている AI エージェントと会話しながらエディタ作業ができるプラグインです。**

UI は**ウィジェットブループリント**、マップは **.umap**、数値は**ブループリントのデフォルト値**として保存されます。アセット、ブループリントのノード、アクタの作成と編集もできます。

Anvil の中に AI は入っていません。Claude Code のように、ファイルを書いてコマンドを実行できるエージェントを用意してください。

[![Unreal Engine 5.5](https://img.shields.io/badge/Unreal_Engine-5.5-0E1128?logo=unrealengine&logoColor=white)](../../README.md#install)
[![Version 2.1](https://img.shields.io/badge/version-2.1-E2431E)](../../README.md#new-in-21-2026-12)
[![License: MIT](https://img.shields.io/badge/license-MIT-3DA639)](../../LICENSE)
[![Discord](https://img.shields.io/badge/Discord-5865F2?logo=discord&logoColor=white)](https://discord.gg/fQasmAYw9D)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-FF5E5B?logo=ko-fi&logoColor=white)](https://ko-fi.com/zip_yogurt)

</div>

---

<img src="../images/anim_level.ja.svg" width="820" alt="頼めば、エージェントが Anvil でマップを作ります">

## それぞれの役割

| | すること |
| --- | --- |
| **あなた** | 作りたいものを伝えます。「2 チームで戦う小さなマップを作って」 |
| **AI エージェント（Claude Code など）** | スペックファイルと Anvil のコマンドを書き、結果を読んで直します |
| **Anvil（Unreal プラグイン）** | エディタの中でコマンドを実行してアセットを保存し、ログ、数値、スクリーンショットを返します |

エージェントなしで、コンソールや作業ウィンドウ（Tools ▸ Anvil）から直接使うこともできます。

## できること

| モジュール | 内容 |
| --- | --- |
| **WidgetBuilderEditor** | C++ のウィジェットクラスと `.layout` ファイルからウィジェットブループリントを作ります。あとは UMG で編集を続けられます |
| **ForgeUILive** | `.layout` を保存すると、実行中のゲームのウィジェットが約 0.1 秒で更新されます。Test / Shipping ビルドには入りません |
| **LevelBuilder** | テキストのスペック（`.lvl`）からマップを建て、射線、移動距離、遮蔽物、チーム間の公平さを測ります |
| **ForgeData** | 多数のブループリントの数値を 1 つのテキストファイルで管理し、最後にブループリントへ書き込みます |
| **ForgeEditor** | アセット、ブループリントのグラフ、アクタを操作します。作業ウィンドウと、無人で動かすためのリクエストファイルもここに入っています |

## クイックスタート

```bash
cd <Project>/Plugins
git clone https://github.com/O3O-2022/Anvil.git Forge      # フォルダ名は Forge にします
cd .. && python Plugins/Forge/Tools/forge.py build         # UE 5.5 と .uproject を自動で探します
```

エディタを開いて **Tools ▸ Anvil** を選ぶか、コンソールに入力します。

```
Forge.Help                  ; すべてのコマンド
Forge.Asset.List /Game      ; プロジェクトにあるアセット
LB.Build Crossroads         ; スペックからマップを建てる
LB.Check Crossroads         ; 射線、経路、遮蔽物、公平さを調べる
WB.AutoAll XY               ; 名前が XY で始まる C++ ウィジェットごとにウィジェットブループリントを作る
```

### Claude Code で使う

[`Claude/skills/forge`](../../Claude/skills/forge/SKILL.md) をプロジェクトの `.claude/skills/` にコピーしてください。エージェントはここからコマンドの使い方を読みます（スキルは韓国語で書かれています）。

### 必要なもの

Unreal Engine 5.5、Windows（Win64）エディタ、C++ プロジェクト、Python。

## Anvil で作ったもの

開発中の実際のゲームの画面です。画像の中の説明は英語です。

<img src="../images/intro_spec.jpg" width="820" alt="Downtown.lvl">

<img src="../images/intro_check.jpg" width="820" alt="LB.Check Crossroads">

<img src="../images/intro_rooms.jpg" width="820" alt="furnish=">

レイアウトファイルを 1 行書くごとに画面の部品が置かれ、最後にウィジェットブループリントとして保存されます。

<img src="../images/anim_ui.svg" width="820" alt="WBP_MapSelect">

## もっと詳しく

- 全コマンド、設定、更新履歴は[英語版 README](../../README.md) にあります。
- 質問、バグ報告: [Discord](https://discord.gg/fQasmAYw9D)
- 応援: [Ko-fi](https://ko-fi.com/zip_yogurt)
- 翻訳におかしな所があれば [Issue](https://github.com/O3O-2022/Anvil/issues) で教えてください。
