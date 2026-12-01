// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "post/ppresult.h"
#include <QElapsedTimer>
#include <QLineEdit>
#include <QList>
#include <QMainWindow>
#include <memory>
#include <optional>

#include "scopesettings.h"
#include "usb/devicereconnectionsupervisor.h"

class InstrumentShell;
class McpServer;
class QToolButton;

class SpectrumGenerator;
class HantekDsoControl;
class DsoSettings;
class ExporterRegistry;
class QAction;

namespace Ui {
class MainWindow;
}

/// \brief The main window of the application.
/// The main window contains the classic oszilloscope-screen and the gui
/// elements used to control the oszilloscope.
class MainWindow : public QMainWindow {
    Q_OBJECT

  public:
    explicit MainWindow( HantekDsoControl *dsoControl, DsoSettings *dsoSettings, ExporterRegistry *exporterRegistry,
                         QWidget *parent = nullptr );
    ~MainWindow() override;
    QElapsedTimer elapsedTime;
    void startMcpServer( quint16 port );
    McpServer *mcp() const { return mcpServer; }

  public slots:
    void showNewData( std::shared_ptr< PPresult > newData );
    void exporterStatusChanged( const QString &exporterName, const QString &status );
    void exporterProgressChanged();
    void deviceConnectionStateChanged( DeviceConnectionState state, const QString &message );

  protected:
    void closeEvent( QCloseEvent *event ) override;

  private:
    Ui::MainWindow *ui;
    QLineEdit *commandEdit = nullptr;
    QString lastSaveAsDir = "";
    std::optional< Dso::TriggerMode > resumeModeAfterSingle;
    McpServer *mcpServer = nullptr;
    quint16 mcpPort = 47321;
    void setMcpEnabled( bool enabled, bool remember );
    void setupMcp( const Dso::ControlSpecification *spec );
    void copyMcpCommand();
    QWidget *buildMcpPage();
    void setupMenus();
    void syncMenuChecks();
    void restoreWindowGeometry();
    void exportSvg();
    void exportData( bool json );
    void quickSavePlot();

    // Central widget
    InstrumentShell *instrumentShell = nullptr;

    // Settings used for the whole program
    DsoSettings *dsoSettings;
    ExporterRegistry *exporterRegistry;

    // Taking screenshots
    enum screenshotType_t { SCREENSHOT, HARDCOPY, PRINTER };
    screenshotType_t screenshotType;
    void screenShot( screenshotType_t screenshotType = SCREENSHOT, const QString &autoSaveDir = QString() );

    bool openDocument( QString docName );
    void setDeviceCommandUiEnabled( bool enabled );

    QList< QWidget * > deviceCommandWidgets;
    QList< QAction * > deviceCommandActions;

  signals:
    void settingsLoaded( DsoSettingsScope *scope, const Dso::ControlSpecification *spec );
};
