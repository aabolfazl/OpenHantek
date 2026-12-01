// SPDX-License-Identifier: GPL-2.0-or-later

#include "mcpserver.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>
#include <memory>

namespace {

const QString MODERN_VERSION = QStringLiteral( "2026-07-28" );
const QStringList LEGACY_VERSIONS = { QStringLiteral( "2025-11-25" ), QStringLiteral( "2025-06-18" ),
                                      QStringLiteral( "2025-03-26" ) };
const qint64 MAX_BODY = 8 * 1024 * 1024;
const int MAX_HEADER = 64 * 1024;

QJsonObject rpcError( const QJsonValue &id, int code, const QString &message, const QJsonValue &data = QJsonValue() ) {
    QJsonObject error{ { "code", code }, { "message", message } };
    if ( !data.isUndefined() && !data.isNull() )
        error[ "data" ] = data;
    QJsonObject out{ { "jsonrpc", "2.0" }, { "error", error } };
    if ( !id.isUndefined() )
        out[ "id" ] = id;
    return out;
}

QJsonObject rpcResult( const QJsonValue &id, const QJsonObject &result ) {
    return QJsonObject{ { "jsonrpc", "2.0" }, { "id", id }, { "result", result } };
}

QString decodeHeader( const QByteArray &value ) {
    const QByteArray trimmed = value.trimmed();
    if ( trimmed.startsWith( "=?base64?" ) && trimmed.endsWith( "?=" ) && trimmed.size() >= 11 )
        return QString::fromUtf8( QByteArray::fromBase64( trimmed.mid( 9, trimmed.size() - 11 ) ) );
    return QString::fromUtf8( trimmed );
}

bool isLoopbackName( const QString &host ) {
    const QString h = host.toLower();
    return h == QLatin1String( "127.0.0.1" ) || h == QLatin1String( "localhost" ) || h == QLatin1String( "::1" ) ||
           h == QLatin1String( "[::1]" );
}

QString hostWithoutPort( const QByteArray &hostHeader ) {
    const QString host = QString::fromUtf8( hostHeader.trimmed() );
    if ( host.startsWith( '[' ) ) {
        const int end = host.indexOf( ']' );
        return end > 0 ? host.left( end + 1 ) : host;
    }
    const int colon = host.indexOf( ':' );
    return colon >= 0 ? host.left( colon ) : host;
}

QByteArray reasonPhrase( int status ) {
    switch ( status ) {
    case 200:
        return "OK";
    case 202:
        return "Accepted";
    case 400:
        return "Bad Request";
    case 401:
        return "Unauthorized";
    case 403:
        return "Forbidden";
    case 404:
        return "Not Found";
    case 405:
        return "Method Not Allowed";
    case 411:
        return "Length Required";
    case 413:
        return "Payload Too Large";
    case 415:
        return "Unsupported Media Type";
    case 431:
        return "Request Header Fields Too Large";
    default:
        return "Internal Server Error";
    }
}

}


McpServer::McpServer( QObject *parent ) : QObject( parent ) {}


McpServer::~McpServer() { close(); }


QStringList McpServer::supportedVersions() { return QStringList{ MODERN_VERSION } + LEGACY_VERSIONS; }


void McpServer::addTool( const Tool &tool ) {
    for ( auto &existing : tools )
        if ( existing.name == tool.name ) {
            existing = tool;
            return;
        }
    tools.append( tool );
}


QStringList McpServer::toolNames() const {
    QStringList names;
    for ( const auto &tool : tools )
        names << tool.name;
    return names;
}


QJsonObject McpServer::textResult( const QString &text, bool isError ) {
    return QJsonObject{ { "content", QJsonArray{ QJsonObject{ { "type", "text" }, { "text", text } } } }, { "isError", isError } };
}


QJsonObject McpServer::jsonResult( const QJsonObject &data, const QString &summary ) {
    QJsonArray content;
    if ( !summary.isEmpty() )
        content.append( QJsonObject{ { "type", "text" }, { "text", summary } } );
    content.append(
        QJsonObject{ { "type", "text" }, { "text", QString::fromUtf8( QJsonDocument( data ).toJson( QJsonDocument::Compact ) ) } } );
    return QJsonObject{ { "content", content }, { "structuredContent", data }, { "isError", false } };
}


bool McpServer::listen( quint16 port ) {
    if ( !server ) {
        server = new QTcpServer( this );
        connect( server, &QTcpServer::newConnection, this, &McpServer::acceptConnections );
    }
    if ( server->isListening() )
        return true;
    if ( !server->listen( QHostAddress::LocalHost, port ) ) {
        lastError = server->errorString();
        return false;
    }
    lastError.clear();
    emit listeningChanged( true );
    return true;
}


void McpServer::close() {
    const bool wasListening = isListening();
    if ( server )
        server->close();
    const auto sockets = connections.keys();
    connections.clear();
    for ( QTcpSocket *socket : sockets ) {
        socket->disconnect( this );
        socket->abort();
        socket->deleteLater();
    }
    if ( wasListening )
        emit listeningChanged( false );
}


bool McpServer::isListening() const { return server && server->isListening(); }


quint16 McpServer::port() const { return isListening() ? server->serverPort() : 0; }


QString McpServer::endpoint() const { return QStringLiteral( "http://127.0.0.1:%1/mcp" ).arg( port() ); }


void McpServer::acceptConnections() {
    while ( server->hasPendingConnections() ) {
        QTcpSocket *socket = server->nextPendingConnection();
        connections.insert( socket, Connection() );
        connect( socket, &QTcpSocket::readyRead, this, [ this, socket ] {
            auto it = connections.find( socket );
            if ( it == connections.end() )
                return;
            it->buffer += socket->readAll();
            processBuffer( socket );
        } );
        connect( socket, &QTcpSocket::disconnected, this, [ this, socket ] {
            connections.remove( socket );
            socket->deleteLater();
        } );
    }
}


void McpServer::writeResponse( QTcpSocket *socket, int status, const QByteArray &body, const QList< QByteArray > &extraHeaders ) {
    const auto it = connections.find( socket );
    const bool closeAfter = it == connections.end() || it->closeAfterReply;
    QByteArray out = "HTTP/1.1 " + QByteArray::number( status ) + ' ' + reasonPhrase( status ) + "\r\n";
    if ( !body.isEmpty() )
        out += "Content-Type: application/json\r\n";
    out += "Content-Length: " + QByteArray::number( body.size() ) + "\r\n";
    out += "Cache-Control: no-store\r\n";
    for ( const QByteArray &header : extraHeaders )
        out += header + "\r\n";
    out += closeAfter ? "Connection: close\r\n" : "Connection: keep-alive\r\n";
    out += "\r\n";
    out += body;
    socket->write( out );
}


void McpServer::processBuffer( QTcpSocket *socket ) {
    auto it = connections.find( socket );
    if ( it == connections.end() || it->busy )
        return;
    const int headerEnd = it->buffer.indexOf( "\r\n\r\n" );
    if ( headerEnd < 0 ) {
        if ( it->buffer.size() > MAX_HEADER ) {
            it->closeAfterReply = true;
            writeResponse( socket, 431, QByteArray() );
            socket->disconnectFromHost();
        }
        return;
    }
    const QList< QByteArray > lines = it->buffer.left( headerEnd ).split( '\n' );
    const QList< QByteArray > requestLine = lines.first().trimmed().split( ' ' );
    auto fail = [ & ]( int status ) {
        it->closeAfterReply = true;
        writeResponse( socket, status, QByteArray() );
        socket->disconnectFromHost();
    };
    if ( requestLine.size() < 3 ) {
        fail( 400 );
        return;
    }
    Headers headers;
    for ( int i = 1; i < lines.size(); ++i ) {
        const QByteArray line = lines[ i ].trimmed();
        const int colon = line.indexOf( ':' );
        if ( colon <= 0 )
            continue;
        const QByteArray name = line.left( colon ).trimmed().toLower();
        const QByteArray value = line.mid( colon + 1 ).trimmed();
        headers.insert( name, headers.contains( name ) ? headers.value( name ) + ", " + value : value );
    }
    if ( headers.value( "transfer-encoding" ).toLower().contains( "chunked" ) ) {
        fail( 411 );
        return;
    }
    bool lengthOk = true;
    const qint64 length = headers.contains( "content-length" ) ? headers.value( "content-length" ).toLongLong( &lengthOk ) : 0;
    if ( !lengthOk || length < 0 ) {
        fail( 400 );
        return;
    }
    if ( length > MAX_BODY ) {
        fail( 413 );
        return;
    }
    if ( it->buffer.size() < headerEnd + 4 + length )
        return;
    const QByteArray body = it->buffer.mid( headerEnd + 4, int( length ) );
    it->buffer.remove( 0, headerEnd + 4 + int( length ) );
    it->closeAfterReply =
        headers.value( "connection" ).toLower() == "close" || requestLine[ 2 ].trimmed().toUpper() == "HTTP/1.0";
    it->busy = true;

    QPointer< QTcpSocket > guard( socket );
    auto finish = [ this, guard ]( int status, const QByteArray &payload, const QList< QByteArray > &extra ) {
        if ( !guard )
            return;
        writeResponse( guard, status, payload, extra );
        auto current = connections.find( guard.data() );
        if ( current == connections.end() )
            return;
        current->busy = false;
        if ( current->closeAfterReply ) {
            guard->disconnectFromHost();
            return;
        }
        if ( !current->buffer.isEmpty() )
            QMetaObject::invokeMethod(
                this,
                [ this, guard ] {
                    if ( guard )
                        processBuffer( guard );
                },
                Qt::QueuedConnection );
    };
    auto finishJson = [ finish ]( int status, const QJsonObject &message, const QList< QByteArray > &extra = {} ) {
        finish( status, message.isEmpty() ? QByteArray() : QJsonDocument( message ).toJson( QJsonDocument::Compact ), extra );
    };

    const QByteArray method = requestLine[ 0 ].trimmed().toUpper();
    const QByteArray path = requestLine[ 1 ].trimmed().split( '?' ).first();
    if ( path != "/mcp" ) {
        finishJson( 404, QJsonObject{ { "error", "The MCP endpoint is /mcp" } } );
        return;
    }
    if ( !isLoopbackName( hostWithoutPort( headers.value( "host" ) ) ) ) {
        finishJson( 403, rpcError( QJsonValue::Undefined, -32600, QStringLiteral( "Forbidden host" ) ) );
        return;
    }
    const QByteArray origin = headers.value( "origin" );
    if ( !origin.isEmpty() && !isLoopbackName( QUrl( QString::fromUtf8( origin ) ).host() ) ) {
        finishJson( 403, rpcError( QJsonValue::Undefined, -32600, QStringLiteral( "Forbidden origin" ) ) );
        return;
    }
    if ( method != "POST" ) {
        finishJson( 405, QJsonObject(), { "Allow: POST" } );
        return;
    }
    if ( !token.isEmpty() && headers.value( "authorization" ) != "Bearer " + token.toUtf8() ) {
        finishJson( 401,
                    rpcError( QJsonValue::Undefined, -32600,
                              QStringLiteral( "Missing or wrong bearer token. In OpenHantek, use \"Copy MCP connection "
                                              "command\" for the right one." ) ),
                    { "WWW-Authenticate: Bearer realm=\"OpenHantek\"" } );
        return;
    }
    if ( !headers.value( "content-type" ).toLower().startsWith( "application/json" ) ) {
        finishJson( 415, rpcError( QJsonValue::Undefined, -32600, QStringLiteral( "Content-Type must be application/json" ) ) );
        return;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson( body, &parseError );
    if ( parseError.error != QJsonParseError::NoError ) {
        finishJson( 400, rpcError( QJsonValue( QJsonValue::Null ), -32700, QStringLiteral( "Parse error" ) ) );
        return;
    }
    handleMessage( document.isArray() ? QJsonValue( document.array() ) : QJsonValue( document.object() ), headers,
                   [ finishJson ]( int status, const QJsonObject &message ) { finishJson( status, message ); } );
}


void McpServer::handleMessage( const QJsonValue &message, const Headers &headers, const Respond &respond ) {
    if ( message.isArray() ) {
        respond( 400, rpcError( QJsonValue::Undefined, -32600,
                                QStringLiteral( "Batches are not supported; send one JSON-RPC message per request" ) ) );
        return;
    }
    if ( !message.isObject() ) {
        respond( 400, rpcError( QJsonValue::Undefined, -32600, QStringLiteral( "Invalid request" ) ) );
        return;
    }
    const QJsonObject request = message.toObject();
    const QJsonValue id = request.value( "id" );
    const bool hasId = request.contains( "id" );
    if ( request.value( "jsonrpc" ).toString() != QLatin1String( "2.0" ) ) {
        respond( 400, rpcError( hasId ? id : QJsonValue::Undefined, -32600, QStringLiteral( "jsonrpc must be \"2.0\"" ) ) );
        return;
    }
    const QString method = request.value( "method" ).toString();
    if ( method.isEmpty() ) {
        if ( hasId && ( request.contains( "result" ) || request.contains( "error" ) ) )
            respond( 202, QJsonObject() );
        else
            respond( 400, rpcError( hasId ? id : QJsonValue::Undefined, -32600, QStringLiteral( "Invalid request" ) ) );
        return;
    }
    if ( !hasId ) {
        respond( 202, QJsonObject() );
        return;
    }
    const QJsonObject params = request.value( "params" ).toObject();

    if ( method == QLatin1String( "initialize" ) ) {
        const QString requested = params.value( "protocolVersion" ).toString();
        QJsonObject result{
            { "protocolVersion", LEGACY_VERSIONS.contains( requested ) ? requested : LEGACY_VERSIONS.first() },
            { "capabilities", QJsonObject{ { "tools", QJsonObject{ { "listChanged", false } } } } },
            { "serverInfo", QJsonObject{ { "name", "openhantek" },
                                         { "title", "OpenHantek oscilloscope" },
                                         { "version", serverVersion.isEmpty() ? QStringLiteral( "0" ) : serverVersion } } } };
        if ( !instructions.isEmpty() )
            result[ "instructions" ] = instructions;
        respond( 200, rpcResult( id, result ) );
        return;
    }

    const QString headerVersion = decodeHeader( headers.value( "mcp-protocol-version" ) );
    const QString metaVersion =
        params.value( "_meta" ).toObject().value( "io.modelcontextprotocol/protocolVersion" ).toString();
    if ( !headerVersion.isEmpty() && !metaVersion.isEmpty() && headerVersion != metaVersion ) {
        respond( 400, rpcError( id, -32020,
                                QStringLiteral( "Header mismatch: MCP-Protocol-Version header value '%1' does not match body "
                                                "value '%2'" )
                                    .arg( headerVersion, metaVersion ) ) );
        return;
    }
    const QString version = !metaVersion.isEmpty()   ? metaVersion
                            : !headerVersion.isEmpty() ? headerVersion
                                                       : QStringLiteral( "2025-03-26" );
    if ( !supportedVersions().contains( version ) ) {
        respond( 400, rpcError( id, -32022, QStringLiteral( "Unsupported protocol version" ),
                                QJsonObject{ { "supported", QJsonArray::fromStringList( supportedVersions() ) },
                                             { "requested", version } } ) );
        return;
    }
    const bool modern = version >= MODERN_VERSION;
    if ( modern ) {
        if ( headerVersion.isEmpty() ) {
            respond( 400, rpcError( id, -32020, QStringLiteral( "Missing MCP-Protocol-Version header" ) ) );
            return;
        }
        const QString methodHeader = decodeHeader( headers.value( "mcp-method" ) );
        if ( methodHeader != method ) {
            respond( 400, rpcError( id, -32020,
                                    QStringLiteral( "Header mismatch: Mcp-Method header value '%1' does not match body value "
                                                    "'%2'" )
                                        .arg( methodHeader, method ) ) );
            return;
        }
        if ( method == QLatin1String( "tools/call" ) ) {
            const QString nameHeader = decodeHeader( headers.value( "mcp-name" ) );
            const QString name = params.value( "name" ).toString();
            if ( nameHeader != name ) {
                respond( 400, rpcError( id, -32020,
                                        QStringLiteral( "Header mismatch: Mcp-Name header value '%1' does not match body "
                                                        "value '%2'" )
                                            .arg( nameHeader, name ) ) );
                return;
            }
        }
    }
    dispatch( request, version, modern, respond );
}


QJsonObject McpServer::toolList( bool modern ) const {
    QJsonArray list;
    for ( const auto &tool : tools ) {
        QJsonObject entry{ { "name", tool.name }, { "description", tool.description }, { "inputSchema", tool.inputSchema } };
        if ( !tool.title.isEmpty() )
            entry[ "title" ] = tool.title;
        if ( !tool.annotations.isEmpty() )
            entry[ "annotations" ] = tool.annotations;
        list.append( entry );
    }
    QJsonObject result{ { "tools", list } };
    if ( modern )
        result[ "resultType" ] = "complete";
    return result;
}


void McpServer::dispatch( const QJsonObject &request, const QString &version, bool modern, const Respond &respond ) {
    Q_UNUSED( version )
    const QJsonValue id = request.value( "id" );
    const QString method = request.value( "method" ).toString();
    const QJsonObject params = request.value( "params" ).toObject();
    auto finish = [ respond, id, modern ]( QJsonObject result ) {
        if ( modern && !result.contains( "resultType" ) )
            result[ "resultType" ] = "complete";
        respond( 200, rpcResult( id, result ) );
    };

    if ( method == QLatin1String( "ping" ) ) {
        finish( QJsonObject() );
        return;
    }
    if ( method == QLatin1String( "server/discover" ) ) {
        QJsonObject result{
            { "supportedVersions", QJsonArray::fromStringList( supportedVersions() ) },
            { "capabilities", QJsonObject{ { "tools", QJsonObject{ { "listChanged", false } } } } },
            { "ttlMs", 3600000 },
            { "cacheScope", "private" },
            { "_meta", QJsonObject{ { "io.modelcontextprotocol/serverInfo",
                                      QJsonObject{ { "name", "openhantek" },
                                                   { "title", "OpenHantek oscilloscope" },
                                                   { "version", serverVersion.isEmpty() ? QStringLiteral( "0" )
                                                                                        : serverVersion } } } } } };
        if ( !instructions.isEmpty() )
            result[ "instructions" ] = instructions;
        finish( result );
        return;
    }
    if ( method == QLatin1String( "tools/list" ) ) {
        if ( !params.value( "cursor" ).toString().isEmpty() ) {
            respond( 200, rpcError( id, -32602, QStringLiteral( "Invalid cursor" ) ) );
            return;
        }
        finish( toolList( modern ) );
        return;
    }
    if ( method == QLatin1String( "tools/call" ) ) {
        const QString name = params.value( "name" ).toString();
        const Tool *tool = nullptr;
        for ( const auto &candidate : tools )
            if ( candidate.name == name )
                tool = &candidate;
        if ( !tool ) {
            respond( 200, rpcError( id, -32602, QStringLiteral( "Unknown tool: %1" ).arg( name ) ) );
            return;
        }
        const QJsonValue arguments = params.value( "arguments" );
        if ( !arguments.isUndefined() && !arguments.isNull() && !arguments.isObject() ) {
            finish( errorResult( QStringLiteral( "arguments must be an object" ) ) );
            return;
        }
        emit toolCalled( name );
        auto answered = std::make_shared< bool >( false );
        tool->handler( arguments.toObject(), [ finish, answered ]( const QJsonObject &result ) {
            if ( *answered )
                return;
            *answered = true;
            finish( result );
        } );
        return;
    }
    respond( modern ? 404 : 200, rpcError( id, -32601, QStringLiteral( "Method not found: %1" ).arg( method ) ) );
}
