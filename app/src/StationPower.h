// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QJsonObject>
#include <QRegularExpression>

namespace StationPower {
// Match the server's station projection. Raw source cells, model names and
// the stored snapshot of a closed report must retain their original wording.
inline QJsonObject normalized(QJsonObject fields) {
    static const QRegularExpression unit(R"((\d)(?:\s*k(?:w|va))+\s*$)", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression extraPower(
        R"(^extra\.(pot[eê]ncia|limita[cç][aã]o\s+de\s+pot[eê]ncia|power(?:\s+limit)?)\s*\(\s*(kw|kva)\s*\)$)",
        QRegularExpression::CaseInsensitiveOption);

    if (fields.contains("power") || fields.contains("power_limit") || fields.contains("power_unit"))
        fields["power_unit"] = "kVA";
    const auto keys = fields.keys();
    for (const auto &key : keys) {
        auto target = key;
        if (key.startsWith("extra.")) {
            const auto match = extraPower.match(key);
            if (!match.hasMatch()) continue;
            if (match.captured(2).compare("kW", Qt::CaseInsensitive) == 0) {
                // Older partial imports can have two independent columns with the same unit after relabelling.
                const auto base = "extra." + match.captured(1) + " (kVA)";
                target = base;
                for (int n = 2; fields.contains(target); ++n)
                    target = base + " · " + QString::number(n);
            }
        } else if (key != "power" && key != "power_limit") {
            continue;
        }
        auto value = fields.value(key);
        if (value.isString()) value = value.toString().replace(unit, "\\1");
        if (target != key) fields.remove(key);
        fields[target] = value;
    }
    return fields;
}
} // namespace StationPower
