#include "ForgeMeshLibrary.h"

#include "Editor.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkinnedAssetCommon.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSourceData.h"
#include "Interfaces/ITargetPlatform.h"
#include "Interfaces/ITargetPlatformManagerModule.h"
#include "LODUtilities.h"
#include "Rendering/SkeletalMeshModel.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "RenderingThread.h"
#include "SkinnedAssetCompiler.h"
#include "StaticMeshCompiler.h"
#include "StaticMeshResources.h"
#include "Subsystems/AssetEditorSubsystem.h"

namespace
{
	/** 에셋 창이 열려 있으면 굽지 않는다 — 리덕션이 렌더 자원을 갈아 끼우는 동안 그 창이 같은 자원을 그리면 렌더 스레드가 죽는다(MeshLodBaker에서 밟은 것). */
	bool IsOpenInEditor(const UObject* Asset)
	{
		if (!GEditor)
		{
			return false;
		}
		if (UAssetEditorSubsystem* Editors = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>())
		{
			for (const UObject* Open : Editors->GetAllEditedAssets())
			{
				if (Open == Asset)
				{
					return true;
				}
			}
		}
		return false;
	}
}

bool UForgeMeshLibrary::SetStaticMeshReducedLODs(UStaticMesh* Mesh, const TArray<float>& PercentTriangles, float PixelError)
{
	if (!Mesh || !Mesh->IsMeshDescriptionValid(0))
	{
		UE_LOG(LogTemp, Warning, TEXT("[ForgeLOD] %s: 원본 메쉬 데이터가 없다"), Mesh ? *Mesh->GetName() : TEXT("None"));
		return false;
	}
	if (IsOpenInEditor(Mesh) || (GEditor && GEditor->PlayWorld))
	{
		UE_LOG(LogTemp, Warning, TEXT("[ForgeLOD] %s: 에셋 창이 열려 있거나 플레이 중 — 건너뜀"), *Mesh->GetName());
		return false;
	}
	if (Mesh->IsNaniteEnabled())
	{
		// 나나이트 메쉬는 LOD 칸을 안 쓴다(클러스터가 알아서 줄인다) — 넣어 봐야 무게만 는다.
		UE_LOG(LogTemp, Log, TEXT("[ForgeLOD] %s: 나나이트 — 건너뜀"), *Mesh->GetName());
		return true;
	}

	FStaticMeshCompilingManager::Get().FinishCompilation({ Mesh });
	Mesh->Modify();
	Mesh->PreEditChange(nullptr);
	FlushRenderingCommands();

	// 손으로 가져온 LOD(칸에 원본이 따로 있다)가 원하는 수 너머에 있으면 그 칸까지 둔다 — 말없이 지우지 않는다.
	int32 Want = PercentTriangles.Num() + 1;
	for (int32 Lod = Want; Lod < Mesh->GetNumSourceModels(); ++Lod)
	{
		if (Mesh->IsMeshDescriptionValid(Lod))
		{
			Want = Lod + 1;
		}
	}
	Mesh->SetNumSourceModels(Want);
	for (int32 Lod = 1; Lod < Want; ++Lod)
	{
		if (Mesh->IsMeshDescriptionValid(Lod) || !PercentTriangles.IsValidIndex(Lod - 1))
		{
			continue;
		}
		FStaticMeshSourceModel& Model = Mesh->GetSourceModel(Lod);
		FMeshReductionSettings& R = Model.ReductionSettings;
		R.TerminationCriterion = EStaticMeshReductionTerimationCriterion::Triangles;
		R.PercentTriangles = FMath::Clamp(PercentTriangles[Lod - 1] / 100.f, 0.01f, 1.f);
		R.PercentVertices = 1.f;
		R.BaseLODModel = 0;
		R.PixelError = FMath::Max(PixelError, 0.5f);
		// 로우폴리 단색 — 모서리(모따기)가 모양의 전부라 테두리와 음영을 붙든다. 텍스처가 없으니 UV는 신경 안 쓴다.
		R.SilhouetteImportance = EMeshFeatureImportance::Highest;
		R.ShadingImportance = EMeshFeatureImportance::High;
		R.TextureImportance = EMeshFeatureImportance::Lowest;
		// 블렌더가 각도로 굳혀 보낸 음영을 줄인 뒤에도 같은 문턱으로 다시 세운다(안 하면 줄인 면이 둥글게 번진다).
		R.bRecalculateNormals = true;
		R.HardAngleThreshold = 60.f;
		R.WeldingThreshold = 0.f;
		// 첫 LOD는 줄인 것이 아니라 원본의 음영 그대로여야 한다 — 빌드 설정은 LOD0 것을 물려받는다.
		Model.BuildSettings = Mesh->GetSourceModel(0).BuildSettings;
	}
	Mesh->bAutoComputeLODScreenSize = true;

	// PostEditChange가 빌드한다. 실패해도 불러야 렌더 자원이 반쯤 뜯긴 채로 남지 않는다.
	Mesh->PostEditChange();
	FStaticMeshCompilingManager::Get().FinishCompilation({ Mesh });
	Mesh->MarkPackageDirty();
	return Mesh->GetRenderData() && Mesh->GetRenderData()->LODResources.Num() == Want;
}

bool UForgeMeshLibrary::SetSkeletalMeshReducedLODs(USkeletalMesh* Mesh, const TArray<float>& PercentTriangles, const TArray<float>& ScreenSizes)
{
	if (!Mesh || !Mesh->GetImportedModel() || Mesh->GetImportedModel()->LODModels.Num() == 0 || !Mesh->GetSkeleton())
	{
		UE_LOG(LogTemp, Warning, TEXT("[ForgeLOD] %s: 원본 메쉬 데이터나 스켈레톤이 없다"), Mesh ? *Mesh->GetName() : TEXT("None"));
		return false;
	}
	if (IsOpenInEditor(Mesh) || (GEditor && GEditor->PlayWorld))
	{
		UE_LOG(LogTemp, Warning, TEXT("[ForgeLOD] %s: 에셋 창이 열려 있거나 플레이 중 — 건너뜀"), *Mesh->GetName());
		return false;
	}
	const ITargetPlatform* Platform = GetTargetPlatformManagerRef().GetRunningTargetPlatform();
	if (!Platform)
	{
		return false;
	}

	FSkinnedAssetCompilingManager::Get().FinishCompilation({ Mesh });
	const int32 Want = FMath::Clamp(PercentTriangles.Num() + 1, 1, 8);

	// 렌더 스레드를 먼저 비운다 — PreEditChange가 자원을 떼고 PostEditChange가 다시 붙인다(MeshLodBaker와 같은 순서).
	Mesh->PreEditChange(nullptr);
	FlushRenderingCommands();
	Mesh->Modify();
	while (Mesh->GetLODNum() < Want)
	{
		Mesh->AddLODInfo();
	}
	float Screen = 0.3f;
	for (int32 Lod = 1; Lod < Want; ++Lod)
	{
		FSkeletalMeshLODInfo* Info = Mesh->GetLODInfo(Lod);
		if (!Info)
		{
			continue;
		}
		Screen = ScreenSizes.IsValidIndex(Lod - 1) ? ScreenSizes[Lod - 1] : Screen * 0.5f;
		Info->ReductionSettings.TerminationCriterion = SMTC_NumOfTriangles;
		Info->ReductionSettings.NumOfTrianglesPercentage = FMath::Clamp(PercentTriangles[Lod - 1] / 100.f, 0.01f, 1.f);
		Info->ReductionSettings.BaseLOD = 0;
		Info->ReductionSettings.bRemapMorphTargets = true;
		Info->ReductionSettings.SilhouetteImportance = SMOI_Highest;
		Info->ReductionSettings.ShadingImportance = SMOI_High;
		Info->ReductionSettings.TextureImportance = SMOI_Lowest;
		// 스킨 무게를 네 뼈까지 그대로 — 줄이면 멀리서 팔꿈치 · 어깨가 뚝 꺾인다(장비가 살을 뚫는 것도 이것).
		Info->ReductionSettings.MaxBonesPerVertex = 4;
		Info->ScreenSize = FPerPlatformFloat(Screen);
		// 경계에서 LOD가 깜빡이는 것을 막는 여유.
		Info->LODHysteresis = 0.02f;
	}
	const bool bOk = FLODUtilities::RegenerateLOD(Mesh, Platform, Want, true, false);
	Mesh->PostEditChange();
	FSkinnedAssetCompilingManager::Get().FinishCompilation({ Mesh });
	Mesh->MarkPackageDirty();
	if (!bOk)
	{
		UE_LOG(LogTemp, Warning, TEXT("[ForgeLOD] %s: 리덕션 실패(SkeletalReduction 플러그인이 꺼져 있을 수 있다)"), *Mesh->GetName());
	}
	return bOk;
}

bool UForgeMeshLibrary::SetSkeletalMeshLODMaterialMap(USkeletalMesh* Mesh, int32 LodIndex, const TArray<int32>& SectionToSlot)
{
	FSkeletalMeshLODInfo* Info = Mesh ? Mesh->GetLODInfo(LodIndex) : nullptr;
	if (!Info || IsOpenInEditor(Mesh) || (GEditor && GEditor->PlayWorld))
	{
		return false;
	}
	FSkinnedAssetCompilingManager::Get().FinishCompilation({ Mesh });
	Mesh->PreEditChange(nullptr);
	FlushRenderingCommands();
	Mesh->Modify();
	Info->LODMaterialMap = SectionToSlot;
	Mesh->PostEditChange();
	FSkinnedAssetCompilingManager::Get().FinishCompilation({ Mesh });
	Mesh->MarkPackageDirty();
	return true;
}

FString UForgeMeshLibrary::DescribeMeshLODs(UObject* Mesh)
{
	TArray<FString> Parts;
	if (UStaticMesh* Static = Cast<UStaticMesh>(Mesh))
	{
		FStaticMeshCompilingManager::Get().FinishCompilation({ Static });
		if (const FStaticMeshRenderData* Data = Static->GetRenderData())
		{
			for (int32 Lod = 0; Lod < Data->LODResources.Num(); ++Lod)
			{
				Parts.Add(FString::Printf(TEXT("%d@%.3f"), Data->LODResources[Lod].GetNumTriangles(), Data->ScreenSize[Lod].Default));
			}
		}
	}
	else if (USkeletalMesh* Skel = Cast<USkeletalMesh>(Mesh))
	{
		FSkinnedAssetCompilingManager::Get().FinishCompilation({ Skel });
		if (const FSkeletalMeshRenderData* Data = Skel->GetResourceForRendering())
		{
			for (int32 Lod = 0; Lod < Data->LODRenderData.Num(); ++Lod)
			{
				const FSkeletalMeshLODInfo* Info = Skel->GetLODInfo(Lod);
				Parts.Add(FString::Printf(TEXT("%d@%.3f"), Data->LODRenderData[Lod].GetTotalFaces(), Info ? Info->ScreenSize.Default : 0.f));
			}
		}
	}
	return FString::Join(Parts, TEXT(" "));
}

int32 UForgeMeshLibrary::GetMeshLODCount(UObject* Mesh)
{
	if (const UStaticMesh* Static = Cast<UStaticMesh>(Mesh))
	{
		return Static->GetNumSourceModels();
	}
	if (const USkeletalMesh* Skel = Cast<USkeletalMesh>(Mesh))
	{
		return Skel->GetLODNum();
	}
	return 0;
}

int32 UForgeMeshLibrary::SetStaticMeshBuildFlags(UStaticMesh* Mesh, bool bGenerateLightmapUVs, bool bFullPrecisionUVs, bool bRecomputeNormals, bool bRecomputeTangents)
{
	if (!Mesh || Mesh->GetNumSourceModels() == 0)
	{
		return -1;
	}
	FStaticMeshCompilingManager::Get().FinishCompilation({ Mesh });
	Mesh->Modify();
	FMeshBuildSettings& Build = Mesh->GetSourceModel(0).BuildSettings;
	Build.bGenerateLightmapUVs = bGenerateLightmapUVs;
	Build.bUseFullPrecisionUVs = bFullPrecisionUVs;
	Build.bRecomputeNormals = bRecomputeNormals;
	Build.bRecomputeTangents = bRecomputeTangents;
	Mesh->Build(true);
	FStaticMeshCompilingManager::Get().FinishCompilation({ Mesh });
	Mesh->MarkPackageDirty();
	return Mesh->GetNumUVChannels(0);
}
