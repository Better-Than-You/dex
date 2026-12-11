# Spec Delta

## Purpose

Turns microphone speech into text while the user is still speaking, so Dex can show live words and act on the final transcript.

## ADDED Requirements

### Requirement: Live partial transcripts
The live provider SHALL emit partial transcripts during speech, at least once per decoded chunk whose text changed.

#### Scenario: Partial text during push-to-talk
- **WHEN** the user holds push-to-talk and speaks for more than one second
- **THEN** at least one non-empty partial transcript is emitted before the key is released

### Requirement: Final transcript per utterance
The provider SHALL emit exactly one final transcript per utterance, and commands SHALL run only on final transcripts.

#### Scenario: Release produces one final
- **WHEN** the user releases push-to-talk after speaking
- **THEN** one final transcript is emitted and passed to the command engine

#### Scenario: Silence produces no final
- **WHEN** push-to-talk is released with no speech
- **THEN** an empty-utterance signal is emitted instead of a final

### Requirement: Stub provider stays available
The text-injection stub SHALL remain selectable and SHALL behave as before.

#### Scenario: Stub flag
- **WHEN** Dex starts with `--stub`
- **THEN** no model is loaded and `PARTIAL:`/`FINAL:` IPC lines drive the UI

### Requirement: Missing model falls back
A missing or incomplete streaming model bundle SHALL fall back to the stub with a visible error rather than crash.

#### Scenario: Bundle absent
- **WHEN** the model directory has no streaming bundle
- **THEN** Dex starts on the stub and reports the missing files
