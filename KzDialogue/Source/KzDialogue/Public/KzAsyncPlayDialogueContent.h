// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Graph/KzDialogueGraphInstance.h"
#include "KzDialogueContent.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "KzAsyncPlayDialogueContent.generated.h"

class ALevelSequenceActor;
class ULevelSequencePlayer;
class UKzAsyncDialogueAction;
class UKzDialoguePlayer;

/** How a dialogue content ended. */
UENUM(BlueprintType)
enum class EKzDialogueContentResult : uint8
{
	/** It played to its end; skipping it counts. */
	Completed,
	/** It was stopped, or something else took its channel. */
	Cut,
	/** It never played: its channel refused it, or there is nothing to play. */
	Rejected
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FKzAsyncDialogueContentEvent, EKzDialogueContentResult, Result, FName, Exit);

/** Plays a dialogue content, whatever its kind, and reports its end once. */
UCLASS(meta = (ExposedAsyncProxy = "Action"))
class KZDIALOGUE_API UKzAsyncPlayDialogueContent : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()

public:
	/**
	 * @param Channel Empty takes the content's own channel. A sequence takes none.
	 * @param Priority -1 takes the content's own priority, then its channel's.
	 * @param Owner Who the dialogue belongs to, such as the NPC talked to.
	 * @param Instigator Who started it, such as the player. The conditions of a graph check its tags.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dialogue", meta = (WorldContext = "WorldContextObject", BlueprintInternalUseOnly = "true", DisplayName = "Play Dialogue Content", AutoCreateRefTerm = "Content", AdvancedDisplay = "Channel,Priority,Owner,Instigator"))
	static UKzAsyncPlayDialogueContent* PlayDialogueContent(const UObject* WorldContextObject, const FKzDialogueContent& Content, UPARAM(meta = (Categories = "Dialogue.Channel")) FGameplayTag Channel, int32 Priority = -1, AActor* Owner = nullptr, AActor* Instigator = nullptr);

	/** Before Activate: a graph goes on from here instead of its entry. A state it cannot resume, or an empty one, starts it over. */
	void SetResumeState(const FKzDialogueGraphState& State) { ResumeState = State; }

	/** It ended, with the name of the Exit a graph left through. Fired inside Activate when it is rejected. */
	UPROPERTY(BlueprintAssignable)
	FKzAsyncDialogueContentEvent Ended;

	/** Stops it and reports it as Cut. Does nothing once it ended. */
	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	void Stop();

	/** Where a graph that was cut was, to resume it later; empty for anything else. */
	const FKzDialogueGraphState& GetInterruptedState() const { return InterruptedState; }

	virtual void Activate() override;

private:
	void PlayGraph();
	void PlaySequence();
	void StopSequence();
	void Resolve(EKzDialogueContentResult Result, FName Exit = NAME_None);

	UFUNCTION()
	void HandleStarted(UKzDialoguePlayer* Player, const FKzDialogueLine& Line);

	UFUNCTION()
	void HandleFinished(UKzDialoguePlayer* Player, const FKzDialogueLine& Line);

	UFUNCTION()
	void HandleCancelled(UKzDialoguePlayer* Player, const FKzDialogueLine& Line);

	UFUNCTION()
	void HandleGraphEnded(UKzDialogueGraphInstance* Instance, FName Exit, bool bInterrupted);

	UFUNCTION()
	void HandleSequenceFinished();

	UPROPERTY(Transient)
	TObjectPtr<UObject> WorldContext;

	UPROPERTY(Transient)
	FKzDialogueContent PlayedContent;

	/** Plays a line or an asset. */
	UPROPERTY(Transient)
	TObjectPtr<UKzAsyncDialogueAction> DialogueAction;

	UPROPERTY(Transient)
	TObjectPtr<UKzDialogueGraphInstance> GraphInstance;

	UPROPERTY(Transient)
	TObjectPtr<ULevelSequencePlayer> SequencePlayer;

	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> SequenceActor;

	UPROPERTY(Transient)
	FKzDialogueGraphState ResumeState;

	UPROPERTY(Transient)
	FKzDialogueGraphState InterruptedState;

	FGameplayTag PlayChannel;
	int32 PlayPriority = -1;
	TWeakObjectPtr<AActor> PlayOwner;
	TWeakObjectPtr<AActor> PlayInstigator;

	/** Its channel took it: ending without completing is a cut, not a rejection. */
	bool bAccepted = false;
	bool bResolved = false;
};