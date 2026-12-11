# Spec Delta

## Purpose

Lets the user dictate text into whatever application has focus, phrase by phrase, while seeing the live words in the capsule.

## ADDED Requirements

### Requirement: Dictation toggle
Dex SHALL start dictation on a `DICTATE` IPC command and stop it on the next `DICTATE` command.

#### Scenario: Toggle on and off
- **WHEN** `DICTATE` is sent twice
- **THEN** dictation starts after the first and stops after the second, and the capsule is hidden after stopping

### Requirement: Only stable text is typed
While dictating, Dex SHALL type a phrase into the focused application only after the recognizer has finalised it, and SHALL never retype or delete text it already typed.

#### Scenario: Pause ends a phrase
- **WHEN** the user says a phrase and pauses for about one second
- **THEN** that phrase, followed by a space, is typed into the focused application

#### Scenario: Stop flushes the last phrase
- **WHEN** dictation is stopped mid-phrase
- **THEN** the unfinished phrase is finalised and typed

### Requirement: Dictation never runs commands
Transcripts produced while dictating SHALL NOT be routed to the command engine.

#### Scenario: Command words are typed
- **WHEN** the user dictates "launch kitty"
- **THEN** the text is typed and no application is launched

### Requirement: Safe typing
Dictated text SHALL be passed to the typing tool as an argument, never through a shell, and a missing typing tool SHALL surface an error.

#### Scenario: No typing tool
- **WHEN** neither `wtype` nor `ydotool` is available
- **THEN** the capsule shows an error naming `wtype`
