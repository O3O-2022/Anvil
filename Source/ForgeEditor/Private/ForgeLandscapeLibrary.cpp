#include "ForgeLandscapeLibrary.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/World.h"
#include "Landscape.h"
#include "LandscapeInfo.h"
#include "LandscapeLayerInfoObject.h"
#include "LandscapeProxy.h"
#include "LandscapeComponent.h"
#include "LandscapeEdit.h"
#include "Materials/MaterialInterface.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "UObject/Package.h"

ULandscapeLayerInfoObject* UForgeLandscapeLibrary::MakeLayerInfo(const FString& AssetPath, FName LayerName, UPhysicalMaterial* PhysMaterial)
{
	const FString AssetName = FPackageName::GetShortName(AssetPath);
	UPackage* Package = CreatePackage(*AssetPath);
	ULandscapeLayerInfoObject* Info = FindObject<ULandscapeLayerInfoObject>(Package, *AssetName);
	if (!Info)
	{
		Info = NewObject<ULandscapeLayerInfoObject>(Package, *AssetName, RF_Public | RF_Standalone | RF_Transactional);
		FAssetRegistryModule::AssetCreated(Info);
	}
	Info->LayerName = LayerName;
	Info->PhysMaterial = PhysMaterial;
	Package->MarkPackageDirty();
	return Info;
}

ALandscape* UForgeLandscapeLibrary::CreateLandscape(UObject* WorldContext, FVector Corner, float QuadCm, int32 QuadsPerComponent, int32 ComponentsX, int32 ComponentsY,
	const TArray<float>& HeightsCm, UMaterialInterface* Material, const TArray<ULandscapeLayerInfoObject*>& Layers, int32 FillLayer)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	const int32 VertsX = ComponentsX * QuadsPerComponent + 1;
	const int32 VertsY = ComponentsY * QuadsPerComponent + 1;
	if (!World || QuadCm <= 0.f || HeightsCm.Num() != VertsX * VertsY)
	{
		UE_LOG(LogTemp, Warning, TEXT("[ForgeLandscape] 못 세움: 월드 %d · 높이 %d개(필요 %d)"), World != nullptr, HeightsCm.Num(), VertsX * VertsY);
		return nullptr;
	}
	// 높이 값 h → z(cm) = (h − 32768) / 128 × Z배율 — Z배율 100이면 ±256m, 한 칸 0.78cm. 산이 그보다 높으면 배율을 키운다(32km 맵 봉우리 600m —
	// 100으로 두면 256m에서 잘려 산꼭대기가 평평한 탁자가 됐다). 배율 300이어도 한 칸 2.3cm라 걸음에는 안 보인다
	float MaxAbsCm = 0.f;
	for (const float H : HeightsCm)
	{
		MaxAbsCm = FMath::Max(MaxAbsCm, FMath::Abs(H));
	}
	const float ZScale = FMath::Max(100.f, FMath::CeilToFloat(MaxAbsCm * 1.05f / 25600.f) * 100.f);
	TArray<uint16> Heights;
	Heights.SetNumUninitialized(HeightsCm.Num());
	for (int32 Index = 0; Index < HeightsCm.Num(); ++Index)
	{
		Heights[Index] = static_cast<uint16>(FMath::Clamp(FMath::RoundToInt(32768.f + HeightsCm[Index] / ZScale * 128.f), 0, 65535));
	}
	TMap<FGuid, TArray<uint16>> HeightData;
	HeightData.Add(FGuid(), MoveTemp(Heights));
	TArray<FLandscapeImportLayerInfo> LayerInfos;
	for (int32 Index = 0; Index < Layers.Num(); ++Index)
	{
		if (!Layers[Index])
		{
			continue;
		}
		FLandscapeImportLayerInfo Layer(Layers[Index]->LayerName);
		Layer.LayerInfo = Layers[Index];
		Layer.LayerData.Init(Index == FillLayer ? 255 : 0, VertsX * VertsY);
		LayerInfos.Add(MoveTemp(Layer));
	}
	TMap<FGuid, TArray<FLandscapeImportLayerInfo>> MaterialLayers;
	MaterialLayers.Add(FGuid(), LayerInfos);

	FActorSpawnParameters Params;
	ALandscape* Landscape = World->SpawnActor<ALandscape>(Corner, FRotator::ZeroRotator, Params);
	if (!Landscape)
	{
		return nullptr;
	}
	Landscape->bCanHaveLayersContent = false;
	Landscape->LandscapeMaterial = Material;
	Landscape->SetActorScale3D(FVector(QuadCm, QuadCm, ZScale));
	// 목표 층을 들이기 **전에** — 뒤에 걸었더니 들이기가 칠 층 무게를 하나도 안 넣어 땅이 검은 거울이 됐다(섞은 결과 0, 2026-10-09)
	for (ULandscapeLayerInfoObject* Info : Layers)
	{
		if (Info && !Landscape->HasTargetLayer(Info))
		{
			Landscape->AddTargetLayer(Info->LayerName, FLandscapeTargetLayerSettings(Info), false);
		}
	}
	Landscape->Import(FGuid::NewGuid(), 0, 0, VertsX - 1, VertsY - 1, 1, QuadsPerComponent, HeightData, nullptr, MaterialLayers,
		ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());
	ULandscapeInfo* LandscapeInfo = Landscape->CreateLandscapeInfo();
	if (LandscapeInfo)
	{
		LandscapeInfo->UpdateLayerInfoMap(Landscape);
	}
	// 그래도 무게가 비었으면 편집 도구가 칠하는 길(편집 데이터 인터페이스)로 직접 칠한다
	const bool bNoWeights = Landscape->LandscapeComponents.Num() > 0 && Landscape->LandscapeComponents[0] && Landscape->LandscapeComponents[0]->GetWeightmapLayerAllocations().Num() == 0;
	if (bNoWeights && LandscapeInfo && Layers.IsValidIndex(FillLayer) && Layers[FillLayer])
	{
		TArray<uint8> Full;
		Full.Init(255, VertsX * VertsY);
		FLandscapeEditDataInterface Edit(LandscapeInfo);
		Edit.SetAlphaData(Layers[FillLayer], 0, 0, VertsX - 1, VertsY - 1, Full.GetData(), 0, ELandscapeLayerPaintingRestriction::None);
		Edit.Flush();
		UE_LOG(LogTemp, Display, TEXT("[ForgeLandscape] 들이기가 무게를 안 넣어 %s 층을 직접 칠했다"), *Layers[FillLayer]->LayerName.ToString());
	}
	Landscape->PostEditChange();
	UE_LOG(LogTemp, Display, TEXT("[ForgeLandscape] %d×%d 정점 · 칸 %.0fcm · 층 %d"), VertsX, VertsY, QuadCm, LayerInfos.Num());
	return Landscape;
}

bool UForgeLandscapeLibrary::PaintLayerAlpha(AActor* Actor, ULandscapeLayerInfoObject* Layer, int32 X1, int32 Y1, int32 X2, int32 Y2, const TArray<uint8>& Alpha)
{
	ALandscapeProxy* Proxy = Cast<ALandscapeProxy>(Actor);
	ULandscapeInfo* Info = Proxy ? Proxy->GetLandscapeInfo() : nullptr;
	if (!Info || !Layer || X2 < X1 || Y2 < Y1 || Alpha.Num() != (X2 - X1 + 1) * (Y2 - Y1 + 1))
	{
		UE_LOG(LogTemp, Warning, TEXT("[ForgeLandscape] 칠하기 인자가 틀렸다(%d,%d ~ %d,%d · 값 %d개)"), X1, Y1, X2, Y2, Alpha.Num());
		return false;
	}
	// 정점 범위를 랜드스케이프 안으로 — 맵 가장자리 패치가 밖으로 나가도 안쪽만 칠한다
	int32 MinX = 0, MinY = 0, MaxX = 0, MaxY = 0;
	if (!Info->GetLandscapeExtent(MinX, MinY, MaxX, MaxY))
	{
		return false;
	}
	const int32 CX1 = FMath::Max(X1, MinX);
	const int32 CY1 = FMath::Max(Y1, MinY);
	const int32 CX2 = FMath::Min(X2, MaxX);
	const int32 CY2 = FMath::Min(Y2, MaxY);
	if (CX2 < CX1 || CY2 < CY1)
	{
		return false;
	}
	// 0인 곳은 이미 있는 칠을 그대로 둔다 — 지금 값을 읽어 큰 쪽을 쓴다(패치 둘이 겹치거나 손으로 칠한 곳)
	const int32 W = CX2 - CX1 + 1;
	const int32 H = CY2 - CY1 + 1;
	TArray<uint8> Data;
	Data.SetNumZeroed(W * H);
	FLandscapeEditDataInterface Edit(Info);
	int32 RX1 = CX1, RY1 = CY1, RX2 = CX2, RY2 = CY2;
	Edit.GetWeightData(Layer, RX1, RY1, RX2, RY2, Data.GetData(), 0);
	for (int32 Y = CY1; Y <= CY2; ++Y)
	{
		for (int32 X = CX1; X <= CX2; ++X)
		{
			uint8& Out = Data[(Y - CY1) * W + (X - CX1)];
			Out = FMath::Max(Out, Alpha[(Y - Y1) * (X2 - X1 + 1) + (X - X1)]);
		}
	}
	Edit.SetAlphaData(Layer, CX1, CY1, CX2, CY2, Data.GetData(), 0, ELandscapeLayerPaintingRestriction::None);
	Edit.Flush();
	Proxy->PostEditChange();
	return true;
}

bool UForgeLandscapeLibrary::SetLayerWeight(AActor* Actor, ULandscapeLayerInfoObject* Layer, int32 X1, int32 Y1, int32 X2, int32 Y2, const TArray<uint8>& Weight)
{
	ALandscapeProxy* Proxy = Cast<ALandscapeProxy>(Actor);
	ULandscapeInfo* Info = Proxy ? Proxy->GetLandscapeInfo() : nullptr;
	if (!Info || !Layer || X2 < X1 || Y2 < Y1 || Weight.Num() != (X2 - X1 + 1) * (Y2 - Y1 + 1))
	{
		UE_LOG(LogTemp, Warning, TEXT("[ForgeLandscape] 무게 넣기 인자가 틀렸다(%d,%d ~ %d,%d · 값 %d개)"), X1, Y1, X2, Y2, Weight.Num());
		return false;
	}
	FLandscapeEditDataInterface Edit(Info);
	Edit.SetAlphaData(Layer, X1, Y1, X2, Y2, Weight.GetData(), 0, ELandscapeLayerPaintingRestriction::None, false, false);
	Edit.Flush();
	return true;
}

FString UForgeLandscapeLibrary::DescribeLandscape(AActor* Actor)
{
	ALandscapeProxy* Proxy = Cast<ALandscapeProxy>(Actor);
	if (!Proxy)
	{
		return TEXT("랜드스케이프가 아니다");
	}
	FString Out = FString::Printf(TEXT("목표 층 %d:"), Proxy->GetTargetLayers().Num());
	for (const TPair<FName, FLandscapeTargetLayerSettings>& Pair : Proxy->GetTargetLayers())
	{
		Out += FString::Printf(TEXT(" %s(%s)"), *Pair.Key.ToString(), Pair.Value.LayerInfoObj ? *Pair.Value.LayerInfoObj->GetName() : TEXT("없음"));
	}
	int32 Shown = 0;
	for (ULandscapeComponent* Component : Proxy->LandscapeComponents)
	{
		if (!Component || Shown++ >= 3)
		{
			continue;
		}
		FString Layers;
		for (const FWeightmapLayerAllocationInfo& Alloc : Component->GetWeightmapLayerAllocations())
		{
			Layers += FString::Printf(TEXT("%s@%d.%d "), Alloc.LayerInfo ? *Alloc.LayerInfo->LayerName.ToString() : TEXT("?"), Alloc.WeightmapTextureIndex, Alloc.WeightmapTextureChannel);
		}
		Out += FString::Printf(TEXT(" | %s 할당 %d [%s] 무게그림 %d 재질인스턴스 %d"), *Component->GetName(), Component->GetWeightmapLayerAllocations().Num(), *Layers,
			Component->GetWeightmapTextures().Num(), Component->MaterialInstances.Num());
	}
	return Out;
}
