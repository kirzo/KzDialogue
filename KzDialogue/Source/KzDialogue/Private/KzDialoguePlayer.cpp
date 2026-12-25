// Copyright 2026 kirzo

#include "KzDialoguePlayer.h"
#include "KzDialogue.h"
#include "KzDialogueProvider.h"
#include "Settings/KzDialogueSettings.h"
#include "KzDialogueAsset.h"
#include "KzDialogueFunctionLibrary.h"
#include "KzDialogueMemorySubsystem.h"
#include "KzNamedTokenSubsystem.h"
#include "KzDialogueSubsystem.h"
#include "KzDialogueTimeline.h"
#include "KzDialogueSpeakerComponent.h"
#include "Net/KzDialogueNetProvider.h"
#include "Net/KzDialogueNetComponent.h"

#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

/** A line that started this long before reaching a copy is joined where it goes, not from its start: more than any network delay. */
static constexpr double LateLineThreshold = 0.5;

UKzDialoguePlayer::UKzDialoguePlayer()
{
}

UWorld* UKzDialoguePlayer::GetWorld() const
{
	// Outered to the world subsystem that created it.
	return GetOuter() ? GetOuter()->GetWorld() : nullptr;
}

void UKzDialoguePlayer::BeginDestroy()
{
	FlushTimeline();
	StopLineAudio(0.0f);
	StopReleasedAudios(0.0f);
	// Hard teardown skips the decay ticks, so close the current speaker's mouth explicitly.
	if (UKzDialogueSpeakerComponent* Speaker = SpeakingSpeaker.Get())
	{
		Speaker->SetSpeakingLevel(0.0f);
	}
	SpeakingSpeaker = nullptr;
	SetVoicedSpeaker(nullptr);
	ClearTimer(LineTimerHandle);
	ClearTimer(LineStartDelayTimerHandle);
	ClearTimer(ViewWatchdogHandle);
	Super::BeginDestroy();
}

// ---------------------------------------------------------------------------------------
// Public commands
// ---------------------------------------------------------------------------------------

void UKzDialoguePlayer::SetProvider(UKzDialogueProvider* InProvider)
{
	if (!IsValid(InProvider)) return;

	if (IsPlaying() || IsValid(Provider))
	{
		Abort();
	}

	Provider = InProvider;
	Provider->Reset();
}

void UKzDialoguePlayer::StartDialogue()
{
	if (!IsValid(Provider) || State != EKzDialogueState::Idle)
	{
		return;
	}

	if (!bProxy)
	{
		++NetDialogueSerial;
		NetLineSerial = 0;
		NetPhase = EKzDialogueNetPhase::Playing;
		PublishNet();
	}

	const uint32 Serial = StateSerial;
	OnDialogueStarted.Broadcast(this);
	if (Serial == StateSerial)
	{
		Enter_Entering();
	}
}

void UKzDialoguePlayer::Pause()
{
	if (State == EKzDialogueState::Idle || bPaused || RefusesLocalControl(TEXT("Pause")))
	{
		return;
	}

	bPaused = true;
	SetTimersPaused(true);
	if (IsValid(ActiveAudio))
	{
		ActiveAudio->SetPaused(true);
	}

	PublishNet();
	OnPaused.Broadcast(this);
}

void UKzDialoguePlayer::Resume()
{
	if (!bPaused || RefusesLocalControl(TEXT("Resume")))
	{
		return;
	}

	bPaused = false;
	SetTimersPaused(false);
	if (IsValid(ActiveAudio))
	{
		ActiveAudio->SetPaused(false);
	}

	PublishNet();
	const uint32 Serial = StateSerial;
	OnResumed.Broadcast(this);
	if (Serial == StateSerial && !bPaused && bAdvanceOnResume)
	{
		bAdvanceOnResume = false;
		OnPhaseAcksDone();
	}
}

void UKzDialoguePlayer::Stop()
{
	if (RefusesLocalControl(TEXT("Stop")))
	{
		return;
	}
	if (State == EKzDialogueState::Idle)
	{
		// A dialogue set up but never started still reports its end to whoever waits on it.
		if (IsValid(Provider)) { FinishWithReason(EKzDialogueFinishReason::Stopped); }
		return;
	}

	bStopRequested = true;
	Resume();
	if (!bStopRequested)
	{
		// The dialogue already finished while resuming.
		return;
	}

	switch (State)
	{
	case EKzDialogueState::Entering:
		Enter_Exiting();
		break;
	case EKzDialogueState::LineEntering:
	case EKzDialogueState::LinePlaying:
		ClearTimer(LineTimerHandle);
		if (bLinePresented) { Enter_LineExiting(); }
		else { Enter_Exiting(); }
		break;
	case EKzDialogueState::Waiting:
		Enter_Exiting();
		break;
	default:
		// Exiting phases: the flag ends the dialogue at the next step.
		break;
	}
}

void UKzDialoguePlayer::Abort()
{
	if (RefusesLocalControl(TEXT("Abort")))
	{
		return;
	}
	if (State == EKzDialogueState::Idle)
	{
		// Continue-policy tails may outlive the dialogue: a hard stop on an idle player silences the channel.
		StopReleasedAudios(0.0f);
		if (IsValid(Provider)) { FinishWithReason(EKzDialogueFinishReason::Aborted); }
		return;
	}

	StopLineAudio(0.0f);
	StopReleasedAudios(0.0f);
	FinishWithReason(EKzDialogueFinishReason::Aborted);
}

void UKzDialoguePlayer::Interrupt()
{
	if (RefusesLocalControl(TEXT("Interrupt")))
	{
		return;
	}
	if (State == EKzDialogueState::Idle)
	{
		StopReleasedAudios(0.1f);
		if (IsValid(Provider)) { FinishWithReason(EKzDialogueFinishReason::Interrupted); }
		return;
	}

	StopLineAudio(0.1f);
	StopReleasedAudios(0.1f);
	FinishWithReason(EKzDialogueFinishReason::Interrupted);
}

void UKzDialoguePlayer::FinishExit()
{
	if (State != EKzDialogueState::Exiting)
	{
		return;
	}

	// The tails of its last line would overlap the dialogue taking over, as on Interrupt.
	StopReleasedAudios(0.1f);
	FinishWithReason(bStopRequested ? EKzDialogueFinishReason::Stopped : EKzDialogueFinishReason::Completed);
}

void UKzDialoguePlayer::StopAllAudio(float FadeTime)
{
	StopLineAudio(FadeTime);
	StopReleasedAudios(FadeTime);
}

void UKzDialoguePlayer::Next()
{
	// A held line waits for its provider, such as a choice being made.
	if (bPaused || bHoldingLine)
	{
		return;
	}

	const bool bRevealing = State == EKzDialogueState::LineEntering && bLinePresented && AdvanceMode == EKzDialogueAdvanceMode::Manual;
	if (bProxy && !bRevealing)
	{
		// A copy's line moves on when the server's does; only the reveal is this machine's own.
		UKzDialogueSubsystem* Subsystem = IsPlaying() ? Cast<UKzDialogueSubsystem>(GetOuter()) : nullptr;
		if (Subsystem) { Subsystem->SendNext(*this); }
		return;
	}

	if (bRevealing)
	{
		// The first Next completes the reveal; the views' late enter acks are ignored.
		const uint32 Serial = StateSerial;
		OnRequestLineRevealComplete.Broadcast(this, CurrentLine);
		if (Serial != StateSerial) { return; }

		ClearTimer(ViewWatchdogHandle);
		PendingViewAcks = 0;
		OnPhaseAcksDone();
		return;
	}
	LeaveLine();
}

void UKzDialoguePlayer::SkipLine()
{
	if (!bPaused && !bHoldingLine && !bProxy)
	{
		LeaveLine();
	}
}

void UKzDialoguePlayer::LeaveLine()
{
	if (State == EKzDialogueState::LineEntering && !bLinePresented)
	{
		// Still in its LineStartDelay gap: the line never showed, so it leaves without exit events.
		ClearTimer(LineStartDelayTimerHandle);
		AdvanceToNextLine();
	}
	else if (State == EKzDialogueState::LineEntering || State == EKzDialogueState::LinePlaying)
	{
		EndLine();
	}
}

void UKzDialoguePlayer::EndLine()
{
	ClearTimer(LineTimerHandle);

	// Asking may run the provider on (a dialogue graph walks to its next step), which can end the dialogue.
	const uint32 Serial = StateSerial;
	const bool bHold = IsValid(Provider) && Provider->HoldsLine();
	if (Serial != StateSerial)
	{
		return;
	}

	if (bHold)
	{
		bHoldingLine = true;
		return;
	}
	Enter_LineExiting();
}

void UKzDialoguePlayer::ReleaseHeldLine()
{
	if (!bHoldingLine)
	{
		return;
	}

	bHoldingLine = false;
	if (State == EKzDialogueState::LineEntering || State == EKzDialogueState::LinePlaying)
	{
		ClearTimer(LineTimerHandle);
		Enter_LineExiting();
	}
}

void UKzDialoguePlayer::ResumeWaiting()
{
	if (State != EKzDialogueState::Waiting)
	{
		return;
	}
	if (bPaused)
	{
		bAdvanceOnResume = true;
		return;
	}
	AdvanceToNextLine();
}

// ---------------------------------------------------------------------------------------
// View responses
// ---------------------------------------------------------------------------------------

void UKzDialoguePlayer::ClaimViewResponse()
{
	++PendingViewAcks;

	const UKzDialogueSettings* Settings = UKzDialogueSettings::Get();
	if (Settings && Settings->ViewResponseTimeout > 0.0f)
	{
		ArmTimer(ViewWatchdogHandle, &UKzDialoguePlayer::HandleViewWatchdogElapsed, Settings->ViewResponseTimeout);
	}
}

void UKzDialoguePlayer::HandleViewAck(EKzDialogueState Phase)
{
	// A late ack for a phase already left (stale fade) must not count against the next one.
	if (State != Phase)
	{
		UE_LOG(LogKzDialogue, Verbose, TEXT("Channel '%s': ignored a late %s ack in %s."), *Channel.ToString(), *UEnum::GetValueAsString(Phase), *UEnum::GetValueAsString(State));
		return;
	}
	if (PendingViewAcks <= 0)
	{
		UE_LOG(LogKzDialogue, Warning, TEXT("Channel '%s': a view finished %s without claiming it; call ClaimViewResponse in the request event."), *Channel.ToString(), *UEnum::GetValueAsString(Phase));
		return;
	}

	if (--PendingViewAcks == 0)
	{
		ClearTimer(ViewWatchdogHandle);
		OnPhaseAcksDone();
	}
}

void UKzDialoguePlayer::HandleViewWatchdogElapsed()
{
	if (PendingViewAcks <= 0)
	{
		return;
	}

	UE_LOG(LogKzDialogue, Warning, TEXT("Channel '%s': %d view claim(s) unanswered in %s after %.1f s; advancing without them."),
		*Channel.ToString(), PendingViewAcks, *UEnum::GetValueAsString(State), UKzDialogueSettings::Get()->ViewResponseTimeout);
	PendingViewAcks = 0;
	bAwaitingRemoteView = false;
	OnPhaseAcksDone();
}

void UKzDialoguePlayer::OnPhaseAcksDone()
{
	// A copy of a player's own dialogue: the server waits for this machine's views as well.
	if (bProxy && State != EKzDialogueState::Waiting)
	{
		const bool bLinePhase = State == EKzDialogueState::LineEntering || State == EKzDialogueState::LineExiting;
		SendViewPhaseDone(State, NetDialogueSerial, bLinePhase ? ShownNetLineSerial : 0);
	}

	if (bPaused)
	{
		UE_LOG(LogKzDialogue, Verbose, TEXT("Channel '%s': %s done while paused; advancing on resume."), *Channel.ToString(), *UEnum::GetValueAsString(State));
		bAdvanceOnResume = true;
		return;
	}

	switch (State)
	{
	case EKzDialogueState::Entering:
		if (bStopRequested) { Enter_Exiting(); }
		else { Enter_LineEntering(); }
		break;
	case EKzDialogueState::LineEntering:
		Enter_LinePlaying();
		break;
	case EKzDialogueState::LineExiting:
		AdvanceAfterLineExit();
		break;
	case EKzDialogueState::Waiting:
		AdvanceToNextLine();
		break;
	case EKzDialogueState::Exiting:
		FinishWithReason(bStopRequested ? EKzDialogueFinishReason::Stopped : EKzDialogueFinishReason::Completed);
		break;
	default:
		break;
	}
}

void UKzDialoguePlayer::AdvanceAfterLineExit()
{
	const uint32 Serial = StateSerial;
	OnLineFinished.Broadcast(this, CurrentLine);
	if (Serial == StateSerial)
	{
		AdvanceToNextLine();
	}
}

void UKzDialoguePlayer::AdvanceToNextLine()
{
	if (!bStopRequested && IsValid(Provider) && Provider->HasNext())
	{
		Enter_LineEntering();
	}
	else if (!bStopRequested && IsValid(Provider) && Provider->IsWaiting())
	{
		Enter_Waiting();
	}
	else
	{
		Enter_Exiting();
	}
}

// ---------------------------------------------------------------------------------------
// State entries
// ---------------------------------------------------------------------------------------

// Every broadcast may move the player on (a listener skipping, stopping or replacing the dialogue):
// each entry captures the serial after its transition and stops as soon as it changed.

void UKzDialoguePlayer::SetState(EKzDialogueState NewState)
{
	UE_LOG(LogKzDialogue, Verbose, TEXT("Channel '%s': %s -> %s, line %s, %d pending view ack(s)."), *Channel.ToString(), *UEnum::GetValueAsString(State), *UEnum::GetValueAsString(NewState), *CurrentLine.LineId.ToString(), PendingViewAcks);
	State = NewState;
	++StateSerial;
	bAdvanceOnResume = false;
	bAwaitingRemoteView = false;
	ClearTimer(ViewWatchdogHandle);
}

void UKzDialoguePlayer::Enter_Entering()
{
	SetState(EKzDialogueState::Entering);
	const uint32 Serial = StateSerial;
	PrefetchLineAudio();

	PendingViewAcks = 0;
	ClaimRemoteView();
	OnRequestDialogueEnter.Broadcast(this);
	if (Serial == StateSerial && PendingViewAcks == 0)
	{
		OnPhaseAcksDone();
	}
}

void UKzDialoguePlayer::Enter_LineEntering()
{
	if (!IsValid(Provider) || !Provider->HasNext())
	{
		if (IsValid(Provider) && Provider->IsWaiting()) { Enter_Waiting(); }
		else { Enter_Exiting(); }
		return;
	}

	SetState(EKzDialogueState::LineEntering);
	bLinePresented = false;
	bHoldingLine = false;
	TimelineClock = 0.0f;

	const FKzDialogueLine PreviousLine = MoveTemp(CurrentLine);
	CurrentLine = Provider->Advance();

	// Sent before the ambient arguments: each machine resolves those for itself.
	PresentOffset = 0.0f;
	if (!bProxy)
	{
		++NetLineSerial;
		NetPhase = EKzDialogueNetPhase::Playing;
		const UKzDialogueSubsystem* Subsystem = Cast<UKzDialogueSubsystem>(GetOuter());
		NetLineEnterTime = Subsystem ? Subsystem->GetServerTime() : 0.0;
		PublishNet(&CurrentLine);
	}
	else
	{
		ShownNetLineSerial = NetLineSerial;
		PresentOffset = GetLateLineOffset();
	}
	PrefetchLineAudio();

	// Decide what to do with the previous line's audio now that we know the incoming one.
	ResolveOutgoingAudio(PreviousLine, &CurrentLine);

	// Ambient template arguments go in before anyone sees the line, so every event and view gets a copy that formats.
	ResolveLineFormatArguments();

	// Silent pre-line gap: nothing presents (no subtitle, audio or view enter) until it elapses. A line joined under way is past it, one requested under way that far into it.
	const float Gap = FMath::Max(0.0f, CurrentLine.LineStartDelay) / FMath::Max(0.1f, TimeScale) - CurrentLine.StartOffset;
	if (Gap < 0.0f)
	{
		PresentOffset = -Gap;
	}
	if (PresentOffset <= 0.0f && Gap > UE_KINDA_SMALL_NUMBER && ArmTimer(LineStartDelayTimerHandle, &UKzDialoguePlayer::HandleLineStartDelayElapsed, Gap))
	{
		return;
	}

	PresentLine();
}

void UKzDialoguePlayer::HandleLineStartDelayElapsed()
{
	if (State == EKzDialogueState::LineEntering && !bLinePresented)
	{
		PresentLine();
	}
}

void UKzDialoguePlayer::PresentLine()
{
	const uint32 Serial = StateSerial;
	bLinePresented = true;

	// The server's memory counts it, not each copy.
	UKzDialogueMemorySubsystem* Memory = bProxy ? nullptr : UKzDialogueMemorySubsystem::Get(this);
	if (Memory)
	{
		Memory->RecordLinePresented(CurrentLine);
	}
	OnLineStarted.Broadcast(this, CurrentLine);
	if (Serial != StateSerial) { return; }

	DispatchSpecificLineEvent(SpecificLineStartedBindings, CurrentLine);
	if (Serial != StateSerial) { return; }

	// The notify timeline starts with the audio, so its seconds are the take's.
	if (bStartAudioOnLineEnter)
	{
		StartLineAudio();
		BakeTimeline();
	}

	PendingViewAcks = 0;
	ClaimRemoteView();
	OnRequestLineEnter.Broadcast(this, CurrentLine);
	if (Serial == StateSerial && PendingViewAcks == 0)
	{
		OnPhaseAcksDone();
	}
}

void UKzDialoguePlayer::Enter_LinePlaying()
{
	SetState(EKzDialogueState::LinePlaying);

	if (!bStartAudioOnLineEnter)
	{
		StartLineAudio();
		BakeTimeline();
	}

	// Manual mode holds the line on screen until Next(), a held line until its provider lets go, and a copy's line until the server's moves on: no auto-advance timer.
	if (AdvanceMode == EKzDialogueAdvanceMode::Manual || bHoldingLine || bProxy)
	{
		return;
	}

	if (!ArmTimer(LineTimerHandle, &UKzDialoguePlayer::HandleLineTimerElapsed, FMath::Max(0.1f, ResolveLineDuration(CurrentLine) - PresentOffset)))
	{
		// No world (unlikely in normal use): advance immediately.
		HandleLineTimerElapsed();
	}
}

void UKzDialoguePlayer::Enter_LineExiting()
{
	SetState(EKzDialogueState::LineExiting);
	const uint32 Serial = StateSerial;
	bHoldingLine = false;
	if (!bProxy)
	{
		NetPhase = EKzDialogueNetPhase::LineExiting;
		PublishNet();
	}

	// Audio still waiting on its AudioStartDelay must never start now.
	ClearTimer(AudioDelayTimerHandle);
	ClearTimer(LineStartDelayTimerHandle);

	FlushTimeline();
	if (Serial != StateSerial) { return; }

	PendingViewAcks = 0;
	ClaimRemoteView();
	OnRequestLineExit.Broadcast(this, CurrentLine);
	if (Serial != StateSerial) { return; }

	DispatchSpecificLineEvent(SpecificLineFinishedBindings, CurrentLine);
	if (Serial == StateSerial && PendingViewAcks == 0)
	{
		OnPhaseAcksDone();
	}
}

void UKzDialoguePlayer::Enter_Waiting()
{
	SetState(EKzDialogueState::Waiting);
	if (!bProxy)
	{
		NetPhase = EKzDialogueNetPhase::Waiting;
		PublishNet();
	}
}

void UKzDialoguePlayer::Enter_Exiting()
{
	SetState(EKzDialogueState::Exiting);
	const uint32 Serial = StateSerial;
	if (!bProxy)
	{
		NetPhase = EKzDialogueNetPhase::Exiting;
		PublishNet();
	}

	ResolveOutgoingAudio(CurrentLine, nullptr);
	PendingViewAcks = 0;
	ClaimRemoteView();
	OnRequestDialogueExit.Broadcast(this);
	if (Serial == StateSerial && PendingViewAcks == 0)
	{
		OnPhaseAcksDone();
	}
}

// ---------------------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------------------

bool UKzDialoguePlayer::ArmTimer(FTimerHandle& Handle, void (UKzDialoguePlayer::*Callback)(), float Delay)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	FTimerManager& TimerManager = World->GetTimerManager();
	TimerManager.SetTimer(Handle, this, Callback, Delay, /*loop=*/false);
	if (bPaused)
	{
		TimerManager.PauseTimer(Handle);
	}
	return true;
}

void UKzDialoguePlayer::ClearTimer(FTimerHandle& Handle)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(Handle);
	}
}

void UKzDialoguePlayer::SetTimersPaused(bool bPause)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FTimerManager& TimerManager = World->GetTimerManager();
	FTimerHandle* Handles[] = { &LineTimerHandle, &LineStartDelayTimerHandle, &AudioDelayTimerHandle, &AudioStopTimerHandle, &ViewWatchdogHandle };
	for (FTimerHandle* Handle : Handles)
	{
		if (bPause) { TimerManager.PauseTimer(*Handle); }
		else { TimerManager.UnPauseTimer(*Handle); }
	}
}

void UKzDialoguePlayer::HandleLineTimerElapsed()
{
	if (State != EKzDialogueState::LinePlaying)
	{
		return;
	}

	// Timers tick before tickables: catch the timeline up to the line end, so points placed there still fire.
	const uint32 Serial = StateSerial;
	EvaluateTimeline(FMath::Max(0.0f, CachedLineDuration - TimelineClock));
	if (Serial != StateSerial)
	{
		return;
	}

	bLineTimeElapsed = true;
	EndLine();
}

void UKzDialoguePlayer::FinishWithReason(EKzDialogueFinishReason Reason)
{
	// A state ending in the flush may itself have finished or replaced the dialogue.
	const uint32 Serial = StateSerial;
	FlushTimeline();
	if (Serial != StateSerial)
	{
		return;
	}

	if (IsValid(Provider))
	{
		Provider->HandleFinishing(Reason);
	}

	ClearTimer(LineTimerHandle);
	ClearTimer(LineStartDelayTimerHandle);
	SetState(EKzDialogueState::Idle);
	bPaused = false;
	bStopRequested = false;
	bLinePresented = false;
	bHoldingLine = false;
	PendingViewAcks = 0;
	Provider = nullptr;
	CurrentLine = FKzDialogueLine{};
	AudioPrefetchHandle.Reset();

	if (!bProxy)
	{
		NetPhase = EKzDialogueNetPhase::Idle;
		NetFinishReason = Reason;
		PublishNet();
	}
	OnDialogueFinished.Broadcast(this, Reason);
}

float UKzDialoguePlayer::ResolveLineDuration(const FKzDialogueLine& Line) const
{
	// Loaded, not Get(): in cooked builds or behind an AudioStartDelay the wave may not be in memory yet.
	const USoundBase* Sound = Line.Audio.IsNull() ? nullptr : Line.Audio.LoadSynchronous();
	const float Duration = Line.ResolveTotalDuration(Sound ? Sound->GetDuration() : 0.0f, GetReadingSpeedScale());

	// Apply TimeScale, but clamp to a sane minimum so we never set a 0-duration timer.
	return FMath::Max(0.1f, Duration / FMath::Max(0.1f, TimeScale));
}

float UKzDialoguePlayer::GetLineProgress(bool bWholeLine) const
{
	if (!IsPlaying())
	{
		return 0.0f;
	}

	if (bWholeLine)
	{
		const float Gap = FMath::Max(0.0f, CurrentLine.LineStartDelay) / FMath::Max(0.1f, TimeScale);
		const UWorld* World = GetWorld();
		const float GapElapsed = State == EKzDialogueState::LineEntering && !bLinePresented && World ? FMath::Max(0.0f, World->GetTimerManager().GetTimerElapsed(LineStartDelayTimerHandle)) : Gap;
		return FMath::Clamp((GapElapsed + TimelineClock) / (Gap + ResolveLineDuration(CurrentLine)), 0.0f, 1.0f);
	}

	const USoundBase* Sound = CurrentLine.Audio.IsNull() ? nullptr : CurrentLine.Audio.LoadSynchronous();
	return CurrentLine.ResolveProgress(TimelineClock, Sound ? Sound->GetDuration() : 0.0f, TimeScale, GetReadingSpeedScale());
}

void UKzDialoguePlayer::ResolveLineFormatArguments()
{
	// Ambient token resolvers only run for lines whose pattern actually uses arguments.
	TArray<FString> ArgumentNames;
	FTextFormat(CurrentLine.Text).GetFormatArgumentNames(ArgumentNames);
	if (ArgumentNames.Num() == 0) { return; }

	const UKzNamedTokenSubsystem* Tokens = UKzNamedTokenSubsystem::Get(this);
	for (const FString& ArgumentName : ArgumentNames)
	{
		// Explicit per-play arguments (set by the call site on its line copy) win over ambient resolvers.
		if (CurrentLine.FormatArguments.Contains(ArgumentName)) { continue; }

		const FKzDialogueTextArgumentResolver* Resolver = Tokens ? Tokens->FindTextArgumentResolver(FName(*ArgumentName)) : nullptr;
		if (Resolver && Resolver->IsBound())
		{
			CurrentLine.FormatArguments.Add(ArgumentName, FFormatArgumentValue(Resolver->Execute(CurrentLine)));
			continue;
		}

		// Data tier: named assets addressed by token ("{Kirzo}", "{Kirzo:given}"). The
		// ":gender" part yields an ETextGender argument for |gender(...) in translations.
		FFormatArgumentValue NamedValue;
		if (UKzDialogueFunctionLibrary::TryResolveNamedArgument(this, ArgumentName, NamedValue))
		{
			CurrentLine.FormatArguments.Add(ArgumentName, NamedValue);
		}
	}
}

// ---------------------------------------------------------------------------------------
// Specific line bindings
// ---------------------------------------------------------------------------------------

TSet<FGuid> UKzDialoguePlayer::ResolveLineRefToMatchSet(const FKzDialogueLineRef& LineRef) const
{
	TSet<FGuid> Result;

	if (!LineRef.IsValid()) { return Result; }

	UKzDialogueAsset* Asset = LineRef.Asset.LoadSynchronous();
	if (!Asset) { return Result; }

	// If the GUID is a line, the match set is just that line.
	if (Asset->IndexOfLine(LineRef.LineId) != INDEX_NONE)
	{
		Result.Add(LineRef.LineId);
		return Result;
	}

	// Otherwise try as alias and expand to all referenced line ids.
	if (const FKzDialogueAlias* Alias = Asset->FindAlias(LineRef.LineId))
	{
		Result.Reserve(Alias->LineIds.Num());
		for (const FGuid& Id : Alias->LineIds)
		{
			Result.Add(Id);
		}
	}

	return Result;
}

FGuid UKzDialoguePlayer::BindOnSpecificLineStarted(const FKzDialogueLineRef& LineRef, const FKzOnDialogueLineSingleEvent& Callback, bool bAutoUnbind)
{
	if (!Callback.IsBound()) { return FGuid(); }

	TSet<FGuid> Matches = ResolveLineRefToMatchSet(LineRef);
	if (Matches.Num() == 0) { return FGuid(); }

	FSpecificLineBinding& Binding = SpecificLineStartedBindings.AddDefaulted_GetRef();
	Binding.Handle = FGuid::NewGuid();
	Binding.MatchingLineIds = MoveTemp(Matches);
	Binding.Callback = Callback;
	Binding.bAutoUnbind = bAutoUnbind;
	return Binding.Handle;
}

FGuid UKzDialoguePlayer::BindOnSpecificLineFinished(const FKzDialogueLineRef& LineRef, const FKzOnDialogueLineSingleEvent& Callback, bool bAutoUnbind)
{
	if (!Callback.IsBound()) { return FGuid(); }

	TSet<FGuid> Matches = ResolveLineRefToMatchSet(LineRef);
	if (Matches.Num() == 0) { return FGuid(); }

	FSpecificLineBinding& Binding = SpecificLineFinishedBindings.AddDefaulted_GetRef();
	Binding.Handle = FGuid::NewGuid();
	Binding.MatchingLineIds = MoveTemp(Matches);
	Binding.Callback = Callback;
	Binding.bAutoUnbind = bAutoUnbind;
	return Binding.Handle;
}

void UKzDialoguePlayer::UnbindSpecificLine(FGuid BindingHandle)
{
	if (!BindingHandle.IsValid()) { return; }

	// Same handle can't be in both arrays (each Bind generates a fresh one), but we
	// don't track which one for simplicity. Removing by predicate is O(n) in both
	// arrays; binding count is expected to be small (handful per player).
	auto MatchesHandle = [BindingHandle](const FSpecificLineBinding& Binding) -> bool
		{
			return Binding.Handle == BindingHandle;
		};

	SpecificLineStartedBindings.RemoveAll(MatchesHandle);
	SpecificLineFinishedBindings.RemoveAll(MatchesHandle);
}

void UKzDialoguePlayer::DispatchSpecificLineEvent(TArray<FSpecificLineBinding>& Bindings, const FKzDialogueLine& Line)
{
	if (Bindings.Num() == 0) { return; }

	// A callback may bind or unbind specific-line bindings.
	// Snapshot the matching bindings before invoking any callback.
	struct FPendingDispatch
	{
		FKzOnDialogueLineSingleEvent Callback;
		FGuid Handle;
		bool bAutoUnbind;
	};

	TArray<FPendingDispatch, TInlineAllocator<4>> Pending;
	for (const FSpecificLineBinding& Binding : Bindings)
	{
		if (Binding.MatchingLineIds.Contains(Line.LineId))
		{
			Pending.Add({ Binding.Callback, Binding.Handle, Binding.bAutoUnbind });
		}
	}

	for (const FPendingDispatch& Dispatch : Pending)
	{
		Dispatch.Callback.ExecuteIfBound(this, Line);
	}

	// Remove auto-unbind entries still present (a callback may already have unbound itself).
	for (const FPendingDispatch& Dispatch : Pending)
	{
		if (Dispatch.bAutoUnbind)
		{
			const FGuid Handle = Dispatch.Handle;
			Bindings.RemoveAll([Handle](const FSpecificLineBinding& Binding) { return Binding.Handle == Handle; });
		}
	}
}

// ---------------------------------------------------------------------------------------
// Timeline evaluation
// ---------------------------------------------------------------------------------------

ETickableTickType UKzDialoguePlayer::GetTickableTickType() const
{
	return HasAnyFlags(RF_ClassDefaultObject) ? ETickableTickType::Never : ETickableTickType::Conditional;
}

bool UKzDialoguePlayer::IsTickable() const
{
	if (SpeakingLevel > UE_KINDA_SMALL_NUMBER)
	{
		return true; // keep ticking to release the jaw toward 0
	}
	if (VoicedSpeaker.IsValid())
	{
		return true; // a tick to see the audio ended and take Dialogue.Speaking away
	}
	// Live audio drives the mouth in any phase; the timeline's clock runs in lines without notifies too, for GetLineProgress.
	return !bPaused && (IsValid(ActiveAudio) || IsTimelineRunning());
}

bool UKzDialoguePlayer::IsTimelineRunning() const
{
	// From the line's audio start (its presentation, or LinePlaying without bStartAudioOnLineEnter) until it exits.
	return !bPaused && bLinePresented && (State == EKzDialogueState::LinePlaying || (State == EKzDialogueState::LineEntering && bStartAudioOnLineEnter));
}

TStatId UKzDialoguePlayer::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UKzDialoguePlayer, STATGROUP_Tickables);
}

void UKzDialoguePlayer::Tick(float DeltaTime)
{
	UpdateSpeakingLevel(DeltaTime);

	if (IsTimelineRunning())
	{
		EvaluateTimeline(DeltaTime);
	}
}

void UKzDialoguePlayer::EvaluateTimeline(float DeltaTime)
{
	TimelineClock += DeltaTime;

	// A notify may move the player on (Next, Stop, a new line on this channel). Flags are set before each
	// call so a flush in between pairs Begin with End, and the loop stops as soon as the state changed.
	const uint32 Serial = StateSerial;
	for (int32 Index = 0; Index < ActiveNotifies.Num(); ++Index)
	{
		FKzDialogueActiveNotify& Entry = ActiveNotifies[Index];
		if (Entry.bDone || !IsValid(Entry.Notify))
		{
			continue;
		}

		if (!Entry.bIsState)
		{
			if (TimelineClock >= Entry.Start)
			{
				Entry.bDone = true;
				if (UKzDialogueNotify* PointNotify = Cast<UKzDialogueNotify>(Entry.Notify))
				{
					PointNotify->Notify(BuildNotifyContext(Entry, TimelineClock, CachedLineDuration));
					if (Serial != StateSerial) { return; }
				}
			}
			continue;
		}

		UKzDialogueNotifyState* StateNotify = Cast<UKzDialogueNotifyState>(Entry.Notify);
		if (!StateNotify)
		{
			Entry.bDone = true;
			continue;
		}

		if (!Entry.bActive && TimelineClock >= Entry.Start)
		{
			Entry.bActive = true;
			StateNotify->NotifyBegin(BuildNotifyContext(Entry, TimelineClock, CachedLineDuration));
			if (Serial != StateSerial) { return; }
		}

		if (!Entry.bActive)
		{
			continue;
		}

		if (!Entry.bFlushBound && TimelineClock >= Entry.End)
		{
			Entry.bActive = false;
			Entry.bDone = true;
			StateNotify->NotifyEnd(BuildNotifyContext(Entry, TimelineClock, CachedLineDuration));
		}
		else
		{
			StateNotify->NotifyTick(BuildNotifyContext(Entry, TimelineClock, CachedLineDuration), DeltaTime);
		}
		if (Serial != StateSerial) { return; }
	}
}

void UKzDialoguePlayer::BakeTimeline()
{
	ActiveNotifies.Reset();
	TimelineClock = PresentOffset;
	CachedLineDuration = 0.0f;
	bLineTimeElapsed = false;

	// Each notify runs where its Run On says: where the line shows, where the dialogue is decided, or both.
	const bool bShownHere = IsPresentedHere();
	const bool bDecidedHere = !bProxy;
	auto RunsHere = [bShownHere, bDecidedHere](EKzDialogueNotifyRunOn RunOn)
	{
		switch (RunOn)
		{
		case EKzDialogueNotifyRunOn::Everywhere: return bShownHere || bDecidedHere;
		case EKzDialogueNotifyRunOn::ServerOnly: return bDecidedHere;
		default: return bShownHere;
		}
	};

	UKzDialogueTimeline* Timeline = CurrentLine.Timeline;
	if (!Timeline || Timeline->IsEmpty())
	{
		return;
	}

	CachedLineDuration = ResolveLineDuration(CurrentLine);
	UKzDialogueSpeakerComponent* LineSpeaker = CurrentLine.Speaker.IsValid() ? UKzDialogueSpeakerComponent::FindSpeaker(this, CurrentLine.Speaker.Asset, GetOwner()) : nullptr;

	FKzDialogueTimeResolveContext ResolveContext;
	ResolveContext.LineDuration = CachedLineDuration;
	// Synchronous load, not Get(): with AudioStartDelay the wave may not be in memory yet at
	// bake time, and anchor sources (audio markers) need it to resolve.
	ResolveContext.Audio = CurrentLine.Audio.IsNull() ? nullptr : CurrentLine.Audio.LoadSynchronous();
	ResolveContext.AudioOffset = CurrentLine.GetAudioTimelineOffset(TimeScale);
	ResolveContext.bWarnOnFallback = true;

	for (const FKzDialogueNotifyTrack& Track : Timeline->Tracks)
	{
		for (const FKzDialogueNotifyEvent& Event : Track.Events)
		{
			if (!Event.bEnabled || !IsValid(Event.Notify) || !RunsHere(Event.Notify->RunOn))
			{
				continue;
			}

			const FKzDialogueTimeSource* Source = Event.TimeSource.GetPtr<FKzDialogueTimeSource>();
			if (!Source)
			{
				continue;
			}

			float Start = 0.0f;
			float End = 0.0f;
			Source->Resolve(ResolveContext, Start, End);

			FKzDialogueActiveNotify& Entry = ActiveNotifies.AddDefaulted_GetRef();
			Entry.Notify = Event.Notify;
			Entry.LineSpeaker = LineSpeaker;
			Entry.bIsState = Event.Notify->IsA<UKzDialogueNotifyState>();
			Entry.Start = Start;
			Entry.End = FMath::Max(Start, End);
			Entry.bFlushBound = Entry.bIsState && (Entry.End >= CachedLineDuration - UE_KINDA_SMALL_NUMBER);
			Entry.bFireIfSkipped = Event.bFireIfSkipped;
		}
	}

	// Joined under way: what already happened stays behind, and what is in progress begins with the next tick.
	if (PresentOffset > 0.0f)
	{
		for (FKzDialogueActiveNotify& Entry : ActiveNotifies)
		{
			Entry.bDone = Entry.bIsState ? (!Entry.bFlushBound && Entry.End <= PresentOffset) : Entry.Start < PresentOffset;
		}
	}
}

void UKzDialoguePlayer::FlushTimeline()
{
	if (ActiveNotifies.Num() == 0)
	{
		return;
	}

	// Moved out first: an End may finish the dialogue or bake a new line, which must find an empty timeline.
	TArray<FKzDialogueActiveNotify> Flushed = MoveTemp(ActiveNotifies);
	const float Clock = TimelineClock;
	const float LineDuration = CachedLineDuration;
	// A Manual line held past its duration also ran its course.
	const bool bCutShort = !bLineTimeElapsed && Clock < LineDuration;

	for (int32 Index = Flushed.Num() - 1; Index >= 0; --Index)
	{
		FKzDialogueActiveNotify& Entry = Flushed[Index];
		if (Entry.bIsState && Entry.bActive && IsValid(Entry.Notify))
		{
			if (UKzDialogueNotifyState* StateNotify = Cast<UKzDialogueNotifyState>(Entry.Notify))
			{
				FKzDialogueNotifyContext Context = BuildNotifyContext(Entry, Clock, LineDuration);
				Context.bCutShort = bCutShort;
				StateNotify->NotifyEnd(Context);
			}
		}
	}

	// Skipped points that opted in.
	for (FKzDialogueActiveNotify& Entry : Flushed)
	{
		if (!Entry.bIsState && !Entry.bDone && Entry.bFireIfSkipped && IsValid(Entry.Notify))
		{
			if (UKzDialogueNotify* PointNotify = Cast<UKzDialogueNotify>(Entry.Notify))
			{
				FKzDialogueNotifyContext Context = BuildNotifyContext(Entry, Clock, LineDuration);
				Context.bCutShort = bCutShort;
				PointNotify->Notify(Context);
			}
		}
	}
}

FKzDialogueNotifyContext UKzDialoguePlayer::BuildNotifyContext(FKzDialogueActiveNotify& Entry, float Clock, float LineDuration)
{
	// One notify instance serves every playback of the line, in every world: claim it for the call about to happen.
	if (IsValid(Entry.Notify))
	{
		Entry.Notify->SetOwningPlayer(this);
	}

	FKzDialogueNotifyContext Context;
	Context.Player = this;
	Context.LineSpeaker = Entry.LineSpeaker;

	UKzDialogueSpeakerComponent* Target = Entry.LineSpeaker;
	if (IsValid(Entry.Notify) && Entry.Notify->TargetSpeakerOverride)
	{
		Target = UKzDialogueSpeakerComponent::FindSpeaker(this, Entry.Notify->TargetSpeakerOverride, GetOwner());
	}

	Context.TargetSpeaker = Target;
	Context.TargetActor = Target ? Target->GetOwner() : nullptr;
	Context.LineDuration = LineDuration;
	Context.CurrentTime = Clock;
	Context.EventStart = Entry.Start;
	Context.EventEnd = Entry.End;
	Context.InstanceData = &Entry.InstanceData;
	return Context;
}

// ---------------------------------------------------------------------------------------
// Network
// ---------------------------------------------------------------------------------------

bool UKzDialoguePlayer::IsPresentedHere() const
{
	const UWorld* World = GetWorld();
	const ENetMode NetMode = World ? World->GetNetMode() : NM_Standalone;
	if (NetMode == NM_DedicatedServer)
	{
		return false;
	}

	// On a listen server, another player's own dialogue shows on their machine only.
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	return NetMode != NM_ListenServer || !Controller || Controller->IsLocalController();
}

void UKzDialoguePlayer::PublishNet(const FKzDialogueLine* NewLine)
{
	if (bProxy || bLocalOnly)
	{
		return;
	}
	if (UKzDialogueSubsystem* Subsystem = Cast<UKzDialogueSubsystem>(GetOuter()))
	{
		Subsystem->PublishPlayer(*this, NewLine);
	}
}

void UKzDialoguePlayer::FillNetEntry(FKzDialogueNetEntry& Entry) const
{
	Entry.Phase = NetPhase;
	Entry.FinishReason = NetFinishReason;
	Entry.AdvanceMode = AdvanceMode;
	Entry.bPaused = bPaused;
	Entry.DialogueSerial = NetDialogueSerial;
	Entry.LineSerial = NetLineSerial;
	Entry.LineEnterTime = NetLineEnterTime;
}

bool UKzDialoguePlayer::WaitsForRemoteView() const
{
	if (bProxy || bLocalOnly)
	{
		return false;
	}

	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	const UWorld* World = GetWorld();
	const ENetMode NetMode = World ? World->GetNetMode() : NM_Standalone;
	return Controller && !Controller->IsLocalController() && (NetMode == NM_DedicatedServer || NetMode == NM_ListenServer);
}

// Entering and Exiting happen once per dialogue; the line phases once per line.
static bool IsLinePhase(EKzDialogueState Phase)
{
	return Phase == EKzDialogueState::LineEntering || Phase == EKzDialogueState::LineExiting;
}

void UKzDialoguePlayer::ClaimRemoteView()
{
	if (!WaitsForRemoteView())
	{
		return;
	}

	const bool bEarly = EarlyRemotePhase == State && EarlyRemoteDialogueSerial == NetDialogueSerial && (!IsLinePhase(State) || EarlyRemoteLineSerial == NetLineSerial);
	EarlyRemotePhase = EKzDialogueState::Idle;
	if (bEarly)
	{
		// Its copy got there first.
		return;
	}

	bAwaitingRemoteView = true;
	ClaimViewResponse();
}

void UKzDialoguePlayer::HandleRemoteViewPhaseDone(EKzDialogueState Phase, int32 InDialogueSerial, int32 InLineSerial)
{
	if (InDialogueSerial != NetDialogueSerial || (IsLinePhase(Phase) && InLineSerial != NetLineSerial))
	{
		return;
	}

	if (bAwaitingRemoteView && State == Phase)
	{
		bAwaitingRemoteView = false;
		HandleViewAck(Phase);
		return;
	}

	// Ahead of this machine (still in the line's start gap, say): counted when it gets to the phase.
	EarlyRemotePhase = Phase;
	EarlyRemoteDialogueSerial = InDialogueSerial;
	EarlyRemoteLineSerial = InLineSerial;
}

void UKzDialoguePlayer::SendViewPhaseDone(EKzDialogueState Phase, int32 InDialogueSerial, int32 InLineSerial) const
{
	// Only a player's own dialogue waits for its copy; the shared ones wait for nobody away.
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	UKzDialogueSubsystem* Subsystem = Cast<UKzDialogueSubsystem>(GetOuter());
	if (bProxy && Controller && Controller->IsLocalController() && Subsystem)
	{
		Subsystem->SendViewPhaseDone(*this, Phase, InDialogueSerial, InLineSerial);
	}
}

float UKzDialoguePlayer::GetReadingSpeedScale() const
{
	// A player's own dialogue reads at that player's speed, which their machine sends to the server.
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	const UKzDialogueNetComponent* Component = Controller && !Controller->IsLocalController() ? Controller->FindComponentByClass<UKzDialogueNetComponent>() : nullptr;
	return Component && Component->ReadingSpeedScale > 0.0f ? Component->ReadingSpeedScale : UKzDialogueSettings::GetReadingSpeedScale();
}

float UKzDialoguePlayer::GetLateLineOffset() const
{
	const UKzDialogueNetProvider* NetProvider = Cast<UKzDialogueNetProvider>(Provider);
	const UKzDialogueSubsystem* Subsystem = Cast<UKzDialogueSubsystem>(GetOuter());
	if (!NetProvider || !NetProvider->bTakenLineLate || !Subsystem)
	{
		return 0.0f;
	}

	// Where the server's line is now, past its start gap.
	const double SinceEnter = Subsystem->GetServerTime() - NetProvider->TakenLineEnterTime;
	return FMath::Max(0.0f, static_cast<float>(SinceEnter) - FMath::Max(0.0f, CurrentLine.LineStartDelay));
}

void UKzDialoguePlayer::BecomeProxy()
{
	if (IsPlaying() || IsValid(Provider))
	{
		Interrupt();
	}
	bProxy = true;
}

void UKzDialoguePlayer::EndProxy()
{
	TGuardValue<bool> Applying(bApplyingNetEntry, true);
	if (IsPlaying() || IsValid(Provider))
	{
		Interrupt();
	}
}

bool UKzDialoguePlayer::RefusesLocalControl(const TCHAR* Command) const
{
	if (!bProxy || bApplyingNetEntry || (State == EKzDialogueState::Idle && !IsValid(Provider)))
	{
		return false;
	}

	UE_LOG(LogKzDialogue, Warning, TEXT("Channel '%s': %s refused on a copy of the server's player; the server decides its dialogue."), *Channel.ToString(), Command);
	return true;
}

void UKzDialoguePlayer::ApplyNetEntry(const FKzDialogueNetEntry& Entry)
{
	TGuardValue<bool> Applying(bApplyingNetEntry, true);
	AdvanceMode = Entry.AdvanceMode;

	if (Entry.Phase == EKzDialogueNetPhase::Idle)
	{
		NetDialogueSerial = Entry.DialogueSerial;
		NetPhase = Entry.Phase;
		EndProxyDialogue(Entry.FinishReason);
		return;
	}

	// A new dialogue, or the first this copy sees of one: it starts here, waiting for the server's line.
	if (Entry.DialogueSerial != NetDialogueSerial || !IsValid(Cast<UKzDialogueNetProvider>(Provider)))
	{
		if (IsPlaying() || IsValid(Provider))
		{
			Interrupt();
		}
		NetDialogueSerial = Entry.DialogueSerial;
		NetLineSerial = 0;
		NetPhase = EKzDialogueNetPhase::Playing;
		SetProvider(NewObject<UKzDialogueNetProvider>(this));
		StartDialogue();
	}

	// A listener of the start may have ended it.
	UKzDialogueNetProvider* NetProvider = Cast<UKzDialogueNetProvider>(Provider);
	if (!NetProvider)
	{
		return;
	}

	const bool bNewLine = Entry.Phase == EKzDialogueNetPhase::Playing && Entry.LineSerial != NetLineSerial;
	const bool bPhaseChanged = Entry.Phase != NetPhase;
	NetPhase = Entry.Phase;
	NetProvider->bEnded = Entry.Phase == EKzDialogueNetPhase::Exiting;
	if (bNewLine)
	{
		NetLineSerial = Entry.LineSerial;
		FKzDialogueLine Line;
		if (Entry.Line.Resolve(Line))
		{
			// Late by more than the network's own delay: this machine joins it, or the dialogue, under way.
			const UKzDialogueSubsystem* Subsystem = Cast<UKzDialogueSubsystem>(GetOuter());
			const double Since = Subsystem ? Subsystem->GetServerTime() - Entry.LineEnterTime - FMath::Max(0.0f, Line.LineStartDelay) : 0.0;
			NetProvider->SetNextLine(MoveTemp(Line), Entry.LineEnterTime, Since > LateLineThreshold);
		}
	}
	if (bNewLine || bPhaseChanged)
	{
		MoveOnFromLine();
	}

	// Told to leave a line it is not showing (never presented, or already left), or a dialogue it already ended: done at once, so the server does not wait for it.
	if (bPhaseChanged && Entry.Phase == EKzDialogueNetPhase::LineExiting && State != EKzDialogueState::LineExiting)
	{
		SendViewPhaseDone(EKzDialogueState::LineExiting, Entry.DialogueSerial, Entry.LineSerial);
	}
	if (bPhaseChanged && Entry.Phase == EKzDialogueNetPhase::Exiting && State == EKzDialogueState::Idle)
	{
		SendViewPhaseDone(EKzDialogueState::Exiting, Entry.DialogueSerial, 0);
	}

	if (Entry.bPaused != bPaused)
	{
		if (Entry.bPaused) { Pause(); }
		else { Resume(); }
	}
}

void UKzDialoguePlayer::MoveOnFromLine()
{
	if (State != EKzDialogueState::Waiting)
	{
		LeaveLine();
		return;
	}

	// Out of waiting only for a line, or for the end.
	if (IsValid(Provider) && (Provider->HasNext() || !Provider->IsWaiting()))
	{
		AdvanceToNextLine();
	}
}

void UKzDialoguePlayer::EndProxyDialogue(EKzDialogueFinishReason Reason)
{
	if (!IsPlaying() && !IsValid(Provider))
	{
		return;
	}

	switch (Reason)
	{
	case EKzDialogueFinishReason::Aborted:
		Abort();
		break;
	case EKzDialogueFinishReason::Interrupted:
		Interrupt();
		break;
	case EKzDialogueFinishReason::Stopped:
		Stop();
		break;
	default:
		// Out through this machine's own exit, as the server's dialogue went.
		if (UKzDialogueNetProvider* NetProvider = Cast<UKzDialogueNetProvider>(Provider))
		{
			NetProvider->bEnded = true;
		}
		MoveOnFromLine();
		break;
	}
}