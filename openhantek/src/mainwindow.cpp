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

#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QLoggingCategory>
#include <QMessageBox>
#include <QPainter>
#include <QPalette>
#include <QPrintDialog>
#include <QPrinter>
#include <QTimer>
#include <QValidator>

#include "OH_VERSION.h"

MainWindow::MainWindow( HantekDsoControl *dsoControl, DsoSettings *settings, ExporterRegistry *exporterRegistry, QWidget *parent )
    : QMainWindow( parent ), ui( new Ui::MainWindow ), dsoSettings( settings ), exporterRegistry( exporterRegistry ) {

    if ( dsoSettings->scope.verboseLevel > 1 )
        qDebug() << " MainWindow::MainWindow()";

    // suppress nasty warnings, e.g. "kf5.kio.core: Invalid URL ..." or "qt.qpa.xcb: QXcbConnection: XCB error: 3 (BadWindow) ..."
    QLoggingCategory::setFilterRules( "kf5.kio.core=false\nqt.qpa.xcb=false" );
    QVariantMap colorMap;
    QString iconPath = QString( ":/images/" );
    if ( QPalette().color( QPalette::Window ).lightness() < 128 ) { // automatic light/dark icon switch
        iconPath += "darktheme/";                                   // select top window icons accordingly
        colorMap.insert( "color-off", QColor( 208, 208, 208 ) );    // light grey normal
        colorMap.insert( "color-active", QColor( 255, 255, 255 ) ); // white when selected
    } else {
        iconPath += "lighttheme/";
    }
    elapsedTime.start();

    ui->setupUi( this );
    iconPause = QIcon( iconPath + "pause.svg" );
    iconPlay = QIcon( iconPath + "play.svg" );
    ui->actionSampling->setIcon( iconPause );
    QList< QKeySequence > shortcuts; // provide multiple shortcuts for ui->actionSampling.
    // 1st entry in list is shown as shortcut in menu
#ifdef Q_OS_WIN
    shortcuts << QKeySequence( Qt::Key::Key_Space );
#endif
    shortcuts << QKeySequence( Qt::Key::Key_Space );
    shortcuts << QKeySequence( Qt::Key::Key_Pause );
#ifndef Q_OS_WIN

#endif
    ui->actionSampling->setShortcuts( shortcuts );
    if ( dsoSettings->scope.toolTipVisible )
        ui->actionSampling->setToolTip( tr( "Start and stop the sampling" ) );
    else
        ui->actionSampling->setToolTip( QString() );
    ui->actionRefresh->setIcon( QIcon( iconPath + "refresh.svg" ) );
    ui->actionRefresh->setShortcut( Qt::Key::Key_R );
    if ( dsoSettings->scope.toolTipVisible )
        ui->actionRefresh->setToolTip( tr( "Refresh the screen trace for slow 'Roll' mode" ) );
    else
        ui->actionRefresh->setToolTip( QString() );
    ui->actionPhosphor->setIcon( QIcon( iconPath + "phosphor.svg" ) );
    ui->actionPhosphor->setShortcut( Qt::Key::Key_P );
    if ( dsoSettings->scope.toolTipVisible )
        ui->actionPhosphor->setToolTip( tr( "Let the traces fade out slowly" ) );
    else
        ui->actionPhosphor->setToolTip( QString() );
    ui->actionHistogram->setIcon( QIcon( iconPath + "histogram.svg" ) );
    ui->actionHistogram->setShortcut( Qt::Key::Key_H );
    if ( dsoSettings->scope.toolTipVisible )
        ui->actionHistogram->setToolTip( tr( "Show a histogram of the voltage levels on the right side of the trace" ) );
    else
        ui->actionHistogram->setToolTip( QString() );
    ui->actionZoom->setIcon( QIcon( iconPath + "zoom.svg" ) );
    ui->actionZoom->setShortcut( Qt::Key::Key_Z );
    if ( dsoSettings->scope.toolTipVisible )
        ui->actionZoom->setToolTip( tr( "Zoom the range between the markers '1' and '2'" ) );
    else
        ui->actionZoom->setToolTip( QString() );
    ui->actionMeasure->setIcon( QIcon( iconPath + "measure.svg" ) );
    ui->actionMeasure->setShortcut( Qt::Key::Key_M );
    if ( dsoSettings->scope.toolTipVisible )
        ui->actionMeasure->setToolTip( tr( "Enable cursor measurements" ) );
    else
        ui->actionMeasure->setToolTip( QString() );
    ui->actionOpen->setIcon( QIcon( iconPath + "open.svg" ) );
    ui->actionOpen->setToolTip( tr( "Load scope settings from a config file" ) );
    ui->actionSave->setIcon( QIcon( iconPath + "save.svg" ) );
    ui->actionSave->setToolTip( tr( "Save the scope settings to the default location" ) );
    ui->actionSave_as->setIcon( QIcon( iconPath + "save_as.svg" ) );
    ui->actionSave_as->setToolTip( tr( "Save the scope settings to a user defined file" ) );
    ui->actionExit->setIcon( QIcon( iconPath + "exit.svg" ) );
    ui->actionExit->setToolTip( tr( "Exit the application" ) );
    ui->actionSettings->setIcon( QIcon( iconPath + "settings.svg" ) );
    ui->actionSettings->setToolTip( tr( "Define scope settings, analysis parameters and colors" ) );
    ui->actionCalibrateOffset->setIcon( QIcon( iconPath + "offset.svg" ) );
    ui->actionCalibrateOffset->setToolTip( tr( "Short-circuit both inputs and slowly select all voltage gain settings" ) );
    ui->actionManualCommand->setIcon( QIcon( iconPath + "terminal.svg" ) );
    ui->actionManualCommand->setToolTip( tr( "Send low level commands directly to the scope: 'CC XX XX'" ) );
    ui->actionUserManual->setIcon( QIcon( iconPath + "book.svg" ) );
    ui->actionUserManual->setToolTip( tr( "Read the fine manual" ) );
    ui->actionACmodification->setIcon( QIcon( iconPath + "book.svg" ) );
    ui->actionACmodification->setToolTip( tr( "Documentation how to add HW for AC coupled inputs" ) );
    ui->actionFrequencyGeneratorModification->setIcon( QIcon( iconPath + "book.svg" ) );
    ui->actionFrequencyGeneratorModification->setToolTip(
        tr( "Documentation how to get jitter-free calibration frequency output" ) );
    ui->actionAbout->setIcon( QIcon( iconPath + "about.svg" ) );
    ui->actionAbout->setToolTip( tr( "Show info about the scope's HW and SW" ) );
    ui->actionAboutQt->setIcon( QIcon( iconPath + "qt.svg" ) );
    ui->actionAboutQt->setToolTip( tr( "Show info about Qt" ) );

    // Window title
    setWindowIcon( QIcon( ":/images/OpenHantek.png" ) );
    setWindowTitle( dsoControl->getDevice()->isRealHW()
                        ? tr( "OpenHantek6022 (%1) - Device %2 (FW%3)" )
                              .arg( QString::fromStdString( VERSION ), dsoControl->getModel()->name )
                              .arg( dsoControl->getDevice()->getFwVersion(), 4, 16, QChar( '0' ) )
                        : tr( "OpenHantek6022 (%1) - " ).arg( QString::fromStdString( VERSION ) ) + tr( "Demo Mode" ) );

#if ( QT_VERSION >= QT_VERSION_CHECK( 5, 6, 0 ) )
    setDockOptions( dockOptions() | QMainWindow::GroupedDragging );
#endif
    QAction *action;
    action = new QAction( QIcon( iconPath + "camera.svg" ), tr( "&Screenshot" ), this );
    action->setToolTip( tr( "Make an immediate screenshot of the program window and save it into the current directory" ) );
    connect( action, &QAction::triggered, this, [ this ]() { screenShot( SCREENSHOT, true ); } );
    ui->menuExport->addAction( action );

    action = new QAction( QIcon( iconPath + "clone.svg" ), tr( "&Hardcopy" ), this );
    action->setToolTip( tr( "Make an immediate (printable) hardcopy of the display and save it into the current directory" ) );
    connect( action, &QAction::triggered, this, [ this ]() {
        QTimer::singleShot( 20, this,[ this ]() { screenShot( HARDCOPY, true ); } );
    } );
    ui->menuExport->addAction( action );

    ui->menuExport->addSeparator();

    action = new QAction( QIcon( iconPath + "save_as.svg" ), tr( "Save Screenshot As .." ), this );
    action->setObjectName( "saveWindowImage" );
    action->setToolTip( tr( "Make a screenshot of the program window and define the storage location" ) );
    connect( action, &QAction::triggered, this, [ this ]() { screenShot( SCREENSHOT ); } );
    ui->menuExport->addAction( action );

    action = new QAction( QIcon( iconPath + "save_as.svg" ), tr( "Save Hardcopy As .." ), this );
    action->setObjectName( "savePlotImage" );
    action->setToolTip( tr( "Make a (printable) hardcopy of the display and define the storage location" ) );
    connect( action, &QAction::triggered, this, [ this ]() {
        QTimer::singleShot( 20, this,[ this ]() { screenShot( HARDCOPY ); } );
    } );
    ui->menuExport->addAction( action );

    action = new QAction( QIcon( iconPath + "print.svg" ), tr( "&Print Screen .." ), this );
    action->setObjectName( "printPlot" );
    action->setToolTip( tr( "Send the hardcopy to a printer" ) );
    connect( action, &QAction::triggered, this, [ this ]() {
        QTimer::singleShot( 20, this,[ this ]() { screenShot( PRINTER ); } );
    } );
    ui->menuExport->addAction( action );

    ui->menuExport->addSeparator();

    for ( auto *exporter : *exporterRegistry ) {
        action = new QAction( QIcon( iconPath + "exporter.svg" ), exporter->name(), this );
        action->setToolTip( tr( "Export captured data in %1 format for further processing" ).arg( exporter->format() ) );
        action->setCheckable( exporter->type() == ExporterInterface::Type::ContinuousExport );
        connect( action, &QAction::triggered, exporterRegistry, [ exporter, exporterRegistry ]( bool checked ) {
            exporterRegistry->setExporterEnabled( exporter,
                                                  exporter->type() == ExporterInterface::Type::ContinuousExport ? checked : true );
        } );
        ui->menuExport->addAction( action );
    }

    if ( dsoSettings->scope.toolTipVisible ) {
        ui->menuFile->setToolTipsVisible( true );
        ui->menuExport->setToolTipsVisible( true );
        ui->menuView->setToolTipsVisible( true );
        ui->menuOscilloscope->setToolTipsVisible( true );
        ui->menuHelp->setToolTipsVisible( true );
    }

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
    ui->toolBar->setVisible( false );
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
    connect( dsoControl, &HantekDsoControl::showSamplingStatus, this, [ this ]( bool enabled ) {
        QSignalBlocker blocker( ui->actionSampling );
        if ( enabled ) {
            ui->actionSampling->setIcon( iconPause );
            ui->actionSampling->setText( tr( "Stop" ) );
            ui->actionSampling->setStatusTip( tr( "Stop the oscilloscope" ) );
        } else {
            ui->actionSampling->setIcon( iconPlay );
            ui->actionSampling->setText( tr( "Start" ) );
            ui->actionSampling->setStatusTip( tr( "Start the oscilloscope" ) );
        }
        ui->actionSampling->setChecked( enabled );
    } );
    connect( ui->actionSampling, &QAction::triggered, this, [ this, dsoControl ]( bool checked ) {
        if ( checked && resumeModeAfterSingle && dsoSettings->scope.trigger.mode == Dso::TriggerMode::SINGLE ) {
            const Dso::TriggerMode mode = *resumeModeAfterSingle;
            resumeModeAfterSingle.reset();
            dsoSettings->scope.trigger.mode = mode;
            instrumentShell->inspectorPanel()->setTriggerMode( mode );
            QMetaObject::invokeMethod(
                dsoControl, [ dsoControl, mode ] { dsoControl->setTriggerMode( mode ); }, Qt::QueuedConnection );
            return;
        }
        QMetaObject::invokeMethod(
            dsoControl, [ dsoControl, checked ] { dsoControl->enableSamplingUI( checked ); }, Qt::QueuedConnection );
    } );
    ui->actionSampling->setChecked( dsoControl->isSamplingUI() );

    connect( ui->actionRefresh, &QAction::triggered, dsoControl, &HantekDsoControl::restartSampling );


    auto *inspector = instrumentShell->inspectorPanel();
    auto *canvas = instrumentShell->canvas();
    connect( dsoControl, &HantekDsoControl::samplerateSet, inspector,
             [ inspector ]( int, const QList< double > &steps ) { inspector->setSamplerateSteps( steps ); } );
    connect( instrumentShell, &InstrumentShell::viewModeChanged, this,
             [ this ]( int mode ) { ui->actionHistogram->setEnabled( mode == 0 ); } );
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
    connect( instrumentShell, &InstrumentShell::cursorsToggled, ui->actionMeasure, &QAction::setChecked );
    connect( ui->actionMeasure, &QAction::toggled, instrumentShell, [ this ]( bool on ) {
        if ( dsoSettings->view.cursorsVisible != on )
            instrumentShell->setCursors( on );
        instrumentShell->canvas()->update();
    } );
    connect( ui->actionZoom, &QAction::toggled, instrumentShell, [ this ]( bool on ) {
        dsoSettings->view.zoom = on;
        instrumentShell->syncSettings();
    } );
    connect( ui->actionPhosphor, &QAction::toggled, canvas, [ canvas ] { canvas->update(); } );
    connect( ui->actionHistogram, &QAction::toggled, canvas, [ canvas ] { canvas->update(); } );
    connect( instrumentShell, &InstrumentShell::settingsRequested, ui->actionSettings, &QAction::trigger );
    auto *exportPopup = InstrumentUi::popupMenu( this );
    QAction *svgExport = new QAction( InstrumentUi::vectorIcon( "file" ), tr( "Vector plot…	SVG" ), this );
    ui->menuExport->insertAction( ui->menuExport->actions().first(), svgExport );
    connect( svgExport, &QAction::triggered, this, [ this, canvas ] {
        QString path = QFileDialog::getSaveFileName( this, tr( "Export vector plot" ), "OpenHantek.svg",
                                                     tr( "Scalable vector graphics (*.svg)" ) );
        if ( path.isEmpty() )
            return;
        if ( !path.endsWith( ".svg", Qt::CaseInsensitive ) )
            path += ".svg";
        if ( !canvas->exportSvg( path ) )
            QMessageBox::warning( this, tr( "Export failed" ), tr( "Could not write the selected file." ) );
    } );
    exportPopup->addAction( svgExport );
    auto addImageAction = [ & ]( const char *id, const QString &title, const QString &icon ) {
        auto *original = findChild< QAction * >( id );
        auto *entry = exportPopup->addAction( InstrumentUi::vectorIcon( icon ), title );
        connect( entry, &QAction::triggered, original, &QAction::trigger );
    };
    addImageAction( "savePlotImage", tr( "Plot image…\tPNG / PDF" ), "image" );
    addImageAction( "saveWindowImage", tr( "Window image…\tPNG / PDF" ), "panel" );
    exportPopup->addSeparator();
    auto *csv = exportPopup->addAction( InstrumentUi::vectorIcon( "table" ), tr( "Capture data…\tCSV" ) );
    auto *json = exportPopup->addAction( InstrumentUi::vectorIcon( "code" ), tr( "Capture data…\tJSON" ) );
    connect( csv, &QAction::triggered, this, [ this, canvas ] {
        if ( !canvas->data() )
            return;
        ExporterCSV snapshot;
        snapshot.create( this->exporterRegistry );
        snapshot.samples( canvas->data() );
        snapshot.save();
    } );
    connect( json, &QAction::triggered, this, [ this, canvas ] {
        if ( !canvas->data() )
            return;
        ExporterJSON snapshot;
        snapshot.create( this->exporterRegistry );
        snapshot.samples( canvas->data() );
        snapshot.save();
    } );
    connect( exportPopup, &QMenu::aboutToShow, this, [ canvas, csv, json, svgExport ] {
        const bool ready = bool( canvas->data() );
        csv->setEnabled( ready );
        json->setEnabled( ready );
        svgExport->setEnabled( ready );
    } );
    exportPopup->addSeparator();
    addImageAction( "printPlot", tr( "Print plot…" ), "print" );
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
        connect( configDialog, &DsoConfigDialog::appearancePreview, instrumentShell, &InstrumentShell::setDarkMode );
        connect( configDialog, &DsoConfigDialog::settingsApplied, instrumentShell, &InstrumentShell::syncSettings );
        connect( configDialog, &DsoConfigDialog::settingsApplied, this, [ this ] {
            instrumentShell->inspectorPanel()->setWindowFunction( dsoSettings->analysis.spectrumWindow );
        } );
        configDialog->setModal( true );
        configDialog->show();
    } );

    connect( ui->actionPhosphor, &QAction::toggled, this, [ this ]( bool enabled ) {
        dsoSettings->view.digitalPhosphor = enabled;

        if ( dsoSettings->view.digitalPhosphor )
            ui->actionPhosphor->setStatusTip( tr( "Disable fading of previous graphs" ) );
        else
            ui->actionPhosphor->setStatusTip( tr( "Enable fading of previous graphs" ) );
    } );
    ui->actionPhosphor->setChecked( dsoSettings->view.digitalPhosphor );

    connect( ui->actionHistogram, &QAction::toggled, this, [ this ]( bool enabled ) {
        dsoSettings->scope.histogram = enabled;

        if ( dsoSettings->scope.histogram )
            ui->actionHistogram->setStatusTip( tr( "Hide histogram" ) );
        else
            ui->actionHistogram->setStatusTip( tr( "Show histogram" ) );
    } );
    ui->actionHistogram->setChecked( dsoSettings->scope.histogram );
    ui->actionHistogram->setEnabled( dsoSettings->view.viewMode == 0 );

    connect( ui->actionZoom, &QAction::toggled, this, [ this ]( bool enabled ) {
        dsoSettings->view.zoom = enabled;

        if ( dsoSettings->view.zoom )
            ui->actionZoom->setStatusTip( tr( "Hide magnified scope" ) );
        else
            ui->actionZoom->setStatusTip( tr( "Show magnified scope" ) );

        instrumentShell->canvas()->refreshHandles();
    } );
    ui->actionZoom->setChecked( dsoSettings->view.zoom );

    connect( ui->actionMeasure, &QAction::toggled, this, [ this ]( bool enabled ) {
        dsoSettings->view.cursorsVisible = enabled;

        if ( dsoSettings->view.cursorsVisible )
            ui->actionMeasure->setStatusTip( tr( "Hide measurements" ) );
        else
            ui->actionMeasure->setStatusTip( tr( "Show measurements" ) );

        instrumentShell->setCursors( enabled );
    } );
    ui->actionMeasure->setChecked( dsoSettings->view.cursorsVisible );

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
        QSignalBlocker samplingBlocker( ui->actionSampling );
        QSignalBlocker calibrationBlocker( ui->actionCalibrateOffset );
        QSignalBlocker manualCommandBlocker( ui->actionManualCommand );
        ui->actionSampling->setChecked( false );
        ui->actionSampling->setIcon( iconPlay );
        ui->actionSampling->setText( tr( "Start" ) );
        ui->actionSampling->setStatusTip( tr( "Oscilloscope unavailable" ) );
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
// autoSafe == true -> do not ask for filename, save as PNG with default name into active directory
void MainWindow::screenShot( screenshotType_t screenshotType, bool autoSafe ) {
    if ( dsoSettings->scope.verboseLevel > 2 )
        qDebug() << "  MainWindow::screenShot()" << screenshotType << autoSafe;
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
    fileName = QDir( lastSaveAsDir ).absoluteFilePath( fileName );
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
        fileName += ".png";
        if ( autoSafe ) { // save under default name as PNG without asking
            if ( !screenshot.save( fileName ) )
                QMessageBox::critical( this, QCoreApplication::applicationName(),
                                       tr( "Write error\n%1" ).arg( QFileInfo{ fileName }.absoluteFilePath() ) );
            return;
        }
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
