// Copyright 2026 kirzo

#include "KzDialogueAsyncActions.h"
#include "KzDialogue.h"
#include "KzDialogueAsset.h"
#include "KzDialogueAssetSession.h"
#include "KzDialogueFunctionLibrary.h"
#include "KzDialoguePlayer.h"
#include "KzDialogueSubsystem.h"
#include "Engine/World.h"

namespace
{
	/** Events with no line to report carry an empty one with an invalid LineId, so it never matches a real line. */
	const FKzDialogueLine& NoLine()
	{
		static const FKzDialogueLine Line = [] { FKzDialogueLine Empty; Empty.LineId.Invalidate(); return Empty; }();
		return Line;
	}
}

// ------------------------------------------------------------------------------------------------
// UKzAsyncDialogueAction
// ------------------------------------------------------------------------------------------------

bool UKzAsyncDialogueAction::AcquirePlayer()
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	UKzDialogueSubsystem* Subsystem = World ? World->GetSubsystem<UKzDialogueSubsystem>() : nullptr;
	if (!Subsystem)
	{
		UE_LOG(LogKzDialogue, Warning, TEXT("%s: no dialogue subsystem available."), *GetName());
		return false;
	}

	// Resolve the definitive channel up-front so the player bound here is the one playback
	// lands on; LaunchPlayback then passes the resolved (explicit) channel through.
	Channel = ResolveLaunchChannel(*Subsystem);
	Owner = Subsystem->ResolveOwner(Channel, Owner.Get(), ResolveLaunchSpeaker());

	UKzDialoguePlayer* Player = Subsystem->GetOrCreatePlayer(Channel, Owner.Get());
	if (!IsValid(Player))
	{
		UE_LOG(LogKzDialogue, Warning, TEXT("%s: no dialogue player available for channel '%s'."), *GetName(), *Channel.ToString());
		return false;
	}

	DialoguePlayer = Player;
	WeakDialoguePlayer = Player;
	return true;
}

bool UKzAsyncDialogueAction::BindSpecificLineFinished(const FKzDialogueLineRef& Ref)
{
	if (!DialoguePlayer) return false;

	FKzOnDialogueLineSingleEvent Callback;
	Callback.BindDynamic(this, &UKzAsyncDialogueAction::HandleSpecificLineFinished);

	LineBindingHandle = DialoguePlayer->BindOnSpecificLineFinished(Ref, Callback, /*bAutoUnbind*/ true);
	return LineBindingHandle.IsValid();
}

void UKzAsyncDialogueAction::SubscribeDialogueFinished()
{
	if (DialoguePlayer)
	{
		DialoguePlayer->OnDialogueFinished.AddDynamic(this, &UKzAsyncDialogueAction::HandleDialogueFinished);
	}
}

void UKzAsyncDialogueAction::CleanupBindings()
{
	StopTrackingQueue();
	if (DialoguePlayer)
	{
		DialoguePlayer->UnbindSpecificLine(LineBindingHandle);
		DialoguePlayer->OnDialogueFinished.RemoveAll(this);
		DialoguePlayer->OnLineFinished.RemoveAll(this);
	}
	LineBindingHandle.Invalidate();
}

static UKzDialogueSubsystem* FindDialogueSubsystem(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UKzDialogueSubsystem>() : nullptr;
}

void UKzAsyncDialogueAction::TrackQueuedRequest()
{
	UKzDialogueSubsystem* Subsystem = FindDialogueSubsystem(WorldContext);
	if (!Subsystem || Subsystem->GetLastPlayResult() != EKzDialoguePlayResult::Queued) { return; }

	QueuedRequestId = Subsystem->GetLastQueuedRequestId();
	Subsystem->OnQueuedRequestStarted.AddDynamic(this, &UKzAsyncDialogueAction::HandleQueuedRequestStarted);
	Subsystem->OnQueuedRequestDropped.AddDynamic(this, &UKzAsyncDialogueAction::HandleQueuedRequestDropped);
}

void UKzAsyncDialogueAction::HandleQueuedRequestStarted(FGameplayTag InChannel, FGuid RequestId)
{
	if (RequestId == QueuedRequestId) { StopTrackingQueue(); }
}

void UKzAsyncDialogueAction::HandleQueuedRequestDropped(FGameplayTag InChannel, FGuid RequestId)
{
	if (RequestId != QueuedRequestId) { return; }
	StopTrackingQueue();
	NotifyCancelled();
}

void UKzAsyncDialogueAction::StopTrackingQueue()
{
	if (UKzDialogueSubsystem* Subsystem = FindDialogueSubsystem(WorldContext))
	{
		Subsystem->OnQueuedRequestStarted.RemoveAll(this);
		Subsystem->OnQueuedRequestDropped.RemoveAll(this);
	}
	QueuedRequestId.Invalidate();
}

bool UKzAsyncDialogueAction::MarkResolved()
{
	if (bResolved) { return false; }
	bResolved = true;
	return true;
}

void UKzAsyncDialogueAction::HandleDialogueFinished(UKzDialoguePlayer* Player, EKzDialogueFinishReason Reason)
{
	// Still waiting in the queue: the dialogue that ended is the one holding the channel.
	if (IsQueued()) { return; }

	// Still alive here means the awaited line(s) never completed: the dialogue was stopped,
	// aborted, interrupted, or ran out without playing them.
	NotifyCancelled();
}

void UKzAsyncDialogueAction::SetReadyToDestroy()
{
	CleanupBindings();
	DialoguePlayer = nullptr;
	WorldContext = nullptr;

	Super::SetReadyToDestroy();
}

void UKzAsyncDialogueAction::Stop()
{
	if (!DialoguePlayer) return;

	// Still queued: withdraw the request; what plays now is someone else's.
	if (IsQueued())
	{
		if (UKzDialogueSubsystem* Subsystem = FindDialogueSubsystem(WorldContext)) { Subsystem->CancelQueuedRequest(QueuedRequestId); }
		return;
	}

	// Unbind first so the player's OnDialogueFinished (fired by Stop) doesn't also route through the
	// watchdog; then resolve as cancelled ourselves.
	UKzDialoguePlayer* Player = DialoguePlayer;
	CleanupBindings();
	Player->Stop();
	NotifyCancelled();
}

void UKzAsyncDialogueAction::Interrupt()
{
	if (!DialoguePlayer)
	{
		// Already resolved. Two legitimate late-interrupt targets remain: an idle channel ringing
		// our Continue-policy tails, and OUR OWN line still winding down: the specific-line
		// Finished fires when the line's exit STARTS, so this action can be resolved while its
		// line's fades and audio are still live. Foreign content on the channel is never touched.
		if (UKzDialoguePlayer* Late = WeakDialoguePlayer.Get())
		{
			if (!Late->IsPlaying() || IsOwnContent(*Late, Late->GetCurrentLineId()))
			{
				Late->Interrupt();
			}
		}
		return;
	}

	if (IsQueued())
	{
		if (UKzDialogueSubsystem* Subsystem = FindDialogueSubsystem(WorldContext)) { Subsystem->CancelQueuedRequest(QueuedRequestId); }
		return;
	}

	UKzDialoguePlayer* Player = DialoguePlayer;
	CleanupBindings();
	Player->Interrupt();
	NotifyCancelled();
}

// ------------------------------------------------------------------------------------------------
// UKzAsyncPlayDialogueLine
// ------------------------------------------------------------------------------------------------

UKzAsyncPlayDialogueLine* UKzAsyncPlayDialogueLine::PlayDialogueLine(const UObject* WorldContextObject, const FKzDialogueLineRef& Line, FGameplayTag InChannel, int32 InPriority, AActor* InOwner)
{
	UKzAsyncPlayDialogueLine* Action = NewObject<UKzAsyncPlayDialogueLine>();
	Action->WorldContext = const_cast<UObject*>(WorldContextObject);
	Action->LaunchRef = Line;
	Action->Channel = InChannel;
	Action->Priority = InPriority;
	Action->Owner = InOwner;
	if (WorldContextObject)
	{
		Action->RegisterWithGameInstance(const_cast<UObject*>(WorldContextObject));
	}
	return Action;
}

FGameplayTag UKzAsyncPlayDialogueLine::ResolveLaunchChannel(const UKzDialogueSubsystem& Subsystem) const
{
	return Subsystem.ResolveChannelForEntry(Channel, LaunchRef.Asset.LoadSynchronous(), LaunchRef.LineId);
}

const UKzSpeakerAsset* UKzAsyncPlayDialogueLine::ResolveLaunchSpeaker() const
{
	const UKzDialogueAsset* Asset = LaunchRef.Asset.LoadSynchronous();
	return Asset ? Asset->GetEntrySpeaker(LaunchRef.LineId) : nullptr;
}

void UKzAsyncPlayDialogueLine::Activate()
{
	Super::Activate();

	if (!WorldContext || !LaunchRef.IsValid() || !AcquirePlayer())
	{
		NotifyCancelled();
		return;
	}

	if (DialoguePlayer->ResolveLineRefToMatchSet(LaunchRef).IsEmpty())
	{
		UE_LOG(LogKzDialogue, Warning, TEXT("%s: line ref does not resolve in '%s'."), *GetName(), *LaunchRef.Asset.ToString());
		NotifyCancelled();
		return;
	}

	UKzDialoguePlayer* Result = UKzDialogueFunctionLibrary::PlayDialogueLine(WorldContext, LaunchRef, Channel, Priority, Owner.Get());
	if (Result != DialoguePlayer)
	{
		NotifyCancelled();
		return;
	}

	TrackQueuedRequest();

	// After playing: an alias hot-swap ends the previous line of the same alias inside the call above.
	BindSpecificLineFinished(LaunchRef);
	SubscribeDialogueFinished();
	Started.Broadcast(DialoguePlayer, NoLine());
}

void UKzAsyncPlayDialogueLine::HandleSpecificLineFinished(UKzDialoguePlayer* Player, const FKzDialogueLine& Line)
{
	// The binding auto-unbound on dispatch.
	LineBindingHandle.Invalidate();
	if (!MarkResolved()) { return; }

	Finished.Broadcast(Player, Line);
	SetReadyToDestroy();
}

void UKzAsyncPlayDialogueLine::NotifyCancelled()
{
	if (!MarkResolved()) { return; }

	Cancelled.Broadcast(DialoguePlayer, NoLine());
	SetReadyToDestroy();
}

bool UKzAsyncPlayDialogueLine::IsOwnContent(UKzDialoguePlayer& Player, const FGuid& LineId) const
{
	return Player.ResolveLineRefToMatchSet(LaunchRef).Contains(LineId);
}

// ------------------------------------------------------------------------------------------------
// UKzAsyncPlayDialogueLineInline
// ------------------------------------------------------------------------------------------------

UKzAsyncPlayDialogueLineInline* UKzAsyncPlayDialogueLineInline::PlayDialogueLineFromAsset(const UObject* WorldContextObject, UKzDialogueAsset* Asset, FGuid LineId, FGameplayTag InChannel, int32 InPriority, AActor* InOwner)
{
	UKzAsyncPlayDialogueLineInline* Action = NewObject<UKzAsyncPlayDialogueLineInline>();
	Action->WorldContext = const_cast<UObject*>(WorldContextObject);
	Action->LaunchRef.Asset = Asset;
	Action->LaunchRef.LineId = LineId;
	Action->Channel = InChannel;
	Action->Priority = InPriority;
	Action->Owner = InOwner;
	if (WorldContextObject)
	{
		Action->RegisterWithGameInstance(const_cast<UObject*>(WorldContextObject));
	}
	return Action;
}

// ------------------------------------------------------------------------------------------------
// UKzAsyncDialogueSequenceAction
// ------------------------------------------------------------------------------------------------

FGameplayTag UKzAsyncDialogueSequenceAction::ResolveLaunchChannel(const UKzDialogueSubsystem& Subsystem) const
{
	// First-entry rule, matching the subsystem's sequence play paths.
	if (EntryRefs.IsEmpty())
	{
		return Channel;
	}
	return Subsystem.ResolveChannelForEntry(Channel, EntryRefs[0].Asset.LoadSynchronous(), EntryRefs[0].LineId);
}

const UKzSpeakerAsset* UKzAsyncDialogueSequenceAction::ResolveLaunchSpeaker() const
{
	const UKzDialogueAsset* Asset = EntryRefs.IsEmpty() ? nullptr : EntryRefs[0].Asset.LoadSynchronous();
	return Asset ? Asset->GetEntrySpeaker(EntryRefs[0].LineId) : nullptr;
}

void UKzAsyncDialogueSequenceAction::Activate()
{
	Super::Activate();

	GatherEntryRefs(EntryRefs);
	LastFinishedLine = NoLine();

	if (!WorldContext || EntryRefs.IsEmpty() || !AcquirePlayer())
	{
		NotifyCancelled();
		return;
	}

	UKzDialoguePlayer* Result = LaunchPlayback();
	if (Result != DialoguePlayer)
	{
		NotifyCancelled();
		return;
	}

	// From the moment it starts, the sequence is the player's whole dialogue until it finishes, so every
	// line finished then is ours; entries skipped at launch (alias cooldowns) simply never show up.
	TrackQueuedRequest();
	DialoguePlayer->OnLineFinished.AddDynamic(this, &UKzAsyncDialogueSequenceAction::HandleLineFinished);
	SubscribeDialogueFinished();
	Started.Broadcast(DialoguePlayer, NoLine());
}

void UKzAsyncDialogueSequenceAction::HandleLineFinished(UKzDialoguePlayer* Player, const FKzDialogueLine& Line)
{
	if (IsQueued()) { return; }

	LastFinishedLine = Line;
	LineFinished.Broadcast(Player, Line);
}

void UKzAsyncDialogueSequenceAction::HandleDialogueFinished(UKzDialoguePlayer* Player, EKzDialogueFinishReason Reason)
{
	if (IsQueued()) { return; }

	if (Reason != EKzDialogueFinishReason::Completed)
	{
		NotifyCancelled();
		return;
	}

	if (!MarkResolved()) { return; }
	Finished.Broadcast(Player, LastFinishedLine);
	SetReadyToDestroy();
}

void UKzAsyncDialogueSequenceAction::NotifyCancelled()
{
	if (!MarkResolved()) { return; }

	Cancelled.Broadcast(DialoguePlayer, NoLine());
	SetReadyToDestroy();
}

bool UKzAsyncDialogueSequenceAction::IsOwnContent(UKzDialoguePlayer& Player, const FGuid& LineId) const
{
	for (const FKzDialogueLineRef& Ref : EntryRefs)
	{
		if (Player.ResolveLineRefToMatchSet(Ref).Contains(LineId))
		{
			return true;
		}
	}
	return false;
}

// ------------------------------------------------------------------------------------------------
// UKzAsyncPlayDialogueLineList
// ------------------------------------------------------------------------------------------------

UKzAsyncPlayDialogueLineList* UKzAsyncPlayDialogueLineList::PlayDialogueLineList(const UObject* WorldContextObject, const FKzDialogueLineList& Lines, FGameplayTag InChannel, int32 InPriority, AActor* InOwner)
{
	UKzAsyncPlayDialogueLineList* Action = NewObject<UKzAsyncPlayDialogueLineList>();
	Action->WorldContext = const_cast<UObject*>(WorldContextObject);
	Action->LaunchList = Lines;
	Action->Channel = InChannel;
	Action->Priority = InPriority;
	Action->Owner = InOwner;
	if (WorldContextObject)
	{
		Action->RegisterWithGameInstance(const_cast<UObject*>(WorldContextObject));
	}
	return Action;
}

UKzDialogueAssetSession* UKzAsyncPlayDialogueLineList::LaunchSession()
{
	return UKzDialogueFunctionLibrary::PlayDialogueLineList(WorldContext, LaunchList, Channel, Priority, Owner.Get());
}

// ------------------------------------------------------------------------------------------------
// UKzAsyncPlayDialogueLineRefs
// ------------------------------------------------------------------------------------------------

UKzAsyncPlayDialogueLineRefs* UKzAsyncPlayDialogueLineRefs::PlayDialogueLineRefs(const UObject* WorldContextObject, const TArray<FKzDialogueLineRef>& Lines, FGameplayTag InChannel, int32 InPriority, AActor* InOwner)
{
	UKzAsyncPlayDialogueLineRefs* Action = NewObject<UKzAsyncPlayDialogueLineRefs>();
	Action->WorldContext = const_cast<UObject*>(WorldContextObject);
	Action->LaunchRefs = Lines;
	Action->Channel = InChannel;
	Action->Priority = InPriority;
	Action->Owner = InOwner;
	if (WorldContextObject)
	{
		Action->RegisterWithGameInstance(const_cast<UObject*>(WorldContextObject));
	}
	return Action;
}

void UKzAsyncPlayDialogueLineRefs::GatherEntryRefs(TArray<FKzDialogueLineRef>& OutRefs) const
{
	OutRefs = LaunchRefs;
}

UKzDialoguePlayer* UKzAsyncPlayDialogueLineRefs::LaunchPlayback()
{
	return UKzDialogueFunctionLibrary::PlayDialogueLineRefs(WorldContext, LaunchRefs, Channel, Priority, Owner.Get());
}

// ------------------------------------------------------------------------------------------------
// UKzAsyncPlayDialogueAsset
// ------------------------------------------------------------------------------------------------

UKzAsyncPlayDialogueAsset* UKzAsyncPlayDialogueAsset::PlayDialogueAsset(const UObject* WorldContextObject, UKzDialogueAsset* InAsset, FGameplayTag InChannel, int32 InPriority, EKzDialogueAdvanceMode InAdvanceMode, AActor* InOwner)
{
	UKzAsyncPlayDialogueAsset* Action = NewObject<UKzAsyncPlayDialogueAsset>();
	Action->WorldContext = const_cast<UObject*>(WorldContextObject);
	Action->Asset = InAsset;
	Action->Channel = InChannel;
	Action->Priority = InPriority;
	Action->AdvanceMode = InAdvanceMode;
	Action->Owner = InOwner;
	if (WorldContextObject)
	{
		Action->RegisterWithGameInstance(const_cast<UObject*>(WorldContextObject));
	}
	return Action;
}

UKzDialogueAssetSession* UKzAsyncPlayDialogueAsset::LaunchSession()
{
	return Asset ? UKzDialogueFunctionLibrary::PlayDialogueAsset(WorldContext, Asset, Channel, Priority, AdvanceMode, Owner.Get()) : nullptr;
}

// ------------------------------------------------------------------------------------------------
// UKzAsyncDialogueSessionAction
// ------------------------------------------------------------------------------------------------

void UKzAsyncDialogueSessionAction::Activate()
{
	Super::Activate();
	LastFinishedLine = NoLine();

	// The session resolves each entry's channel and chains runs across channel changes, finishing ONCE
	// for the whole dialogue. We wait on it instead of a single channel player.
	Session = WorldContext ? LaunchSession() : nullptr;
	if (!Session)
	{
		NotifyCancelled();
		return;
	}

	if (!Session->IsPlaying())
	{
		// Finished within the play call (nothing to play, or the first run was refused). Resolve with the
		// session's recorded reason instead of waiting for a finish event that already fired.
		HandleSessionFinished(Session->GetCurrentPlayer(), Session->GetFinishReason());
		return;
	}

	// Bind AFTER playing: launching may interrupt previous channel content, which broadcasts
	// the session's OnDialogueFinished during the play call above.
	Session->OnLineFinished.AddDynamic(this, &UKzAsyncDialogueSessionAction::HandleSessionLineFinished);
	Session->OnDialogueFinished.AddDynamic(this, &UKzAsyncDialogueSessionAction::HandleSessionFinished);
	Started.Broadcast(Session->GetCurrentPlayer(), NoLine());
}

void UKzAsyncDialogueSessionAction::HandleSessionLineFinished(UKzDialoguePlayer* Player, const FKzDialogueLine& Line)
{
	LastFinishedLine = Line;
	LineFinished.Broadcast(Player, Line);
}

void UKzAsyncDialogueSessionAction::HandleSessionFinished(UKzDialoguePlayer* Player, EKzDialogueFinishReason Reason)
{
	if (!MarkResolved()) { return; }

	if (Reason == EKzDialogueFinishReason::Completed)
	{
		Finished.Broadcast(Player, LastFinishedLine);
	}
	else
	{
		Cancelled.Broadcast(Player, NoLine());
	}
	SetReadyToDestroy();
}

void UKzAsyncDialogueSessionAction::Stop()
{
	if (!Session) { return; }

	// Unbind first so the session's finish (fired by Stop) doesn't also route through HandleSessionFinished;
	// then resolve as cancelled ourselves.
	Session->OnLineFinished.RemoveAll(this);
	Session->OnDialogueFinished.RemoveAll(this);
	Session->Stop();
	NotifyCancelled();
}

void UKzAsyncDialogueSessionAction::Interrupt()
{
	if (!Session) { return; }

	Session->OnLineFinished.RemoveAll(this);
	Session->OnDialogueFinished.RemoveAll(this);
	Session->Interrupt();
	NotifyCancelled();
}

void UKzAsyncDialogueSessionAction::SetReadyToDestroy()
{
	if (Session)
	{
		Session->OnLineFinished.RemoveAll(this);
		Session->OnDialogueFinished.RemoveAll(this);
		Session = nullptr;
	}
	Super::SetReadyToDestroy();
}

void UKzAsyncDialogueSessionAction::NotifyCancelled()
{
	if (!MarkResolved()) { return; }

	Cancelled.Broadcast(Session ? Session->GetCurrentPlayer() : nullptr, NoLine());
	SetReadyToDestroy();
}