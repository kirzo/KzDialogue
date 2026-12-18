// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "MovieSceneTrack.h"
#include "Compilation/IMovieSceneTrackTemplateProducer.h"
#include "GameplayTagContainer.h"
#include "Evaluation/MovieSceneEvalTemplate.h"
#include "Evaluation/PersistentEvaluationData.h"
#include "MovieSceneKzDialogueTrack.generated.h"

class UAudioComponent;
class UKzDialogueAsset;
class UMovieSceneKzDialogueSection;

/** Per-section evaluation state, kept across evaluations of one pass and reset on TearDown. */
struct FMovieSceneKzDialogueSectionState : IPersistentEvaluationData
{
	/** The line was dispatched to the subsystem during this pass. */
	bool bFired = false;

	/** Our line is paused because the sequence is. */
	bool bPausedLine = false;

	/** The line this pass says: the section's own, or the one its alias picked. Kept until TearDown, so a restart says the same one. */
	FGuid PlayedLineId;

	/** Last evaluated time (tick resolution). TearDown compares it against the section end to tell natural flow-past from a cut. */
	FFrameTime LastEvalTime;

	/** Where the sequence was (tick resolution) when our line paused: resumed from elsewhere, the line restarts there. */
	FFrameTime PausedTime;

	/** Sounds the line's audio under a scrubbed playhead. */
	TWeakObjectPtr<UAudioComponent> ScrubAudio;
};

/**
 * Per-section Sequencer evaluation template: plays the line from wherever the playhead is in the section
 * while playing, pauses and resumes it with the sequence, sounds its audio under a scrubbed playhead,
 * and ends it when the section is left.
 */
USTRUCT()
struct FMovieSceneKzDialogueSectionTemplate : public FMovieSceneEvalTemplate
{
	GENERATED_BODY()

	FMovieSceneKzDialogueSectionTemplate() = default;
	FMovieSceneKzDialogueSectionTemplate(const UMovieSceneKzDialogueTrack& InTrack, const UMovieSceneKzDialogueSection& InSection);

	UPROPERTY() TObjectPtr<UKzDialogueAsset> Asset = nullptr;
	UPROPERTY() FGameplayTag Channel;
	UPROPERTY() FGuid LineId;
	UPROPERTY() bool bSuppressAudio = false;
	UPROPERTY() float SectionDurationSeconds = 0.0f;

	/** Inclusive section start (tick resolution): the line's second 0. */
	UPROPERTY() FFrameNumber SectionStartFrame;

	/** Exclusive section end (tick resolution), for TearDown's natural-flow-past test. */
	UPROPERTY() FFrameNumber SectionEndFrame;

	/** How close (in tick-resolution frames) the last evaluation must be to the section end to count as natural flow-past. */
	UPROPERTY() FFrameNumber NaturalEndThresholdFrames;

	/** How far (in tick-resolution frames) the playhead may sit from where a line paused for it to resume instead of restarting there. */
	UPROPERTY() FFrameNumber ResumeToleranceFrames;

	/** Opt in to Setup/TearDown: without these flags the evaluation system never calls them. */
	virtual void SetupOverrides() override { EnableOverrides(RequiresSetupFlag | RequiresTearDownFlag); }

	virtual UScriptStruct& GetScriptStructImpl() const override;
	virtual void Setup(FPersistentEvaluationData& PersistentData, IMovieScenePlayer& Player) const override;
	virtual void TearDown(FPersistentEvaluationData& PersistentData, IMovieScenePlayer& Player) const override;
	virtual void Evaluate(const FMovieSceneEvaluationOperand& Operand, const FMovieSceneContext& Context, const FPersistentEvaluationData& PersistentData, FMovieSceneExecutionTokens& ExecutionTokens) const override;
};

/**
 * Sequencer track that drives KzDialogue lines from a UKzDialogueAsset.
 * Sections within this track each play one specific line.
 */
UCLASS(MinimalAPI, DisplayName = "Dialogue")
class UMovieSceneKzDialogueTrack : public UMovieSceneTrack, public IMovieSceneTrackTemplateProducer
{
	GENERATED_BODY()

public:
	UMovieSceneKzDialogueTrack(const FObjectInitializer& ObjectInitializer);

	/** Asset that supplies the available lines to drop as sections. */
	UPROPERTY(EditAnywhere, Category = "Dialogue")
	TObjectPtr<UKzDialogueAsset> DialogueAsset;

	/** Channel the lines play on. Empty resolves each line's own channel (line, asset, settings). */
	UPROPERTY(EditAnywhere, Category = "Dialogue")
	FGameplayTag Channel;

	/**
	 * When true and a line has audio, the audio is suppressed (Sequencer is expected
	 * to drive its own audio track, or the cinematic itself plays the dialogue).
	 */
	UPROPERTY(EditAnywhere, Category = "Dialogue")
	bool bSuppressAudio = false;

	//~ UMovieSceneTrack
	virtual UMovieSceneSection* CreateNewSection() override;
	virtual void AddSection(UMovieSceneSection& Section) override;
	virtual void RemoveSection(UMovieSceneSection& Section) override;
	virtual void RemoveSectionAt(int32 SectionIndex) override;
	virtual bool HasSection(const UMovieSceneSection& Section) const override;
	virtual bool IsEmpty() const override;
	virtual const TArray<UMovieSceneSection*>& GetAllSections() const override;
	virtual bool SupportsType(TSubclassOf<UMovieSceneSection> SectionClass) const override;
	virtual bool SupportsMultipleRows() const override { return true; }

	virtual FName GetTrackName() const override;

#if WITH_EDITORONLY_DATA
	virtual FText GetDisplayName() const override;
#endif

	//~ IMovieSceneTrackTemplateProducer
	virtual FMovieSceneEvalTemplatePtr CreateTemplateForSection(const UMovieSceneSection& InSection) const override;

private:
	UPROPERTY()
	TArray<TObjectPtr<UMovieSceneSection>> Sections;
};