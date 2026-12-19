// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QString>

namespace QuestionIdentity {
// Existing v10 IDs are permanent storage keys, even when they look like numbers.
// Display codes belong to the saved template and never index answers or media.
inline QString displayCode(const QJsonObject &item) {
    return item.value("display_code").toString(item.value("id").toString());
}

inline QString displayCode(const QJsonObject &schema, const QString &id) {
    for (const auto section : schema.value("sections").toArray()) {
        for (const auto entry : section.toObject().value("items").toArray()) {
            const auto item = entry.toObject();
            if (item.value("id") == id) return displayCode(item);
        }
    }
    return id;
}

// Validate before creating a draft, including the expanded connector rows.
// A duplicate would cause a single answer and photo to satisfy two questions.
inline bool validIdentities(const QJsonObject &schema, QString *error) {
    static const QRegularExpression keyPattern(R"(^[A-Za-z0-9_-]+(?:\.[A-Za-z0-9_-]+)*\z)");
    QSet<QString> ids, codes;
    for (const auto section : schema.value("sections").toArray()) {
        for (const auto entry : section.toObject().value("items").toArray()) {
            const auto item = entry.toObject();
            const auto key = item.value("id").toString();
            const auto code = item.value("display_code").toString(key);
            if (key.size() > 30 || !keyPattern.match(key).hasMatch() || ids.contains(key)) {
                *error = QStringLiteral("Identificador de pergunta inválido ou repetido");
                return false;
            }
            if ((item.contains("display_code") && !item.value("display_code").isString()) ||
                code.trimmed().isEmpty() || codes.contains(code)) {
                *error = QStringLiteral("Código de pergunta inválido ou repetido");
                return false;
            }
            ids.insert(key);
            codes.insert(code);
        }
    }
    return true;
}

// An archive entry retains the original ID. Membership is structural so
// pre-existing ANT records also remain protected without rewriting them.
inline QSet<QString> historicalKeys(const QJsonObject &schema) {
    QSet<QString> keys;
    for (const auto section : schema.value("sections").toArray()) {
        if (section.toObject().value("id") != "ANT") continue;
        for (const auto row : section.toObject().value("items").toArray())
            keys.insert(row.toObject().value("id").toString());
    }
    return keys;
}

inline QJsonObject activeAnswers(const QJsonObject &schema, QJsonObject answers) {
    for (const auto &key : historicalKeys(schema)) answers.remove(key);
    return answers;
}

inline QString copyGroup(const QJsonObject &item, int version) {
    if (item.value("archived").toBool()) return {};
    // MAN.18 was the earth reading on v6/v7. MAN.20 then meant tightening.
    if (version < 8 && item.value("id") == "MAN.20") return {};
    if ((version == 6 || version == 7) && item.value("id") == "MAN.18")
        return QStringLiteral("MAN");
    if (item.contains("copy_group") || item.contains("display_code"))
        return item.value("copy_group").toString();

    // Only old templates encoded group membership in their question IDs.
    const auto id = item.value("id").toString();
    if (id.startsWith("QVE.")) return QStringLiteral("QVE");
    static const QRegularExpression measurement(R"(^MAN\.(0[4-9]|10|20)$)");
    if (measurement.match(id).hasMatch()) return QStringLiteral("MAN");
    return {};
}

inline QSet<QString> copyKeys(const QJsonObject &schema, const QString &group) {
    QSet<QString> keys;
    const int version = schema.value("version").toInt();
    for (const auto section : schema.value("sections").toArray()) {
        if (section.toObject().value("id") == "ANT") continue;
        for (const auto entry : section.toObject().value("items").toArray()) {
            const auto item = entry.toObject();
            if (copyGroup(item, version) != group) continue;
            const auto key = item.value("id").toString();
            // Compare source and target by meaning after the local copy remap.
            if ((version == 6 || version == 7) && key == "MAN.18")
                keys.insert(QStringLiteral("MAN.20"));
            else
                keys.insert(key);
        }
    }
    return keys;
}

// Upgrade metadata only after the last historical remap. A legacy MAN.12 can
// still mean measured current until the v7 -> v8 step has finished.
inline QJsonObject withDisplayCodes(QJsonObject schema) {
    if (schema.value("version").toInt() != 10) return schema;
    auto sections = schema.value("sections").toArray();
    bool changed = false;
    for (qsizetype i = 0; i < sections.size(); ++i) {
        auto section = sections[i].toObject();
        auto items = section.value("items").toArray();
        bool updated = false;
        for (qsizetype j = 0; j < items.size(); ++j) {
            auto item = items[j].toObject();
            if (item.contains("display_code")) continue;
            const auto group = copyGroup(item, 10);
            const auto key = item.value("id").toString();
            if (section.value("id") != "ANT" && !item.contains("na_notes_default") &&
                (key == "MAN.16" || key == "MAN.17" || key == "MAN.18" || key == "MAN.19"))
                item["na_notes_default"] = QStringLiteral("Não realizado");
            if (!group.isEmpty()) item["copy_group"] = group;
            item["display_code"] = item.value("id");
            items[j] = item;
            updated = true;
        }
        if (updated) {
            section["items"] = items;
            sections[i] = section;
            changed = true;
        }
    }
    if (changed) schema["sections"] = sections;
    return schema;
}
} // namespace QuestionIdentity
