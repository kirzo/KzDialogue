// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"

/** One dialogue block: a character cue with its spoken text. Text is empty for a block that only has directions. */
struct FKzFountainBlock
{
	/** Character name as written, without extensions ("(CONT.)", "(V.O.)") or the '@' and '^' marks. */
	FString Cue;
	FString Text;

	/** Parentheticals and [[notes]], joined with "; ". */
	FString Notes;
};

/** A '##' section of the script holding dialogue, or a '#' one with dialogue before its first '##': it becomes one dialogue asset. */
struct FKzFountainSection
{
	FString Title;

	/** The '#' section it is in, empty before the first one. */
	FString Group;

	/** Asset name pinned by an [[asset: Name]] note in the section, empty otherwise. */
	FString AssetName;

	TArray<FKzFountainBlock> Blocks;
};

namespace KzFountain
{
	/**
	 * Dialogue sections of a Fountain script: '#' groups them, '##' starts one, deeper headings and scene headings stay inside it.
	 * Dialogue before the first section goes to one titled DefaultTitle. Sections without dialogue are dropped.
	 */
	TArray<FKzFountainSection> Parse(const FString& Script, const FString& DefaultTitle);

	/** A cue or token reduced for matching: uppercase letters and digits only ("Old Guard" and "OLDGUARD" match). */
	FString NormalizeName(const FString& Name);

	/** "MEETING - THE KING'S ROAD" -> "MeetingTheKingsRoad". */
	FString ToPascalCase(const FString& Text);
}
