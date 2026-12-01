// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "usb/scopedevice.h"
#include <QCoreApplication>
#include <QString>

struct DeviceListEntry {
    UniqueUSBid id;
    QString name;
    bool canConnect = false;
    bool needFirmware = false;
    QString errorMessage;
    QString getStatus() const {
        return canConnect     ? QCoreApplication::translate( "DeviceListEntry", "Ready" )
               : needFirmware ? QCoreApplication::translate( "DeviceListEntry", "Loading firmware…" )
                              : QCoreApplication::translate( "DeviceListEntry", "Unavailable" );
    }
};
