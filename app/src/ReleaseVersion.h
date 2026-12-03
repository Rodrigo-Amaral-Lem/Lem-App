// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QRegularExpression>
#include <QStringList>
#include <optional>

// A comparison key for SemVer 2.0. Build metadata never affects precedence.
struct ReleaseVersion {
    QStringList core;
    QStringList prerelease;

    static bool numeric(const QString &field) {
        for (const auto c : field)
            if (c < u'0' || c > u'9') return false;
        return true;
    }

    static std::optional<ReleaseVersion> parse(const QString &text) {
        static const QRegularExpression syntax(QStringLiteral(
            R"(\A(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)(?:-([A-Za-z0-9-]+(?:\.[A-Za-z0-9-]+)*))?(?:\+[A-Za-z0-9-]+(?:\.[A-Za-z0-9-]+)*)?\z)"));
        const auto m = syntax.match(text);
        if (!m.hasMatch()) return {};
        ReleaseVersion value{{m.captured(1), m.captured(2), m.captured(3)}, {}};
        if (!m.captured(4).isEmpty()) value.prerelease = m.captured(4).split('.');
        for (const auto &field : value.prerelease)
            if (field.size() > 1 && field.startsWith('0') && numeric(field)) return {};
        return value;
    }

    static int compareFields(const QString &a, const QString &b) {
        const bool an = numeric(a), bn = numeric(b);
        if (an != bn) return an ? -1 : 1;
        if (an && a.size() != b.size()) return a.size() < b.size() ? -1 : 1;
        return QString::compare(a, b, Qt::CaseSensitive);
    }

    int compare(const ReleaseVersion &other) const {
        for (int i = 0; i < 3; ++i) {
            const int order = compareFields(core[i], other.core[i]);
            if (order) return order;
        }
        if (prerelease.isEmpty() != other.prerelease.isEmpty())
            return prerelease.isEmpty() ? 1 : -1;
        for (qsizetype i = 0; i < qMin(prerelease.size(), other.prerelease.size()); ++i) {
            const int order = compareFields(prerelease[i], other.prerelease[i]);
            if (order) return order;
        }
        return prerelease.size() == other.prerelease.size() ? 0 : (prerelease.size() < other.prerelease.size() ? -1 : 1);
    }
};
