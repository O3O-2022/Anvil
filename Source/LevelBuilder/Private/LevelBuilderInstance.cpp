// Level Builder

#include "LevelBuilderInstance.h"

#include "AI/NavigationSystemBase.h"
#include "Components/BrushComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "LevelBuilderSettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "Net/UnrealNetwork.h"
#include "PhysicsEngine/BodySetup.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogLevelBuilder, Log, All);

namespace LBBuild
{
	/** 층 — 순서가 곧 `BlockLayers` 번호다. 색은 사람이 그 위에서 가장 잘 보이는 순서(바닥이 가장 어둡다). */
	enum ELayer : int32 { Floor, Wall, Block, CoverLow, CoverHigh, Platform, Count };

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
		default: return INDEX_NONE;
		}
	}

	/** 미터 스펙 → 상자 인스턴스(한 변 100cm 상자를 늘린다). */
	FTransform BoxTransform(const FLBShape& Shape)
	{
		const FVector Location(Shape.Center.X * 100.0, Shape.Center.Y * 100.0, (Shape.Z + Shape.Size.Z * 0.5) * 100.0);
		return FTransform(FRotator(0.0, Shape.Yaw, 0.0), Location, Shape.Size);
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
				NavMesh->FinishSpawning(FTransform::Identity);
			}
		}

		double Top = 3.0;
		for (const FLBShape& Shape : Spec.Shapes)
		{
			Top = FMath::Max(Top, Shape.Top());
		}
		ANavMeshBoundsVolume* Volume = World->SpawnActor<ANavMeshBoundsVolume>(ANavMeshBoundsVolume::StaticClass(), FTransform::Identity);
		UBrushComponent* Brush = Volume ? Volume->GetBrushComponent() : nullptr;
		if (!Brush)
		{
			return;
		}
		UBodySetup* Body = NewObject<UBodySetup>(Brush);
		FKBoxElem Box;
		Box.X = Spec.Size.X * 100.0 + 200.0;
		Box.Y = Spec.Size.Y * 100.0 + 200.0;
		Box.Z = (Top + 4.0) * 100.0;
		Box.Center = FVector(0.0, 0.0, Box.Z * 0.5 - 200.0);
		Body->AggGeom.BoxElems.Add(Box);
		Brush->BrushBodySetup = Body;
		Brush->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Brush->UpdateBounds();
		// 내비 시스템이 이미 돌고 있으면(콘솔 `LB.Build`) 직접 알린다. 시작 전이면 시스템이 스스로 모은다.
		if (UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World); Navigation && Navigation->IsInitialized())
		{
			Navigation->OnNavigationBoundsAdded(Volume);
		}
	}
}

ALevelBuilderInstance::ALevelBuilderInstance()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	// 벽은 손님이 어디 있든 있어야 한다.
	bAlwaysRelevant = true;
	SetReplicateMovement(false);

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
	Instance->FinishSpawning(FTransform::Identity);
	// 게임 액터를 지금 세운다 — BeginPlay까지 기다리면 게임 모드가 본진을 세는 순간에 아직 없다.
	Instance->SpawnGameplayActors();
	if (GetDefault<ULevelBuilderSettings>()->bBuildNavigation)
	{
		LBBuild::SetupNavigation(World, Instance->Spec);
	}
	for (const FString& Error : Instance->Errors)
	{
		UE_LOG(LogLevelBuilder, Warning, TEXT("%s: %s"), *InSpecName, *Error);
	}
	UE_LOG(LogLevelBuilder, Log, TEXT("세웠다: %s (%s) — 물건 %d개"), *InSpecName, *Path, Instance->Spec.Shapes.Num());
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
	if (HasAuthority() && World && World->IsGameWorld() && GetDefault<ULevelBuilderSettings>()->bBuildNavigation
		&& !TActorIterator<ANavMeshBoundsVolume>(World))
	{
		LBBuild::SetupNavigation(World, Spec);
	}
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
	Errors.Reset();
	if (Text.IsEmpty())
	{
		Spec = FLBLevelSpec();
	}
	else
	{
		FLevelBuilderParser::Parse(Text, Spec, Errors);
	}
	BuildGeometry();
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
	if (Spec.bFloor && BlockLayers.IsValidIndex(LBBuild::Floor))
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
		if (!BlockLayers.IsValidIndex(Layer))
		{
			continue;
		}
		UInstancedStaticMeshComponent* Target = Shape.Material.IsNone() || Shape.Material == LayerDefault(Layer)
			? BlockLayers[Layer].Get() : GetMaterialLayer(Layer, Shape.Material);
		Target->AddInstance(LBBuild::BoxTransform(Shape));
	}
	/**
	 * **내비에 다시 알린다.** 층은 비어 있을 때(생성 직후) 내비 옥트리에 등록되는데, 경계가 비어 있어 **무시된다**
	 * (`FNavigationOctree::AddNode: Empty bounds`). 인스턴스를 다 넣은 뒤 다시 알리지 않으면 벽이 내비메시를 안 깎아
	 * AI가 벽을 통과하는 길을 받는다.
	 */
	TArray<UInstancedStaticMeshComponent*> AllLayers(BlockLayers);
	AllLayers.Append(MaterialLayers);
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
			FVector(Shape.Center.X * 100.0, Shape.Center.Y * 100.0, Shape.Z * 100.0 + Mapping->ZOffset));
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
