// Level Builder

#include "LevelBuilderSettings.h"

#include "PhysicalMaterials/PhysicalMaterial.h"

#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

ULevelBuilderSettings::ULevelBuilderSettings()
{
	// 엔진 기본 상자 · 재질 — 아무 프로젝트에나 있다. 블록아웃은 예쁠 필요가 없고, 어디서나 서야 한다.
	BlockMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Engine/BasicShapes/Cube.Cube")));
	BlockMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")));
}

const FLBKindMapping* ULevelBuilderSettings::FindKind(FName Kind) const
{
	return Kinds.FindByPredicate([Kind](const FLBKindMapping& Mapping) { return Mapping.Kind == Kind; });
}

UPhysicalMaterial* ULevelBuilderSettings::FindPhysicalMaterial(FName Name) const
{
	for (const FLBMaterialAlias& Alias : Materials)
	{
		if (!Name.IsNone() && Alias.Name == Name)
		{
			return Alias.PhysicalMaterial.LoadSynchronous();
		}
	}
	return nullptr;
}

UMaterialInterface* ULevelBuilderSettings::FindMaterial(FName Name) const
{
	if (Name.IsNone())
	{
		return nullptr;
	}
	for (const FLBMaterialAlias& Alias : Materials)
	{
		if (Alias.Name == Name)
		{
			return Alias.Material.LoadSynchronous();
		}
	}
	return nullptr;
}

const FLBPropMapping* ULevelBuilderSettings::FindProp(FName Name) const
{
	return Props.FindByPredicate([Name](const FLBPropMapping& Entry) { return Entry.Name == Name; });
}

const FLBCoverStyle* ULevelBuilderSettings::FindCoverStyle(FName Material, bool bHigh) const
{
	if (const FLBCoverStyle* Exact = CoverStyles.FindByPredicate([Material, bHigh](const FLBCoverStyle& S) { return S.bHigh == bHigh && S.Material == Material; }))
	{
		return Exact;
	}
	return nullptr;
}
