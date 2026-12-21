// SPDX-License-Identifier: GPL-3.0-only
// Part of LEM. See the accompanying LICENSE for license terms and warranty disclaimer.

// Local durability and synchronization for the Lem controller.
// Reading order: journals -> scheduling -> report/photograph uploads -> catalogue
// refresh -> photograph downloads/cleanup -> ownership/conflict recovery.
// Worker tasks receive value snapshots; shared controller state stays on its thread.
// See docs/architecture.md for ordering and failure cases.

#include "Lem.h"
#include "EvidenceMedia.h"
#include "Checklist.h"
#include "SafeStorage.h"
#include "NetworkSecurity.h"
#include "StationPower.h"
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QDir>
#include <QJsonDocument>
#include <QDateTime>
#include <QCryptographicHash>
#include <QNetworkInformation>
#include <algorithm>
#include <utility>
#include <QtConcurrent/QtConcurrentRun>
#include <QThread>
#include <QUuid>
namespace {
QByteArray compact(QJsonObject o) {
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

constexpr int orderStartRecheckMs = 30000;
constexpr int maxPriorPutDigests = 8;
const QString allUploadsConfirmed = QStringLiteral("Todos os envios confirmados pelo servidor");

bool networkDisconnected() {
    const auto *network = QNetworkInformation::instance();
    return network && network->reachability() == QNetworkInformation::Reachability::Disconnected;
}

// Hash the bytes read by the multipart request. This avoids an extra blocking
// pass over each large attachment. Qt can rewind the request for a retry.
class EvidenceUpload final : public QFile {
public:
    using QFile::QFile;

    bool matches(const QString &digest, qint64 size) const {
        return bytesRead == size && size > 0 && hash.result().toHex() == digest.toLatin1();
    }

    bool seek(qint64 offset) override {
        if (!QFile::seek(offset))
            return false;
        if (offset == 0) {
            hash.reset();
            bytesRead = 0;
        }
        return true;
    }

protected:
    qint64 readData(char *data, qint64 maxSize) override {
        const auto count = QFile::readData(data, maxSize);
        if (count > 0) {
            hash.addData(QByteArrayView(data, count));
            bytesRead += count;
        }
        return count;
    }

private:
    QCryptographicHash hash{QCryptographicHash::Sha256};
    qint64 bytesRead = 0;
};

bool orderHasNotStarted(const QString &message) {
    // The earlier server returned this planning refusal as a plain string.
    return message == QStringLiteral("A ordem desta intervenção ainda não começou.");
}

bool workGrantDenied(const QString &message) {
    return message == QStringLiteral("Contrato ou tarefa não atribuídos para esta operação.") ||
           message == QStringLiteral("Indique a tarefa de origem para enviar este rascunho.");
}

const QString detachedMembershipMessage = QStringLiteral("Este PCVE foi retirado do contrato. O rascunho local foi conservado.");

void deferUntilOrderStarts(QJsonObject &report, qint64 retryAfter) {
    report.remove("_conflict");
    report.remove("_conflict_reason");
    report.remove("_conflict_kind");
    report["_order_start_retry_at"] = double(retryAfter);
}

bool retryableCorrectionIdentity(const QJsonObject &report) {
    if (!report["_conflict"].toBool() || report.contains("_replacement_id") || report["status"] != "closed" ||
        report["correction"].toObject()["state"] != "editing")
        return false;
    // Older servers returned this specific identity conflict as plain text.
    // Only the existing Sync command may send it back for server revalidation.
    return report["_conflict_kind"] == "station_identity_conflict" ||
           report["_conflict_reason"].toString().startsWith("Os dados do carregador foram corrigidos noutro report;");
}

bool historicalForm(const QJsonObject &report) {
    const int version = report["template"].toObject()["version"].toInt();
    return version >= 6 && version <= 10;
}

// Declare pending files at the first v11 write, before the retired rows
// become immutable. An empty object also identifies a migrated offline draft
// that has never been sent. Fresh reports omit the field altogether.
QJsonValue v10DraftMedia(const QJsonObject &report) {
    const auto schema = report.value("template").toObject();
    if (schema.value("version") != 11) return QJsonValue::Undefined;
    const auto history = QuestionIdentity::historicalKeys(schema);
    if (!history.contains("EST.06") && !history.contains("CARG.05")) return QJsonValue::Undefined;
    QJsonObject pending;
    for (const auto entry : report.value("photos").toArray()) {
        const auto photo = entry.toObject();
        const auto key = photo.value("checkpoint").toString();
        if (history.contains(key) && Checklist::retiredInV11(key) && !photo.value("uploaded").toBool())
            pending[photo.value("id").toString()] = key;
    }
    return pending;
}

qint64 cachedPhotoSize(const QJsonObject &photo);

enum class HistoricalMedia { Ready, NeedsDeclaration, RemovalConflict, WrongCheckpoint };

const QString historicalRemovalMessage = QStringLiteral(
    "A fotografia que pediu para remover pertence agora ao histórico e continua no servidor. "
    "Para guardar o trabalho sem essa fotografia, crie um novo rascunho desta cópia.");
const QString historicalManifestMessage = QStringLiteral(
    "O servidor não confirmou as fotografias dos registos anteriores. O envio ficou pendente neste dispositivo.");

// GET projects v10 before it is saved. Equal answers cannot acknowledge a
// photo-only edit. Verify each ID and checkpoint on both GET and PUT replies.
HistoricalMedia prepareHistoricalMedia(QJsonObject &report, const QJsonObject &remoteTemplate,
                                       const QJsonArray &remotePhotos) {
    const auto media = v10DraftMedia(report);
    if (media.isUndefined()) return HistoricalMedia::Ready;
    auto pending = media.toObject();
    auto deleted = report.value("deleted_photos").toArray();
    auto resolved = report.value("_ack_deleted").toArray();
    const auto explicitRemovals = report.value("_explicit_photo_removals").toArray();
    const auto photos = report.value("photos").toArray();
    for (const auto &entry : remotePhotos) {
        const auto photo = entry.toObject();
        const auto id = photo.value("id").toString();
        const auto key = photo.value("checkpoint").toString();
        if (pending.contains(id)) {
            if (pending.value(id) != key) return HistoricalMedia::WrongCheckpoint;
            pending.remove(id);
        }
        if (deleted.isEmpty() || !Checklist::retiredInV11(key)) continue;
        const auto removal = std::find(deleted.begin(), deleted.end(), QJsonValue(id));
        if (removal == deleted.end()) continue;

        // Only a known predecessor of a retained edit may stay alongside its
        // replacement. An explicit removal (or an ambiguous older journal)
        // needs a user decision, even if a different edit shares the checkpoint.
        const bool predecessor = std::any_of(photos.begin(), photos.end(), [&](const auto &value) {
            const auto edit = value.toObject();
            return edit.value("checkpoint") == key && edit.value("_replaces_photo_ids").toArray().contains(id);
        });
        if (explicitRemovals.contains(id) || !predecessor)
            return HistoricalMedia::RemovalConflict;
        deleted.erase(removal);
        resolved.append(id);
    }
    const auto registered = remoteTemplate.value("pending_v10_media").toObject();
    for (auto it = pending.constBegin(); it != pending.constEnd(); ++it)
        if (registered.value(it.key()) != it.value()) return HistoricalMedia::NeedsDeclaration;

    // A GET may confirm an earlier v10 write before the new declaration is
    // accepted. Keep the original out of the backup until both versions fit.
    if (!resolved.isEmpty()) {
        report["deleted_photos"] = deleted;
        report["_ack_deleted"] = resolved;
    }
    return HistoricalMedia::Ready;
}

bool pendingHistoricalCorrection(const QJsonObject &report) {
    return report["status"] == "closed" && historicalForm(report) &&
           report["correction"].toObject()["state"] == "editing";
}

QString payloadDigest(const QJsonObject &payload) {
    return QString::fromLatin1(QCryptographicHash::hash(compact(payload), QCryptographicHash::Sha256).toHex());
}

bool hasEvidenceReceipt(const QJsonObject &report) {
    return report["_inflight_delete_id"].isString() || report["_inflight_photo_replacement"].isObject();
}

bool canConfirmDeletion(const QJsonObject &local, const QJsonObject &remote) {
    // A DELETE for an absent photo cannot account for a revision advance.
    // Older journals do not record presence, so still check the server result.
    if (!local.value("_inflight_delete_present").toBool(true))
        return false;
    const auto replaced = remote.value("last_revision_replaced_photo");
    if (replaced.isBool())
        return !replaced.toBool();

    // Older servers only expose the attachment list. An unfamiliar UUID
    // could be a replacement of the very photo we intended to delete.
    QSet<QString> known;
    for (const auto &photo : local.value("photos").toArray())
        known.insert(photo.toObject()["id"].toString());
    for (const auto &id : local.value("deleted_photos").toArray())
        known.insert(id.toString());
    for (const auto &photo : remote.value("photos").toArray())
        if (!known.contains(photo.toObject()["id"].toString()))
            return false;
    return true;
}

// An offline v6 edit and the server's earlier copy migrate independently.
// Only a note copied in full to the editable answer can safely give way to
// the read-only server history. Never infer a new status from a retired one.
bool reconcileRetiredNotes(QJsonObject &report, const QJsonObject &originals) {
    auto payload = report.value("payload").toObject();
    if (payload.contains("retired_answers") && !payload.value("retired_answers").isObject())
        return false;
    const auto retired = payload.value("retired_answers").toObject();
    const auto answers = payload.value("answers").toObject();
    for (auto it = retired.begin(); it != retired.end(); ++it) {
        const auto key = it.key();
        const auto original = originals.value(key);
        if (it.value() == original) continue;
        if ((key != "EST.10" && key != "MAN.21") || !original.isObject() || !it.value().isObject())
            return false;
        auto local = it.value().toObject();
        auto saved = original.toObject();
        const auto note = local.take("notes").toString();
        saved.remove("notes");
        if (local != saved || note.trimmed().isEmpty()) return false;
        const auto current = MaintenanceMigration::tripTimeCheckpoint(MaintenanceMigration::checkpoint(key));
        const auto merged = answers.value(current).toObject().value("notes").toString();
        if (!("\n" + merged + "\n").contains("\n" + note + "\n")) return false;
    }
    payload["retired_answers"] = originals;
    report["payload"] = payload;
    return true;
}

bool retryableReceiptConflict(const QJsonObject &report) {
    return report["_conflict"].toBool() && !report.contains("_replacement_id") &&
           report["_conflict_reason"] == QStringLiteral("Report alterado noutro dispositivo. Rascunho local conservado.") &&
           (hasEvidenceReceipt(report) || (historicalForm(report) && report["_inflight_payload"].isObject()));
}

QJsonObject editableProjection(QJsonObject report) {
    report["status"] = "draft";
    auto form = report["template"].toObject();
    form.remove("frozen_upload");
    report["template"] = form;
    return Checklist::withoutNullOptionalAnswers(Checklist::correctedDraft(report));
}

void clearSourceVisit(QJsonObject &copy) {
    copy.remove("work_item_id");
    copy.remove("work_item_recovery");
    copy.remove("work_item_expired");
}
} // namespace

void Lem::restoreOfflineReport(QJsonObject &report) {
    // Older independent copies kept the source visit but cleared the local binding
    // and server update timestamp. A downloaded report can legitimately have the
    // same copy provenance; its timestamp and any locally bound visit must survive.
    const auto sourceId = report.value("payload").toObject().value("source_report_id").toString();
    if (!sourceId.isEmpty() && sourceId != report.value("id").toString() &&
        report.value("_order_item").toString().isEmpty() && report.value("updated").toString().isEmpty() &&
        !report.contains("_deleted_source_id") && report.value("correction").toObject().isEmpty()) {
        // A clean closed copy may have completed a different visit on the server.
        // Hide the inherited ID offline until a receipt or download confirms it.
        const auto visit = report.value("work_item_id");
        if (visit.isString() && !visit.toString().isEmpty() && report.value("status") == "closed" &&
            report.value("revision").toInt() > 0 && !report.value("dirty").toBool())
            report["_visit_confirmation_pending"] = true;
        if (!visit.isNull())
            report.remove("work_item_id");
        report.remove("work_item_recovery");
        report.remove("work_item_expired");
    }

    if (!report.value("dirty").toBool() || !report.value("_conflict").toBool() || report.contains("_conflict_kind"))
        return;
    const auto message = report.value("_conflict_reason").toString();
    if (orderHasNotStarted(message))
        deferUntilOrderStarts(report, QDateTime::currentMSecsSinceEpoch());
    else if (message == detachedMembershipMessage)
        report["_conflict_kind"] = "pcve_membership_detached";
    else if (workGrantDenied(message) && (independentIntervention(report) || !report["_order_item"].toString().isEmpty()))
        report["_conflict_kind"] = "order_scope";
    else
        return;
    report["_edit_seq"] = report["_edit_seq"].toDouble() + 1;
}

namespace {
bool writeJournal(const QString &path, const QByteArray &bytes) {
#ifdef LEM_TESTING
    const int delay = qEnvironmentVariableIntValue("LEM_TEST_WRITE_DELAY_MS");
    if (delay > 0)
        QThread::msleep(qMin(delay, 2000));
#endif
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
}
} // namespace

// Hash report IDs into deterministic filenames inside this user/server journal directory.
QString Lem::editPath(QString reportId) const {
    const auto name = QString::fromLatin1(
        QCryptographicHash::hash(reportId.toUtf8(), QCryptographicHash::Sha256).toHex());
    return cacheDir() + "/edits/" + name + ".json";
}

// Coalesce rapid input for 20 ms and retain the newest snapshot for each report ID.
void Lem::queueEdits(QJsonObject report) {
    if (!storageWritable()) return;
    m_pendingEdits[report["id"].toString()] = report;
    emit localSaveStateChanged();
    if (m_activeEditId.isEmpty() && !m_editTimer.isActive())
        m_editTimer.start(20);
}

// Start at most one immutable journal snapshot on the worker pool.
void Lem::writeNextEdits() {
    if (m_localReadError || m_flushingEdits || !m_activeEditId.isEmpty() || m_pendingEdits.isEmpty())
        return;
    m_activeEditId = m_pendingEdits.keys().first();
    m_activeEdit = m_pendingEdits[m_activeEditId].toObject();
    const auto path = editPath(m_activeEditId);
    const auto bytes = compact(m_activeEdit);
    m_editWatcher.setFuture(
        QtConcurrent::run(&m_editPool, [path, bytes] { return writeJournal(path, bytes); }));
}

// A successful old snapshot may clear the queue only if no newer edit replaced it.
// Failures keep pending data in memory and retry; they must not appear saved in the UI.
void Lem::completeEditWrite() {
    if (m_activeEditId.isEmpty() || !m_editWatcher.isFinished())
        return;
    const bool ok = m_editWatcher.result();
    if (ok) {
        if (m_pendingEdits[m_activeEditId].toObject() == m_activeEdit)
            m_pendingEdits.remove(m_activeEditId);
        m_localSaveError = false;
    } else
        m_localSaveError = true;
    m_activeEditId.clear();
    m_activeEdit = {};
    if (!m_flushingEdits) {
        emit localSaveStateChanged();
        if (!ok)
            status(
                "Falha ao guardar no dispositivo. Mantenha a app aberta; nova tentativa automática.");
        if (!m_pendingEdits.isEmpty())
            m_editTimer.start(ok ? 20 : 2000);
    }
}

// An incomplete read is a recovery condition, not an empty account. Do not write
// checkpoints/journals or erase evidence until a repaired reload succeeds.
bool Lem::storageWritable() {
    if (!m_localReadError) return true;
    m_localSaveError = true;
    status("Falha ao ler os dados locais. Os ficheiros foram conservados; gravação, envio e limpeza suspensos até recuperar os dados e reabrir a conta.");
    emit localSaveStateChanged();
    return false;
}

// Durability boundary for identity changes, full checkpoints and application backgrounding.
// This deliberately waits for the active write, then synchronously saves the latest snapshots.
bool Lem::flushEdits() {
    if (!storageWritable()) return false;
    m_editTimer.stop();
    m_flushingEdits = true;
    if (!m_activeEditId.isEmpty()) {
        m_editWatcher.waitForFinished();
        completeEditWrite();
    }
    bool ok = true;
    for (const auto &id : m_pendingEdits.keys()) {
        if (!writeJournal(editPath(id), compact(m_pendingEdits[id].toObject()))) {
            ok = false;
            break;
        }
        m_pendingEdits.remove(id);
    }
    m_flushingEdits = false;
    m_localSaveError = !ok;
    emit localSaveStateChanged();
    if (!ok) {
        m_editTimer.start(2000);
        status(
            "Não foi possível guardar as respostas no dispositivo. Mantenha a app aberta e tente novamente.");
    }
    return ok;
}

// Immediate per-report durability used by attachment/removal and synchronization transitions.
bool Lem::saveEdits(QJsonObject report) {
    if (!flushEdits())
        return false;
    if (!writeJournal(editPath(report["id"].toString()), compact(report))) {
        status(
            "Não foi possível guardar a resposta no dispositivo. Tente novamente antes de sair.");
        return false;
    }
    return true;
}

// Schedule only when a token and dirty work exist; respect any transient-error backoff.
void Lem::scheduleSync(int delay) {
    if (m_token.isEmpty() || m_server.startsWith("demo:") || (pendingCount() == 0 && !m_manualSyncRequested))
        return;
    // A queued manual request should run once the active operation ends,
    // just like a direct tap. Only automatic retries inherit the backoff.
    const auto remaining = m_manualSyncRequested ? 0 : m_retryNotBefore - QDateTime::currentMSecsSinceEpoch();
    m_autoSync.start(int(qMax(qint64(delay), remaining)));
}

// The persisted photo hold also protects edits to the same report. Keep its
// existing key so an upgrade can resume a draft with pending attachments.
bool Lem::releasePhotoSync(QString reportId) {
    // QJsonObject::operator[] on a non-const object inserts a null entry for a
    // missing key. Read with value() wherever the report may not exist.
    if (reportId.isEmpty() || !m_reports.contains(reportId))
        return true;
    auto report = m_reports.value(reportId).toObject();
    if (report["owner_id"] != m_user["id"] || !report["_defer_photo_sync"].toBool())
        return true;
    report.remove("_defer_photo_sync");
    report["_edit_seq"] = report["_edit_seq"].toDouble() + 1;
    if (!saveEdits(report))
        return false;
    m_reports[reportId] = report;
    if (m_current.value("id").toString() == reportId)
        m_current = report;
    return true;
}

// Leaving a report makes its saved answers and evidence eligible together.
void Lem::reportSyncBoundary() {
    const auto id = m_current.value("id").toString();
    const auto report = m_reports.value(id).toObject();
    if (!releasePhotoSync(id))
        return;
    // A copy may still be downloading when the user returns to the catalogue.
    // Its journal must inherit this release unless another edit takes a new hold.
    if (!id.isEmpty() && id == m_qveCopyTarget) {
        m_releaseCopyOnExit = true;
        emit changed();
    }
    if (report["_defer_photo_sync"].toBool())
        scheduleReleasedReport(report);
    else
        scheduleSync(1500);
}

void Lem::scheduleReleasedReport(const QJsonObject &report) {
    scheduleSync(1500);
    // The technician can lock the screen before the short upload timer fires.
    // Protect only a newly released draft, never an idle network backoff.
    if (report["dirty"].toBool() &&
        report["owner_id"] == m_user.value("id") && !report["_conflict"].toBool() &&
        !report.contains("_contract_unavailable") && correctionAllowed(report) &&
        !m_syncing && m_autoSync.isActive() && m_retryNotBefore <= QDateTime::currentMSecsSinceEpoch()) {
        m_resumingUploads = true;
        emit changed();
    }
}
void Lem::sync() {
    retryStoredSession();
    startSync(true);
}

// A contract in retention is unavailable, not an ownership conflict or an acknowledged upload.
// Persist suspension for all its local reports; only a fresh active-contract list lifts it.
void Lem::suspendContractSync(QString contractId, QString reason) {
    for (const auto &id : m_reports.keys()) {
        auto report = withContractPresentation(m_reports.value(id).toObject());
        if (contractId.isEmpty() || report["contract_id"].toString() != contractId) continue;
        report["_contract_unavailable"] = reason;
        m_reports[id] = report;
        m_syncConflicts.insert(id, std::nullopt);
        if (m_current["id"].toString() == id) m_current = report;
    }
    persist();
    emit changed();
}

void Lem::reconcileContractSync(bool fromManualSync) {
    QSet<QString> available;
    QSet<QString> individualInterventions;
    for (const auto &entry : m_contracts) {
        const auto contract = entry.toObject();
        const auto id = contract["id"].toString();
        available.insert(id);
        if (contract.contains("intervention") && !contract["order_only"].toBool())
            individualInterventions.insert(id);
    }
    bool resumed = false;
    for (const auto &id : m_reports.keys()) {
        auto report = m_reports.value(id).toObject();
        const auto contractId = report["contract_id"].toString();
        // Direct grants may be restored without any change to the crew's orders.
        if (report.value("_conflict_kind") == "order_scope" && independentIntervention(report) &&
            individualInterventions.contains(contractId))
            resumed |= m_syncConflicts.remove(id);
        if (!report.contains("_contract_unavailable") || !available.contains(contractId)) continue;
        report.remove("_contract_unavailable");
        m_reports[id] = report;
        // A manual Sync may first need to rediscover a restored contract. Give
        // this correction one identity recheck on the next upload pass.
        const bool recheckIdentity = fromManualSync && report["dirty"].toBool() &&
            report["owner_id"] == m_user["id"] && retryableCorrectionIdentity(report);
        if (recheckIdentity) m_manualRestoredCorrections.insert(id);
        if (recheckIdentity || !report["_conflict"].toBool()) m_syncConflicts.remove(id);
        if (m_current["id"].toString() == id) m_current = report;
        resumed = true;
    }
    if (resumed) scheduleSync(1500);
}

QString Lem::message() const {
    // Editing a draft can queue new work without posting another notification.
    // Retire only the previous all-clear, preserving errors and other notices.
    if (m_message == allUploadsConfirmed && authenticated() && pendingCount() > 0)
        return syncState();
    return m_message;
}

// An idle queue can change after the last batch, for example when a technician
// fixes a rejected draft. Derive the notice without releasing any retry guards.
QString Lem::syncState() const {
    if (m_syncing || !authenticated())
        return m_syncState;

    const auto now = QDateTime::currentMSecsSinceEpoch();
    int blocked = 0;
    bool held = false;
    bool waitingForOrder = false;
    bool ready = false;
    for (auto it = m_reports.constBegin(); it != m_reports.constEnd(); ++it) {
        const auto report = it.value().toObject();
        // A suspended contract also blocks clean cached reports. Only dirty
        // reports contribute to the pending count and its attention notice.
        if (!report["dirty"].toBool())
            continue;
        const auto rejection = m_syncConflicts.constFind(it.key());
        const bool stillRejected = rejection != m_syncConflicts.cend() &&
            (!rejection.value() || report["_edit_seq"].toInteger() <= *rejection.value());
        if (stillRejected || report.contains("_contract_unavailable") || report["_conflict"].toBool() ||
            report["owner_id"] != m_user["id"] || !correctionAllowed(report)) {
            ++blocked;
        } else if (report["_defer_photo_sync"].toBool()) {
            held = true;
        } else {
            const auto remaining = report["_order_start_retry_at"].toInteger() - now;
            if (remaining > 0 && remaining <= orderStartRecheckMs)
                waitingForOrder = true;
            else
                ready = true;
        }
    }

    QStringList reasons;
    if (blocked == 1)
        reasons << "1 report precisa de atenção";
    else if (blocked > 1)
        reasons << QString::number(blocked) + " reports precisam de atenção";
    if (waitingForOrder)
        reasons << "A aguardar o início da ordem · guardado no dispositivo";
    if (held)
        reasons << "Guardado no dispositivo · envio ao sair ou concluir o report";
    if (ready && networkDisconnected())
        reasons << "Sem rede · guardado no dispositivo";
    else if (ready && (m_waitingForRoute || m_retryNotBefore > now))
        reasons << "Envio pendente · nova tentativa automática";
    if (!reasons.isEmpty())
        return reasons.join('\n');
    return ready ? "Alterações locais pendentes de envio" : "Sem envios pendentes";
}

// Select eligible dirty reports. Manual send releases photograph holds and can
// recheck a correction's identity conflict. Ownership/revision conflicts stay protected.
void Lem::startSync(bool manual) {
    if (!storageWritable()) return;
    const bool waiting = m_busy || !m_qveCopyTarget.isEmpty() || attachingFiles() ||
                         m_syncing || m_refreshing || m_catalogueLoading;
    if (manual) {
        m_restoreSyncHolds.reset();
        if (sessionPending() || waiting) {
            // Editing can continue while another operation delays Sync. Release
            // only the held versions the technician selected at the time of the tap.
            auto &held = m_restoreSyncHolds.emplace();
            for (auto it = m_reports.constBegin(); it != m_reports.constEnd(); ++it) {
                const auto report = it.value().toObject();
                if (report["_defer_photo_sync"].toBool() && report["owner_id"] == m_user["id"])
                    held.insert(it.key(), report["_edit_seq"].toInteger());
            }
        }
        if (sessionPending()) {
            m_manualSyncRequested = true;
            if (m_refreshing)
                emit changed(); // Protect the manual request before the user locks the screen.
            else
                online();
            return;
        }
    }
    manual = manual || m_manualSyncRequested;
    if (waiting) {
        // Keep the user's receive/refresh request when a catalogue or another operation is active.
        // A plain automatic retry would skip suspended reports without discovering their restoration.
        const bool newlyQueued = manual && !m_manualSyncRequested;
        m_manualSyncRequested = manual;
        scheduleSync(3000);
        // A local operation alone has no transfer service. Notify the bridge
        // while the activity is still visible, before the screen can lock.
        if (newlyQueued) emit changed();
        return;
    }
    m_manualSyncRequested = false;
    m_resumingUploads = false;
    if (m_token.isEmpty()) {
        if (manual)
            online();
        return;
    }
    if (!manual && networkDisconnected()) {
        scheduleSync(30000);
        emit changed();
        return;
    }
    if (manual) {
        const auto held = std::exchange(m_restoreSyncHolds, std::nullopt);
        for (const auto &id : m_reports.keys()) {
            if (held && (!held->contains(id) || held->value(id) != m_reports.value(id).toObject()["_edit_seq"].toInteger()))
                continue;
            if (!releasePhotoSync(id))
                return;
        }
        m_syncConflicts.clear();
        m_retryNotBefore = 0;
    }
    QStringList ids;
    const auto now = QDateTime::currentMSecsSinceEpoch();
    qint64 nextOrderRetry = 0;
    for (auto i = m_reports.begin(); i != m_reports.end(); ++i) {
        const auto report = i.value().toObject();
        const bool dirty = report["dirty"].toBool();
        const bool owned = report["owner_id"] == m_user["id"];
        const auto rejectedEdit = m_syncConflicts.value(i.key());
        if (rejectedEdit && report["_edit_seq"].toInteger() > *rejectedEdit)
            m_syncConflicts.remove(i.key());
        const bool recheckIdentity = (manual || m_manualRestoredCorrections.contains(i.key())) &&
                                     retryableCorrectionIdentity(report);
        const bool recheckChecklist = pendingHistoricalCorrection(report) &&
            report["_conflict_reason"] == QStringLiteral("A checklist mudou. Atualize a app e o report; a cópia local foi conservada") &&
            !m_syncConflicts.contains(i.key());
        const bool recheckReceipt = retryableReceiptConflict(report) && !m_syncConflicts.contains(i.key());
        const auto conflictKind = report["_conflict_kind"].toString();
        const bool recheckOrder = (conflictKind == "order_scope" || conflictKind == "pcve_membership_detached") &&
            (manual || !m_syncConflicts.contains(i.key()));
        if ((report["_conflict"].toBool() && !recheckIdentity && !recheckOrder && !recheckChecklist && !recheckReceipt) ||
            report.contains("_contract_unavailable") || (dirty && !owned))
            m_syncConflicts.insert(i.key(), std::nullopt);
        if (owned && dirty && correctionAllowed(report) && !m_syncConflicts.contains(i.key()) &&
            !report["_defer_photo_sync"].toBool()) {
            const auto retryAt = report["_order_start_retry_at"].toInteger();
            const auto remaining = retryAt - now;
            // A clock adjustment must not strand a retry beyond its normal interval.
            if (!manual && remaining > 0 && remaining <= orderStartRecheckMs) {
                if (!nextOrderRetry || retryAt < nextOrderRetry) nextOrderRetry = retryAt;
            } else {
                ids << i.key();
            }
        }
    }
    if (ids.isEmpty()) {
        if (nextOrderRetry)
            scheduleSync(int(qMin(nextOrderRetry - now, qint64(orderStartRecheckMs))));
        // Start the receive pass before announcing the idle queue. An intervening
        // idle signal would stop the service while the screen is locked.
        if (manual) refreshContracts(true);
        emit changed();
        return;
    }
    // An interrupted batch keeps its current report until completion or
    // account reload. Resume after it so a large upload that repeatedly
    // times out cannot block every smaller edit on a weak connection.
    if (!m_syncIds.isEmpty()) {
        const auto interrupted = ids.indexOf(m_syncReport);
        if (interrupted >= 0)
            std::rotate(ids.begin(), ids.begin() + interrupted + 1, ids.end());
    }
    m_syncIds = ids;
    m_syncTotal = m_syncIds.size();
    m_syncCompleted = 0;
    m_autoSync.stop();
    m_waitingForRoute = false;
    m_manualSync = manual;
    m_syncing = true;
    m_syncState = "A enviar em segundo plano · pode continuar a trabalhar";
    emit changed();
    syncNext(0);
}

// Confirmed deletion tombstones the server ID. Conflicts and unsent work stay local.
void Lem::syncFailed(int code, QString message) {
    // Own the JSON value: operator[] on a temporary object leaves a dangling ref.
    const auto response = QJsonDocument::fromJson(message.toUtf8()).object();
    const auto detail = response.value("detail");
    if (detail.isString())
        message = detail.toString();
    else if (detail.isObject() && detail.toObject()["message"].isString())
        message = detail.toObject()["message"].toString();
    // Keep the current batch and its manual retry eligibility for the following
    // reports. Starting an automatic batch here would skip saved identity conflicts.
    const auto continueAfterRejection = [this](const QString &notice) {
        if (m_syncing) {
            if (m_syncCompleted + 1 < m_syncIds.size())
                status(notice);
            syncNext(m_syncCompleted + 1, notice);
        } else {
            status(notice);
            scheduleSync(1500);
        }
    };
    if (code == 410) {
        const auto id = m_syncReport;
        const auto replacement = detail.toObject()["replacement_id"].toString();
        if (!replacement.isEmpty() ? receiveReplacement(id, replacement) : forgetReport(id, true)) {
            continueAfterRejection(replacement.isEmpty()
                ? "Este report foi apagado no servidor. Alterações locais pendentes conservadas."
                : "Report substituído; alterações locais pendentes conservadas.");
        } else {
            m_syncing = false;
            emit changed();
        }
        return;
    }
    // A request the server will keep rejecting (400/404/413…) concerns this report
    // only: set it aside like 422 so the reports queued after it are still sent.
    // 408/429 are transient and 426 already cleared the session.
    const bool rejected = code >= 400 && code < 500 && code != 401 && code != 408 &&
                          code != 426 && code != 429;
    const bool known = m_reports.contains(m_syncReport);
    if (rejected && !known) {
        // Removed while its request was in flight (for example by a catalogue refresh).
        m_syncState = "Envio interrompido · report já não existe neste dispositivo";
        continueAfterRejection(m_syncState);
    } else if (rejected) {
        if (code == 409 && (response["reason"] == "work_order_not_started" || orderHasNotStarted(message))) {
            // Preserve the draft and let unrelated reports finish this batch.
            auto report = m_reports.value(m_syncReport).toObject();
            deferUntilOrderStarts(report, QDateTime::currentMSecsSinceEpoch() + orderStartRecheckMs);
            report["_edit_seq"] = report["_edit_seq"].toDouble() + 1;
            m_reports[m_syncReport] = report;
            if (m_current["id"] == m_syncReport) m_current = report;
            m_syncConflicts.remove(m_syncReport);
            saveEdits(report);
            persist();
            continueAfterRejection(message + " Dados locais conservados.");
            return;
        }
        if ((code == 422 || code == 413) && m_reports.value(m_syncReport).toObject()["status"] == "closed") {
            // A rejected closure is still a draft on the server. Restore editing
            // with current rules, preserving answers/media from older offline apps.
            auto report = m_reports.value(m_syncReport).toObject();
            report = editableProjection(report);
            m_reports[m_syncReport] = report;
            if (m_current["id"] == m_syncReport) {
                m_current = report;
                m_template = report["template"].toObject();
            }
            saveEdits(report); persist();
        }
        if (code == 423) {
            const auto report = withContractPresentation(m_reports.value(m_syncReport).toObject());
            suspendContractSync(report["contract_id"].toString(), message);
        }
        if (code == 409 || code == 403) {
            auto r = m_reports.value(m_syncReport).toObject();
            r.remove("_order_start_retry_at");
            r["_conflict"] = true;
            r["_conflict_reason"] = message;
            if (code == 409 && detail.toObject()["reason"] == "station_identity_conflict")
                r["_conflict_kind"] = "station_identity_conflict";
            else if (code == 409 && (response["reason"] == "pcve_membership_detached" ||
                     detail.toObject()["reason"] == "pcve_membership_detached" ||
                     message == detachedMembershipMessage))
                r["_conflict_kind"] = "pcve_membership_detached";
            else if (code == 403 && (!r["_order_item"].toString().isEmpty() ||
                     (independentIntervention(r) && workGrantDenied(message))))
                r["_conflict_kind"] = "order_scope";
            else
                r.remove("_conflict_kind");
            r["_edit_seq"] = r["_edit_seq"].toDouble() + 1;
            m_reports[m_syncReport] = r;
            if (m_current.value("id").toString() == m_syncReport)
                m_current = r;
            saveEdits(r);
            persist();
        }
        // A shorter note or replacement file can fix a validation failure.
        // Compare with the sent snapshot, even if the user edited it in flight.
        if (code == 413 || code == 422)
            m_syncConflicts.insert(m_syncReport, m_syncEditSequence);
        else
            m_syncConflicts.insert(m_syncReport, std::nullopt);
        if (authenticated() && (code == 403 || code == 409))
            refreshOrders();
        m_syncState = "Envio precisa de atenção · dados locais conservados";
        continueAfterRejection(m_syncState + ": " + message);
    } else if (code == 401) {
        m_syncing = false;
        m_autoSync.stop();
        m_syncState = "Entre novamente para enviar · dados locais conservados";
        status(m_syncState);
    } else {
        m_syncing = false;
        m_syncState = "Envio pendente · nova tentativa automática";
        m_waitingForRoute = code == 0;
        if (m_waitingForRoute && m_routeChangedDuringRequest) {
            // Allow one early retry on the replacement route. Keep foreground
            // protection through this short delay, but respect HTTP backoff.
            m_resumingUploads = true;
            m_retryNotBefore = 0;
            scheduleSync(1500);
        } else {
            m_retryNotBefore = QDateTime::currentMSecsSinceEpoch() + m_retrySeconds * 1000;
            scheduleSync(m_retrySeconds * 1000);
            m_retrySeconds = std::min(600, m_retrySeconds * 2);
        }
        status(m_syncState + ". " + message);
    }
}
void Lem::syncRequest(QString method, QString path, QByteArray body, Callback cb) {
    m_routeChangedDuringRequest = false;
    request(method, path, body, cb, "application/json",
            [this](int code, QString message) { syncFailed(code, message); });
}

QJsonArray Lem::reconcilePhotos(QJsonArray photos, const QJsonArray &serverPhotos, const QJsonArray &removed) const {
    // Only the server can enumerate another device's uploads. Preserve local
    // additions and tombstones made while the request was in flight.
    const auto manifest = receivedPhotoPaths({{"photos", serverPhotos}})["photos"].toArray();
    QSet<QString> remoteIds;
    for (const auto &entry : manifest) {
        const auto remote = entry.toObject();
        const auto pid = remote["id"].toString();
        remoteIds.insert(pid);
        if (removed.contains(pid)) continue;
        auto existing = std::find_if(photos.begin(), photos.end(), [&pid](const auto &value) {
            return value.toObject()["id"] == pid;
        });
        if (existing == photos.end()) photos.append(remote);
        else {
            auto photo = (*existing).toObject();
            if (photo["uploaded"].toBool()) {
                auto merged = remote;
                if (photo["digest"] == remote["digest"] && !photo["path"].toString().isEmpty())
                    merged["path"] = photo["path"];
                *existing = merged;
            }
        }
    }
    for (qsizetype i = photos.size(); i-- > 0;) {
        const auto photo = photos[i].toObject();
        if (photo["uploaded"].toBool() && !remoteIds.contains(photo["id"].toString()))
            photos.removeAt(i);
    }
    return photos;
}

// Merge acknowledgements into the LATEST local report, never replace it with sent data.
// Only matching edit sequences and fully acknowledged photos/deletions clear dirty.
bool Lem::mergeSync(QJsonObject sent, bool complete, QJsonValue serverPhotos, bool recoveredConflict) {
    const auto id = sent["id"].toString();
    if (!m_reports.contains(id)) {
        syncFailed(409, "Report local indisponível.");
        return false;
    }
    const auto previous = m_reports[id].toObject();
    auto latest = previous;
    for (const auto &key : {"revision", "snapshot", "template", "started"})
        if (sent.contains(key))
            latest[key] = sent[key];
    if (complete && sent.value("status") == "closed") {
        // A dispatcher can plan a return visit while an independent copy is offline.
        // The accepted closure identifies the visit it actually completed. Older
        // servers omit this field, so preserve the device's binding in that case.
        applyConfirmedVisit(latest, sent.value("work_item_id"));
    }
    auto photos = latest["photos"].toArray();
    const auto acknowledged = sent["photos"].toArray();
    for (int i = 0; i < photos.size(); ++i) {
        auto p = photos[i].toObject();
        for (auto value : acknowledged) {
            auto ack = value.toObject();
            if (p["id"] == ack["id"] && ack["uploaded"].toBool()) {
                p["uploaded"] = true;
                p.remove("_replaces_photo_ids");
                if (ack.contains("digest"))
                    p["digest"] = ack["digest"];
                break;
            }
        }
        photos[i] = p;
    }
    auto deleted = latest["deleted_photos"].toArray();
    const auto ackDeleted = sent["_ack_deleted"].toArray();
    for (int i = deleted.size() - 1; i >= 0; --i)
        if (ackDeleted.contains(deleted[i]))
            deleted.removeAt(i);
    latest["deleted_photos"] = deleted;
    if (serverPhotos.isArray())
        photos = reconcilePhotos(photos, serverPhotos.toArray(), deleted);
    latest["photos"] = photos;
    if (latest.contains("_explicit_photo_removals")) {
        QJsonArray outstanding;
        for (const auto &entry : latest["_explicit_photo_removals"].toArray())
            if (deleted.contains(entry)) outstanding.append(entry);
        if (outstanding.isEmpty())
            latest.remove("_explicit_photo_removals");
        else
            latest["_explicit_photo_removals"] = outstanding;
    }
    if (ackDeleted.contains(latest.value("_inflight_delete_id"))) {
        latest.remove("_inflight_delete_id");
        latest.remove("_inflight_delete_revision");
        latest.remove("_inflight_delete_present");
        latest.remove("_inflight_delete_payload");
    }
    if (sent["_ack_replacement"].isObject() &&
        sent["_ack_replacement"] == latest["_inflight_photo_replacement"])
        latest.remove("_inflight_photo_replacement");
    if (complete || latest["revision"] != previous["revision"]) {
        latest.remove("_prior_put_digests");
        latest.remove("_inflight_v10_draft_media");
    }
    if (complete) {
        latest.remove("_order_start_retry_at");
        bool uploaded = true;
        for (auto p : photos)
            if (!p.toObject()["uploaded"].toBool())
                uploaded = false;
        latest["dirty"] = latest["_edit_seq"].toDouble() != sent["_edit_seq"].toDouble() ||
                          !uploaded || !deleted.isEmpty();
        latest["last_sync"] = double(QDateTime::currentSecsSinceEpoch());
        if (!latest["dirty"].toBool()) {
            latest.remove("_inflight_payload");
            latest.remove("_inflight_revision");
            latest.remove("_inflight_photo_replacement");
        }
    }
    const auto correction = sent["correction"].toObject();
    const bool committedCorrection = complete && correction["state"] == "committed";
    const auto conflictKeys = {"_conflict", "_conflict_reason", "_conflict_kind"};
    // Keep the saved conflict until a clean replacement can reach the checkpoint.
    const bool resolvedConflict = recoveredConflict || (complete && !latest["dirty"].toBool() &&
        ((committedCorrection && retryableCorrectionIdentity(previous)) ||
         previous["_conflict_kind"] == "order_scope" || previous["_conflict_kind"] == "pcve_membership_detached"));
    if (resolvedConflict)
        for (const auto key : conflictKeys) latest.remove(key);
    if (committedCorrection) {
        for (const auto &key : {"owner_id", "technician", "correction", "finished", "updated"})
            if (sent.contains(key)) latest[key] = sent[key];
    }
    // A correction must never change the catalogue while it is only staged.
    // Apply the server's live identity after commit (including lost-ACK recovery),
    // not the historical answers, which may precede another intervention.
    m_reports[id] = latest;
    if (sent["status"] == "closed" && sent.contains("station_update") &&
        (correction.isEmpty() || committedCorrection))
        applyClosedIdentity(sent);
    if (m_current.value("id").toString() == id)
        m_current = latest;
    if (!persist()) {
        latest["dirty"] = true;
        if (correction["state"] == "committed") {
            // Keep the editor eligible to retry the lost durable acknowledgement.
            // Restoring the technician owner in memory now would remove this work
            // from the administrator's sync queue before it reached disk.
            latest["owner_id"] = previous.value("owner_id");
            latest["correction"] = previous.value("correction");
        }
        if (resolvedConflict)
            for (const auto key : conflictKeys) latest[key] = previous.value(key);
        m_reports[id] = latest;
        if (m_current.value("id").toString() == id)
            m_current = latest;
        m_syncing = false;
        m_syncState = "Falha ao guardar o progresso; envio continua pendente";
        scheduleSync(30000);
        emit changed();
        return false;
    }
    if (complete && latest["status"] == "closed" && !m_orders.isEmpty()) refreshOrders();
    emit changed();
    return true;
}

// For one queued report, compare owner/revision with the server before sending.
// The durable in-flight payload/revision pair identifies a previously accepted PUT
// whose acknowledgement was lost, without accepting unrelated remote edits.
void Lem::syncNext(int index, QString notice, bool checkingPut) {
    // A concurrent request can invalidate the session while an authorized
    // response is in flight. Keep its progress, but stop before the next request.
    if (!authenticated()) {
        syncFailed(401, {});
        return;
    }
    m_syncCompleted = index;
    if (index >= m_syncIds.size()) {
        m_syncing = false;
        m_retrySeconds = 30;
        m_retryNotBefore = 0;
        m_syncReport.clear();
        m_syncIds.clear();
        m_syncState = pendingCount() ? syncState() : allUploadsConfirmed;
        cleanPhotoCache();
        status(notice.isEmpty() ? m_syncState : notice);
        scheduleSync(1500);
        if (m_manualSync) refreshContracts(true);
        return;
    }
    const auto id = m_syncIds[index];
    auto r = m_reports.value(id).toObject();
    m_syncReport = id;
    m_manualRestoredCorrections.remove(id);
    // Typing during a DELETE or replacement defers the next upload. Still
    // verify the pending evidence change before accepting its revision.
    const bool canVerifyEvidence = hasEvidenceReceipt(r) && r.value("revision").toInt() > 0;
    const bool deferUpload = r.value("_defer_photo_sync").toBool();
    if (r.isEmpty() || m_syncConflicts.contains(id) || r.contains("_contract_unavailable") ||
        r["owner_id"] != m_user["id"] || !r["dirty"].toBool() ||
        (deferUpload && !canVerifyEvidence) || !correctionAllowed(r)) {
        syncNext(index + 1, notice);
        return;
    }
    // Background sync can run before a cached draft is ever opened. Apply the
    // same migration here, including its in-flight snapshot, before GET/PUT.
    const auto repaired = Checklist::withoutNullOptionalAnswers(Checklist::correctedDraft(r));
    if (repaired != r) {
        r = repaired;
        r["_edit_seq"] = r["_edit_seq"].toDouble() + 1;
        m_reports[id] = r;
        if (m_current.value("id") == id) {
            m_current = r;
            m_template = r["template"].toObject();
        }
        if (!persist()) { m_syncing = false; emit changed(); return; }
        emit changed();
    }
    m_syncEditSequence = r.value("_edit_seq").toInteger();
    m_syncState =
        "Report " + QString::number(index + 1) + " / " + QString::number(m_syncIds.size()) +
        " · verificar dados no servidor · " +
        r["snapshot"].toObject()["charger"].toObject()["external_id"].toString(id.left(8));
    emit operationChanged();
    r["_ack_deleted"] = QJsonArray{};
    auto send = [this, index, checkingPut](QJsonObject local) {
        if (!authenticated()) {
            syncFailed(401, {});
            return;
        }
        const auto id = local["id"].toString();
        if (m_deletedReports.contains(id)) {
            syncNext(index + 1);
            return;
        }
        // The server must reserve space for the retained original and the
        // edited file. Never declare a truncated or missing local attachment.
        const auto media = v10DraftMedia(local);
        const auto pending = media.toObject();
        QJsonObject sizes;
        if (!pending.isEmpty()) {
            for (const auto &entry : local.value("photos").toArray()) {
                const auto photo = entry.toObject();
                const auto pid = photo.value("id").toString();
                if (!pending.contains(pid)) continue;
                const auto size = cachedPhotoSize(photo);
                if (size <= 0) {
                    syncFailed(422, "Fotografia histórica local em falta ou incompleta. Envio pendente conservado.");
                    return;
                }
                sizes[pid] = size;
            }
        }
        auto latest = m_reports[id].toObject();
        // Durable record permits recovery of a PUT whose response was lost, even if
        // the technician has typed newer answers while that PUT was in flight.
        const int expected = local["revision"].toInt() + 1;
        const auto prior = latest.value("_inflight_payload");
        const bool retry = prior.isObject() && latest.value("_inflight_revision") == expected;
        if (!retry) {
            latest.remove("_prior_put_digests");
        } else if (prior != local["payload"] && prior != local.value("_inflight_delete_payload")) {
            // A timed-out PUT can still commit after our GET. Keep bounded proof
            // of earlier attempts at this base, never a queue of text to replay.
            auto digests = latest.value("_prior_put_digests").toArray();
            const auto digest = payloadDigest(prior.toObject());
            if (!digests.contains(digest)) {
                if (digests.size() >= maxPriorPutDigests)
                    digests.removeFirst();
                digests.append(digest);
            }
            latest["_prior_put_digests"] = digests;
        }
        latest["_inflight_payload"] = local["payload"];
        latest["_inflight_revision"] = expected;
        // A pre-upgrade PUT may have the same answers but no declaration.
        if (pending.isEmpty())
            latest.remove("_inflight_v10_draft_media");
        else
            latest["_inflight_v10_draft_media"] = pending;
        m_reports[id] = latest;
        if (m_current.value("id").toString() == id)
            m_current = latest;
        if (!persist()) {
            m_syncing = false;
            emit changed();
            return;
        }
        // An unsent draft still has its original device snapshot. Local closure
        // records those three source values before projecting the final answers.
        QJsonValue identityAtStart = local.value("_station_identity_at_start");
        if (local["revision"].toInt() == 0 && local["status"] == "draft")
            identityAtStart = stationIdentity(local["snapshot"].toObject()["charger"].toObject());
        const QJsonValue mediaSizes = sizes.isEmpty() ? QJsonValue(QJsonValue::Undefined) : QJsonValue(sizes);
        m_routeChangedDuringRequest = false;
        request("PUT", "/api/reports/" + id,
                    compact({{"charger_id", local["charger_id"]},
                             {"station_identity_at_start", identityAtStart},
                             {"work_item_id", local.value("_order_item")},
                             {"base_revision", local["revision"]},
                             {"checklist_version", local["template"].toObject()["version"]},
                             {"v10_draft_media", media},
                             {"v10_draft_media_sizes", mediaSizes},
                             {"frozen_history", local["status"] == "closed" && historicalForm(local) && !pendingHistoricalCorrection(local)},
                             {"load_test_connectors", local["template"].toObject()["load_test_connectors"]},
                             {"status", "draft"},
                             {"payload", local["payload"]}}),
                    [this, index, local](QByteArray data) mutable {
                        const auto saved = QJsonDocument::fromJson(data).object();
                        if (!validRemoteReport(saved, local["id"].toString()) || saved["status"] != "draft" ||
                            saved["charger_id"] != local["charger_id"] || saved["owner_id"] != local["owner_id"] ||
                            saved["revision"].toInt() != local["revision"].toInt() + 1) {
                            // Leave the in-flight journal at its previous base. GET on
                            // retry must prove which payload the server accepted.
                            syncFailed(0, "A revisão recebida não confirma este envio. A verificar novamente.");
                            return;
                        }
                        const auto mediaState = prepareHistoricalMedia(
                            local, saved.value("template").toObject(), saved.value("photos").toArray());
                        if (mediaState != HistoricalMedia::Ready) {
                            syncFailed(409, mediaState == HistoricalMedia::RemovalConflict
                                ? historicalRemovalMessage : historicalManifestMessage);
                            return;
                        }
                        for (const auto &key : {"revision", "snapshot", "template", "started"})
                            if (saved.contains(key))
                                local[key] = saved[key];
                        // Record the server's representation, which can normalize
                        // answers during PUT. Keep the editable payload separate.
                        local["_inflight_delete_payload"] = saved.value("payload");
                        local["_server_photos"] = saved.value("photos");
                        if (mergeSync(local, false, saved["photos"]))
                            syncPhotos(index, local, 0);
                    }, "application/json",
                    [this, index, expected, retry, checkingPut](int code, QString message) {
                        // Only the revision conflict from a retried PUT warrants
                        // one fresh GET. Its payload must prove which write won.
                        if (code == 409 && retry && !checkingPut) {
                            const auto error = QJsonDocument::fromJson(message.toUtf8()).object();
                            if (error["detail"].toObject()["revision"] == expected) {
                                syncNext(index, {}, true);
                                return;
                            }
                        }
                        syncFailed(code, message);
                    });
    };
    QString path = "/api/reports/" + id;
    if (r["revision"].toInt() == 0)
        path += "/exists";
    else if (hasEvidenceReceipt(r) || !r.value("_prior_put_digests").toArray().isEmpty())
        path += "?include_stored_payload=true";
    syncRequest("GET", path, {}, [this, index, r, send, checkingPut](QByteArray data) mutable {
        const auto remote = QJsonDocument::fromJson(data).object();
        if (m_deletedReports.contains(r["id"].toString())) {
            syncNext(index + 1);
            return;
        }
        if (!checkingPut && r["revision"].toInt() == 0 && remote.value("exists") == QJsonValue(false)) {
            send(r);
            return;
        }
        // An incomplete verification response cannot establish a conflict.
        // Keep the receipt and allow a fresh read on the next attempt.
        if (!validRemoteReport(remote, r["id"].toString())) {
            syncFailed(0, "Resposta de report inválida. Os dados locais foram conservados.");
            return;
        }
        if (checkingPut && remote["revision"] != r["_inflight_revision"]) {
            syncFailed(409, "Report alterado noutro dispositivo. Rascunho local conservado.");
            return;
        }
        if (remote["work_item_id"].isString() && r["_order_item"].isString() &&
            remote["work_item_id"] != r["_order_item"]) {
            syncFailed(409, "O report pertence a outra visita. A cópia local foi conservada.");
            return;
        }
        if (remote["charger_id"] != r["charger_id"]) {
            syncFailed(409, "O carregador do report no servidor é diferente.");
            return;
        }
        const bool committedCorrection = remote["correction"].toObject()["state"] == "committed" &&
            remote["correction"].toObject()["editor_id"] == m_user["id"] &&
            remote["correction"].toObject()["source_id"] == r["correction"].toObject()["source_id"];
        if (!committedCorrection && (remote["owner_id"] != m_user["id"] || remote["owner_id"] != r["owner_id"])) {
            syncFailed(409, "A propriedade do rascunho mudou no servidor. Proprietário atual: " +
                                remote["technician"].toString() +
                                ". A cópia local foi conservada.");
            return;
        }
        bool samePayload = remote["payload"] == r["payload"];
        if (remote["status"].toString() == "closed") {
            if (!samePayload || r["status"].toString() != "closed" ||
                !r["deleted_photos"].toArray().isEmpty()) {
                syncFailed(409, "O report já foi fechado no servidor.");
                return;
            }
            auto photos = r["photos"].toArray();
            for (int i = 0; i < photos.size(); ++i) {
                auto p = photos[i].toObject();
                bool found = false;
                for (auto value : remote["photos"].toArray()) {
                    auto ack = value.toObject();
                    if (ack["id"] == p["id"]) {
                        found = true;
                        p["uploaded"] = true;
                        p["digest"] = ack["digest"];
                        break;
                    }
                }
                if (!found) {
                    syncFailed(
                        409,
                        "O report foi fechado no servidor e existem fotografias locais por enviar.");
                    return;
                }
                photos[i] = p;
            }
            r["photos"] = photos;
            r["revision"] = remote["revision"];
            r["work_item_id"] = remote.value("work_item_id");
            if (remote.contains("station_update")) r["station_update"] = remote["station_update"];
            if (committedCorrection)
                for (const auto &key : {"owner_id", "technician", "correction", "started", "finished", "updated", "snapshot"})
                    r[key] = remote[key];
            if (mergeSync(r, true, remote["photos"]))
            {
                if (committedCorrection) receiveReplacement(remote["correction"].toObject()["source_id"].toString(), r["id"].toString());
                syncNext(index + 1);
            }
            return;
        }
        const auto remotePhotos = remote["photos"].toArray();
        const auto remoteTemplate = remote["template"].toObject();
        // A GET can project a stored historical draft before any write persists the
        // change. Use that view for receipt comparison while retaining the frozen
        // payload and evidence checkpoints for an ordinary historical closure.
        auto receipts = r;
        if (r["status"] == "closed" && historicalForm(r) &&
            remoteTemplate["version"].toInt() == 11 && !remoteTemplate["frozen_upload"].toBool())
            receipts = editableProjection(r);
        const auto storedPayload = remote.value("stored_payload");
        const auto matchesReceipt = [&remote, &storedPayload](const QJsonValue &saved) {
            return saved == remote["payload"] || (storedPayload.isObject() && saved == storedPayload);
        };
        bool lostAck = false;
        bool confirmedDelete = false;
        bool confirmedReplacement = false;
        if (remote["revision"] != r["revision"]) {
            if (remote["revision"] == r["_inflight_revision"]) {
                lostAck = matchesReceipt(receipts["_inflight_payload"]);
                const auto digests = r.value("_prior_put_digests").toArray();
                if (!lostAck && !digests.isEmpty() &&
                    remote["revision"].toInt() == r["revision"].toInt() + 1 &&
                    (r["revision"].toInt() == 0 || remote["last_revision_replaced_photo"] == false)) {
                    const auto saved = storedPayload.isObject() ? storedPayload : remote["payload"];
                    lostAck = saved.isObject() && digests.contains(payloadDigest(saved.toObject()));
                }
            }
            auto queuedDeletions = r["deleted_photos"].toArray();
            // An older server can return the new revision even when DELETE did
            // nothing. Verify the actual report before adopting that revision.
            // Older checkpoints may only have a matching local or prior PUT payload.
            const bool matchesDeleteBase = r.contains("_inflight_delete_payload")
                ? matchesReceipt(receipts["_inflight_delete_payload"])
                : samePayload || (r["_inflight_revision"] == r["revision"] &&
                                  matchesReceipt(receipts["_inflight_payload"]));
            if (!lostAck && !queuedDeletions.isEmpty() &&
                r.value("_inflight_delete_id") == queuedDeletions.first() &&
                r.value("_inflight_delete_revision") == r["revision"] &&
                remote["revision"] == QJsonValue(r["revision"].toDouble() + 1) &&
                remote["status"] == "draft" && remote["payload"].isObject() &&
                remote["photos"].isArray() && matchesDeleteBase && canConfirmDeletion(r, remote)) {
                const auto pending = queuedDeletions.first();
                confirmedDelete = std::none_of(remotePhotos.begin(), remotePhotos.end(),
                    [&pending](const auto &photo) { return photo.toObject()["id"] == pending; });
                if (confirmedDelete) {
                    queuedDeletions.removeAt(0);
                    r["deleted_photos"] = queuedDeletions;
                    r["_ack_deleted"] = QJsonArray{pending};
                }
            }
            const auto pendingReplacement = r["_inflight_photo_replacement"].toObject();
            // A separate upload and deletion can leave the same IDs and bytes.
            // Only older servers omit the operation flag from the recovery GET.
            const auto replaceFlag = remote.value("last_revision_replaced_photo");
            if (!pendingReplacement.isEmpty() &&
                (replaceFlag.isUndefined() || replaceFlag.toBool()) &&
                pendingReplacement["revision"] == r["revision"] &&
                matchesReceipt(receipts["_inflight_photo_replacement"].toObject()["payload"]) &&
                remote["revision"] == QJsonValue(r["revision"].toDouble() + 1) &&
                remote["photos"].isArray()) {
                const auto original = pendingReplacement["original"].toString();
                const auto replacement = pendingReplacement["replacement"].toString();
                const bool originalGone = std::none_of(remotePhotos.begin(), remotePhotos.end(),
                    [&original](const auto &photo) { return photo.toObject()["id"] == original; });
                const bool replacementPresent = std::any_of(remotePhotos.begin(), remotePhotos.end(),
                    [&replacement, &pendingReplacement](const auto &photo) {
                        const auto metadata = photo.toObject();
                        return metadata["id"] == replacement && metadata["digest"] == pendingReplacement["digest"];
                    });
                if (originalGone && replacementPresent) {
                    confirmedReplacement = true;
                    for (qsizetype i = queuedDeletions.size(); i-- > 0;)
                        if (queuedDeletions[i] == original)
                            queuedDeletions.removeAt(i);
                    r["deleted_photos"] = queuedDeletions;
                    r["_ack_deleted"] = QJsonArray{original};
                    r["_ack_replacement"] = pendingReplacement;
                    auto photos = r["photos"].toArray();
                    for (qsizetype i = 0; i < photos.size(); ++i) {
                        auto photo = photos[i].toObject();
                        if (photo["id"] != replacement) continue;
                        photo["uploaded"] = true;
                        photo["digest"] = pendingReplacement["digest"];
                        photos[i] = photo;
                    }
                    r["photos"] = photos;
                }
            }
            if (!lostAck && !confirmedDelete && !confirmedReplacement) {
                syncFailed(409, "Report alterado noutro dispositivo. Rascunho local conservado.");
                return;
            }
        }
        r["revision"] = remote["revision"];
        if (pendingHistoricalCorrection(r)) {
            const auto correction = remote["correction"].toObject();
            if (correction["state"] != "editing" || correction["editor_id"] != m_user["id"] ||
                correction["source_id"] != r["correction"].toObject()["source_id"]) {
                syncFailed(409, "A correção mudou no servidor. A cópia local foi conservada.");
                return;
            }
            // The server copy is still editable. Reopen at the current form so
            // the technician's changes and evidence survive for review and closure.
            r = editableProjection(r);
            for (const auto key : {"_conflict", "_conflict_reason", "_conflict_kind"})
                r.remove(key);
            r["_edit_seq"] = r["_edit_seq"].toDouble() + 1;
            const auto id = r["id"].toString();
            m_reports[id] = r;
            if (m_current["id"] == id) {
                m_current = r;
                m_template = r["template"].toObject();
            }
            saveEdits(r);
            if (!persist()) { m_syncing = false; emit changed(); return; }
            emit changed();
            syncNext(index + 1, "Correção reaberta. Reveja as novas perguntas antes de a fechar.");
            return;
        }
        const auto originals = remote["payload"].toObject().value("retired_answers").toObject();
        if (r["template"].toObject()["version"] == 11 && !originals.isEmpty() &&
            r["payload"].toObject().value("retired_answers") != originals) {
            // Validate both snapshots before changing either durable copy. A
            // newer local edit during GET must survive the following receipt.
            const auto id = r["id"].toString();
            auto latest = m_reports.value(id).toObject();
            if (latest.isEmpty() || !reconcileRetiredNotes(r, originals) ||
                !reconcileRetiredNotes(latest, originals)) {
                syncFailed(409, "Os registos anteriores são apenas de leitura. Rascunho local conservado.");
                return;
            }
            m_reports[id] = latest;
            if (m_current["id"] == id)
                m_current = latest;
            samePayload = remote["payload"] == r["payload"];
        }
        // Equal answers alone cannot acknowledge a form migration. In particular,
        // reopening a rejected historical closure must send the current version
        // and clear the server's frozen-upload marker before evidence is sent.
        const auto localTemplate = r["template"].toObject();
        const bool needsVisitBinding = r["_order_item"].isString() && !remote["work_item_id"].isString();
        const auto mediaState = prepareHistoricalMedia(r, remoteTemplate, remotePhotos);
        if (mediaState == HistoricalMedia::RemovalConflict) {
            syncFailed(409, historicalRemovalMessage);
            return;
        }
        const bool missingReceipt = lostAck && r.value("_inflight_v10_draft_media").isObject() &&
                                    mediaState == HistoricalMedia::NeedsDeclaration;
        if (mediaState == HistoricalMedia::WrongCheckpoint || missingReceipt) {
            syncFailed(409, historicalManifestMessage);
            return;
        }
        const bool sameForm = !needsVisitBinding && mediaState == HistoricalMedia::Ready &&
            r["_conflict_kind"] != "order_scope" &&
            remoteTemplate["version"] == localTemplate["version"] &&
            remoteTemplate["frozen_upload"].toBool() == localTemplate["frozen_upload"].toBool();
        // A peer may have sent a declared file without advancing the revision.
        // Keep the current manifest in the local copy, including after a lost PUT.
        if (sameForm) {
            auto form = localTemplate;
            for (const auto key : {"pending_v10_media", "pending_v10_media_sizes"})
                form[key] = remoteTemplate.value(key);
            r["template"] = form;
        }
        r["_inflight_delete_payload"] = remote.value("payload");
        r["_server_photos"] = remotePhotos;
        // Persist the confirmed base before a newer PUT replaces its receipt.
        // If that request never arrives, the next GET still matches our revision.
        const bool confirmedReceipt = confirmedDelete || confirmedReplacement || lostAck;
        const bool recoveredConflict = confirmedReceipt && retryableReceiptConflict(r);
        const auto evidence = historicalForm(r) && !sameForm ? QJsonValue{} : remote.value("photos");
        if ((confirmedReceipt || (samePayload && sameForm)) &&
            !mergeSync(r, false, evidence, recoveredConflict))
            return;
        if (r.value("_defer_photo_sync").toBool()) {
            syncNext(index + 1);
            return;
        }
        if (samePayload && sameForm)
            syncPhotos(index, r, 0);
        else
            send(r);
    });
}

// Replace edited photos before processing their predecessors' deletion intents.
// Each stage continues only after acknowledgement, and closure runs last.
void Lem::syncPhotos(int index, QJsonObject r, int photoIndex) {
    if (!authenticated()) {
        syncFailed(401, {});
        return;
    }
    auto deleted = r["deleted_photos"].toArray();
    const auto id = r["id"].toString();
    const auto latestReport = m_reports.value(id).toObject();
    if (latestReport.isEmpty()) {
        syncNext(index + 1);
        return;
    }
    auto photos = r["photos"].toArray();
    QSet<QString> retained;
    for (const auto &value : latestReport["photos"].toArray())
        retained.insert(value.toObject()["id"].toString());

    // Earlier clients saved edits as unrelated deletes and uploads. When one
    // could be a replacement, upload first and leave the old photo intact if
    // the server cannot accept both. Never infer which photo it replaces.
    const auto remotePhotos = r["_server_photos"].toArray();
    const auto explicitRemovals = latestReport["_explicit_photo_removals"].toArray();
    QSet<QString> legacyReplacementCheckpoints;
    for (const auto &entry : remotePhotos) {
        const auto remote = entry.toObject();
        if (deleted.contains(remote["id"]) && !explicitRemovals.contains(remote["id"]))
            legacyReplacementCheckpoints.insert(remote["checkpoint"].toString());
    }
    // An edit before the first upload is a new attachment on the server.
    // Only a remote predecessor requires priority over the deletion queue.
    const auto archived = QuestionIdentity::historicalKeys(r.value("template").toObject());
    const auto remoteOriginal = [&remotePhotos, &archived](const QJsonArray &predecessors) {
        if (predecessors.isEmpty()) return QString{};
        for (const auto &entry : remotePhotos) {
            const auto photo = entry.toObject();
            if (archived.contains(photo.value("checkpoint").toString())) continue;
            const auto remoteId = photo.value("id");
            if (predecessors.contains(remoteId)) return remoteId.toString();
        }
        return QString{};
    };
    // A user may have removed queued evidence during another upload. Select
    // replacements only for photos still present in the latest local report.
    qsizetype replacementIndex = -1;
    QString original;
    for (qsizetype i = photoIndex; i < photos.size(); ++i) {
        const auto photo = photos[i].toObject();
        if (photo["uploaded"].toBool() || !retained.contains(photo["id"].toString())) continue;
        original = remoteOriginal(photo["_replaces_photo_ids"].toArray());
        if (!original.isEmpty()) {
            replacementIndex = i;
            break;
        }
        if (replacementIndex < 0 && legacyReplacementCheckpoints.contains(photo["checkpoint"].toString()))
            replacementIndex = i;
    }
    if (replacementIndex < 0 && !deleted.isEmpty()) {
        const auto pid = deleted.first().toString();
        // Persist this exact DELETE intent before sending it. Recovery must not
        // infer that another device's deletion was our lost acknowledgement.
        auto latest = m_reports.value(id).toObject();
        latest["_inflight_delete_id"] = pid;
        latest["_inflight_delete_revision"] = r["revision"];
        latest["_inflight_delete_present"] = std::any_of(remotePhotos.begin(), remotePhotos.end(),
            [&pid](const auto &photo) { return photo.toObject()["id"] == pid; });
        latest["_inflight_delete_payload"] = r.value("_inflight_delete_payload");
        m_reports[id] = latest;
        if (m_current.value("id").toString() == id)
            m_current = latest;
        if (!persist()) {
            m_syncing = false;
            emit changed();
            return;
        }
        syncRequest("DELETE",
                    "/api/reports/" + id + "/photos/" + pid +
                        "?base_revision=" + QString::number(r["revision"].toInt()),
                    {}, [this, index, r, deleted, photoIndex, pid](QByteArray data) mutable {
                        const auto saved = QJsonDocument::fromJson(data).object();
                        const auto revision = saved.value("revision");
                        if (saved.value("id") != pid || saved.value("deleted") != QJsonValue(true) ||
                            !revision.isDouble()) {
                            syncFailed(0, "Resposta inválida ao remover fotografia.");
                            return;
                        }
                        if (revision == QJsonValue(r["revision"].toDouble() + 1)) {
                            // Reuse the durable DELETE recovery path for a one-step
                            // advance. The response alone cannot confirm the answers.
                            syncNext(index);
                            return;
                        }
                        if (revision != r.value("revision")) {
                            syncFailed(409, "Report alterado noutro dispositivo. Rascunho local conservado.");
                            return;
                        }
                        deleted.removeAt(0);
                        r["deleted_photos"] = deleted;
                        auto ack = r["_ack_deleted"].toArray();
                        ack.append(pid);
                        r["_ack_deleted"] = ack;
                        if (mergeSync(r))
                            syncPhotos(index, r, photoIndex);
                    });
        return;
    }
    while (photoIndex < photos.size() &&
           (photos[photoIndex].toObject()["uploaded"].toBool() ||
            !retained.contains(photos[photoIndex].toObject()["id"].toString())))
        ++photoIndex;
    const auto uploadIndex = replacementIndex >= 0 ? replacementIndex : photoIndex;
    if (uploadIndex < photos.size()) {
        auto p = photos[uploadIndex].toObject();
        m_syncState = "Report " + QString::number(index + 1) + " / " + QString::number(m_syncIds.size()) +
                      " · enviar fotografia " + QString::number(uploadIndex + 1) + " / " +
                      QString::number(photos.size()) + " · " +
                      QuestionIdentity::displayCode(r["template"].toObject(), p["checkpoint"].toString());
        emit operationChanged();
        const auto path = localPath(QUrl(p["path"].toString()));
        auto firstUpload = original.isEmpty() ? new EvidenceUpload(path) : nullptr;
        QFile *file = firstUpload ? firstUpload : new QFile(path);
        if (!file->open(QIODevice::ReadOnly | QIODevice::Unbuffered)) {
            delete file;
            syncFailed(422, "Fotografia local em falta; report conservado.");
            return;
        }
        // A partially restored file can still decode. Keep its ID available
        // for the original bytes instead of uploading the shortened copy.
        const auto expectedSize = p.value("size").toInteger();
        const auto uploadSize = file->size();
        if (expectedSize > 0 && uploadSize != expectedSize) {
            delete file;
            syncFailed(422, "Fotografia local incompleta; report conservado.");
            return;
        }
        QList<QPair<QString, QString>> fields{{"checkpoint", p["checkpoint"].toString()},
                                              {"base_revision", QString::number(r["revision"].toInt())}};
        QString digest;
        if (!original.isEmpty()) {
            // Replacements also need their digest before issuing the request
            // so that crash recovery can recognise the accepted replacement.
            QCryptographicHash hash(QCryptographicHash::Sha256);
            if (!hash.addData(file) || !file->seek(0)) {
                delete file;
                syncFailed(0, "Não foi possível ler a fotografia editada. Envio pendente conservado.");
                return;
            }
            digest = QString::fromLatin1(hash.result().toHex());
            auto latest = latestReport;
            latest["_inflight_photo_replacement"] = QJsonObject{
                {"original", original}, {"replacement", p["id"]}, {"digest", digest},
                {"revision", r["revision"]}, {"payload", r["_inflight_delete_payload"]}};
            m_reports[id] = latest;
            if (m_current.value("id").toString() == id)
                m_current = latest;
            if (!persist()) {
                delete file;
                m_syncing = false;
                emit changed();
                return;
            }
            fields.append({"replaces_id", original});
        }
        // Windows cannot unlink the streamed QFile while it is open. multipart
        // closes it before either callback, so retry a durably requested removal.
        const auto cleanup = [this, id, p] {
            const auto latest = m_reports.value(id).toObject();
            if (latest.isEmpty() || latest["deleted_photos"].toArray().contains(p["id"]))
                removeCachedPhoto(p);
        };
        m_routeChangedDuringRequest = false;
        multipart(
            "PUT", "/api/reports/" + id + "/photos/" + p["id"].toString(),
            fields,
            p["filename"].toString(), {},
            [this, index, r, photos, p, photoIndex, uploadIndex, original, digest, cleanup,
             firstUpload, uploadSize](QByteArray data) mutable {
                cleanup();
                const auto ack = QJsonDocument::fromJson(data).object();
                if (ack["id"] != p["id"] ||
                    (firstUpload && !firstUpload->matches(ack["digest"].toString(), uploadSize))) {
                    syncFailed(0, "Confirmação de fotografia inválida; envio pendente conservado.");
                    return;
                }
                if (!original.isEmpty()) {
                    if (ack["replaced_id"] != original || ack["digest"] != digest ||
                        ack["revision"] != QJsonValue(r["revision"].toDouble() + 1)) {
                        syncFailed(0, "Confirmação de substituição inválida. Envio pendente conservado.");
                        return;
                    }
                    // The same manifest check handles normal and lost replies.
                    syncNext(index);
                    return;
                }
                p["uploaded"] = true;
                p["digest"] = ack["digest"];
                // Only a verified digest completes this device's declaration.
                auto form = r.value("template").toObject();
                const auto pid = p.value("id").toString();
                if (form.value("pending_v10_media").toObject().value(pid) == p.value("checkpoint")) {
                    for (const auto key : {"pending_v10_media", "pending_v10_media_sizes"}) {
                        auto pending = form.value(key).toObject();
                        pending.remove(pid);
                        if (pending.isEmpty())
                            form.remove(key);
                        else
                            form[key] = pending;
                    }
                    r["template"] = form;
                }
                photos[uploadIndex] = p;
                r["photos"] = photos;
                if (mergeSync(r))
                    syncPhotos(index, r, uploadIndex == photoIndex ? photoIndex + 1 : photoIndex);
            },
            [this, cleanup](int code, QString message) { cleanup(); syncFailed(code, message); }, file);
        return;
    }
    if (r["status"].toString() == "closed") {
        const bool correction = r["correction"].toObject()["state"] == "editing";
        syncRequest(correction ? "POST" : "PUT", "/api/reports/" + id + (correction ? "/correction/commit" : ""),
                    compact({{"charger_id", r["charger_id"]},
                             {"work_item_id", r.value("_order_item")},
                             {"base_revision", r["revision"]},
                             {"checklist_version", r["template"].toObject()["version"]},
                             {"frozen_history", !correction && historicalForm(r)},
                             {"load_test_connectors", r["template"].toObject()["load_test_connectors"]},
                             {"status", "closed"},
                             {"payload", r["payload"]}}),
                    [this, index, r](QByteArray data) mutable {
                        const auto saved = QJsonDocument::fromJson(data).object();
                        if (!validRemoteReport(saved, r["id"].toString()) || saved["status"] != "closed" ||
                            saved["charger_id"] != r["charger_id"] || saved["revision"].toInt() != r["revision"].toInt() + 1) {
                            syncFailed(0, "Resposta inválida ao concluir.");
                            return;
                        }
                        for (const auto &key : {"revision", "snapshot", "template", "started", "finished", "updated"})
                            if (saved.contains(key)) r[key] = saved[key];
                        r["work_item_id"] = saved.value("work_item_id");
                        if (saved.contains("station_update")) r["station_update"] = saved["station_update"];
                        if (saved["correction"].toObject()["state"] == "committed")
                            for (const auto &key : {"owner_id", "technician", "correction"}) r[key] = saved[key];
                        if (mergeSync(r, true, saved["photos"]))
                        {
                            if (saved["correction"].toObject()["state"] == "committed")
                                receiveReplacement(saved["correction"].toObject()["source_id"].toString(), r["id"].toString());
                            syncNext(index + 1);
                        }
                    });
    } else if (mergeSync(r, true))
        syncNext(index + 1);
}

// Use the local catalogue for 15 minutes unless explicitly forced.
// Station revisions are UTC ISO timestamps from the server. Reconcile racing
// responses before updating the membership projections and the offline station list.
QJsonArray Lem::currentPcveRows(QJsonArray rows) {
    // Clean live catalogue rows from older servers and offline caches only.
    // Closed report snapshots and pending report payloads are separate data.
    static const QSet<QString> obsolete = {"location", "localização", "localizacao", "local",
        "nome do local", "site name", "localização / nome do local", "localizacao / nome do local",
        "site id", "id do site", "notas", "contract notes"};
    for (qsizetype i = 0; i < rows.size(); ++i) {
        auto row = rows.at(i).toObject();
        auto details = row["details"].toObject();
        const auto previous = details;
        details.remove("source");
        for (const auto &key : details.keys()) {
            QString name = key.startsWith("extra.") ? key.mid(6) : key;
            if (obsolete.contains(name.replace('_', ' ').simplified().toLower())) details.remove(key);
        }
        details = StationPower::normalized(details);
        if (details != previous) {
            row["details"] = details;
            rows[i] = row;
        }
    }
    return rows;
}

void Lem::applyStationRecords(const QJsonArray &incoming, bool complete, QJsonArray *memberships) {
    const auto records = currentPcveRows(incoming);
    if (memberships) *memberships = currentPcveRows(*memberships);
    const auto canonical = [](const QJsonObject &row) -> QJsonObject {
        return {{"id", row["station_id"]}, {"external_id", row["external_id"]},
                {"details", row["details"]}, {"updated", row["station_updated"]}};
    };
    QHash<QString, QJsonObject> latest;
    for (const auto &value : records) {
        const auto row = value.toObject();
        const auto id = row["id"].toString();
        if (!id.isEmpty() && !row["updated"].toString().isEmpty() && row["details"].isObject())
            latest.insert(id, row);
    }
    if (!latest.isEmpty()) {
        const auto keepNewer = [this, &latest](const QJsonObject &row) {
            const auto id = row["id"].toString();
            auto current = latest.find(id);
            if (current == latest.end() || !row["details"].isObject()) return;
            const auto revision = row["updated"].toString();
            const auto received = current->value("updated").toString();
            if (revision > received || (revision == received && hasPendingStationClosure(id)))
                current.value() = row;
        };
        for (const auto &value : m_stations) keepNewer(value.toObject());
        for (const auto &value : m_chargers) keepNewer(canonical(value.toObject()));
        for (const auto &catalogue : std::as_const(m_catalogues))
            for (const auto &value : catalogue.toArray()) keepNewer(canonical(value.toObject()));
        // A local closure updates the order and membership details before the
        // server issues a new station timestamp. Keep those corrections when
        // an in-flight listing still has the same timestamp.
        for (const auto &order : m_orders)
            for (const auto &entry : order.toObject()["items"].toArray())
                keepNewer(canonical(entry.toObject()));

        const auto patchRow = [&latest](QJsonObject &row) {
            const auto station = latest.constFind(row.value("station_id").toString());
            if (station == latest.cend() ||
                row.value("station_updated").toString() > station->value("updated").toString()) return;
            row["external_id"] = station->value("external_id");
            row["details"] = station->value("details");
            row["station_updated"] = station->value("updated");
        };
        const auto patchMemberships = [&patchRow](QJsonArray &rows) {
            for (qsizetype i = 0; i < rows.size(); ++i) {
                auto row = rows.at(i).toObject();
                patchRow(row);
                rows[i] = row;
            }
        };
        patchMemberships(m_chargers);
        for (const auto &id : m_catalogues.keys()) {
            auto rows = m_catalogues[id].toArray();
            patchMemberships(rows);
            m_catalogues[id] = rows;
        }
        if (memberships) patchMemberships(*memberships);
        updateWorkOrderStations(patchRow);
    }

    // Only a complete GET can establish visibility of new IDs or remove old ones.
    auto stations = complete ? records : m_stations;
    for (qsizetype i = 0; i < stations.size(); ++i) {
        const auto station = latest.constFind(stations.at(i).toObject()["id"].toString());
        if (station != latest.cend()) stations[i] = station.value();
    }
    m_stations = stations;
}

// Validate the whole listing before acting on even the first removal marker.
// Optional fields were absent on older servers. An empty array is authoritative.
static bool validMembershipCatalogue(const QJsonDocument &document, const QString &contractId) {
    if (!document.isArray()) return false;
    QSet<QString> ids;
    for (const auto &entry : document.array()) {
        const auto row = entry.toObject();
        const auto id = row["id"].toString();
        if (id.isEmpty() || ids.contains(id) || row["external_id"].toString().isEmpty()
            || !row["details"].isObject() || !row["reports"].isArray()
            || (row.contains("contract_id") && row["contract_id"] != contractId)
            || (row.contains("deleted_reports") && !row["deleted_reports"].isArray())
            || (row.contains("report_replacements") && !row["report_replacements"].isObject()))
            return false;
        ids.insert(id);
        if ((row.contains("notes_revision") || row.contains("contract_notes"))
            && (row["notes_revision"].toInt(-1) < 0 || !row["contract_notes"].isString())) return false;
        for (const auto &summary : row["reports"].toArray())
            if (summary.toObject()["id"].toString().isEmpty()) return false;
        for (const auto &removed : row["deleted_reports"].toArray())
            if (removed.toString().isEmpty()) return false;
        const auto replacements = row["report_replacements"].toObject();
        for (auto it = replacements.begin(); it != replacements.end(); ++it)
            if (it.key().isEmpty() || it.value().toString().isEmpty()) return false;
    }
    return true;
}

// Server deletion markers remove stale local copies before installing fresh summaries.
void Lem::refreshCatalogue(QString id, bool force) {
    if (id.isEmpty() || m_token.isEmpty() || m_catalogueLoading)
        return;
    const auto last = m_catalogueTimes[id].toDouble();
    if (!force && m_catalogues.contains(id) && QDateTime::currentSecsSinceEpoch() - last < 15 * 60)
        return;
    // Some normal callers open an authorised membership before their first
    // contracts listing arrives. A known or refreshing scope can revoke it.
    const bool hadContractScope = m_refreshing || !m_contracts.isEmpty();
    m_catalogueLoading = true;
    m_refreshing = true;
    emit changed();
    const auto failed = [this, id](int, QString) {
        m_catalogueLoading = false;
        m_refreshing = false;
        status("Sem atualização do catálogo; dados locais conservados.");
        if (m_contract != id) refreshCatalogue(m_contract);
        scheduleSync(3000);
    };
    request(
        "GET", "/api/contracts/" + id + "/chargers", {},
        [this, id, failed, hadContractScope](QByteArray data) {
            const auto document = QJsonDocument::fromJson(data);
            if (!validMembershipCatalogue(document, id)) {
                failed(0, {});
                return;
            }
            auto rows = document.array();
            QJsonObject contract;
            for (const auto &entry : m_contracts)
                if (entry.toObject()["id"] == id) contract = entry.toObject();
            if (contract.isEmpty() && (hadContractScope || !m_contracts.isEmpty())) { failed(0, {}); return; }
            if (contract["order_only"].toBool() && contract["order_targets"].isArray()) {
                QSet<QString> allowed;
                for (const auto &target : contract["order_targets"].toArray()) allowed.insert(target.toString());
                for (qsizetype i = rows.size(); i-- > 0;)
                    if (!allowed.contains(rows[i].toObject()["id"].toString())) rows.removeAt(i);
            }
            // A catalogue GET can race a single-ID read or a confirmed notes edit.
            // Retain the newer notes without masking report/PCVE catalogue updates.
            auto history = m_historicalNotes.value(id).toObject();
            QHash<QString, QJsonObject> previousNotes;
            for (const auto &entry : m_catalogues.value(id).toArray()) {
                const auto row = entry.toObject();
                if (row.contains("notes_revision")) previousNotes.insert(row["id"].toString(), row);
            }
            for (qsizetype i = 0; i < rows.size(); ++i) {
                auto row = rows[i].toObject();
                const auto membership = row["id"].toString();
                auto old = previousNotes.take(membership);
                if (!row.contains("notes_revision")) {
                    retainContractNote(history, old);
                    continue;
                }
                const auto archived = history.take(membership).toObject();
                if (archived["notes_revision"].toInt(-1) > old["notes_revision"].toInt(-1)) old = archived;
                if (old["notes_revision"].toInt(-1) > row["notes_revision"].toInt()) {
                    row["contract_notes"] = old["contract_notes"];
                    row["notes_revision"] = old["notes_revision"];
                    rows[i] = row;
                }
            }
            for (auto row : rows)
                for (auto removed : row.toObject()["deleted_reports"].toArray())
                    if (m_reports.contains(removed.toString()))
                        if (!(row.toObject()["report_replacements"].toObject().contains(removed.toString()) ?
                              receiveReplacement(removed.toString(), row.toObject()["report_replacements"].toObject()[removed.toString()].toString()) :
                              forgetReport(removed.toString(), true))) {
                            m_catalogueLoading = false;
                            m_refreshing = false;
                            emit changed();
                            return;
                        }
            QJsonArray stations;
            for (const auto &value : std::as_const(rows)) {
                const auto row = value.toObject();
                if (!row["station_updated"].toString().isEmpty())
                    stations.append(QJsonObject{{"id", row["station_id"]}, {"external_id", row["external_id"]},
                                                {"details", row["details"]}, {"updated", row["station_updated"]}});
            }
            applyStationRecords(stations, false, &rows);
            // Only departed memberships need separate storage. Active notes
            // already live in the listing that is checkpointed below.
            for (const auto &departed : std::as_const(previousNotes)) retainContractNote(history, departed);
            if (history.isEmpty()) m_historicalNotes.remove(id);
            else m_historicalNotes[id] = history;
            m_catalogues[id] = rows;
            m_catalogueTimes[id] = double(QDateTime::currentSecsSinceEpoch());
            if (m_contract == id)
                m_chargers = rows;
            applyContractPresentations();
            m_catalogueLoading = false;
            m_refreshing = false;
            persist();
            status("Catálogo atualizado. Pode trabalhar sem rede.");
            if (m_contract != id)
                refreshCatalogue(m_contract);
            else if (!m_current.isEmpty() && !m_current["dirty"].toBool() &&
                     m_current["revision"].toInt() > 0 && !m_syncing)
                refreshReport();
            scheduleSync(1500);
        },
        "application/json",
        failed);
}

// Explicit refresh never replaces dirty local work. Conflicts have a separate preview/copy flow.
void Lem::refreshReport() {
    if (m_busy || !m_qveCopyTarget.isEmpty() || attachingFiles() || m_current.isEmpty() || !online())
        return;
    if (m_current["dirty"].toBool()) {
        status("Este report tem alterações locais. Envie-as antes de atualizar do servidor.");
        return;
    }
    if (m_syncing) {
        status("Aguarde o envio em curso para atualizar este report.");
        return;
    }
    const auto id = m_current.value("id").toString();
    m_busy = true;
    emit changed();
    request(
        "GET", "/api/reports/" + id, {},
        [this, id](QByteArray data) {
            auto report = QJsonDocument::fromJson(data).object();
            report["dirty"] = false;
            if (m_current.value("id") != id || m_current.value("dirty").toBool()) { m_busy = false; emit changed(); return; }
            getPhotos(report, id);
        },
        "application/json",
        [this, id](int code, QString message) {
            m_busy = false;
            if (code == 410) {
                const auto replacement = QJsonDocument::fromJson(message.toUtf8()).object()["detail"].toObject()["replacement_id"].toString();
                if (!replacement.isEmpty() ? receiveReplacement(id, replacement) : forgetReport(id, true))
                    status(replacement.isEmpty() ? "Report apagado no servidor; cópia local removida." : "Report substituído por uma correção do administrador.");
            } else
                status("Não foi possível atualizar: " + message);
        });
}

namespace {
QString cachedPhotoPath(const QJsonObject &photo) {
    const QUrl url(photo["path"].toString());
    return url.isLocalFile() ? url.toLocalFile() : url.toString();
}

qint64 cachedPhotoSize(const QJsonObject &photo) {
    const QFileInfo file(cachedPhotoPath(photo));
    const auto expected = photo["size"].toInteger();
    if (!file.isFile() || file.isSymLink() || (expected > 0 && file.size() != expected)) return 0;
    return file.size();
}

bool hasPhotoBytes(const QJsonObject &photo) {
    return cachedPhotoSize(photo) > 0;
}

// Compare bytes off the controller thread. Copies have new IDs and the
// server can return a different order. Preserve duplicate counts as well.
bool completeBackup(const QJsonArray &source, const QJsonArray &backup) {
    if (source.size() != backup.size())
        return false;
    const auto digests = [](const QJsonArray &photos) {
        QList<QByteArray> result;
        for (const auto &entry : photos) {
            const auto photo = entry.toObject();
            QFile file(cachedPhotoPath(photo));
            QCryptographicHash sha(QCryptographicHash::Sha256);
            if (!hasPhotoBytes(photo) || !file.open(QIODevice::ReadOnly) || !sha.addData(&file))
                return QList<QByteArray>{};
            const auto digest = sha.result().toHex();
            const auto expected = photo["digest"].toString();
            if (!expected.isEmpty() && expected.toLatin1() != digest)
                return QList<QByteArray>{};
            result.append(digest);
        }
        std::sort(result.begin(), result.end());
        return result;
    };
    const auto originals = digests(source);
    return originals.size() == source.size() && originals == digests(backup);
}
} // namespace

// Count local, downloadable and unavailable files before starting a complete-report download.
QVariantMap Lem::photoDownloadSummary() const {
    int total = 0, missing = 0, unknown = 0, unavailable = 0;
    qint64 bytes = 0;
    for (auto value : m_current["photos"].toArray()) {
        const auto p = value.toObject();
        ++total;
        if (hasPhotoBytes(p))
            continue;
        if (!p["uploaded"].toBool()) {
            ++unavailable;
            continue;
        }
        ++missing;
        if (p["size"].toDouble() > 0)
            bytes += qint64(p["size"].toDouble());
        else
            ++unknown;
    }
    return {{"total", total},
            {"missing", missing},
            {"bytes", bytes},
            {"unknown", unknown},
            {"unavailable", unavailable}};
}

bool Lem::currentReportDownloadingPhotos() const {
    const auto id = m_current["id"].toString();
    if (id.isEmpty()) return false;
    if (m_photoBatchReport == id) return true;
    for (const auto &entry : m_current["photos"].toArray())
        if (m_downloads.contains(entry.toObject()["id"].toString())) return true;
    return false;
}

// Pin the report for offline use and queue only missing acknowledged photographs.
void Lem::downloadReportPhotos() {
    if (m_current.isEmpty() || m_user.isEmpty())
        return;
    if (downloadingPhotos()) {
        status("Já existe um descarregamento de report em curso.");
        return;
    }
    const auto reportId = m_current.value("id").toString();
    auto report = m_current;
    const auto previousReports = m_reports;
    report["offline_photos"] = true;
    report.remove("_follow_photos_released");
    report["last_access"] = double(QDateTime::currentSecsSinceEpoch());
    m_reports[reportId] = report;
    m_current = report;
    if (!persist()) {
        m_current.remove("offline_photos");
        m_reports = previousReports;
        m_current = previousReports[reportId].toObject();
        emit changed();
        return;
    }
    m_photoBatchQueue.clear();
    m_photoBatchPending.clear();
    for (auto value : report["photos"].toArray()) {
        const auto p = value.toObject();
        if (p["uploaded"].toBool() && !hasPhotoBytes(p)) {
            m_photoBatchQueue.append(p["id"].toString());
            m_photoBatchPending.insert(p["id"].toString());
        }
    }
    if (m_photoBatchQueue.isEmpty()) {
        m_photoBatchState =
            photoDownloadSummary()["unavailable"].toInt() > 0
                ? "Existem fotografias locais em falta que ainda não foram enviadas; não podem ser recuperadas do servidor."
                : "Todas as fotografias disponíveis no dispositivo; report mantido offline.";
        status(m_photoBatchState);
        return;
    }
    if (!online())
        return;
    m_photoBatchReport = reportId;
    m_photoBatchTotal = m_photoBatchQueue.size();
    m_photoBatchDone = 0;
    m_photoBatchFailures = 0;
    m_photoBatchLastError.clear();
    m_photoBatchStopped = false;
    pumpPhotoBatch();
}

// Stop queued work; already active requests are allowed to finish and retain their results.
void Lem::cancelReportPhotoDownloads() {
    if (!downloadingPhotos())
        return;
    m_photoBatchStopped = true;
    for (const auto &id : m_photoBatchQueue)
        m_photoBatchPending.remove(id);
    m_photoBatchQueue.clear();
    pumpPhotoBatch();
}

// Remove the explicit offline pin; normal draft/dirty/current-report safeguards still apply.
void Lem::releaseReportPhotos() {
    const auto id = m_current.value("id").toString();
    if (id.isEmpty() || m_photoBatchReport == id)
        return;
    const auto previous = m_current;
    m_current["offline_photos"] = false;
    m_current["_follow_photos_released"] = true;
    m_reports[id] = m_current;
    if (!persist()) {
        m_current = previous;
        m_reports[id] = previous;
        emit changed();
        return;
    }
    cleanPhotoCache();
    status(
        "Report incluído novamente na limpeza automática de cópias locais. Rascunhos e envios pendentes continuam protegidos.");
}

// Share a bounded four-request limit with individual evidence downloads.
void Lem::pumpPhotoBatch() {
    if (!downloadingPhotos())
        return;
    while (!m_photoBatchStopped && !m_photoBatchQueue.isEmpty() && m_downloads.size() < NetworkSecurity::EvidenceConcurrency) {
        const auto id = m_photoBatchQueue.takeFirst();
        if (!m_photoBatchPending.contains(id) || m_downloads.contains(id))
            continue;
        fetchPhotoForReport(m_photoBatchReport, id);
    }
    const auto reportLabel = m_reports.value(m_photoBatchReport)
                                 .toObject()["snapshot"]
                                 .toObject()["charger"]
                                 .toObject()["external_id"]
                                 .toString(m_photoBatchReport.left(8));
    if (m_photoBatchPending.isEmpty()) {
        const bool saved = persist(); // Final checkpoint includes every completed file.
        bool complete = true;
        for (auto value : m_reports.value(m_photoBatchReport).toObject()["photos"].toArray())
            if (!hasPhotoBytes(value.toObject()))
                complete = false;
        m_photoBatchState =
            (m_photoBatchStopped && m_photoBatchDone < m_photoBatchTotal) || !complete
                ? "Descarregamento interrompido: " + QString::number(m_photoBatchDone) + " / " +
                      QString::number(m_photoBatchTotal) + ". Pode repetir para obter as restantes."
                : "Todas as fotografias descarregadas; report mantido offline.";
        m_photoBatchState += " · " + reportLabel;
        if (!complete && !m_photoBatchLastError.isEmpty()) m_photoBatchState += " · " + m_photoBatchLastError;
        if (!saved) m_photoBatchState += " · Não foi possível guardar o catálogo local.";
        m_photoBatchReport.clear();
        cleanPhotoCache();
        status(m_photoBatchState);
        return;
    }
    m_photoBatchState =
        "Evidências de " + reportLabel + ": " + QString::number(m_photoBatchDone) + " / " +
        QString::number(m_photoBatchTotal) +
        (m_photoBatchStopped ? " · a terminar pedidos em curso" : " · pode continuar a trabalhar");
    emit changed();
}

// Reconcile one batch item and continue or report a resumable partial result.
void Lem::photoDownloadFinished(QString reportId, QString photoId, bool success) {
    if (m_photoBatchReport == reportId && m_photoBatchPending.remove(photoId)) {
        if (success)
            ++m_photoBatchDone;
        else {
            ++m_photoBatchFailures;
            m_photoBatchLastError = m_message;
            // A permanently failed item must not discard the rest of the queue.
        }
    }
    // Queue advancement is deferred so error callbacks cannot recurse through an entire batch.
    QTimer::singleShot(0, this, [this] { pumpPhotoBatch(); });
    QTimer::singleShot(0, this, &Lem::receiveFollowedReports);
    emit changed();
}
void Lem::fetchPhoto(QString photoId) {
    fetchPhotoForReport(m_current.value("id").toString(), photoId);
}

// Capture reportId/photoId in callbacks so navigation cannot attach bytes to another report.
// Check the server digest before atomically publishing the downloaded private file.
void Lem::fetchPhotoForReport(QString reportId, QString photoId) {
    if (m_user.isEmpty() || m_token.isEmpty()) {
        online();
        photoDownloadFinished(reportId, photoId, false);
        return;
    }
    if (!SafeStorage::component(photoId) || !SafeStorage::component(reportId)) {
        status("Identificador remoto inválido; fotografia não descarregada.");
        photoDownloadFinished(reportId, photoId, false);
        return;
    }
    if (m_downloads.contains(photoId))
        return;
    QJsonObject photo;
    for (auto value : m_reports.value(reportId).toObject()["photos"].toArray())
        if (value.toObject()["id"].toString() == photoId)
            photo = value.toObject();
    if (photo.isEmpty() || !photo["uploaded"].toBool()) {
        photoDownloadFinished(reportId, photoId, false);
        return;
    }
    if (m_downloads.size() >= NetworkSecurity::EvidenceConcurrency) {
        status("Já existem quatro evidências a descarregar. Aguarde antes de pedir outra.");
        return;
    }
    const QString path = SafeStorage::photoPath(cacheDir(), photoId, photo["mime"].toString());
    QDir().mkpath(cacheDir() + "/photos");
    m_downloads.insert(photoId);
    emit changed();
    requestPhoto(
        "/api/reports/" + reportId + "/photos/" + photoId, path,
        (photo["mime"].toString().startsWith("video/") ? 60LL : 20LL) * 1024 * 1024,
        [this, photoId, reportId, path, photo](QSharedPointer<NetworkSecurity::FileBody> body) {
            m_downloads.remove(photoId);
            if (body->writeFailed) {
                status("Não foi possível guardar a fotografia.");
                photoDownloadFinished(reportId, photoId, false);
                return;
            }
            if (body->received <= 0 || (photo["size"].toDouble() > 0 && body->received != qint64(photo["size"].toDouble())) ||
                !body->matches(photo["digest"].toString())) {
                status("Fotografia inválida; tente descarregar novamente.");
                photoDownloadFinished(reportId, photoId, false);
                return;
            }
            auto report = m_reports.value(reportId).toObject();
            auto photos = report["photos"].toArray();
            int found = -1;
            for (int i = 0; i < photos.size(); ++i)
                if (photos[i].toObject()["id"].toString() == photoId)
                    found = i;
            if (found < 0) {
                photoDownloadFinished(reportId, photoId, false);
                return;
            }
            if (!body->commit()) {
                status("Não foi possível guardar a fotografia.");
                photoDownloadFinished(reportId, photoId, false);
                return;
            }
            auto p = photos[found].toObject();
            p["path"] = QUrl::fromLocalFile(path).toString();
            photos[found] = p;
            report["photos"] = photos;
            report["last_access"] = double(QDateTime::currentSecsSinceEpoch());
            m_reports[reportId] = report;
            if (m_current.value("id").toString() == reportId)
                m_current = report;
            // Avoid rewriting the entire catalogue for every file in a large batch.
            // Files are already atomic; checkpoint each eight successes and at finish.
            if ((m_photoBatchReport != reportId || (m_photoBatchDone + 1) % 8 == 0) && !persist()) {
                photoDownloadFinished(reportId, photoId, false);
                return;
            }
            cleanPhotoCache();
            if (!downloadingPhotos())
                status("Fotografia disponível no dispositivo.");
            photoDownloadFinished(reportId, photoId, true);
        },
        [this, photoId, reportId](int code, QString detail) {
            m_downloads.remove(photoId);
            if (code == 401 || code == 403 || code == 423 || code == 426) cancelReportPhotoDownloads();
            status("Não foi possível descarregar a evidência: " + detail);
            photoDownloadFinished(reportId, photoId, false);
        }, photo["digest"].toString(), {}, 0,
        [this, reportId, batch = m_photoBatchReport == reportId] {
            return !batch || (m_photoBatchReport == reportId && !m_photoBatchStopped);
        });
}

// Manual cleanup evicts only fully acknowledged evidence bytes. Report metadata
// and answers remain available offline and visible without a catalogue refresh.
// Protect unpublished/unsent/conflicted work; never delete gallery originals.
void Lem::clearLocalCopies() {
    if (!storageWritable()) return;
    if (m_user.isEmpty()) {
        status("Não existe uma conta local para limpar.");
        return;
    }
    if (switchingBlocked()) {
        status("Aguarde as transferências antes de limpar as cópias locais.");
        return;
    }
    if (!flushEdits())
        return;
    const auto previousReports = m_reports, previousCurrent = m_current;
    int cleared = 0, kept = 0;
    QSet<QString> protectedPaths;
    for (const auto &id : m_reports.keys()) {
        const auto r = m_reports[id].toObject();
        bool uploaded = true;
        for (auto p : r["photos"].toArray())
            if (!p.toObject()["uploaded"].toBool())
                uploaded = false;
        const auto state = r["status"].toString();
        if ((state == "closed" || state == "draft") && !r["dirty"].toBool() &&
            !r["_conflict"].toBool() && r["deleted_photos"].toArray().isEmpty() &&
            r["revision"].toInt() > 0 && uploaded) {
            auto retained = r;
            auto photos = retained["photos"].toArray();
            for (int index = 0; index < photos.size(); ++index) {
                auto photo = photos[index].toObject();
                photo.remove("path");
                photos[index] = photo;
            }
            retained["photos"] = photos;
            retained["offline_photos"] = false;
            retained["_follow_photos_released"] = true;
            m_reports[id] = retained;
            if (m_current["id"].toString() == id) m_current = retained;
            ++cleared;
        } else {
            ++kept;
            for (auto p : r["photos"].toArray())
                protectedPaths.insert(
                    QFileInfo(localPath(QUrl(p.toObject()["path"].toString()))).absoluteFilePath());
        }
    }
    if (!persist()) {
        m_reports = previousReports;
        m_current = previousCurrent;
        emit changed();
        return;
    }
    // Private, unreferenced images include leftovers from interrupted earlier cleanups.
    int photos = 0, failures = 0;
    qint64 bytes = 0;
    m_photoBytes = 0;
    const QDir folder(cacheDir() + "/photos");
    for (const auto &file : folder.entryInfoList(QDir::Files | QDir::NoSymLinks)) {
        const auto size = file.size();
        if (!protectedPaths.contains(file.absoluteFilePath())) {
            if (QFile::remove(file.absoluteFilePath())) {
                ++photos;
                bytes += size;
                continue;
            }
            ++failures;
        }
        m_photoBytes += size;
    }
    status(
        QString::number(cleared) + " report(s) conservados; " +
        QString::number(photos) + " evidência(s) local(is) sincronizada(s) removida(s) · " +
        QString::number(bytes / 1048576.0, 'f', 1) +
        " MB libertados. " + QString::number(kept) +
        " report(s) com dados por enviar, não publicados ou em conflito conservados integralmente. Respostas e histórico mantidos neste dispositivo e no servidor." +
        (failures ? " Não foi possível remover " + QString::number(failures) +
                        " ficheiro(s); tente novamente."
                  : ""));
}

// Automatic image eviction: oldest eligible images first, using a 256 MiB budget/7-day age.
// Dirty, draft, active and explicitly pinned reports are excluded from automatic eviction.
void Lem::cleanPhotoCache() {
    if (m_localReadError || m_user.isEmpty() || !m_qveCopyTarget.isEmpty() || attachingFiles() || m_syncing || !m_downloads.isEmpty() || downloadingPhotos())
        return;
    constexpr qint64 budget = 256LL * 1024 * 1024, age = 7 * 24 * 60 * 60;
    const auto now = QDateTime::currentSecsSinceEpoch();
    const QDir folder(cacheDir() + "/photos");
    m_photoBytes = 0;
    for (const auto &file : folder.entryInfoList(QDir::Files | QDir::NoSymLinks))
        m_photoBytes += file.size();
    struct Candidate {
        QString report;
        QString photo;
        QString path;
        qint64 size;
        double access;
    };
    QList<Candidate> candidates;
    for (auto it = m_reports.begin(); it != m_reports.end(); ++it) {
        const auto r = it.value().toObject();
        if (r["offline_photos"].toBool() || r["dirty"].toBool() || r["_conflict"].toBool() ||
            r["revision"].toInt() <= 0 || !r["deleted_photos"].toArray().isEmpty() ||
            r["status"].toString() != "closed" || r["id"] == m_current.value("id"))
            continue;
        for (auto value : r["photos"].toArray()) {
            const auto p = value.toObject();
            const QFileInfo file(localPath(QUrl(p["path"].toString())));
            if (!p["uploaded"].toBool() || !file.isFile() || file.isSymLink() ||
                file.canonicalPath() != QFileInfo(folder.path()).canonicalFilePath())
                continue;
            candidates.append({it.key(), p["id"].toString(), file.absoluteFilePath(), file.size(),
                               r["last_access"].toDouble()});
        }
    }
    std::sort(candidates.begin(), candidates.end(),
              [](const Candidate &a, const Candidate &b) { return a.access < b.access; });
    bool changed = false;
    for (const auto &candidate : candidates) {
        if (m_photoBytes <= budget && now - candidate.access < age)
            continue;
        if (!QFile::remove(candidate.path))
            continue;
        m_photoBytes -= candidate.size;
        auto report = m_reports[candidate.report].toObject();
        auto photos = report["photos"].toArray();
        for (int i = 0; i < photos.size(); ++i) {
            auto p = photos[i].toObject();
            if (p["id"].toString() == candidate.photo) {
                p["path"] = "";
                photos[i] = p;
            }
        }
        report["photos"] = photos;
        m_reports[candidate.report] = report;
        changed = true;
    }
    if (changed)
        persist();
    emit this->changed();
}

// The protected local report remains the authoritative local copy. Server previews
// are stored separately, never merged over answers or queued photo deletions.

// Store the server response under _conflict_remote for a read-only comparison.
// The original local payload, photo queue and ownership stay intact.
void Lem::viewServerReport() {
    if (reportActionBlocked() || m_current.isEmpty() || !online())
        return;
    const auto id = m_current.value("id").toString();
    m_busy = true;
    emit changed();
    request("GET", "/api/reports/" + id, {}, [this, id](QByteArray data) {
        if (!m_reports.contains(id)) {
            m_busy = false;
            status("O report já não existe neste dispositivo.");
            return;
        }
        auto r = m_reports.value(id).toObject();
        const auto remote = QJsonDocument::fromJson(data).object();
        if (!validRemoteReport(remote, id)) {
            m_busy = false;
            status("Resposta de report inválida. Os dados locais foram conservados.");
            return;
        }
        r["_conflict_remote"] = remote;
        m_reports[id] = r;
        if (m_current.value("id").toString() == id)
            m_current = r;
        m_busy = false;
        persist();
        status("Versão do servidor consultada; os dados locais foram conservados.");
    });
}

// Ask the server for users eligible for this report, rather than trusting a local user list.
void Lem::loadReportOwners() {
    if (reportActionBlocked() || m_current.isEmpty() || m_user["role"].toString() != "admin" ||
        !online())
        return;
    const auto id = m_current.value("id").toString();
    m_busy = true;
    m_users = {};
    emit changed();
    request("GET", "/api/reports/" + id + "/owners", {}, [this](QByteArray data) {
        m_users = QJsonDocument::fromJson(data).array();
        m_busy = false;
        status("Selecione o novo proprietário; a transferência requer confirmação.");
    });
}

namespace {
const QString reportDateFormat = QStringLiteral("dd/MM/yyyy HH:mm:ss");
}

QString Lem::reportLocalTime(QString instant) const {
    return QDateTime::fromString(instant, Qt::ISODate).toLocalTime().toString(reportDateFormat);
}

void Lem::adminCloseReport(QString id, int revision) {
    submitAdminReportAction(id, revision, "/admin-close", {});
}

void Lem::editClosedTimes(QString id, int revision, QString start, QString end) {
    QJsonObject times;
    // Keep the original offset and sub-second precision of an untouched field.
    const auto parse = [this, &times](const QString &field, const QString &text) {
        const auto original = m_current.value(field).toString();
        if (!original.isEmpty() && reportLocalTime(original) == text) {
            times[field] = original;
            return QDateTime::fromString(original, Qt::ISODate);
        }
        const auto local = QDateTime::fromString(text, reportDateFormat);
        if (!local.isValid() || local.toString(reportDateFormat) != text)
            return QDateTime{};
        times[field] = local.toUTC().toString(Qt::ISODate);
        return local;
    };
    const auto first = parse("started", start.trimmed());
    const auto last = parse("finished", end.trimmed());
    if (!first.isValid() || !last.isValid() || last < first) {
        emit adminReportResult("Verifique as datas e horas. O fim não pode ser anterior ao início.");
        return;
    }
    submitAdminReportAction(id, revision, "/times", times);
}

void Lem::restoreReportRevision(QString reportId, int baseRevision, int number) {
    if (!canReadRevisions() || number < 1) {
        emit adminReportResult("Atualize o report antes de restaurar uma revisão.");
        return;
    }
    submitAdminReportAction(reportId, baseRevision, "/revisions/" + QString::number(number) + "/restore", {});
}

void Lem::submitAdminReportAction(const QString &id, int revision, const QString &action, QJsonObject body) {
    const bool closing = action == "/admin-close";
    const bool editingTimes = action == "/times";
    const auto owner = m_current.value("owner_id").toString();
    if (reportActionBlocked() || m_user.value("role") != "admin" || id.isEmpty() ||
        id != m_current.value("id").toString() || revision < 1 || revision != m_current.value("revision").toInt() ||
        m_current.value("status") != (closing ? "draft" : "closed") ||
        m_current.value("correction").toObject().value("state") == "editing" ||
        m_current.value("dirty").toBool() || m_current.value("_conflict").toBool() || !online()) {
        emit adminReportResult("Atualize o report e confirme que está ligado ao servidor.");
        return;
    }
    m_busy = true;
    emit changed();
    body["base_revision"] = revision;
    request(
        "POST", "/api/reports/" + id + action, compact(body),
        [this, id, revision, owner, closing, editingTimes](QByteArray data) {
            auto report = QJsonDocument::fromJson(data).object();
            const int received = report.value("revision").toInt();
            if (report.value("status") != "closed" || report.value("owner_id").toString() != owner ||
                (received != revision + 1 && (!editingTimes || received != revision)) ||
                m_current.value("revision").toInt() != revision || m_current.value("dirty").toBool() ||
                m_current.value("id").toString() != id || !validRemoteReport(report, id)) {
                m_busy = false;
                status("Não foi possível confirmar a operação. Atualize o report.");
                emit adminReportResult(m_message);
                return;
            }
            report["dirty"] = false;
            if (!getPhotos(report, id)) {
                emit adminReportResult(m_message);
                return;
            }
            if (closing)
                status("Report fechado. O técnico manteve a propriedade.");
            else if (editingTimes)
                status("Datas do report guardadas.");
            else
                status("Report restaurado numa nova revisão. O histórico foi conservado.");
            emit adminReportResult({});
        },
        "application/json",
        [this](int code, QString message) {
            m_busy = false;
            const auto detail = QJsonDocument::fromJson(message.toUtf8()).object().value("detail");
            QString reason = detail.isString() ? detail.toString() : detail.toObject().value("message").toString();
            const auto items = detail.toObject().value("items").toArray();
            if (!items.isEmpty())
                reason += " · " + items.first().toString();
            if (reason.isEmpty())
                reason = code == 404 ? "Atualize o servidor e o report." : "Verifique a ligação e atualize o report.";
            status(reason);
            emit adminReportResult(reason);
        });
}

// Require a clean server-backed draft and submit the exact revision being transferred.
void Lem::transferReport(QString ownerId) {
    if (reportActionBlocked() || m_current.isEmpty() || m_user["role"].toString() != "admin" ||
        m_current["status"].toString() != "draft" || !online())
        return;
    if (m_current["dirty"].toBool() || m_current["_conflict"].toBool()) {
        status(
            "Não é possível transferir sobre alterações locais. Preserve-as como novo rascunho e abra a versão atual do report.");
        return;
    }
    const auto id = m_current.value("id").toString();
    m_busy = true;
    emit changed();
    request(
        "POST", "/api/reports/" + id + "/owner",
        compact({{"owner_id", ownerId}, {"base_revision", m_current["revision"]}}),
        [this, id](QByteArray data) {
            auto r = QJsonDocument::fromJson(data).object();
            r["dirty"] = false;
            if (!getPhotos(r, id)) return;
            status("Propriedade transferida. Só o novo proprietário pode editar ou concluir.");
        },
        "application/json",
        [this](int, QString message) {
            m_busy = false;
            status("Transferência não efetuada: " + message +
                   ". Atualize o report antes de tentar novamente.");
        });
}

// Create an independent draft only when EVERY source photograph is available locally.
// Copy files off the UI thread, assign fresh report/photo UUIDs, then checkpoint both
// the new report and the original report reference; roll back memory/files on failure.
void Lem::copyLocalReport() {
    if (reportActionBlocked() || m_current.isEmpty() || m_user.isEmpty())
        return;
    const auto source = m_current;
    const auto missingHistory = EvidenceMedia::pendingHistoryError(source);
    if (!missingHistory.isEmpty()) {
        status(missingHistory);
        return;
    }
    const auto sourceId = source.value("id").toString();
    const auto summary = photoDownloadSummary();
    if (summary["unavailable"].toInt()) {
        status(
            "Há fotografias locais em falta. A cópia não foi criada; recupere os ficheiros primeiro. O original foi conservado.");
        return;
    }
    if (summary["missing"].toInt()) {
        status(
            "Descarregue todas as fotografias antes de criar a cópia. O original e as alterações locais foram conservados.");
        return;
    }
    auto copy = source;
    const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto date = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    for (const auto &key : copy.keys())
        if (key.startsWith('_'))
            copy.remove(key);
    clearSourceVisit(copy);
    copy.remove("finished");
    copy.remove("last_sync");
    copy.remove("updated");
    copy.remove("deleted_photos");
    copy.remove("correction");
    copy["id"] = id;
    copy["owner_id"] = m_user["id"];
    copy["technician"] = m_user["name"];
    copy["revision"] = 0;
    copy["status"] = "draft";
    // The marker belongs to the old UUID's unfinished historical upload, never
    // to a new independent draft created to preserve work after a conflict.
    auto copySchema = copy["template"].toObject();
    copySchema.remove("frozen_upload");
    copy["template"] = copySchema;
    copy["dirty"] = true;
    copy["started"] = date;
    copy["last_access"] = double(QDateTime::currentSecsSinceEpoch());
    auto payload = copy["payload"].toObject();
    payload["started"] = date;
    payload.remove("finished");
    payload["source_report_id"] = sourceId;
    copy["payload"] = payload;
    copy = Checklist::correctedDraft(copy);
    payload = copy["payload"].toObject();
    QJsonArray photos;
    QJsonObject copiedPhotoIds;
    QList<QPair<QString, QString>> files;
    for (auto value : copy["photos"].toArray()) {
        auto p = value.toObject();
        const auto pid = QUuid::createUuid().toString(QUuid::WithoutBraces);
        auto mime = p["mime"].toString();
        if (mime.isEmpty()) mime = QFileInfo(localPath(QUrl(p["path"].toString()))).suffix().toLower() == "png" ? "image/png" : "image/jpeg";
        const auto target = SafeStorage::photoPath(cacheDir(), pid, mime);
        const auto ext = "." + QFileInfo(target).suffix();
        p["mime"] = mime;
        p["filename"] = pid + ext;
        files.append({localPath(QUrl(p["path"].toString())), target});
        copiedPhotoIds[p["id"].toString()] = pid;
        p["id"] = pid;
        p["path"] = QUrl::fromLocalFile(target).toString();
        p["uploaded"] = false;
        p.remove("digest");
        p.remove("_replaces_photo_ids");
        photos.append(p);
    }
    for (const auto &field : {"signatures", "legacy_signatures"}) {
        auto signatures = payload.value(field).toObject();
        for (const auto &key : signatures.keys()) {
            auto signature = signatures[key].toObject();
            const auto oldId = signature["photo_id"].toString();
            bool validSource = false;
            for (auto value : source["photos"].toArray()) {
                const auto photo = value.toObject();
                // Historical signatures moved to ANT checkpoints during migration;
                // their old question key no longer identifies the evidence group.
                if (photo["id"] == oldId && photo["mime"] == "image/png" &&
                    (QString(field) == "legacy_signatures" || photo["checkpoint"] == key))
                    validSource = true;
            }
            if (!validSource || !copiedPhotoIds.contains(oldId)) {
                status("A assinatura referencia uma fotografia em falta ou inválida. A cópia não foi criada; o original foi conservado.");
                return;
            }
            signature["photo_id"] = copiedPhotoIds[oldId];
            signatures[key] = signature;
        }
        if (payload.contains(field)) payload[field] = signatures;
    }
    // Manifest IDs belong to the source report. Rebind only files actually
    // present in the verified backup; never make a missing attachment vanish.
    auto form = copy.value("template").toObject();
    for (const auto field : {"pending_v10_media", "pending_v10_media_sizes"}) {
        const auto pending = form.value(field).toObject();
        if (pending.isEmpty()) continue;
        QJsonObject remapped;
        for (auto it = pending.constBegin(); it != pending.constEnd(); ++it) {
            if (!copiedPhotoIds.contains(it.key())) {
                status("Faltam fotografias dos registos anteriores. A cópia não foi criada e o original foi conservado.");
                return;
            }
            remapped[copiedPhotoIds.value(it.key()).toString()] = it.value();
        }
        form[field] = remapped;
    }
    copy["template"] = form;
    copy["payload"] = payload;
    copy["photos"] = photos;
    m_busy = true;
    status("A criar uma cópia independente com todas as fotografias…");
    auto watcher = new QFutureWatcher<bool>(this);
    connect(
        watcher, &QFutureWatcher<bool>::finished, this, [this, watcher, copy, files, id, sourceId] {
            const bool ok = watcher->result();
            watcher->deleteLater();
            const auto previousReports = m_reports;
            const auto previousCurrent = m_current;
            bool saved = false;
            if (ok) {
                auto original = m_reports[sourceId].toObject();
                original["_conflict_copy_id"] = id;
                original["_conflict_copy_seq"] = original["_edit_seq"].toDouble();
                m_reports[sourceId] = original;
                m_reports[id] = copy;
                m_current = copy;
                saved = persist();
            }
            if (!saved) {
                m_reports = previousReports;
                m_current = previousCurrent;
                for (const auto &f : files)
                    QFile::remove(f.second);
                m_busy = false;
                status("Não foi possível guardar a cópia; o report original foi conservado.");
                return;
            }
            for (const auto &f : files)
                m_photoBytes += QFileInfo(f.second).size();
            m_template = copy["template"].toObject();
            m_busy = false;
            status(
                "Novo rascunho criado com respostas e fotografias. A cópia original foi conservada.");
            scheduleSync();
        });
    watcher->setFuture(QtConcurrent::run(&m_editPool, [files, originals = source["photos"].toArray(), photos] {
        for (const auto &f : files)
            if (!QFile::copy(f.first, f.second))
                return false;
        return completeBackup(originals, photos);
    }));
}

// Replace the local view only after checking an independent, complete, unedited backup.
// Fetch the current server version again instead of trusting an older comparison snapshot.
void Lem::useServerReport() {
    if (reportActionBlocked() || m_current.isEmpty() || !online())
        return;
    const auto copyId = m_current["_conflict_copy_id"].toString();
    if (copyId.isEmpty() || !m_reports.contains(copyId)) {
        status(
            "Crie primeiro uma cópia independente para preservar as alterações e fotografias locais.");
        return;
    }
    const auto backup = m_reports[copyId].toObject();
    if (m_current["_conflict_copy_seq"].toDouble() != m_current["_edit_seq"].toDouble() ||
        backup["_edit_seq"].toDouble() != 0) {
        status(
            "A cópia ou o original foi alterado entretanto. Crie outra cópia antes de abrir a versão do servidor.");
        return;
    }
    const auto id = m_current.value("id").toString();
    m_busy = true;
    emit changed();
    auto watcher = new QFutureWatcher<bool>(this);
    connect(watcher, &QFutureWatcher<bool>::finished, this, [this, watcher, id] {
        const auto verified = watcher->result();
        watcher->deleteLater();
        if (!verified) {
            m_busy = false;
            status("A cópia tem fotografias em falta. Crie outra cópia completa antes de continuar.");
            return;
        }
        // A parallel request can expire the session during a large file check.
        if (!authenticated()) {
            m_busy = false;
            online();
            emit changed();
            return;
        }
        request("GET", "/api/reports/" + id, {}, [this, id](QByteArray data) {
            auto r = QJsonDocument::fromJson(data).object();
            r["dirty"] = false;
            if (!getPhotos(r, id)) return;
            status(
                "Versão atual do servidor aberta. As alterações anteriores estão no novo rascunho criado como cópia.");
        });
    });
    // The user may have restarted after a partial restore of the copy.
    watcher->setFuture(QtConcurrent::run(&m_editPool, completeBackup,
        m_current["photos"].toArray(), backup["photos"].toArray()));
}
