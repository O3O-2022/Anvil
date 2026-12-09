#include "ForgeOverrideTable.h"

#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/Class.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogForgeData, Log, All);

namespace
{
	/** 줄에서 주석이 시작하는 자리. 없으면 INDEX_NONE. `;`와 `#` 둘 다 받는다(ini 버릇 · 셸 버릇). */
	int32 CommentStart(const FString& Line)
	{
		int32 Semi = INDEX_NONE, Hash = INDEX_NONE;
		Line.FindChar(TEXT(';'), Semi);
		Line.FindChar(TEXT('#'), Hash);
		if (Semi == INDEX_NONE)
		{
			return Hash;
		}
		return Hash == INDEX_NONE ? Semi : FMath::Min(Semi, Hash);
	}

	bool ParseHeader(const FString& Line, TArray<FString>& OutNames)
	{
		FString Body = Line;
		const int32 Cut = CommentStart(Body);
		if (Cut != INDEX_NONE)
		{
			Body.LeftInline(Cut);
		}
		Body.TrimStartAndEndInline();
		if (!Body.StartsWith(TEXT("[")) || !Body.EndsWith(TEXT("]")))
		{
			return false;
		}
		OutNames.Reset();
		Body.Mid(1, Body.Len() - 2).ParseIntoArray(OutNames, TEXT(","));
		for (FString& Name : OutNames)
		{
			Name.TrimStartAndEndInline();
		}
		return true;
	}

	FProperty* Resolve(const UStruct* Struct, const FString& Path, void* Data, void*& OutValuePtr)
	{
		TArray<FString> Parts;
		Path.ParseIntoArray(Parts, TEXT("."));
		void* Container = Data;
		FProperty* Found = nullptr;
		for (int32 i = 0; i < Parts.Num(); ++i)
		{
			Found = Struct ? Struct->FindPropertyByName(FName(*Parts[i])) : nullptr;
			if (!Found)
			{
				return nullptr;
			}
			if (Container)
			{
				Container = Found->ContainerPtrToValuePtr<void>(Container);
			}
			if (i + 1 < Parts.Num())
			{
				const FStructProperty* AsStruct = CastField<FStructProperty>(Found);
				Struct = AsStruct ? AsStruct->Struct : nullptr;
			}
		}
		OutValuePtr = Container;
		return Found;
	}
}

FForgeOverrideTable& FForgeOverrideTable::Get(const FString& RelativePath)
{
	// 경로마다 하나. 게임과 에디터 창이 같은 표를 보게 — 창에서 고친 값을 저장하면 `Reload` 한 번으로 게임도 같은 값.
	static TMap<FString, TUniquePtr<FForgeOverrideTable>> Tables;
	const FString Absolute = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), RelativePath));
	TUniquePtr<FForgeOverrideTable>& Slot = Tables.FindOrAdd(Absolute);
	if (!Slot)
	{
		Slot.Reset(new FForgeOverrideTable(Absolute));
	}
	return *Slot;
}

FForgeOverrideTable::FForgeOverrideTable(const FString& InAbsolutePath)
	: AbsolutePath(InAbsolutePath)
{
	Reload();
}

void FForgeOverrideTable::Reload()
{
	Lines.Reset();
	FString Text;
	if (FFileHelper::LoadFileToString(Text, *AbsolutePath))
	{
		Text.ParseIntoArrayLines(Lines, false);
	}
	else
	{
		UE_LOG(LogForgeData, Log, TEXT("표 없음: %s"), *AbsolutePath);
	}
	ReadOverlays();
	bDirty = false;
	Parse();
}

void FForgeOverrideTable::ReadOverlays()
{
	OverlayLines.Reset();
	for (const FString& Path : OverlayPaths)
	{
		TArray<FString>& Into = OverlayLines.AddDefaulted_GetRef();
		FString OverlayText;
		if (FFileHelper::LoadFileToString(OverlayText, *Path))
		{
			OverlayText.ParseIntoArrayLines(Into, false);
			UE_LOG(LogForgeData, Log, TEXT("덧씌우는 표: %s (%d줄)"), *Path, Into.Num());
		}
	}
}

void FForgeOverrideTable::SetOverlays(const TArray<FString>& InAbsolutePaths)
{
	if (InAbsolutePaths == OverlayPaths)
	{
		return;
	}
	OverlayPaths = InAbsolutePaths;
	// 본 표의 저장 안 한 편집을 버리지 않게 덧씌운 것만 다시 읽는다
	ReadOverlays();
	Parse();
}

bool FForgeOverrideTable::Save()
{
	const FString Text = FString::Join(Lines, LINE_TERMINATOR) + LINE_TERMINATOR;
	// UTF-8(BOM 없이) — 커밋 차이에 한글 주석이 그대로 보이게.
	if (!FFileHelper::SaveStringToFile(Text, *AbsolutePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		UE_LOG(LogForgeData, Warning, TEXT("못 씀: %s"), *AbsolutePath);
		return false;
	}
	bDirty = false;
	return true;
}

bool FForgeOverrideTable::SplitLine(const FString& Line, FString& OutKey, FString& OutValue, FString& OutComment)
{
	FString Body = Line;
	OutComment.Reset();
	const int32 Cut = CommentStart(Body);
	if (Cut != INDEX_NONE)
	{
		OutComment = Body.Mid(Cut);
		Body.LeftInline(Cut);
	}
	if (!Body.Split(TEXT("="), &OutKey, &OutValue))
	{
		return false;
	}
	OutKey.TrimStartAndEndInline();
	OutValue.TrimStartAndEndInline();
	return !OutKey.IsEmpty() && !OutKey.StartsWith(TEXT("["));
}

void FForgeOverrideTable::Parse()
{
	Sections.Reset();
	Values.Reset();
	for (int32 i = 0; i < Lines.Num(); ++i)
	{
		TArray<FString> Names;
		if (ParseHeader(Lines[i], Names))
		{
			if (Sections.Num() > 0)
			{
				Sections.Last().LastLine = i - 1;
			}
			FSectionRange& Range = Sections.AddDefaulted_GetRef();
			Range.Names = MoveTemp(Names);
			Range.HeaderLine = i;
			continue;
		}
		FString Key, Value, Comment;
		if (Sections.Num() > 0 && SplitLine(Lines[i], Key, Value, Comment))
		{
			for (const FString& Name : Sections.Last().Names)
			{
				Values.FindOrAdd(Name).Emplace(Key, Value);
			}
		}
	}
	if (Sections.Num() > 0)
	{
		Sections.Last().LastLine = Lines.Num() - 1;
	}
	// 덧씌운 파일 — 값만(편집할 줄 범위는 본 표 것뿐). 같은 칸은 뒤가 이기므로 본 표 뒤에 붙이면 덧씌운 것이 이긴다
	OverlaySectionNames.Reset();
	for (const TArray<FString>& Overlay : OverlayLines)
	{
		TArray<FString> Current;
		for (const FString& Line : Overlay)
		{
			TArray<FString> Names;
			if (ParseHeader(Line, Names))
			{
				Current = MoveTemp(Names);
				for (const FString& Name : Current)
				{
					OverlaySectionNames.AddUnique(Name);
				}
				continue;
			}
			FString Key, Value, Comment;
			if (Current.Num() > 0 && SplitLine(Line, Key, Value, Comment))
			{
				for (const FString& Name : Current)
				{
					Values.FindOrAdd(Name).Emplace(Key, Value);
				}
			}
		}
	}
}

const FForgeOverrideTable::FSectionRange* FForgeOverrideTable::FindSection(const FString& Section) const
{
	for (const FSectionRange& Range : Sections)
	{
		if (Range.Names.Contains(Section))
		{
			return &Range;
		}
	}
	return nullptr;
}

FString FForgeOverrideTable::SectionNameOf(const UClass* Class)
{
	FString Name = Class ? Class->GetName() : FString();
	Name.RemoveFromStart(TEXT("SKEL_"));
	Name.RemoveFromStart(TEXT("REINST_"));
	Name.RemoveFromEnd(TEXT("_C"));
	return Name;
}

int32 FForgeOverrideTable::Apply(const UClass* Class, const UClass* StopAt, const UStruct* Struct, void* Data) const
{
	if (!Class || !Struct || !Data || Values.IsEmpty())
	{
		return 0;
	}
	TArray<const UClass*, TInlineAllocator<8>> Chain;
	for (const UClass* C = Class; C && C != StopAt; C = C->GetSuperClass())
	{
		Chain.Insert(C, 0);
	}
	int32 Applied = 0;
	for (const UClass* C : Chain)
	{
		const FString Name = SectionNameOf(C);
		const TArray<TPair<FString, FString>>* Fields = Values.Find(Name);
		if (!Fields)
		{
			continue;
		}
		for (const TPair<FString, FString>& Field : *Fields)
		{
			FString Error;
			if (SetField(Struct, Data, Field.Key, Field.Value, &Error))
			{
				++Applied;
			}
			else
			{
				UE_LOG(LogForgeData, Warning, TEXT("[%s] %s (%s)"), *Name, *Error, *FPaths::GetCleanFilename(AbsolutePath));
			}
		}
	}
	return Applied;
}

bool FForgeOverrideTable::FindValue(const FString& Section, const FString& Key, FString& OutValue) const
{
	const TArray<TPair<FString, FString>>* Fields = Values.Find(Section);
	if (!Fields)
	{
		return false;
	}
	// 뒤에서부터 — 같은 칸이 두 번이면 뒤가 이긴다(적용 순서와 같게).
	for (int32 i = Fields->Num() - 1; i >= 0; --i)
	{
		if ((*Fields)[i].Key == Key)
		{
			OutValue = (*Fields)[i].Value;
			return true;
		}
	}
	return false;
}

TArray<FString> FForgeOverrideTable::GetKeys(const FString& Section) const
{
	TArray<FString> Keys;
	if (const TArray<TPair<FString, FString>>* Fields = Values.Find(Section))
	{
		for (const TPair<FString, FString>& Field : *Fields)
		{
			Keys.AddUnique(Field.Key);
		}
	}
	return Keys;
}

TArray<FString> FForgeOverrideTable::GetSectionNames() const
{
	TArray<FString> Names;
	for (const FSectionRange& Range : Sections)
	{
		for (const FString& Name : Range.Names)
		{
			Names.AddUnique(Name);
		}
	}
	for (const FString& Name : OverlaySectionNames)
	{
		Names.AddUnique(Name);
	}
	return Names;
}

TArray<FString> FForgeOverrideTable::GetSharedWith(const FString& Section) const
{
	TArray<FString> Others;
	if (const FSectionRange* Range = FindSection(Section))
	{
		for (const FString& Name : Range->Names)
		{
			if (Name != Section)
			{
				Others.Add(Name);
			}
		}
	}
	return Others;
}

void FForgeOverrideTable::SetValue(const FString& Section, const FString& Key, const FString& Value)
{
	const FSectionRange* Range = FindSection(Section);
	if (!Range)
	{
		if (Lines.Num() > 0 && !Lines.Last().TrimStartAndEnd().IsEmpty())
		{
			Lines.Add(FString());
		}
		Lines.Add(FString::Printf(TEXT("[%s]"), *Section));
		Lines.Add(FString::Printf(TEXT("%s = %s"), *Key, *Value));
		bDirty = true;
		Parse();
		return;
	}

	int32 LastKeyLine = Range->HeaderLine;
	for (int32 i = Range->HeaderLine + 1; i <= Range->LastLine; ++i)
	{
		FString LineKey, LineValue, Comment;
		if (!SplitLine(Lines[i], LineKey, LineValue, Comment))
		{
			continue;
		}
		LastKeyLine = i;
		if (LineKey == Key)
		{
			// 값만 바꾸고 줄 끝 주석은 둔다 — 그 숫자를 왜 골랐는지가 거기 있다.
			Lines[i] = Comment.IsEmpty()
				? FString::Printf(TEXT("%s = %s"), *Key, *Value)
				: FString::Printf(TEXT("%s = %s  %s"), *Key, *Value, *Comment);
			bDirty = true;
			Parse();
			return;
		}
	}
	Lines.Insert(FString::Printf(TEXT("%s = %s"), *Key, *Value), LastKeyLine + 1);
	bDirty = true;
	Parse();
}

bool FForgeOverrideTable::RemoveValue(const FString& Section, const FString& Key)
{
	const FSectionRange* Range = FindSection(Section);
	if (!Range)
	{
		return false;
	}
	for (int32 i = Range->HeaderLine + 1; i <= Range->LastLine; ++i)
	{
		FString LineKey, LineValue, Comment;
		if (SplitLine(Lines[i], LineKey, LineValue, Comment) && LineKey == Key)
		{
			Lines.RemoveAt(i);
			bDirty = true;
			Parse();
			return true;
		}
	}
	return false;
}

FProperty* FForgeOverrideTable::FindField(const UStruct* Struct, const FString& Path)
{
	void* Unused = nullptr;
	return Resolve(Struct, Path, nullptr, Unused);
}

bool FForgeOverrideTable::SetField(const UStruct* Struct, void* Data, const FString& Path, const FString& Value, FString* OutError)
{
	void* ValuePtr = nullptr;
	FProperty* Property = Resolve(Struct, Path, Data, ValuePtr);
	if (!Property || !ValuePtr)
	{
		if (OutError)
		{
			*OutError = FString::Printf(TEXT("없는 칸: %s"), *Path);
		}
		return false;
	}

	FString Text = Value;
	// `1.6, 1.6`처럼 괄호 없이 적은 2차원 값 — 사람이 적기 쉬운 쪽을 받는다.
	if (const FStructProperty* AsStruct = CastField<FStructProperty>(Property);
		AsStruct && AsStruct->Struct == TBaseStructure<FVector2D>::Get() && !Text.StartsWith(TEXT("(")))
	{
		FString A, B;
		Text = Text.Split(TEXT(","), &A, &B)
			? FString::Printf(TEXT("(X=%s,Y=%s)"), *A.TrimStartAndEnd(), *B.TrimStartAndEnd())
			: FString::Printf(TEXT("(X=%s,Y=%s)"), *Text, *Text);
	}
	// 색은 이름(`Green`)으로도 적게 — 모더가 `(R=0,G=1,B=0)`을 외우지 않아도 된다
	if (const FStructProperty* AsColor = CastField<FStructProperty>(Property);
		AsColor && AsColor->Struct == TBaseStructure<FLinearColor>::Get() && !Text.StartsWith(TEXT("(")))
	{
		const FString Name = Text.TrimStartAndEnd().ToLower();
		FLinearColor Named = FLinearColor::White;
		bool bKnown = true;
		if (Name == TEXT("red")) Named = FLinearColor(1.f, 0.05f, 0.03f);
		else if (Name == TEXT("green")) Named = FLinearColor(0.1f, 1.f, 0.1f);
		else if (Name == TEXT("blue")) Named = FLinearColor(0.15f, 0.3f, 1.f);
		else if (Name == TEXT("yellow")) Named = FLinearColor(1.f, 0.85f, 0.1f);
		else if (Name == TEXT("orange")) Named = FLinearColor(1.f, 0.4f, 0.03f);
		else if (Name == TEXT("white")) Named = FLinearColor::White;
		else bKnown = false;
		if (bKnown)
		{
			Text = FString::Printf(TEXT("(R=%g,G=%g,B=%g,A=1)"), Named.R, Named.G, Named.B);
		}
	}
	if (!Property->ImportText_Direct(*Text, ValuePtr, nullptr, PPF_None))
	{
		if (OutError)
		{
			*OutError = FString::Printf(TEXT("값을 못 읽음: %s = %s"), *Path, *Value);
		}
		return false;
	}
	return true;
}

bool FForgeOverrideTable::GetField(const UStruct* Struct, const void* Data, const FString& Path, FString& OutValue)
{
	void* ValuePtr = nullptr;
	FProperty* Property = Resolve(Struct, Path, const_cast<void*>(Data), ValuePtr);
	if (!Property || !ValuePtr)
	{
		return false;
	}
	OutValue.Reset();
	Property->ExportTextItem_Direct(OutValue, ValuePtr, nullptr, nullptr, PPF_None);
	// 사람이 읽을 값으로 — 30.000000 대신 30, (X=1.800000,Y=1.800000) 대신 1.8, 1.8.
	if (const FStructProperty* AsStruct = CastField<FStructProperty>(Property); AsStruct && AsStruct->Struct == TBaseStructure<FVector2D>::Get())
	{
		const FVector2D& V = *static_cast<const FVector2D*>(ValuePtr);
		OutValue = FString::Printf(TEXT("%s, %s"), *FString::SanitizeFloat(V.X, 0), *FString::SanitizeFloat(V.Y, 0));
	}
	else if (Property->IsA<FFloatProperty>() || Property->IsA<FDoubleProperty>())
	{
		const double D = Property->IsA<FFloatProperty>() ? *static_cast<const float*>(ValuePtr) : *static_cast<const double*>(ValuePtr);
		OutValue = FString::SanitizeFloat(D, 0);
	}
	return true;
}
