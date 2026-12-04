// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "ReleaseVersion.h"
#include <QDateTime>
#include <QJsonArray>
#include <QNetworkAccessManager>
#include <QSettings>
#include <QVariantMap>

class ReleaseUpdates : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool includePre READ includePre WRITE setIncludePre NOTIFY changed)
    Q_PROPERTY(bool weekly READ weekly WRITE setWeekly NOTIFY changed)
    Q_PROPERTY(bool supported READ supported CONSTANT)
    Q_PROPERTY(bool checking READ checking NOTIFY checkingChanged)
    Q_PROPERTY(bool lastCheckSucceeded READ lastCheckSucceeded NOTIFY changed)
    Q_PROPERTY(QVariantMap notice READ notice NOTIFY changed)
public:
    ReleaseUpdates(const QString &settingsFile, const QString &platform, const QString &auth,
                   const QUrl &feed, QObject *parent = nullptr);
    bool includePre() const;
    bool weekly() const;
    void setIncludePre(bool enabled);
    void setWeekly(bool enabled);
    QVariantMap notice() const;
    void setPolicy(const QVariantMap &policy, const QString &server);
    bool supported() const { return !m_platform.isEmpty(); }
    bool checking() const { return m_loading; }
    bool lastCheckSucceeded() const { return m_available; }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool due() const;
    Q_INVOKABLE void shown();

signals:
    void changed();
    void checkingChanged();

private:
    struct Asset {
        ReleaseVersion version;
        QString label, notes, url;
        bool preview;
    };
    void fetchPage(int page);
    void collect(const QJsonArray &page);
    QStringList noticeKeys() const;
    QSettings m_settings;
    QString m_platform, m_auth;
    QUrl m_feed;
    QNetworkAccessManager m_network;
    QList<Asset> m_catalogue, m_pending;
    QVariantMap m_policy;
    QString m_server;
    bool m_loading = false;
    bool m_available = false;
};
