// SPDX-License-Identifier: GPL-2.0-or-later

#include <QApplication>
#include <QBoxLayout>
#include <QFontDatabase>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QSettings>
#include <QShortcut>
#include <QSignalBlocker>
#include <QToolButton>
#include <algorithm>
#include <cmath>

#include "animatedreveal.h"
#include "instrumentshell.h"

#include "hantekdso/controlspecification.h"
#include "inspector.h"
#include "instrumenttheme.h"
#include "instrumentwidgets.h"
#include "measurementpanel.h"
#include "overviewstrip.h"
#include "post/ppresult.h"
#include "scopecanvas.h"
#include "scopesettings.h"
#include "utils/printutils.h"
#include "viewconstants.h"
#include "viewsettings.h"

using namespace InstrumentUi;


InstrumentShell::InstrumentShell( DsoSettingsScope *scope, DsoSettingsView *view, const Dso::ControlSpecification *spec,
                                  const QString &deviceName, bool demoMode, QWidget *parent )
    : QWidget( parent ), scope( scope ), view( view ), spec( spec ) {
    setObjectName( "instrumentRoot" );
    QFont native = QFontDatabase::systemFont( QFontDatabase::GeneralFont );
    native.setPixelSize( 12 );
    native.setStretch( 100 );
    setFont( native );

    QVBoxLayout *root = new QVBoxLayout( this );
    root->setContentsMargins( 0, 0, 0, 0 );
    root->setSpacing( 0 );

    root->addWidget( buildTitleBar( deviceName, demoMode ) );
    root->addWidget( buildToolBar() );

    // ---- body: rail | plot column | inspector
    QWidget *body = new QWidget();
    QHBoxLayout *bodyLayout = new QHBoxLayout( body );
    bodyLayout->setContentsMargins( 0, 0, 0, 0 );
    bodyLayout->setSpacing( 0 );
    bodyLayout->addWidget( buildIconRail() );

    QWidget *column = new QWidget();
    QVBoxLayout *columnLayout = new QVBoxLayout( column );
    columnLayout->setContentsMargins( 0, 0, 0, 0 );
    columnLayout->setSpacing( 0 );

    columnLayout->addWidget( buildPlotHeading() );

    overview = new OverviewStrip( scope, view );
    overviewReveal = new AnimatedReveal( overview, Qt::Vertical, &view->reducedMotion );
    overviewReveal->setObjectName( "overviewReveal" );
    columnLayout->addWidget( overviewReveal );


    scopeCanvas = new ScopeCanvas( scope, view );
    // The plot is the point of the window: everything else is fixed height, so
    // give it a floor as well as the stretch, or a tall measurement panel can
    // squeeze it to nothing.
    scopeCanvas->setMinimumHeight( 260 );
    columnLayout->addWidget( scopeCanvas, 1 );


    columnLayout->addWidget( buildPlotFooter() );
    columnLayout->addWidget( buildTimeControl() );

    measurements = new MeasurementPanel( scope, view );
    columnLayout->addWidget( measurements );

    bodyLayout->addWidget( column, 1 );

    inspector = new Inspector( scope, spec, view );
    inspectorReveal = new AnimatedReveal( inspector, Qt::Horizontal, &view->reducedMotion );
    inspectorReveal->setObjectName( "inspectorReveal" );
    bodyLayout->addWidget( inspectorReveal );

    root->addWidget( body, 1 );
    root->addWidget( buildStatusStrip( demoMode ) );

    connect( overview, &OverviewStrip::viewportChanged, this, [ this ] {
        QSignalBlocker blocker( zoomRail );
        zoomRail->setChecked( this->view->zoom );
        scopeCanvas->refreshHandles();
    } );
    connect( inspector, &Inspector::interpolationChanged, scopeCanvas, &ScopeCanvas::refreshHandles );

    updateChannelChrome();
    setTimebase( scope->horizontal.timebase );
    setSamplerate( scope->horizontal.samplerate );
    connect( inspector, &Inspector::traceIntensityChanged, scopeCanvas, &ScopeCanvas::setTraceIntensity );
    connect( inspector, &Inspector::gridIntensityChanged, scopeCanvas, &ScopeCanvas::setGridIntensity );
    connect( scopeCanvas, &ScopeCanvas::triggerLevelChanged, inspector, [ this ] { inspector->updateTriggerLevel(); } );
    connect( scopeCanvas, &ScopeCanvas::triggerPositionChanged, this,
             [ this ] { setTimebase( this->scope->horizontal.timebase ); } );
    auto shortcut = [ this ]( const QKeySequence &key, auto fn ) {
        auto *s = new QShortcut( key, this );
        connect( s, &QShortcut::activated, this, fn );
    };
    shortcut( QKeySequence( Qt::Key_S ), [ this ] { emit singleRequested(); } );
    shortcut( QKeySequence( Qt::Key_A ), [ this ] { emit autoSetupRequested(); } );
    shortcut( QKeySequence( Qt::Key_C ), [ this ] { setCursors( !this->view->cursorsVisible ); } );
    shortcut( QKeySequence( Qt::Key_I ), [ this ] { inspectorReveal->setExpanded( !inspectorReveal->isExpanded() ); } );
    shortcut( QKeySequence( Qt::Key_G ), [ this ] { gridRail->click(); } );
    shortcut( QKeySequence( Qt::Key_F ), [ this ] { inspectorReveal->setExpanded( !inspectorReveal->isExpanded() ); } );
    shortcut( QKeySequence( Qt::Key_Minus ), [ this ] { stepTimebase( -1 ); } );
    shortcut( QKeySequence( Qt::Key_Plus ), [ this ] { stepTimebase( 1 ); } );
    setCursors( view->cursorsVisible );
    readoutClock.start();
}


QWidget *InstrumentShell::buildTitleBar( const QString &deviceName, bool demoMode ) {
    QWidget *bar = new QWidget();
    bar->setObjectName( "titleBar" );
    QHBoxLayout *layout = new QHBoxLayout( bar );
    layout->setContentsMargins( 13, 0, 13, 0 );
    layout->setSpacing( 12 );

    layout->addWidget( label( QStringLiteral( "OpenHantek" ), "appName" ) );
    layout->addWidget( label( QStringLiteral( "/" ), "breadcrumb" ) );
    layout->addWidget( label( tr( "Untitled capture" ), "breadcrumb" ) );
    layout->addStretch( 1 );

    // The demo device is literally named "DEMO", so printing the name and then
    // a DEMO badge next to it says the same thing twice.
    const bool nameIsTheBadge = deviceName.compare( QStringLiteral( "DEMO" ), Qt::CaseInsensitive ) == 0;
    if ( !nameIsTheBadge )
        layout->addWidget( label( deviceName, "deviceName" ) );
    if ( demoMode )
        layout->addWidget( badge( tr( "DEMO" ) ) );
    auto *help = quietButton( QString(), tr( "Keyboard shortcuts" ) );
    setVectorIcon( help, "help" );
    connect( help, &QToolButton::clicked, this, [ this ] {
        QMessageBox::information(
            this, tr( "Keyboard shortcuts" ),
            tr( "Space    Run / stop\nS    Single acquisition\nA    Auto setup\nC    Time cursors\n− / +    "
                "Timebase\nI / F    Show or hide inspector\nG    Grid\n\nDrag A and B to measure an "
                "interval.\nDrag channel tags to position traces.\nDrag T to adjust the trigger.\nDrag the overview window to pan, "
                "its edges to zoom.\nDouble-click the overview to see the full capture." ) );
    } );
    layout->addWidget( help );
    return bar;
}


QWidget *InstrumentShell::buildToolBar() {
    QWidget *bar = new QWidget();
    bar->setObjectName( "toolBarRow" );
    QHBoxLayout *layout = new QHBoxLayout( bar );
    layout->setContentsMargins( 12, 0, 12, 0 );
    layout->setSpacing( 5 );

    runStopButton = toolButton( tr( "Stop" ), tr( "Start and stop the sampling" ) );
    setVectorIcon( runStopButton, "pause" );
    runStopButton->setAccessibleName( tr( "Run or stop acquisition" ) );
    connect( runStopButton, &QToolButton::clicked, this, &InstrumentShell::runStopRequested );
    layout->addWidget( runStopButton );

    QToolButton *single = toolButton( tr( "Single" ), tr( "Capture a single triggered frame" ) );
    setVectorIcon( single, "single" );
    connect( single, &QToolButton::clicked, this, &InstrumentShell::singleRequested );
    layout->addWidget( single );

    QToolButton *autoSetup = quietButton( tr( "Auto setup" ), tr( "Pick a timebase and range that fit the signal" ) );
    setVectorIcon( autoSetup, "auto" );
    connect( autoSetup, &QToolButton::clicked, this, &InstrumentShell::autoSetupRequested );
    layout->addWidget( autoSetup );

    layout->addStretch( 1 );

    viewSwitch = new Segmented();
    viewSwitch->addSegment( tr( "Oscilloscope" ) );
    viewSwitch->addSegment( tr( "Spectrum" ) );
    viewSwitch->addSegment( tr( "XY" ) );
    viewSwitch->setMinimumWidth( 258 );
    viewSwitch->setSegmentIcon( 0, "wave" );
    viewSwitch->setSegmentIcon( 1, "spectrum" );
    viewSwitch->setSegmentIcon( 2, "xy" );
    connect( viewSwitch, &Segmented::activated, this, &InstrumentShell::setViewMode );
    layout->addWidget( viewSwitch );

    layout->addStretch( 1 );

    QToolButton *exportButton = exportControl = quietButton( tr( "Export" ), tr( "Export the capture" ) );
    setVectorIcon( exportButton, "export" );
    layout->addWidget( exportButton );
    auto *panel = quietButton( QString(), tr( "Toggle inspector · I" ) );
    setVectorIcon( panel, "panel" );
    connect( panel, &QToolButton::clicked, this, [ this ] { inspectorReveal->setExpanded( !inspectorReveal->isExpanded() ); } );
    layout->addWidget( panel );

    return bar;
}


QWidget *InstrumentShell::buildIconRail() {
    QWidget *rail = new QWidget();
    rail->setObjectName( "iconRail" );
    QVBoxLayout *layout = new QVBoxLayout( rail );
    layout->setContentsMargins( 4, 8, 4, 8 );
    layout->setSpacing( 7 );

    auto add = [ & ]( const QString &name, const QString &tip ) {
        auto *b = railButton( tip );
        b->setAccessibleName( tip );
        setVectorIcon( b, name );
        layout->addWidget( b );
        return b;
    };
    traceRail = add( "wave", tr( "Signal view" ) );
    traceRail->setChecked( true );
    connect( traceRail, &QToolButton::clicked, this, [ this ] {
        setViewMode( 0 );
        traceRail->setChecked( true );
    } );
    cursorRail = add( "cursor", tr( "Time cursors · C" ) );
    connect( cursorRail, &QToolButton::toggled, this, &InstrumentShell::setCursors );
    zoomRail = add( "zoom", tr( "Zoom between cursors" ) );
    zoomRail->setChecked( view->zoom );
    connect( zoomRail, &QToolButton::toggled, this, [ this ]( bool on ) {
        view->zoom = on;
        if ( on ) {
            view->zoomStart = std::clamp( std::min( scope->getMarker( 0 ), scope->getMarker( 1 ) ), -5., 4.98 );
            view->zoomEnd = std::clamp( std::max( scope->getMarker( 0 ), scope->getMarker( 1 ) ), view->zoomStart + .02, 5. );
        }
        overview->update();
        scopeCanvas->refreshHandles();
    } );
    auto *fit = add( "fit", tr( "Fit signals · A" ) );
    fit->setCheckable( false );
    connect( fit, &QToolButton::clicked, this, &InstrumentShell::autoSetupRequested );
    gridRail = add( "grid", tr( "Grid · G" ) );
    gridRail->setChecked( true );
    connect( gridRail, &QToolButton::toggled, this, [ this ]( bool on ) { scopeCanvas->setGridVisible( on ); } );
    layout->addStretch( 1 );
    auto *settings = add( "sliders", tr( "Settings" ) );
    settings->setCheckable( false );
    connect( settings, &QToolButton::clicked, this, &InstrumentShell::settingsRequested );
    return rail;
}


QWidget *InstrumentShell::buildPlotHeading() {
    QWidget *heading = new QWidget();
    heading->setObjectName( "plotHeading" );
    QHBoxLayout *layout = new QHBoxLayout( heading );
    layout->setContentsMargins( 12, 0, 12, 0 );
    layout->setSpacing( 12 );

    acquisitionState = label( tr( "Acquisition" ), "eyebrow" );
    layout->addWidget( acquisitionState );
    plotCoupling = monoInfo( tr( "Triggered" ) );
    layout->addWidget( plotCoupling );
    layout->addStretch( 1 );

    plotInfoRate = monoInfo( QString() );
    layout->addWidget( plotInfoRate );
    plotInfoPoints = monoInfo( QString() );
    layout->addWidget( plotInfoPoints );
    layout->addWidget( monoInfo( tr( "8 bit" ) ) );
    return heading;
}


QWidget *InstrumentShell::buildPlotFooter() {
    QWidget *footer = new QWidget();
    footer->setObjectName( "plotFooter" );
    QHBoxLayout *layout = new QHBoxLayout( footer );
    layout->setContentsMargins( 12, 0, 12, 0 );
    layout->setSpacing( 17 );

    legendRow = new QWidget();
    QHBoxLayout *legendLayout = new QHBoxLayout( legendRow );
    legendLayout->setContentsMargins( 0, 0, 0, 0 );
    legendLayout->setSpacing( 17 );
    layout->addWidget( legendRow );

    layout->addStretch( 1 );
    layout->addWidget( monoInfo( tr( "%1 divisions" ).arg( int( DIVS_TIME ) ) ) );
    layout->addWidget( monoInfo( tr( "T = trigger" ) ) );
    return footer;
}


QWidget *InstrumentShell::buildTimeControl() {
    QWidget *row = new QWidget();
    row->setObjectName( "timeControl" );
    QHBoxLayout *layout = new QHBoxLayout( row );
    layout->setContentsMargins( 12, 0, 12, 0 );
    layout->setSpacing( 8 );

    layout->addWidget( tinyLabel( tr( "Timebase" ) ) );
    auto *minus = toolButton( QStringLiteral( "−" ), tr( "Decrease timebase" ) );
    minus->setAccessibleName( tr( "Decrease timebase" ) );
    connect( minus, &QToolButton::clicked, this, [ this ] { stepTimebase( -1 ); } );
    layout->addWidget( minus );
    timebaseValue = monoValue( QString() );
    timebaseValue->setFont( monoFont( 11 ) );
    timebaseValue->setMinimumWidth( 111 );
    timebaseValue->setAlignment( Qt::AlignCenter );
    layout->addWidget( timebaseValue );
    auto *plus = toolButton( QStringLiteral( "+" ), tr( "Increase timebase" ) );
    plus->setAccessibleName( tr( "Increase timebase" ) );
    connect( plus, &QToolButton::clicked, this, [ this ] { stepTimebase( 1 ); } );
    layout->addWidget( plus );

    layout->addSpacing( 9 );
    layout->addWidget( tinyLabel( tr( "Position" ) ) );
    triggerChip = monoValue( QString() );
    triggerChip->setFont( monoFont( 11 ) );
    layout->addWidget( triggerChip );
    auto *center = quietButton( QString(), tr( "Center trigger" ) );
    setVectorIcon( center, "fit" );
    connect( center, &QToolButton::clicked, this, [ this ] {
        scope->trigger.position = .5;
        emit triggerCentered();
        setTimebase( scope->horizontal.timebase );
        scopeCanvas->update();
    } );
    layout->addWidget( center );

    layout->addStretch( 1 );

    QToolButton *cursors = cursorButton = quietButton( tr( "Cursors" ), tr( "Show the measurement cursors" ) );
    cursors->setCheckable( true );
    setVectorIcon( cursors, "cursor" );
    connect( cursors, &QToolButton::toggled, this, &InstrumentShell::setCursors );
    layout->addWidget( cursors );
    return row;
}


QWidget *InstrumentShell::buildStatusStrip( bool demoMode ) {
    QWidget *strip = new QWidget();
    strip->setObjectName( "statusStrip" );
    QHBoxLayout *layout = new QHBoxLayout( strip );
    layout->setContentsMargins( 11, 0, 11, 0 );
    layout->setSpacing( 17 );

    layout->addWidget( monoInfo( demoMode ? tr( "Demo mode" ) : tr( "Connected" ) ) );
    statusAcquiring = monoInfo( tr( "Acquiring" ) );
    layout->addWidget( statusAcquiring );
    statusSamples = monoInfo( QString() );
    layout->addWidget( statusSamples );
    layout->addStretch( 1 );
    layout->addWidget( faint( tr( "SPACE run / stop" ) ) );
    layout->addWidget( faint( tr( "C cursors" ) ) );
    return strip;
}


void InstrumentShell::updateChannelChrome() {
    // The footer legend is rebuilt rather than updated: channels come and go
    // with the device, and a stale entry is worse than a rebuild per change.
    QLayout *legendLayout = legendRow->layout();
    while ( QLayoutItem *item = legendLayout->takeAt( 0 ) ) {
        if ( item->widget() )
            item->widget()->deleteLater();
        delete item;
    }
    for ( ChannelID channel = 0; channel < scope->voltage.size(); ++channel ) {
        if ( !scope->voltage[ channel ].used )
            continue;
        QLabel *entry = monoInfo(
            QStringLiteral( "— %1  %2" )
                .arg( scope->voltage[ channel ].name, valueToString( scope->gain( channel ), UNIT_VOLTS, 3 ) + tr( "/div" ) ) );
        entry->setStyleSheet( QString( "color:%1;" ).arg( instrumentTheme().channel( channel ).name() ) );
        legendLayout->addWidget( entry );
    }
    if ( measurements )
        measurements->channelUsedChanged();
    if ( scopeCanvas ) {
        for ( ChannelID channel = 0; channel < scope->voltage.size(); ++channel )
            scopeCanvas->setChannelVisible( channel, scope->voltage[ channel ].used );
        scopeCanvas->refreshHandles();
    }
}


void InstrumentShell::setSampling( bool running ) {
    sampling = running;
    runStopButton->setText( running ? tr( "Stop" ) : tr( "Run" ) );
    setVectorIcon( runStopButton, running ? "pause" : "play" );
    inspector->setSampling( running );
    measurements->setSampling( running );
    plotCoupling->setText( running ? tr( "Acquiring" ) : tr( "Stopped" ) );
    statusAcquiring->setText( running ? tr( "Acquiring" ) : tr( "Stopped" ) );
}


void InstrumentShell::setTimebase( double timebase ) {
    timebaseValue->setText( valueToString( timebase, UNIT_SECONDS, 3 ) + tr( " / div" ) );
    if ( inspector ) {
        inspector->setTimebase( timebase );
        inspector->timebaseChanged( timebase );
    }
    if ( triggerChip )
        triggerChip->setText( valueToString( ( scope->trigger.position - .5 ) * timebase * 10, UNIT_SECONDS, 3 ) );
    if ( scopeCanvas )
        scopeCanvas->update();
}


void InstrumentShell::setSamplerate( double samplerate ) {
    if ( inspector )
        inspector->setSamplerate( samplerate );
    plotInfoRate->setText( valueToString( samplerate, UNIT_SAMPLES, 3 ) + tr( "/s" ) );
}


void InstrumentShell::showNew( std::shared_ptr< PPresult > analysedData ) {
    // The trace follows every frame - that is the live signal.
    scopeCanvas->showNew( analysedData );

    // The readouts do not. Acquisition can deliver frames far faster than the
    // display refreshes, and text that changes a hundred times a second cannot
    // be read at all - it just strobes. Repainting the table and the overview
    // that often also starves the plot of paint time, which is what made the
    // whole window feel unsteady. Twelve updates a second still looks live.
    static const qint64 READOUT_INTERVAL_MS = 80;
    if ( readoutClock.isValid() && readoutClock.elapsed() < READOUT_INTERVAL_MS )
        return;
    readoutClock.restart();

    overview->showNew( analysedData );
    measurements->showNew( analysedData );

    if ( analysedData ) {
        const unsigned samples = unsigned(
            std::min( double( analysedData->sampleCount() ), scope->horizontal.samplerate * scope->horizontal.timebase * 10 ) );
        plotInfoPoints->setText( valueToString( samples, UNIT_SAMPLES, 3 ) );
        statusSamples->setText( tr( "%L1 samples / channel" ).arg( samples ) );
        if ( sampling )
            plotCoupling->setText( analysedData->softwareTriggerTriggered          ? tr( "Triggered" )
                                   : scope->trigger.mode == Dso::TriggerMode::AUTO ? tr( "Auto" )
                                                                                   : tr( "Waiting for trigger" ) );
    }
    // Trigger position as a time from the centre of the screen, which is where
    // the design puts T = 0.
    const double fromCentre = ( scope->trigger.position - 0.5 ) * scope->horizontal.timebase * DIVS_TIME;
    triggerChip->setText( valueToString( fromCentre, UNIT_SECONDS, 3 ) );
}

void InstrumentShell::setDarkMode( bool dark ) {
    applyInstrumentTheme( qApp, dark );
    view->theme = int( dark ? Dso::Themes::THEME_DARK : Dso::Themes::THEME_LIGHT );
    QSettings settings;
    settings.setValue( "view/theme", view->theme );
    refreshVectorIcons( this );
    inspector->refreshTheme();
    updateChannelChrome();
    overview->update();
    scopeCanvas->update();
}
void InstrumentShell::setCursors( bool visible ) {
    view->cursorsVisible = visible;
    QSignalBlocker a( cursorButton ), b( cursorRail );
    cursorButton->setChecked( visible );
    cursorRail->setChecked( visible );
    if ( scopeCanvas )
        scopeCanvas->update();
    emit cursorsToggled( visible );
}
void InstrumentShell::setViewMode( int mode ) {
    viewSwitch->setCurrentIndex( mode );
    traceRail->setChecked( mode == 0 );
    scopeCanvas->setViewMode( mode );
    acquisitionState->setText( mode == 1 ? tr( "Spectrum" ) : mode == 2 ? tr( "XY display" ) : tr( "Acquisition" ) );
    cursorButton->setEnabled( mode == 0 );
    cursorRail->setEnabled( mode == 0 );
    zoomRail->setEnabled( mode == 0 );
    overviewReveal->setExpanded( mode == 0 );
    emit viewModeChanged( mode );
}
void InstrumentShell::stepTimebase( int direction ) {
    const double current = scope->horizontal.timebase;
    double chosen = current;
    const double steps[] = { 1e-6, 2e-6, 5e-6, 1e-5, 2e-5, 5e-5, 1e-4, 2e-4, 5e-4, 1e-3, 2e-3,
                             5e-3, 1e-2, 2e-2, 5e-2, .1,   .2,   .5,   1,    2,    5,    10 };
    if ( direction > 0 ) {
        for ( double step : steps )
            if ( step > current * 1.001 && step <= scope->horizontal.maxTimebase ) {
                chosen = step;
                break;
            }
    } else {
        for ( double step : steps )
            if ( step < current * .999 )
                chosen = step;
    }
    emit timebaseSelected( chosen );
}
void InstrumentShell::syncSettings() {
    inspector->loadSettings();
    updateChannelChrome();
    setTimebase( scope->horizontal.timebase );
    setSamplerate( scope->horizontal.samplerate );
    setCursors( view->cursorsVisible );
    {
        QSignalBlocker block( zoomRail );
        zoomRail->setChecked( view->zoom );
    }
    scopeCanvas->refreshHandles();
    overview->update();
}

void InstrumentShell::setExportMenu( QMenu *menu ) {
    exportControl->setMenu( menu );
    exportControl->setPopupMode( QToolButton::InstantPopup );
}
