// SPDX-License-Identifier: GPL-3.0-only
// Current maintenance assessments and suggestion provenance mirror maintenance_rules.py.
#pragma once
#include "Measurements.h"
#include <QJsonObject>
#include <QMap>

namespace MaintenanceRules {

inline QString tripNote() {
    return QStringLiteral("Valor de intensidade de disparo diferencial fora do calibre configurado");
}

inline QString earthFailNote() {
    return QStringLiteral("Valor de terra de proteção elevado e acima do limite "
                          "para o calibre da proteção diferencial configurada");
}

inline QString earthHighNote() {
    return QStringLiteral("Valor de terra de proteção elevado mas dentro de limites "
                          "para o calibre da proteção diferencial configurada");
}

inline bool untouched(const QJsonObject &answer) {
    const auto marker = answer["suggested_notes"].toString();
    return !marker.isEmpty() && marker == answer["notes"].toString();
}

inline void clearSuggestion(QJsonObject &answer) {
    if (untouched(answer)) answer["notes"] = "";
    answer.remove("suggested_notes");
}

inline void suggest(QJsonObject &answer, const QString &note) {
    if (!note.isEmpty() && answer["notes"].toString().trimmed().isEmpty()) {
        answer["notes"] = note;
        answer["suggested_notes"] = note;
    }
}

// -1 marks an unusable reading, including legacy units awaiting confirmation.
inline qint64 reading(const QJsonObject &answers, const QString &key, int scale = 1, const QString &measurementKey = {}) {
    const auto answer = answers[key].toObject();
    if (answer.contains("previous_value")) return -1;
    bool valid = false;
    const auto value = Measurements::format(measurementKey.isEmpty() ? key : measurementKey, answer["value"].toString(), &valid);
    if (!valid || Measurements::notApplicable(value) || value == "OK" || value == "NOK") return -1;
    auto number = value.section(' ', 0, 0).replace(',', '.');
    bool numeric = false;
    const double parsed = number.toDouble(&numeric);
    return numeric ? qRound64(parsed * scale) : -1;
}

struct Assessment {
    QString state;
    QString note;
};

inline bool instantaneousTrip(const QJsonObject &answers) {
    const auto setting = answers.value("MAN.12").toObject();
    return !setting.contains("previous_value") &&
           (setting["value"].toString().trimmed().isEmpty() || reading(answers, "MAN.12", 1, "ms") == 0);
}

inline bool selectiveTrip(const QJsonObject &answers) {
    const auto setting = answers.value("MAN.12").toObject();
    return !setting.contains("previous_value") && setting.value("value") == "Seletivo";
}

inline QString customTripBasis(const QJsonObject &answers) {
    const auto limit = reading(answers, "MAN.12", 1, "ms");
    const auto measured = reading(answers, "MAN.14", 1, "ms");
    if (limit <= 0 || measured < 0) return {};
    return QString("%1:%2").arg(limit).arg(measured);
}

inline QMap<QString, Assessment> calculate(const QJsonObject &answers, int version = 7) {
    QMap<QString, Assessment> result;
    const qint64 configuredMilliamps = reading(answers, "MAN.11");
    if (version >= 9 && instantaneousTrip(answers)) {
        const auto measuredMs = reading(answers, "MAN.14", 1, "ms");
        if (measuredMs >= 0)
            result["MAN.14"] = measuredMs <= 300 ? Assessment{"OK", {}} :
                Assessment{"NOK", QStringLiteral("Tempo de disparo superior a 300 ms")};
    } else if (version >= 10) {
        const auto measuredMs = reading(answers, "MAN.14", 1, "ms");
        const auto limit = reading(answers, "MAN.12", 1, "ms");
        if (measuredMs >= 0) {
            if (selectiveTrip(answers))
                result["MAN.14"] = measuredMs >= 130 && measuredMs <= 500 ? Assessment{"OK", {}} :
                    Assessment{"NOK", QStringLiteral("Tempo de disparo fora do intervalo de 130 a 500 ms")};
            else if (limit > 0)
                result["MAN.14"] = measuredMs <= limit ? Assessment{"OK", {}} :
                    Assessment{"NOK", QStringLiteral("Tempo de disparo superior ao valor configurado")};
        }
    }
    if (configuredMilliamps <= 0) return result;

    const QString tripKey = version >= 8 ? "MAN.13" : "MAN.12";
    const QString earthKey = version >= 8 ? "MAN.20" : "MAN.18";
    const qint64 tripMilliamps = reading(answers, tripKey, 1, "MAN.12");
    if (tripMilliamps >= 0) {
        // Both endpoints fail. Cross-multiplication keeps 50% and 105% exact.
        const bool outsideTripBand = tripMilliamps * 100 >= configuredMilliamps * 105
                                     || tripMilliamps * 2 <= configuredMilliamps;
        result[tripKey] = outsideTripBand ? Assessment{"NOK", version >= 8 ? QStringLiteral("Proteção diferencial não dispara") : tripNote()} : Assessment{"OK", {}};
    }

    constexpr int hundredthsPerOhm = 100;
    const qint64 earthHundredths = reading(answers, earthKey, hundredthsPerOhm, "MAN.18");
    if (earthHundredths >= 0) {
        // Scale the form's temporary 50 V limit to hundredths of an ohm × mA.
        // Common/docs/report-contract.md describes the 25 V outdoor exception.
        constexpr qint64 scaledVoltageLimit = 50LL * hundredthsPerOhm * 1000;
        if (earthHundredths * configuredMilliamps > scaledVoltageLimit) {
            result[earthKey] = {"NOK", earthFailNote()};
        } else if (earthHundredths > 50 * hundredthsPerOhm) {
            result[earthKey] = {"OK", earthHighNote()};
        } else {
            result[earthKey] = {"OK", {}};
        }
    }
    return result;
}

inline QJsonObject apply(QJsonObject answers, bool offerSuggestions, int version = 7,
                         const QMap<QString, Assessment> &previousResults = {}, bool tripTimeOnly = false) {
    const auto calculated = calculate(answers, version);
    const QString tripKey = version >= 8 ? "MAN.13" : "MAN.12";
    const QString earthKey = version >= 8 ? "MAN.20" : "MAN.18";
    QStringList keys{tripKey, earthKey};
    if (version >= 9) keys.append("MAN.14");
    for (const auto &key : keys) {
        if (!answers.contains(key) || (tripTimeOnly && key != "MAN.14")) continue;
        auto answer = answers[key].toObject();
        if (version >= 10 && key == "MAN.14") {
            const auto basis = customTripBasis(answers);
            const auto verdict = answer.value("assessment");
            const bool hasVerdict = verdict == "OK" || verdict == "NOK";
            // During migration, preserve a custom-delay verdict entered under the older form.
            if (tripTimeOnly && !basis.isEmpty() && hasVerdict && !answer.contains("auto_assessment"))
                answer["trip_override"] = basis;
            if (!basis.isEmpty() && answer.value("trip_override") == basis && hasVerdict) {
                answer.remove("auto_assessment");
                answers[key] = answer;
                continue;
            }
            if (answer.contains("trip_override")) {
                answer.remove("trip_override");
                answer.remove("assessment");
                clearSuggestion(answer);
            }
        }
        if (calculated.contains(key)) {
            const auto target = calculated[key];
            if (answer["assessment"].toString() != target.state ||
                (untouched(answer) && answer["suggested_notes"].toString() != target.note)) {
                clearSuggestion(answer);
            }
            answer["assessment"] = target.state;
            answer["auto_assessment"] = target.state;
            // An unchanged result may have an empty note because the technician dismissed it.
            const auto prior = previousResults.value(key);
            if (offerSuggestions && (prior.state != target.state || prior.note != target.note))
                suggest(answer, target.note);
        } else if (answer.contains("auto_assessment")) {
            // A reading disappeared. Keep any assessment the technician has since changed.
            if (answer["assessment"] == answer["auto_assessment"]) answer.remove("assessment");
            answer.remove("auto_assessment");
            clearSuggestion(answer);
        }
        // A missing/unavailable reading cannot establish a passing instantaneous trip.
        if (version >= 9 && key == "MAN.14" && !calculated.contains(key) &&
            answer.value("assessment") == "OK" && (instantaneousTrip(answers) || (version >= 10 && selectiveTrip(answers)))) {
            answer.remove("assessment");
            clearSuggestion(answer);
        }
        answers[key] = answer;
    }
    return answers;
}

} // namespace MaintenanceRules
