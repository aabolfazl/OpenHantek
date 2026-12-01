// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QDialog>
#include <memory>

#include "usb/scopedevice.h"

struct libusb_context;
class QLabel;
class QPushButton;
class QStackedWidget;
class QTreeView;

class SelectSupportedDevice : public QDialog {
    Q_OBJECT

  public:
    explicit SelectSupportedDevice( QWidget *parent = nullptr );
    std::unique_ptr< ScopeDevice > showSelectDeviceModal( libusb_context *context, int verboseLevel = 0, bool autoConnect = true );
    bool showLibUSBFailedDialogModel( int error );

  private:
    UniqueUSBid currentId() const;
    void selectRow( UniqueUSBid preferred );
    void refreshStatus();
    void connectSelected();
    QString searchingText() const;

    QLabel *title = nullptr;
    QLabel *subtitle = nullptr;
    QStackedWidget *pages = nullptr;
    QLabel *emptyState = nullptr;
    QTreeView *deviceList = nullptr;
    QLabel *statusText = nullptr;
    QPushButton *connectButton = nullptr;
    QPushButton *demoButton = nullptr;
    UniqueUSBid selectedDevice = 0;
    bool demoModeClicked = false;
};
