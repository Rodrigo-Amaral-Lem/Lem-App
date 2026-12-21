// SPDX-License-Identifier: GPL-3.0-only
// Part of LEM. See the accompanying LICENSE for license terms and warranty disclaimer.

#pragma once
#include "QuestionIdentity.h"
#include <QByteArray>
#include <QBuffer>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImageReader>
#include <QUrl>
#include <QVariantMap>
#include <QtEndian>
#include <cmath>

namespace EvidenceMedia {
// QImageReader can synthesize an end marker for a truncated JPEG. Walk past
// the length-delimited segments (including Exif thumbnails) to the real EOI.
inline bool completeJpeg(QByteArrayView bytes) {
    if (!bytes.startsWith(QByteArrayView("\xff\xd8", 2))) return false;
    qsizetype offset = 2;
    bool scan = false;
    while (offset < bytes.size()) {
        if (scan) {
            offset = bytes.indexOf(char(0xff), offset);
            if (offset < 0) return false;
        }
        if (quint8(bytes[offset]) != 0xff) return false;
        while (offset < bytes.size() && quint8(bytes[offset]) == 0xff) ++offset;
        if (offset == bytes.size()) return false;
        const auto marker = quint8(bytes[offset++]);
        if (marker == 0xd9) return scan;
        if (scan && (marker == 0 || (marker >= 0xd0 && marker <= 0xd7))) continue;
        if (offset + 2 > bytes.size()) return false;
        const auto length = qFromBigEndian<quint16>(bytes.data() + offset);
        if (length < 2 || length > bytes.size() - offset) return false;
        offset += length;
        scan = marker == 0xda;
    }
    return false;
}

inline bool completePng(QByteArrayView bytes, bool checkEndChecksum = true) {
    qsizetype offset = 8; // The reader has already identified the PNG signature.
    while (offset + 12 <= bytes.size()) {
        const auto length = qFromBigEndian<quint32>(bytes.data() + offset);
        if (length > quint64(bytes.size() - offset - 12)) return false;
        if (bytes.sliced(offset + 4, 4) == "IEND") {
            // An empty IEND has a fixed CRC. Qt can still decode all the
            // pixels when this last part of the transfer is damaged.
            constexpr quint32 endChecksum = 0xae426082;
            return length == 0 && (!checkEndChecksum ||
                qFromBigEndian<quint32>(bytes.data() + offset + 8) == endChecksum);
        }
        offset += qsizetype(length) + 12;
    }
    return false;
}

// A draft can reach a second device before the original device has uploaded
// every archived file. Those IDs are absent from photos until the upload, but
// the originating device can still use its own complete copy while offline.
inline QVariantMap pendingHistoryIssues(const QJsonObject &report) {
    QVariantMap issues;
    const auto schema = report.value("template").toObject();
    const auto pending = schema.value("pending_v10_media").toObject();
    if (pending.isEmpty()) return {};

    const auto sizes = schema.value("pending_v10_media_sizes").toObject();
    const auto history = QuestionIdentity::historicalKeys(schema);
    QHash<QString, QJsonObject> photos;
    for (const auto &entry : report.value("photos").toArray()) {
        const auto photo = entry.toObject();
        photos.insert(photo.value("id").toString(), photo);
    }
    for (auto it = pending.constBegin(); it != pending.constEnd(); ++it) {
        const auto key = it.value().toString();
        const auto photo = photos.value(it.key());
        const auto path = QUrl(photo.value("path").toString()).toLocalFile();
        const QFileInfo info(path);
        QFile file(path);
        const auto recorded = photo.value("size").toInteger();
        const auto declared = sizes.value(it.key());
        if (!history.contains(key) || photo.value("checkpoint") != key ||
            !info.isFile() || info.isSymLink() || !file.open(QIODevice::ReadOnly) || file.size() <= 0 ||
            (recorded > 0 && file.size() != recorded) ||
            (!declared.isUndefined() && file.size() != declared.toInteger())) {
            issues.insert(key, QStringLiteral("A evidência de %1 está em falta ou incompleta neste dispositivo. "
                                               "Sincronize o dispositivo de origem e atualize o report.")
                                   .arg(QuestionIdentity::displayCode(schema, key)));
        }
    }
    return issues;
}

inline QString pendingHistoryError(const QJsonObject &report) {
    const auto issues = pendingHistoryIssues(report);
    return issues.isEmpty() ? QString{} : issues.first().toString();
}

enum class PhotoUse { Review, Edit, Submit };

// Decode the same bytes we verified. Qt can recover a preview from a partial
// transfer, but saving that preview would replace the original evidence.
inline QImage readStoredPhoto(const QString &path, const QString &mime, PhotoUse use,
                              qint64 expectedSize = 0, const QString &digest = {}) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    constexpr qint64 limit = 20 * 1024 * 1024;
    const auto length = file.size();
    if (length <= 0 || length > limit || (expectedSize > 0 && length != expectedSize)) return {};
    auto bytes = file.read(length + 1);
    if (file.error() != QFile::NoError || bytes.size() != length) return {};
    if (!digest.isEmpty() && QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex() != digest.toLatin1())
        return {};

    QBuffer input(&bytes);
    if (!input.open(QIODevice::ReadOnly)) return {};
    QImageReader reader(&input);
    reader.setAutoTransform(use == PhotoUse::Edit);
    const auto size = reader.size();
    if (!size.isValid() || qint64(size.width()) * size.height() > 40000000) return {};
    if (mime == "image/jpeg" && (reader.format() != "jpeg" || !completeJpeg(bytes))) return {};
    // Keep previously accepted PNGs readable in historical reports.
    if (mime == "image/png" && (reader.format() != "png" || !completePng(bytes, use != PhotoUse::Review))) return {};
    return reader.read();
}

inline bool readableStoredPhoto(const QString &path, const QString &mime) {
    return !readStoredPhoto(path, mime, PhotoUse::Review).isNull();
}

// Read ISO BMFF movie duration before attachment, also while offline. Do not trust
// the filename or the camera's duration/size hints. Server validates codec/streams.
inline QString videoMime(const QByteArray &bytes) {
    if (bytes.size() < 16 || bytes.mid(4, 4) != "ftyp") return {};
    return bytes.mid(8, 3) == "3gp" || bytes.mid(8, 3) == "3g2"
        ? QStringLiteral("video/3gpp") : QStringLiteral("video/mp4");
}
inline bool durationValid(const QByteArray &b) {
    auto u32 = [&](qint64 p) { return qFromBigEndian<quint32>(b.constData() + p); };
    auto u64 = [&](qint64 p) { return qFromBigEndian<quint64>(b.constData() + p); };
    qint64 pos = 0, end = b.size();
    bool inMovie = false;
    for (int boxes = 0; boxes < 10000 && pos + 8 <= end; ++boxes) {
        quint64 length = u32(pos); qint64 header = 8;
        if (length == 1) { if (pos + 16 > end) return false; length = u64(pos + 8); header = 16; }
        if (length == 0) length = end - pos;
        if (length < quint64(header) || length > quint64(end - pos)) return false;
        const auto type = b.mid(pos + 4, 4);
        if (type == "moov" && !inMovie) { end = pos + qint64(length); pos += header; inMovie = true; continue; }
        if (type == "mvhd" && inMovie) {
            const qint64 p = pos + header;
            if (p + 20 > pos + qint64(length)) return false;
            const bool v1 = b[p] == 1;
            if (b[p] != 0 && !v1) return false;
            if (v1 && p + 32 > pos + qint64(length)) return false;
            const auto scale = u32(p + (v1 ? 20 : 12));
            const auto ticks = v1 ? u64(p + 24) : quint64(u32(p + 16));
            const double seconds = scale ? double(ticks) / scale : 0;
            return std::isfinite(seconds) && seconds > 0 && seconds <= 120.5;
        }
        pos += qint64(length);
    }
    return false;
}

// A confirmed remote original can be absent from this device. Local-only
// media must still pass the same checks as at attachment, including videos.
inline QString localOriginalIssue(const QJsonObject &photo) {
    if (photo.value("uploaded").toBool()) return {};
    const auto path = QUrl(photo.value("path").toString()).toLocalFile();
    const auto mime = photo.value("mime").toString();
    const auto expected = photo.value("size").toInteger();
    const auto digest = photo.value("digest").toString();
    const QFileInfo info(path);
    const bool regularFile = !path.isEmpty() && info.isFile() && !info.isSymLink();
    if (mime == "image/jpeg" || mime == "image/png") {
        if (regularFile && !readStoredPhoto(path, mime, PhotoUse::Submit, expected, digest).isNull())
            return {};
        return QStringLiteral("Substitua a fotografia em falta ou incompleta pelo original.");
    }
    if (mime != "video/mp4" && mime != "video/3gpp")
        return QStringLiteral("Tipo de evidência desconhecido. Volte a anexar o original.");

    QFile file(path);
    constexpr qint64 limit = 60 * 1024 * 1024;
    if (regularFile && file.open(QIODevice::ReadOnly)) {
        const auto size = file.size();
        if (size > 0 && size <= limit && (expected <= 0 || size == expected)) {
            const auto bytes = file.read(size + 1);
            if (file.error() == QFile::NoError && bytes.size() == size &&
                videoMime(bytes) == mime && durationValid(bytes) &&
                (digest.isEmpty() || QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex() == digest.toLatin1()))
                return {};
        }
    }
    return QStringLiteral("Substitua o vídeo em falta ou incompleto pelo original.");
}

inline QVariantMap reviewIssues(const QJsonObject &report) {
    auto issues = pendingHistoryIssues(report);
    for (const auto &entry : report.value("photos").toArray()) {
        const auto photo = entry.toObject();
        const auto key = photo.value("checkpoint").toString();
        if (issues.contains(key)) continue;
        const auto issue = localOriginalIssue(photo);
        if (!issue.isEmpty()) issues.insert(key, issue);
    }
    return issues;
}
}
