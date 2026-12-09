// Forge · LevelBuilder — 실내 빛(대기열 82, 사용자 "건물내부 디테일이나 라이트").
//
// 실내는 하늘빛 가림(DFAO)만 받아 어둡고 납작했다(2026-12-04 `건물종류.png`). 루멘은 모든 화질 단계에서 꺼져 있어(대기열 376) 빛나는 등 메쉬만으로는
// 방이 안 밝아진다 — 그래서 방마다 점광 하나를 단다. 그리는 거리(`lb.InteriorLightDistance`) 밖에서는 빛을 통째로 버린다 — 마을 하나에 방 수백 개여도
// 가까운 몇 개만 계산된다.
//
// **그림자를 켠다**(대기열 86, 사용자 "실내 조명이 바깥까지 비춘다"). 처음엔 그림자 없이 "벽 바깥면은 빛을 등지니 안 밝아진다"고 보았으나, 벽 재질
// (`M_CB_Surface2` · `4` — 세 방향 투영 법선)의 가까운 법선이 면 방향을 따르지 않고 거의 위(0.5, 0.58, 0.75)를 가리켜(버퍼 보기 WorldNormal, 15m 안 —
// 멀면 면 법선으로 넘어가 맞다) 천장 밑 빛이 그 아래 바깥 벽돌을 둥글게 밝혔다. 반경 · 자리로는 못 막는다(벽 0.3m 너머가 곧 바깥) — 벽이 빛을 가려야
// 한다. 가상 그림자 맵이라 움직이지 않는 벽은 쪽이 캐시되고, 빛이 35m 안에서만 살아 있어 한 화면에 몇 개뿐이다. 끄기 `lb.InteriorLightShadows 0`.

#include "LevelBuilderInstance.h"

#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "LevelBuilderSettings.h"
#include "UObject/UObjectIterator.h"

namespace
{
	void OnInteriorLightsChanged(IConsoleVariable* Var);

	/** 게임의 화질 설정(최저)이 0으로 끈다. 바꾸면 이미 세운 빛도 바로 숨기거나 보인다. */
	TAutoConsoleVariable<int32> CVarInteriorLights(
		TEXT("lb.InteriorLights"), 1,
		TEXT("실내 천장 등의 점광(방마다 하나, 그림자 없음). 0 = 끔(등 메쉬는 그대로 빛난다)."),
		FConsoleVariableDelegate::CreateStatic(&OnInteriorLightsChanged), ECVF_Scalability);

	/** 이 거리(cm) 밖의 실내 빛은 그리지 않는다 — 다음에 세우는 빛부터. */
	TAutoConsoleVariable<float> CVarInteriorLightDistance(
		TEXT("lb.InteriorLightDistance"), 3500.f,
		TEXT("실내 빛을 그리는 거리(cm). 이 밖은 꺼지고 600cm에 걸쳐 흐려진다."),
		ECVF_Scalability);

	/** 실내 빛이 그림자를 드리우나 — 끄면 벽을 뚫고 바깥 벽 · 땅까지 샌다(위 머리말). 다음에 세우는 빛부터. */
	TAutoConsoleVariable<int32> CVarInteriorLightShadows(
		TEXT("lb.InteriorLightShadows"), 1,
		TEXT("실내 빛 그림자. 0 = 끔(싸지만 빛이 벽을 뚫고 바깥 벽에 샌다)."),
		ECVF_Scalability);

	void OnInteriorLightsChanged(IConsoleVariable* Var)
	{
		const bool bOn = Var->GetInt() != 0;
		for (TObjectIterator<ALevelBuilderInstance> It; It; ++It)
		{
			It->SetInteriorLightsVisible(bOn);
		}
	}
}

int32 ALevelBuilderInstance::SetInteriorLightsVisible(bool bVisible)
{
	for (UPointLightComponent* Light : InteriorLights)
	{
		if (Light)
		{
			Light->SetVisibility(bVisible);
		}
	}
	return InteriorLights.Num();
}

void ALevelBuilderInstance::BuildInteriorLights()
{
	for (UPointLightComponent* Light : InteriorLights)
	{
		if (Light)
		{
			Light->DestroyComponent();
		}
	}
	InteriorLights.Reset();
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const ULevelBuilderSettings* Settings = GetDefault<ULevelBuilderSettings>();
	const bool bOn = CVarInteriorLights.GetValueOnGameThread() != 0;
	const float Distance = CVarInteriorLightDistance.GetValueOnGameThread();
	const bool bShadows = CVarInteriorLightShadows.GetValueOnGameThread() != 0;
	for (const FLBShape& Shape : Spec.Shapes)
	{
		if (Shape.Kind != ELBShapeKind::Prop)
		{
			continue;
		}
		const FString* Flag = Shape.Props.Find(TEXT("Light"));
		if (!Flag || *Flag != TEXT("1"))
		{
			continue;
		}
		const FLBPropMapping* Mapping = Settings->FindProp(Shape.ActorKind);
		if (!Mapping || Mapping->LightLumens <= 0.f)
		{
			continue;
		}
		const FString* RadiusText = Shape.Props.Find(TEXT("LightRadius"));
		const double RadiusM = RadiusText ? FCString::Atod(**RadiusText) : 6.0;
		UPointLightComponent* Light = NewObject<UPointLightComponent>(this, *FString::Printf(TEXT("LBLight_%d"), InteriorLights.Num()), RF_Transient);
		Light->SetupAttachment(GetRootComponent());
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetRelativeLocation(FVector(Shape.Center.X * 100.0, Shape.Center.Y * 100.0, Shape.Z * 100.0 + Mapping->LightOffsetZ));
		Light->SetIntensityUnits(ELightUnits::Lumens);
		Light->SetIntensity(Mapping->LightLumens);
		Light->SetLightColor(Mapping->LightColor);
		Light->SetAttenuationRadius(static_cast<float>(RadiusM * 100.0));
		Light->SetSourceRadius(15.f);
		Light->SetCastShadows(bShadows);
		// 그림자는 방 안 벽 · 가구만 가리면 된다 — 해상도 반이면 쪽 수가 1/4(방이 작아 계단 무늬가 안 보인다)
		Light->ShadowResolutionScale = 0.5f;
		// 반투명(연기 · 유리) · 안개에 빛을 안 넣는다 — 실내 빛 하나마다 반투명 격자를 더 채운다
		Light->bAffectTranslucentLighting = false;
		Light->SetVolumetricScatteringIntensity(0.f);
		Light->MaxDrawDistance = Distance;
		Light->MaxDistanceFadeRange = 600.f;
		Light->SetVisibility(bOn);
		Light->RegisterComponent();
		InteriorLights.Add(Light);
	}
}
