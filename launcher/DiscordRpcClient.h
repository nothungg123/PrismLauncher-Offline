#pragma once

#include <QObject>
#include <QDateTime>
#include <QJsonObject>
#include <QtNetwork/QLocalSocket>

class DiscordRpcClient : public QObject {
    Q_OBJECT

   public:
    explicit DiscordRpcClient(QObject* parent = nullptr);
    ~DiscordRpcClient() override;

    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }

    void setLauncherEnabled(bool enabled);
    void setMinecraftEnabled(bool enabled);
    bool isLauncherEnabled() const { return m_launcherEnabled; }
    bool isMinecraftEnabled() const { return m_minecraftEnabled; }

    void setAppId(const QString& appId);
    void setLauncherAppId(const QString& appId);
    void setGameAppId(const QString& appId);
    QString launcherAppId() const { return m_launcherAppId; }
    QString gameAppId() const { return m_gameAppId; }

    void setLauncherPresence();
    void setGamePresence(const QString& instanceName, const QString& instanceVersion = QString());
    void clearPresence();

   private:
    void connectToDiscord();
    void disconnectFromDiscord();
    void sendHandshake();
    void sendActivity(const QJsonObject& activity);
    void sendCommand(const QString& cmd, const QJsonObject& args) const;
    QByteArray packet(const QJsonObject& json) const;
    QString makeNonce() const;
    QStringList discordEndpoints() const;
    bool isConnected() const;

   private slots:
    void onConnected();
    void onReadyRead();
    void onSocketError(QLocalSocket::LocalSocketError socketError);

   private:
    QLocalSocket* m_socket = nullptr;
    bool m_enabled = false;
    bool m_authenticated = false;
    bool m_launcherEnabled = false;
    bool m_minecraftEnabled = false;
    QString m_launcherAppId;
    QString m_gameAppId;
    QString m_activeAppId;
    QString m_connectedAppId;
    QString m_pendingPresence;
    QDateTime m_startTime;
    QString m_instanceName;
    QString m_instanceVersion;
};