#include "ForgeMaterialLibrary.h"

#include "Materials/Material.h"
#include "Materials/MaterialExpression.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"

namespace
{
	bool ResolveProperty(const FString& Name, EMaterialProperty& Out)
	{
		const UEnum* Enum = StaticEnum<EMaterialProperty>();
		const FString Key = Name.StartsWith(TEXT("MP_")) ? Name : TEXT("MP_") + Name;
		const int64 Value = Enum ? Enum->GetValueByNameString(Key) : INDEX_NONE;
		if (Value == INDEX_NONE)
		{
			return false;
		}
		Out = EMaterialProperty(Value);
		return true;
	}
}

TArray<UMaterialExpression*> UForgeMaterialLibrary::GetMaterialExpressions(UMaterial* Material)
{
	TArray<UMaterialExpression*> Out;
	if (Material)
	{
		for (const TObjectPtr<UMaterialExpression>& Expression : Material->GetExpressions())
		{
			if (Expression)
			{
				Out.Add(Expression);
			}
		}
	}
	return Out;
}

TArray<UMaterialExpression*> UForgeMaterialLibrary::FindMaterialExpressionsOfClass(UMaterial* Material, TSubclassOf<UMaterialExpression> ExpressionClass)
{
	TArray<UMaterialExpression*> Out;
	for (UMaterialExpression* Expression : GetMaterialExpressions(Material))
	{
		if (!ExpressionClass || Expression->IsA(ExpressionClass))
		{
			Out.Add(Expression);
		}
	}
	return Out;
}

bool UForgeMaterialLibrary::ConnectMaterialPropertyByName(UMaterialExpression* From, const FString& FromOutputName, const FString& PropertyName)
{
	EMaterialProperty Property;
	return From && ResolveProperty(PropertyName, Property) && UMaterialEditingLibrary::ConnectMaterialProperty(From, FromOutputName, Property);
}

UMaterialExpression* UForgeMaterialLibrary::GetMaterialPropertyInputByName(UMaterial* Material, const FString& PropertyName, FString& OutOutputName)
{
	OutOutputName.Reset();
	EMaterialProperty Property;
	if (!Material || !ResolveProperty(PropertyName, Property))
	{
		return nullptr;
	}
	UMaterialExpression* Node = UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, Property);
	if (Node)
	{
		OutOutputName = UMaterialEditingLibrary::GetMaterialPropertyInputNodeOutputName(Material, Property);
	}
	return Node;
}

TArray<FString> UForgeMaterialLibrary::GetMaterialCompileErrors(UMaterial* Material)
{
	TArray<FString> Out;
	if (!Material)
	{
		Out.Add(TEXT("재질 없음"));
		return Out;
	}
	Material->ForceRecompileForRendering();
	if (FMaterialResource* Resource = Material->GetMaterialResource(ERHIFeatureLevel::SM5))
	{
		Resource->FinishCompilation();
		Out.Append(Resource->GetCompileErrors());
	}
	else
	{
		Out.Add(TEXT("재질 리소스 없음"));
	}
	return Out;
}
