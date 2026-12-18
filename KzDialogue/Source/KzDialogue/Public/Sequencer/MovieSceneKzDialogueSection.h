// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "MovieSceneSection.h"
#include "Misc/Guid.h"
#include "MovieSceneKzDialogueSection.generated.h"

/**
 * A Sequencer section that, while the playhead is inside it, plays a line or an alias of
 * the dialogue asset referenced by the parent track. It is identified by its stable
 * LineId (FGuid) so that asset edits don't silently break references. An alias picks
 * one of its lines each time the section plays: its first one in an editor preview.
 *
 * Evaluation strategy: on entering the section, push the line manually through the
 * dialogue subsystem on the track's configured channel. The line's own duration logic
 * is suppressed: the section's duration governs how long the subtitle stays.
 */
UCLASS(MinimalAPI)
class UMovieSceneKzDialogueSection : public UMovieSceneSection
{
  GENERATED_BODY()

public:
  UMovieSceneKzDialogueSection(const FObjectInitializer& ObjectInitializer);

  /** Stable id of the line or alias in the parent track's asset. */
  UPROPERTY(EditAnywhere, Category = "Dialogue")
  FGuid LineId;

  //~ UMovieSceneSection
  virtual EMovieSceneChannelProxyType CacheChannelProxy() override;
};