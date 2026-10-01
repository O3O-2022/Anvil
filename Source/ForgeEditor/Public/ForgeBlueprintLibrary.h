#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ForgeBlueprintLibrary.generated.h"

class UBlueprint;

/**
 * **블루프린트 이벤트 그래프를 스펙(JSON)으로 짓는다**(에디터 전용) — AnimKit의 `BuildAnimBlueprint`(애님 그래프)와 짝. 파이썬은 그래프 노드를 못 만들고
 * (`BlueprintEditorLibrary`에는 컴파일 · 부모 바꾸기뿐), 손으로 짠 그래프는 `.uasset`이라 git에 안 남는다. 스펙은 텍스트라 남고, 어느 컴퓨터에서든 같은 그래프가 선다.
 *
 *     report = unreal.ForgeBlueprintLibrary.build_event_graph(bp, json.dumps(spec))
 *
 * 스펙:
 *
 *     { "graph": "EventGraph", "clear": true,
 *       "vars":  [ {"name": "MuzzleFlash", "type": "object:/Script/Engine.ParticleSystem", "default": "/Game/…"} ],
 *       "nodes": [ {"id": "fire", "kind": "event", "name": "ItemFire", "at": [0, 0]},
 *                  {"id": "has", "kind": "call", "func": "KismetMathLibrary:Greater_IntInt", "pins": {"B": "0"}},
 *                  {"id": "ammo", "kind": "get", "name": "CurrentAmmo"}, … ],
 *       "split": ["hit.Hit"],
 *       "links": [ "fire.then -> br.execute", "ammo.CurrentAmmo -> has.A", … ] }
 *
 * 노드 종류: `event`(부모의 BlueprintNativeEvent · ImplementableEvent 덮어쓰기) · `customevent` · `call`(`함수` = 자기 클래스, `클래스:함수` = 그 클래스 —
 * 짧은 이름 또는 `/Script/…` 경로) · `get` · `set`(자기 변수) · `branch` · `sequence`(`outs`) · `cast`(`class`, `pure`) · `self`.
 * `at` = [열, 줄](열 320 · 줄 180 단위), `pins` = 입력 핀 기본값(물체 · 클래스는 경로, 없음은 `None`).
 * 끝에 컴파일하고, 컴파일 오류 · 못 찾은 핀 · 못 이은 줄을 보고에 한 줄씩 적는다(빈 문자열이 아니면 무엇이 틀렸는지).
 */
UCLASS()
class FORGEEDITOR_API UForgeBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** @return 보고(첫 줄 `OK` 또는 `FAIL`, 그 아래 경고 · 오류) */
	UFUNCTION(BlueprintCallable, Category = "Forge|Blueprint")
	static FString BuildEventGraph(UBlueprint* Blueprint, const FString& SpecJson);
};
