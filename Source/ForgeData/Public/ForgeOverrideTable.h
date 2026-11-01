// Forge — 텍스트 덮어쓰기 표.

#pragma once

#include "CoreMinimal.h"

/**
 * **클래스 이름으로 절을 나눈 텍스트 표**를 구조체 값에 얹는다. 무기 · 적 · 아이템 · 탈것 — 블루프린트마다 같은 구조체를 가진 것이면 무엇이든.
 *
 * ```ini
 * ; 주석
 * [BP_Rifle, BP_Carbine]         ; 블루프린트 이름(_C 뺀 것), 쉼표로 여럿
 * Combat.Damage = 30              ; 구조체 멤버 경로 = 언리얼 텍스트 값
 * Spread.Hip = 1.8, 1.8           ; FVector2D는 "a, b" 또는 한 숫자
 * ```
 *
 * **왜 에셋이 아니라 텍스트인가.** 에셋(데이터 테이블 · 블루프린트 기본값)은 바이너리라 커밋 차이에 숫자가 안 보이고,
 * 이 프로젝트처럼 `.uasset`을 커밋하지 않는 곳에서는 아예 다른 컴퓨터로 못 간다. 텍스트는 두 문제가 없고,
 * 모드가 같은 형식으로 덮어쓸 수도 있다.
 *
 * 게임(적용)과 에디터 창(편집)이 **같은 코드**를 쓴다 — 편집기가 따로 파싱하면 둘이 다르게 읽는 날이 온다.
 * 편집은 줄 단위로 해서 **주석과 순서를 그대로 둔다**(값을 왜 그렇게 정했는지가 주석에 있다).
 */
class FORGEDATA_API FForgeOverrideTable
{
public:
	/** 프로젝트 폴더 기준 경로(`Config/Balance/Overrides.ini`)로 표를 얻는다. 처음 부를 때 읽고 그 뒤로는 같은 것을 준다. */
	static FForgeOverrideTable& Get(const FString& RelativePath);

	/** 파일을 다시 읽는다. 저장 안 한 편집은 버린다. */
	void Reload();

	/**
	 * **덧씌울 파일**(절대 경로들 — 앞의 것부터) — 본 표 **뒤에** 읽어 같은 절 · 같은 칸이면 이것이 이긴다. 편집 · 저장은 본 표만 한다.
	 * 모드가 제 표(`Mods/<모드>/Balance/Overrides.ini`)를 본편 표를 안 건드리고 얹는 길 — 이 플러그인은 게임을 모르므로 경로는 부르는 쪽이 준다.
	 * 같은 목록이면 다시 안 읽는다.
	 */
	void SetOverlays(const TArray<FString>& InAbsolutePaths);
	const TArray<FString>& GetOverlays() const { return OverlayPaths; }

	/** 파일로 쓴다. */
	bool Save();

	bool IsDirty() const { return bDirty; }
	const FString& GetAbsolutePath() const { return AbsolutePath; }

	/**
	 * `Class`부터 `StopAt`(제외)까지 거슬러 올라간 클래스들의 절을 **부모부터** `Data`(= `Struct`의 값)에 얹는다.
	 * 자식 블루프린트는 부모 값을 물려받고 제 칸만 고친다. 얹은 칸 수. 틀린 칸은 경고를 남기고 건너뛴다.
	 */
	int32 Apply(const UClass* Class, const UClass* StopAt, const UStruct* Struct, void* Data) const;

	/** 이 절(클래스 이름)에 직접 적힌 값. 부모 절은 안 본다. */
	bool FindValue(const FString& Section, const FString& Key, FString& OutValue) const;

	/** 이 절에 직접 적힌 칸 이름들. */
	TArray<FString> GetKeys(const FString& Section) const;

	/** 절 이름들(쉼표로 묶인 것도 하나씩) — 덧씌운 파일의 절까지. */
	TArray<FString> GetSectionNames() const;

	/**
	 * 값을 적는다. 그 이름이 든 첫 절에서 칸을 찾아 **값만** 바꾸고(줄 끝 주석은 남긴다), 없으면 그 절 끝에 넣고,
	 * 절도 없으면 파일 끝에 새 절을 만든다. `[A, B]`처럼 묶인 절이면 **둘 다** 바뀐다 — 창이 그것을 알려 준다.
	 */
	void SetValue(const FString& Section, const FString& Key, const FString& Value);

	/** 이 절에서 칸을 지운다(줄째). 지웠으면 참. */
	bool RemoveValue(const FString& Section, const FString& Key);

	/** 이 절이 다른 이름과 묶여 있으면 그 이름들(자기 제외). */
	TArray<FString> GetSharedWith(const FString& Section) const;

	/** 클래스의 절 이름 — `_C`와 에디터 임시 접두어(`SKEL_` · `REINST_`)를 뗀 이름. */
	static FString SectionNameOf(const UClass* Class);

	/** 구조체의 멤버 경로(`Combat.Damage`)에 텍스트 값을 넣는다. */
	static bool SetField(const UStruct* Struct, void* Data, const FString& Path, const FString& Value, FString* OutError = nullptr);

	/** 구조체의 멤버 경로를 텍스트로 읽는다. */
	static bool GetField(const UStruct* Struct, const void* Data, const FString& Path, FString& OutValue);

	/** 멤버 경로가 가리키는 속성(값 종류를 알고 싶을 때). */
	static FProperty* FindField(const UStruct* Struct, const FString& Path);

private:
	explicit FForgeOverrideTable(const FString& InAbsolutePath);
	void Parse();
	void ReadOverlays();

	struct FSectionRange
	{
		TArray<FString> Names;
		int32 HeaderLine = INDEX_NONE;
		/** 이 절의 마지막 줄(다음 절 머리 바로 앞, 빈 줄 · 주석 포함). */
		int32 LastLine = INDEX_NONE;
	};
	const FSectionRange* FindSection(const FString& Section) const;
	/** 이 줄의 칸 이름 · 값 · 줄 끝 주석. 칸 줄이 아니면 거짓. */
	static bool SplitLine(const FString& Line, FString& OutKey, FString& OutValue, FString& OutComment);

	FString AbsolutePath;
	TArray<FString> Lines;
	TArray<FString> OverlayPaths;
	/** 덧씌운 파일마다 줄들(읽기만 — 편집은 본 표). */
	TArray<TArray<FString>> OverlayLines;
	/** 덧씌운 파일에만 있는 절 이름들(`GetSectionNames`). */
	TArray<FString> OverlaySectionNames;
	TArray<FSectionRange> Sections;
	/** 절 이름 → (칸, 값). 파일 순서 — 같은 칸이 두 번이면 뒤가 이긴다. */
	TMap<FString, TArray<TPair<FString, FString>>> Values;
	bool bDirty = false;
};
