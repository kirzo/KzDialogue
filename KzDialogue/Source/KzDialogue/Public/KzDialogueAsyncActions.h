// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "GameplayTagContainer.h"
#include "KzDialogueTypes.h"
#include "KzDialogueAsyncActions.generated.h"

class AActor;
class UKzDialogueAsset;
class UKzDialoguePlayer;
class UKzDialogueSubsystem;
class UKzDialogueAssetSession;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FKzAsyncDialogueLineEvent, UKzDialoguePlayer*, Player, const FKzDialogueLine&, Line);

/**
 * Shared plumbing for the dialogue async actions: channel player acquisition, binding bookkeeping,
 * cancellation detection and teardown. Every binding is made AFTER playback is requested: launching
 * may end previous content on the channel (an interrupt, or a hot-swap ending the previous line),
 * which broadcasts on the player during the play call, and no game time passes before the bind.
 */
UCLASS(Abstract)
class KZDIALOGUE_API UKzAsyncDialogueAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()

public:
	virtual void SetReadyToDestroy() override;

	/** Stops the dialogue gracefully (exit animation) and resolves the action as Cancelled. No-op once finished. */
	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	virtual void Stop();

	/**
	 * Interrupts the dialogue immediately and resolves the action as Cancelled. After the action
	 * resolved it still works as "silence what I launched": it interrupts this action's own line
	 * while it winds down (exit fades / audio outliving the line) and stops Continue-policy tails
	 * ringing on the idle channel, but never touches content that took the channel afterwards.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	virtual void Interrupt();

protected:
	/** Resolves (and creates) the channel player. False when no player is available. */
	bool AcquirePlayer();

	/**
	 * Resolves the definitive channel this action will play on, applying the same chain the
	 * subsystem's play path applies (explicit > line/entry > asset > settings). Keeps the
	 * pre-acquired player identical to the one playback lands on.
	 */
	virtual FGameplayTag ResolveLaunchChannel(const UKzDialogueSubsystem& Subsystem) const { return Channel; }

	/** The speaker of what the action launches first: on a per speaker channel without an owner, its actor picks the player. */
	virtual const UKzSpeakerAsset* ResolveLaunchSpeaker() const { return nullptr; }

	/** Binds HandleSpecificLineFinished to Ref on the acquired player. False when the ref cannot be resolved. */
	bool BindSpecificLineFinished(const FKzDialogueLineRef& Ref);

	/** Subscribes the dialogue-finished watchdog. Call only after playback has been requested. */
	void SubscribeDialogueFinished();

	/** Removes every binding this action made on the player and the subsystem. */
	void CleanupBindings();

	/** Call right after the play call: when it was queued, the player's finishes and lines belong to whatever holds the channel until the request starts. */
	void TrackQueuedRequest();

	/** True while the launched request waits in its channel's queue. */
	bool IsQueued() const { return QueuedRequestId.IsValid(); }

	UFUNCTION()
	void HandleQueuedRequestStarted(FGameplayTag InChannel, FGuid RequestId);

	UFUNCTION()
	void HandleQueuedRequestDropped(FGameplayTag InChannel, FGuid RequestId);

	void StopTrackingQueue();

	/** False when the action already resolved: every Finished / Cancelled goes through it, so each fires at most once. */
	bool MarkResolved();

	UFUNCTION()
	virtual void HandleSpecificLineFinished(UKzDialoguePlayer* Player, const FKzDialogueLine& Line) {}

	UFUNCTION()
	virtual void HandleDialogueFinished(UKzDialoguePlayer* Player, EKzDialogueFinishReason Reason);

	/** The dialogue ended before the awaited line(s) completed. Leaf actions broadcast Cancelled and tear down. */
	virtual void NotifyCancelled() {}

	/**
	 * True when LineId is content this action launched (the awaited ref / entries). Drives the
	 * post-resolve Interrupt's ours-only check: the specific-line Finished fires when the line's
	 * EXIT starts, so the action can be resolved while its own dialogue (fades, audio) still runs.
	 */
	virtual bool IsOwnContent(UKzDialoguePlayer& Player, const FGuid& LineId) const { return false; }

	UPROPERTY(Transient)
	TObjectPtr<UObject> WorldContext;

	UPROPERTY(Transient)
	TObjectPtr<UKzDialoguePlayer> DialoguePlayer;

	/** Weak shadow of DialoguePlayer surviving SetReadyToDestroy, so a late Interrupt can still silence tails. */
	TWeakObjectPtr<UKzDialoguePlayer> WeakDialoguePlayer;

	FGameplayTag Channel;
	int32 Priority = -1;

	/** On an owned channel, whose player the action plays on; AcquirePlayer resolves it for good. */
	TWeakObjectPtr<AActor> Owner;

	bool bResolved = false;
	FGuid LineBindingHandle;

	/** The launched request's id while it waits in the channel's queue. */
	FGuid QueuedRequestId;
};

/**
 * Plays a single dialogue line and completes when THAT line finishes, even if other content is
 * playing on the channel. Cancelled fires when the dialogue ends before the line completed, or
 * when the line cannot be played at all.
 */
UCLASS(meta = (HasDedicatedAsyncNode))
class KZDIALOGUE_API UKzAsyncPlayDialogueLine : public UKzAsyncDialogueAction
{
	GENERATED_BODY()

public:
	/**
	 * Plays a dialogue line and waits for that specific line to finish.
	 * @param Priority -1 inherits the asset's priority, then the channel default.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dialogue", meta = (WorldContext = "WorldContextObject", BlueprintInternalUseOnly = "true", DisplayName = "Play Dialogue Line Ref (Async)", AutoCreateRefTerm = "Line", AdvancedDisplay = "Channel,Priority,Owner"))
	static UKzAsyncPlayDialogueLine* PlayDialogueLine(const UObject* WorldContextObject, const FKzDialogueLineRef& Line, UPARAM(meta = (Categories = "Dialogue.Channel")) FGameplayTag Channel, int32 Priority = -1, AActor* Owner = nullptr);

	/** Fired right after the request, with the channel player to bind line events on. Line is empty (invalid LineId). */
	UPROPERTY(BlueprintAssignable)
	FKzAsyncDialogueLineEvent Started;

	/** Fired when the requested line finishes playing. */
	UPROPERTY(BlueprintAssignable)
	FKzAsyncDialogueLineEvent Finished;

	/** Fired when the dialogue ends before the requested line completed, or the line could not play. Line is empty. */
	UPROPERTY(BlueprintAssignable)
	FKzAsyncDialogueLineEvent Cancelled;

	virtual void Activate() override;

protected:
	virtual FGameplayTag ResolveLaunchChannel(const UKzDialogueSubsystem& Subsystem) const override;
	virtual const UKzSpeakerAsset* ResolveLaunchSpeaker() const override;
	virtual void HandleSpecificLineFinished(UKzDialoguePlayer* Player, const FKzDialogueLine& Line) override;
	virtual void NotifyCancelled() override;
	virtual bool IsOwnContent(UKzDialoguePlayer& Player, const FGuid& LineId) const override;

	/** Line awaited by this action. */
	FKzDialogueLineRef LaunchRef;
};

/**
 * Variant of UKzAsyncPlayDialogueLine taking the raw Asset + LineId pair, exposed by
 * UK2Node_PlayDialogueLineAsync with the inline line dropdown.
 */
UCLASS(meta = (HasDedicatedAsyncNode))
class KZDIALOGUE_API UKzAsyncPlayDialogueLineInline : public UKzAsyncPlayDialogueLine
{
	GENERATED_BODY()

public:
	/**
	 * Plays a line from a dialogue asset and waits for that specific line to finish.
	 * @param Priority -1 inherits the asset's priority, then the channel default.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dialogue", meta = (WorldContext = "WorldContextObject", BlueprintInternalUseOnly = "true", DisplayName = "Play Dialogue Line From Asset (Async)", AdvancedDisplay = "Channel,Priority,Owner"))
	static UKzAsyncPlayDialogueLineInline* PlayDialogueLineFromAsset(const UObject* WorldContextObject, UKzDialogueAsset* Asset, FGuid LineId, UPARAM(meta = (Categories = "Dialogue.Channel")) FGameplayTag Channel, int32 Priority = -1, AActor* Owner = nullptr);
};

/**
 * Shared logic for the player-driven multi-entry async actions: plays a sequence as one dialogue on one channel,
 * fires LineFinished for each line it plays and Finished when that dialogue completes. Cancelled fires
 * when it is stopped, aborted or interrupted, or nothing could play.
 */
UCLASS(Abstract)
class KZDIALOGUE_API UKzAsyncDialogueSequenceAction : public UKzAsyncDialogueAction
{
	GENERATED_BODY()

public:
	/** Fired right after the request, with the channel player to bind line events on. Line is empty (invalid LineId). */
	UPROPERTY(BlueprintAssignable)
	FKzAsyncDialogueLineEvent Started;

	/** Fired every time one line of the sequence finishes playing. */
	UPROPERTY(BlueprintAssignable)
	FKzAsyncDialogueLineEvent LineFinished;

	/** Fired when the sequence's dialogue completes. Carries its last line. */
	UPROPERTY(BlueprintAssignable)
	FKzAsyncDialogueLineEvent Finished;

	/** Fired when the dialogue ends before the sequence completed, or nothing could play. Line is empty. */
	UPROPERTY(BlueprintAssignable)
	FKzAsyncDialogueLineEvent Cancelled;

	virtual void Activate() override;

protected:
	virtual FGameplayTag ResolveLaunchChannel(const UKzDialogueSubsystem& Subsystem) const override;
	virtual const UKzSpeakerAsset* ResolveLaunchSpeaker() const override;

	/** Fills OutRefs with the awaited entries, in playback order. */
	virtual void GatherEntryRefs(TArray<FKzDialogueLineRef>& OutRefs) const {}

	/** Requests playback of the whole sequence. Returns the playing channel player on success. */
	virtual UKzDialoguePlayer* LaunchPlayback() { return nullptr; }

	virtual void HandleDialogueFinished(UKzDialoguePlayer* Player, EKzDialogueFinishReason Reason) override;
	virtual void NotifyCancelled() override;
	virtual bool IsOwnContent(UKzDialoguePlayer& Player, const FGuid& LineId) const override;

	UFUNCTION()
	void HandleLineFinished(UKzDialoguePlayer* Player, const FKzDialogueLine& Line);

	/** Per-entry refs, in playback order. */
	TArray<FKzDialogueLineRef> EntryRefs;

	UPROPERTY(Transient)
	FKzDialogueLine LastFinishedLine;
};

/** Plays an array of FKzDialogueLineRef (possibly spanning assets) as one sequential dialogue. */
UCLASS(meta = (HasDedicatedAsyncNode))
class KZDIALOGUE_API UKzAsyncPlayDialogueLineRefs : public UKzAsyncDialogueSequenceAction
{
	GENERATED_BODY()

public:
	/**
	 * Plays an array of dialogue line refs sequentially and waits until the last one finishes.
	 * @param Priority -1 inherits the first entry's asset priority, then the channel default.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dialogue", meta = (WorldContext = "WorldContextObject", BlueprintInternalUseOnly = "true", DisplayName = "Play Dialogue Line Refs (Async)", AutoCreateRefTerm = "Lines", AdvancedDisplay = "Channel,Priority,Owner"))
	static UKzAsyncPlayDialogueLineRefs* PlayDialogueLineRefs(const UObject* WorldContextObject, const TArray<FKzDialogueLineRef>& Lines, UPARAM(meta = (Categories = "Dialogue.Channel")) FGameplayTag Channel, int32 Priority = -1, AActor* Owner = nullptr);

protected:
	virtual void GatherEntryRefs(TArray<FKzDialogueLineRef>& OutRefs) const override;
	virtual UKzDialoguePlayer* LaunchPlayback() override;

	/** Refs awaited by this action. */
	TArray<FKzDialogueLineRef> LaunchRefs;
};

/**
 * Shared logic for the session-driven async actions: the dialogue plays through a UKzDialogueAssetSession,
 * so consecutive entries may resolve to different channels and the action still waits on all of it.
 * LineFinished fires for each line it plays, Finished when it completes; Cancelled fires when it is
 * stopped, aborted or interrupted before completing, or nothing could play.
 */
UCLASS(Abstract)
class KZDIALOGUE_API UKzAsyncDialogueSessionAction : public UKzAsyncDialogueAction
{
	GENERATED_BODY()

public:
	/** Fired right after the request, with the first run's channel player. Line is empty (invalid LineId). */
	UPROPERTY(BlueprintAssignable)
	FKzAsyncDialogueLineEvent Started;

	/** Fired every time one line finishes playing, whatever channel its run plays on. */
	UPROPERTY(BlueprintAssignable)
	FKzAsyncDialogueLineEvent LineFinished;

	/** Fired when the dialogue completes. Carries its last line. */
	UPROPERTY(BlueprintAssignable)
	FKzAsyncDialogueLineEvent Finished;

	/** Fired when the dialogue is stopped, aborted or interrupted before completing, or nothing could play. Line is empty. */
	UPROPERTY(BlueprintAssignable)
	FKzAsyncDialogueLineEvent Cancelled;

	virtual void Activate() override;
	virtual void Stop() override;
	virtual void Interrupt() override;
	virtual void SetReadyToDestroy() override;

protected:
	/** Requests playback. Null when nothing could play. */
	virtual UKzDialogueAssetSession* LaunchSession() { return nullptr; }

	virtual void NotifyCancelled() override;

	UFUNCTION()
	void HandleSessionFinished(UKzDialoguePlayer* Player, EKzDialogueFinishReason Reason);

	UFUNCTION()
	void HandleSessionLineFinished(UKzDialoguePlayer* Player, const FKzDialogueLine& Line);

	UPROPERTY(Transient)
	TObjectPtr<UKzDialogueAssetSession> Session;

	UPROPERTY(Transient)
	FKzDialogueLine LastFinishedLine;
};

/** Plays a FKzDialogueLineList (one asset, several ids) as one dialogue, each entry on its resolved channel, like the library's Play Dialogue Line List. */
UCLASS(meta = (HasDedicatedAsyncNode))
class KZDIALOGUE_API UKzAsyncPlayDialogueLineList : public UKzAsyncDialogueSessionAction
{
	GENERATED_BODY()

public:
	/**
	 * Plays a list of dialogue lines sequentially and waits until the last one finishes.
	 * @param Priority -1 inherits the asset's priority, then the channel default.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dialogue", meta = (WorldContext = "WorldContextObject", BlueprintInternalUseOnly = "true", DisplayName = "Play Dialogue Line List (Async)", AutoCreateRefTerm = "Lines", AdvancedDisplay = "Channel,Priority,Owner"))
	static UKzAsyncPlayDialogueLineList* PlayDialogueLineList(const UObject* WorldContextObject, const FKzDialogueLineList& Lines, UPARAM(meta = (Categories = "Dialogue.Channel")) FGameplayTag Channel, int32 Priority = -1, AActor* Owner = nullptr);

protected:
	virtual UKzDialogueAssetSession* LaunchSession() override;

	/** List awaited by this action. */
	FKzDialogueLineList LaunchList;
};

/** Plays a whole dialogue asset (advancing through all of its lines) and completes when the dialogue ends. */
UCLASS(meta = (HasDedicatedAsyncNode))
class KZDIALOGUE_API UKzAsyncPlayDialogueAsset : public UKzAsyncDialogueSessionAction
{
	GENERATED_BODY()

public:
	/**
	 * Plays a dialogue asset and waits until the whole dialogue finishes.
	 * @param Priority -1 inherits the asset's priority, then the channel default.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dialogue", meta = (WorldContext = "WorldContextObject", BlueprintInternalUseOnly = "true", DisplayName = "Play Dialogue Asset (Async)", AdvancedDisplay = "Channel,Priority,AdvanceMode,Owner"))
	static UKzAsyncPlayDialogueAsset* PlayDialogueAsset(const UObject* WorldContextObject, UKzDialogueAsset* Asset, UPARAM(meta = (Categories = "Dialogue.Channel")) FGameplayTag Channel, int32 Priority = -1, EKzDialogueAdvanceMode AdvanceMode = EKzDialogueAdvanceMode::Inherit, AActor* Owner = nullptr);

protected:
	virtual UKzDialogueAssetSession* LaunchSession() override;

	/** Asset awaited by this action. */
	UPROPERTY(Transient)
	TObjectPtr<UKzDialogueAsset> Asset;

	/** Advance mode passed to PlayAsset (Inherit = the asset's own setting). */
	EKzDialogueAdvanceMode AdvanceMode = EKzDialogueAdvanceMode::Inherit;
};