// Level Builder

#include "LevelBuilderInstance.h"

#include "Async/ParallelFor.h"
#include "LandscapeProxy.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"

#include "ProceduralMeshComponent.h"
#include "AI/NavigationSystemBase.h"
#include "Components/BrushComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "LevelBuilderSettings.h"
#include "Modules/ModuleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Math/RandomStream.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "HAL/IConsoleManager.h"
#include "Net/UnrealNetwork.h"
#include "PhysicsEngine/BodySetup.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogLevelBuilder, Log, All);

namespace
{
	// 그리기 줄이기(맵 리메이크 뒤)의 앞뒤를 같은 빌드에서 견주는 스위치 — 판이 서기 전에 읽으니 `-DPCVars=lb.DrawSaving=0`으로 준다.
	TAutoConsoleVariable<int32> CVarDrawSaving(
		TEXT("lb.DrawSaving"), 1,
		TEXT("1 = 소품 칸을 맵 가운데에 맞추고 작은 장식의 그림자 · 먼 거리를 줄인다(기본). 0 = 예전(앞뒤 견주기용)."),
		ECVF_Default);
}

namespace LBBuild
{
	/** 층 — 순서가 곧 `BlockLayers` 번호다. 색은 사람이 그 위에서 가장 잘 보이는 순서(바닥이 가장 어둡다). */
	enum ELayer : int32 { Floor, Wall, Block, CoverLow, CoverHigh, Platform, Count, Trim = Count };

	const TCHAR* LayerNames[Count] = { TEXT("Floor"), TEXT("Walls"), TEXT("Blocks"), TEXT("CoverLow"), TEXT("CoverHigh"), TEXT("Platforms") };
	const float LayerGrey[Count] = { 0.08f, 0.22f, 0.32f, 0.55f, 0.42f, 0.28f };

	int32 LayerOf(ELBShapeKind Kind)
	{
		switch (Kind)
		{
		case ELBShapeKind::Wall: return Wall;
		case ELBShapeKind::Block: return Block;
		case ELBShapeKind::CoverLow: return CoverLow;
		case ELBShapeKind::CoverHigh: return CoverHigh;
		case ELBShapeKind::Platform: return Platform;
		case ELBShapeKind::Trim: return Trim;
		default: return INDEX_NONE;
		}
	}

	/** 미터 스펙 → 상자 인스턴스(한 변 100cm 상자를 늘린다). */
	FTransform BoxTransform(const FLBShape& Shape)
	{
		const FVector Location(Shape.Center.X * 100.0, Shape.Center.Y * 100.0, (Shape.Z + Shape.Size.Z * 0.5) * 100.0);
		// 기울기는 장식만 갖는다(스펙 `FLBShape::Pitch`) — 충돌 상자는 늘 0이라 예전 그대로
		return FTransform(FRotator(Shape.Pitch, Shape.Yaw, Shape.Roll), Location, Shape.Size);
	}

	/** 이름으로 채널을 찾는다(`Obstacle` → ECC_GameTraceChannel1). 프로젝트마다 번호가 달라 이름으로 받는다. */
	bool FindChannel(FName Name, ECollisionChannel& Out)
	{
		const UCollisionProfile* Profiles = UCollisionProfile::Get();
		for (int32 Index = 0; Profiles && Index < ECC_MAX; ++Index)
		{
			if (Profiles->ReturnChannelNameFromContainerIndex(Index) == Name)
			{
				Out = static_cast<ECollisionChannel>(Index);
				return true;
			}
		}
		return false;
	}

	/** 글자 값을 속성에 넣는다. 숫자 · 부울 · 이름 · 글자는 직접, 나머지는 엔진의 글자 읽기로. */
	bool SetProperty(UObject* Object, FName PropertyName, const FString& Value)
	{
		FProperty* Property = Object ? Object->GetClass()->FindPropertyByName(PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		void* Ptr = Property->ContainerPtrToValuePtr<void>(Object);
		if (const FTextProperty* Text = CastField<FTextProperty>(Property))
		{
			Text->SetPropertyValue(Ptr, FText::FromString(Value));
			return true;
		}
		if (const FStrProperty* Str = CastField<FStrProperty>(Property))
		{
			Str->SetPropertyValue(Ptr, Value);
			return true;
		}
		if (const FNameProperty* NameProp = CastField<FNameProperty>(Property))
		{
			NameProp->SetPropertyValue(Ptr, FName(*Value));
			return true;
		}
		return Property->ImportText_Direct(*Value, Ptr, Object, PPF_None) != nullptr;
	}

	/** 반경 — 실수 속성이면 cm, 구 부품이면 그 구의 반경. */
	bool SetRadius(UObject* Object, FName PropertyName, double Meters)
	{
		FProperty* Property = Object ? Object->GetClass()->FindPropertyByName(PropertyName) : nullptr;
		if (!Property)
		{
			return false;
		}
		void* Ptr = Property->ContainerPtrToValuePtr<void>(Object);
		const double Cm = Meters * 100.0;
		if (const FFloatProperty* Float = CastField<FFloatProperty>(Property))
		{
			Float->SetPropertyValue(Ptr, static_cast<float>(Cm));
			return true;
		}
		if (const FDoubleProperty* Double = CastField<FDoubleProperty>(Property))
		{
			Double->SetPropertyValue(Ptr, Cm);
			return true;
		}
		if (const FObjectPropertyBase* ObjectProp = CastField<FObjectPropertyBase>(Property))
		{
			if (USphereComponent* Sphere = Cast<USphereComponent>(ObjectProp->GetObjectPropertyValue(Ptr)))
			{
				Sphere->SetSphereRadius(static_cast<float>(Cm));
				return true;
			}
		}
		return false;
	}

	/**
	 * **이 맵에만 동적 내비메시.** 스펙 맵에는 구운 내비가 없다. 프로젝트의 내비 생성 방식(정적)을 바꾸면 모든 맵이 판 중
	 * 재생성 비용을 지므로, 이 월드에만 생성 방식이 `Dynamic`인 내비메시 하나와 맵 크기의 경계 볼륨을 세운다.
	 *
	 * - 생성 방식은 보호된 속성이라 리플렉션으로 넣는다 — **등록 전에**(생성기는 등록할 때 만들어진다)
	 * - 경계 볼륨은 원래 브러시(에디터에서 만드는 도형)로 크기를 갖는다. 판 중에는 브러시를 못 만드므로 브러시 부품에 상자
	 *   충돌 모양을 달아 준다 — 부품의 경계가 그 상자에서 나온다(`UBrushComponent::CalcBounds`)
	 * - 게임 모드의 `InitGame`에서 부르므로 내비 시스템이 시작하며 이 볼륨을 스스로 모은다
	 */
	void SetupNavigation(UWorld* World, const FLBLevelSpec& Spec)
	{
		ARecastNavMesh* NavMesh = nullptr;
		for (TActorIterator<ARecastNavMesh> It(World); It; ++It)
		{
			NavMesh = *It;
			break;
		}
		if (!NavMesh)
		{
			NavMesh = World->SpawnActorDeferred<ARecastNavMesh>(ARecastNavMesh::StaticClass(), FTransform::Identity);
			if (NavMesh)
			{
				if (const FEnumProperty* Generation = CastField<FEnumProperty>(ANavigationData::StaticClass()->FindPropertyByName(TEXT("RuntimeGeneration"))))
				{
					Generation->GetUnderlyingProperty()->SetIntPropertyValue(Generation->ContainerPtrToValuePtr<void>(NavMesh),
						static_cast<int64>(ERuntimeGenerationType::Dynamic));
				}
				/**
				 * **타일을 크게(10 → 40m)** — 기본 10m 타일은 몇 km 맵에서 수천 장이라 판이 열린 뒤 1 ~ 3분 동안 굽고 있었다(국경 80봇: 49초에 남은 일
				 * 6144 · 그동안 게임 스레드 5 ~ 15ms, AI는 길이 없는 곳에서 서 있었다). 큰 타일은 장 수가 16분의 1이라 처음 굽기가 훨씬 빠르다. 판 중에 다시 굽는 일은
				 * 거의 없다(움직이는 것은 내비에 안 닿게 해 두었다 — `CB.NavMovers`)
				 */
				NavMesh->TileSizeUU = 4000.f;
				/**
				 * **가파른 계단에도 내비를 깐다** — 건물 계단은 한 단 25cm · 디딤 30cm(40°)다. 리캐스트의 턱 거르기는 "이웃 칸들의 높이 차가 오르는 턱(35cm)을 넘으면
				 * 가파른 비탈"로 보고 그 칸을 지우는데, 칸이 19cm라 계단 세 칸에 하나는 이웃 둘이 두 단(50cm) 차라 지워졌다 — 계단 위 내비가 토막 나
				 * **모든 건물의 위층이 내비 섬**이었다(2026-10-11 `CB.Urban map`, 시가지: 위층 바닥 176곳 중 98%에 내비가 깔렸는데 본진에서 걸어갈 길 0곳 ·
				 * 길 끝은 전부 1층 바닥). 계단 폭을 1.2 → 1.6m로 넓혀도 0이었다(폭이 아니었다). 걸을 수 있는 비탈은 삼각형 기울기(44°)가 이미 거른다
				 */
				NavMesh->LedgeSlopeFilterMode = ENavigationLedgeSlopeFilterMode::None;
				NavMesh->FinishSpawning(FTransform::Identity);
				UE_LOG(LogLevelBuilder, Log, TEXT("내비메시를 세웠다(동적 · 타일 %.0fm)"), NavMesh->TileSizeUU / 100.f);
			}
		}
		else
		{
			UE_LOG(LogLevelBuilder, Log, TEXT("맵에 있던 내비메시를 쓴다(타일 %.0fm)"), NavMesh->TileSizeUU / 100.f);
		}

		double Top = 3.0;
		for (const FLBShape& Shape : Spec.Shapes)
		{
			Top = FMath::Max(Top, Shape.Top());
		}
		// 지형이 있으면 골짜기(아래) · 언덕(위)까지 담는다. 판 곳(`dig` — 깊은 물 바닥)도.
		double Dug = 0.0;
		for (const FLBShape& Shape : Spec.Shapes)
		{
			Dug = FMath::Max(Dug, Shape.Dig);
		}
		const double Below = (Spec.bTerrain ? Spec.TerrainHeight + Dug : 0.0) + 2.0;
		Top = Spec.bTerrain ? FMath::Max(Top, Spec.TerrainHeight) : Top;

		/** 네모 하나(가운데 · 크기 · 돌림, 미터)의 경계 볼륨. 돌린 네모는 볼륨째 돌린다. */
		auto AddBounds = [&](const FVector2D& Center, const FVector2D& Size, double Yaw)
		{
			const FTransform Where(FRotator(0.0, Yaw, 0.0), FVector(Center.X * 100.0, Center.Y * 100.0, 0.0));
			ANavMeshBoundsVolume* Volume = World->SpawnActor<ANavMeshBoundsVolume>(ANavMeshBoundsVolume::StaticClass(), Where);
			UBrushComponent* Brush = Volume ? Volume->GetBrushComponent() : nullptr;
			if (!Brush)
			{
				return;
			}
			UBodySetup* Body = NewObject<UBodySetup>(Brush);
			FKBoxElem Box;
			Box.X = Size.X * 100.0 + 200.0;
			Box.Y = Size.Y * 100.0 + 200.0;
			Box.Z = (Top + 4.0 + Below) * 100.0;
			Box.Center = FVector(0.0, 0.0, Box.Z * 0.5 - Below * 100.0);
			Body->AggGeom.BoxElems.Add(Box);
			Brush->BrushBodySetup = Body;
			Brush->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Brush->UpdateBounds();
			// 내비 시스템이 이미 돌고 있으면(콘솔 `LB.Build`) 직접 알린다. 시작 전이면 시스템이 스스로 모은다.
			if (UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World); Navigation && Navigation->IsInitialized())
			{
				Navigation->OnNavigationBoundsAdded(Volume);
			}
		};

		/**
		 * **구역이 있으면 구역에만**(`NavZone` · `navroads=on`의 길). 수 km 맵에 맵 크기 경계 하나를 세우면 판 중 생성이 몇 분 걸리고 메모리가
		 * 수백 MB다 — 1km 골짜기의 수십 배. 마을 · 거점 · 본진은 구역으로, 그 사이는 길 띠로 이어 AI가 길을 따라 다닌다.
		 */
		int32 Zones = 0;
		for (const FLBShape& Shape : Spec.Shapes)
		{
			if (Shape.Kind == ELBShapeKind::NavZone)
			{
				AddBounds(Shape.Center, FVector2D(Shape.Size.X, Shape.Size.Y), Shape.Yaw);
				++Zones;
			}
			else if (Spec.bNavRoads && !Shape.Props.FindRef(TEXT("nav")).Equals(TEXT("off"), ESearchCase::IgnoreCase)
				&& ((Shape.Kind == ELBShapeKind::Platform && Shape.Z < 0.5 && Shape.Size.Z < 0.2
					&& (Shape.Material == TEXT("Dirt") || Shape.Material == TEXT("Asphalt")))
					// 흙길은 부품 없이 땅 칠(`Patch … road=dirt`, 대기열 955 — 사용자 "흙길은 그냥 페인팅으로 하고 파트는 빼버려"). 길 띠 내비는 그대로 —
					// 빠지면 Borderland · Ironpass · Theater의 AI가 흙길로 못 다닌다. 밭 사이 갈래 자국(`road=` 없는 Patch)은 길이 아니다(내비 무게)
					|| (Shape.Kind == ELBShapeKind::Patch && Shape.Props.Contains(TEXT("road")))))
			{
				// `nav=off` — 거점 사이 먼 길(32km 전역은 길 띠만 2,300ha였다 — 판 중 생성이 판 내내 50ms). 무리는 길 밖을 통계로 행군한다
				// 길 띠 — 길 폭 양옆 10m(길가 엄폐 · 차가 비켜 설 자리 — 15m였을 때 8km 맵 내비가 무거웠다).
				const bool bAlongX = Shape.Size.X >= Shape.Size.Y;
				const FVector2D Size = bAlongX ? FVector2D(Shape.Size.X, Shape.Size.Y + 20.0) : FVector2D(Shape.Size.X + 20.0, Shape.Size.Y);
				AddBounds(Shape.Center, Size, Shape.Yaw);
				++Zones;
			}
		}
		if (Zones == 0)
		{
			/**
			 * **울타리가 있으면 울타리 안쪽 면까지만.** 경계는 맵 크기 + 양쪽 1m라 울타리(가장자리에 두께 0.4m) 바깥에 0.8m 띠가 남아 거기에도 내비가 깔렸다 —
			 * 본진과 안 이어진 섬인데 엄폐 · 위치 고르기가 "벽 뒤 자리"로 골라, 병사가 울타리 앞에서 20초 넘게 맴돌았다(Downtown, 목표 y 70.8m · 길 있음 0, 2026-10-19).
			 * `AddBounds`는 크기에 2m를 더하므로 울타리 두께 + 2m를 뺀다
			 */
			const FVector2D Inner = Spec.WallHeight > 0.0 ? Spec.Size - FVector2D(Spec.WallThickness + 2.0, Spec.WallThickness + 2.0) : Spec.Size;
			AddBounds(FVector2D::ZeroVector, Inner, 0.0);
		}
		UE_LOG(LogLevelBuilder, Log, TEXT("%s 내비 경계 %d개(%s)"), *Spec.Name, FMath::Max(1, Zones), Zones > 0 ? TEXT("구역 · 길") : TEXT("맵 전체"));
	}
}

ALevelBuilderInstance::ALevelBuilderInstance()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	// 벽은 손님이 어디 있든 있어야 한다.
	bAlwaysRelevant = true;
	SetReplicateMovement(false);
	/**
	 * **리플레이에서 넘겨도 지우고 다시 세우지 않는다**(대기열 913 — 사용자 "리플레이볼때 시간을 뒤로 넘기면 맵 바닥이 사라짐"). 엔진은 레벨에 놓인
	 * 복제 액터를 체크포인트를 읽을 때마다 지우고 **아키타입(= 클래스 기본값)**으로 다시 세운다 — 복제되지 않는 `SpecName` · `GroundLandscape`가
	 * 비어, 손으로 다듬은 랜드스케이프 위에 스펙 지형(조각 15개)을 새로 지었고 사진기가 그 밑에 들어가 화면이 까맸다(Valley 시험 `maprewind`).
	 * 넘길 때마다 맵 전체를 다시 지어 1 ~ 2초 멈추기도 했다. 이 액터는 판 중에 모양이 바뀌지 않으니 넘겨도 그대로 두면 된다.
	 */
	bReplayRewindable = true;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	for (int32 Layer = 0; Layer < LBBuild::Count; ++Layer)
	{
		UInstancedStaticMeshComponent* Mesh = CreateDefaultSubobject<UInstancedStaticMeshComponent>(LBBuild::LayerNames[Layer]);
		Mesh->SetupAttachment(Root);
		Mesh->SetMobility(EComponentMobility::Movable);
		BlockLayers.Add(Mesh);
	}
}

void ALevelBuilderInstance::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALevelBuilderInstance, SpecText);
}

bool ALevelBuilderInstance::LoadSpecText(const FString& InSpecName, FString& OutText, FString& OutPath)
{
	const ULevelBuilderSettings* Settings = GetDefault<ULevelBuilderSettings>();
	OutPath = InSpecName;
	if (!InSpecName.EndsWith(TEXT(".lvl")))
	{
		OutPath = FPaths::Combine(FPaths::ProjectDir(), Settings->SpecDirectory, InSpecName + TEXT(".lvl"));
	}
	else if (FPaths::IsRelative(OutPath))
	{
		OutPath = FPaths::Combine(FPaths::ProjectDir(), OutPath);
	}
	return FFileHelper::LoadFileToString(OutText, *OutPath);
}

ALevelBuilderInstance* ALevelBuilderInstance::SpawnFromSpec(UWorld* World, const FString& InSpecName, FString& OutError)
{
	if (!World || World->GetNetMode() == NM_Client)
	{
		OutError = TEXT("서버만 세운다");
		return nullptr;
	}
	FString Text, Path;
	if (!LoadSpecText(InSpecName, Text, Path))
	{
		OutError = FString::Printf(TEXT("스펙 파일이 없다: %s"), *Path);
		return nullptr;
	}
	ALevelBuilderInstance* Instance = SpawnFromSpecText(World, InSpecName, Text, true, OutError);
	if (Instance)
	{
		UE_LOG(LogLevelBuilder, Log, TEXT("세웠다: %s (%s) — 물건 %d개"), *InSpecName, *Path, Instance->Spec.Shapes.Num());
	}
	return Instance;
}

ALevelBuilderInstance* ALevelBuilderInstance::SpawnFromSpecText(UWorld* World, const FString& InSpecName, const FString& Text, bool bNavigation, FString& OutError,
	const FLBTerrainOverlay* Overlay)
{
	if (!World || World->GetNetMode() == NM_Client)
	{
		OutError = TEXT("서버만 세운다");
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.bDeferConstruction = true;
	ALevelBuilderInstance* Instance = World->SpawnActor<ALevelBuilderInstance>(ALevelBuilderInstance::StaticClass(), FTransform::Identity, Params);
	if (!Instance)
	{
		OutError = TEXT("액터를 못 세웠다");
		return nullptr;
	}
	Instance->SpecName = InSpecName;
	Instance->SpecText = Text;
	// 편집 중(내비 끔)에는 `BeginPlay`의 "굳힌 맵도 내비" 길까지 막는다 — 붓질 · 크기 바꿀 때마다 내비를 굽으면 끊긴다
	Instance->bSkipNavigation = !bNavigation;
	// 덧칠은 짓기 **전에** — 게임 액터 · 소품이 덧칠한 땅 높이에 앉게
	if (Overlay)
	{
		Instance->TerrainOverlay = *Overlay;
		Instance->bOverlayFromCode = true;
	}
	Instance->FinishSpawning(FTransform::Identity);
	// 게임 액터를 지금 세운다 — BeginPlay까지 기다리면 게임 모드가 본진을 세는 순간에 아직 없다.
	Instance->SpawnGameplayActors();
	if (bNavigation && GetDefault<ULevelBuilderSettings>()->bBuildNavigation)
	{
		LBBuild::SetupNavigation(World, Instance->Spec);
	}
	for (const FString& Error : Instance->Errors)
	{
		UE_LOG(LogLevelBuilder, Warning, TEXT("%s: %s"), *InSpecName, *Error);
	}
	return Instance;
}

void ALevelBuilderInstance::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// 에디터에 놓고 이름만 적은 경우 — 파일에서 읽는다. 판 중(서버가 세운 것)에는 이미 글자가 있다.
	if (SpecText.IsEmpty() && !SpecName.IsEmpty())
	{
		FString Text, Path;
		if (LoadSpecText(SpecName, Text, Path))
		{
			SpecText = Text;
		}
	}
	ApplySpecText(SpecText);
}

void ALevelBuilderInstance::BeginPlay()
{
	Super::BeginPlay();
	/**
	 * **쿠킹한 게임에서는 여기서 세운다**(서버 · 손님 모두). 벽 · 바닥 · 숲은 구성 스크립트(`OnConstruction`)에서만 세우는데, 쿠킹한 맵을 불러올 때는
	 * 놓인 액터의 구성 스크립트가 다시 돌지 않는다 — 패키지 판에서 맵 대부분이 문 · 계단만 남고 땅 · 벽이 없었다(사용자 2026-09-30, `-CBNetTest=mapshot`
	 * 국경지대 사진). 스펙 글자는 맵에 저장돼 있다. 에디터 판은 이미 세웠으니(`bBuiltThisSession`) 두 번 안 세운다.
	 */
	if (!bBuiltThisSession && !SpecText.IsEmpty())
	{
		ApplySpecText(SpecText);
		UE_LOG(LogLevelBuilder, Log, TEXT("%s: 판이 시작할 때 저장된 스펙으로 세웠다(쿠킹한 맵)"), *SpecName);
	}
	/**
	 * **굳힌 맵도 지금 스펙 파일로**(서버) — 인스턴스는 굳힐 때의 스펙 글자를 레벨에 저장해 둔다. 그래서 파일을 고쳐도(훈련장의
	 * `dress=off`) 굳힌 맵은 예전 글자로 섰다. 판이 시작할 때 파일이 있고 다르면 파일이 이긴다(손님은 복제로 받는다). 패키지에는 파일이
	 * 없으니 저장된 글자 그대로.
	 */
	if (HasAuthority() && GetWorld() && GetWorld()->IsGameWorld() && !SpecName.IsEmpty())
	{
		FString Text, Path;
		if (LoadSpecText(SpecName, Text, Path) && !Text.Equals(SpecText))
		{
			SpecText = Text;
			ApplySpecText(SpecText);
			UE_LOG(LogLevelBuilder, Log, TEXT("%s: 저장된 스펙 글자가 파일과 달라 파일로 다시 세웠다"), *SpecName);
		}
	}
	// 레벨에 놓아 둔 것 — 서버가 판이 시작할 때 게임 액터를 세운다.
	if (HasAuthority() && bSpawnGameplayActors)
	{
		SpawnGameplayActors();
	}
	/**
	 * 레벨에 놓아 둔 인스턴스(스펙을 굳힌 `.umap`)도 내비가 있어야 AI가 걷는다. 게임 모드의 `?Level=` 길(`SpawnFromSpec`)만
	 * 내비를 세우던 동안, 굳힌 맵에서는 AI가 제자리에 서 있었다. 경계 볼륨이 이미 있는 맵(손으로 구운 내비)은 건드리지 않는다.
	 */
	UWorld* World = GetWorld();
	if (HasAuthority() && World && World->IsGameWorld() && GetDefault<ULevelBuilderSettings>()->bBuildNavigation && !bSkipNavigation
		&& !TActorIterator<ANavMeshBoundsVolume>(World))
	{
		LBBuild::SetupNavigation(World, Spec);
	}
}

void ALevelBuilderInstance::Destroyed()
{
	// 레벨에 굳혀 저장된 액터(`BakeGameplayActors`)는 목록에 없다 — 여기 있는 것은 이 인스턴스가 판 중 세운 것뿐
	for (AActor* Actor : SpawnedActors)
	{
		if (IsValid(Actor))
		{
			Actor->Destroy();
		}
	}
	SpawnedActors.Reset();
	Super::Destroyed();
}

void ALevelBuilderInstance::Reload()
{
	FString Text, Path;
	if (!SpecName.IsEmpty() && LoadSpecText(SpecName, Text, Path))
	{
		SpecText = Text;
		ApplySpecText(SpecText);
	}
}

void ALevelBuilderInstance::OnRep_SpecText()
{
	ApplySpecText(SpecText);
}

void ALevelBuilderInstance::ApplySpecText(const FString& Text)
{
	bBuiltThisSession = true;
	Errors.Reset();
	if (Text.IsEmpty())
	{
		Spec = FLBLevelSpec();
	}
	else
	{
		FLevelBuilderParser::Parse(Text, Spec, Errors);
	}
	LoadOverlayFromSpec();
	BuildGeometry();
}

void ALevelBuilderInstance::LoadOverlayFromSpec()
{
	if (bOverlayFromCode || Spec.TerrainOverlayFile.IsEmpty())
	{
		return;
	}
	// 스펙 파일이 있는 폴더 — 이름만이면 설정 폴더, `.lvl` 경로면 그 옆
	const ULevelBuilderSettings* Settings = GetDefault<ULevelBuilderSettings>();
	FString Dir = FPaths::Combine(FPaths::ProjectDir(), Settings->SpecDirectory);
	if (SpecName.EndsWith(TEXT(".lvl")))
	{
		Dir = FPaths::GetPath(FPaths::IsRelative(SpecName) ? FPaths::Combine(FPaths::ProjectDir(), SpecName) : SpecName);
	}
	IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	auto ReadPng = [&](const TCHAR* Suffix, int32 Depth, TArray64<uint8>& Out, int32& OutW, int32& OutH) -> bool
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *FPaths::Combine(Dir, Spec.TerrainOverlayFile + Suffix)))
		{
			return false;
		}
		const TSharedPtr<IImageWrapper> Png = Module.CreateImageWrapper(EImageFormat::PNG);
		if (!Png.IsValid() || !Png->SetCompressed(Bytes.GetData(), Bytes.Num()) || !Png->GetRaw(ERGBFormat::Gray, Depth, Out))
		{
			return false;
		}
		OutW = static_cast<int32>(Png->GetWidth());
		OutH = static_cast<int32>(Png->GetHeight());
		return true;
	};
	FLBTerrainOverlay Loaded;
	TArray64<uint8> Raw;
	int32 W = 0;
	int32 H = 0;
	if (ReadPng(TEXT(".height.png"), 16, Raw, W, H) && Raw.Num() == static_cast<int64>(W) * H * 2)
	{
		Loaded.NX = W;
		Loaded.NY = H;
		Loaded.HeightCm.SetNumUninitialized(W * H);
		const uint16* Values = reinterpret_cast<const uint16*>(Raw.GetData());
		for (int32 I = 0; I < W * H; ++I)
		{
			Loaded.HeightCm[I] = static_cast<float>(static_cast<int32>(Values[I]) - 32768);
		}
	}
	if (ReadPng(TEXT(".paint.png"), 8, Raw, W, H) && Raw.Num() == static_cast<int64>(W) * H && (Loaded.NX == 0 || (Loaded.NX == W && Loaded.NY == H)))
	{
		Loaded.NX = W;
		Loaded.NY = H;
		Loaded.Paint.SetNumUninitialized(W * H);
		FMemory::Memcpy(Loaded.Paint.GetData(), Raw.GetData(), W * H);
	}
	Loaded.PaintMaterials = Spec.TerrainOverlayMaterials;
	if (!Loaded.IsEmpty())
	{
		TerrainOverlay = Loaded;
		// 굽기용 — 레벨에 저장되는 칸에 베낀다(쿠킹한 판에는 그림 파일이 없다)
		SavedOverlayNX = Loaded.NX;
		SavedOverlayNY = Loaded.NY;
		SavedOverlayHeightCm = Loaded.HeightCm;
		SavedOverlayPaint = Loaded.Paint;
		SavedOverlayMaterials = Loaded.PaintMaterials;
		return;
	}
	if (SavedOverlayNX > 1 && SavedOverlayNY > 1)
	{
		TerrainOverlay.NX = SavedOverlayNX;
		TerrainOverlay.NY = SavedOverlayNY;
		TerrainOverlay.HeightCm = SavedOverlayHeightCm;
		TerrainOverlay.Paint = SavedOverlayPaint;
		TerrainOverlay.PaintMaterials = SavedOverlayMaterials;
		return;
	}
	Errors.AddUnique(FString::Printf(TEXT("덧칠 그림 `%s.height.png`를 못 찾았다(%s)"), *Spec.TerrainOverlayFile, *Dir));
}

void ALevelBuilderInstance::ConfigureLayer(UInstancedStaticMeshComponent* Component, int32 Layer, FName MaterialName)
{
	const ULevelBuilderSettings* Settings = GetDefault<ULevelBuilderSettings>();
	Component->ClearInstances();
	Component->SetStaticMesh(Settings->BlockMesh.LoadSynchronous());
	Component->SetCollisionProfileName(Settings->CollisionProfile);
	for (const FName& Name : Settings->ExtraBlockChannels)
	{
		ECollisionChannel Channel;
		if (LBBuild::FindChannel(Name, Channel))
		{
			Component->SetCollisionResponseToChannel(Channel, ECR_Block);
		}
	}
	/**
	 * **보이지 않는 층** — 꾸미기가 소품으로 덮은 엄폐 상자. 충돌(몸 · 총알 · 시야 · AI 엄폐)은 상자 그대로 남기고 그림만 끈다 — 소품의
	 * 모양(모래주머니의 둥근 윗면)으로 충돌을 바꾸면 검사(`LB.Check`)와 판이 달라진다.
	 */
	// 장식은 부딪히지 않는다(걸음 · 총알 · 시야 · 내비 모두) — 5cm 창턱이 발을 걸면 안 된다.
	if (Layer == LBBuild::Trim)
	{
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCanEverAffectNavigation(false);
	}
	// 물리 재질은 보이지 않는 층에도 — 꾸미기가 덮은 엄폐 상자가 실제로 총알을 받는다(그 이름표의 표면, 없으면 층 기본 이름표의 것)
	{
		const FName PhysName = MaterialName == TEXT("__Hidden") && Settings->LayerMaterials.IsValidIndex(Layer) ? Settings->LayerMaterials[Layer] : MaterialName;
		UPhysicalMaterial* Phys = Settings->FindPhysicalMaterial(PhysName);
		if (!Phys && Settings->LayerMaterials.IsValidIndex(Layer))
		{
			Phys = Settings->FindPhysicalMaterial(Settings->LayerMaterials[Layer]);
		}
		if (Phys)
		{
			Component->SetPhysMaterialOverride(Phys);
		}
	}
	const bool bHiddenLayer = MaterialName == TEXT("__Hidden");
	Component->SetVisibility(!bHiddenLayer);
	Component->SetHiddenInGame(bHiddenLayer);
	Component->SetCastShadow(!bHiddenLayer);
	if (bHiddenLayer)
	{
		return;
	}
	// 이름표의 머티리얼이 있으면 그것을 그대로(그리드 머티리얼은 제 색이 있다), 없으면 기본 재질에 층 회색.
	if (UMaterialInterface* Named = Settings->FindMaterial(MaterialName))
	{
		Component->SetMaterial(0, Named);
		return;
	}
	if (!MaterialName.IsNone())
	{
		Errors.AddUnique(FString::Printf(TEXT("머티리얼 이름표에 `%s`가 없다(설정 Materials) — 회색으로 세운다"), *MaterialName.ToString()));
	}
	if (UMaterialInterface* Material = Settings->BlockMaterial.LoadSynchronous())
	{
		Component->SetMaterial(0, Material);
		if (UMaterialInstanceDynamic* Dynamic = Component->CreateAndSetMaterialInstanceDynamic(0))
		{
			const float Grey = LBBuild::LayerGrey[FMath::Clamp(Layer, 0, LBBuild::Count - 1)];
			Dynamic->SetVectorParameterValue(Settings->ColorParameter, FLinearColor(Grey, Grey, Grey * 1.05f));
		}
	}
}

UInstancedStaticMeshComponent* ALevelBuilderInstance::GetMaterialLayer(int32 Layer, FName MaterialName)
{
	const FString Key = FString::Printf(TEXT("%d:%s"), Layer, *MaterialName.ToString());
	const int32 Found = MaterialLayerKeys.IndexOfByKey(Key);
	if (Found != INDEX_NONE && MaterialLayers.IsValidIndex(Found) && MaterialLayers[Found])
	{
		return MaterialLayers[Found];
	}
	// 머티리얼마다 층 하나 — 인스턴스 메쉬는 부품 하나에 머티리얼 하나라서.
	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(this, *FString::Printf(TEXT("LB_%s_%d"), *MaterialName.ToString(), Layer), RF_Transient);
	/**
	 * **네트워크가 가리킬 수 있게**(`SetNetAddressable`) — 판 중에 만든 부품은 원래 이름으로 못 찾아 손님에게 "서 있는 땅"(이동 기반)을 보낼 때마다
	 * `SupportsObject … NOT Supported` 경고가 났다(멀티 괴롭히기 시험 2026-10-07, 5분에 240줄). 서버 · 손님이 같은 스펙으로 **같은 이름**을 세우므로 이름으로 맞는다.
	 */
	Component->SetNetAddressable();
	Component->SetupAttachment(GetRootComponent());
	Component->SetMobility(EComponentMobility::Movable);
	Component->RegisterComponent();
	ConfigureLayer(Component, Layer, MaterialName);
	MaterialLayers.Add(Component);
	MaterialLayerKeys.Add(Key);
	return Component;
}

void ALevelBuilderInstance::BuildGeometry()
{
	const ULevelBuilderSettings* Settings = GetDefault<ULevelBuilderSettings>();
	auto LayerDefault = [Settings](int32 Layer) { return Settings->LayerMaterials.IsValidIndex(Layer) ? Settings->LayerMaterials[Layer] : NAME_None; };
	for (int32 Layer = 0; Layer < BlockLayers.Num(); ++Layer)
	{
		if (BlockLayers[Layer])
		{
			ConfigureLayer(BlockLayers[Layer], Layer, Layer == LBBuild::Floor && !Spec.FloorMaterial.IsNone() ? Spec.FloorMaterial : LayerDefault(Layer));
		}
	}
	for (UInstancedStaticMeshComponent* Component : MaterialLayers)
	{
		if (Component)
		{
			Component->ClearInstances();
		}
	}
	if (Spec.Shapes.Num() == 0 && Spec.Name.IsEmpty())
	{
		return;
	}
	// 바닥 — 두께를 두는 이유: 얇은 판은 빠르게 구르거나 떨어질 때 뚫고 내려간다.
	BuildTerrain();
	BuildOutskirts();
	// 손으로 다듬는 땅이 바닥이다 — 바닥 상자를 또 깔면 랜드스케이프를 깎아도 상자가 가린다
	if (Spec.bFloor && !Spec.bTerrain && !GroundLandscape && BlockLayers.IsValidIndex(LBBuild::Floor))
	{
		FLBShape Floor;
		Floor.Center = FVector2D::ZeroVector;
		Floor.Size = FVector(Spec.Size.X, Spec.Size.Y, 0.4);
		Floor.Z = -0.4;
		BlockLayers[LBBuild::Floor]->AddInstance(LBBuild::BoxTransform(Floor));
	}
	for (const FLBShape& Shape : Spec.Shapes)
	{
		const int32 Layer = LBBuild::LayerOf(Shape.Kind);
		if (Layer == LBBuild::Trim)
		{
			// 장식 — 재질마다 부딪히지 않는 층(`ConfigureLayer`가 끈다).
			GetMaterialLayer(Layer, Settings->VerticalMaterial(Shape.Material))->AddInstance(LBBuild::BoxTransform(Shape));
			continue;
		}
		if (Shape.Kind == ELBShapeKind::Clear && Shape.ActorKind == TEXT("Footprint"))
		{
			BuildFoundation(Shape);
			continue;
		}
		if (!BlockLayers.IsValidIndex(Layer))
		{
			continue;
		}
		// 서 있는 면(판 말고)은 바닥 그림 이름을 제 재질로(`Sand` → 흙벽돌).
		const FName Material = Layer == LBBuild::Platform ? Shape.Material : Settings->VerticalMaterial(Shape.Material);
		UInstancedStaticMeshComponent* Target = WillDressCover(Shape) || Shape.bInvisible ? GetMaterialLayer(Layer, TEXT("__Hidden"))
			: Material.IsNone() || Material == LayerDefault(Layer) ? BlockLayers[Layer].Get() : GetMaterialLayer(Layer, Material);
		FTransform Box = LBBuild::BoxTransform(Shape);
		if (Shape.bGround)
		{
			// 땅을 안 눌렀으니 상자를 땅으로 올린다(덮는 소품은 `BuildProps`가 제 자리 땅 높이에 따로 앉힌다)
			Box.AddToTranslation(FVector(0.0, 0.0, GetTerrainHeight(FVector2D(Shape.Center.X * 100.0, Shape.Center.Y * 100.0))));
		}
		Target->AddInstance(Box);
	}
	/**
	 * **내비에 다시 알린다.** 층은 비어 있을 때(생성 직후) 내비 옥트리에 등록되는데, 경계가 비어 있어 **무시된다**
	 * (`FNavigationOctree::AddNode: Empty bounds`). 인스턴스를 다 넣은 뒤 다시 알리지 않으면 벽이 내비메시를 안 깎아
	 * AI가 벽을 통과하는 길을 받는다.
	 */
	BuildProps();
	BuildInteriorLights();
	TArray<UInstancedStaticMeshComponent*> AllLayers(BlockLayers);
	AllLayers.Append(MaterialLayers);
	AllLayers.Append(PropLayers);
	for (UInstancedStaticMeshComponent* Component : AllLayers)
	{
		if (Component && Component->IsRegistered())
		{
			Component->UpdateBounds();
			FNavigationSystem::UpdateComponentData(*Component);
		}
	}
}

void ALevelBuilderInstance::SpawnGameplayActors()
{
	UWorld* World = GetWorld();
	if (bGameplaySpawned || !World || World->GetNetMode() == NM_Client || !World->IsGameWorld())
	{
		return;
	}
	bGameplaySpawned = true;
	SpawnGameplayActorsInternal(false);
}

int32 ALevelBuilderInstance::BakeGameplayActors()
{
	UWorld* World = GetWorld();
	if (!World || World->IsGameWorld())
	{
		UE_LOG(LogLevelBuilder, Warning, TEXT("굳히기는 에디터 레벨에서만 — 판 중에는 BeginPlay가 세운다"));
		return 0;
	}
	Modify();
	// 굳힌 뒤에는 판이 시작할 때 또 세우면 둘이 된다.
	bSpawnGameplayActors = false;
	const int32 Count = SpawnGameplayActorsInternal(true);
	UE_LOG(LogLevelBuilder, Log, TEXT("굳혔다: %s — 게임 액터 %d개"), *SpecName, Count);
	return Count;
}

int32 ALevelBuilderInstance::SpawnGameplayActorsInternal(bool bIntoLevel)
{
	UWorld* World = GetWorld();
	int32 Count = 0;
	const ULevelBuilderSettings* Settings = GetDefault<ULevelBuilderSettings>();
	for (const FLBShape& Shape : Spec.Shapes)
	{
		if (Shape.Kind != ELBShapeKind::Actor)
		{
			continue;
		}
		const FLBKindMapping* Mapping = Settings->FindKind(Shape.ActorKind);
		UClass* Class = Mapping ? Mapping->ActorClass.LoadSynchronous() : nullptr;
		if (!Class && Mapping && !Mapping->FallbackClass.IsNull())
		{
			Class = Mapping->FallbackClass.LoadSynchronous();
		}
		if (!Class)
		{
			const FString Error = FString::Printf(TEXT("%d째 줄: `%s`를 세울 클래스가 설정(Kinds)에 없다"), Shape.Line, *Shape.ActorKind.ToString());
			Errors.Add(Error);
			UE_LOG(LogLevelBuilder, Warning, TEXT("%s"), *Error);
			continue;
		}
		const FTransform Transform(FRotator(0.0, Shape.Yaw, 0.0),
			FVector(Shape.Center.X * 100.0, Shape.Center.Y * 100.0, Shape.Z * 100.0 + Mapping->ZOffset
				+ (Shape.bAbsoluteZ ? 0.f : GetTerrainHeight(FVector2D(Shape.Center.X * 100.0, Shape.Center.Y * 100.0)))));
		AActor* Actor = World->SpawnActorDeferred<AActor>(Class, Transform, bIntoLevel ? nullptr : this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Actor)
		{
			continue;
		}
		// 값은 FinishSpawning **전에** — 액터가 BeginPlay에서 팀 · 반경을 읽고 등록한다.
		if (!Mapping->TeamProperty.IsNone() && Shape.Team != INDEX_NONE)
		{
			LBBuild::SetProperty(Actor, Mapping->TeamProperty, FString::FromInt(Shape.Team));
		}
		if (!Mapping->NameProperty.IsNone() && !Shape.Name.IsEmpty())
		{
			LBBuild::SetProperty(Actor, Mapping->NameProperty, Shape.Name);
		}
		if (!Mapping->RadiusProperty.IsNone() && Shape.Radius > 0.0)
		{
			LBBuild::SetRadius(Actor, Mapping->RadiusProperty, Shape.Radius);
		}
		for (const TPair<FString, FString>& Prop : Shape.Props)
		{
			if (!LBBuild::SetProperty(Actor, FName(*Prop.Key), Prop.Value))
			{
				Errors.Add(FString::Printf(TEXT("%d째 줄: `%s`에 `%s` 속성이 없다"), Shape.Line, *Class->GetName(), *Prop.Key));
			}
		}
		Actor->FinishSpawning(Transform);
		++Count;
		if (!bIntoLevel)
		{
			SpawnedActors.Add(Actor);
			continue;
		}
#if WITH_EDITOR
		// 아웃라이너에서 스펙의 어느 줄인지 알아보게 — `Base 0` · `Objective A` · `Tank (37)`.
		const FString Label = !Shape.Name.IsEmpty() ? FString::Printf(TEXT("%s %s"), *Shape.ActorKind.ToString(), *Shape.Name)
			: Shape.Team != INDEX_NONE ? FString::Printf(TEXT("%s %d"), *Shape.ActorKind.ToString(), Shape.Team)
			: FString::Printf(TEXT("%s (%d)"), *Shape.ActorKind.ToString(), Shape.Line);
		Actor->SetActorLabel(Label);
		Actor->SetFolderPath(*FString::Printf(TEXT("LevelBuilder/%s"), *Shape.ActorKind.ToString()));
#endif
	}
	return Count;
}

// ============================================================================ 섬

namespace LBIsland
{
	/** 기슭 너비(m) — 바다 바닥에서 물 위까지. 짧으면 벽처럼 서서 상륙정이 못 대고 병사가 못 올라간다. */
	double Shore(const FLBShape& Island)
	{
		const FString* Value = Island.Props.Find(TEXT("shore"));
		return FMath::Clamp(Value ? FCString::Atod(**Value) : 40.0, 8.0, 200.0);
	}

	/**
	 * **섬 안쪽 정도**(0 = 바다, 1 = 뭍) — `size()`가 **마른 땅**(솟은 높이 그대로인 곳)이고 기슭은 그 바깥으로 `shore` m. 기슭을 크기 안쪽에 두었더니
	 * 작은 섬(140m)은 한가운데만 다 솟고 나머지가 비탈이라 숲이 0그루 · 건물 밑이 비었다(첫 시험). 가장자리는 잡음으로 흔든다(둥근 접시면 사람이 만든 땅이다).
	 * 지형 높이 · 흩기(나무가 섬에 서나)가 같은 식을 써야 섬 기슭에 나무가 물에 잠기지 않는다.
	 */
	double Mask(const FLBShape& Island, const FVector2D& P)
	{
		const FVector2D Local = (P - Island.Center).GetRotated(-Island.Yaw);
		const double HalfX = FMath::Max(1.0, Island.Size.X * 0.5);
		const double HalfY = FMath::Max(1.0, Island.Size.Y * 0.5);
		const double D = FVector2D(Local.X / HalfX, Local.Y / HalfY).Size();
		const double ShoreFrac = FMath::Clamp(Shore(Island) / FMath::Min(HalfX, HalfY), 0.05, 2.0);
		if (D >= 1.0 + ShoreFrac + 0.1)
		{
			return 0.0;
		}
		// 흔들림은 기슭 쪽으로만(안쪽 마른 땅이 깎이면 건물 밑이 빈다)
		const double Wobble = 0.08 * FMath::Max(0.0, FMath::PerlinNoise2D(FVector2D(P.X / 90.0 + Island.Center.X * 0.013, P.Y / 90.0 - Island.Center.Y * 0.011)) + 0.5);
		return 1.0 - FMath::SmoothStep(1.0, 1.0 + ShoreFrac, D - Wobble + 0.04);
	}

	double MaxMask(const TArray<const FLBShape*>& Islands, const FVector2D& P)
	{
		double Best = 0.0;
		for (const FLBShape* Island : Islands)
		{
			Best = FMath::Max(Best, Mask(*Island, P));
		}
		return Best;
	}
}

// ============================================================================ 소품 · 꾸미기

namespace LBDress
{
	/** 소품 한 개(월드 cm). */
	struct FItem
	{
		FName Prop;
		FTransform Transform;
	};

	/** 걸리는 것 — 땅 위 모양의 네모(돌려 놓인) 또는 둥근 금지 구역. */
	struct FObstacle
	{
		FVector2D Center;
		FVector2D HalfSize;
		double Yaw = 0.0;
		double ZMin = 0.0;
		double ZMax = 0.0;
		double Radius = 0.0;
		int32 ShapeIndex = INDEX_NONE;
	};

	/**
	 * **판 곳(`dig` — 깊은 물) 안인가**(미터, 네모 + `Margin`). 흩뿌리는 나무 · 덤불 · 바위는 여기를 비운다 — 해안 맵에서 바다 밑 판 바닥에 숲이
	 * 그대로 서 있어 물 너머로 나무가 비쳤다(구축함 시험 사진). 모양 목록(`Obstacles`)에는 액터의 발자국이 없어 따로 본다.
	 */
	bool InDug(const TArray<const FLBShape*>& Diggers, const FVector2D& Point, double Margin)
	{
		// 섬이 이긴다 — 바다(판 곳) 안에 다시 올린 땅. 물가 쪽(뭍 정도 0.6 밑)은 여전히 비운다(기슭 나무가 물에 잠긴다).
		for (const FLBShape* ShapePtr : Diggers)
		{
			if (ShapePtr->Kind == ELBShapeKind::Island && LBIsland::Mask(*ShapePtr, Point) > 0.6)
			{
				return false;
			}
		}
		for (const FLBShape* ShapePtr : Diggers)
		{
			const FLBShape& Shape = *ShapePtr;
			if (Shape.Kind == ELBShapeKind::Island)
			{
				continue;
			}
			const bool bRect = Shape.Kind == ELBShapeKind::Actor && Shape.Props.Contains(TEXT("Width")) && Shape.Props.Contains(TEXT("Length"));
			const double HalfW = (bRect ? FCString::Atod(*Shape.Props[TEXT("Width")]) : Shape.Size.X) * 0.5 + Margin;
			const double HalfL = (bRect ? FCString::Atod(*Shape.Props[TEXT("Length")]) : Shape.Size.Y) * 0.5 + Margin;
			const FVector2D Local = (Point - Shape.Center).GetRotated(-Shape.Yaw);
			if (FMath::Abs(Local.X) < HalfW && FMath::Abs(Local.Y) < HalfL)
			{
				return true;
			}
		}
		return false;
	}

	/** 원(가운데 · 반지름, 미터)이 걸리는 것 하나와 겹치나 — 높이 `Z ~ Z + 1.5m` 안의 것만. */
	bool BlockedBy(const FObstacle& O, const FVector2D& Point, double Radius, double Z, int32 IgnoreShape)
	{
		if (O.ShapeIndex != INDEX_NONE && O.ShapeIndex == IgnoreShape)
		{
			return false;
		}
		if (O.ZMax < Z + 0.05 || O.ZMin > Z + 1.5)
		{
			return false;
		}
		if (O.Radius > 0.0)
		{
			return FVector2D::Distance(O.Center, Point) < O.Radius + Radius;
		}
		// 네모의 제 축으로 옮겨 가장 가까운 점까지.
		const double Rad = FMath::DegreesToRadians(-O.Yaw);
		const FVector2D D = Point - O.Center;
		const FVector2D Local(D.X * FMath::Cos(Rad) - D.Y * FMath::Sin(Rad), D.X * FMath::Sin(Rad) + D.Y * FMath::Cos(Rad));
		const FVector2D Clamped(FMath::Clamp(Local.X, -O.HalfSize.X, O.HalfSize.X), FMath::Clamp(Local.Y, -O.HalfSize.Y, O.HalfSize.Y));
		return FVector2D::Distance(Local, Clamped) < Radius;
	}

	/**
	 * **걸리는 것 목록 + 칸 통(64m)** — 소품 한 개를 놓을 때마다 목록 전부를 훑었다. 8km 맵(모양 수백 · 나무 8천)까지는 견뎠지만 32km 맵은
	 * 건물 수백 채의 벽 · 판이 수만 개, 흩는 나무가 수만 그루라 판이 열리는 데 몇 분이 걸린다(2026-11-02). 넣을 때 경계가 닿는 칸마다 번호를 적고,
	 * 물을 때는 제 둘레 칸의 것만 본다. 답은 예전 훑기와 같다.
	 */
	struct FObstacleSet
	{
		static constexpr double CellM = 64.0;
		TArray<FObstacle> Items;
		TMap<FIntPoint, TArray<int32>> Cells;

		int32 Num() const { return Items.Num(); }

		void Add(const FObstacle& O)
		{
			const int32 Index = Items.Add(O);
			const double Extent = O.Radius > 0.0 ? O.Radius : O.HalfSize.Size();
			const int32 X0 = FMath::FloorToInt((O.Center.X - Extent) / CellM);
			const int32 X1 = FMath::FloorToInt((O.Center.X + Extent) / CellM);
			const int32 Y0 = FMath::FloorToInt((O.Center.Y - Extent) / CellM);
			const int32 Y1 = FMath::FloorToInt((O.Center.Y + Extent) / CellM);
			for (int32 Y = Y0; Y <= Y1; ++Y)
			{
				for (int32 X = X0; X <= X1; ++X)
				{
					Cells.FindOrAdd(FIntPoint(X, Y)).Add(Index);
				}
			}
		}
	};

	bool Blocked(const FObstacleSet& Set, const FVector2D& Point, double Radius, double Z, int32 IgnoreShape)
	{
		const int32 X0 = FMath::FloorToInt((Point.X - Radius) / FObstacleSet::CellM);
		const int32 X1 = FMath::FloorToInt((Point.X + Radius) / FObstacleSet::CellM);
		const int32 Y0 = FMath::FloorToInt((Point.Y - Radius) / FObstacleSet::CellM);
		const int32 Y1 = FMath::FloorToInt((Point.Y + Radius) / FObstacleSet::CellM);
		for (int32 Y = Y0; Y <= Y1; ++Y)
		{
			for (int32 X = X0; X <= X1; ++X)
			{
				if (const TArray<int32>* Cell = Set.Cells.Find(FIntPoint(X, Y)))
				{
					for (const int32 Index : *Cell)
					{
						if (BlockedBy(Set.Items[Index], Point, Radius, Z, IgnoreShape))
						{
							return true;
						}
					}
				}
			}
		}
		return false;
	}

	/** 대칭의 짝 — 스펙의 `MirrorOf`와 같은 규칙(자리 · 방향만). */
	FItem Mirror(const FItem& Item, const FString& Mode)
	{
		FItem Out = Item;
		FVector L = Item.Transform.GetLocation();
		FRotator R = Item.Transform.Rotator();
		if (Mode == TEXT("x"))
		{
			L.X = -L.X;
			R.Yaw = 180.0 - R.Yaw;
		}
		else if (Mode == TEXT("y"))
		{
			L.Y = -L.Y;
			R.Yaw = -R.Yaw;
		}
		else
		{
			L.X = -L.X;
			L.Y = -L.Y;
			R.Yaw += 180.0;
		}
		Out.Transform = FTransform(R, L, Item.Transform.GetScale3D());
		return Out;
	}

	/** 대칭축 위(짝이 제자리에 겹치는)인가. */
	bool OnAxis(const FVector2D& P, const FString& Mode, double Margin)
	{
		if (Mode == TEXT("x"))
		{
			return FMath::Abs(P.X) < Margin;
		}
		if (Mode == TEXT("y"))
		{
			return FMath::Abs(P.Y) < Margin;
		}
		return P.Size() < Margin;
	}

	/** 뽑는 쪽(대칭이면 반만) — 짝이 반대쪽에 선다. */
	bool OnSourceHalf(const FVector2D& P, const FString& Mode)
	{
		if (Mode == TEXT("x"))
		{
			return P.X < 0.0;
		}
		if (Mode == TEXT("y"))
		{
			return P.Y < 0.0;
		}
		if (Mode == TEXT("point"))
		{
			return P.X < 0.0 || (P.X == 0.0 && P.Y < 0.0);
		}
		return true;
	}

	/** 스펙 모양의 제 축(길이 방향 단위 벡터 · 옆 단위 벡터). */
	void Axes(double Yaw, FVector2D& Along, FVector2D& Side)
	{
		const double Rad = FMath::DegreesToRadians(Yaw);
		Along = FVector2D(FMath::Cos(Rad), FMath::Sin(Rad));
		Side = FVector2D(-Along.Y, Along.X);
	}
}

UInstancedStaticMeshComponent* ALevelBuilderInstance::GetPropLayer(FName PropName, FIntPoint Chunk)
{
	const FName Key(*FString::Printf(TEXT("%s@%d_%d"), *PropName.ToString(), Chunk.X, Chunk.Y));
	const int32 Found = PropLayerNames.IndexOfByKey(Key);
	if (Found != INDEX_NONE && PropLayers.IsValidIndex(Found) && PropLayers[Found])
	{
		return PropLayers[Found];
	}
	const ULevelBuilderSettings* Settings = GetDefault<ULevelBuilderSettings>();
	const FLBPropMapping* Mapping = Settings->FindProp(PropName);
	UStaticMesh* Mesh = Mapping ? Mapping->Mesh.LoadSynchronous() : nullptr;
	if (!Mesh)
	{
		Errors.AddUnique(FString::Printf(TEXT("소품 `%s`가 설정(Props)에 없거나 메쉬가 없다"), *PropName.ToString()));
		return nullptr;
	}
	/**
	 * **계층 인스턴스(HISM)** — 묶음마다 화면 밖 · 먼 거리를 통째로 버린다. 일반 인스턴스(ISM)는 부품 경계(맵 전체)가 보이면 인스턴스를 **전부** GPU로
	 * 보내고 거리 컷은 정점 셰이더에서야 한다 — 8km 맵(소품 13만 개)에서 GPU가 한 프레임 640ms였다(2026-09-28, 내장 그래픽). 숲 도구(폴리지)가 이것을 쓰는 까닭.
	 */
	UInstancedStaticMeshComponent* Component = NewObject<UHierarchicalInstancedStaticMeshComponent>(this,
		*FString::Printf(TEXT("LBProp_%s_%d_%d"), *PropName.ToString(), Chunk.X + 1000, Chunk.Y + 1000), RF_Transient);
	Component->SetNetAddressable(); // 이름이 정해져 있어 손님도 같은 것을 찾는다(위 `LB_` 층과 같다)
	Component->SetupAttachment(GetRootComponent());
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetStaticMesh(Mesh);
	if (Mapping->bCollision)
	{
		Component->SetCollisionProfileName(Settings->CollisionProfile);
		for (const FName& Name : Settings->ExtraBlockChannels)
		{
			ECollisionChannel Channel;
			if (LBBuild::FindChannel(Name, Channel))
			{
				Component->SetCollisionResponseToChannel(Channel, ECR_Block);
			}
		}
		if (!Mapping->bAffectNavigation)
		{
			Component->SetCanEverAffectNavigation(false);
		}
	}
	else
	{
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCanEverAffectNavigation(false);
	}
	Component->SetCastShadow(Mapping->bCastShadow);
	if (Mapping->CullDistance > 0.f)
	{
		Component->SetCullDistances(0, FMath::RoundToInt(Mapping->CullDistance));
	}
	Component->RegisterComponent();
	PropLayers.Add(Component);
	PropLayerNames.Add(Key);
	return Component;
}

bool ALevelBuilderInstance::WillDressCover(const FLBShape& Shape) const
{
	const ULevelBuilderSettings* Settings = GetDefault<ULevelBuilderSettings>();
	if (!Settings->bDress || !Spec.bDress)
	{
		return false;
	}
	if (Shape.Kind != ELBShapeKind::CoverLow && Shape.Kind != ELBShapeKind::CoverHigh)
	{
		return false;
	}
	const FLBCoverStyle* Style = Settings->FindCoverStyle(Shape.Material, Shape.Kind == ELBShapeKind::CoverHigh);
	return Style && Settings->FindProp(Style->Prop) != nullptr;
}

void ALevelBuilderInstance::BuildProps()
{
	for (UInstancedStaticMeshComponent* Component : PropLayers)
	{
		if (Component)
		{
			Component->ClearInstances();
		}
	}
	const ULevelBuilderSettings* Settings = GetDefault<ULevelBuilderSettings>();
	TArray<LBDress::FItem> Items;

	// 스펙에 적은 소품.
	for (const FLBShape& Shape : Spec.Shapes)
	{
		if (Shape.Kind == ELBShapeKind::Prop)
		{
			Items.Add({ Shape.ActorKind, FTransform(FRotator(0.0, Shape.Yaw, 0.0), FVector(Shape.Center.X * 100.0, Shape.Center.Y * 100.0, Shape.Z * 100.0), Shape.Size) });
		}
	}

	if (Settings->bDress && Spec.bDress)
	{
		auto Bounds = [Settings](FName Prop) -> FVector
		{
			const FLBPropMapping* Mapping = Settings->FindProp(Prop);
			const UStaticMesh* Mesh = Mapping ? Mapping->Mesh.LoadSynchronous() : nullptr;
			return Mesh ? FVector(Mesh->GetBoundingBox().GetSize()) / 100.0 : FVector::ZeroVector;
		};

		// 걸리는 것들 — 땅 위 모양 전부 + 본진 · 다른 게임 액터 둘레.
		LBDress::FObstacleSet Obstacles;
		// 판 곳(깊은 물)은 몇 개뿐 — 소품마다 모양 수만 개를 훑어 찾지 않게 먼저 추린다.
		TArray<const FLBShape*> Diggers;
		for (const FLBShape& Shape : Spec.Shapes)
		{
			// 섬도 같은 목록에 — `InDug`가 섬 안이면 판 곳이 아니라고 답한다
			// 판 땅 없이 깐 얕은 물(삼림 호수 `Actor Water … Depth=0.5`)도 — 호수 한가운데에 나무가 서 있었다(2026-11-16 사진)
			if (Shape.Dig > 0.0 || Shape.Kind == ELBShapeKind::Island
				|| (Shape.Kind == ELBShapeKind::Actor && Shape.ActorKind == FName(TEXT("Water"))))
			{
				Diggers.Add(&Shape);
			}
		}
		/**
		 * 윗층 벽 밑 잡동사니가 "밑에 바닥이 있나" 물을 판 · 덩어리 — 칸 통(64m)에. 벽 조각마다 모양 전부를 훑으면 건물 수백 채 맵에서 수억 번이었다.
		 */
		TMap<FIntPoint, TArray<int32>> GeometryCells;
		for (int32 Index = 0; Index < Spec.Shapes.Num(); ++Index)
		{
			const FLBShape& Shape = Spec.Shapes[Index];
			if (!Shape.IsGeometry() || Shape.Top() < 0.05)
			{
				continue;
			}
			const double Extent = FVector2D(Shape.Size.X, Shape.Size.Y).Size() * 0.5;
			for (int32 Y = FMath::FloorToInt((Shape.Center.Y - Extent) / 64.0); Y <= FMath::FloorToInt((Shape.Center.Y + Extent) / 64.0); ++Y)
			{
				for (int32 X = FMath::FloorToInt((Shape.Center.X - Extent) / 64.0); X <= FMath::FloorToInt((Shape.Center.X + Extent) / 64.0); ++X)
				{
					GeometryCells.FindOrAdd(FIntPoint(X, Y)).Add(Index);
				}
			}
		}
		for (int32 Index = 0; Index < Spec.Shapes.Num(); ++Index)
		{
			const FLBShape& Shape = Spec.Shapes[Index];
			LBDress::FObstacle O;
			O.Center = Shape.Center;
			O.ShapeIndex = Index;
			if (Shape.IsGeometry())
			{
				O.HalfSize = FVector2D(Shape.Size.X, Shape.Size.Y) * 0.5;
				O.Yaw = Shape.Yaw;
				O.ZMin = Shape.Z;
				O.ZMax = Shape.Top();
			}
			else if (Shape.Kind == ELBShapeKind::Actor)
			{
				// 본진은 나오는 자리가 막히면 안 된다. 거점은 괜찮다(오히려 엄폐). 탈것 · 거치 무기 · 문 둘레는 비운다.
				if (Shape.ActorKind == TEXT("Objective"))
				{
					continue;
				}
				O.Radius = Shape.ActorKind == TEXT("Base") ? Shape.Radius + 6.0 : (Shape.ActorKind == TEXT("Door") ? 1.6 : 5.0);
				O.ZMin = Shape.Z - 1.0;
				O.ZMax = Shape.Z + 3.0;
			}
			else if (Shape.Kind == ELBShapeKind::Prop)
			{
				// 스펙 소품 · 실내 가구 — 벽 밑 잡동사니 · 빈 땅 나무가 그 위에 겹쳐 서지 않게(드럼통이 침대를 뚫고 섰다).
				O.Radius = 0.9;
				O.ZMin = Shape.Z;
				O.ZMax = Shape.Z + 1.5;
			}
			else if (Shape.Kind == ELBShapeKind::Clear)
			{
				// 건물이 비워 둔 칸(문 앞뒤 · 계단 복도) — 계단 위 · 층계참에 드럼통이 서서 못 올라갔다(203). 높이 칸이 층 전부라 윗층 벽 밑 잡동사니도 걸린다
				O.HalfSize = FVector2D(Shape.Size.X, Shape.Size.Y) * 0.5;
				O.Yaw = Shape.Yaw;
				O.ZMin = Shape.Z;
				O.ZMax = Shape.Top();
			}
			else
			{
				continue;
			}
			Obstacles.Add(O);
		}

		const FString Mode = Spec.Mirror;
		const double HalfX = Spec.Size.X * 0.5;
		const double HalfY = Spec.Size.Y * 0.5;
		auto IsPerimeter = [&](const FLBShape& Shape)
		{
			return Shape.Kind == ELBShapeKind::Wall && Shape.Z <= 0.01
				&& (FMath::Abs(FMath::Abs(Shape.Center.X) - HalfX) < 0.5 || FMath::Abs(FMath::Abs(Shape.Center.Y) - HalfY) < 0.5);
		};
		// 한쪽에서 뽑은 것은 대칭이면 짝도 — 거울 짝이 없는 모양(대칭에서 뺀 것)은 그대로.
		auto Emit = [&](const LBDress::FItem& Item, bool bMirrorToo)
		{
			Items.Add(Item);
			if (bMirrorToo && !Mode.IsEmpty())
			{
				Items.Add(LBDress::Mirror(Item, Mode));
			}
		};
		auto Seed = [](const FLBShape& Shape, int32 Salt)
		{
			return static_cast<int32>(HashCombine(HashCombine(GetTypeHash(Shape.Line), GetTypeHash(FMath::RoundToInt(Shape.Center.X * 10.0))),
				HashCombine(GetTypeHash(FMath::RoundToInt(Shape.Center.Y * 10.0)), GetTypeHash(Salt))));
		};

		for (int32 Index = 0; Index < Spec.Shapes.Num(); ++Index)
		{
			const FLBShape& Shape = Spec.Shapes[Index];
			// 대칭으로 생긴 모양은 원본이 짝을 놓는다(같은 씨앗을 두 번 쓰면 양쪽이 조금 달라진다 — 거울로 놓아야 같다).
			if (Shape.bMirrored)
			{
				continue;
			}
			const bool bMirrorToo = !Shape.bNoMirror && !IsPerimeter(Shape);
			FVector2D Along, Side;
			LBDress::Axes(Shape.Yaw, Along, Side);

			// ---- 엄폐 덮기 — 머티리얼이 뜻(규칙 `CoverStyles`): 이어 붙이기(모래주머니 · 울타리 · 돌담 · 산울타리) · 칸 채우기(방벽) · 하나(과수원 나무).
			if (WillDressCover(Shape))
			{
				const FLBCoverStyle* Style = Settings->FindCoverStyle(Shape.Material, Shape.Kind == ELBShapeKind::CoverHigh);
				FRandomStream Random(Seed(Shape, 1));
				if (!Style->SquareProp.IsNone() && FMath::Max(Shape.Size.X, Shape.Size.Y) <= 1.6 && Settings->FindProp(Style->SquareProp))
				{
					const double Scale = Random.FRandRange(0.9, 1.15);
					Emit({ Style->SquareProp, FTransform(FRotator(0.0, Random.FRandRange(0.0, 360.0), 0.0), FVector(Shape.Center.X * 100.0, Shape.Center.Y * 100.0, Shape.Z * 100.0), FVector(Scale)) }, bMirrorToo);
					continue;
				}
				if (Style->Fit != TEXT("Grid"))
				{
					const FName Prop = Style->Prop;
					const FVector B = Bounds(Prop);
					const bool bAlongX = Shape.Size.X >= Shape.Size.Y;
					const double Length = bAlongX ? Shape.Size.X : Shape.Size.Y;
					const double Depth = bAlongX ? Shape.Size.Y : Shape.Size.X;
					const double Yaw = Shape.Yaw + (bAlongX ? 0.0 : 90.0);
					FVector2D Dir, Normal;
					LBDress::Axes(Yaw, Dir, Normal);
					const int32 Count = FMath::Max(1, FMath::RoundToInt(Length / FMath::Max(0.3, B.X)));
					const double Segment = Length / Count;
					for (int32 I = 0; I < Count; ++I)
					{
						const FVector2D P = Shape.Center + Dir * (-Length * 0.5 + Segment * (I + 0.5));
						const FVector Scale(Segment / FMath::Max(0.01, B.X), Depth / FMath::Max(0.01, B.Y), Shape.Size.Z / FMath::Max(0.01, B.Z));
						Emit({ Prop, FTransform(FRotator(0.0, Yaw, 0.0), FVector(P.X * 100.0, P.Y * 100.0, Shape.Z * 100.0), Scale) }, bMirrorToo);
					}
				}
				else
				{
					// 방벽 — 소품 크기 칸으로 채운다.
					const FName Prop = Style->Prop;
					const FVector B = Bounds(Prop);
					if (B.IsNearlyZero())
					{
						continue;
					}
					const int32 NX = FMath::Max(1, FMath::RoundToInt(Shape.Size.X / B.X));
					const int32 NY = FMath::Max(1, FMath::RoundToInt(Shape.Size.Y / B.Y));
					const int32 NZ = FMath::Max(1, FMath::RoundToInt(Shape.Size.Z / B.Z));
					const FVector Cell(Shape.Size.X / NX, Shape.Size.Y / NY, Shape.Size.Z / NZ);
					for (int32 X = 0; X < NX; ++X)
					{
						for (int32 Y = 0; Y < NY; ++Y)
						{
							for (int32 Z = 0; Z < NZ; ++Z)
							{
								const FVector2D P = Shape.Center + Along * (-Shape.Size.X * 0.5 + Cell.X * (X + 0.5)) + Side * (-Shape.Size.Y * 0.5 + Cell.Y * (Y + 0.5));
								const FVector Scale(Cell.X / B.X, Cell.Y / B.Y, Cell.Z / B.Z);
								Emit({ Prop, FTransform(FRotator(0.0, Shape.Yaw, 0.0), FVector(P.X * 100.0, P.Y * 100.0, (Shape.Z + Cell.Z * Z) * 100.0), Scale) }, bMirrorToo);
							}
						}
					}
				}
				continue;
			}

			// ---- 벽 밑 잡동사니 — 길이 4m 넘고 사람 키보다 높은 벽. 문 구멍(벽 조각 끝)에서 1.5m는 비운다.
			if (Shape.Kind == ELBShapeKind::Wall && Settings->ClutterProps.Num() > 0 && Shape.Size.Z >= 2.0)
			{
				const bool bAlongX = Shape.Size.X >= Shape.Size.Y;
				const double Length = bAlongX ? Shape.Size.X : Shape.Size.Y;
				const double Thick = bAlongX ? Shape.Size.Y : Shape.Size.X;
				if (Length < 4.0)
				{
					continue;
				}
				FVector2D Dir = bAlongX ? Along : Side;
				FVector2D Normal = bAlongX ? Side : Along;
				FRandomStream Random(Seed(Shape, 2));
				const double Every = Settings->ClutterEveryMeters;
				for (double T = -Length * 0.5 + 1.5 + Random.FRand() * Every * 0.5; T < Length * 0.5 - 1.5; T += Every * (0.7 + Random.FRand() * 0.6))
				{
					if (Random.FRand() > Settings->ClutterChance)
					{
						continue;
					}
					const FName Prop = Settings->ClutterProps[Random.RandRange(0, Settings->ClutterProps.Num() - 1)];
					const FVector B = Bounds(Prop);
					if (B.IsNearlyZero())
					{
						continue;
					}
					const double SideSign = Random.FRand() < 0.5 ? 1.0 : -1.0;
					const double Radius = FMath::Max(B.X, B.Y) * 0.5;
					const FVector2D P = Shape.Center + Dir * T + Normal * SideSign * (Thick * 0.5 + FMath::Min(B.X, B.Y) * 0.5 + 0.12);
					/**
					 * 윗층 벽(땅에 안 선 벽)은 **밑에 바닥이 있는 쪽에만** — 바깥쪽은 허공이고(그 높이에 떠서 섰다), 안쪽도 계단 구멍 위는 바닥이 없다(203).
					 * 바닥 = 윗면이 이 벽 밑동 높이인 판 · 덩어리.
					 */
					const TArray<int32>* UnderCell = GeometryCells.Find(FIntPoint(FMath::FloorToInt(P.X / 64.0), FMath::FloorToInt(P.Y / 64.0)));
					if (Shape.Z > 0.05 && !(UnderCell && UnderCell->ContainsByPredicate([this, &P, &Shape](int32 UnderIndex)
						{
							const FLBShape& Under = Spec.Shapes[UnderIndex];
							if (!Under.IsGeometry() || FMath::Abs(Under.Top() - Shape.Z) > 0.1)
							{
								return false;
							}
							const FVector2D L = (P - Under.Center).GetRotated(-Under.Yaw);
							return FMath::Abs(L.X) <= Under.Size.X * 0.5 && FMath::Abs(L.Y) <= Under.Size.Y * 0.5;
						})))
					{
						continue;
					}
					if (LBDress::Blocked(Obstacles, P, Radius * 0.9, Shape.Z, Index)
						|| FMath::Abs(P.X) > HalfX - 1.0 || FMath::Abs(P.Y) > HalfY - 1.0
						|| (bMirrorToo && !Mode.IsEmpty() && LBDress::OnAxis(P, Mode, Radius + 0.5)))
					{
						continue;
					}
					const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Normal.Y * SideSign, Normal.X * SideSign)) + Random.FRandRange(-15.0, 15.0);
					Emit({ Prop, FTransform(FRotator(0.0, Yaw, 0.0), FVector(P.X * 100.0, P.Y * 100.0, Shape.Z * 100.0)) }, bMirrorToo);
					Obstacles.Add({ P, FVector2D::ZeroVector, 0.0, Shape.Z, Shape.Z + B.Z, Radius, INDEX_NONE });
				}
			}
		}

		// ---- 울타리 안쪽 — 가운데에서 바깥으로 같은 간격(양쪽이 저절로 대칭).
		if (Settings->PerimeterProps.Num() > 0 && Spec.WallHeight > 0.0 && !Spec.bOpenBounds)
		{
			const double Every = Settings->PerimeterEveryMeters;
			const double Inset = Spec.WallThickness * 0.5 + 1.2;
			for (int32 SideIndex = 0; SideIndex < 4; ++SideIndex)
			{
				const bool bXWall = SideIndex < 2;
				const double Sign = (SideIndex % 2 == 0) ? 1.0 : -1.0;
				const double Half = bXWall ? HalfY : HalfX;
				for (int32 K = 0; K * Every < Half - 4.0; ++K)
				{
					for (const double Dir : { 1.0, -1.0 })
					{
						if (K == 0 && Dir < 0.0)
						{
							continue;
						}
						const double T = Dir * K * Every;
						const FVector2D P = bXWall ? FVector2D(Sign * (HalfX - Inset), T) : FVector2D(T, Sign * (HalfY - Inset));
						const FName Prop = Settings->PerimeterProps[K % Settings->PerimeterProps.Num()];
						if (LBDress::Blocked(Obstacles, P, 0.6, 0.0, INDEX_NONE))
						{
							continue;
						}
						// 가로등 팔은 안쪽으로.
						const double Yaw = bXWall ? (Sign > 0 ? 180.0 : 0.0) : (Sign > 0 ? 270.0 : 90.0);
						Items.Add({ Prop, FTransform(FRotator(0.0, Yaw, 0.0), FVector(P.X * 100.0, P.Y * 100.0, 0.0)) });
					}
				}
			}
		}

		// ---- 빈 땅의 나무 · 덤불 · 바위 — 바닥마다(`GroundSets`). 대칭이면 반쪽에서 뽑아 거울로.
		const FLBGroundSet* Ground = Settings->GroundSets.FindByPredicate([this](const FLBGroundSet& Set) { return Set.Floor == Spec.FloorMaterial; });
		if (Ground && Ground->Props.Num() > 0 && Ground->PerHectare > 0.f)
		{
			FRandomStream Random(static_cast<int32>(GetTypeHash(Spec.Name)) ^ 0x5eed);
			const double Hectares = Spec.Size.X * Spec.Size.Y / 10000.0;
			const int32 Want = FMath::RoundToInt(Hectares * Ground->PerHectare * Spec.ScatterScale * (Mode.IsEmpty() ? 1.0 : 0.5));
			int32 Placed = 0;
			for (int32 Try = 0; Try < Want * 6 && Placed < Want; ++Try)
			{
				const FVector2D P(Random.FRandRange(-HalfX + 4.0, HalfX - 4.0), Random.FRandRange(-HalfY + 4.0, HalfY - 4.0));
				if (!Mode.IsEmpty() && (!LBDress::OnSourceHalf(P, Mode) || LBDress::OnAxis(P, Mode, 4.0)))
				{
					continue;
				}
				if (LBDress::InDug(Diggers, P, 2.0))
				{
					continue;
				}
				const FName Prop = Ground->Props[Random.RandRange(0, Ground->Props.Num() - 1)];
				const FVector B = Bounds(Prop);
				// 줄기 둘레 1.5m는 비워 둔다(길이 막히지 않게) — 잎은 부딪히지 않는다.
				if (B.IsNearlyZero() || LBDress::Blocked(Obstacles, P, FMath::Min(B.X, B.Y) * 0.25 + 1.5, 0.0, INDEX_NONE))
				{
					continue;
				}
				const double Scale = Random.FRandRange(0.8, 1.25);
				Emit({ Prop, FTransform(FRotator(0.0, Random.FRandRange(0.0, 360.0), 0.0), FVector(P.X * 100.0, P.Y * 100.0, 0.0), FVector(Scale)) }, true);
				Obstacles.Add({ P, FVector2D::ZeroVector, 0.0, 0.0, B.Z, FMath::Min(B.X, B.Y) * 0.25, INDEX_NONE });
				++Placed;
			}
		}

		/**
		 * ---- 숲 구역(`Forest`). 밀도 · 빈터 · 소품은 스펙 줄에서(`density=` · `gaps=` · `props=`), 없으면 설정.
		 *
		 * 나무끼리의 간격은 **이 칸 격자**로 본다(`Obstacles`에 안 넣는다) — 숲 하나가 나무 수천 그루라, 전부를 긴 목록에 넣고 한 그루마다 목록을
		 * 처음부터 훑으면 판이 열리는 데 몇 초가 걸린다. 건물 · 벽 · 길 같은 모양은 여전히 `Obstacles`로 피한다.
		 */
		for (int32 Index = 0; Index < Spec.Shapes.Num(); ++Index)
		{
			const FLBShape& Forest = Spec.Shapes[Index];
			// 거울 짝은 원본이 거울로 놓는다(같은 씨앗을 양쪽에서 쓰면 조금씩 달라진다).
			if (Forest.Kind != ELBShapeKind::Forest || Forest.bMirrored)
			{
				continue;
			}
			const FString* DensityText = Forest.Props.Find(TEXT("density"));
			const FString* GapsText = Forest.Props.Find(TEXT("gaps"));
			const FString* RatioText = Forest.Props.Find(TEXT("undergrowth_ratio"));
			const double Density = DensityText ? FMath::Max(1.0, FCString::Atod(**DensityText)) : Settings->ForestDensity;
			const double Gaps = GapsText ? FMath::Clamp(FCString::Atod(**GapsText), 0.0, 0.9) : 0.2;
			const double Ratio = RatioText ? FMath::Max(0.0, FCString::Atod(**RatioText)) : Settings->ForestUndergrowthRatio;
			/**
			 * **나무 크기 배율**(`treescale=1.4`) — 넓은 맵의 큰 숲은 그루 수를 늘리는 대신 나무를 키운다. 그리기 비용은 그루 수에 비례하고 가려지는 넓이는
			 * 크기에 비례해서, 같은 비용으로 더 빽빽해 보인다(8km 맵 숲이 헥타르당 150그루로는 공원이었다).
			 */
			const FString* TreeScaleText = Forest.Props.Find(TEXT("treescale"));
			const double TreeScale = TreeScaleText ? FMath::Clamp(FCString::Atod(**TreeScaleText), 0.3, 3.0) : 1.0;
			auto ReadList = [&Forest](const TCHAR* Key, const TArray<FName>& Fallback)
			{
				TArray<FName> Out;
				if (const FString* Text = Forest.Props.Find(Key))
				{
					TArray<FString> Names;
					Text->ParseIntoArray(Names, TEXT(","), true);
					for (const FString& Name : Names)
					{
						Out.Add(FName(*Name.TrimStartAndEnd()));
					}
				}
				return Out.Num() > 0 ? Out : Fallback;
			};
			const TArray<FName> Trees = ReadList(TEXT("props"), Settings->ForestProps);
			const TArray<FName> Floor = ReadList(TEXT("undergrowth"), Settings->ForestUndergrowth);
			if (Trees.Num() == 0)
			{
				continue;
			}
			const bool bMirrorToo = !Forest.bNoMirror && !Mode.IsEmpty();
			FRandomStream Random(Seed(Forest, 0xF0E5));
			const double Hectares = Forest.Size.X * Forest.Size.Y / 10000.0;
			/**
			 * 나무 수는 **구역 넓이 그대로** — 대칭의 반쪽 버리기는 뽑은 자리에서 한다(`OnSourceHalf`). 예전에는 빈 땅 흩기를 따라 대칭이면 수를 반으로
			 * 깎았는데, 숲 구역은 대개 한쪽 안에 통째로 있어서 밀도가 그대로 반이 됐다(버린 자리가 없으니).
			 */
			const int32 WantTrees = FMath::RoundToInt(Hectares * Density * (1.0 - Gaps));
			const int32 WantFloor = FMath::RoundToInt(WantTrees * Ratio);
			const FVector2D Half(Forest.Size.X * 0.5, Forest.Size.Y * 0.5);
			// 이 구역에 닿는 것만 — 수 km 맵에서 나무 수만 그루마다 걸리는 것 수천 개를 다 훑으면 판이 열리는 데 몇 분이다.
			const double Reach = Half.Size() + 30.0;
			LBDress::FObstacleSet Near;
			for (const LBDress::FObstacle& O : Obstacles.Items)
			{
				if (FVector2D::Distance(O.Center, Forest.Center) < Reach + O.HalfSize.Size() + O.Radius)
				{
					Near.Add(O);
				}
			}
			TMap<FIntPoint, TArray<FVector2D>> Grid;
			constexpr double CellM = 6.0;
			auto TooClose = [&Grid](const FVector2D& P, double MinDist)
			{
				const FIntPoint C(FMath::FloorToInt(P.X / CellM), FMath::FloorToInt(P.Y / CellM));
				for (int32 Dy = -1; Dy <= 1; ++Dy)
				{
					for (int32 Dx = -1; Dx <= 1; ++Dx)
					{
						if (const TArray<FVector2D>* Cell = Grid.Find(C + FIntPoint(Dx, Dy)))
						{
							for (const FVector2D& Q : *Cell)
							{
								if (FVector2D::DistSquared(P, Q) < MinDist * MinDist)
								{
									return true;
								}
							}
						}
					}
				}
				return false;
			};
			const float NoiseOffset = static_cast<float>(Random.FRandRange(0.0, 1000.0));
			/** 한 벌(나무 또는 숲 바닥) — 간격: 나무끼리 3m, 바닥은 1m(나무 곁에도 선다). */
			auto Scatter = [&](const TArray<FName>& Pool, int32 Want, bool bTrees)
			{
				int32 Placed = 0;
				if (Pool.Num() == 0)
				{
					return Placed;
				}
				for (int32 Try = 0; Try < Want * 6 && Placed < Want; ++Try)
				{
					const FVector2D Local(Random.FRandRange(-Half.X, Half.X), Random.FRandRange(-Half.Y, Half.Y));
					const FVector2D P = Forest.Center + Local.GetRotated(Forest.Yaw);
					if (FMath::Abs(P.X) > HalfX - 3.0 || FMath::Abs(P.Y) > HalfY - 3.0)
					{
						continue;
					}
					if ((bMirrorToo && (!LBDress::OnSourceHalf(P, Mode) || LBDress::OnAxis(P, Mode, 3.0))) || LBDress::InDug(Diggers, P, 2.0))
					{
						continue;
					}
					// 빈터 — 40m 크기의 잡음이 문턱 아래인 곳은 비운다.
					const float Noise = FMath::PerlinNoise2D(FVector2D(P.X / 40.0 + NoiseOffset, P.Y / 40.0 - NoiseOffset)) * 0.5f + 0.5f;
					/**
					 * **테두리는 잡음으로 흔든 둥근 덩어리**(사용자 2026-11-16 "나무가 네모 영역 안에 있어 부자연스러움 — 노이즈로 자연스럽게").
					 * 예전엔 네모 가장자리 12m만 성기게 해서 위에서 보면 네모 숲이 줄지어 있었다. 둥근 네모(지수 2.5) 거리를 구역 크기 60% 크기의 잡음으로
					 * 0.55 ~ 1.0 사이에서 흔들어 경계를 정하고, 경계 안쪽 15%는 성기게(나무가 듬성듬성 빠져나간 숲 가장자리). 구역 네모는 이제 "이 안 어딘가"다.
					 */
					const double NX = FMath::Abs(Local.X) / FMath::Max(Half.X, 1.0);
					const double NY = FMath::Abs(Local.Y) / FMath::Max(Half.Y, 1.0);
					const double Round = FMath::Pow(FMath::Pow(NX, 2.5) + FMath::Pow(NY, 2.5), 1.0 / 2.5);
					const double Warp = FMath::Min(Half.X, Half.Y) * 0.6 + 1.0;
					const double Wobble = FMath::PerlinNoise2D(FVector2D(P.X / Warp - NoiseOffset * 0.37, P.Y / Warp + NoiseOffset * 0.61)) * 0.5 + 0.5;
					const double Fine = FMath::PerlinNoise2D(FVector2D(P.X / 9.0 + NoiseOffset, P.Y / 9.0)) * 0.08;
					const double Boundary = 0.55 + 0.45 * Wobble + Fine;
					if (Round > Boundary)
					{
						continue;
					}
					const double EdgeThin = FMath::Clamp((Boundary - Round) / 0.15, 0.2, 1.0);
					if (Noise < Gaps || Random.FRand() > EdgeThin)
					{
						continue;
					}
					const FName Prop = Pool[Random.RandRange(0, Pool.Num() - 1)];
					const FVector B = Bounds(Prop);
					if (B.IsNearlyZero())
					{
						continue;
					}
					if (TooClose(P, bTrees ? 3.0 : 1.0) || LBDress::Blocked(Near, P, FMath::Min(B.X, B.Y) * 0.25 + 1.5, 0.0, INDEX_NONE))
					{
						continue;
					}
					const double Scale = Random.FRandRange(0.75, 1.3) * (bTrees ? TreeScale : 1.0);
					Emit({ Prop, FTransform(FRotator(0.0, Random.FRandRange(0.0, 360.0), 0.0), FVector(P.X * 100.0, P.Y * 100.0, 0.0), FVector(Scale)) }, bMirrorToo);
					if (bTrees)
					{
						Grid.FindOrAdd(FIntPoint(FMath::FloorToInt(P.X / CellM), FMath::FloorToInt(P.Y / CellM))).Add(P);
					}
					++Placed;
				}
				return Placed;
			};
			const int32 PlacedTrees = Scatter(Trees, WantTrees, true);
			const int32 PlacedFloor = Scatter(Floor, WantFloor, false);
			UE_LOG(LogLevelBuilder, Log, TEXT("%s 숲(%d째 줄): 나무 %d/%d · 바닥 %d/%d · %.1fha · 밀도 %.0f · 빈터 %.0f%% · 걸리는 것 %d"), *Spec.Name, Forest.Line,
				PlacedTrees, WantTrees, PlacedFloor, WantFloor, Hectares, Density, Gaps * 100.0, Near.Num());
		}
	}

	TMap<FName, int32> Counts;
	/**
	 * **종류마다 한 번에 넣는다**(`AddInstances`). 하나씩(`AddInstance`) 넣으면 넣을 때마다 그리기 · 충돌 · 내비 갱신이 돌아, 8km 맵(소품 8만 개)에서
	 * 판이 열리는 데 30초가 걸렸다(2026-09-28 접경지대). 흩기 자체는 0.1초였다.
	 */
	TMap<UInstancedStaticMeshComponent*, TArray<FTransform>> Batches;
	for (const LBDress::FItem& Item : Items)
	{
		const FVector At = Item.Transform.GetLocation();
		/**
		 * **칸은 맵 가운데를 칸 가운데로**(반 칸 밀어서) — 예전엔 칸 경계가 원점이라 원점에 놓인 작은 맵(Downtown 140m)도 소품 종류마다 부품이 넷(사분면)으로
		 * 쪼개졌다. 부품 하나가 패스(깊이 · 바탕 · 그림자)마다 그리기 하나라, 거리 소품 열 종류를 더한 리메이크(대기열 89 ~ 91)에서 그리기가 네 배로 늘었다.
		 * 큰 맵은 그대로 1km 칸(내비 타일이 제 둘레만 보게).
		 */
		const double ChunkShift = CVarDrawSaving.GetValueOnGameThread() != 0 ? 0.5 : 0.0;
		const FIntPoint Chunk(FMath::FloorToInt(At.X / 100000.0 + ChunkShift), FMath::FloorToInt(At.Y / 100000.0 + ChunkShift));
		if (UInstancedStaticMeshComponent* Layer = GetPropLayer(Item.Prop, Chunk))
		{
			// 지형 위에 앉힌다(평평하게 누른 곳은 0이라 예전과 같다).
			FTransform OnGround = Item.Transform;
			/**
			 * **스펙이 높이를 적은(`z(3)`) 줄의 소품은 땅을 또 더하지 않는다** — 스펙 높이는 월드 기준이다. 섬 맵(Island)은 섬이 솟은 높이(+3m)가
			 * 이미 땅에 있고 엄폐 · 건물을 `z(3)`로 올려 놓았는데, 그 줄이 펼친 모래주머니 · 창틀이 `3 + 땅 3 = 6m`에 떠 있었다(사용자 2026-11-19 "모래벽 같은
			 * 거는 공중에 떠 있음, 섬 맵에"). 보이지 않는 충돌 상자는 `z(3)` 그대로라 둘이 3m 어긋났다. 높이를 안 적은(0) 소품 — 숲 · 흩뿌린 풀 · 돌 — 만 땅을 따른다.
			 */
			if (OnGround.GetLocation().Z < 5.0)
			{
				OnGround.AddToTranslation(FVector(0.0, 0.0, GetTerrainHeight(FVector2D(OnGround.GetLocation()))));
			}
			Batches.FindOrAdd(Layer).Add(OnGround);
			Counts.FindOrAdd(Item.Prop)++;
		}
	}
	for (TPair<UInstancedStaticMeshComponent*, TArray<FTransform>>& Batch : Batches)
	{
		Batch.Key->AddInstances(Batch.Value, false);
	}
	if (Items.Num() > 0)
	{
		FString Summary;
		for (const TPair<FName, int32>& Pair : Counts)
		{
			Summary += FString::Printf(TEXT("%s %d · "), *Pair.Key.ToString(), Pair.Value);
		}
		UE_LOG(LogLevelBuilder, Log, TEXT("%s 소품 %d개 — %s"), *Spec.Name, Items.Num(), *Summary);
	}
}

// ============================================================================ 지형

namespace LBTerrain
{
	/** 여러 겹 펄린 잡음(-1~1 근처) — 큰 언덕에 작은 기복을 얹는다. */
	float Fbm(float X, float Y, int32 Seed)
	{
		const float Offset = static_cast<float>(Seed) * 37.13f;
		float Sum = 0.f;
		float Amplitude = 1.f;
		float Frequency = 1.f;
		float Norm = 0.f;
		for (int32 Octave = 0; Octave < 4; ++Octave)
		{
			Sum += Amplitude * FMath::PerlinNoise2D(FVector2D(X * Frequency + Offset, Y * Frequency - Offset * 0.7f));
			Norm += Amplitude;
			Amplitude *= 0.5f;
			Frequency *= 2.03f;
		}
		return Sum / Norm;
	}

	/**
	 * 능선 잡음(0~1) — 펄린의 0 근처를 접어 날을 세운다(1 − |n|)². 둥근 펄린 언덕은 크게 키워도 산맥이 아니라 부푼 들판으로 보인다.
	 * 윗 겹은 아래 겹이 높은 곳에서만 세게 — 골짜기 바닥은 매끄럽고 봉우리 둘레만 거칠다.
	 */
	float Ridged(float X, float Y, int32 Seed)
	{
		const float Offset = static_cast<float>(Seed) * 53.71f;
		float Sum = 0.f;
		float Amplitude = 1.f;
		float Frequency = 1.f;
		float Norm = 0.f;
		float Weight = 1.f;
		for (int32 Octave = 0; Octave < 5; ++Octave)
		{
			float N = 1.f - FMath::Abs(FMath::PerlinNoise2D(FVector2D(X * Frequency + Offset, Y * Frequency - Offset * 0.6f)));
			N *= N;
			N *= Weight;
			Weight = FMath::Clamp(N * 1.6f, 0.f, 1.f);
			Sum += Amplitude * N;
			Norm += Amplitude;
			Amplitude *= 0.5f;
			Frequency *= 2.07f;
		}
		return FMath::Clamp(Sum / Norm * 1.35f, 0.f, 1.f);
	}

	/** 산맥 구역 안쪽 정도(0~1) — 귀퉁이를 둥글린 네모(4제곱 거리)의 가장자리 35%에서 잦아든다. 가장자리는 잡음으로 흔든다 — 자로 그은 산기슭이 안 보이게. */
	double RangeMask(const FVector2D& P, const FLBShape& Range, int32 Seed)
	{
		const FVector2D Local = (P - Range.Center).GetRotated(-Range.Yaw);
		const double U = Local.X / FMath::Max(1.0, Range.Size.X * 0.5);
		const double V = Local.Y / FMath::Max(1.0, Range.Size.Y * 0.5);
		double D = FMath::Pow(FMath::Pow(FMath::Abs(U), 4.0) + FMath::Pow(FMath::Abs(V), 4.0), 0.25);
		if (D >= 1.4)
		{
			return 0.0;
		}
		D += 0.18 * FMath::PerlinNoise2D(FVector2D(P.X / 1500.0 + Seed * 3.1, P.Y / 1500.0 - Seed * 1.7));
		return 1.0 - FMath::SmoothStep(0.65, 1.0, D);
	}

	/** 대칭 맵이면 대칭 자리로 접는다 — 양 편이 같은 땅을 얻게(공정성). */
	FVector2D Fold(FVector2D P, const FString& Mirror)
	{
		if (Mirror == TEXT("x")) { P.X = FMath::Abs(P.X); }
		else if (Mirror == TEXT("y")) { P.Y = FMath::Abs(P.Y); }
		else if (Mirror == TEXT("point") && (P.X < 0.0 || (P.X == 0.0 && P.Y < 0.0))) { P = -P; }
		return P;
	}

	/**
	 * 땅에 까는 판(길 · 주차장 — 바닥 0.5m 밑의 얇은 판)인가. 이런 판은 **둘레 한 칸까지 땅을 0으로** 누른다
	 * (사용자 2026-12-05 "도로가 허공에 떠 있다"). 땅 높이는 `cell` 간격 점에서만 정하고 사이는 겹선형이라, 칸(Borderland 25m)보다
	 * 좁은 길은 점이 길 안에 안 떨어져 길 밑이 옆 언덕 높이로 이어졌다 — 누르기가 스무드스텝이라 길에서 10m 떨어진 점도 높이를 꽤 남긴다.
	 * 재 보니 Borderland 길 위 33%가 0.3m 넘게 뜨고(가장 1.6m) 11%는 묻혔다(`Tools/Probes/road_ground.py`). 한 칸 앞당겨 누르면
	 * 길에 닿는 칸의 네 점이 모두 0이라 길 밑이 판판하다. 건물 · 엄폐는 그대로(건물은 기초가 내려간다 — 넓히면 언덕이 더 깎인다).
	 */
	bool IsGroundSlab(const FLBShape& Shape)
	{
		return Shape.Kind == ELBShapeKind::Platform && Shape.Z < 0.5 && Shape.Size.Z <= 0.5;
	}

	/** 점에서 모양(돌린 상자 · 원)까지 평면 거리(m, 안이면 0). */
	double DistanceToShape(const FVector2D& P, const FLBShape& Shape)
	{
		// 폭 · 길이를 가진 게임 액터(물 — `Width=16 Length=140`)는 그 직사각형 — 원 6m로만 눌렀다면 강 한가운데에 언덕이 솟았다.
		if (Shape.Kind == ELBShapeKind::Actor && Shape.Props.Contains(TEXT("Width")) && Shape.Props.Contains(TEXT("Length")))
		{
			const double HalfW = FCString::Atod(*Shape.Props[TEXT("Width")]) * 0.5;
			const double HalfL = FCString::Atod(*Shape.Props[TEXT("Length")]) * 0.5;
			const FVector2D Local = (P - Shape.Center).GetRotated(-Shape.Yaw);
			const double Dx = FMath::Max(0.0, FMath::Abs(Local.X) - HalfW);
			const double Dy = FMath::Max(0.0, FMath::Abs(Local.Y) - HalfL);
			return FMath::Sqrt(Dx * Dx + Dy * Dy);
		}
		// 게임 액터(본진 · 거점 · 탈것 · 거치 무기)는 원 — 반지름이 없으면 6m(탈것 한 대가 평평한 땅에 설 만큼).
		if (Shape.Kind == ELBShapeKind::Actor)
		{
			const double Radius = Shape.Radius > 0.0 ? Shape.Radius : 6.0;
			return FMath::Max(0.0, FVector2D::Distance(P, Shape.Center) - Radius);
		}
		const FVector2D Local = (P - Shape.Center).GetRotated(-Shape.Yaw);
		const double Dx = FMath::Max(0.0, FMath::Abs(Local.X) - Shape.Size.X * 0.5);
		const double Dy = FMath::Max(0.0, FMath::Abs(Local.Y) - Shape.Size.Y * 0.5);
		return FMath::Sqrt(Dx * Dx + Dy * Dy);
	}
}

TArray<float> ALevelBuilderInstance::ComputeTerrainHeights(const FLBLevelSpec& InSpec, int32& OutNX, int32& OutNY)
{
	OutNX = OutNY = 0;
	TArray<const FLBShape*> Diggers;
	TArray<const FLBShape*> Ranges;
	TArray<const FLBShape*> Islands;
	for (const FLBShape& Shape : InSpec.Shapes)
	{
		if (Shape.Dig > 0.0)
		{
			Diggers.Add(&Shape);
		}
		if (Shape.Kind == ELBShapeKind::Mountains && Shape.Size.Z > 0.0)
		{
			Ranges.Add(&Shape);
		}
		if (Shape.Kind == ELBShapeKind::Island)
		{
			Islands.Add(&Shape);
		}
	}
	// 언덕이 없어도(`height(0)`) 판 곳 · 산맥이 있으면 지형을 세운다 — 평평한 맵에 호수 하나.
	if (!InSpec.bTerrain || (InSpec.TerrainHeight <= 0.0 && Diggers.Num() == 0 && Ranges.Num() == 0))
	{
		return TArray<float>();
	}
	const double Cell = InSpec.TerrainCell;
	OutNX = FMath::Max(2, FMath::CeilToInt(InSpec.Size.X / Cell) + 1);
	OutNY = FMath::Max(2, FMath::CeilToInt(InSpec.Size.Y / Cell) + 1);
	const FVector2D Half = InSpec.Size * 0.5;

	/**
	 * **누를 곳** — 게임 모양(본진 · 거점 · 건물 · 벽 · 엄폐 · 게임 액터 · 판) 둘레 `clear` m와 가장자리 `edge` m는 0으로 눌러 평평하게.
	 * 소품은 빼고 셈한다(소품은 지형 위에 앉는다 — 나무가 언덕에 선다). 매끄럽게(스무드스텝) 이어져 턱이 안 생긴다.
	 */
	TArray<const FLBShape*> Solid;
	for (const FLBShape& Shape : InSpec.Shapes)
	{
		// 숲 구역도 뺀다 — 숲은 언덕을 덮어야 숲이다. 누르면 숲마다 평평한 운동장이 생긴다.
		if (Shape.Kind != ELBShapeKind::Prop && Shape.Kind != ELBShapeKind::Trim && Shape.Kind != ELBShapeKind::Forest && Shape.Kind != ELBShapeKind::NavZone
			&& Shape.Kind != ELBShapeKind::Clear && Shape.Kind != ELBShapeKind::Mountains && Shape.Kind != ELBShapeKind::Island
			&& Shape.Kind != ELBShapeKind::Patch && !Shape.bGround)
		{
			Solid.Add(&Shape);
		}
	}

	/**
	 * **가까운 모양은 칸 통에서** — 땅 칸마다 모양 전부를 훑으면 32km 맵(칸 100만 × 모양 수천)이 판을 열 때 몇 분 걸린다. 모양을 누를 거리
	 * (`clear`, 산맥이 있으면 `ridgeclear`)만큼 키운 경계로 통(250m)에 넣고 칸은 제 통의 것만 본다. 통이 비었으면 누를 거리 밖이라 답이 같다.
	 */
	const double Reach = FMath::Max(InSpec.TerrainClear, Ranges.Num() > 0 ? InSpec.TerrainRidgeClear : 0.0);
	constexpr double BinSize = 250.0;
	const int32 BinsX = FMath::Max(1, FMath::CeilToInt(InSpec.Size.X / BinSize));
	const int32 BinsY = FMath::Max(1, FMath::CeilToInt(InSpec.Size.Y / BinSize));
	TArray<TArray<const FLBShape*>> Bins;
	Bins.SetNum(BinsX * BinsY);
	for (const FLBShape* Shape : Solid)
	{
		double Extent = Shape->Kind == ELBShapeKind::Actor ? (Shape->Radius > 0.0 ? Shape->Radius : 6.0) : FVector2D(Shape->Size.X, Shape->Size.Y).Size() * 0.5;
		if (Shape->Kind == ELBShapeKind::Actor && Shape->Props.Contains(TEXT("Width")) && Shape->Props.Contains(TEXT("Length")))
		{
			Extent = FVector2D(FCString::Atod(*Shape->Props[TEXT("Width")]), FCString::Atod(*Shape->Props[TEXT("Length")])).Size() * 0.5;
		}
		Extent += Reach + (LBTerrain::IsGroundSlab(*Shape) ? Cell : 0.0);
		const int32 X0 = FMath::Clamp(FMath::FloorToInt((Shape->Center.X - Extent + Half.X) / BinSize), 0, BinsX - 1);
		const int32 X1 = FMath::Clamp(FMath::FloorToInt((Shape->Center.X + Extent + Half.X) / BinSize), 0, BinsX - 1);
		const int32 Y0 = FMath::Clamp(FMath::FloorToInt((Shape->Center.Y - Extent + Half.Y) / BinSize), 0, BinsY - 1);
		const int32 Y1 = FMath::Clamp(FMath::FloorToInt((Shape->Center.Y + Extent + Half.Y) / BinSize), 0, BinsY - 1);
		for (int32 By = Y0; By <= Y1; ++By)
		{
			for (int32 Bx = X0; Bx <= X1; ++Bx)
			{
				Bins[By * BinsX + Bx].Add(Shape);
			}
		}
	}

	TArray<float> Heights;
	Heights.SetNumUninitialized(OutNX * OutNY);
	ParallelFor(OutNY, [&](int32 Y)
	{
		for (int32 X = 0; X < OutNX; ++X)
		{
			const FVector2D P(-Half.X + X * Cell, -Half.Y + Y * Cell);
			const FVector2D Q = LBTerrain::Fold(P, InSpec.Mirror) / FMath::Max(1.0, InSpec.TerrainScale);
			float Height = static_cast<float>(InSpec.TerrainHeight) * LBTerrain::Fbm(static_cast<float>(Q.X), static_cast<float>(Q.Y), InSpec.TerrainSeed);
			double Nearest = TNumericLimits<double>::Max();
			const int32 Bx = FMath::Clamp(FMath::FloorToInt((P.X + Half.X) / BinSize), 0, BinsX - 1);
			const int32 By = FMath::Clamp(FMath::FloorToInt((P.Y + Half.Y) / BinSize), 0, BinsY - 1);
			for (const FLBShape* Shape : Bins[By * BinsX + Bx])
			{
				Nearest = FMath::Min(Nearest, LBTerrain::DistanceToShape(P, *Shape) - (LBTerrain::IsGroundSlab(*Shape) ? Cell : 0.0));
				if (Nearest <= 0.0)
				{
					break;
				}
			}
			const double Edge = FMath::Min(Half.X - FMath::Abs(P.X), Half.Y - FMath::Abs(P.Y));
			const float Clear = InSpec.TerrainClear > 0.0 ? FMath::SmoothStep(0.f, 1.f, static_cast<float>(Nearest / InSpec.TerrainClear)) : 1.f;
			const float EdgeFade = InSpec.TerrainEdge > 0.0 ? FMath::SmoothStep(0.f, 1.f, static_cast<float>(Edge / InSpec.TerrainEdge)) : 1.f;
			// 산 — 구역마다 능선 잡음 × 구역 안쪽 정도 × 게임 모양에서 멀어진 정도. 구역끼리 겹치면 높은 쪽.
			double Mountain = 0.0;
			if (Ranges.Num() > 0)
			{
				// 솟는 정도를 제곱 — 길가에서 오래 낮게 남아 길이 지나는 곳이 차가 넘는 고개가 된다(한 번이면 고갯길 비탈이 20°를 넘었다).
				const double Lift = InSpec.TerrainRidgeClear > 0.0 ? FMath::Square(FMath::SmoothStep(0.0, 1.0, Nearest / InSpec.TerrainRidgeClear)) : 1.0;
				if (Lift > 0.0)
				{
					const FVector2D R = LBTerrain::Fold(P, InSpec.Mirror) / InSpec.TerrainRidgeScale;
					const double Ridge = LBTerrain::Ridged(static_cast<float>(R.X), static_cast<float>(R.Y), InSpec.TerrainSeed + 101);
					for (const FLBShape* Range : Ranges)
					{
						Mountain = FMath::Max(Mountain, Range->Size.Z * LBTerrain::RangeMask(P, *Range, InSpec.TerrainSeed) * Ridge * Lift);
					}
				}
			}
			// 판 곳 — 네모 안쪽으로 기슭(깊이 × 5m)에 걸쳐 내려간다. 벽처럼 떨어지면 걸어 들어갈 수 없고, 길 찾기가 물가를 못 잇는다.
			double Dug = 0.0;
			for (const FLBShape* Shape : Diggers)
			{
				const bool bRect = Shape->Kind == ELBShapeKind::Actor && Shape->Props.Contains(TEXT("Width")) && Shape->Props.Contains(TEXT("Length"));
				const double HalfW = bRect ? FCString::Atod(*Shape->Props[TEXT("Width")]) * 0.5 : Shape->Size.X * 0.5;
				const double HalfL = bRect ? FCString::Atod(*Shape->Props[TEXT("Length")]) * 0.5 : Shape->Size.Y * 0.5;
				const FVector2D Local = (P - Shape->Center).GetRotated(-Shape->Yaw);
				const double Inside = FMath::Min(HalfW - FMath::Abs(Local.X), HalfL - FMath::Abs(Local.Y));
				if (Inside > 0.0)
				{
					const double Shore = FMath::Clamp(Shape->Dig * 5.0, 4.0, 25.0);
					Dug = FMath::Max(Dug, Shape->Dig * FMath::SmoothStep(0.0, 1.0, Inside / Shore));
				}
			}
			// 섬 — 판 깊이를 지우고 물 위로 `h` m 올린다(섬 안의 언덕 잡음은 그대로 남아 섬이 평판이 아니다)
			double IslandRise = 0.0;
			if (Islands.Num() > 0)
			{
				// 솟은 높이는 섬마다 (뭍 정도 × 높이) 중 큰 것 — 큰 섬 안에 작고 높은 섬을 겹치면 언덕이 된다. 바다를 덮는 물 액터가 둘레를
				// 누르기(`clear`)에 걸려 섬 안 언덕 잡음이 0이라, 겹치지 않으면 섬이 모두 평평한 접시였다(상점 사진 전 다듬기)
				double Best = 0.0;
				for (const FLBShape* Island : Islands)
				{
					const double M = LBIsland::Mask(*Island, P);
					Best = FMath::Max(Best, M);
					IslandRise = FMath::Max(IslandRise, M * Island->Size.Z);
				}
				Dug *= 1.0 - Best;
				// 언덕 잡음의 골은 섬에서 빼 준다 — 골이 솟은 높이보다 깊으면 섬 한가운데에 바닷물 웅덩이가 생긴다
				if (Height < 0.f)
				{
					Height *= static_cast<float>(1.0 - Best);
				}
			}
			Heights[Y * OutNX + X] = ((Height * Clear + static_cast<float>(Mountain)) * EdgeFade - static_cast<float>(Dug) + static_cast<float>(IslandRise)) * 100.f;
		}
	});
	return Heights;
}

void ALevelBuilderInstance::BuildTerrain()
{
	TerrainHeights.Reset();
	TerrainNX = TerrainNY = 0;
	// 언덕이 없어도 판 곳(`dig`)이 있으면 세운다(`ComputeTerrainHeights`와 같은 조건). 손으로 다듬는 땅(`GroundLandscape`)이 있으면 메쉬는 안 짓고
	// 높이 표만 남긴다(랜드스케이프 충돌이 아직 없을 때 `GetTerrainHeight`가 쓴다).
	if (GroundLandscape)
	{
		TerrainHeights = ComputeTerrainHeights(Spec, TerrainNX, TerrainNY);
	}
	// 덧칠이 있으면 평지(`height(0)`)여도 지형을 세운다 — 게임 안 편집기의 붓은 평지에서 시작한다
	if (GroundLandscape || !Spec.bTerrain || (Spec.TerrainHeight <= 0.0 && TerrainOverlay.IsEmpty() && !Spec.Shapes.ContainsByPredicate([](const FLBShape& Shape) { return Shape.Dig > 0.0; })))
	{
		if (TerrainMesh)
		{
			TerrainMesh->ClearAllMeshSections();
		}
		for (UProceduralMeshComponent* Chunk : TerrainChunks)
		{
			if (Chunk && Chunk != TerrainMesh)
			{
				Chunk->ClearAllMeshSections();
			}
		}
		return;
	}
	if (!TerrainMesh)
	{
		TerrainMesh = NewObject<UProceduralMeshComponent>(this, TEXT("TerrainMesh"), RF_Transient);
		TerrainMesh->SetNetAddressable(); // 병사가 서는 땅 — 이동 기반으로 손님에게 간다(`LB_` 층과 같은 까닭)
		TerrainMesh->SetupAttachment(GetRootComponent());
		TerrainMesh->bUseComplexAsSimpleCollision = true;
		TerrainMesh->SetCollisionProfileName(TEXT("BlockAll"));
		TerrainMesh->SetCanEverAffectNavigation(true);
		TerrainMesh->RegisterComponent();
	}
	const double Cell = Spec.TerrainCell;
	TerrainBase = ComputeTerrainHeights(Spec, TerrainNX, TerrainNY);
	if (TerrainBase.Num() == 0)
	{
		// 평지 + 덧칠 — 바탕은 0(지형 식이 언덕 없이 빈 배열을 내는 경우)
		TerrainNX = FMath::Max(2, FMath::CeilToInt(Spec.Size.X / Cell) + 1);
		TerrainNY = FMath::Max(2, FMath::CeilToInt(Spec.Size.Y / Cell) + 1);
		TerrainBase.SetNumZeroed(TerrainNX * TerrainNY);
	}
	if (!TerrainOverlay.IsEmpty() && (TerrainOverlay.NX != TerrainNX || TerrainOverlay.NY != TerrainNY))
	{
		UE_LOG(LogLevelBuilder, Warning, TEXT("%s: 덧칠 격자 %dx%d가 지형 %dx%d와 달라 안 쓴다"), *Spec.Name, TerrainOverlay.NX, TerrainOverlay.NY, TerrainNX, TerrainNY);
		TerrainOverlay = FLBTerrainOverlay();
	}
	TerrainHeights = TerrainBase;
	if (TerrainOverlay.HasHeights())
	{
		for (int32 Index = 0; Index < TerrainHeights.Num(); ++Index)
		{
			TerrainHeights[Index] += TerrainOverlay.HeightCm[Index];
		}
	}

	// ---- 조각마다 메쉬 하나(칸 40 × 40). 이웃 조각과 가장자리 정점을 같이 써서 틈이 없다. 법선은 전체 높이로 잰다(이음매에서 빛이 안 꺾인다).
	constexpr int32 ChunkCells = 40;
	const int32 ChunksX = FMath::DivideAndRoundUp(TerrainNX - 1, ChunkCells);
	const int32 ChunksY = FMath::DivideAndRoundUp(TerrainNY - 1, ChunkCells);
	const int32 ChunkCount = ChunksX * ChunksY;
	TerrainChunksX = ChunksX;
	if (TerrainChunks.Num() == 0 || TerrainChunks[0] != TerrainMesh)
	{
		TerrainChunks.Insert(TerrainMesh, 0);
	}
	while (TerrainChunks.Num() < ChunkCount)
	{
		UProceduralMeshComponent* Chunk = NewObject<UProceduralMeshComponent>(this, *FString::Printf(TEXT("TerrainChunk_%d"), TerrainChunks.Num()), RF_Transient);
		Chunk->SetNetAddressable();
		Chunk->SetupAttachment(GetRootComponent());
		Chunk->bUseComplexAsSimpleCollision = true;
		Chunk->SetCollisionProfileName(TEXT("BlockAll"));
		Chunk->SetCanEverAffectNavigation(true);
		Chunk->RegisterComponent();
		TerrainChunks.Add(Chunk);
	}
	for (int32 Extra = ChunkCount; Extra < TerrainChunks.Num(); ++Extra)
	{
		if (TerrainChunks[Extra])
		{
			TerrainChunks[Extra]->ClearAllMeshSections();
		}
	}
	TerrainMaterialName = !Spec.TerrainMaterial.IsNone() ? Spec.TerrainMaterial : Spec.FloorMaterial;
	for (int32 CY = 0; CY < ChunksY; ++CY)
	{
		for (int32 CX = 0; CX < ChunksX; ++CX)
		{
			BuildTerrainChunk(CX, CY, false);
		}
	}
	UE_LOG(LogLevelBuilder, Log, TEXT("%s: 지형 %dx%d(칸 %.0fm, 높이 %.0fm, 씨앗 %d, 조각 %d)"), *Spec.Name, TerrainNX, TerrainNY, Cell, Spec.TerrainHeight, Spec.TerrainSeed, ChunkCount);
}

void ALevelBuilderInstance::BuildTerrainChunk(int32 CX, int32 CY, bool bAsyncCollision)
{
	constexpr int32 ChunkCells = 40;
	const int32 Index = CY * TerrainChunksX + CX;
	if (!TerrainChunks.IsValidIndex(Index) || !TerrainChunks[Index] || TerrainNX < 2 || TerrainNY < 2)
	{
		return;
	}
	const double Cell = Spec.TerrainCell;
	const FVector2D Half = Spec.Size * 0.5;
	const int32 X0 = CX * ChunkCells;
	const int32 Y0 = CY * ChunkCells;
	const int32 X1 = FMath::Min(X0 + ChunkCells, TerrainNX - 1);
	const int32 Y1 = FMath::Min(Y0 + ChunkCells, TerrainNY - 1);
	const int32 W = X1 - X0 + 1;
	const int32 H = Y1 - Y0 + 1;
	const bool bPaint = TerrainOverlay.HasPaint();

	// 칠 번호마다 한 구역(구역 = 머티리얼 하나). 칠이 없으면 구역 하나 — 예전과 같은 메쉬
	TArray<uint8> Kinds;
	if (bPaint)
	{
		for (int32 Y = Y0; Y < Y1; ++Y)
		{
			for (int32 X = X0; X < X1; ++X)
			{
				Kinds.AddUnique(TerrainOverlay.Paint[Y * TerrainNX + X]);
			}
		}
		Kinds.Sort();
	}
	else
	{
		Kinds.Add(0);
	}

	const ULevelBuilderSettings* Settings = GetDefault<ULevelBuilderSettings>();
	UMaterialInterface* BaseMaterial = Settings->FindMaterial(TerrainMaterialName);
	UProceduralMeshComponent* Chunk = TerrainChunks[Index];
	// 통째로 지을 때는 바로 굽는다(세운 직후의 놓기 · 바닥 찾기가 맞아야 한다), 붓질 조각만 뒤에서 — 프레임마다 그 자리에서 구우면 1 km 맵에서 끊겼다
	Chunk->bUseAsyncCooking = bAsyncCollision;
	Chunk->ClearAllMeshSections();
	TArray<int32> Local;
	for (int32 Section = 0; Section < Kinds.Num(); ++Section)
	{
		const uint8 Kind = Kinds[Section];
		Local.Init(INDEX_NONE, W * H);
		TArray<FVector> Vertices;
		TArray<int32> Triangles;
		TArray<FVector> Normals;
		TArray<FVector2D> UVs;
		TArray<FProcMeshTangent> Tangents;
		auto Vertex = [&](int32 X, int32 Y) -> int32
		{
			int32& Slot = Local[(Y - Y0) * W + (X - X0)];
			if (Slot == INDEX_NONE)
			{
				Slot = Vertices.Num();
				Vertices.Add(FVector((-Half.X + X * Cell) * 100.0, (-Half.Y + Y * Cell) * 100.0, TerrainHeights[Y * TerrainNX + X]));
				UVs.Add(FVector2D(X * Cell / 4.0, Y * Cell / 4.0));
				// 법선 — 이웃 높이 차로(중앙 차분).
				const float L = TerrainHeights[Y * TerrainNX + FMath::Max(0, X - 1)];
				const float R = TerrainHeights[Y * TerrainNX + FMath::Min(TerrainNX - 1, X + 1)];
				const float D = TerrainHeights[FMath::Max(0, Y - 1) * TerrainNX + X];
				const float U = TerrainHeights[FMath::Min(TerrainNY - 1, Y + 1) * TerrainNX + X];
				Normals.Add(FVector(L - R, D - U, 2.0 * Cell * 100.0).GetSafeNormal());
			}
			return Slot;
		};
		for (int32 Y = Y0; Y < Y1; ++Y)
		{
			for (int32 X = X0; X < X1; ++X)
			{
				if (bPaint && TerrainOverlay.Paint[Y * TerrainNX + X] != Kind)
				{
					continue;
				}
				const int32 A = Vertex(X, Y);
				const int32 B = Vertex(X + 1, Y);
				const int32 C = Vertex(X, Y + 1);
				const int32 D = Vertex(X + 1, Y + 1);
				// 위에서 보아 시계 방향이 엔진의 앞면(왼손 좌표).
				Triangles.Append({ A, C, B, B, C, D });
			}
		}
		Chunk->CreateMeshSection(Section, Vertices, Triangles, Normals, UVs, TArray<FColor>(), Tangents, true);
		UMaterialInterface* Material = BaseMaterial;
		if (Kind > 0 && TerrainOverlay.PaintMaterials.IsValidIndex(Kind - 1))
		{
			if (UMaterialInterface* Painted = Settings->FindMaterial(TerrainOverlay.PaintMaterials[Kind - 1]))
			{
				Material = Painted;
			}
		}
		if (Material)
		{
			Chunk->SetMaterial(Section, Material);
		}
	}
	if (BaseMaterial)
	{
		if (UPhysicalMaterial* Phys = Settings->FindPhysicalMaterial(TerrainMaterialName))
		{
			Chunk->SetPhysMaterialOverride(Phys);
		}
	}
	// 내비에 다시 알린다(층과 같은 까닭 — 비어 있을 때 등록된 부품은 내비가 무시했다).
	Chunk->UpdateBounds();
	FNavigationSystem::UpdateComponentData(*Chunk);
}

bool ALevelBuilderInstance::GetTerrainGrid(int32& OutNX, int32& OutNY, double& OutCellCm) const
{
	OutNX = TerrainNX;
	OutNY = TerrainNY;
	OutCellCm = Spec.TerrainCell * 100.0;
	return TerrainNX > 1 && TerrainNY > 1 && TerrainHeights.Num() == TerrainNX * TerrainNY && !GroundLandscape;
}

int32 ALevelBuilderInstance::RefreshTerrainRect(int32 X0, int32 Y0, int32 X1, int32 Y1)
{
	if (TerrainNX < 2 || TerrainNY < 2 || TerrainBase.Num() != TerrainNX * TerrainNY || TerrainChunksX <= 0)
	{
		return 0;
	}
	X0 = FMath::Clamp(X0, 0, TerrainNX - 1);
	X1 = FMath::Clamp(X1, 0, TerrainNX - 1);
	Y0 = FMath::Clamp(Y0, 0, TerrainNY - 1);
	Y1 = FMath::Clamp(Y1, 0, TerrainNY - 1);
	if (X1 < X0 || Y1 < Y0)
	{
		return 0;
	}
	const bool bHeights = TerrainOverlay.HasHeights();
	for (int32 Y = Y0; Y <= Y1; ++Y)
	{
		for (int32 X = X0; X <= X1; ++X)
		{
			const int32 I = Y * TerrainNX + X;
			TerrainHeights[I] = TerrainBase[I] + (bHeights ? TerrainOverlay.HeightCm[I] : 0.f);
		}
	}
	// 법선은 이웃 정점을 보니 한 칸 넓게 — 조각 경계 정점은 두 조각이 같이 쓴다
	constexpr int32 ChunkCells = 40;
	const int32 ChunksY = FMath::DivideAndRoundUp(TerrainNY - 1, ChunkCells);
	const int32 CX0 = FMath::Clamp((X0 - 2) / ChunkCells, 0, TerrainChunksX - 1);
	const int32 CX1 = FMath::Clamp((X1 + 1) / ChunkCells, 0, TerrainChunksX - 1);
	const int32 CY0 = FMath::Clamp((Y0 - 2) / ChunkCells, 0, ChunksY - 1);
	const int32 CY1 = FMath::Clamp((Y1 + 1) / ChunkCells, 0, ChunksY - 1);
	int32 Built = 0;
	for (int32 CY = CY0; CY <= CY1; ++CY)
	{
		for (int32 CX = CX0; CX <= CX1; ++CX)
		{
			BuildTerrainChunk(CX, CY, bSkipNavigation);
			++Built;
		}
	}
	return Built;
}

void ALevelBuilderInstance::BuildOutskirts()
{
	/**
	 * 935의 원본(`Docs/기획/2.0/겉모습_935.patch`)은 랜드스케이프가 걸린 맵에서 건너뛰었는데, 게임 맵은 거의 다 랜드스케이프다(대기열 947 ⑤).
	 * 랜드스케이프도 맵 가장자리에서 스펙 지형처럼 `edge`로 높이 0까지 눌려 구웠으니 같은 0에서 이어진다(랜드스케이프가 부품 단위로 조금 더 큰
	 * 띠는 바깥 땅이 아직 낮아 겹쳐도 안 보인다). `outskirts(…)`만 적으면 울타리를 그대로 둔 채 바깥 땅만 선다.
	 */
	if (!Spec.bOpenBounds && Spec.OutskirtWidth < 0.0)
	{
		for (UProceduralMeshComponent* Chunk : OutskirtChunks)
		{
			if (Chunk)
			{
				Chunk->ClearAllMeshSections();
			}
		}
		return;
	}
	const FVector2D Half = Spec.Size * 0.5;
	// 폭 — 긴 변의 0.6배(1.2 ~ 6km). 작은 맵(120m)도 1.2km를 둘러야 수평선까지 땅이 이어진다(안개가 그 너머를 지운다)
	const double Width = Spec.OutskirtWidth > 0.0 ? Spec.OutskirtWidth : FMath::Clamp(FMath::Max(Spec.Size.X, Spec.Size.Y) * 0.6, 1200.0, 6000.0);
	const double Peak = Spec.OutskirtHeight > 0.0 ? Spec.OutskirtHeight : Width * 0.08;
	// 칸 — 폭을 30칸쯤(25 ~ 150m). 맵 안쪽 변도 같은 굵기로 나눠 띠끼리 이음매 정점이 겹친다(틈 없음)
	const double CellTarget = FMath::Clamp(Width / 30.0, 25.0, 150.0);
	auto Axis = [Width, CellTarget](double HalfSize)
	{
		TArray<double> Out;
		const int32 Outer = FMath::Max(2, FMath::CeilToInt(Width / CellTarget));
		const int32 Inner = FMath::Max(1, FMath::CeilToInt(2.0 * HalfSize / CellTarget));
		for (int32 I = 0; I < Outer; ++I)
		{
			Out.Add(-HalfSize - Width + Width * I / Outer);
		}
		for (int32 I = 0; I < Inner; ++I)
		{
			Out.Add(-HalfSize + 2.0 * HalfSize * I / Inner);
		}
		for (int32 I = 0; I <= Outer; ++I)
		{
			Out.Add(HalfSize + Width * I / Outer);
		}
		return Out;
	};
	const TArray<double> Xs = Axis(Half.X);
	const TArray<double> Ys = Axis(Half.Y);
	const int32 NX = Xs.Num();
	const int32 NY = Ys.Num();
	/**
	 * 높이(m) — 맵 가장자리(지형이 `edge`로 0까지 눌러 둔 곳)에서 0으로 시작해 낮은 기복으로 이어지다 바깥 끝에서 산으로 솟는다. 산 높이는 큰 잡음으로
	 * 들쭉날쭉하게(네모난 그릇처럼 보이지 않게). 씨앗은 지형과 같은 것 — 대칭 맵이라도 바깥은 대칭이 아니어도 된다(아무도 못 간다).
	 */
	const float Seed = static_cast<float>(Spec.TerrainSeed) * 17.31f;
	auto Height = [&](double X, double Y)
	{
		const double Dx = FMath::Max(FMath::Abs(X) - Half.X, 0.0);
		const double Dy = FMath::Max(FMath::Abs(Y) - Half.Y, 0.0);
		const double D = FMath::Sqrt(Dx * Dx + Dy * Dy);
		const double T = FMath::Clamp(D / (Width * 0.9), 0.0, 1.0);
		const double Rise = FMath::Pow(FMath::SmoothStep(0.0, 1.0, T), 1.4);
		const double Big = FMath::PerlinNoise2D(FVector2D(X / (Width * 0.45) + Seed, Y / (Width * 0.45) - Seed)) * 0.5 + 0.5;
		const double Fine = FMath::PerlinNoise2D(FVector2D(X / (Width * 0.12) - Seed, Y / (Width * 0.12) + Seed));
		const double Rolling = FMath::PerlinNoise2D(FVector2D(X / 180.0 + Seed, Y / 180.0)) * 6.0 * FMath::SmoothStep(0.0, 120.0, D) * (1.0 - T);
		return (Peak * Rise * (0.3 + 0.7 * Big) * (1.0 + 0.18 * Fine) + Rolling) * 100.0;
	};
	TArray<float> Heights;
	Heights.SetNumUninitialized(NX * NY);
	for (int32 IY = 0; IY < NY; ++IY)
	{
		for (int32 IX = 0; IX < NX; ++IX)
		{
			Heights[IY * NX + IX] = static_cast<float>(Height(Xs[IX], Ys[IY]));
		}
	}
	// 재질 — 바닥이 아스팔트 · 콘크리트 · 나무(실내 바닥)인 맵 둘레는 풀밭
	FName MaterialName = !Spec.OutskirtMaterial.IsNone() ? Spec.OutskirtMaterial : !Spec.TerrainMaterial.IsNone() ? Spec.TerrainMaterial : Spec.FloorMaterial;
	if (MaterialName.IsNone() || MaterialName == TEXT("Asphalt") || MaterialName == TEXT("Concrete") || MaterialName == TEXT("Wood") || MaterialName == TEXT("Metal"))
	{
		MaterialName = TEXT("Grass");
	}
	UMaterialInterface* Material = GetDefault<ULevelBuilderSettings>()->FindMaterial(MaterialName);
	/**
	 * 바깥 땅 재질(`M_CB_Outskirt2`)은 맵 가장자리에서 마른 풀 얼룩을 0에서 살린다 — 맵 안 칠은 가장자리 띠에서 순수 풀로 잦아드니 경계 양쪽이 같은 색
	 * (대기열 955 — 사용자 "페인팅은 좋은데 그 뒷배경 랜드스케이프랑 이어지지 않아"). 그 값이 없는 재질(옛 풀 · 모래)에는 넣어도 아무 일 없다.
	 */
	if (Material)
	{
		UMaterialInstanceDynamic* Dynamic = UMaterialInstanceDynamic::Create(Material, this);
		const FVector Origin = GetActorLocation();
		Dynamic->SetScalarParameterValue(TEXT("MapCenterX"), Origin.X);
		Dynamic->SetScalarParameterValue(TEXT("MapCenterY"), Origin.Y);
		Dynamic->SetScalarParameterValue(TEXT("MapHalfX"), Spec.Size.X * 50.0);
		Dynamic->SetScalarParameterValue(TEXT("MapHalfY"), Spec.Size.Y * 50.0);
		Material = Dynamic;
	}
	// 띠 넷 — 북 · 남은 전체 폭, 동 · 서는 그 사이. 띠마다 격자 칸 범위
	const int32 OuterX = Xs.IndexOfByPredicate([&Half](double V) { return V >= -Half.X - 0.01; });
	const int32 OuterY = Ys.IndexOfByPredicate([&Half](double V) { return V >= -Half.Y - 0.01; });
	const int32 InnerX1 = NX - 1 - OuterX;
	const int32 InnerY1 = NY - 1 - OuterY;
	const FIntRect Bands[4] = {
		FIntRect(0, InnerY1, NX - 1, NY - 1), FIntRect(0, 0, NX - 1, OuterY),
		FIntRect(InnerX1, OuterY, NX - 1, InnerY1), FIntRect(0, OuterY, OuterX, InnerY1) };
	while (OutskirtChunks.Num() < 4)
	{
		UProceduralMeshComponent* Chunk = NewObject<UProceduralMeshComponent>(this, *FString::Printf(TEXT("Outskirt_%d"), OutskirtChunks.Num()), RF_Transient);
		Chunk->SetNetAddressable();
		Chunk->SetupAttachment(GetRootComponent());
		Chunk->bUseComplexAsSimpleCollision = true;
		Chunk->bUseAsyncCooking = true;
		Chunk->SetCollisionProfileName(TEXT("BlockAll"));
		// 걸을 수 없는 곳 — 내비가 이것을 훑으면 8km 맵 둘레 수십 km²를 굽는다
		Chunk->SetCanEverAffectNavigation(false);
		// 먼 산이 해 그림자를 드리우면 그림자 거리 · 칸을 넓게 써야 한다(저사양) — 받기만
		Chunk->SetCastShadow(false);
		Chunk->RegisterComponent();
		OutskirtChunks.Add(Chunk);
	}
	int32 Triangles = 0;
	for (int32 Band = 0; Band < 4; ++Band)
	{
		const FIntRect R = Bands[Band];
		const int32 W = R.Max.X - R.Min.X + 1;
		TArray<FVector> Vertices;
		TArray<int32> Tris;
		TArray<FVector> Normals;
		TArray<FVector2D> UVs;
		for (int32 IY = R.Min.Y; IY <= R.Max.Y; ++IY)
		{
			for (int32 IX = R.Min.X; IX <= R.Max.X; ++IX)
			{
				Vertices.Add(FVector(Xs[IX] * 100.0, Ys[IY] * 100.0, Heights[IY * NX + IX]));
				// 지형과 같은 UV(맵 남서 구석부터 4m에 1) — 가장자리에서 무늬가 이어진다
				UVs.Add(FVector2D((Xs[IX] + Half.X) / 4.0, (Ys[IY] + Half.Y) / 4.0));
				const int32 L = FMath::Max(0, IX - 1);
				const int32 Rt = FMath::Min(NX - 1, IX + 1);
				const int32 Dn = FMath::Max(0, IY - 1);
				const int32 Up = FMath::Min(NY - 1, IY + 1);
				const double Sx = (Xs[Rt] - Xs[L]) * 100.0;
				const double Sy = (Ys[Up] - Ys[Dn]) * 100.0;
				const double Gx = (Heights[IY * NX + Rt] - Heights[IY * NX + L]) / FMath::Max(Sx, 1.0);
				const double Gy = (Heights[Up * NX + IX] - Heights[Dn * NX + IX]) / FMath::Max(Sy, 1.0);
				Normals.Add(FVector(-Gx, -Gy, 1.0).GetSafeNormal());
			}
		}
		for (int32 Y = 0; Y < R.Max.Y - R.Min.Y; ++Y)
		{
			for (int32 X = 0; X < R.Max.X - R.Min.X; ++X)
			{
				const int32 I = Y * W + X;
				Tris.Append({ I, I + W, I + 1, I + 1, I + W, I + W + 1 });
			}
		}
		Triangles += Tris.Num() / 3;
		UProceduralMeshComponent* Chunk = OutskirtChunks[Band];
		Chunk->CreateMeshSection(0, Vertices, Tris, Normals, UVs, TArray<FColor>(), TArray<FProcMeshTangent>(), true);
		if (Material)
		{
			Chunk->SetMaterial(0, Material);
		}
		Chunk->UpdateBounds();
	}
	UE_LOG(LogLevelBuilder, Log, TEXT("%s: 바깥 땅 폭 %.0fm · 산 %.0fm · 칸 %.0fm · 삼각형 %d(%s)"), *Spec.Name, Width, Peak, CellTarget, Triangles, *MaterialName.ToString());
}

float ALevelBuilderInstance::GetTerrainHeight(const FVector2D& LocalCm) const
{
	// 손으로 다듬은 땅이 있으면 그 높이 — 충돌이 아직 없거나(로딩 순서) 랜드스케이프 밖이면 스펙 높이로 떨어진다
	if (const ALandscapeProxy* Landscape = Cast<ALandscapeProxy>(GroundLandscape.Get()))
	{
		const FVector World = GetActorTransform().TransformPosition(FVector(LocalCm, 0.0));
		if (const TOptional<float> Height = Landscape->GetHeightAtLocation(World); Height.IsSet())
		{
			return Height.GetValue() - static_cast<float>(GetActorLocation().Z);
		}
	}
	if (TerrainNX < 2 || TerrainNY < 2 || TerrainHeights.Num() != TerrainNX * TerrainNY)
	{
		return 0.f;
	}
	const double Cell = Spec.TerrainCell * 100.0;
	const double Fx = (LocalCm.X + Spec.Size.X * 50.0) / Cell;
	const double Fy = (LocalCm.Y + Spec.Size.Y * 50.0) / Cell;
	if (Fx < 0.0 || Fy < 0.0 || Fx > TerrainNX - 1 || Fy > TerrainNY - 1)
	{
		return 0.f;
	}
	const int32 X0 = FMath::Min(FMath::FloorToInt(Fx), TerrainNX - 2);
	const int32 Y0 = FMath::Min(FMath::FloorToInt(Fy), TerrainNY - 2);
	const float Ax = static_cast<float>(Fx - X0);
	const float Ay = static_cast<float>(Fy - Y0);
	const float H00 = TerrainHeights[Y0 * TerrainNX + X0];
	const float H10 = TerrainHeights[Y0 * TerrainNX + X0 + 1];
	const float H01 = TerrainHeights[(Y0 + 1) * TerrainNX + X0];
	const float H11 = TerrainHeights[(Y0 + 1) * TerrainNX + X0 + 1];
	return FMath::Lerp(FMath::Lerp(H00, H10, Ax), FMath::Lerp(H01, H11, Ax), Ay);
}

TArray<float> ALevelBuilderInstance::SampleSpecTerrain(float QuadCm, int32 QuadsX, int32 QuadsY) const
{
	TArray<float> Out;
	Out.Init(0.f, (QuadsX + 1) * (QuadsY + 1));
	int32 NX = 0;
	int32 NY = 0;
	const TArray<float> Grid = ComputeTerrainHeights(Spec, NX, NY);
	if (NX < 2 || NY < 2 || Grid.Num() != NX * NY)
	{
		return Out;
	}
	const double Cell = Spec.TerrainCell * 100.0;
	for (int32 Y = 0; Y <= QuadsY; ++Y)
	{
		for (int32 X = 0; X <= QuadsX; ++X)
		{
			// 스펙 격자도 맵 남서 구석부터 — 같은 자리를 겹선형으로
			const double Fx = FMath::Clamp(X * QuadCm / Cell, 0.0, double(NX - 1));
			const double Fy = FMath::Clamp(Y * QuadCm / Cell, 0.0, double(NY - 1));
			const int32 X0 = FMath::Min(FMath::FloorToInt(Fx), NX - 2);
			const int32 Y0 = FMath::Min(FMath::FloorToInt(Fy), NY - 2);
			const float Ax = static_cast<float>(Fx - X0);
			const float Ay = static_cast<float>(Fy - Y0);
			const float H0 = FMath::Lerp(Grid[Y0 * NX + X0], Grid[Y0 * NX + X0 + 1], Ax);
			const float H1 = FMath::Lerp(Grid[(Y0 + 1) * NX + X0], Grid[(Y0 + 1) * NX + X0 + 1], Ax);
			Out[Y * (QuadsX + 1) + X] = FMath::Lerp(H0, H1, Ay);
		}
	}
	return Out;
}

FName ALevelBuilderInstance::GetGroundMaterialName() const
{
	if (Spec.bTerrain && !Spec.TerrainMaterial.IsNone())
	{
		return Spec.TerrainMaterial;
	}
	if (!Spec.FloorMaterial.IsNone())
	{
		return Spec.FloorMaterial;
	}
	const ULevelBuilderSettings* Settings = GetDefault<ULevelBuilderSettings>();
	return Settings && Settings->LayerMaterials.IsValidIndex(LBBuild::Floor) ? Settings->LayerMaterials[LBBuild::Floor] : NAME_None;
}
