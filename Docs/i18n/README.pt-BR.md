<div align="center">

[English](../../README.md) · [한국어](../../README.ko.md) · [日本語](README.ja.md) · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md) · [Español](README.es.md) · **Português (Brasil)** · [Deutsch](README.de.md) · [Français](README.fr.md) · [Русский](README.ru.md)

<img src="../images/intro_banner.pt-BR.svg" width="820" alt="Anvil: Plugin para Unreal Engine. Crie mapas e UI com seu agente de IA">

# Anvil

**Adicione este plugin ao seu projeto Unreal e trabalhe no editor conversando com o agente de IA que você já usa.**

A UI é salva como **Widget Blueprints**, os mapas como **.umap** e os valores como **padrões de Blueprint**. Ele também cria e edita assets, nós de Blueprint e atores.

O Anvil não traz nenhuma IA embutida. Use um agente capaz de escrever arquivos e executar comandos, como o Claude Code.

[![Unreal Engine 5.5](https://img.shields.io/badge/Unreal_Engine-5.5-0E1128?logo=unrealengine&logoColor=white)](../../README.md#install)
[![Version 2.1](https://img.shields.io/badge/version-2.1-E2431E)](../../README.md#new-in-21-2026-12)
[![License: MIT](https://img.shields.io/badge/license-MIT-3DA639)](../../LICENSE)
[![Discord](https://img.shields.io/badge/Discord-5865F2?logo=discord&logoColor=white)](https://discord.gg/fQasmAYw9D)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-FF5E5B?logo=ko-fi&logoColor=white)](https://ko-fi.com/zip_yogurt)

</div>

---

<img src="../images/anim_level.pt-BR.svg" width="820" alt="Peça, e seu agente cria o mapa com o Anvil">

## Quem faz o quê

| | Tarefa |
| --- | --- |
| **Você** | Diz o que quer: “faça um mapa pequeno para dois times” |
| **Agente de IA (Claude Code etc.)** | Escreve as specs e os comandos do Anvil, lê os resultados e corrige |
| **Anvil (o plugin da Unreal)** | Executa os comandos dentro do editor, salva os assets e devolve logs, números e capturas de tela |

Também dá para usar sem agente, pelo console ou pela janela de trabalho (Tools ▸ Anvil).

## O que ele faz

| Módulo | Função |
| --- | --- |
| **WidgetBuilderEditor** | Cria Widget Blueprints a partir de classes de widget em C++ e arquivos `.layout`. Depois você pode continuar editando no UMG |
| **ForgeUILive** | Ao salvar um `.layout`, o jogo em execução atualiza o widget em cerca de 0,1 s. Não entra em builds Test / Shipping |
| **LevelBuilder** | Constrói mapas a partir de uma spec em texto (`.lvl`) e mede linhas de visão, distâncias a pé, coberturas e equilíbrio entre os times |
| **ForgeData** | Reúne os valores de vários Blueprints em um único arquivo de texto e, no fim, grava tudo nos Blueprints |
| **ForgeEditor** | Opera assets, grafos de Blueprint e atores. Inclui a janela de trabalho e o arquivo de pedidos para rodar o editor sem ninguém por perto |

## Início rápido

```bash
cd <Project>/Plugins
git clone https://github.com/O3O-2022/Anvil.git Forge      # a pasta deve se chamar Forge
cd .. && python Plugins/Forge/Tools/forge.py build         # encontra a UE 5.5 e o seu .uproject
```

Abra o editor e vá em **Tools ▸ Anvil**, ou digite no console:

```
Forge.Help                  ; todos os comandos
Forge.Asset.List /Game      ; quais assets existem no projeto
LB.Build Crossroads         ; constrói o mapa da spec
LB.Check Crossroads         ; visão, rotas, coberturas e equilíbrio
WB.AutoAll XY               ; um Widget Blueprint para cada classe de widget C++ que começa com XY
```

### Uso com o Claude Code

Copie [`Claude/skills/forge`](../../Claude/skills/forge/SKILL.md) para a pasta `.claude/skills/` do seu projeto. É ali que o agente aprende a usar os comandos (a skill está escrita em coreano).

### Requisitos

Unreal Engine 5.5, editor para Windows (Win64), um projeto C++ e Python.

## Feito com o Anvil

Imagens de um jogo real em desenvolvimento. Os textos nas imagens estão em inglês.

<img src="../images/intro_spec.jpg" width="820" alt="Downtown.lvl">

<img src="../images/intro_check.jpg" width="820" alt="LB.Check Crossroads">

<img src="../images/intro_rooms.jpg" width="820" alt="furnish=">

Cada linha do arquivo de layout posiciona uma parte da tela; no fim, tudo é salvo como Widget Blueprint.

<img src="../images/anim_ui.svg" width="820" alt="WBP_MapSelect">

## Saiba mais

- Todos os comandos, configurações e novidades estão no [README em inglês](../../README.md).
- Dúvidas e bugs: [Discord](https://discord.gg/fQasmAYw9D)
- Apoie o projeto: [Ko-fi](https://ko-fi.com/zip_yogurt)
- Achou um erro de tradução? Abra uma [issue](https://github.com/O3O-2022/Anvil/issues).
