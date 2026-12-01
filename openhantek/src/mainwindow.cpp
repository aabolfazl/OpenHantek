// SPDX-License-Identifier: GPL-2.0-or-later

#include "mainwindow.h"
#include "src/ui_mainwindow.h"

#include "configdialog.h"
#include "documents.h"
#include "hantekdso/mathmodes.h"
#include "post/analysissettings.h"
#include "dsomodel.h"
#include "exporting/exportcsv.h"
#include "exporting/exporterinterface.h"
#include "exporting/exporterregistry.h"
#include "exporting/exportjson.h"
#include "hantekdsocontrol.h"
#include "mcp/mcpserver.h"
#include "mcp/scopetools.h"
#include "post/ppresult.h"
#include "ui/inspector.h"
#include "ui/instrumentshell.h"
#include "ui/instrumentwidgets.h"
#include "ui/scopecanvas.h"
#include "usb/scopedevice.h"
#include "viewconstants.h"
#include <algorithm>
#include <cmath>

#include "dsosettings.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QGuiApplication>
#include <QActionGroup>
#include <QCheckBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QSpinBox>
#include <QRandomGenerator>
#include <QSettings>
#include <QToolButton>
#include <QFileDialog>
#include <QLoggingCategory>
#include <QMessageBox>
#include <QPainter>
#include <QPalette>
#include <QPrintDialog>
#include <QPrinter>
#include <QStandardPaths>
#include <QTimer>
#include <QValidator>

#include "OH_VERSION.h"
#include "ui/instrumenttheme.h"

namespace {
QIcon menuIcon( const QString &name ) {
    QIcon icon = InstrumentUi::vectorIcon( name );
#ifdef Q_OS_MACOS
    icon.setIsMask( true );
#endif
    return icon;
}
}

MainWindow::MainWindow( HantekDsoControl *dsoControl, DsoSettings *settings, ExporterRegistry *exporterRegistry, QWidget *parent )
    : QMainWindow( parent ), ui( new Ui::MainWindow ), dsoSettings( settings ), exporterRegistry( exporterRegistry ) {

    if ( dsoSettings->scope.verboseLevel > 1 )
        qDebug() << " MainWindow::MainWindow()";

    // suppress nasty warnings, e.g. "kf5.kio.core: Invalid URL ..." or "qt.qpa.xcb: QXcbConnection: XCB error: 3 (BadWindow) ..."
    QLoggingCategory::setFilterRules( "kf5.kio.core=false\nqt.qpa.xcb=false" );
    elapsedTime.start();

    ui->setupUi( this );

    // Window title
    setWindowIcon( QIcon( ":/images/OpenHantek.png" ) );
    setWindowTitle( dsoControl->getDevice()->isRealHW()
                        ? tr( "OpenHantek6022 (%1) - Device %2 (FW%3)" )
                              .arg( QString::fromStdString( VERSION ), dsoControl->getModel()->name )
                              .arg( dsoControl->getDevice()->getFwVersion(), 4, 16, QChar( '0' ) )
                        : tr( "OpenHantek6022 (%1) - " ).arg( QString::fromStdString( VERSION ) ) + tr( "Demo Mode" ) );

    DsoSettingsScope *scope = &( dsoSettings->scope );
    const Dso::ControlSpecification *spec = dsoControl->getModel()->spec();

    qRegisterMetaType< Dso::TriggerMode >();
    qRegisterMetaType< Dso::MathMode >();
    qRegisterMetaType< Dso::Slope >();
    qRegisterMetaType< Dso::Coupling >();
    qRegisterMetaType< Dso::GraphFormat >();
    qRegisterMetaType< Dso::ChannelMode >();
    qRegisterMetaType< Dso::WindowFunction >();
    qRegisterMetaType< Dso::InterpolationMode >();
    qRegisterMetaType< std::vector< unsigned > >();
    qRegisterMetaType< std::vector< double > >();
    qRegisterMetaType< ChannelID >( "ChannelID" );

    restoreGeometry( dsoSettings->mainWindowGeometry );

    instrumentShell =
        new InstrumentShell( scope, &dsoSettings->view, spec, dsoSettings->deviceName, !dsoControl->getDevice()->isRealHW(), this );
    setCentralWidget( instrumentShell );
    lastSaveAsDir = QStandardPaths::writableLocation( QStandardPaths::PicturesLocation );
    if ( lastSaveAsDir.isEmpty() )
        lastSaveAsDir = QDir::homePath();
    statusBar()->setSizeGripEnabled( false );
    statusBar()->setFixedHeight( 0 );

    deviceCommandWidgets = { instrumentShell };
    deviceCommandActions = { ui->actionOpen, ui->actionSampling, ui->actionRefresh, ui->actionCalibrateOffset,
                             ui->actionManualCommand };

    if ( dsoControl->getDevice()->isRealHW() ) { // enable online calibration and manual command input
        // Command field inside the status bar
        commandEdit = new QLineEdit( this );
        // allowed commands are either control command "cc E0..E6 xx [xx ...]" or frequency command "freq nn"
        QRegularExpressionValidator *v =
            new QRegularExpressionValidator( QRegularExpression( "(cc|CC) [eE][0-6]( [0-9a-fA-F]{1,2})+|freq \\d{1,6}" ), this );
        commandEdit->setValidator( v );
        commandEdit->setPlaceholderText( tr( "cc E0..E6 xx …  or  freq nnn" ) );
        commandEdit->setAccessibleName( tr( "Manual command" ) );
        commandEdit->setMinimumWidth( 260 );
        commandEdit->hide();
        instrumentShell->addStatusWidget( commandEdit );

        connect( ui->actionCalibrateOffset, &QAction::toggled, this, [ this, dsoControl, scope ]( bool active ) {
            if ( active )
                active = ( QMessageBox::Apply ==
                           QMessageBox::information( this, tr( "Calibrate Offset" ),
                                                     tr( "Short-circuit both inputs and slowly select all voltage gain settings" ),
                                                     QMessageBox::Apply | QMessageBox::Abort, QMessageBox::Abort ) );
            if ( verboseLevel > 2 )
                qDebug() << "  Calibrate offset" << active;
            ui->actionCalibrateOffset->setChecked( active );
            dsoControl->calibrateOffset( active );
            scope->liveCalibrationActive = active;
        } );

        // disable calibration e.g. if zero signal too noisy or offset too big
        connect( dsoControl, &HantekDsoControl::liveCalibrationError, this, [ this, scope ]() {
            if ( verboseLevel > 2 )
                qDebug() << "  Live calibration error";
            scope->liveCalibrationActive = false;           // set incactive first to avoid ..
            ui->actionCalibrateOffset->setChecked( false ); // .. calibration storage actions
        } );

        connect( ui->actionManualCommand, &QAction::toggled, this, [ this ]( bool checked ) {
            commandEdit->setVisible( checked );
            if ( checked )
                commandEdit->setFocus();
        } );

        connect( commandEdit, &QLineEdit::returnPressed, this, [ this, dsoControl ]() {
            Dso::ErrorCode errorCode = dsoControl->stringCommand( commandEdit->text() );
            commandEdit->clear();
            ui->actionManualCommand->setChecked( false );
            if ( errorCode != Dso::ErrorCode::NONE )
                instrumentShell->showMessage( tr( "Invalid command" ), 3000 );
        } );

        QMenu *deviceMenu = InstrumentUi::popupMenu( this );
        QAction *identity = deviceMenu->addAction( tr( "%1 · serial %2 · FW %3" )
                                                       .arg( dsoControl->getModel()->name, dsoSettings->deviceID )
                                                       .arg( dsoControl->getDevice()->getFwVersion(), 4, 16, QChar( '0' ) ) );
        identity->setEnabled( false );
        deviceMenu->addSeparator();
        deviceMenu->addAction( ui->actionCalibrateOffset );
        deviceMenu->addAction( ui->actionManualCommand );
        instrumentShell->setDeviceMenu( deviceMenu );

    } else { // do not show these actions
        ui->actionCalibrateOffset->setVisible( false );
        ui->actionManualCommand->setVisible( false );
    }

    // Connect signals that display text in statusbar
    connect( dsoControl, &HantekDsoControl::statusMessage, this, [ this ]( QString text, int timeout ) {
        ui->actionManualCommand->setChecked( false );
        instrumentShell->showMessage( text, timeout );
    } );

    connect( dsoControl, &HantekDsoControl::samplerateCalculated, this, [ this ]( double samplerate ) {
        dsoSettings->scope.horizontal.samplerate = samplerate;
        ui->actionRefresh->setVisible( Dso::TriggerMode::ROLL == dsoSettings->scope.trigger.mode && samplerate < 10e3 );
    } );

    // Started/stopped signals from oscilloscope
    auto showRunState = [ this ]( bool running ) {
        ui->actionSampling->setIcon( menuIcon( running ? "pause" : "play" ) );
        ui->actionSampling->setText( running ? tr( "&Stop" ) : tr( "&Run" ) );
    };
    connect( dsoControl, &HantekDsoControl::showSamplingStatus, this, showRunState );
    connect( ui->actionSampling, &QAction::triggered, this, [ this, dsoControl ] {
        const bool run = !instrumentShell->isSampling();
        if ( run && resumeModeAfterSingle && dsoSettings->scope.trigger.mode == Dso::TriggerMode::SINGLE ) {
            const Dso::TriggerMode mode = *resumeModeAfterSingle;
            resumeModeAfterSingle.reset();
            dsoSettings->scope.trigger.mode = mode;
            instrumentShell->inspectorPanel()->setTriggerMode( mode );
            QMetaObject::invokeMethod(
                dsoControl, [ dsoControl, mode ] { dsoControl->setTriggerMode( mode ); }, Qt::QueuedConnection );
            return;
        }
        QMetaObject::invokeMethod(
            dsoControl, [ dsoControl, run ] { dsoControl->enableSamplingUI( run ); }, Qt::QueuedConnection );
    } );
    showRunState( dsoControl->isSamplingUI() );

    connect( ui->actionRefresh, &QAction::triggered, dsoControl, &HantekDsoControl::restartSampling );
    ui->actionRefresh->setVisible( false );


    auto *inspector = instrumentShell->inspectorPanel();
    auto *canvas = instrumentShell->canvas();
    connect( dsoControl, &HantekDsoControl::samplerateSet, inspector,
             [ inspector ]( int, const QList< double > &steps ) { inspector->setSamplerateSteps( steps ); } );
    inspector->setWindowFunction( dsoSettings->analysis.spectrumWindow );
    connect( inspector, &Inspector::windowFunctionChanged, this,
             [ this ]( Dso::WindowFunction window ) { dsoSettings->analysis.spectrumWindow = window; } );
    connect( inspector, &Inspector::triggerModeChanged, this, [ this ]( Dso::TriggerMode mode ) {
        ui->actionRefresh->setVisible( Dso::TriggerMode::ROLL == mode && dsoSettings->scope.horizontal.samplerate < 10e3 );
    } );
    connect( inspector, &Inspector::demoWaveformChanged, dsoControl, &HantekDsoControl::setDemoWaveform );
    connect( instrumentShell, &InstrumentShell::runStopRequested, ui->actionSampling, &QAction::trigger );
    connect( dsoControl, &HantekDsoControl::showSamplingStatus, instrumentShell, &InstrumentShell::setSampling );
    instrumentShell->setSampling( dsoControl->isSamplingUI() );
    connect( instrumentShell, &InstrumentShell::singleRequested, this, [ this, dsoControl, scope, inspector ] {
        if ( scope->trigger.mode != Dso::TriggerMode::SINGLE )
            resumeModeAfterSingle = scope->trigger.mode;
        scope->trigger.mode = Dso::TriggerMode::SINGLE;
        inspector->setTriggerMode( scope->trigger.mode );
        QMetaObject::invokeMethod(
            dsoControl,
            [ dsoControl ] {
                dsoControl->setTriggerMode( Dso::TriggerMode::SINGLE );
                dsoControl->enableSamplingUI( true );
                dsoControl->restartSampling();
            },
            Qt::QueuedConnection );
    } );
    connect( inspector, &Inspector::usedChannelChanged, dsoControl, [ dsoControl, scope, spec ]( ChannelID, unsigned ) {
        const bool math = scope->voltage[ spec->channels ].used;
        for ( ChannelID ch = 0; ch < spec->channels; ++ch )
            dsoControl->setChannelUsed( ch, math || scope->anyUsed( ch ) );
    } );
    connect( inspector, &Inspector::usedChannelChanged, instrumentShell, &InstrumentShell::updateChannelChrome );
    connect( inspector, &Inspector::gainChanged, dsoControl, [ dsoControl, spec ]( ChannelID ch, double gain ) {
        if ( ch < spec->channels )
            dsoControl->setGain( ch, gain );
    } );
    connect( inspector, &Inspector::gainChanged, instrumentShell, &InstrumentShell::updateChannelChrome );
    connect( inspector, &Inspector::gainChanged, inspector, [ inspector ] { inspector->updateTriggerLevel(); } );
    connect( inspector, &Inspector::probeAttnChanged, dsoControl, &HantekDsoControl::setProbe );
    connect( inspector, &Inspector::invertedChanged, dsoControl, &HantekDsoControl::setChannelInverted );
    connect( inspector, &Inspector::couplingChanged, dsoControl, &HantekDsoControl::setCoupling );
    connect( inspector, &Inspector::triggerModeChanged, dsoControl, &HantekDsoControl::setTriggerMode );
    connect( inspector, &Inspector::triggerModeChanged, this, [ this ] { resumeModeAfterSingle.reset(); } );
    connect( inspector, &Inspector::triggerSmoothChanged, dsoControl, &HantekDsoControl::setTriggerSmooth );
    connect( inspector, &Inspector::calfreqChanged, dsoControl, &HantekDsoControl::setCalFreq );
    connect( inspector, &Inspector::triggerSlopeChanged, dsoControl, &HantekDsoControl::setTriggerSlope );
    connect( inspector, &Inspector::triggerSourceChanged, dsoControl, &HantekDsoControl::setTriggerSource );
    connect( inspector, &Inspector::triggerLevelChanged, dsoControl, &HantekDsoControl::setTriggerLevel );
    connect( inspector, &Inspector::triggerLevelChanged, canvas, [ canvas ] { canvas->update(); } );
    connect( canvas, &ScopeCanvas::triggerPositionChanged, dsoControl, &HantekDsoControl::setTriggerPosition );
    connect( canvas, &ScopeCanvas::triggerLevelChanged, dsoControl, &HantekDsoControl::setTriggerLevel );
    connect( instrumentShell, &InstrumentShell::triggerCentered, dsoControl,
             [ dsoControl ] { dsoControl->setTriggerPosition( .5 ); } );
    auto timebaseSelected = [ this, scope, dsoControl ]( double value ) {
        scope->horizontal.timebase = value;
        instrumentShell->setTimebase( value );
        QMetaObject::invokeMethod(
            dsoControl, [ dsoControl, value ] { dsoControl->setRecordTime( value * DIVS_TIME ); }, Qt::QueuedConnection );
    };
    connect( inspector, &Inspector::timebaseSelected, this, timebaseSelected );
    connect( instrumentShell, &InstrumentShell::timebaseSelected, this, timebaseSelected );
    connect( inspector, &Inspector::samplerateChanged, dsoControl, &HantekDsoControl::setSamplerate );
    connect( dsoControl, &HantekDsoControl::samplerateCalculated, instrumentShell, &InstrumentShell::setSamplerate );
    connect( instrumentShell, &InstrumentShell::settingsRequested, ui->actionSettings, &QAction::trigger );
    auto *exportPopup = InstrumentUi::popupMenu( this );
    auto *svgExport = exportPopup->addAction( InstrumentUi::vectorIcon( "file" ), tr( "Vector plot…\tSVG" ) );
    auto *plotImage = exportPopup->addAction( InstrumentUi::vectorIcon( "image" ), tr( "Plot image…\tPNG / PDF" ) );
    auto *windowImage = exportPopup->addAction( InstrumentUi::vectorIcon( "panel" ), tr( "Window image…\tPNG / PDF" ) );
    exportPopup->addSeparator();
    auto *csv = exportPopup->addAction( InstrumentUi::vectorIcon( "table" ), tr( "Capture data…\tCSV" ) );
    auto *json = exportPopup->addAction( InstrumentUi::vectorIcon( "code" ), tr( "Capture data…\tJSON" ) );
    exportPopup->addSeparator();
    auto *print = exportPopup->addAction( InstrumentUi::vectorIcon( "print" ), tr( "Print plot…" ) );
    connect( svgExport, &QAction::triggered, this, &MainWindow::exportSvg );
    connect( plotImage, &QAction::triggered, this, [ this ] { screenShot( HARDCOPY ); } );
    connect( windowImage, &QAction::triggered, this, [ this ] { screenShot( SCREENSHOT ); } );
    connect( csv, &QAction::triggered, this, [ this ] { exportData( false ); } );
    connect( json, &QAction::triggered, this, [ this ] { exportData( true ); } );
    connect( print, &QAction::triggered, this, [ this ] { screenShot( PRINTER ); } );
    connect( exportPopup, &QMenu::aboutToShow, this, [ canvas, csv, json, svgExport ] {
        const bool ready = bool( canvas->data() );
        csv->setEnabled( ready );
        json->setEnabled( ready );
        svgExport->setEnabled( ready );
    } );
    instrumentShell->setExportMenu( exportPopup );
    connect( instrumentShell, &InstrumentShell::autoSetupRequested, this,
             [ this, dsoControl, scope, spec, canvas, timebaseSelected ] {
                 auto data = canvas->data();
                 if ( !data )
                     return;
                 for ( ChannelID ch = 0; ch < spec->channels && ch < data->channelCount(); ++ch ) {
                     if ( !scope->voltage[ ch ].used )
                         continue;
                     const auto *d = data->data( ch );
                     const double desired = std::max( .02, ( d->vmax - d->vmin ) / 4.0 ) / scope->voltage[ ch ].probeAttn;
                     auto it = std::lower_bound( scope->gainSteps.begin(), scope->gainSteps.end(), desired );
                     scope->voltage[ ch ].gainStepIndex =
                         unsigned( std::min( size_t( it - scope->gainSteps.begin() ), scope->gainSteps.size() - 1 ) );
                     scope->voltage[ ch ].offset = ( ch == 0 ? 1.7 : -1.7 ) - ( d->vmax + d->vmin ) / 2 / scope->gain( ch );
                     scope->voltage[ ch ].offset = std::clamp( scope->voltage[ ch ].offset, -3.5, 3.5 );
                     scope->voltage[ ch ].trigger = ( d->vmax + d->vmin ) / 2;
                     const double gain = scope->gain( ch ), level = scope->voltage[ ch ].trigger;
                     QMetaObject::invokeMethod(
                         dsoControl,
                         [ dsoControl, ch, gain, level ] {
                             dsoControl->setGain( ch, gain );
                             dsoControl->setTriggerLevel( ch, level );
                         },
                         Qt::QueuedConnection );
                 }
                 scope->trigger.position = .5;
                 scope->trigger.mode = Dso::TriggerMode::AUTO;
                 scope->trigger.source = scope->voltage[ 0 ].used ? 0 : 1;
                 scope->trigger.slope = Dso::Slope::Positive;
                 const double frequency = data->data( scope->trigger.source )->frequency;
                 if ( frequency > 0 && std::isfinite( frequency ) ) {
                     const double wanted = .5 / frequency;
                     const double exponent = std::pow( 10, std::floor( std::log10( wanted ) ) );
                     const double mantissa = wanted / exponent;
                     timebaseSelected( std::clamp( ( mantissa <= 1   ? 1
                                                     : mantissa <= 2 ? 2
                                                     : mantissa <= 5 ? 5
                                                                     : 10 ) *
                                                       exponent,
                                                   1e-6, 1.0 ) );
                 }
                 QMetaObject::invokeMethod(
                     dsoControl,
                     [ dsoControl, scope ] {
                         dsoControl->setTriggerPosition( .5 );
                         dsoControl->setTriggerSource( scope->trigger.source );
                         dsoControl->setTriggerSlope( Dso::Slope::Positive );
                         dsoControl->setTriggerMode( Dso::TriggerMode::AUTO );
                     },
                     Qt::QueuedConnection );
                 dsoSettings->view.zoom = false;
                 instrumentShell->syncSettings();
             } );
    connect( this, &MainWindow::settingsLoaded, instrumentShell, &InstrumentShell::syncSettings );

    connect( this, &MainWindow::settingsLoaded, dsoControl, &HantekDsoControl::applySettings );

    connect( ui->actionOpen, &QAction::triggered, this, [ this, spec ]() {
        QString configFileName = QFileDialog::getOpenFileName( this, tr( "Open file" ), "", tr( "Settings (*.conf)" ), nullptr,
                                                               QFileDialog::DontUseNativeDialog );
        if ( !configFileName.isEmpty() ) {
            if ( !dsoSettings->loadFromFile( configFileName ) ) {
                QMessageBox::warning( this, tr( "Open settings" ),
                                      tr( "%1 could not be loaded. It is unreadable or was written by an incompatible "
                                          "version; the current settings are unchanged." )
                                          .arg( QDir::toNativeSeparators( configFileName ) ) );
                return;
            }
            restoreGeometry( dsoSettings->mainWindowGeometry );
            restoreState( dsoSettings->mainWindowState );

            emit settingsLoaded( &dsoSettings->scope, spec );

            instrumentShell->setTimebase( dsoSettings->scope.horizontal.timebase );
            instrumentShell->updateChannelChrome();
            instrumentShell->setDocumentName( QFileInfo( configFileName ).completeBaseName() );
            instrumentShell->showMessage( tr( "Loaded %1" ).arg( QDir::toNativeSeparators( configFileName ) ), 4000 );
        }
    } );

    connect( ui->actionSave, &QAction::triggered, this, [ this ]() {
        dsoSettings->mainWindowGeometry = saveGeometry();
        dsoSettings->mainWindowState = saveState();
        dsoSettings->save();
        instrumentShell->showMessage( tr( "Settings saved" ), 3000 );
    } );

    connect( ui->actionSave_as, &QAction::triggered, this, [ this ]() {
        QString configFileName = QFileDialog::getSaveFileName( this, tr( "Save settings" ), "", tr( "Settings (*.conf)" ), nullptr,
                                                               QFileDialog::DontUseNativeDialog );
        if ( configFileName.isEmpty() )
            return;
        if ( !configFileName.endsWith( ".conf" ) )
            configFileName.append( ".conf" );
        dsoSettings->mainWindowGeometry = saveGeometry();
        dsoSettings->mainWindowState = saveState();
        dsoSettings->saveToFile( configFileName );
        instrumentShell->setDocumentName( QFileInfo( configFileName ).completeBaseName() );
        instrumentShell->showMessage( tr( "Saved %1" ).arg( QDir::toNativeSeparators( configFileName ) ), 4000 );
    } );

    connect( ui->actionExit, &QAction::triggered, this, &QWidget::close );

    connect( ui->actionSettings, &QAction::triggered, this, [ this ]() {
        dsoSettings->mainWindowGeometry = saveGeometry();
        dsoSettings->mainWindowState = saveState();

        DsoConfigDialog *configDialog = new DsoConfigDialog( dsoSettings, this );
        configDialog->addPage( tr( "MCP server" ), "code", tr( "Let Claude Code and other MCP clients read and drive the oscilloscope." ),
                               buildMcpPage() );
        connect( configDialog, &DsoConfigDialog::appearancePreview, instrumentShell, &InstrumentShell::setDarkMode );
        connect( configDialog, &DsoConfigDialog::settingsApplied, instrumentShell, &InstrumentShell::syncSettings );
        connect( configDialog, &DsoConfigDialog::settingsApplied, this, [ this ] {
            instrumentShell->inspectorPanel()->setWindowFunction( dsoSettings->analysis.spectrumWindow );
            syncMenuChecks();
        } );
        configDialog->setModal( true );
        configDialog->show();
    } );

    connect( ui->actionUserManual, &QAction::triggered, this, [ this ]() { openDocument( UserManualName ); } );

    connect( ui->actionACmodification, &QAction::triggered, this, [ this ]() { openDocument( ACModificationName ); } );

    connect( ui->actionFrequencyGeneratorModification, &QAction::triggered, this,
             [ this ]() { openDocument( FrequencyGeneratorModificationName ); } );

    connect( ui->actionAbout, &QAction::triggered, this, [ this ]() {
        QString deviceSpec = dsoSettings->deviceName == "DEMO"
                                 ? tr( "<p>Demo Mode</p>" )
                                 : tr( "<p>Device: %1 (%2), FW%3</p>" )
                                       .arg( dsoSettings->deviceName, dsoSettings->deviceID ) // device type, ser. num
                                       .arg( dsoSettings->deviceFW, 4, 16,
                                             QChar( '0' ) ); // FW version
        QMessageBox::about(
            this, QString( "%1 (%2)" ).arg( QCoreApplication::applicationName(), VERSION ),
            QString( tr( "<p>Open source software for Hantek6022 USB oscilloscopes</p>"
                         "<p>Maintainer: Martin Homuth-Rosemann</p>"
                         "<p>Copyright &copy; 2010, 2011 Oliver Haag</p>"
                         "<p>Copyright &copy; 2012-%1 OpenHantek community<br/>"
                         "<a href='https://github.com/OpenHantek'>https://github.com/OpenHantek</a></p>"
                         "<p>Open source firmware copyright &copy; 2019-%1 Martin Homuth-Rosemann<br/>"
                         "<a href='https://github.com/Ho-Ro/Hantek6022API'>https://github.com/Ho-Ro/Hantek6022API</a></p>" ) )
                    .arg( QDate::currentDate().year() ) // latest year for (c)

                + deviceSpec // "DEVICE (SERIALNUMBER) FW_VERSION" or "Demo Mode"

                + tr( "<p>Qt version: %1</p>" ).arg( qVersion() ) +
                tr( "<p>Running since %1 seconds.</p>" ).arg( elapsedTime.elapsed() / 1000 ) );
    } );

    connect( ui->actionAboutQt, &QAction::triggered, this, [ this ]() {
        QMessageBox::aboutQt( this, QString( "%1 (%2)" ).arg( QCoreApplication::applicationName(), VERSION ) );
    } );

    emit settingsLoaded( &dsoSettings->scope, spec ); // trigger the previously connected docks, widgets, etc.

    instrumentShell->setTimebase( dsoSettings->scope.horizontal.timebase );
    instrumentShell->updateChannelChrome();
    setupMenus();
    setupMcp( spec );
}


void MainWindow::setupMenus() {
    InstrumentShell *shell = instrumentShell;
    ScopeCanvas *canvas = shell->canvas();
    const QList< QPair< QAction *, const char * > > icons = {
        { ui->actionOpen, "folder" },
        { ui->actionSave, "save" },
        { ui->actionSettings, "sliders" },
        { ui->actionViewScope, "wave" },
        { ui->actionViewSpectrum, "spectrum" },
        { ui->actionViewXY, "xy" },
        { ui->actionTimeCursors, "cursor" },
        { ui->actionLevelCursors, "level" },
        { ui->actionZoom, "zoom" },
        { ui->actionGrid, "grid" },
        { ui->actionPhosphor, "glow" },
        { ui->actionHistogram, "histogram" },
        { ui->actionInspector, "panel" },
        { ui->actionDarkMode, "moon" },
        { ui->actionSingle, "single" },
        { ui->actionAutoSetup, "auto" },
        { ui->actionRefresh, "reset" },
        { ui->actionTimebaseShorter, "minus" },
        { ui->actionTimebaseLonger, "plus" },
        { ui->actionManualCommand, "code" },
        { ui->actionShortcuts, "help" },
        { ui->actionUserManual, "book" },
        { ui->actionACmodification, "book" },
        { ui->actionFrequencyGeneratorModification, "book" },
    };
    for ( const auto &[ action, name ] : icons )
        action->setIcon( menuIcon( name ) );

    auto addExport = [ this ]( const char *icon, const QString &text, const QKeySequence &key, auto handler ) {
        QAction *action = ui->menuExport->addAction( menuIcon( icon ), text );
        action->setMenuRole( QAction::NoRole );
        action->setShortcut( key );
        connect( action, &QAction::triggered, this, handler );
        return action;
    };
    QAction *svg = addExport( "file", tr( "Plot as &SVG…" ), QKeySequence(), [ this ] { exportSvg(); } );
    addExport( "image", tr( "Plot as &Image…" ), QKeySequence( tr( "Ctrl+E" ) ), [ this ] { screenShot( HARDCOPY ); } );
    addExport( "panel", tr( "&Window as Image…" ), QKeySequence(), [ this ] { screenShot( SCREENSHOT ); } );
    ui->menuExport->addSeparator();
    QAction *csv = addExport( "table", tr( "Capture as &CSV…" ), QKeySequence(), [ this ] { exportData( false ); } );
    QAction *json = addExport( "code", tr( "Capture as &JSON…" ), QKeySequence(), [ this ] { exportData( true ); } );
    ui->menuExport->addSeparator();
    addExport( "camera", tr( "&Quick Save Plot Image" ), QKeySequence( tr( "Ctrl+Shift+E" ) ), [ this ] { quickSavePlot(); } );
    ui->menuExport->addSeparator();
    addExport( "print", tr( "&Print Plot…" ), QKeySequence( QKeySequence::Print ), [ this ] { screenShot( PRINTER ); } );
    connect( ui->menuExport, &QMenu::aboutToShow, this, [ canvas, svg, csv, json ] {
        const bool ready = bool( canvas->data() );
        svg->setEnabled( ready );
        csv->setEnabled( ready );
        json->setEnabled( ready );
    } );

    auto *viewModes = new QActionGroup( this );
    const QList< QAction * > modes = { ui->actionViewScope, ui->actionViewSpectrum, ui->actionViewXY };
    for ( int mode = 0; mode < modes.size(); ++mode ) {
        viewModes->addAction( modes[ mode ] );
        connect( modes[ mode ], &QAction::triggered, shell, [ shell, mode ] { shell->setViewMode( mode ); } );
    }
    connect( shell, &InstrumentShell::viewModeChanged, this, &MainWindow::syncMenuChecks );
    connect( ui->actionTimeCursors, &QAction::triggered, shell, &InstrumentShell::setCursors );
    connect( shell, &InstrumentShell::cursorsToggled, ui->actionTimeCursors, &QAction::setChecked );
    connect( ui->actionLevelCursors, &QAction::triggered, shell, &InstrumentShell::setVoltageCursors );
    connect( shell, &InstrumentShell::voltageCursorsToggled, ui->actionLevelCursors, &QAction::setChecked );
    connect( ui->actionZoom, &QAction::triggered, shell, &InstrumentShell::setZoom );
    connect( shell, &InstrumentShell::zoomToggled, ui->actionZoom, &QAction::setChecked );
    connect( ui->actionGrid, &QAction::triggered, shell, &InstrumentShell::setGridVisible );
    connect( shell, &InstrumentShell::gridToggled, ui->actionGrid, &QAction::setChecked );
    connect( ui->actionInspector, &QAction::triggered, shell, &InstrumentShell::setInspectorVisible );
    connect( shell, &InstrumentShell::inspectorToggled, ui->actionInspector, &QAction::setChecked );
    connect( ui->actionDarkMode, &QAction::triggered, shell, &InstrumentShell::setDarkMode );
    connect( shell, &InstrumentShell::darkModeChanged, ui->actionDarkMode, &QAction::setChecked );
    connect( ui->actionPhosphor, &QAction::triggered, this, [ this, canvas ]( bool on ) {
        dsoSettings->view.digitalPhosphor = on;
        canvas->refreshHandles();
    } );
    connect( ui->actionHistogram, &QAction::triggered, this, [ this, canvas ]( bool on ) {
        dsoSettings->scope.histogram = on;
        canvas->update();
    } );
    connect( this, &MainWindow::settingsLoaded, this, &MainWindow::syncMenuChecks );
    connect( shell, &InstrumentShell::displayOptionsChanged, this, &MainWindow::syncMenuChecks );

    connect( ui->actionSingle, &QAction::triggered, shell, &InstrumentShell::requestSingle );
    connect( ui->actionAutoSetup, &QAction::triggered, shell, &InstrumentShell::requestAutoSetup );
    connect( ui->actionTimebaseShorter, &QAction::triggered, shell, [ shell ] { shell->stepTimebase( -1 ); } );
    ui->actionTimebaseLonger->setShortcuts( { QKeySequence( Qt::Key_Plus ), QKeySequence( Qt::Key_Equal ) } );
    connect( ui->actionTimebaseLonger, &QAction::triggered, shell, [ shell ] { shell->stepTimebase( 1 ); } );

    ui->actionShortcuts->setShortcuts( QKeySequence::HelpContents );
    connect( ui->actionShortcuts, &QAction::triggered, shell, &InstrumentShell::showShortcuts );

    addActions( { ui->actionSampling, ui->actionSingle, ui->actionAutoSetup, ui->actionRefresh, ui->actionTimebaseShorter,
                  ui->actionTimebaseLonger, ui->actionViewScope, ui->actionViewSpectrum, ui->actionViewXY,
                  ui->actionTimeCursors, ui->actionLevelCursors, ui->actionZoom, ui->actionGrid, ui->actionPhosphor,
                  ui->actionHistogram, ui->actionInspector } );
    deviceCommandActions << ui->actionSingle << ui->actionAutoSetup;
    syncMenuChecks();
}


void MainWindow::syncMenuChecks() {
    const DsoSettingsView &view = dsoSettings->view;
    const int mode = std::clamp( view.viewMode, 0, 2 );
    const QList< QAction * > modes = { ui->actionViewScope, ui->actionViewSpectrum, ui->actionViewXY };
    modes[ mode ]->setChecked( true );
    ui->actionTimeCursors->setEnabled( mode != 2 );
    ui->actionLevelCursors->setEnabled( mode != 2 );
    ui->actionZoom->setEnabled( mode == 0 );
    ui->actionHistogram->setEnabled( mode == 0 );
    ui->actionTimeCursors->setChecked( view.cursorsVisible );
    ui->actionLevelCursors->setChecked( view.voltageCursorsVisible );
    ui->actionZoom->setChecked( view.zoom );
    ui->actionGrid->setChecked( view.gridVisible );
    ui->actionPhosphor->setChecked( view.digitalPhosphor );
    ui->actionHistogram->setChecked( dsoSettings->scope.histogram );
    ui->actionInspector->setChecked( view.inspectorVisible );
    ui->actionDarkMode->setChecked( instrumentTheme().dark );
}


void MainWindow::exportSvg() {
    QString path = QFileDialog::getSaveFileName( this, tr( "Export vector plot" ), QDir( lastSaveAsDir ).filePath( "OpenHantek.svg" ),
                                                 tr( "Scalable vector graphics (*.svg)" ) );
    if ( path.isEmpty() )
        return;
    if ( !path.endsWith( ".svg", Qt::CaseInsensitive ) )
        path += ".svg";
    lastSaveAsDir = QFileInfo( path ).absolutePath();
    if ( !instrumentShell->canvas()->exportSvg( path ) )
        QMessageBox::warning( this, tr( "Export failed" ),
                              tr( "%1 could not be written." ).arg( QDir::toNativeSeparators( path ) ) );
}


void MainWindow::exportData( bool json ) {
    const auto data = instrumentShell->canvas()->data();
    if ( !data ) {
        instrumentShell->showMessage( tr( "Nothing captured yet" ), 3000 );
        return;
    }
    ExporterCSV csv;
    ExporterJSON jsonExporter;
    ExporterInterface &snapshot = json ? static_cast< ExporterInterface & >( jsonExporter ) : csv;
    snapshot.create( exporterRegistry );
    snapshot.samples( data );
    snapshot.save();
}


void MainWindow::quickSavePlot() {
    QDir dir( QStandardPaths::writableLocation( QStandardPaths::PicturesLocation ) );
    if ( dir.path().isEmpty() || dir.path() == "." )
        dir = QDir::home();
    if ( !dir.mkpath( "OpenHantek" ) || !dir.cd( "OpenHantek" ) ) {
        QMessageBox::warning( this, tr( "Quick save" ),
                              tr( "The folder %1 could not be created." ).arg( QDir::toNativeSeparators( dir.filePath( "OpenHantek" ) ) ) );
        return;
    }
    screenShot( HARDCOPY, dir.absolutePath() );
}


void MainWindow::setupMcp( const Dso::ControlSpecification *spec ) {
    mcpServer = new McpServer( this );
    mcpServer->setServerVersion( QString::fromLatin1( VERSION ) );
    mcpServer->setInstructions( scopeToolInstructions() );
    registerScopeTools( mcpServer, { instrumentShell, &dsoSettings->scope, &dsoSettings->view, spec, dsoSettings->deviceName } );

    QSettings global;
    QString token = global.value( "mcp/token" ).toString();
    if ( token.size() < 32 ) {
        token.clear();
        for ( int i = 0; i < 4; ++i )
            token += QString::number( QRandomGenerator::system()->generate(), 16 ).rightJustified( 8, '0' );
        global.setValue( "mcp/token", token );
    }
    mcpServer->setToken( token );
    mcpPort = quint16( std::clamp( global.value( "mcp/port", 47321 ).toInt(), 1024, 65535 ) );

    if ( global.value( "mcp/enabled", false ).toBool() )
        setMcpEnabled( true, false );
}


void MainWindow::copyMcpCommand() {
    const QString endpoint = QStringLiteral( "http://127.0.0.1:%1/mcp" ).arg( mcpServer->isListening() ? mcpServer->port() : mcpPort );
    QGuiApplication::clipboard()->setText(
        QStringLiteral( "claude mcp add --transport http openhantek %1 --header \"Authorization: Bearer %2\"" )
            .arg( endpoint, mcpServer->accessToken() ) );
    instrumentShell->showMessage( mcpServer->isListening()
                                      ? tr( "Copied; run it in a terminal to add this oscilloscope to Claude Code" )
                                      : tr( "Copied; also enable the MCP server, or Claude Code cannot connect" ),
                                  6000 );
}


QWidget *MainWindow::buildMcpPage() {
    auto *page = new QWidget();
    auto *layout = new QVBoxLayout( page );
    layout->setContentsMargins( 0, 0, 0, 0 );
    layout->setSpacing( 16 );

    auto *serverBox = new QGroupBox( tr( "Server" ) );
    auto *box = new QGridLayout( serverBox );
    box->setHorizontalSpacing( 14 );
    box->setVerticalSpacing( 12 );
    box->setColumnStretch( 1, 1 );
    auto *enable = new QCheckBox( tr( "Enable the MCP server" ) );
    enable->setObjectName( "mcpEnabled" );
    box->addWidget( enable, 0, 0, 1, 3 );
    auto *explanation = InstrumentUi::label( tr( "Claude Code and other MCP clients can then read measurements and waveforms, change "
                                                 "the setup, and switch the view or zoom so you see what they found." ),
                                             "settingsHint" );
    explanation->setWordWrap( true );
    box->addWidget( explanation, 1, 0, 1, 3 );
    box->addWidget( InstrumentUi::label( tr( "Status" ), "smallLabel" ), 2, 0 );
    auto *status = InstrumentUi::label( QString(), "monoValue" );
    status->setAccessibleName( tr( "MCP server status" ) );
    box->addWidget( status, 2, 1, 1, 2 );
    box->addWidget( InstrumentUi::label( tr( "Port" ), "smallLabel" ), 3, 0 );
    auto *port = new QSpinBox();
    port->setAccessibleName( tr( "MCP port" ) );
    port->setRange( 1024, 65535 );
    port->setValue( mcpPort );
    port->setFixedWidth( 110 );
    box->addWidget( port, 3, 1, Qt::AlignLeft );
    box->addWidget( InstrumentUi::label( tr( "Address" ), "smallLabel" ), 4, 0 );
    auto *address = InstrumentUi::label( QString(), "monoValue" );
    address->setTextInteractionFlags( Qt::TextSelectableByMouse );
    box->addWidget( address, 4, 1 );
    auto *copy = new QPushButton( tr( "Copy Claude Code command" ) );
    copy->setObjectName( "mcpCopyCommand" );
    box->addWidget( copy, 5, 0, 1, 3, Qt::AlignLeft );
    auto *note = InstrumentUi::label( tr( "Listens on 127.0.0.1 only. Every request must carry this app's access token, which "
                                          "the copied command includes. Changes on this page apply immediately." ),
                                      "settingsHint" );
    note->setWordWrap( true );
    box->addWidget( note, 6, 0, 1, 3 );
    layout->addWidget( serverBox );
    layout->addStretch();

    auto refresh = [ this, enable, status, address ] {
        QSignalBlocker blocker( enable );
        enable->setChecked( mcpServer->isListening() );
        status->setText( mcpServer->isListening() ? tr( "Listening" ) : tr( "Off" ) );
        address->setText( QStringLiteral( "http://127.0.0.1:%1/mcp" ).arg( mcpServer->isListening() ? mcpServer->port() : mcpPort ) );
    };
    refresh();
    connect( mcpServer, &McpServer::listeningChanged, page, refresh );
    connect( enable, &QCheckBox::toggled, page, [ this, refresh ]( bool on ) {
        setMcpEnabled( on, true );
        refresh();
    } );
    connect( port, &QSpinBox::editingFinished, page, [ this, port, refresh ] {
        if ( quint16( port->value() ) == mcpPort )
            return;
        mcpPort = quint16( port->value() );
        QSettings().setValue( "mcp/port", int( mcpPort ) );
        if ( mcpServer->isListening() ) {
            mcpServer->close();
            setMcpEnabled( true, false );
        }
        refresh();
    } );
    connect( copy, &QPushButton::clicked, this, &MainWindow::copyMcpCommand );
    return page;
}


void MainWindow::setMcpEnabled( bool enabled, bool remember ) {
    if ( enabled && !mcpServer->isListening() && !mcpServer->listen( mcpPort ) ) {
        instrumentShell->showMessage( tr( "MCP server could not listen on port %1: %2" ).arg( mcpPort ).arg( mcpServer->errorString() ),
                                      8000 );
        return;
    }
    if ( !enabled )
        mcpServer->close();
    if ( remember )
        QSettings().setValue( "mcp/enabled", enabled );
    if ( enabled )
        instrumentShell->showMessage( tr( "MCP server listening at %1" ).arg( mcpServer->endpoint() ), 5000 );
}


void MainWindow::startMcpServer( quint16 port ) {
    mcpPort = port;
    if ( mcpServer->isListening() )
        mcpServer->close();
    setMcpEnabled( true, false );
}


MainWindow::~MainWindow() {
    if ( dsoSettings->scope.verboseLevel > 1 )
        qDebug() << " MainWindow::~MainWindow()";
    delete ui;
}


void MainWindow::showNewData( std::shared_ptr< PPresult > newData ) {
    if ( dsoSettings->scope.verboseLevel > 5 )
        qDebug() << "     MainWindow::showNewData()" << newData->tag;
    instrumentShell->showNew( newData );
}


void MainWindow::exporterStatusChanged( const QString &exporterName, const QString &status ) {
    if ( dsoSettings->scope.verboseLevel > 3 )
        qDebug() << "   MainWindow::exporterStatusChanged()" << exporterName << status;
    instrumentShell->showMessage( tr( "%1: %2" ).arg( exporterName, status ), 6000 );
}


void MainWindow::exporterProgressChanged() {
    if ( dsoSettings->scope.verboseLevel > 3 )
        qDebug() << "   MainWindow::exporterProgressChanged()";
    exporterRegistry->checkForWaitingExporters();
}


void MainWindow::deviceConnectionStateChanged( DeviceConnectionState state, const QString &message ) {
    const bool available = state == DeviceConnectionState::Connected;

    setDeviceCommandUiEnabled( available );

    if ( !available ) {
        QSignalBlocker calibrationBlocker( ui->actionCalibrateOffset );
        QSignalBlocker manualCommandBlocker( ui->actionManualCommand );
        ui->actionSampling->setIcon( menuIcon( "play" ) );
        ui->actionSampling->setText( tr( "&Run" ) );
        ui->actionCalibrateOffset->setChecked( false );
        ui->actionManualCommand->setChecked( false );
        if ( commandEdit )
            commandEdit->hide();
    }

    instrumentShell->setConnected( available, message );
}


void MainWindow::setDeviceCommandUiEnabled( bool enabled ) {
    for ( QWidget *widget : deviceCommandWidgets ) {
        if ( widget )
            widget->setEnabled( enabled );
    }

    for ( QAction *action : deviceCommandActions ) {
        if ( action )
            action->setEnabled( enabled );
    }

    if ( commandEdit )
        commandEdit->setEnabled( enabled );
}


// make screenshot (type == SCREENSHOT) from the complete program window with screen colors ...
// ... or a printable hardcopy (type == HARDCOPY) from the scope widget only ...
// ... with printer colors and scaled to double height for zoomed screens ...
// ... or send this hardcopy directly to the printer (type == PRINTER).
void MainWindow::screenShot( screenshotType_t screenshotType, const QString &autoSaveDir ) {
    if ( dsoSettings->scope.verboseLevel > 2 )
        qDebug() << "  MainWindow::screenShot()" << screenshotType << autoSaveDir;
    QWidget *activeWindow =
        screenshotType == SCREENSHOT ? static_cast< QWidget * >( this ) : static_cast< QWidget * >( instrumentShell->canvas() );
    QPixmap screenshot( activeWindow->size() ); // prepare a pixmap with the correct size
    int sw = screenshot.width();
    int sh = screenshot.height();
    if ( dsoSettings->scope.verboseLevel > 3 )
        qDebug() << "   screenshot size:" << sw << "x" << sh;

    int exportScale = dsoSettings->view.exportScaleValue;
    if ( exportScale > 1 ) { // upscale - e.g. for HiDPI downscaled screen
        screenshot.setDevicePixelRatio( exportScale );
        screenshot = screenshot.scaled( sw *= exportScale, sh *= exportScale );
        if ( dsoSettings->scope.verboseLevel > 3 )
            qDebug() << "   screenshot size scaled:" << sw << "x" << sh;
    }

    QDateTime now = QDateTime::currentDateTime();
    QString docName = now.toString( tr( "yyyy-MM-dd hh:mm:ss" ) );
    QString fileName = now.toString( tr( "yyyyMMdd_hhmmss" ) );
    fileName = QDir( autoSaveDir.isEmpty() ? lastSaveAsDir : autoSaveDir ).absoluteFilePath( "OpenHantek_" + fileName );
    statusBar()->showMessage( docName ); // show date in bottom line

    activeWindow->render( &screenshot ); // take the screenshot
    statusBar()->clearMessage();         // remove bottom line

    // here we have a screeshot, now handle the different destinations.
    QPrinter printer( QPrinter::HighResolution );
#if ( QT_VERSION >= QT_VERSION_CHECK( 5, 10, 0 ) )
    printer.setPdfVersion( QPrinter::PdfVersion_A1b );
#endif
#if ( QT_VERSION >= QT_VERSION_CHECK( 5, 15, 0 ) )
    printer.setPageSize( QPageSize( QPageSize::A4 ) );
#else
    printer.setPageSize( QPrinter::A4 );
#endif
    printer.setPageMargins( QMarginsF( 20, 20, 20, 20 ), QPageLayout::Millimeter );
    printer.setPageOrientation( sw > sh ? QPageLayout::Landscape : QPageLayout::Portrait );
    printer.setCreator( QCoreApplication::applicationName() );
    printer.setDocName( docName );

    if ( screenshotType != PRINTER ) { // save under filename
        QStringList filters;
        if ( !autoSaveDir.isEmpty() ) {
            QString target = fileName + ".png";
            for ( int copy = 2; QFileInfo::exists( target ); ++copy )
                target = QStringLiteral( "%1_%2.png" ).arg( fileName ).arg( copy );
            if ( screenshot.save( target ) )
                instrumentShell->showMessage( tr( "Saved %1" ).arg( QDir::toNativeSeparators( target ) ), 6000 );
            else
                QMessageBox::critical( this, QCoreApplication::applicationName(),
                                       tr( "Write error\n%1" ).arg( QDir::toNativeSeparators( target ) ) );
            return;
        }
        fileName += ".png";
        filters << tr( "Image (*.png *.jpg)" ) << tr( "Portable Document Format (*.pdf)" );
        QFileDialog fileDialog( this, tr( "Save Screenshot" ), fileName, filters.join( ";;" ) );
        fileDialog.setDefaultSuffix( "png" );
        fileDialog.setAcceptMode( QFileDialog::AcceptSave );
        if ( fileDialog.exec() != QDialog::Accepted )
            return;
        lastSaveAsDir = fileDialog.directory().absolutePath();
        fileName = fileDialog.selectedFiles().first();
        if ( filters.indexOf( fileDialog.selectedNameFilter() ) == 0 ) { // save as image
            if ( !screenshot.save( fileName ) )
                QMessageBox::critical( this, QCoreApplication::applicationName(),
                                       tr( "Write error\n%1" ).arg( QFileInfo{ fileName }.absoluteFilePath() ) );
            return;
        }

        // else create a *.pdf with a scaled and centered image
        printer.setOutputFormat( QPrinter::PdfFormat );
        printer.setOutputFileName( fileName );
        // supports screen resolution up to about 9600 x 9600 pixel
        int resolution = 75;
        printer.setResolution( resolution );
        int pw = printer.pageLayout().paintRectPixels( resolution ).width();
        int ph = printer.pageLayout().paintRectPixels( resolution ).height();
        int scale = qMin( pw / sw, ph / sh );
        while ( scale < 2 && resolution < 1200 ) {
            resolution *= 2;
            printer.setResolution( resolution );
            pw = printer.pageLayout().paintRectPixels( resolution ).width();
            ph = printer.pageLayout().paintRectPixels( resolution ).height();
            scale = qMin( pw / sw, ph / sh );
        }
    } else { // Show the printing dialog
        printer.setDocName( fileName + ".pdf" );
        QPrintDialog dialog( &printer );
        dialog.setWindowTitle( tr( "Print oscillograph" ) );
        if ( dialog.exec() != QDialog::Accepted ) {
            return;
        }
    }
    // send the pixmap to *.pdf or printer
    int pw = printer.pageLayout().paintRectPixels( printer.resolution() ).width();
    int ph = printer.pageLayout().paintRectPixels( printer.resolution() ).height();

    int scale = qMin( pw / sw, ph / sh );

    // qDebug() << sw << sh << pw << ph << scale << resolution;
    if ( scale < 1 )
        qDebug() << "Screenshot size too big, page will be cropped";
    else if ( scale > 1 ) // upscale accordingly
        screenshot = screenshot.scaled( sw *= scale, sh *= scale );
    printer.newPage();
    QPainter p( &printer );
    p.drawPixmap( ( pw - sw ) / 2, ( ph - sh ) / 2, screenshot ); // center the picture
    p.end();
}


bool MainWindow::openDocument( QString docName ) {
    QUrl url;
    if ( QFile( DocPath + docName ).exists() )
        url = QUrl::fromLocalFile( QFileInfo( DocPath + docName ).absoluteFilePath() );
    else
        url = QUrl( DocUrl + docName );
    if ( verboseLevel > 2 )
        qDebug() << "  " << url;
    return QDesktopServices::openUrl( url );
}


/// \brief Save the settings before exiting.
/// \param event The close event that should be handled.
void MainWindow::closeEvent( QCloseEvent *event ) {
    if ( dsoSettings->scope.verboseLevel > 2 )
        qDebug() << "  MainWindow::closeEvent()";
    if ( dsoSettings->alwaysSave ) {
        dsoSettings->mainWindowGeometry = saveGeometry();
        dsoSettings->mainWindowState = saveState();
        dsoSettings->save();
    }
    QMainWindow::closeEvent( event );
}
