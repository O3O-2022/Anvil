// Forge · LevelBuilder — 포장길을 거리로(`Level … streets=on`, 대기열 90). `LevelBuilderSpec.cpp`의 Parse가 끝에서 부른다.

#pragma once

#include "CoreMinimal.h"
#include "LevelBuilderSpec.h"

namespace LBStreets
{
	/**
	 * **포장길(`Platform … mat=Asphalt`, 얇은 판) 둘레에 거리를 세운다** — 인도(연석 15cm 단) · 횡단보도 · 가운데 선 · 정지선 · 교차로 신호등 ·
	 * 가로등 · 표지판 · 세워 둔 차 · 버스 정류장 · 소화전 · 쓰레기통. 대칭 · 울타리까지 펼친 `Spec.Shapes`를 읽고 같은 목록 끝에 붙인다(인도 = 판,
	 * 칠 = 장식 상자, 나머지 = 소품) — 세우기 · 내비 · 검사가 새 규칙 없이 그대로 돈다. 판마다 · 손님마다 같은 결과(씨앗 = 자리).
	 */
	void Expand(FLBLevelSpec& Spec, TArray<FString>& OutErrors);
}
