#include "StudioSession.h"
#include "AssistGatewayClient.h"
#include "CrowProjectDb.h"
#include "MockAssistBroker.h"
#include "provider/ProviderTypes.h"

#include <QDateTime>
#include <QUuid>
#include <QtGlobal>

#include <algorithm>
void StudioSession::attachCastLibrary(CastLibrary *library)
{
    m_castLibrary = library;
}

int StudioSession::activeCharacterIndex() const
{
    return m_activeCharacterIndex;
}

const CharacterCard *StudioSession::activeCharacter() const
{
    if (m_activeCharacterIndex < 0 || m_activeCharacterIndex >= m_document.cast.size())
        return nullptr;
    return &m_document.cast[m_activeCharacterIndex];
}

CharacterCard *StudioSession::activeCharacter()
{
    if (m_activeCharacterIndex < 0 || m_activeCharacterIndex >= m_document.cast.size())
        return nullptr;
    return &m_document.cast[m_activeCharacterIndex];
}

void StudioSession::selectCharacter(int index)
{
    if (index < -1 || index >= m_document.cast.size()) {
        m_activeCharacterIndex = -1;
    } else {
        m_activeCharacterIndex = index;
    }
    Q_EMIT documentChanged();
}

int StudioSession::addBlankCharacter(const QString &name, const QString &role)
{
    pushUndoSnapshot();
    CharacterCard c;
    c.id = QString("char-%1-%2").arg(QDateTime::currentMSecsSinceEpoch()).arg(m_document.cast.size() + 1);
    c.name = name;
    c.role = role;
    c.approvalState = CharacterApprovalState::Concept;
    c.currentVersion = 1;
    c.createdAt = QDateTime::currentDateTime();
    c.updatedAt = c.createdAt;
    c.source = QStringLiteral("User");
    m_document.cast.append(c);
    m_activeCharacterIndex = m_document.cast.size() - 1;
    Q_EMIT documentChanged();
    return m_activeCharacterIndex;
}

int StudioSession::addCharacterFromLibrary(const QString &libraryId)
{
    if (!m_castLibrary) {
        Q_EMIT characterApprovalRejected(CharacterApprovalState::Concept,
            QStringLiteral("Cast library not attached."));
        return -1;
    }
    const CastLibraryEntry *entry = m_castLibrary->byId(libraryId);
    if (!entry) {
        Q_EMIT characterApprovalRejected(CharacterApprovalState::Concept,
            QStringLiteral("Library entry not found: %1").arg(libraryId));
        return -1;
    }
    pushUndoSnapshot();
    CharacterCard c;
    c.id = QString("char-%1-%2").arg(QDateTime::currentMSecsSinceEpoch()).arg(m_document.cast.size() + 1);
    c.name = entry->name;
    c.role = entry->role;
    c.conceptText = entry->conceptText;
    c.structuredPromptText = entry->structuredPromptText;
    c.negativePromptText = entry->negativePromptText;
    c.approvalState = CharacterApprovalState::Concept;
    c.currentVersion = 1;
    c.referenceImageRefs = entry->defaultReferenceImageHints;
    c.styleAnchors = entry->defaultStyleAnchors;
    c.createdAt = QDateTime::currentDateTime();
    c.updatedAt = c.createdAt;
    c.source = QStringLiteral("Library");
    c.tags = entry->tags.join(", ");
    m_document.cast.append(c);
    m_activeCharacterIndex = m_document.cast.size() - 1;
    Q_EMIT documentChanged();
    return m_activeCharacterIndex;
}

bool StudioSession::removeCharacter(int index)
{
    if (index < 0 || index >= m_document.cast.size()) return false;
    pushUndoSnapshot();
    m_document.cast.removeAt(index);
    if (m_activeCharacterIndex == index) m_activeCharacterIndex = -1;
    else if (m_activeCharacterIndex > index) --m_activeCharacterIndex;
    Q_EMIT documentChanged();
    return true;
}

void StudioSession::setActiveCharacterName(const QString &name)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || cur->name == name) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].name = name;
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveCharacterRole(const QString &role)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || cur->role == role) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].role = role;
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveCharacterConceptText(const QString &text)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || cur->conceptText == text) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].conceptText = text;
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveCharacterStructuredPrompt(const QString &text)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || cur->structuredPromptText == text) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].structuredPromptText = text;
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveCharacterNegativePrompt(const QString &text)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || cur->negativePromptText == text) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].negativePromptText = text;
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveCharacterReferenceImageRefs(const QStringList &refs)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || cur->referenceImageRefs == refs) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].referenceImageRefs = refs;
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveCharacterStyleAnchors(const QStringList &anchors)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || cur->styleAnchors == anchors) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].styleAnchors = anchors;
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

void StudioSession::addActiveCharacterReferenceImageRef(const QString &ref)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || ref.isEmpty()) return;
    if (cur->referenceImageRefs.contains(ref)) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].referenceImageRefs.append(ref);
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

void StudioSession::removeActiveCharacterReferenceImageRef(const QString &ref)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || ref.isEmpty()) return;
    if (!cur->referenceImageRefs.contains(ref)) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].referenceImageRefs.removeAll(ref);
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

void StudioSession::addActiveCharacterStyleAnchor(const QString &anchor)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || anchor.isEmpty()) return;
    if (cur->styleAnchors.contains(anchor)) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].styleAnchors.append(anchor);
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

void StudioSession::removeActiveCharacterStyleAnchor(const QString &anchor)
{
    const CharacterCard *cur = activeCharacter();
    if (!cur || anchor.isEmpty()) return;
    if (!cur->styleAnchors.contains(anchor)) return;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.cast[idx].styleAnchors.removeAll(anchor);
        doc.cast[idx].updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
}

bool StudioSession::transitionActiveCharacterTo(CharacterApprovalState target, const QString &lockNotes, const QString &approvedBy)
{
    const CharacterCard *c0 = activeCharacter();
    if (!c0) {
        Q_EMIT characterApprovalRejected(target, QStringLiteral("No active character."));
        return false;
    }
    const CharacterApprovalState current = c0->approvalState;
    if (current == target) return true;

    auto reject = [this, target](const QString &reason) {
        Q_EMIT characterApprovalRejected(target, reason);
        return false;
    };

    if (current == CharacterApprovalState::Concept && target == CharacterApprovalState::Draft) {
    } else if (current == CharacterApprovalState::Draft && target == CharacterApprovalState::Approved) {
        if (c0->structuredPromptText.trimmed().isEmpty()) return reject(QStringLiteral("Approval requires non-empty structured prompt."));
    } else if (current == CharacterApprovalState::Approved && target == CharacterApprovalState::Locked) {
        if (lockNotes.trimmed().isEmpty()) return reject(QStringLiteral("Lock requires non-empty lock notes."));
    } else if (current == CharacterApprovalState::Approved && target == CharacterApprovalState::Draft) {
    } else if (current == CharacterApprovalState::Locked && target == CharacterApprovalState::Approved) {
    } else {
        return reject(QStringLiteral("Invalid transition: %1 -> %2").arg(characterApprovalStateName(current)).arg(characterApprovalStateName(target)));
    }

    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        CharacterCard &c = doc.cast[idx];
        if (current == CharacterApprovalState::Locked && target == CharacterApprovalState::Approved) {
            CharacterVersion snapshot;
            snapshot.id = QString("%1-v%2").arg(c.id).arg(c.currentVersion);
            snapshot.version = c.currentVersion;
            snapshot.conceptText = c.conceptText;
            snapshot.structuredPromptText = c.structuredPromptText;
            snapshot.negativePromptText = c.negativePromptText;
            snapshot.approvalState = c.approvalState;
            snapshot.providerArtifactId = c.history.isEmpty() ? QString() : c.history.last().providerArtifactId;
            snapshot.createdAt = c.updatedAt.isValid() ? c.updatedAt : QDateTime::currentDateTime();
            snapshot.notes = QStringLiteral("Auto-snapshot before re-approval");
            c.history.append(snapshot);
            c.currentVersion += 1;
            c.lockRecord = CharacterLockRecord{};
        }
        c.approvalState = target;
        if (target == CharacterApprovalState::Approved) {
            c.lockRecord.approvedBy = approvedBy.isEmpty() ? QStringLiteral("user") : approvedBy;
            c.lockRecord.approvedAt = QDateTime::currentDateTime();
        }
        if (target == CharacterApprovalState::Locked) {
            c.lockRecord.lockNotes = lockNotes;
            c.lockRecord.version = c.currentVersion;
            c.lockRecord.approvedAt = QDateTime::currentDateTime();
        }
        c.updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
    return true;
}

bool StudioSession::generatePoseBank()
{
    const CharacterCard *c0 = activeCharacter();
    if (!c0) {
        Q_EMIT characterApprovalRejected(CharacterApprovalState::Concept, QStringLiteral("No active character."));
        return false;
    }
    if (c0->approvalState != CharacterApprovalState::Approved && c0->approvalState != CharacterApprovalState::Locked) {
        Q_EMIT characterApprovalRejected(c0->approvalState, QStringLiteral("Pose bank generation requires Approved or Locked state."));
        return false;
    }
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        CharacterCard &c = doc.cast[idx];
        provider::ProviderArtifactRef ref;
        ref.id = QString("pose-bank-%1-%2").arg(c.id).arg(QDateTime::currentMSecsSinceEpoch());
        ref.providerFamily = QStringLiteral("stub-local-mock");
        ref.artifactKind = QStringLiteral("pose-bank");
        ref.schemaId = QStringLiteral("pose-bank-v1");
        ref.blobId = QString("blob-%1").arg(ref.id);
        ref.providerVersion = QStringLiteral("local-1");
        ref.createdAt = QDateTime::currentDateTime();
        CharacterVersion version;
        version.id = QString("%1-pose-%2").arg(c.id).arg(c.currentVersion);
        version.version = c.currentVersion;
        version.conceptText = c.conceptText;
        version.structuredPromptText = c.structuredPromptText;
        version.negativePromptText = c.negativePromptText;
        version.approvalState = c.approvalState;
        version.providerArtifactId = ref.id;
        version.createdAt = QDateTime::currentDateTime();
        version.notes = QStringLiteral("Stub pose bank (no cloud call)");
        c.history.append(version);
        if (!c.lockRecord.linkedProviderArtifactIds.contains(ref.id)) c.lockRecord.linkedProviderArtifactIds.append(ref.id);
        c.updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
    return true;
}

bool StudioSession::naturalizePoseForActive()
{
    const CharacterCard *c0 = activeCharacter();
    if (!c0 || (c0->approvalState != CharacterApprovalState::Approved && c0->approvalState != CharacterApprovalState::Locked)) {
        return false;
    }
    const PanelNode *panel0 = activePanel();
    if (!panel0 || panel0->strokes.isEmpty()) return false;
    const QString charId = c0->id;
    const int charIdx = m_activeCharacterIndex;
    const int pIdx = m_activePageIndex, pnIdx = m_activePanelIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        CharacterCard &c = doc.cast[charIdx];
        PanelNode &panel = doc.pages[pIdx].panels[pnIdx];
        const size_t charHash = static_cast<size_t>(qHash(charId));
        qreal styleFactor = 0.86 + (charHash % 30 + 1) / 100.0;
        if (qFuzzyCompare(styleFactor, 1.0)) styleFactor = 1.03;
        int pressureSpikesClamped = 0;
        for (StrokeNode &stroke : panel.strokes) {
            if (stroke.points.size() < 3) {
                stroke.baseWidth *= styleFactor;
                continue;
            }
            for (int i = 1; i < stroke.points.size() - 1; ++i) {
                const qreal prev = stroke.points[i - 1].pressure;
                const qreal cur = stroke.points[i].pressure;
                const qreal next = stroke.points[i + 1].pressure;
                const qreal median = qMax(qMin(prev, cur), qMin(qMax(prev, cur), next));
                if (qAbs(cur - median) > 0.4) {
                    stroke.points[i].pressure = median;
                    ++pressureSpikesClamped;
                }
            }
            stroke.baseWidth *= styleFactor;
        }
        CharacterVersion version;
        version.id = QString("%1-nat-%2").arg(c.id).arg(QDateTime::currentMSecsSinceEpoch());
        version.version = c.currentVersion;
        version.conceptText = c.conceptText;
        version.structuredPromptText = c.structuredPromptText;
        version.negativePromptText = c.negativePromptText;
        version.approvalState = c.approvalState;
        version.createdAt = QDateTime::currentDateTime();
        version.notes = QStringLiteral("Local naturalization pass on active panel (style factor %1, %2 pressure spike(s) clamped)")
            .arg(styleFactor, 0, 'f', 3).arg(pressureSpikesClamped);
        c.history.append(version);
        c.updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
    return true;
}

bool StudioSession::revertActiveCharacterToVersion(int version)
{
    const CharacterCard *c0 = activeCharacter();
    if (!c0) return false;
    CharacterVersion found;
    bool ok = false;
    for (const CharacterVersion &v : c0->history) {
        if (v.version == version) { found = v; ok = true; break; }
    }
    if (!ok) return false;
    const int idx = m_activeCharacterIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        CharacterCard &c = doc.cast[idx];
        c.conceptText = found.conceptText;
        c.structuredPromptText = found.structuredPromptText;
        c.negativePromptText = found.negativePromptText;
        c.approvalState = found.approvalState;
        c.currentVersion = found.version;
        c.updatedAt = QDateTime::currentDateTime();
    });
    Q_EMIT documentChanged();
    return true;
}

CastLibraryEntry StudioSession::saveCurrentCharacterAsCustom(const QString &name, const QStringList &tags)
{
    CastLibraryEntry empty;
    CharacterCard *c = activeCharacter();
    if (!c || !m_castLibrary) return empty;
    if (c->approvalState != CharacterApprovalState::Approved && c->approvalState != CharacterApprovalState::Locked) {
        Q_EMIT characterApprovalRejected(c->approvalState,
            QStringLiteral("Save as custom requires Approved or Locked state."));
        return empty;
    }
    CastLibraryEntry src;
    src.name = name.isEmpty() ? c->name : name;
    src.role = c->role;
    src.category = c->role;
    src.conceptText = c->conceptText;
    src.structuredPromptText = c->structuredPromptText;
    src.negativePromptText = c->negativePromptText;
    src.defaultReferenceImageHints = c->referenceImageRefs;
    src.defaultStyleAnchors = c->styleAnchors;
    src.tags = tags;
    return m_castLibrary->saveAsCustom(src, src.name, tags);
}

void StudioSession::addAssistJob(const AssistJob &job)
{
    m_document.assistJobs.append(job);
    Q_EMIT assistJobAdded(job.id);
    Q_EMIT documentChanged();
}

void StudioSession::removeAssistJob(const QString &jobId)
{
    for (int i = 0; i < m_document.assistJobs.size(); ++i) {
        if (m_document.assistJobs[i].id == jobId) {
            m_document.assistJobs.removeAt(i);
            Q_EMIT assistJobRemoved(jobId);
            Q_EMIT documentChanged();
            return;
        }
    }
}

AssistJob *StudioSession::assistJobById(const QString &jobId)
{
    for (int i = 0; i < m_document.assistJobs.size(); ++i) {
        if (m_document.assistJobs[i].id == jobId) {
            return &m_document.assistJobs[i];
        }
    }
    return nullptr;
}

QList<AssistJob> StudioSession::assistJobs() const
{
    return m_document.assistJobs;
}

void StudioSession::persistAssistJobDurably(const QString &jobId) const
{
    if (m_projectDbPath.trimmed().isEmpty()) {
        return;
    }
    for (const AssistJob &j : m_document.assistJobs) {
        if (j.id == jobId) {
            CrowProjectDb::upsertAssistJob(m_projectDbPath, j);
            break;
        }
    }
}

void StudioSession::setProjectDbPath(const QString &crowDbPath)
{
    m_projectDbPath = crowDbPath;
}

void StudioSession::transitionAssistJobTo(const QString &jobId, AssistJobState newState)
{
    AssistJob *job = assistJobById(jobId);
    if (!job) return;

    const AssistJobState oldState = job->state;

    /* Named-enum 18-state Assist transition table (§36):
     * - Every state is named explicitly (no magic ints).
     * - Rejected NEVER transitions to RefundPending/Refunded (inference already consumed).
     * - CancelRequested can settle either to Cancelled or Offered (cancel race after completion). */
    auto isValidTransition = [](AssistJobState from, AssistJobState to) -> bool {
        using S = AssistJobState;
        switch (from) {
        case S::Draft:
            return to == S::CreditReservePending || to == S::Cancelled;
        case S::CreditReservePending:
            return to == S::CreditReserved || to == S::FailedRetryable
                || to == S::FailedTerminal || to == S::Cancelled;
        case S::CreditReserved:
            return to == S::DispatchPending || to == S::Cancelled || to == S::RefundPending;
        case S::DispatchPending:
            return to == S::Dispatched || to == S::FailedRetryable
                || to == S::FailedTerminal || to == S::Cancelled || to == S::ReconcilePending;
        case S::Dispatched:
            return to == S::Running || to == S::ReconcilePending
                || to == S::CancelRequested || to == S::FailedRetryable || to == S::FailedTerminal;
        case S::Running:
            return to == S::ReconcilePending || to == S::Succeeded
                || to == S::CancelRequested || to == S::FailedRetryable || to == S::FailedTerminal;
        case S::ReconcilePending:
            return to == S::Succeeded || to == S::FailedRetryable
                || to == S::FailedTerminal || to == S::RefundPending || to == S::Cancelled;
        case S::Succeeded:
            return to == S::Offered;
        case S::Offered:
            return to == S::Accepted || to == S::Rejected;
        case S::Accepted:
            return to == S::Reverted;
        case S::Rejected:
            return false; // §36: terminal, NEVER refundable
        case S::Reverted:
            return false;
        case S::CancelRequested:
            return to == S::Cancelled || to == S::Succeeded || to == S::Offered;
        case S::Cancelled:
            return to == S::RefundPending;
        case S::FailedRetryable:
            return to == S::Draft || to == S::RefundPending || to == S::ReconcilePending;
        case S::FailedTerminal:
            return to == S::RefundPending;
        case S::RefundPending:
            return to == S::Refunded || to == S::FailedRetryable;
        case S::Refunded:
            return to == S::FailedRetryable;
        }
        return false;
    };

    if (!isValidTransition(oldState, newState)) {
        Q_EMIT assistJobTransitionRejected(jobId,
            QStringLiteral("Invalid assist state transition from %1 to %2")
                .arg(assistJobStateName(oldState), assistJobStateName(newState)));
        return;
    }

    job->state = newState;
    job->updatedAt = QDateTime::currentDateTimeUtc();
    persistAssistJobDurably(jobId);
    Q_EMIT assistJobStateChanged(jobId, oldState, newState);
    Q_EMIT documentChanged();
}

void StudioSession::requestCreditsForJob(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job || job->state != AssistJobState::Draft) return;
    if (job->idempotencyKey.trimmed().isEmpty()) {
        job->idempotencyKey = QStringLiteral("idem-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(16);
    }

    CreditReservation res;
    res.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    res.jobId = jobId;
    res.amountCents = job->creditCostCents;
    res.currency = job->currency;
    res.reservedAt = QDateTime::currentDateTimeUtc();
    job->reservation = res;

    /* Durably persist CreditReservePending + idempotencyKey BEFORE calling gateway! */
    transitionAssistJobTo(jobId, AssistJobState::CreditReservePending);

    if (m_gatewayClient) {
        m_gatewayClient->reserveCredits(jobId, job->creditCostCents, job->currency, job->idempotencyKey);
    } else {
        onGatewayCreditsReserved(jobId, true, QString());
    }
}

void StudioSession::dispatchAssistJob(const QString &jobId, const QJsonObject &payload)
{
    AssistJob *job = assistJobById(jobId);
    if (!job || job->state != AssistJobState::CreditReserved) return;
    if (job->idempotencyKey.trimmed().isEmpty()) {
        job->idempotencyKey = QStringLiteral("idem-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(16);
    }

    transitionAssistJobTo(jobId, AssistJobState::DispatchPending);

    if (m_gatewayClient) {
        m_gatewayClient->dispatchJob(jobId, job->taskType, job->summary, job->idempotencyKey, payload);
    } else {
        onGatewayJobDispatched(jobId, true, QString());
    }
}

void StudioSession::reconcileAssistJob(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job) return;
    if (job->state != AssistJobState::Running
        && job->state != AssistJobState::Dispatched
        && job->state != AssistJobState::DispatchPending
        && job->state != AssistJobState::FailedRetryable
        && job->state != AssistJobState::ReconcilePending) {
        return;
    }

    if (job->state != AssistJobState::ReconcilePending) {
        transitionAssistJobTo(jobId, AssistJobState::ReconcilePending);
    }

    if (m_gatewayClient) {
        m_gatewayClient->reconcileJob(jobId);
    } else {
        onGatewayJobReconciled(jobId, QStringLiteral("Succeeded"), QString());
    }
}

void StudioSession::cancelAssistJob(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job) return;

    if (job->state == AssistJobState::CreditReserved) {
        transitionAssistJobTo(jobId, AssistJobState::Cancelled);
        refundAssistJob(jobId);
    } else if (job->state == AssistJobState::Running || job->state == AssistJobState::Dispatched) {
        transitionAssistJobTo(jobId, AssistJobState::CancelRequested);
        if (m_gatewayClient) {
            m_gatewayClient->cancelJob(jobId);
        } else {
            onGatewayJobCancelled(jobId, true, QString());
        }
    } else if (job->state == AssistJobState::DispatchPending || job->state == AssistJobState::CreditReservePending) {
        transitionAssistJobTo(jobId, AssistJobState::Cancelled);
        if (job->reservation.confirmed && !job->reservation.refunded) {
            refundAssistJob(jobId);
        }
    }
}

void StudioSession::refundAssistJob(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job) return;

    /* §36 Hard Guard: Rejected / Accepted / Reverted jobs NEVER refund consumed inference! */
    if (job->state == AssistJobState::Rejected
        || job->state == AssistJobState::Accepted
        || job->state == AssistJobState::Reverted) {
        Q_EMIT assistJobTransitionRejected(jobId,
            QStringLiteral("§36 Policy: %1 job cannot be refunded (inference already delivered).")
                .arg(assistJobStateName(job->state)));
        return;
    }

    if (job->state == AssistJobState::Cancelled
        || job->state == AssistJobState::FailedTerminal
        || job->state == AssistJobState::FailedRetryable
        || job->state == AssistJobState::CreditReserved) {
        transitionAssistJobTo(jobId, AssistJobState::RefundPending);
    }
    if (job->state != AssistJobState::RefundPending) return;

    if (m_gatewayClient) {
        m_gatewayClient->refundCredits(jobId);
    } else {
        onGatewayCreditsRefunded(jobId, true, QString());
    }
}

void StudioSession::acceptAssistRevision(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job || job->state != AssistJobState::Offered) return;

    job->offeredRevision.accepted = true;
    job->revisionHistory.append(job->offeredRevision);
    transitionAssistJobTo(jobId, AssistJobState::Accepted);
}

void StudioSession::rejectAssistRevision(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job || job->state != AssistJobState::Offered) return;

    /* §36: Reject transitions to terminal Rejected and NEVER refunds credits. */
    transitionAssistJobTo(jobId, AssistJobState::Rejected);
}

void StudioSession::revertAssistJob(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job || job->state != AssistJobState::Accepted) return;

    transitionAssistJobTo(jobId, AssistJobState::Reverted);
}

void StudioSession::retryAssistJob(const QString &jobId)
{
    AssistJob *job = assistJobById(jobId);
    if (!job || job->state != AssistJobState::FailedRetryable) return;

    job->retryCount++;
    /* Preserve idempotencyKey across retries so duplicate compute never occurs! */
    transitionAssistJobTo(jobId, AssistJobState::Draft);
}

void StudioSession::cleanupTerminalJobs()
{
    QList<QString> terminalIds;
    for (const AssistJob &job : m_document.assistJobs) {
        if (job.state == AssistJobState::Accepted || job.state == AssistJobState::Rejected ||
            job.state == AssistJobState::Reverted || job.state == AssistJobState::Refunded ||
            job.state == AssistJobState::Cancelled) {
            terminalIds.append(job.id);
        }
    }
    for (const QString &id : terminalIds) {
        removeAssistJob(id);
    }
}

int StudioSession::totalCreditsSpent() const
{
    int total = 0;
    for (const AssistJob &job : m_document.assistJobs) {
        if (job.state == AssistJobState::Accepted) {
            total += job.creditCostCents;
        }
    }
    return total;
}

int StudioSession::totalNonRefundedInferenceCents() const
{
    int total = 0;
    for (const AssistJob &job : m_document.assistJobs) {
        if ((job.state == AssistJobState::Accepted
             || job.state == AssistJobState::Rejected
             || job.state == AssistJobState::Reverted
             || job.state == AssistJobState::Offered)
            && !job.reservation.refunded) {
            total += job.creditCostCents;
        }
    }
    return total;
}

void StudioSession::setGatewayClient(AssistGatewayClient *client)
{
    if (m_gatewayClient == client) {
        return;
    }
    if (m_gatewayClient) {
        disconnect(m_gatewayClient, nullptr, this, nullptr);
    }
    m_gatewayClient = client;
    if (m_gatewayClient) {
        connect(m_gatewayClient, &AssistGatewayClient::creditsReserved,
                this, &StudioSession::onGatewayCreditsReserved);
        connect(m_gatewayClient, &AssistGatewayClient::jobDispatched,
                this, &StudioSession::onGatewayJobDispatched);
        connect(m_gatewayClient, &AssistGatewayClient::jobResultReady,
                this, &StudioSession::onGatewayJobResultReady);
        connect(m_gatewayClient, &AssistGatewayClient::jobReconciled,
                this, &StudioSession::onGatewayJobReconciled);
        connect(m_gatewayClient, &AssistGatewayClient::jobCancelled,
                this, &StudioSession::onGatewayJobCancelled);
        connect(m_gatewayClient, &AssistGatewayClient::creditsRefunded,
                this, &StudioSession::onGatewayCreditsRefunded);
    }
}

int StudioSession::reconcilePendingJobsOnStartup()
{
    int triggered = 0;
    QStringList toReconcile;
    QStringList toRefund;
    for (const AssistJob &job : m_document.assistJobs) {
        if (job.state == AssistJobState::DispatchPending
            || job.state == AssistJobState::Dispatched
            || job.state == AssistJobState::Running
            || job.state == AssistJobState::ReconcilePending) {
            toReconcile.append(job.id);
        } else if (job.state == AssistJobState::RefundPending) {
            toRefund.append(job.id);
        } else if (job.state == AssistJobState::CancelRequested) {
            if (m_gatewayClient) {
                m_gatewayClient->cancelJob(job.id);
                ++triggered;
            }
        }
    }
    for (const QString &jid : toReconcile) {
        reconcileAssistJob(jid);
        ++triggered;
    }
    for (const QString &jid : toRefund) {
        refundAssistJob(jid);
        ++triggered;
    }
    return triggered;
}

void StudioSession::onGatewayCreditsReserved(const QString &jobId, bool success, const QString &error)
{
    AssistJob *j = assistJobById(jobId);
    if (!j || j->state != AssistJobState::CreditReservePending) return;
    if (success) {
        j->reservation.confirmed = true;
        transitionAssistJobTo(jobId, AssistJobState::CreditReserved);
    } else {
        j->lastError = error;
        transitionAssistJobTo(jobId, AssistJobState::FailedTerminal);
    }
    Q_EMIT assistJobCreditsReserved(jobId, success, error);
}

void StudioSession::onGatewayJobDispatched(const QString &jobId, bool success, const QString &error)
{
    AssistJob *j = assistJobById(jobId);
    if (!j || j->state != AssistJobState::DispatchPending) return;
    if (success) {
        transitionAssistJobTo(jobId, AssistJobState::Dispatched);
        transitionAssistJobTo(jobId, AssistJobState::Running);
    } else {
        j->lastError = error;
        const bool isTimeout = error.contains(QLatin1String("timeout"), Qt::CaseInsensitive);
        if (isTimeout) {
            transitionAssistJobTo(jobId, AssistJobState::ReconcilePending);
        } else {
            transitionAssistJobTo(jobId, AssistJobState::FailedRetryable);
        }
    }
    Q_EMIT assistJobDispatched(jobId, success, error);
}

void StudioSession::onGatewayJobResultReady(const QString &jobId, const QJsonObject &resultPayload)
{
    AssistJob *j = assistJobById(jobId);
    if (!j) return;
    j->offeredRevision.id = QStringLiteral("rev-") + jobId;
    j->offeredRevision.jobId = jobId;
    j->offeredRevision.summary = QString::fromUtf8(QJsonDocument(resultPayload).toJson(QJsonDocument::Compact));
    j->offeredRevision.createdAt = QDateTime::currentDateTimeUtc();
    /* Durably persist result payload BEFORE state transitions to Succeeded/Offered! */
    persistAssistJobDurably(jobId);
}

void StudioSession::onGatewayJobReconciled(const QString &jobId, const QString &state, const QString &error)
{
    AssistJob *j = assistJobById(jobId);
    if (!j) return;
    if (j->state == AssistJobState::Running || j->state == AssistJobState::Dispatched) {
        transitionAssistJobTo(jobId, AssistJobState::ReconcilePending);
    }
    if (j->state != AssistJobState::ReconcilePending && j->state != AssistJobState::CancelRequested) {
        return;
    }

    if (state == QLatin1String("Succeeded")) {
        transitionAssistJobTo(jobId, AssistJobState::Succeeded);
        transitionAssistJobTo(jobId, AssistJobState::Offered);
        Q_EMIT assistJobRevisionOffered(jobId);
    } else if (state == QLatin1String("FailedRetryable")) {
        j->lastError = error;
        transitionAssistJobTo(jobId, AssistJobState::FailedRetryable);
    } else if (state == QLatin1String("Failed")) {
        j->lastError = error;
        if (j->state == AssistJobState::CancelRequested) {
            transitionAssistJobTo(jobId, AssistJobState::Cancelled);
        }
        transitionAssistJobTo(jobId, AssistJobState::RefundPending);
        if (j->state == AssistJobState::RefundPending) {
            if (m_gatewayClient) {
                m_gatewayClient->refundCredits(jobId);
            } else {
                onGatewayCreditsRefunded(jobId, true, QString());
            }
        }
    } else if (!error.isEmpty()) {
        j->lastError = error;
    }
    Q_EMIT assistJobReconciled(jobId, state);
}

void StudioSession::onGatewayJobCancelled(const QString &jobId, bool success, const QString &error)
{
    AssistJob *j = assistJobById(jobId);
    if (!j || j->state != AssistJobState::CancelRequested) return;
    if (success) {
        transitionAssistJobTo(jobId, AssistJobState::Cancelled);
        if (j->reservation.confirmed && !j->reservation.refunded) {
            refundAssistJob(jobId);
        }
    } else {
        /* Cancel race: provider already finished -> transition to Offered so user receives paid output! */
        j->lastError = error;
        transitionAssistJobTo(jobId, AssistJobState::Offered);
        Q_EMIT assistJobRevisionOffered(jobId);
    }
    Q_EMIT assistJobCancelled(jobId, success);
}

void StudioSession::onGatewayCreditsRefunded(const QString &jobId, bool success, const QString &error)
{
    AssistJob *j = assistJobById(jobId);
    if (!j || j->state != AssistJobState::RefundPending) return;
    if (success) {
        j->reservation.refunded = true;
        transitionAssistJobTo(jobId, AssistJobState::Refunded);
    } else {
        j->lastError = error;
    }
    Q_EMIT assistJobRefunded(jobId, success);
}
