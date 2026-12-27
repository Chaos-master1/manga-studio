# MangaStudio Provider Notes

## Purpose

This document records the **current** managed AI providers and the rules for replacing them without changing the main studio architecture.

## Current Recommended Providers

Text / reasoning:

- Claude API

Image generation:

- fal.ai

These are **current implementation choices**, not permanent product law.

## Provider Boundary

All providers sit behind:

- backend broker services
- `AssistGatewayClient` on desktop

The studio must not depend on provider-specific wire shapes or artifact semantics in its permanent public types.

## Current Roles

Claude-style provider:

- structured prompt building
- story parsing
- panel breakdown
- composition suggestions

fal-style provider:

- character candidate generation
- pose / expression / hand bank generation
- missing asset generation
- pose naturalization
- bounded panel polish

## Swap Criteria

A provider may be replaced if:

- output quality fails release gates
- cost model becomes unacceptable
- reliability drops below operational targets
- identity consistency gates fail
- privacy or policy constraints become unacceptable

## Provider Swap Requirements

Swapping providers must not require changes to:

- `DocumentModel`
- `CharacterDefinition`
- `ProjectStore`
- page-object placement logic
- revision lifecycle

Only these layers should change:

- provider adapter implementation
- broker routing logic
- provider artifact interpretation

## Current Provider Risks

- schema drift
- pricing changes
- availability / latency spikes
- model-version migrations that reduce identity quality

These are expected and should be handled through adapter isolation and state-machine reconciliation, not by baking provider semantics into permanent project types.
