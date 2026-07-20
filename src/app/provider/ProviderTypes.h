#pragma once

/*
 * Provider types — moved out of the public DocumentModel so that adding a new
 * provider (or changing the wire shape of an existing one) does not require
 * changes to the document model, ProjectStore, or revision lifecycle code.
 *
 * These types hold provider-shaped data (artifact references, revision
 * results). The desktop studio treats them as opaque values: it serialises
 * them to JSON, tracks them across the assist state machine, and persists
 * them, but never interprets the provider-specific fields. Interpretation
 * lives in the provider adapter layer and the backend broker.
 *
 * Adding a new provider is a change to this header plus the adapter
 * implementation. It is not a change to DocumentModel.h, ProjectStore.cpp,
 * or any code that handles the assist job state machine.
 *
 * See:
 *   - MASTER_PLAN.md, "Provider artifact isolation"
 *   - PROVIDER_NOTES.md, "Provider Swap Requirements"
 */

#include <QDateTime>
#include <QString>

namespace provider
{

/*
 * Opaque reference to a provider-generated artifact (pose bank, character
 * candidate, missing asset, panel polish, etc.).
 *
 * The studio stores these only as references; the actual artifact bytes
 * live in the provider's blob store, addressed by `blobId`. The studio
 * never reads or writes the blob directly.
 *
 * Field semantics:
 *   - id              Studio-local unique id (e.g. "pose-bank-<characterId>-<ms>").
 *   - providerFamily  Provider implementation name (e.g. "stub-local-mock",
 *                     "fal-flux-pro-v1"). Opaque to the studio.
 *   - artifactKind    Provider-defined kind discriminator (e.g. "pose-bank",
 *                     "character-candidate"). Opaque to the studio.
 *   - schemaId        Provider-defined schema id (e.g. "pose-bank-v1").
 *                     Opaque to the studio.
 *   - blobId          Provider-side blob identifier for the artifact payload.
 *   - providerVersion Provider version that produced the artifact, for
 *                     migration / audit.
 *   - createdAt       Local-time timestamp at which the reference was minted.
 */
struct ProviderArtifactRef
{
    QString id;
    QString providerFamily;
    QString artifactKind;
    QString schemaId;
    QString blobId;
    QString providerVersion;
    QDateTime createdAt;
};

/*
 * A revision offered by a provider as the result of an assist job.
 *
 * `providerFamily`, `artifactKind`, and `blobId` are opaque to the studio
 * and are not interpreted anywhere in the document model, project store,
 * or revision-lifecycle code. The studio uses the rest of the struct
 * (id, jobId, summary, createdAt, accepted) to drive the assist job
 * state machine and to surface user-facing messages in the Assist dock.
 */
struct AssistRevision
{
    QString id;
    QString jobId;
    QString providerFamily;
    QString artifactKind;
    QString blobId;
    QString summary;
    QDateTime createdAt;
    bool accepted = false;
};

} // namespace provider
