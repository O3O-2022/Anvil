#include "ForgeFractureLibrary.h"

#include "Dataflow/DataflowSelection.h"
#include "Engine/StaticMesh.h"
#include "FractureEngineFracturing.h"
#include "GeometryCollection/GeometryCollection.h"
#include "GeometryCollection/GeometryCollectionClusteringUtility.h"
#include "GeometryCollectionProxyData.h"
#include "Chaos/ErrorReporter.h"
#include "PhysicsProxy/GeometryCollectionPhysicsProxy.h"
#include "PBDRigidsSolver.h"
#include "GeometryCollection/GeometryCollectionEngineConversion.h"
#include "GeometryCollection/GeometryCollectionObject.h"
#include "Materials/Material.h"
#include "MaterialDomain.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

UGeometryCollection* UForgeFractureLibrary::MakeFracturedBox(const FString& AssetPath, FVector SizeCm, int32 Pieces, int32 Seed, float SleepSeconds, float FadeSeconds, float CenterBias, float DepthSpread)
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UPackage* Package = CreatePackage(*AssetPath);
	if (!Cube || !Package)
	{
		return nullptr;
	}
	Package->FullyLoad();
	const FString Name = FPackageName::GetLongPackageAssetName(AssetPath);
	UGeometryCollection* Asset = FindObject<UGeometryCollection>(Package, *Name);
	if (Asset)
	{
		Asset->Reset();
	}
	else
	{
		Asset = NewObject<UGeometryCollection>(Package, *Name, RF_Public | RF_Standalone);
	}

	// 기본 상자의 재질 칸은 비어 있다(CLAUDE.md 지뢰) — 칸 수만 맞으면 되니 기본 재질로. 게임이 인스턴스마다 벽 재질을 입힌다
	const TArray<UMaterialInterface*> Materials = { UMaterial::GetDefaultMaterial(MD_Surface) };
	const FTransform Scale(FQuat::Identity, FVector::ZeroVector, SizeCm / 100.f);
	if (!FGeometryCollectionEngineConversion::AppendStaticMesh(Cube, Materials, Scale, Asset))
	{
		return nullptr;
	}

	const TSharedPtr<FGeometryCollection, ESPMode::ThreadSafe> Collection = Asset->GetGeometryCollection();
	FRandomStream Random(Seed);
	TArray<FVector> Sites;
	Sites.Reserve(Pieces);
	for (int32 i = 0; i < Pieces; ++i)
	{
		FVector Site(Random.FRandRange(-0.5f, 0.5f) * SizeCm.X * FMath::Clamp(DepthSpread, 0.f, 1.f), Random.FRandRange(-0.5f, 0.5f) * SizeCm.Y, Random.FRandRange(-0.5f, 0.5f) * SizeCm.Z);
		// 고른 씨앗은 조각이 다 비슷한 크기라 "깍둑썰기"처럼 보였다(대기열 875) — 일부를 가운데로 당겨 크기를 섞는다
		if (CenterBias > 0.f)
		{
			const float Pull = FMath::Pow(Random.FRand(), CenterBias);
			Site.Y *= Pull;
			Site.Z *= Pull;
		}
		Sites.Add(Site);
	}
	const int32 TransformCount = Collection->NumElements(FGeometryCollection::TransformGroup);
	FDataflowTransformSelection Selection;
	Selection.Initialize(TransformCount, true);
	// 표면 잡음 · 틈 없음 — 저사양이라 면이 평평한 조각으로 둔다(잡음을 넣으면 조각마다 삼각형이 수십 배)
	const int32 Result = FFractureEngineFracturing::VoronoiFracture(*Collection, Selection, Sites, FTransform::Identity, Seed, 1.f, false, 0.f, 0.f, 1.f, 0.5f, 2.f, 1, 10.f, false, 1000.f);
	if (Result == INDEX_NONE)
	{
		return nullptr;
	}

	Asset->bRemoveOnMaxSleep = SleepSeconds > 0.f;
	Asset->MaximumSleepTime = FVector2D(SleepSeconds, SleepSeconds * 1.5f);
	Asset->RemovalDuration = FVector2D(FadeSeconds, FadeSeconds * 1.5f);
	Asset->bSlowMovingAsSleeping = true;
	// 깬 조각의 층을 다시 매긴다 — 엔진 깨기 함수는 층 값을 안 고친다
	FGeometryCollectionClusteringUtility::UpdateHierarchyLevelOfChildren(Collection.Get(), -1);
	// 조각의 충돌 도형 — 코드로 만든 에셋은 도형 종류가 "없음"이라 조각에 도형이 안 지어져 뿌리 하나만 입자가 되고 아무것도 안 떨어졌다(handles=1). 상자가 가장 싸다: 파편은 땅에 닿아 멎기만 하면 된다
	if (Asset->SizeSpecificData.Num() == 0)
	{
		Asset->SizeSpecificData.Add(FGeometryCollectionSizeSpecificData());
	}
	if (Asset->SizeSpecificData[0].CollisionShapes.Num() == 0)
	{
		Asset->SizeSpecificData[0].CollisionShapes.AddDefaulted();
	}
	Asset->SizeSpecificData[0].CollisionShapes[0].CollisionType = ECollisionTypeEnum::Chaos_Volumetric;
	Asset->SizeSpecificData[0].CollisionShapes[0].ImplicitType = EImplicitTypeEnum::Chaos_Implicit_Box;
	Asset->InitializeMaterials();
	Asset->InvalidateCollection();
	Asset->RebuildRenderData();
	// `CreateSimulationData`는 만든 것을 캐시에만 둔다 — 조각의 충돌 도형이 에셋에 안 들어가 뿌리 하나만 입자가 됐다(handles=1). 이것이 캐시에서 에셋으로 옮긴다
	Asset->EnsureDataIsCooked(false, false, true, true);
	{
		// 바로 지어 에셋에 담는다 — 위의 함수는 캐시에서 옮길 뿐이라 에셋의 충돌 도형 칸이 빈 채로 저장된 적이 있다
		FSharedSimulationParameters Shared;
		Asset->GetSharedSimulationParams(Shared);
		Chaos::FErrorReporter Errors;
		FGeometryCollectionPhysicsProxy::InitializeSharedCollisionStructures(Errors, *Collection, Shared);
	}
	Asset->MarkPackageDirty();

	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	const FString File = FPackageName::LongPackageNameToFilename(AssetPath, FPackageName::GetAssetPackageExtension());
	if (!UPackage::SavePackage(Package, Asset, *File, Args))
	{
		return nullptr;
	}
	UE_LOG(LogTemp, Display, TEXT("[Forge 깨기] %s — 조각 변환 %d개"), *AssetPath, Collection->NumElements(FGeometryCollection::TransformGroup));
	const TManagedArray<Chaos::FImplicitObjectPtr>* Implicits = Collection->FindAttribute<Chaos::FImplicitObjectPtr>(FGeometryDynamicCollection::ImplicitsAttribute, FTransformCollection::TransformGroup);
	const TManagedArray<int32>* Levels = Collection->FindAttribute<int32>(TEXT("Level"), FTransformCollection::TransformGroup);
	const TManagedArray<bool>* Simulatable = Collection->FindAttribute<bool>(FGeometryCollection::SimulatableParticlesAttribute, FTransformCollection::TransformGroup);
	int32 NumImplicits = 0;
	int32 NumSimulatable = 0;
	int32 NumLeaves = 0;
	int32 MaxLevel = -1;
	for (int32 i = 0; i < Collection->NumElements(FGeometryCollection::TransformGroup); ++i)
	{
		NumImplicits += Implicits && (*Implicits)[i].IsValid() ? 1 : 0;
		NumSimulatable += Simulatable && (*Simulatable)[i] ? 1 : 0;
		NumLeaves += Collection->Children[i].Num() == 0 ? 1 : 0;
		MaxLevel = FMath::Max(MaxLevel, Levels ? (*Levels)[i] : -1);
	}
	UE_LOG(LogTemp, Display, TEXT("[Forge 깨기] 물리 자료: 충돌 도형 %d · 시뮬 가능 %d · 잎 %d · 층 최대 %d"), NumImplicits, NumSimulatable, NumLeaves, MaxLevel);
	return Asset;
}
