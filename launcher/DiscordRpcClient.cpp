#include "DiscordRpcClient.h"

#include <QCoreApplication>
#include <QDataStream>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QRandomGenerator>
#include <QTextStream>
#include <QtNetwork/QLocalSocket>

DiscordRpcClient::DiscordRpcClient(QObject* parent) : QObject(parent)
{
    m_startTime = QDateTime::currentDateTime();
}

DiscordRpcClient::~DiscordRpcClient()
{
    clearPresence();
    disconnectFromDiscord();
}

void DiscordRpcClient::setEnabled(bool enabled)
{
    if (m_enabled == enabled) {
        return;
    }
    if (!enabled) {
        clearPresence();
        disconnectFromDiscord();
        m_enabled = false;
        m_pendingPresence.clear();
        return;
    }

    m_enabled = true;
    if (m_launcherAppId.isEmpty() && m_gameAppId.isEmpty()) {
        return;
    }
    
    connectToDiscord();
    
    if (m_launcherEnabled) {
        setLauncherPresence();
    }
}

void DiscordRpcClient::setLauncherEnabled(bool enabled)
{
    if (m_launcherEnabled == enabled) {
        return;
    }

    m_launcherEnabled = enabled;
    if (!m_enabled) {
        return;
    }

    if (enabled) {
        if (m_launcherAppId.isEmpty()) {
            return;
        }
        connectToDiscord();
        setLauncherPresence();
    } else {
        clearPresence();
    }
}

void DiscordRpcClient::setMinecraftEnabled(bool enabled)
{
    if (m_minecraftEnabled == enabled) {
        return;
    }

    m_minecraftEnabled = enabled;
    if (!m_enabled) {
        return;
    }

    if (!enabled && m_pendingPresence == QStringLiteral("game")) {
        if (m_launcherEnabled) {
            setLauncherPresence();
        } else {
            clearPresence();
        }
    }
}

void DiscordRpcClient::setAppId(const QString& appId)
{
    setLauncherAppId(appId);
    setGameAppId(appId);
}

void DiscordRpcClient::setLauncherAppId(const QString& appId)
{
    if (m_launcherAppId == appId) {
        return;
    }

    m_launcherAppId = appId;
    if (!m_enabled) {
        return;
    }

    if (m_pendingPresence == QStringLiteral("launcher") || m_pendingPresence.isEmpty()) {
        disconnectFromDiscord();
        if (!m_launcherAppId.isEmpty()) {
            m_activeAppId = m_launcherAppId;
            connectToDiscord();
            setLauncherPresence();
        }
    }
}

void DiscordRpcClient::setGameAppId(const QString& appId)
{
    if (m_gameAppId == appId) {
        return;
    }

    m_gameAppId = appId;
    if (!m_enabled) {
        return;
    }

    if (m_pendingPresence == QStringLiteral("game")) {
        disconnectFromDiscord();
        if (!m_gameAppId.isEmpty()) {
            m_activeAppId = m_gameAppId;
            connectToDiscord();
            setGamePresence(m_instanceName, m_instanceVersion);
        }
    }
}

void DiscordRpcClient::connectToDiscord()
{
    const QString targetAppId = m_activeAppId.isEmpty() ? m_launcherAppId : m_activeAppId;
    if (targetAppId.isEmpty()) {
        return;
    }

    if (!m_socket) {
        m_socket = new QLocalSocket(this);
        connect(m_socket, &QLocalSocket::connected, this, &DiscordRpcClient::onConnected);
        connect(m_socket, &QLocalSocket::readyRead, this, &DiscordRpcClient::onReadyRead);
        connect(m_socket, &QLocalSocket::errorOccurred, this, [this](QLocalSocket::LocalSocketError socketError) {
            onSocketError(socketError);
        });
    }

    if (m_socket->state() == QLocalSocket::ConnectedState && m_connectedAppId == targetAppId) {
        return;
    }

    if (m_socket->state() == QLocalSocket::ConnectedState) {
        disconnectFromDiscord();
    }

    for (const auto& endpoint : discordEndpoints()) {
        m_socket->connectToServer(endpoint, QIODevice::ReadWrite);
        if (m_socket->waitForConnected(200)) {
            m_connectedAppId = targetAppId;
        }
    }
}

void DiscordRpcClient::disconnectFromDiscord()
{
    if (!m_socket) {
        return;
    }
    m_socket->disconnectFromServer();
    m_socket->close();
    m_authenticated = false;
    m_connectedAppId.clear();
}

void DiscordRpcClient::sendHandshake()
{
    const QString targetAppId = m_activeAppId.isEmpty() ? m_launcherAppId : m_activeAppId;
    if (!m_socket || targetAppId.isEmpty()) {
        return;
    }

    QJsonObject payload;
    payload["v"] = 1;
    payload["client_id"] = targetAppId;

    QByteArray data = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    QDataStream stream(m_socket);
    stream.setByteOrder(QDataStream::LittleEndian);
    
    stream << quint32(0);
    stream << quint32(data.size());
    
    m_socket->write(data);
    m_socket->flush();
}

void DiscordRpcClient::setLauncherPresence()
{
    if (!m_enabled || !m_launcherEnabled || m_launcherAppId.isEmpty()) {
        return;
    }

    m_pendingPresence = QStringLiteral("launcher");
    m_activeAppId = m_launcherAppId;
    
    if (!isConnected() || m_connectedAppId != m_activeAppId) {
        connectToDiscord();
        return;
    }

    QJsonObject activity;
    activity["details"] = QStringLiteral("Browsing the launcher");
    activity["timestamps"] = QJsonObject{{"start", m_startTime.toSecsSinceEpoch()}};
    activity["assets"] = QJsonObject{{"large_text", QStringLiteral("Prism Launcher")}};

    sendActivity(activity);
}

void DiscordRpcClient::setGamePresence(const QString& instanceName, const QString& instanceVersion)
{
    if (!m_enabled || !m_minecraftEnabled || m_gameAppId.isEmpty()) {
        return;
    }

    m_pendingPresence = QStringLiteral("game");
    m_activeAppId = m_gameAppId;
    
    m_instanceName = instanceName;
    m_instanceVersion = instanceVersion;

    if (!isConnected() || m_connectedAppId != m_activeAppId) {
        connectToDiscord();
        return;
    }

    QJsonObject activity;
    
    activity["timestamps"] = QJsonObject{{"start", QDateTime::currentDateTime().toSecsSinceEpoch()}};

    sendActivity(activity);
}

void DiscordRpcClient::clearPresence()
{
    if (!m_enabled || (!m_launcherEnabled && !m_minecraftEnabled)) {
        return;
    }
    m_pendingPresence.clear();
    if (!isConnected()) {
        connectToDiscord();
        return;
    }
    QJsonObject activity;
    activity["clear"] = true;
    sendCommand(QStringLiteral("SET_ACTIVITY"), QJsonObject{{"pid", qint64(QCoreApplication::applicationPid())}, {"activity", QJsonObject()}});
}

QStringList DiscordRpcClient::discordEndpoints() const
{
    return { QStringLiteral("discord-ipc-0"), QStringLiteral("discord-ipc-1"), QStringLiteral("discord-ipc-2"),
             QStringLiteral("discord-ipc-3"), QStringLiteral("discord-ipc-4") };
}

bool DiscordRpcClient::isConnected() const
{
    return m_socket && m_socket->state() == QLocalSocket::ConnectedState && m_authenticated;
}

void DiscordRpcClient::sendActivity(const QJsonObject& activity)
{
    if (!isConnected()) {
        return;
    }

    QJsonObject command;
    command["cmd"] = QStringLiteral("SET_ACTIVITY");
    command["args"] = QJsonObject{{"pid", qint64(QCoreApplication::applicationPid())}, {"activity", activity}};
    command["nonce"] = makeNonce();

    sendCommand(QStringLiteral("SET_ACTIVITY"), command["args"].toObject());
}

void DiscordRpcClient::sendCommand(const QString& cmd, const QJsonObject& args) const
{
    if (!m_socket || m_socket->state() != QLocalSocket::ConnectedState) {
        return;
    }

    QJsonObject json;
    json["cmd"] = cmd;
    json["args"] = args;
    json["nonce"] = makeNonce();

    QByteArray packetData = packet(json);
    QDataStream stream(m_socket);
    stream.setByteOrder(QDataStream::LittleEndian);
    
    stream << quint32(1);
    stream << quint32(packetData.size());
    
    m_socket->write(packetData);
    m_socket->flush();
}

QByteArray DiscordRpcClient::packet(const QJsonObject& json) const
{
    QJsonDocument doc(json);
    return doc.toJson(QJsonDocument::Compact);
}

QString DiscordRpcClient::makeNonce() const
{
    return QString::number(QRandomGenerator::global()->generate64());
}

void DiscordRpcClient::onConnected()
{
    if (!m_socket) {
        return;
    }

    m_authenticated = false;
    sendHandshake();
}

void DiscordRpcClient::onReadyRead()
{
    if (!m_socket) {
        return;
    }

    while (m_socket->bytesAvailable() >= 8) {
        char header[8];
        m_socket->peek(header, 8);
        
        QDataStream stream(QByteArray(header, 8));
        stream.setByteOrder(QDataStream::LittleEndian);
        
        quint32 opcode;
        quint32 size;
        stream >> opcode;
        stream >> size;

        if (m_socket->bytesAvailable() < 8 + size) {
            return;
        }

        m_socket->read(8);
        QByteArray response = m_socket->read(size);
        
        QJsonDocument doc = QJsonDocument::fromJson(response);
        if (!doc.isObject()) {
            continue;
        }

        QJsonObject obj = doc.object();
        const QString evt = obj.value("evt").toString();
        
        if (evt == QLatin1String("READY")) {
            m_authenticated = true;
            if (m_pendingPresence == QLatin1String("launcher")) {
                setLauncherPresence();
            } else if (m_pendingPresence == QLatin1String("game")) {
                setGamePresence(m_instanceName, m_instanceVersion);
            }
        }
    }
}

void DiscordRpcClient::onSocketError(QLocalSocket::LocalSocketError socketError)
{
    Q_UNUSED(socketError)
    m_authenticated = false;
}