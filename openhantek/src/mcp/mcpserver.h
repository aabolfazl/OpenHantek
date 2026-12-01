// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QStringList>
#include <functional>

class QTcpServer;
class QTcpSocket;

class McpServer : public QObject {
    Q_OBJECT

  public:
    using Reply = std::function< void( const QJsonObject &result ) >;
    using Handler = std::function< void( const QJsonObject &arguments, const Reply &reply ) >;
    using Respond = std::function< void( int httpStatus, const QJsonObject &message ) >;
    using Headers = QHash< QByteArray, QByteArray >;

    struct Tool {
        QString name;
        QString title;
        QString description;
        QJsonObject inputSchema;
        QJsonObject annotations;
        Handler handler;
    };

    explicit McpServer( QObject *parent = nullptr );
    ~McpServer() override;

    void addTool( const Tool &tool );
    QStringList toolNames() const;
    void setInstructions( const QString &text ) { instructions = text; }
    void setServerVersion( const QString &version ) { serverVersion = version; }
    void setToken( const QString &value ) { token = value; }
    QString accessToken() const { return token; }

    bool listen( quint16 port );
    void close();
    bool isListening() const;
    quint16 port() const;
    QString endpoint() const;
    QString errorString() const { return lastError; }

    void handleMessage( const QJsonValue &message, const Headers &headers, const Respond &respond );

    static QStringList supportedVersions();
    static QJsonObject textResult( const QString &text, bool isError = false );
    static QJsonObject jsonResult( const QJsonObject &data, const QString &summary = QString() );
    static QJsonObject errorResult( const QString &text ) { return textResult( text, true ); }

  signals:
    void listeningChanged( bool listening );
    void toolCalled( const QString &name );

  private:
    struct Connection {
        QByteArray buffer;
        bool busy = false;
        bool closeAfterReply = false;
    };

    void acceptConnections();
    void processBuffer( QTcpSocket *socket );
    void writeResponse( QTcpSocket *socket, int status, const QByteArray &body, const QList< QByteArray > &extraHeaders = {} );
    void dispatch( const QJsonObject &request, const QString &version, bool modern, const Respond &respond );
    QJsonObject toolList( bool modern ) const;

    QTcpServer *server = nullptr;
    QHash< QTcpSocket *, Connection > connections;
    QList< Tool > tools;
    QString instructions;
    QString serverVersion;
    QString token;
    QString lastError;
};
