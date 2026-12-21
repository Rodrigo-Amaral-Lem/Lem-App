// SPDX-License-Identifier: GPL-3.0-only
// Part of LEM. See the accompanying LICENSE for license terms and warranty disclaimer.

#include "Lem.h"
#include "TestSignature.h"
#include "Measurements.h"
#include "Checklist.h"
#include <QDir>
#include <QFileInfo>
#include "ReportPdf.h"
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QFile>
#include <QJsonDocument>
#include <QImage>
#include <QDebug>
#define CHECK(x) do { if (!(x)) { qCritical() << "FAILED" << __LINE__ << #x; return 1; } } while(false)
int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    app.setOrganizationName("Lem-Measurement-Test"); app.setApplicationName("Lem-Measurement-Test");
    CHECK(argc>1);
    QFile cases(argv[1]); CHECK(cases.open(QIODevice::ReadOnly));
    for (const auto &entry : QJsonDocument::fromJson(cases.readAll()).array()) {
        const auto c=entry.toObject(); bool valid=false;
        const auto value=Measurements::format(c["id"].toString(),c["input"].toString(),&valid);
        CHECK(valid != c["invalid"].toBool());
        if(valid) {
            CHECK(value==c["formatted"].toString());
            CHECK(Measurements::outside(c["id"].toString(),c["input"].toString())==c["nok"].toBool());
        }
    }
    const QDir shared = QFileInfo(QString::fromLocal8Bit(argv[1])).dir();
    QFile maintenanceCases(shared.filePath("maintenance-cases.json")); CHECK(maintenanceCases.open(QIODevice::ReadOnly));
    for (const auto entry : QJsonDocument::fromJson(maintenanceCases.readAll()).array()) {
        const auto c = entry.toObject();
        const QJsonObject readings{{"MAN.11", QJsonObject{{"value", c["configured"]}}},
            {"MAN.12", QJsonObject{{"value", c["trip"]}}}, {"MAN.18", QJsonObject{{"value", c["earth"]}}}};
        const auto result = MaintenanceRules::calculate(readings);
        CHECK(result.value("MAN.12").state == c["trip_state"].toString());
        CHECK(result.value("MAN.18").state == c["earth_state"].toString());
        CHECK(result.value("MAN.18").note == (c["earth_note"] == "high" ? MaintenanceRules::earthHighNote() :
              c["earth_note"] == "fail" ? MaintenanceRules::earthFailNote() : QString()));
    }
    QFile legacyFile(shared.filePath("checklist-v6.json")); CHECK(legacyFile.open(QIODevice::ReadOnly));
    const auto legacySchema = QJsonDocument::fromJson(legacyFile.readAll()).object();
    const QJsonObject legacyPayload{{"answers", QJsonObject{
        {"MAN.21", QJsonObject{{"value", ""}, {"notes", "Preservar manutenção"}}},
        {"EST.10", QJsonObject{{"value", "NOK"}, {"notes", "Preservar limpeza"}}},
        {"MAN.11", QJsonObject{{"value", "0,03 A"}, {"notes", ""}}},
        {"MAN.12", QJsonObject{{"value", "30"}, {"notes", ""}}}}}};
    QJsonObject legacy{{"status", "draft"}, {"template", legacySchema}, {"payload", legacyPayload},
        {"_inflight_payload", legacyPayload}, {"photos", QJsonArray{
            QJsonObject{{"id", "keep-one"}, {"checkpoint", "MAN.21"}},
            QJsonObject{{"id", "keep-two"}, {"checkpoint", "EST.10"}}}}};
    const auto upgraded = Checklist::correctedDraft(legacy);
    CHECK(upgraded["template"].toObject()["version"] == 11);
    CHECK(Checklist::correctedDraft(upgraded) == upgraded);
    CHECK(upgraded["payload"] == upgraded["_inflight_payload"]);
    const auto migrated = upgraded["payload"].toObject()["answers"].toObject();
    CHECK(migrated["MAN.24"].toObject()["notes"] == "Preservar manutenção");
    CHECK(migrated["EST.18"].toObject()["notes"] == "Preservar limpeza");
    CHECK(!migrated.contains("EST.10") && !migrated.contains("MAN.23"));
    CHECK(migrated["MAN.11"].toObject()["value"] == "30 mA");
    CHECK(migrated["MAN.13"].toObject()["previous_value"] == "30");
    CHECK(migrated["MAN.13"].toObject()["value"] == "");
    CHECK(upgraded["photos"].toArray()[0].toObject()["checkpoint"] == "MAN.24");
    CHECK(upgraded["photos"].toArray()[1].toObject()["checkpoint"] == "EST.18");
    legacy["status"] = "closed"; CHECK(Checklist::correctedDraft(legacy) == legacy);

    QTemporaryDir root;
    Lem client(root.path()); client.demo();
    const auto answer = [&client](const QString &key) {
        return QJsonObject::fromVariantMap(client.current()["payload"].toMap()["answers"].toMap()[key].toMap());
    };
    for (const auto key : {"SEG.02", "SEG.03", "SEG.04", "SEG.06"})
        CHECK(answer(key)["value"] == "OK");
    CHECK(answer("SEG.05")["value"] == "NA");
    CHECK(answer("MAN.03")["value"] == "NA");
    CHECK(answer("SEG.01").isEmpty() && answer("MAN.02").isEmpty());
    QFile currentFile(shared.filePath("checklist-v1.json"));
    CHECK(currentFile.open(QIODevice::ReadOnly));
    const auto currentForm = QJsonDocument::fromJson(currentFile.readAll()).object();
    for (const auto connectors : {"AC", "2x T2 / Mennekes", "T2 / CCS2", "CHAdeMO", "Unknown", "",
                                  "AC + DC", "AC-DC", "T2 / AC unknown"}) {
        QString error;
        const auto form = Checklist::forCharger(currentForm, QJsonObject{{"connectors", connectors}}, &error);
        const auto defaults = Checklist::initialAnswers(form, {}, "Ângela / Field");
        const bool acOnly = QString(connectors) == "AC" || QString(connectors) == "2x T2 / Mennekes";
        CHECK(error.isEmpty());
        CHECK((defaults["MAN.02"].toObject()["value"] == "NA") == acOnly);
    }
    // A moved key keeps its default. Removed keys and new meanings start empty.
    const QJsonArray rows{
        QJsonObject{{"id", "q_new"}, {"display_code", "MAN.02"}},
        QJsonObject{{"id", "SEG.02"}, {"display_code", "SITE.21"}},
        QJsonObject{{"id", "EST.04"}, {"display_code", "SITE.22"}}};
    const QJsonArray groups{
        QJsonObject{{"id", "SITE"}, {"items", rows}},
        QJsonObject{{"id", "ANT"}, {"items", QJsonArray{QJsonObject{{"id", "MAN.03"}}}}}};
    const QJsonObject changed{{"sections", groups}, {"load_test_connectors", QJsonArray{"AC Type 2"}}};
    const QJsonObject details{{"serial", "Évora-001"}, {"model", "DC60"}};
    const auto filtered = Checklist::initialAnswers(changed, details, "Ângela / Field");
    CHECK(filtered.size() == 2);
    CHECK(filtered["SEG.02"].toObject()["value"] == "OK");
    CHECK(filtered["EST.04"].toObject()["value"] == "Évora-001");

    for (const auto key : {"MAN.16", "MAN.17", "MAN.18", "MAN.19"}) {
        client.answer(key, "NA", "");
        CHECK(answer(key)["notes"] == "Não realizado" && MaintenanceRules::untouched(answer(key)));
        client.beginNotesEdit(key);
        CHECK(answer(key)["notes"] == "");
        client.answer(key, "NA", "Não realizado", true);
        client.setAssessment(key, "OK");
        CHECK(answer(key)["notes"] == "Não realizado" && !MaintenanceRules::untouched(answer(key)));
    }
    client.answer("EST.15", "NA", ""); CHECK(answer("EST.15")["notes"] == "Sem TPM");
    client.answer("EST.15", "OK", "Sem TPM"); CHECK(answer("EST.15")["notes"] == "");
    client.answer("EST.15", "NA", ""); client.beginNotesEdit("EST.15");
    CHECK(answer("EST.15")["notes"] == "" && !answer("EST.15").contains("suggested_notes"));
    client.answer("EST.15", "NA", "Sem POS"); // Identical wording, now authored by the technician.
    client.answer("EST.15", "OK", "Sem POS"); CHECK(answer("EST.15")["notes"] == "Sem POS");
    client.answer("MAN.11", "1000", ""); client.answer("MAN.13", "500", "");
    CHECK(answer("MAN.13")["assessment"] == "NOK"); CHECK(MaintenanceRules::untouched(answer("MAN.13")));
    // An impossible override must not dismiss the generated observation or
    // change the journal just to arrive at the same calculated verdict.
    const auto tripFailure = answer("MAN.13");
    client.setAssessment("MAN.13", "OK");
    CHECK(answer("MAN.13") == tripFailure);
    // N/A replaces the numeric-failure suggestion with its own reason; clearing
    // a reading must not leave an obsolete automatic observation behind.
    client.answer("MAN.13", "NA", answer("MAN.13")["notes"].toString());
    CHECK(answer("MAN.13")["notes"] == QStringLiteral("Não testado devido a veículo em carga"));
    client.answer("MAN.13", "500", answer("MAN.13")["notes"].toString());
    CHECK(answer("MAN.13")["notes"] == QStringLiteral("Proteção diferencial não dispara"));
    client.answer("MAN.13", "", answer("MAN.13")["notes"].toString());
    CHECK(answer("MAN.13")["notes"] == "");
    client.answer("MAN.13", "500", "");
    client.beginNotesEdit("MAN.13"); CHECK(answer("MAN.13")["notes"] == "");
    client.answer("MAN.20", "51", "");
    CHECK(answer("MAN.13")["notes"] == "");
    CHECK(!answer("MAN.13").contains("suggested_notes"));
    client.beginNotesEdit("MAN.20");
    client.answer("MAN.13", "450", "");
    CHECK(answer("MAN.20")["notes"] == "");
    client.answer("MAN.13", "500", "Observação do técnico");
    client.answer("MAN.13", "900", "Observação do técnico");
    CHECK(answer("MAN.13")["assessment"] == "OK" && answer("MAN.13")["notes"] == "Observação do técnico");
    client.answer("MAN.20", "51", ""); CHECK(answer("MAN.20")["assessment"] == "NOK");
    client.answer("MAN.11", "300", ""); CHECK(answer("MAN.20")["assessment"] == "OK");
    CHECK(answer("MAN.20")["notes"] == MaintenanceRules::earthHighNote());
    const auto earthWarning = answer("MAN.20");
    client.setAssessment("MAN.20", "NOK");
    CHECK(answer("MAN.20") == earthWarning);
    client.beginNotesEdit("MAN.20");
    client.answer("MAN.13", "250", "");
    CHECK(answer("MAN.20")["assessment"] == "OK" && answer("MAN.20")["notes"] == "");
    client.answer("MAN.11", "0", ""); CHECK(!answer("MAN.20").contains("assessment"));
    CHECK(answer("MAN.20")["notes"] == "");
    client.answer("MAN.11", "300", "");
    CHECK(answer("MAN.20")["notes"] == MaintenanceRules::earthHighNote());
    client.answer("MAN.13", "900", "");
    client.setAssessment("MAN.13", "OK"); CHECK(answer("MAN.13")["assessment"] == "NOK");

    client.answer("MAN.12", "", "");
    client.answer("MAN.14", "NA", QStringLiteral("Sem leitura / no reading"));
    client.setAssessment("MAN.14", "OK");
    CHECK(!answer("MAN.14").contains("assessment"));
    for (const int milliseconds : {299, 300, 301}) {
        client.answer("MAN.14", QString::number(milliseconds), "");
        CHECK(answer("MAN.14")["assessment"] == (milliseconds <= 300 ? "OK" : "NOK"));
    }
    client.beginNotesEdit("MAN.14");
    client.answer("MAN.14", "301", QStringLiteral("Âncora / field test"), true);
    client.answer("MAN.12", "200", "");
    CHECK(answer("MAN.14")["assessment"] == "NOK");
    client.setAssessment("MAN.14", "OK");
    CHECK(answer("MAN.14")["assessment"] == "OK" && answer("MAN.14")["trip_override"] == "200:301");
    client.answer("MAN.14", "200", QStringLiteral("Âncora / field test"), true);
    CHECK(answer("MAN.14")["assessment"] == "OK" && !answer("MAN.14").contains("trip_override"));
    client.setAssessment("MAN.14", "NOK");
    CHECK(answer("MAN.14")["assessment"] == "NOK");
    client.answer("MAN.12", "Seletivo", "");
    for (const int ms : {129, 130, 500, 501}) {
        client.answer("MAN.14", QString::number(ms), QStringLiteral("Âncora / field test"), true);
        const auto expected = ms >= 130 && ms <= 500 ? "OK" : "NOK";
        client.setAssessment("MAN.14", QString(expected) == "OK" ? "NOK" : "OK");
        CHECK(answer("MAN.14")["assessment"] == expected);
    }
    client.answer("MAN.14", "301", QStringLiteral("Âncora / field test"), true);
    client.answer("MAN.12", "0 ms", "");
    CHECK(answer("MAN.14")["assessment"] == "NOK");
    client.setAssessment("MAN.14", "OK");
    CHECK(answer("MAN.14")["assessment"] == "NOK");
    CHECK(answer("MAN.14")["notes"] == QStringLiteral("Âncora / field test"));
    client.answer("MAN.14", "", "");
    client.answer("MAN.12", "999999", "");
    client.setAssessment("MAN.14", "NOK");
    CHECK(answer("MAN.14")["notes"] == QStringLiteral("Proteção diferencial não dispara"));
    client.answer("MAN.14", "NA", answer("MAN.14")["notes"].toString(), true);
    client.setAssessment("MAN.14", "NOK");
    CHECK(answer("MAN.14")["assessment"] == "NOK" && answer("MAN.14")["value"] == "NA");
    client.beginNotesEdit("MAN.14"); CHECK(answer("MAN.14")["notes"] == "");
    client.answer("MAN.14", "NA", "Comentário do técnico", true);
    client.setAssessment("MAN.14", "OK");
    CHECK(answer("MAN.14")["notes"] == QStringLiteral("Comentário do técnico"));
    client.answer("MAN.14", "NA", "");
    CHECK(!answer("MAN.14").contains("assessment"));

    // The unavailable-reading button keeps the technician's explicit verdict.
    // It is distinct from choosing N/A for the entire test.
    const auto tripNote = QStringLiteral("Ligação verificada / field check — Âncora");
    client.answer("MAN.12", "400 ms", "");
    for (const auto &verdict : {QString("NOK"), QString("OK")}) {
        const auto measured = verdict == "NOK" ? "200 ms" : "450 ms";
        client.answer("MAN.14", measured, "", true);
        client.setAssessment("MAN.14", verdict);
        CHECK(answer("MAN.14").contains("trip_override"));
        client.beginNotesEdit("MAN.14");
        client.answer("MAN.14", measured, tripNote, true);
        client.answer("MAN.14", QStringLiteral("Não Aplicável"), tripNote, true);
        CHECK(answer("MAN.14")["assessment"] == verdict);
        CHECK(!answer("MAN.14").contains("trip_override"));
        CHECK(answer("MAN.14")["notes"] == tripNote);
        CHECK(!answer("MAN.14").contains("suggested_notes"));
        client.answer("MAN.14", measured, tripNote, true);
        CHECK(answer("MAN.14")["assessment"] == (verdict == "NOK" ? "OK" : "NOK"));
        CHECK(!answer("MAN.14").contains("trip_override"));
        client.setAssessment("MAN.14", verdict);
        client.answer("MAN.14", "NA", tripNote);
        CHECK(!answer("MAN.14").contains("assessment"));
        CHECK(!answer("MAN.14").contains("trip_override"));
        CHECK(answer("MAN.14")["notes"] == tripNote);
    }

    for(const auto &section : client.sections())
        for(const auto &item : section.toMap()["items"].toList())
            client.answer(item.toMap()["id"].toString(),"NA","Sem conector/veículo disponível");
    CHECK(addTestSignature(client));
    client.answer("MAN.07","1000",""); client.finish();
    CHECK(client.current()["status"]=="draft");
    client.answer("MAN.07","206.99","");
    QImage photo(8,8,QImage::Format_RGB32); photo.fill(Qt::cyan);
    const auto file=root.filePath("meter.png"); CHECK(photo.save(file));
    client.attach("MAN.07",QUrl::fromLocalFile(file));
    client.attach("MAN.13",QUrl::fromLocalFile(file));
    client.answer("MAN.11", "1000", "");
    client.answer("MAN.13", "500", "");
    client.beginNotesEdit("MAN.13");
    client.answer("MAN.20", "25", "");
    client.answer("MAN.20", "NA", "Teste não aplicável");
    client.finish();
    CHECK(client.current()["status"] == "draft");
    CHECK(client.message().contains(QStringLiteral("MAN.13: falta observação")));
    const auto customNote = QStringLiteral("Ângulo checked; ligação corrigida");
    client.answer("MAN.13", "500", customNote);
    // A legacy editable draft can contain a pasted, non-canonical setting.
    // The API and automatic verdict both require the exact mode.
    client.answer("MAN.12", " Seletivo ", "");
    client.finish();
    CHECK(client.current()["status"] == "draft");
    CHECK(client.message().contains(QStringLiteral("MAN.12: valor numérico inválido")));
    client.answer("MAN.12", "Seletivo", "");
    client.finish(); CHECK(client.current()["status"]=="closed");
    CHECK(answer("MAN.12")["value"] == "Seletivo");
    CHECK(answer("MAN.13")["notes"] == customNote);
    CHECK(client.current()["payload"].toMap()["answers"].toMap()["MAN.07"].toMap()["value"]=="206,99 V");
    CHECK(client.current()["payload"].toMap()["answers"].toMap()["MAN.20"].toMap()["value"]==QStringLiteral("Não Aplicável"));
    if(argc>2) {
        QString error;
        CHECK(ReportPdf::write(QJsonObject::fromVariantMap(client.current()),QString::fromLocal8Bit(argv[2]),&error));
    }
    qInfo() << "PASS: measurement parity, closure validation, formatting, NA evidence exemption and native PDF";
}
