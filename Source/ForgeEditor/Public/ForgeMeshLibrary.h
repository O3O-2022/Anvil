#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ForgeMeshLibrary.generated.h"

class UStaticMesh;
class USkeletalMesh;

/**
 * **메쉬 LOD를 스크립트로**(에디터 전용). 파이썬의 `StaticMeshEditorSubsystem` · `SkeletalMeshEditorSubsystem`은 에디터 서브시스템이라
 * 헤드리스(-run=pythonscript)에서 None이다 — 가져오기 스크립트가 끝에 LOD를 못 넣었다. 여기는 에셋만 만진다:
 *
 *     unreal.ForgeMeshLibrary.set_static_mesh_reduced_lods(mesh, [50, 25, 12.5], 6.0)
 *     unreal.ForgeMeshLibrary.set_skeletal_mesh_reduced_lods(mesh, [50, 25, 12.5], [0.15, 0.06, 0.025])
 *
 * 비율은 **원본(LOD0) 대비 삼각형 %**(LOD1부터). 저장은 부른 쪽이 한다.
 */
UCLASS()
class FORGEEDITOR_API UForgeMeshLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * 스태틱 메쉬에 줄인 LOD를 `PercentTriangles.Num()`개 넣는다(LOD0 + 그만큼). 화면 크기는 **엔진이 줄인 결과의 오차로 계산**한다
	 * (`bAutoComputeLODScreenSize` — 바퀴 · 차체처럼 크기가 제각각인 부품에 같은 숫자를 주면 작은 것이 너무 일찍 뭉개진다).
	 * `PixelError`는 1080p에서 몇 픽셀 어긋나면 넘어갈지(작을수록 늦게 넘어간다). 손으로 가져온 LOD(원본 데이터가 따로 있는 칸)는 안 지운다.
	 */
	UFUNCTION(BlueprintCallable, Category = "Forge|Mesh", meta = (ScriptName = "SetStaticMeshReducedLods"))
	static bool SetStaticMeshReducedLODs(UStaticMesh* Mesh, const TArray<float>& PercentTriangles, float PixelError = 6.f);

	/**
	 * 스켈레탈 메쉬에 줄인 LOD를 넣는다. `ScreenSizes`는 LOD1부터(비율과 같은 개수) — 모자라면 앞 값의 절반씩.
	 * 리더 포즈를 따르는 조각(장비)은 **리더의 LOD 번호를 그대로 쓴다**(엔진 `UpdateLODStatus_Internal`) — 화면 크기는 리더 것이 정한다.
	 */
	UFUNCTION(BlueprintCallable, Category = "Forge|Mesh", meta = (ScriptName = "SetSkeletalMeshReducedLods"))
	static bool SetSkeletalMeshReducedLODs(USkeletalMesh* Mesh, const TArray<float>& PercentTriangles, const TArray<float>& ScreenSizes);

	/**
	 * 스켈레탈 메쉬 LOD 하나의 "구역 번호 → 재질 칸 번호" 지도(`LODMaterialMap`)를 정한다. 같은 재질의 구역을 합쳐 칸 번호가 당겨진 LOD
	 * (A2 군복 LOD1 — 군화가 하의 칸으로 칠해졌다)를 되돌릴 때. 빈 배열이면 지도를 지운다(구역 번호 = 칸 번호)
	 */
	UFUNCTION(BlueprintCallable, Category = "Forge|Mesh", meta = (ScriptName = "SetSkeletalMeshLodMaterialMap"))
	static bool SetSkeletalMeshLODMaterialMap(USkeletalMesh* Mesh, int32 LodIndex, const TArray<int32>& SectionToSlot);

	/** LOD마다 "삼각형 수 @ 화면 크기"를 한 줄로(로그 · 점검용). 스태틱 · 스켈레탈 둘 다. */
	UFUNCTION(BlueprintCallable, Category = "Forge|Mesh", meta = (ScriptName = "DescribeMeshLods"))
	static FString DescribeMeshLODs(UObject* Mesh);

	/**
	 * LOD0 빌드 설정을 바꾸고 다시 짓는다 — 돌려주는 것은 다시 지은 뒤의 UV 채널 수. 파이썬의 `EditorStaticMeshLibrary.set_lod_build_settings`는
	 * 헤드리스(-run=pythonscript)에서 조용히 안 먹었다(라이트맵 UV가 채널 1을 덮어 VAT 정점 번호가 사라졌다, 대기열 281)
	 */
	UFUNCTION(BlueprintCallable, Category = "Forge|Mesh")
	static int32 SetStaticMeshBuildFlags(UStaticMesh* Mesh, bool bGenerateLightmapUVs, bool bFullPrecisionUVs, bool bRecomputeNormals, bool bRecomputeTangents);

	/** LOD 개수(렌더 자료 기준). 메쉬가 아니면 0. */
	UFUNCTION(BlueprintCallable, Category = "Forge|Mesh")
	static int32 GetMeshLODCount(UObject* Mesh);
};
