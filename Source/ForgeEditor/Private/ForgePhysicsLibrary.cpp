#include "ForgePhysicsLibrary.h"

#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/ConstraintInstance.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/PhysicsConstraintTemplate.h"
#include "PhysicsEngine/SkeletalBodySetup.h"

namespace
{
	const TCHAR* MotionLetter(EAngularConstraintMotion Motion)
	{
		return Motion == ACM_Free ? TEXT("F") : Motion == ACM_Locked ? TEXT("X") : TEXT("L");
	}

	EAngularConstraintMotion MotionFor(float Degrees)
	{
		return Degrees <= 0.f ? ACM_Locked : Degrees >= 180.f ? ACM_Free : ACM_Limited;
	}

	USkeletalBodySetup* FindBody(UPhysicsAsset* Asset, FName Bone)
	{
		const int32 Index = Asset ? Asset->FindBodyIndex(Bone) : INDEX_NONE;
		return Asset && Asset->SkeletalBodySetups.IsValidIndex(Index) ? Asset->SkeletalBodySetups[Index].Get() : nullptr;
	}
}

FString UForgePhysicsLibrary::DescribePhysicsAsset(UPhysicsAsset* Asset)
{
	if (!Asset)
	{
		return TEXT("(피직스 에셋 없음)");
	}
	FString Out = FString::Printf(TEXT("asset %s bodies=%d joints=%d\n"), *Asset->GetPathName(), Asset->SkeletalBodySetups.Num(), Asset->ConstraintSetup.Num());
	float Total = 0.f;
	for (const TObjectPtr<USkeletalBodySetup>& Body : Asset->SkeletalBodySetups)
	{
		if (!Body)
		{
			continue;
		}
		const FKAggregateGeom& Geom = Body->AggGeom;
		FString Shapes;
		auto Add = [&Shapes](const TCHAR* Name, int32 Count)
		{
			if (Count > 0)
			{
				Shapes += FString::Printf(TEXT("%s%s%s"), Shapes.IsEmpty() ? TEXT("") : TEXT("+"), Name, Count > 1 ? *FString::Printf(TEXT("x%d"), Count) : TEXT(""));
			}
		};
		Add(TEXT("sphere"), Geom.SphereElems.Num());
		Add(TEXT("box"), Geom.BoxElems.Num());
		Add(TEXT("capsule"), Geom.SphylElems.Num());
		Add(TEXT("tapered"), Geom.TaperedCapsuleElems.Num());
		Add(TEXT("convex"), Geom.ConvexElems.Num());
		const float Mass = Body->CalculateMass(nullptr);
		Total += Mass;
		Out += FString::Printf(TEXT("body %-18s %-16s mass=%.2f%s lin=%.2f ang=%.2f %s\n"), *Body->BoneName.ToString(), *Shapes, Mass,
			Body->DefaultInstance.bOverrideMass ? TEXT("(덮어씀)") : TEXT(""), Body->DefaultInstance.LinearDamping, Body->DefaultInstance.AngularDamping,
			Body->PhysicsType == PhysType_Kinematic ? TEXT("kinematic") : Body->PhysicsType == PhysType_Simulated ? TEXT("simulated") : TEXT(""));
	}
	Out += FString::Printf(TEXT("mass_total %.1f kg\n"), Total);
	for (const TObjectPtr<UPhysicsConstraintTemplate>& Template : Asset->ConstraintSetup)
	{
		if (!Template)
		{
			continue;
		}
		const FConstraintInstance& C = Template->DefaultInstance;
		const FConstraintProfileProperties& P = C.ProfileInstance;
		const FConstraintDrive& Slerp = P.AngularDrive.SlerpDrive;
		Out += FString::Printf(TEXT("joint %-18s <- %-18s swing1=%s%.0f swing2=%s%.0f twist=%s%.0f drive=%s %.0f/%.0f\n"), *C.ConstraintBone1.ToString(), *C.ConstraintBone2.ToString(),
			MotionLetter(P.ConeLimit.Swing1Motion), P.ConeLimit.Swing1LimitDegrees, MotionLetter(P.ConeLimit.Swing2Motion), P.ConeLimit.Swing2LimitDegrees,
			MotionLetter(P.TwistLimit.TwistMotion), P.TwistLimit.TwistLimitDegrees,
			P.AngularDrive.AngularDriveMode == EAngularDriveMode::SLERP ? TEXT("slerp") : TEXT("twistswing"), Slerp.Stiffness, Slerp.Damping);
	}
	return Out;
}

bool UForgePhysicsLibrary::SetConstraintLimits(UPhysicsAsset* Asset, FName ChildBone, float Swing1Degrees, float Swing2Degrees, float TwistDegrees)
{
	if (!Asset)
	{
		return false;
	}
	for (const TObjectPtr<UPhysicsConstraintTemplate>& Template : Asset->ConstraintSetup)
	{
		if (!Template || Template->DefaultInstance.ConstraintBone1 != ChildBone)
		{
			continue;
		}
		Template->Modify();
		FConstraintInstance& C = Template->DefaultInstance;
		if (Swing1Degrees >= 0.f)
		{
			C.SetAngularSwing1Limit(MotionFor(Swing1Degrees), FMath::Min(Swing1Degrees, 180.f));
		}
		if (Swing2Degrees >= 0.f)
		{
			C.SetAngularSwing2Limit(MotionFor(Swing2Degrees), FMath::Min(Swing2Degrees, 180.f));
		}
		if (TwistDegrees >= 0.f)
		{
			C.SetAngularTwistLimit(MotionFor(TwistDegrees), FMath::Min(TwistDegrees, 180.f));
		}
		// 프로필(에디터가 보여 주는 기본 값 묶음)에도 같은 값을 — 안 맞추면 에디터에서 프로필을 다시 고르는 순간 옛 값으로 돌아간다
		Template->SetDefaultProfile(C);
		Asset->MarkPackageDirty();
		return true;
	}
	return false;
}

bool UForgePhysicsLibrary::SetBodyMass(UPhysicsAsset* Asset, FName Bone, float MassKg)
{
	USkeletalBodySetup* Body = FindBody(Asset, Bone);
	if (!Body)
	{
		return false;
	}
	Body->Modify();
	Body->DefaultInstance.bOverrideMass = MassKg > 0.f;
	if (MassKg > 0.f)
	{
		Body->DefaultInstance.SetMassOverride(MassKg);
	}
	Asset->MarkPackageDirty();
	return true;
}

bool UForgePhysicsLibrary::SetBodyDamping(UPhysicsAsset* Asset, FName Bone, float LinearDamping, float AngularDamping)
{
	USkeletalBodySetup* Body = FindBody(Asset, Bone);
	if (!Body)
	{
		return false;
	}
	Body->Modify();
	if (LinearDamping >= 0.f)
	{
		Body->DefaultInstance.LinearDamping = LinearDamping;
	}
	if (AngularDamping >= 0.f)
	{
		Body->DefaultInstance.AngularDamping = AngularDamping;
	}
	Asset->MarkPackageDirty();
	return true;
}
