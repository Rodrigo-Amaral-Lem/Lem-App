// SPDX-License-Identifier: GPL-3.0-only
#include "ReleaseUpdates.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QUrlQuery>

ReleaseUpdates::ReleaseUpdates(const QString &settingsFile, const QString &platform, const QString &auth,
                               const QUrl &feed, QObject *parent)
    : QObject(parent), m_settings(settingsFile, QSettings::IniFormat), m_platform(platform),
      m_auth(auth), m_feed(feed) {}

bool ReleaseUpdates::includePre() const { return m_settings.value("includePre", false).toBool(); }
bool ReleaseUpdates::weekly() const { return m_settings.value("weekly", true).toBool(); }
void ReleaseUpdates::setIncludePre(bool enabled) {
    if (includePre() == enabled) return;
    m_settings.setValue("includePre", enabled);
    m_settings.sync();
    emit changed();
}
void ReleaseUpdates::setWeekly(bool enabled) {
    if (weekly() == enabled) return;
    m_settings.setValue("weekly", enabled);
    m_settings.sync();
    emit changed();
}

void ReleaseUpdates::refresh() {
    if (m_loading || m_platform.isEmpty()) return;
    m_loading = true;
    emit checkingChanged();
    m_pending.clear();
    fetchPage(1);
}

void ReleaseUpdates::fetchPage(int page) {
    QUrl url = m_feed;
    QUrlQuery query;
    query.addQueryItem("per_page", "100");
    query.addQueryItem("page", QString::number(page));
    url.setQuery(query);
    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("User-Agent", "LEM-release-check");
    request.setTransferTimeout(15000);
    // This manager never shares LEM's session, cookies or credentials.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    auto *reply = m_network.get(request);
    constexpr qint64 limit = 8 * 1024 * 1024;
    reply->setReadBufferSize(limit + 1);
    connect(reply, &QIODevice::readyRead, reply, [reply] {
        if (reply->bytesAvailable() > limit) reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, page] {
        reply->deleteLater();
        const auto data = QJsonDocument::fromJson(reply->readAll());
        const bool ok = reply->error() == QNetworkReply::NoError &&
                        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200 && data.isArray();
        if (ok) {
            collect(data.array());
            if (reply->rawHeader("Link").contains("rel=\"next\"")) {
                fetchPage(page + 1); // Construct each page at the same trusted endpoint.
                return;
            }
        }
        // Never announce a partial catalogue or treat an offline check as a detection.
        m_catalogue = ok ? std::move(m_pending) : QList<Asset>{};
        m_pending.clear();
        m_loading = false;
        m_available = ok;
        emit changed();
        emit checkingChanged();
    });
}

void ReleaseUpdates::collect(const QJsonArray &page) {
    for (const auto &item : page) {
        const auto release = item.toObject();
        if (!release["draft"].isBool() || release["draft"].toBool() || !release["prerelease"].isBool()) continue;
        const QString tag = release["tag_name"].toString();
        const QString label = tag.startsWith('v') ? tag.mid(1) : tag;
        const auto version = ReleaseVersion::parse(label);
        if (!version) continue;
        const bool preview = release["prerelease"].toBool() || !version->prerelease.isEmpty();
        const QString file = "LEM-" + label + "-" + m_platform.section('.', 0, 0) + "-" +
                             m_auth + "." + m_platform.section('.', 1);
        // Generate the expected GitHub URL independently of the untrusted release body.
        const QUrl expected("https://github.com/Rodrigo-Amaral-Lem/Lem-App/releases/download/" + tag + "/" + file);
        for (const auto &value : release["assets"].toArray()) {
            const auto asset = value.toObject();
            if (asset["name"].toString() == file && asset["state"].toString() == "uploaded" &&
                QUrl(asset["browser_download_url"].toString()) == expected) {
                m_pending.append({*version, label, release["body"].toString().trimmed(), expected.toString(), preview});
                break;
            }
        }
    }
}

void ReleaseUpdates::setPolicy(const QVariantMap &policy, const QString &server) {
    if (m_policy == policy && m_server == server) return;
    m_policy = policy;
    m_server = server;
    emit changed();
}

QVariantMap ReleaseUpdates::notice() const {
    const auto installed = ReleaseVersion::parse(QCoreApplication::applicationVersion());
    if (!installed) return {};
    const QString minimum = m_policy.value("minimum_version").toString();
    const auto low = ReleaseVersion::parse(minimum);
    const auto high = ReleaseVersion::parse(m_policy.value("latest_version").toString());
    const bool checked = m_policy.value("checked").toBool() && low && high;
    const bool required = checked && installed->compare(*low) < 0;
    const bool ahead = checked && installed->compare(*high) > 0;
    const Asset *best = nullptr;
    for (const auto &asset : m_catalogue) {
        if ((asset.preview && !includePre()) || asset.version.compare(*installed) <= 0) continue;
        if (required && (asset.version.compare(*low) < 0 || asset.version.compare(*high) > 0)) continue;
        // Older GitHub previews sometimes used a stable-looking tag. Prefer its
        // published final when both tags have equal semantic precedence.
        const int order = best ? asset.version.compare(best->version) : 1;
        if (order > 0 || (order == 0 && best->preview && !asset.preview)) best = &asset;
    }
    QVariantMap result{{"required", required}, {"ahead", ahead}, {"minimum", minimum}};
    if (required) result["warning"] = tr("O servidor exige pelo menos a versão %1. É necessário atualizar a app para aceder ao servidor.").arg(minimum);
    if (ahead) result["warning"] = tr("A versão instalada é superior à que o servidor admite (%1). Contacte a administração.").arg(m_policy.value("latest_version").toString());
    if (best && !ahead) {
        result["version"] = best->label;
        result["notes"] = best->notes.isEmpty() ? tr("O lançamento não inclui notas.") : best->notes;
        result["url"] = best->url;
        if (checked && best->version.compare(*high) > 0)
            result["warning"] = tr("O servidor ainda só admite versões até %1.").arg(m_policy.value("latest_version").toString());
    } else if (required) {
        if (m_loading) result["notes"] = tr("A procurar um ficheiro compatível no GitHub…");
        else if (m_available) result["notes"] = tr("O canal selecionado ainda não oferece um ficheiro compatível para este dispositivo.");
        else result["notes"] = tr("Não foi possível confirmar um ficheiro compatível no GitHub.");
    }
    return result;
}

QStringList ReleaseUpdates::noticeKeys() const {
    const auto value = notice();
    QStringList keys;
    const auto version = value.value("version").toString().section('+', 0, 0);
    if (!version.isEmpty()) keys.append("version/" + version);
    if (value.value("required").toBool() || value.value("ahead").toBool()) {
        // A newly enforced minimum has to be explained even after an optional notice.
        const auto bound = value.value("required").toBool() ? "min/" + m_policy.value("minimum_version").toString()
                                                            : "max/" + m_policy.value("latest_version").toString();
        keys.append("policy/" + m_server + "/" + bound);
    }
    for (auto &key : keys)
        key = "shown/" + QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha256).toHex());
    return keys;
}

bool ReleaseUpdates::due() const {
    const auto keys = noticeKeys();
    if (keys.isEmpty()) return false;
    qint64 latest = 0;
    for (const auto &key : keys) {
        if (!m_settings.contains(key)) return true;
        latest = qMax(latest, m_settings.value(key).toLongLong());
    }
    return weekly() && QDateTime::currentSecsSinceEpoch() - latest >= 7 * 86400;
}

void ReleaseUpdates::shown() {
    const auto now = QDateTime::currentSecsSinceEpoch();
    for (const auto &key : noticeKeys()) m_settings.setValue(key, now);
    m_settings.sync();
}
