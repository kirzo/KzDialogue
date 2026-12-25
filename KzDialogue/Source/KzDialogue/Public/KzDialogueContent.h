// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "KzCinematicTransition.h"
#include "KzDialogueTypes.h"
#include "KzDialogueContent.generated.h"

class UKzDialogueAsset;
class UKzDialogueGraph;
class ULevelSequence;

/** The kinds of content a dialogue can be made of. */
UENUM(BlueprintType)
enum class EKzDialogueContentType : uint8
{
	/** Plays nothing. */
	None,
	/** One line, or one variant of an alias. */
	Line,
	/** Every line of a dialogue asset, in order. */
	Asset,
	/** A dialogue graph, with its choices, shots and events. */
	Graph,
	/** A level sequence. It takes no channel, so another dialogue neither cuts it nor is cut by it. */
	Sequence
};

/** Something to play, of any kind: for whatever lets a designer pick it without a property per kind. */
USTRUCT(BlueprintType)
struct KZDIALOGUE_API FKzDialogueContent
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dialogue")
	EKzDialogueContentType Type = EKzDialogueContentType::Line;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dialogue", meta = (EditCondition = "Type == EKzDialogueContentType::Line", EditConditionHides))
	FKzDialogueLineRef Line;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dialogue", meta = (EditCondition = "Type == EKzDialogueContentType::Asset", EditConditionHides))
	TObjectPtr<UKzDialogueAsset> Asset;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dialogue", meta = (EditCondition = "Type == EKzDialogueContentType::Graph", EditConditionHides))
	TObjectPtr<UKzDialogueGraph> Graph;

	/** The entry of the graph it starts from. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dialogue", meta = (EditCondition = "Type == EKzDialogueContentType::Graph", EditConditionHides))
	FName Entry = TEXT("Start");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dialogue", meta = (EditCondition = "Type == EKzDialogueContentType::Sequence", EditConditionHides))
	TObjectPtr<ULevelSequence> Sequence;

	/** How it goes from gameplay to the sequence. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dialogue", meta = (EditCondition = "Type == EKzDialogueContentType::Sequence", EditConditionHides))
	FKzCinematicTransition Enter;

	/** How it goes back to gameplay. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dialogue", meta = (EditCondition = "Type == EKzDialogueContentType::Sequence", EditConditionHides))
	FKzCinematicTransition Exit;

	/** Whether what its type asks for is set. Never for None. */
	bool IsSet() const;
};