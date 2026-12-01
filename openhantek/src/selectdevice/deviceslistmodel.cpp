// SPDX-License-Identifier: GPL-2.0-or-later

#include "deviceslistmodel.h"
#include "dsomodel.h"
#include "usb/finddevices.h"
#include "ui/instrumenttheme.h"
#include "usb/uploadFirmware.h"
#include <QColor>
#include <QDebug>
#include <QIcon>
#include <QPainter>
#include <QPixmap>

DevicesListModel::DevicesListModel( FindDevices *findDevices, int verboseLevel )
    : findDevices( findDevices ), verboseLevel( verboseLevel ) {}

int DevicesListModel::rowCount( const QModelIndex & ) const { return int( entries.size() ); }

int DevicesListModel::columnCount( const QModelIndex & ) const { return 2; }

QVariant DevicesListModel::headerData( int section, Qt::Orientation orientation, int role ) const {
    if ( orientation == Qt::Vertical )
        return QAbstractTableModel::headerData( section, orientation, role );
    if ( role == Qt::DisplayRole ) {
        switch ( section ) {
        case 0:
            return QObject::tr( "Devicename" );
        case 1:
            return QObject::tr( "Status" );
        default:
            return QVariant();
        }
    }
    return QAbstractTableModel::headerData( section, orientation, role );
}

QVariant DevicesListModel::data( const QModelIndex &index, int role ) const {
    if ( !index.isValid() )
        return QVariant();
    const unsigned row = unsigned( index.row() );
    if ( role == Qt::UserRole )
        return QVariant::fromValue( entries[ row ].id );
    if ( role == Qt::UserRole + 1 )
        return QVariant::fromValue( entries[ row ].canConnect );
    if ( role == Qt::UserRole + 2 )
        return QVariant::fromValue( entries[ row ].needFirmware );
    if ( role == Qt::UserRole + 3 )
        return QVariant::fromValue( entries[ row ].errorMessage );

    if ( role == Qt::DisplayRole ) {
        if ( index.column() == 0 ) {
            return entries[ row ].name;
        } else if ( index.column() == 1 ) {
            return entries[ row ].getStatus();
        }
    }

    const DeviceListEntry &entry = entries[ row ];
    const QColor state = entry.canConnect     ? instrumentTheme().green
                         : entry.needFirmware ? instrumentTheme().yellow
                                              : instrumentTheme().alert;
    if ( role == Qt::DecorationRole && index.column() == 0 ) {
        QPixmap dot( 20, 20 );
        dot.fill( Qt::transparent );
        QPainter painter( &dot );
        painter.setRenderHint( QPainter::Antialiasing );
        painter.setPen( Qt::NoPen );
        painter.setBrush( state );
        painter.drawEllipse( QRectF( 3, 3, 14, 14 ) );
        return QIcon( dot );
    }
    if ( role == Qt::ForegroundRole && index.column() == 1 )
        return state;
    if ( role == Qt::ToolTipRole && !entry.errorMessage.isEmpty() )
        return entry.errorMessage;
    if ( role == Qt::SizeHintRole )
        return QSize( -1, 34 );

    return QVariant();
}

bool DevicesListModel::retryFailed() {
    const FindDevices::DeviceList *devices = findDevices->getDevices();
    bool changed = false;
    for ( DeviceListEntry &entry : entries ) {
        if ( entry.canConnect || entry.needFirmware )
            continue;
        const auto found = devices->find( entry.id );
        if ( found == devices->end() )
            continue;
        ScopeDevice *device = found->second.get();
        if ( device->needsFirmware() ) {
            UploadFirmware upload;
            entry.needFirmware = upload.startUpload( device );
            entry.errorMessage = entry.needFirmware ? QString() : upload.getErrorMessage();
        } else {
            QString message;
            entry.canConnect = device->connectDevice( message );
            entry.errorMessage = message;
            if ( entry.canConnect )
                device->disconnectFromDevice();
        }
        if ( verboseLevel > 2 )
            qDebug() << "  DevicesListModel::retryFailed()" << entry.name << entry.getStatus() << entry.errorMessage;
        changed = true;
    }
    if ( changed && !entries.empty() )
        emit dataChanged( index( 0, 0 ), index( int( entries.size() ) - 1, columnCount( QModelIndex() ) - 1 ) );
    return changed;
}

void DevicesListModel::updateDeviceList() {
    beginResetModel();
    entries.clear();
    const FindDevices::DeviceList *devices = findDevices->getDevices();
    for ( auto &i : *devices ) {
        DeviceListEntry entry;
        entry.name = i.second->getModel()->name;
        entry.id = i.first;
        if ( i.second->needsFirmware() ) {
            if ( verboseLevel > 2 )
                qDebug() << "  DevicesListModel::updateDeviceList()" << entry.name << "upload firmware";
            UploadFirmware uf;
            if ( !uf.startUpload( i.second.get() ) ) {
                entry.errorMessage = uf.getErrorMessage();
                entry.needFirmware = false; // trigger error message
            } else
                entry.needFirmware = true;
        } else if ( i.second->connectDevice( entry.errorMessage ) ) {
            if ( verboseLevel > 2 )
                qDebug() << "  DevicesListModel::updateDeviceList()" << entry.name << "can connect";
            entry.canConnect = true;
            i.second->disconnectFromDevice();
        } else {
            if ( verboseLevel > 2 )
                qDebug() << "  DevicesListModel::updateDeviceList()" << entry.name << "cannot connect";
            entry.canConnect = false;
        }
        entries.push_back( entry );
    }
    endResetModel();
}
