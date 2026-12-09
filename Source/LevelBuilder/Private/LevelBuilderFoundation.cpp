// Forge · LevelBuilder — 건물 기초(대기열 86, 사용자 2026-12-04 "건물이 공중에 떠 있다").
//
// 건물은 스펙 높이(땅 0)에 서고 땅은 따로 — 스펙 지형은 칸(6 ~ 25m)으로 누르고, 랜드스케이프는 한 번 구운 뒤 손으로 다듬거나 스펙이 바뀌어도
// 다시 굽지 않는다(손질을 지키려고). 그래서 둘이 어긋난다: Valley는 대칭을 x → 점으로 바꾼 뒤 동쪽 반의 땅이 옛 자리에 눌려 있어 3층 아파트
// 한쪽 밑이 3m 비었고(`Tools/Probes/building_ground.py`), Borderland는 스펙 칸이 25m라 발자국 안이 덜 눌리고(±1.5m) 구운 땅도 스펙과 달라 5m 가까이 뜬 집이 있었다.
// 건물을 땅에 맞춰 옮기면 굳힌 문 · 거점과 어긋나서, 건물은 그대로 두고 **가장 낮은 땅까지 기초 상자를 내린다**(비탈 집의 드러난 기초처럼).
// 땅이 평평하면(5cm 안) 아무것도 세우지 않는다 — 평지 맵의 인스턴스 · 그리기 수는 그대로.

#include "LevelBuilderInstance.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "LevelBuilderSettings.h"
#include "LevelBuilderSpec.h"

DEFINE_LOG_CATEGORY_STATIC(LogLBFoundation, Log, All);

void ALevelBuilderInstance::BuildFoundation(const FLBShape& Footprint)
{
	// 발자국 칸은 땅 밑 −0.3 ~ −0.05m에 있다(`LBBuilding::Expand`) — 건물 바닥 = 칸 위 + 0.05
	const double BaseZ = Footprint.Top() + 0.05;
	// 벽 바깥면보다 10cm 넓게 — 벽 밑동을 덮어 벽과 기초 사이에 틈 줄이 안 보이고, 비탈 아래쪽에서 기초가 벽에 붙은 띠로 읽힌다
	const double HalfX = Footprint.Size.X * 0.5 + 0.1;
	const double HalfY = Footprint.Size.Y * 0.5 + 0.1;
	const FRotator Rot(0.0, Footprint.Yaw, 0.0);
	// 모서리 · 변 · 안쪽을 5×5로 — 모서리 넷만 재면 발자국 가운데를 가로지르는 골(물길 · 누른 자리 둘레)을 놓쳤다
	double Lowest = TNumericLimits<double>::Max();
	constexpr int32 Steps = 4;
	for (int32 IX = 0; IX <= Steps; ++IX)
	{
		for (int32 IY = 0; IY <= Steps; ++IY)
		{
			const FVector Local = Rot.RotateVector(FVector(HalfX * (2.0 * IX / Steps - 1.0), HalfY * (2.0 * IY / Steps - 1.0), 0.0));
			const FVector2D AtCm((Footprint.Center.X + Local.X) * 100.0, (Footprint.Center.Y + Local.Y) * 100.0);
			Lowest = FMath::Min(Lowest, static_cast<double>(GetTerrainHeight(AtCm)) / 100.0);
		}
	}
	if (Lowest > BaseZ - 0.05)
	{
		return;
	}
	// 가장 낮은 땅보다 30cm 더 — 땅 칸 사이(삼각형 · 랜드스케이프 칸)가 잰 점보다 조금 더 꺼져도 밑이 안 보이게
	const double Bottom = Lowest - 0.3;
	FLBShape Box = Footprint;
	Box.Kind = ELBShapeKind::Block;
	Box.Size = FVector(HalfX * 2.0, HalfY * 2.0, BaseZ - Bottom);
	Box.Z = Bottom;
	const ULevelBuilderSettings* Settings = GetDefault<ULevelBuilderSettings>();
	// 콘크리트 기초 — 건물 벽 재질(벽돌 · 나무)로 내리면 땅 밑까지 벽이 이어진 듯 층 하나가 더 있어 보였다
	// 층 번호 2 = `LBBuild::Block`(LevelBuilderInstance.cpp의 층 차례 — 바닥 · 벽 · 덩어리 …). 덩어리 층이라 충돌 · 내비 깎기가 벽과 같다
	constexpr int32 BlockLayerIndex = 2;
	UInstancedStaticMeshComponent* Layer = GetMaterialLayer(BlockLayerIndex, Settings->VerticalMaterial(TEXT("Concrete")));
	if (!Layer)
	{
		return;
	}
	Layer->AddInstance(FTransform(Rot, FVector(Box.Center.X * 100.0, Box.Center.Y * 100.0, (Box.Z + Box.Size.Z * 0.5) * 100.0), Box.Size));
	if (BaseZ - Lowest > 0.5)
	{
		UE_LOG(LogLBFoundation, Log, TEXT("%s: 건물 기초 (%.0f, %.0f) %.1fm 내림 — 비탈 · 땅이 스펙과 어긋남"), *Spec.Name, Footprint.Center.X, Footprint.Center.Y, BaseZ - Lowest);
	}
}
