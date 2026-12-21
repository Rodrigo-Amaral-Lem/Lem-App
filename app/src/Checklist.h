// SPDX-License-Identifier: GPL-3.0-only
// Part of LEM. See the accompanying LICENSE for license terms and warranty disclaimer.

#pragma once
#include <algorithm>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QRegularExpression>
#include <QMap>
#include <QSet>
#include "MaintenanceMigration.h"
#include "QuestionIdentity.h"

// Correct display wording without rewriting frozen reports.
namespace Checklist {
// Display-only wording for imported/frozen metadata; never rewrite user answers.
inline QString connectorText(QString value) {
    return value.replace(QRegularExpression("\\bMennekes\\s+(?:Type|Tipo)\\s*2\\b",
                         QRegularExpression::CaseInsensitiveOption), "AC Type 2");
}
inline QString paymentNote(QString note) {
    return note == "Sem POS" ? QString("Sem TPM") : note;
}
// Legacy closure read missing optional answers through operator[], inserting null.
// Remove only those placeholders; retain real answers and every required field.
inline QJsonObject withoutNullOptionalAnswers(QJsonObject report) {
    const auto sections = report["template"].toObject()["sections"].toArray();
    MaintenanceMigration::transformPayloads(report, [&sections](QJsonObject payload) {
        auto answers = payload["answers"].toObject();
        bool changed = false;
        for (auto section : sections)
            for (auto entry : section.toObject()["items"].toArray()) {
                const auto item = entry.toObject();
                const auto id = item["id"].toString();
                if (section.toObject()["id"] != "ANT" && item["optional"].toBool() && answers.value(id).isNull()) {
                    answers.remove(id); changed = true;
                }
            }
        if (changed) payload["answers"] = answers;
        return payload;
    });
    return report;
}
inline QString naNotesDefault(const QJsonObject &schema, const QString &key) {
    for (auto section : schema["sections"].toArray())
        for (auto entry : section.toObject()["items"].toArray()) {
            const auto item = entry.toObject();
            if (item["id"] == key) {
                const auto note = item["na_notes_default"].toString();
                // Older saved templates predate the isolation-test suggestion.
                // Only apply it on a fresh N/A selection, never on report load.
                if (note.isEmpty() && schema["version"].toInt() >= 8 &&
                    (key == "MAN.16" || key == "MAN.17" || key == "MAN.18" || key == "MAN.19"))
                    return QStringLiteral("Não realizado");
                return key == "EST.15" ? paymentNote(note) : note;
            }
        }
    return {};
}

// Commissioning keeps the complete v10 question set under the v11 protocol.
// Existing drafts use their frozen connector list and labels, never today's catalogue.
inline bool commissioning(const QJsonObject &report) {
    return report.value("snapshot").toObject().value("intervention").toObject().value("kind") == "commissioning";
}

inline bool retiredInV11(const QString &key) {
    return key == "EST.06" || key == "CARG.05";
}

inline QJsonObject v11Template(QJsonObject schema, bool keepCommissioningItems) {
    schema = QuestionIdentity::withDisplayCodes(schema);
    schema["version"] = 11;
    schema["layout_from_versions"] = QJsonArray{10};
    if (keepCommissioningItems) return schema;

    // Retain blank and evidence-only rows as well. Media and pending receipts
    // use the permanent keys and need no remapping when a row moves to ANT.
    QJsonArray sections, history, retired;
    QSet<QString> codes;
    for (const auto group : schema.value("sections").toArray()) {
        auto section = group.toObject();
        QJsonArray active;
        for (const auto entry : section.value("items").toArray()) {
            auto item = entry.toObject();
            const auto code = QuestionIdentity::displayCode(item);
            if (section.value("id") == "ANT") {
                history.append(item);
            } else if (retiredInV11(item.value("id").toString())) {
                item["archived"] = true;
                item["archive_version"] = 10;
                item["original_code"] = code;
                item["original_section"] = section.value("title").toString(section.value("id").toString());
                item.remove("copy_group");
                retired.append(item);
                continue;
            } else {
                active.append(item);
            }
            codes.insert(code);
        }
        if (section.value("id") != "ANT") {
            section["items"] = active;
            sections.append(section);
        }
    }
    int serial = 1;
    for (const auto entry : retired) {
        auto item = entry.toObject();
        QString code;
        do {
            code = QStringLiteral("ANT.%1").arg(serial++, 3, 10, QLatin1Char('0'));
        } while (codes.contains(code));
        item["display_code"] = code;
        history.append(item);
    }
    if (!history.isEmpty())
        sections.append(QJsonObject{{"id", "ANT"}, {"title", QStringLiteral("ANT - Registos anteriores")},
                                    {"items", history}});
    schema["sections"] = sections;
    return schema;
}

inline QJsonObject interventionTemplate(const QJsonObject &current, const QString &kind, QString *error) {
    if (kind != "commissioning" || current.value("version") != 11) return current;
    QFile file(":/shared/checklist-v10.json");
    if (file.open(QIODevice::ReadOnly)) {
        const auto previous = QJsonDocument::fromJson(file.readAll()).object();
        if (previous.value("version") == 10) return v11Template(previous, true);
    }
    *error = QStringLiteral("Checklist de comissionamento indisponível.");
    return {};
}

// Upgrade editable draft fields and optional notes while preserving closed history.
inline QJsonObject migrateLegacyDraft(QJsonObject report) {
    auto schema = report["template"].toObject();
    const int version = schema.value("version").toInt();
    if (report["status"] != "draft" || schema.value("frozen_upload").toBool() || version < 6 || version > 11) return report;
    // Apply the same projection to editable answers and saved acknowledgements.
    auto archived = QuestionIdentity::historicalKeys(schema);
    if (version <= 10 && !commissioning(report)) {
        archived.insert("EST.06");
        archived.insert("CARG.05");
    }
    MaintenanceMigration::transformPayloads(report, [archived, version](QJsonObject payload) {
        if (!payload.value("answers").isObject()) return payload;
        auto answers = payload.value("answers").toObject();
        // Earlier clients saved untouched fields as null. Keep the original
        // v6 entries that are about to be copied into retired_answers verbatim.
        for (const auto &key : answers.keys()) {
            const bool retiring = version == 6 &&
                (key == "EST.10" || (key == "MAN.21" && answers.contains("MAN.22")));
            if (archived.contains(key) || retiring) continue;
            const auto saved = answers.value(key);
            auto answer = saved.toObject();
            if (answer.value("value").isNull()) answer["value"] = "";
            if (answer.value("notes").isNull()) answer["notes"] = "";
            if (saved.isNull() || answer != saved.toObject()) answers[key] = answer;
        }
        payload["answers"] = answers;
        if (archived.contains("FIN.03")) return payload;
        auto finalNotes = answers.value("FIN.03").toObject();
        const auto previousText = finalNotes.value("value").toString();
        if (!previousText.isEmpty()) {
            const auto notes = finalNotes["notes"].toString();
            finalNotes["notes"] = notes.isEmpty() || notes == previousText ? previousText : previousText + "\n" + notes;
            finalNotes["value"] = "";
            answers["FIN.03"] = finalNotes;
            payload["answers"] = answers;
        }
        return payload;
    });
    if (version >= 10) return report;
    if (version >= 8) return MaintenanceMigration::tripModeReport(report);
    auto sections = schema["sections"].toArray();
    for (int s = 0; s < sections.size(); ++s) {
        auto section = sections[s].toObject(); auto items = section["items"].toArray();
        for (int i = 0; i < items.size(); ++i) {
            auto item = items[i].toObject(); const auto id = item["id"].toString();
            if (id == "MAN.12" || id == "MAN.18") item["reading_required"] = true;
            // Saved v7 drafts may still contain the removed earth-criterion hint.
            if (id == "MAN.18") item.remove("help");
            if (id == "MAN.12") { item["photo_required"] = true; item["photo_always"] = false; }
            // Current drafts require proof of the isolation/earth measurements.
            // N/A exempts media but requires the technician's explanation.
            if (id >= "MAN.14" && id <= "MAN.18") {
                item["photo_required"] = true;
                item["photo_always"] = false;
                item["na_notes_required"] = true;
            }
            if (id == "SEG.01") item["na_notes_required"] = true;
            if (id == "MAN.02") { item["kind"] = "status"; item["na_notes_required"] = false; }
            if (id == "MAN.19") item["kind"] = "status";
            if (QRegularExpression("^SEG\\.0[2-6]$").match(id).hasMatch()) {
                item.remove("notes_disabled"); item["media_disabled"] = true;
                item["notes_button_hidden"] = true;
                if (id == "SEG.02" || id == "SEG.04") item["na_notes_required"] = true;
            }
            if (id == "SITE.01") item["label"] = QStringLiteral("Verifique a limpeza geral do posto de carregamento");
            if (id == "EST.15" && schema["version"].toInt() == 7) {
                item["label"] = item["label"].toString().replace("(POS)", "(TPM)");
                if (item.contains("na_notes_default"))
                    item["na_notes_default"] = paymentNote(item["na_notes_default"].toString());
            }
            if (id == "SITE.05") item["label"] = QStringLiteral("Verifique possíveis sinais de vandalismo (cabos cortados, fechadura forçada, carregador danificado, etc.)");
            if (id == "SITE.02") {
                item["na_notes_required"] = true;
                item["na_notes_default"] = QStringLiteral("Sem sinalização horizontal");
            }
            if (id == "SITE.03") {
                item["na_notes_required"] = true;
                item["na_notes_default"] = QStringLiteral("Sem sinalética vertical");
            }
            if (id == "SITE.04") {
                item["na_notes_required"] = true;
                item["na_notes_default"] = QStringLiteral("Sem proteção mecânica");
            }
            if (id == "QVE.02") {
                item["na_notes_required"] = true;
                item["na_notes_default"] = QStringLiteral("Não testado devido a veículo em carga");
                item["label"] = QStringLiteral("Botoneira de emergência - Verifique o correto funcionamento");
            }
            if (id == "QVE.04") {
                item["na_notes_required"] = true;
            }
            if (id == "QVE.09") {
                item["na_notes_required"] = true;
                item["na_notes_default"] = QStringLiteral("Apertos não verificados devido a veículo em carga");
            }
            if (id == "QVE.10") {
                item["na_notes_required"] = true;
                item["na_notes_default"] = QStringLiteral("QVE sem sinalética");
            }
            if (id == "QVE.11") {
                item["na_notes_required"] = true;
                item["na_notes_default"] = QStringLiteral("Não testado devido a veículo em carga");
            }
            if (id == "QVE.12") {
                item["na_notes_required"] = true;
                item["na_notes_default"] = QStringLiteral("Não testado devido a veículo em carga");
            }
            if (id == "EST.01") {
                item["na_notes_required"] = true;
            }
            if (id == "EST.16") {
                item["na_notes_required"] = true;
            }
            if (id == "EST.17") {
                item["na_notes_required"] = true;
            }
            if (id == "MAN.12") {
                item["na_notes_required"] = true;
                item["na_notes_default"] = QStringLiteral("Não testado devido a veículo em carga");
                item["photo_always"] = false;
            }
            if (id == "MAN.13") {
                item["na_notes_required"] = true;
                item["na_notes_default"] = QStringLiteral("Não testado devido a veículo em carga");
            }
            if (id == "MAN.18") {
                item["na_notes_required"] = true;
            }
            if (id == "MAN.20") {
                item["na_notes_required"] = true;
                item["na_notes_default"] = QStringLiteral("Apertos não verificados devido a veículo em carga");
            }
            if (id == "MAN.02") {
                item["na_notes_required"] = false;
            }
            if (id == "FIN.03") { item["kind"] = "notes"; item["optional"] = true; item["label"] = QStringLiteral("Observações gerais finais"); }
            if (id == "FIN.02") {
                item["signature_required"] = true;
                item["media_disabled"] = true;
                item["notes_visible"] = true;
            }
            if (id == "QVE.01") {
                item["label"] = QStringLiteral("Botoneira de emergência - Verifique integridade");
            }
            if (id == "QVE.03") {
                item["na_notes_default"] = QStringLiteral("Botoneira sem dupla sinalização");
                item["label"] = QStringLiteral("Botoneira de emergência - Verifique a dupla sinalização");
            }
            if (id == "MAN.11" || id == "MAN.12") item["label"] = item["label"].toString().replace("corrente", "intensidade");
            if (id.startsWith("CARG.01.")) item["na_notes_default"] = QStringLiteral("Veículo usado não compatível");
            items[i] = item;
        }
        if (section["id"] == "SEG") {
            bool found = false; for (auto i : items) if (i.toObject()["id"] == "SEG.07") found = true;
            if (!found) items.append(QJsonObject{{"id","SEG.07"},{"label",QStringLiteral("Observações gerais de segurança")},
                {"kind","notes"},{"photo_required",false},{"optional",true}});
        }
        if (section["id"] == "CARG") {
            bool found = false; for (auto i : items) if (i.toObject()["id"] == "CARG.07") found = true;
            if (!found) items.append(QJsonObject{{"id","CARG.07"},{"label",QStringLiteral("Observações gerais dos ensaios de carregamento")},
                {"kind","notes"},{"photo_required",false},{"optional",true}});
        }
        if (section["id"] == "EST") {
            bool found = false; for (auto i : items) if (i.toObject()["id"] == "EST.18") found = true;
            if (!found) items.append(QJsonObject{{"id","EST.18"},{"label",QStringLiteral("Observações gerais do equipamento")},
                {"kind","notes"},{"photo_required",false},{"optional",true}});
        }
        if (section["id"] == "SITE") {
            section["title"] = QStringLiteral("SITE - Posto de carregamento");
            bool found = false; for (auto i : items) if (i.toObject()["id"] == "SITE.06") found = true;
            if (!found) items.append(QJsonObject{{"id","SITE.06"},{"label",QStringLiteral("Observações gerais do local")},
                {"kind","notes"},{"photo_required",false},{"optional",true}});
        }
        if (section["id"] == "QVE" || section["id"] == "MAN") {
            const bool qve = section["id"] == "QVE";
            const QString key = qve ? "QVE.14" : schema["version"].toInt() >= 7 ? "MAN.22" : "MAN.21";
            bool found = false; for (auto i : items) if (i.toObject()["id"] == key) found = true;
            if (!found) items.append(QJsonObject{{"id",key},{"label",qve ? QStringLiteral("QVE - Observações gerais") : QStringLiteral("Observações gerais da manutenção")},
                {"kind","notes"},{"photo_required",false},{"optional",true}});
        }
        section["items"] = items; sections[s] = section;
    }
    QJsonArray ordered;
    const QStringList order{"SEG","SITE","QVE","EST","MAN","CARG","FIN"};
    for (const auto &id : order) for (auto section : sections) if (section.toObject()["id"] == id) ordered.append(section);
    for (auto section : sections) if (!order.contains(section.toObject()["id"].toString())) ordered.append(section);
    sections = ordered;
    schema["sections"] = sections; report["template"] = schema;
    return MaintenanceMigration::tripModeReport(MaintenanceMigration::tripTimeReport(MaintenanceMigration::report(report)));
}

inline QJsonObject correctedDraft(QJsonObject report) {
    if (report.value("status") != "draft" || report.value("template").toObject().value("frozen_upload").toBool())
        return report;
    report = migrateLegacyDraft(report);
    const auto schema = report.value("template").toObject();
    if (schema.value("version").toInt() == 10)
        report["template"] = v11Template(schema, commissioning(report));
    return report;
}

// Canonical connector names and order are shared with server/app/checklist.py.
// Invalid counts fail visibly instead of silently dropping physical connectors.
inline const QMap<QString, QString> &connectorAliases() {
    static const QMap<QString, QString> aliases = {{"AC", "AC (tipo não indicado)"},
                                            {"T2", "AC Type 2"},
                                            {"ACTYPE2", "AC Type 2"},
                                            {"ACTIPO2", "AC Type 2"},
                                            {"TYPE2", "AC Type 2"},
                                            {"TIPO2", "AC Type 2"},
                                            {"MENNEKES", "AC Type 2"},
                                            {"MENNEKESTYPE2", "AC Type 2"},
                                            {"MENNEKESTIPO2", "AC Type 2"},
                                            {"CCS", "CCS2"},
                                            {"CCS2", "CCS2"},
                                            {"CCSTYPE2", "CCS2"},
                                            {"CCSCOMBO2", "CCS2"},
                                            {"COMBO2", "CCS2"},
                                            {"CCS1", "CCS1"},
                                            {"CHADEMO", "CHAdeMO"},
                                            {"MASTHOOD", "MastHood"}};
    return aliases;
}

inline QStringList connectorNames(QJsonValue value, QString *error) {
    QStringList result;
    const auto &aliases = connectorAliases();
    QJsonArray raw = value.isArray() ? value.toArray() : QJsonArray{value};
    for (const auto entry : raw) {
        if (!entry.isString() || entry.toString().trimmed().toUpper() == "N/A")
            continue;
        auto entryText = entry.toString();
        // Preserve N/A as one missing-value token before slash-separated parsing.
        entryText.replace(QRegularExpression("\\bN\\s*/\\s*A\\b",
                                             QRegularExpression::CaseInsensitiveOption), "NA");
        for (auto text :
             entryText.split(QRegularExpression("[,;|/\\n]+"), Qt::SkipEmptyParts)) {
            text = text.simplified();
            if (text.isEmpty() ||
                QStringList{"NA", "N/A", "NÃO INDICADO", "-"}.contains(text.toUpper()))
                continue;
            int count = 1;
            auto prefix = QRegularExpression("^(\\d+)\\s*[x×]\\s*(.+)$",
                                             QRegularExpression::CaseInsensitiveOption)
                              .match(text);
            auto suffix = QRegularExpression("^(.+?)\\s*[x×]\\s*(\\d+)$",
                                             QRegularExpression::CaseInsensitiveOption)
                              .match(text);
            if (prefix.hasMatch()) {
                count = prefix.captured(1).toInt();
                text = prefix.captured(2).trimmed();
            } else if (suffix.hasMatch()) {
                count = suffix.captured(2).toInt();
                text = suffix.captured(1).trimmed();
            }
            if (QStringList{"NA", "N/A", "NÃO INDICADO", "-"}.contains(text.toUpper()))
                continue;
            if (count < 1 || count > 64 || result.size() + count > 64 || text.size() > 80 ||
                !text.contains(QRegularExpression("[A-Za-z]"))) {
                *error = "Configuração de conectores inválida (máximo 64 conectores).";
                return {};
            }
            auto key = text.toUpper();
            key.remove(QRegularExpression("[^A-Z0-9]"));
            text = aliases.value(key, text);
            for (const auto &existing : result)
                if (existing.compare(text, Qt::CaseInsensitive) == 0) {
                    text = existing;
                    break;
                }
            for (int n = 0; n < count; ++n)
                result.append(text);
        }
    }
    return result;
}
// Initial answers are editable. Opening an existing report or a correction must
// respect the technician's changes, including intentionally cleared defaults.
inline QJsonObject initialAnswers(const QJsonObject &configured, const QJsonObject &details,
                                  const QString &technicianName) {
    // Removed defaults would make the first draft PUT invalid. A reused display
    // code must not give a new question the previous question's answer.
    QSet<QString> active;
    for (const auto section : configured["sections"].toArray()) {
        if (section.toObject()["id"] == "ANT") continue;
        for (const auto entry : section.toObject()["items"].toArray())
            active.insert(entry.toObject()["id"].toString());
    }
    QJsonObject answers;
    const auto setDefault = [&](const QString &key, const QString &value) {
        if (active.contains(key))
            answers[key] = QJsonObject{{"value", value}, {"notes", ""}};
    };
    for (const auto key : {"SEG.02", "SEG.03", "SEG.04", "SEG.06"})
        setDefault(key, "OK");
    for (const auto key : {"SEG.05", "MAN.03"})
        setDefault(key, "NA");

    // connectorNames already canonicalizes known aliases. An arbitrary label
    // starting with AC (for example "AC + DC") cannot establish AC-only service.
    const auto connectors = configured["load_test_connectors"].toArray();
    const bool acOnly = !connectors.isEmpty() && std::all_of(connectors.begin(), connectors.end(), [](const QJsonValue &entry) {
        const auto &aliases = connectorAliases();
        const auto name = entry.toString();
        return name == aliases.value("AC") || name == aliases.value("T2");
    });
    if (acOnly) setDefault("MAN.02", "NA");

    const QMap<QString, QString> identityFields{{"EST.02", "manufacturer"}, {"EST.03", "model"}, {"EST.04", "serial"}};
    for (auto it = identityFields.begin(); it != identityFields.end(); ++it) {
        const auto value = details.value(it.value()).toString();
        if (!value.isEmpty()) setDefault(it.key(), value);
    }
    setDefault("FIN.02", technicianName);
    return answers;
}

inline QJsonObject forCharger(QJsonObject source, QJsonObject details, QString *error) {
    const auto names = connectorNames(details.value("connectors"), error);
    if (!error->isEmpty())
        return {};
    if (!QuestionIdentity::validIdentities(source, error)) return {};
    // The physical slot belongs to the saved connector list. The prototype
    // may move within the form without changing any of those storage keys.
    QJsonObject prototype;
    for (const auto section : source["sections"].toArray()) {
        for (const auto entry : section.toObject()["items"].toArray()) {
            const auto id = entry.toObject()["id"].toString();
            if (id == "CARG.01.01" || id == "PC03.01.01") prototype = entry.toObject();
        }
    }
    if (prototype.isEmpty()) {
        source["load_test_connectors"] = QJsonArray::fromStringList(names);
        return source;
    }
    const auto prototypeId = prototype.value("id").toString();
    const auto firstCode = QuestionIdentity::displayCode(prototype);
    const auto codePrefix = firstCode.endsWith(".01") ? firstCode.chopped(2) : firstCode + ".";
    QJsonArray generated;
    QMap<QString, int> seen;
    const auto displayed = names.isEmpty() ? QStringList{"tipo não indicado"} : names;
    for (int i = 0; i < displayed.size(); ++i) {
        const auto name = displayed[i];
        const auto suffix =
            names.count(name) > 1 ? " #" + QString::number(++seen[name]) : QString();
        // Expand identity/label only. An allowlist here silently discarded new
        // form rules, such as photo_always or help, on each physical connector.
        auto item = prototype;
        const auto slot = QString::number(i + 1).rightJustified(2, '0');
        item["id"] = prototypeId.chopped(2) + slot;
        if (prototype.contains("display_code"))
            item["display_code"] = codePrefix + slot;
        item["label"] = "Teste de carga do conector " + name + suffix;
        if (!item.contains("kind")) item["kind"] = "status";
        if (!item.contains("photo_required")) item["photo_required"] = false;
        if (!item.contains("na_notes_required")) item["na_notes_required"] = false;
        if (!item.contains("na_notes_default")) item["na_notes_default"] = "";
        generated.append(item);
    }
    auto sections = source["sections"].toArray();
    for (int i = 0; i < sections.size(); ++i) {
        auto section = sections[i].toObject();
        QJsonArray items;
        for (const auto item : section["items"].toArray()) {
            const auto id = item.toObject()["id"].toString();
            if (id == prototypeId) {
                for (const auto row : generated) items.append(row);
            } else {
                items.append(item);
            }
        }
        section["items"] = items;
        sections[i] = section;
    }
    source["sections"] = sections;
    if (!QuestionIdentity::validIdentities(source, error)) return {};
    source["load_test_connectors"] = QJsonArray::fromStringList(names);
    return source;
}

inline QString label(QJsonObject item) {
    const auto id = item["id"].toString();
    auto value = item["label"].toString();
    if (id == "EST.15") value.replace("(POS)", "(TPM)");
    if (id == "MAN.04" || id == "MAN.05" || id == "MAN.06" || id == "PC02.05" || id == "PC02.06" || id == "PC02.07")
        value.replace("380-420 V", "360-440 V");
    if (id == "MAN.07" || id == "MAN.08" || id == "MAN.09" || id == "PC02.08" || id == "PC02.09" || id == "PC02.10")
        value.replace("200-250 V", "207-253 V");
    return connectorText(value);
}
inline QJsonObject displayTemplate(QJsonObject source) {
    auto sections = source["sections"].toArray();
    for (int i = 0; i < sections.size(); ++i) {
        auto section = sections[i].toObject();
        auto items = section["items"].toArray();
        for (int j = 0; j < items.size(); ++j) {
            auto item = items[j].toObject();
            if (section["id"] == "ANT") {
                item["archived"] = true;
                item.remove("copy_group");
            } else {
                item["label"] = label(item);
            }
            const auto group = QuestionIdentity::copyGroup(item, source["version"].toInt());
            if (!group.isEmpty()) item["copy_group"] = group;
            items[j] = item;
        }
        section["items"] = items;
        sections[i] = section;
    }
    source["sections"] = sections;
    return source;
}
} // namespace Checklist
