// SPDX-License-Identifier: GPL-2.0-or-later

#include <QActionGroup>
#include <QApplication>
#include <QBoxLayout>
#include <QEvent>
#include <QFontDatabase>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QScreen>
#include <QSettings>
#include <QSignalBlocker>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <algorithm>
#include <cmath>

#include "animatedreveal.h"
#include "instrumentshell.h"

#include "hantekdso/controlspecification.h"
#include "hantekdso/mathmodes.h"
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

namespace {
QLabel *glyph( const QString &icon, int size ) {
    auto *created = new QLabel();
    created->setObjectName( "glyph" );
    created->setProperty( "vectorGlyph", icon );
    created->setFixedSize( size, size );
    created->setPixmap( vectorIcon( icon ).pixmap( QSize( size, size ), qApp->devicePixelRatio() ) );
    return created;
}

QFrame *divider( const char *name, int height ) {
    auto *line = new QFrame();
    line->setObjectName( QString::fromLatin1( name ) );
    line->setFixedSize( 1, height );
    return line;
}

QColor shadowColor() { return instrumentTheme().dark ? QColor( 0, 0, 0, 120 ) : QColor( 0, 0, 0, 38 ); }
}


InstrumentShell::InstrumentShell( DsoSettingsScope *scope, DsoSettingsView *view, const Dso::ControlSpecification *spec,
                                  const QString &deviceName, bool demoMode, QWidget *parent )
    : QWidget( parent ), scope( scope ), view( view ), spec( spec ), demo( demoMode ) {
    setObjectName( "instrumentRoot" );
    QFont native = QFontDatabase::systemFont( QFontDatabase::GeneralFont );
    native.setPixelSize( 13 );
    native.setStretch( 100 );
    setFont( native );

    QHBoxLayout *root = new QHBoxLayout( this );
    root->setContentsMargins( 0, 0, 0, 0 );
    root->setSpacing( 0 );

    QWidget *column = new QWidget();
    QVBoxLayout *columnLayout = new QVBoxLayout( column );
    columnLayout->setContentsMargins( 0, 0, 0, 0 );
    columnLayout->setSpacing( 0 );
    columnLayout->addWidget( buildHeader( deviceName, demoMode ) );

    stage = new QWidget();
    stage->setObjectName( "stage" );
    QVBoxLayout *stageLayout = new QVBoxLayout( stage );
    stageLayout->setContentsMargins( 20, 0, 20, 88 );
    stageLayout->setSpacing( 12 );

    QFrame *plotCard = new QFrame();
    plotCard->setObjectName( "plotCard" );
    QVBoxLayout *plotLayout = new QVBoxLayout( plotCard );
    plotLayout->setContentsMargins( 4, 4, 4, 4 );
    plotLayout->setSpacing( 0 );
    overview = new OverviewStrip( scope, view );
    overviewReveal = new AnimatedReveal( overview, Qt::Vertical, &view->reducedMotion );
    overviewReveal->setObjectName( "overviewReveal" );
    plotLayout->addWidget( overviewReveal );
    scopeCanvas = new ScopeCanvas( scope, view );
    scopeCanvas->setMinimumHeight( 240 );
    plotLayout->addWidget( scopeCanvas, 1 );
    stageLayout->addWidget( plotCard, 1 );
    stageLayout->addWidget( buildLegendRow() );
    measurements = new MeasurementPanel( scope, view );
    measurements->setAttribute( Qt::WA_StyledBackground, true );
    stageLayout->addWidget( measurements );
    columnLayout->addWidget( stage, 1 );
    root->addWidget( column, 1 );

    inspector = new Inspector( scope, spec, view );
    inspectorReveal = new AnimatedReveal( inspector, Qt::Horizontal, &view->reducedMotion );
    inspectorReveal->setObjectName( "inspectorReveal" );
    inspectorReveal->setExpanded( view->inspectorVisible );
    root->addWidget( inspectorReveal );

    buildDock();
    buildTriggerPopover();
    toast = label( QString(), "toast" );
    toast->setParent( stage );
    toast->setAccessibleName( tr( "Status message" ) );
    toast->setWordWrap( true );
    toast->setTextInteractionFlags( Qt::TextSelectableByMouse );
    toast->hide();
    messageTimer = new QTimer( this );
    messageTimer->setSingleShot( true );
    connect( messageTimer, &QTimer::timeout, this, [ this ] {
        toast->clear();
        toast->hide();
    } );
    stage->installEventFilter( this );

    connect( overview, &OverviewStrip::viewportChanged, this, [ this ] {
        QSignalBlocker blocker( zoomRail );
        zoomRail->setChecked( this->view->zoom );
        scopeCanvas->refreshHandles();
        emit zoomToggled( this->view->zoom );
    } );
    connect( inspector, &Inspector::interpolationChanged, scopeCanvas, &ScopeCanvas::refreshHandles );
    connect( inspector, &Inspector::closeRequested, this, [ this ] { setInspectorVisible( false ); } );

    updateChannelChrome();
    setTimebase( scope->horizontal.timebase );
    setSamplerate( scope->horizontal.samplerate );
    connect( inspector, &Inspector::spectrumDisplayChanged, scopeCanvas, &ScopeCanvas::refreshHandles );
    connect( inspector, &Inspector::traceIntensityChanged, scopeCanvas, &ScopeCanvas::setTraceIntensity );
    connect( inspector, &Inspector::gridIntensityChanged, scopeCanvas, &ScopeCanvas::setGridIntensity );
    connect( scopeCanvas, &ScopeCanvas::triggerLevelChanged, inspector, [ this ] {
        inspector->updateTriggerLevel();
        updateTriggerSummary();
    } );
    connect( scopeCanvas, &ScopeCanvas::triggerPositionChanged, this,
             [ this ] { setTimebase( this->scope->horizontal.timebase ); } );
    connect( scopeCanvas, &ScopeCanvas::gainStepRequested, inspector, &Inspector::stepGain );
    connect( scopeCanvas, &ScopeCanvas::timebaseStepRequested, this, &InstrumentShell::stepTimebase );
    connect( scopeCanvas, &ScopeCanvas::markersChanged, measurements, &MeasurementPanel::markersChanged );
    connect( measurements, &MeasurementPanel::cursorsRequested, this, [ this ] { setCursors( true ); } );
    connect( inspector, &Inspector::triggerModeChanged, this, [ this ] { updateTriggerSummary(); } );
    connect( inspector, &Inspector::triggerSourceChanged, this, [ this ] { updateTriggerSummary(); } );
    connect( inspector, &Inspector::triggerSlopeChanged, this, [ this ] { updateTriggerSummary(); } );
    connect( inspector, &Inspector::triggerLevelChanged, this, [ this ] { updateTriggerSummary(); } );
    connect( inspector, &Inspector::gainChanged, this, [ this ] { updateTriggerSummary(); } );
    setCursors( view->cursorsVisible );
    setVoltageCursors( view->voltageCursorsVisible );
    setViewMode( view->viewMode );
    updateTriggerSummary();
    readoutClock.start();
}


QWidget *InstrumentShell::buildHeader( const QString &deviceName, bool demoMode ) {
    QWidget *bar = new QWidget();
    bar->setObjectName( "header" );
    QHBoxLayout *layout = new QHBoxLayout( bar );
    layout->setContentsMargins( 12, 0, 12, 0 );
    layout->setSpacing( 6 );

    viewPicker = new QToolButton();
    viewPicker->setObjectName( "viewPicker" );
    viewPicker->setAccessibleName( tr( "Display" ) );
    viewPicker->setToolTip( tr( "Oscilloscope, spectrum or XY" ) );
    viewPicker->setPopupMode( QToolButton::InstantPopup );
    viewPicker->setToolButtonStyle( Qt::ToolButtonTextOnly );
    QMenu *views = popupMenu( this );
    auto *group = new QActionGroup( views );
    const QStringList names{ tr( "Oscilloscope" ), tr( "Spectrum" ), tr( "XY" ) };
    const QStringList icons{ "wave", "spectrum", "xy" };
    const QStringList hints{ tr( "Voltage over time" ), tr( "Frequency content of each channel" ), tr( "CH1 against CH2" ) };
    for ( int mode = 0; mode < names.size(); ++mode ) {
        const QString key = QKeySequence( Qt::CTRL | Qt::Key( Qt::Key_1 + mode ) ).toString( QKeySequence::NativeText );
        QAction *action = views->addAction( vectorIcon( icons[ mode ] ), names[ mode ] + '\t' + key );
        action->setCheckable( true );
        action->setToolTip( hints[ mode ] );
        group->addAction( action );
        connect( action, &QAction::triggered, this, [ this, mode ] { setViewMode( mode ); } );
        viewActions << action;
    }
    viewPicker->setMenu( views );
    layout->addWidget( viewPicker );

    documentName = label( tr( "Default settings" ), "docName" );
    documentName->setToolTip( tr( "The settings file in use" ) );
    layout->addWidget( documentName );
    layout->addStretch( 1 );

    headerExtras = new QWidget();
    auto *extras = new QHBoxLayout( headerExtras );
    extras->setContentsMargins( 0, 0, 0, 0 );
    extras->setSpacing( 6 );
    layout->addWidget( headerExtras );

    connectionState = label( demoMode ? tr( "Demo mode" ) : tr( "Connected" ), "statusAlert" );
    connectionState->setAccessibleName( tr( "Device connection" ) );
    connectionState->hide();
    layout->addWidget( connectionState );
    runState = label( tr( "Acquiring" ), "runState" );
    runState->setAccessibleName( tr( "Acquisition state" ) );
    layout->addWidget( runState );
    layout->addSpacing( 4 );
    layout->addWidget( divider( "statusSep", 14 ) );
    layout->addSpacing( 4 );
    rateInfo = label( QString(), "statusInfo" );
    layout->addWidget( rateInfo );
    layout->addSpacing( 4 );
    layout->addWidget( divider( "statusSep", 14 ) );
    layout->addSpacing( 4 );
    pointsInfo = label( QString(), "statusInfo" );
    layout->addWidget( pointsInfo );
    layout->addSpacing( 10 );

    deviceButton = new QToolButton();
    deviceButton->setObjectName( "textButton" );
    const bool isDemoName = deviceName.compare( QStringLiteral( "DEMO" ), Qt::CaseInsensitive ) == 0;
    deviceButton->setText( demoMode || isDemoName ? tr( "Demo" ) : deviceName );
    deviceButton->setToolTip( demoMode ? tr( "Simulated signals; no oscilloscope connected" ) : tr( "The connected oscilloscope" ) );
    deviceButton->setAccessibleName( tr( "Oscilloscope" ) );
    deviceButton->setToolButtonStyle( Qt::ToolButtonTextOnly );
    layout->addWidget( deviceButton );

    exportControl = iconButton( "export", tr( "Export" ) );
    exportControl->setText( tr( "Export" ) );
    layout->addWidget( exportControl );
    auto *settings = iconButton( "sliders", tr( "Settings" ) );
    connect( settings, &QToolButton::clicked, this, &InstrumentShell::settingsRequested );
    layout->addWidget( settings );
    inspectorButton = iconButton( "panel", tr( "Setup panel · I" ) );
    inspectorButton->setCheckable( true );
    inspectorButton->setChecked( view->inspectorVisible );
    connect( inspectorButton, &QToolButton::clicked, this, [ this ] { toggleInspector(); } );
    layout->addWidget( inspectorButton );
    return bar;
}


QWidget *InstrumentShell::buildLegendRow() {
    QWidget *row = new QWidget();
    row->setObjectName( "legendBar" );
    QHBoxLayout *layout = new QHBoxLayout( row );
    layout->setContentsMargins( 0, 0, 0, 0 );
    layout->setSpacing( 4 );

    legendRow = new QWidget();
    QHBoxLayout *legendLayout = new QHBoxLayout( legendRow );
    legendLayout->setContentsMargins( 0, 0, 0, 0 );
    legendLayout->setSpacing( 6 );
    layout->addWidget( legendRow );
    layout->addStretch( 1 );

    cursorRail = iconButton( "cursor", tr( "Time cursors · C" ) );
    cursorRail->setCheckable( true );
    connect( cursorRail, &QToolButton::toggled, this, &InstrumentShell::setCursors );
    layout->addWidget( cursorRail );

    levelRail = iconButton( "level", tr( "Level cursors · V" ) );
    levelRail->setCheckable( true );
    connect( levelRail, &QToolButton::toggled, this, &InstrumentShell::setVoltageCursors );
    QMenu *sourceMenu = popupMenu( this );
    auto *sources = new QActionGroup( sourceMenu );
    for ( ChannelID channel = 0; channel < scope->voltage.size(); ++channel ) {
        QAction *source = sourceMenu->addAction( tr( "Level cursors read %1" ).arg( scope->voltage[ channel ].name ) );
        source->setCheckable( true );
        source->setChecked( view->voltageCursorSource == channel );
        sources->addAction( source );
        connect( source, &QAction::triggered, this, [ this, channel ] {
            this->view->voltageCursorSource = channel;
            setVoltageCursors( true );
            scopeCanvas->update();
        } );
        cursorSourceActions << source;
    }
    levelRail->setObjectName( "iconMenuButton" );
    levelRail->setMenu( sourceMenu );
    levelRail->setPopupMode( QToolButton::MenuButtonPopup );
    layout->addWidget( levelRail );

    zoomRail = iconButton( "zoom", tr( "Zoom between cursors · Z" ) );
    zoomRail->setCheckable( true );
    zoomRail->setChecked( view->zoom );
    connect( zoomRail, &QToolButton::toggled, this, [ this ]( bool on ) {
        view->zoom = on;
        if ( on ) {
            view->zoomStart = std::clamp( std::min( scope->getMarker( 0 ), scope->getMarker( 1 ) ), -5., 4.98 );
            view->zoomEnd = std::clamp( std::max( scope->getMarker( 0 ), scope->getMarker( 1 ) ), view->zoomStart + .02, 5. );
        }
        overview->update();
        scopeCanvas->refreshHandles();
        emit zoomToggled( on );
    } );
    layout->addWidget( zoomRail );

    gridRail = iconButton( "grid", tr( "Grid · G" ) );
    gridRail->setCheckable( true );
    gridRail->setChecked( view->gridVisible );
    connect( gridRail, &QToolButton::toggled, this, [ this ]( bool on ) {
        scopeCanvas->setGridVisible( on );
        emit gridToggled( on );
    } );
    layout->addWidget( gridRail );
    return row;
}


void InstrumentShell::buildDock() {
    dock = new QFrame( stage );
    dock->setObjectName( "dock" );
    auto *shadow = new QGraphicsDropShadowEffect( dock );
    shadow->setBlurRadius( 30 );
    shadow->setOffset( 0, 6 );
    shadow->setColor( shadowColor() );
    dock->setGraphicsEffect( shadow );
    QHBoxLayout *layout = new QHBoxLayout( dock );
    layout->setContentsMargins( 8, 8, 8, 8 );
    layout->setSpacing( 4 );

    runStopButton = pillButton( tr( "Stop" ), "pause", tr( "Start and stop the sampling · Space" ), true );
    runStopButton->setAccessibleName( tr( "Run or stop acquisition" ) );
    runStopButton->setMinimumWidth( 92 );
    connect( runStopButton, &QToolButton::clicked, this, &InstrumentShell::runStopRequested );
    layout->addWidget( runStopButton );

    QToolButton *single = pillButton( tr( "Single" ), "single", tr( "Capture a single triggered frame · S" ) );
    connect( single, &QToolButton::clicked, this, &InstrumentShell::singleRequested );
    layout->addWidget( single );

    QToolButton *autoSetup = pillButton( tr( "Auto setup" ), "auto", tr( "Pick a timebase and range that fit the signal · A" ) );
    connect( autoSetup, &QToolButton::clicked, this, &InstrumentShell::autoSetupRequested );
    layout->addWidget( autoSetup );

    layout->addSpacing( 6 );
    layout->addWidget( divider( "dockDivider", 24 ) );
    layout->addSpacing( 6 );

    QWidget *stepper = new QWidget();
    stepper->setObjectName( "stepper" );
    stepper->setAttribute( Qt::WA_StyledBackground, true );
    QHBoxLayout *stepLayout = new QHBoxLayout( stepper );
    stepLayout->setContentsMargins( 2, 2, 2, 2 );
    stepLayout->setSpacing( 0 );
    auto *minus = iconButton( "minus", tr( "Decrease timebase" ), 16 );
    minus->setObjectName( "stepButton" );
    minus->setToolTip( tr( "Faster timebase · −" ) );
    connect( minus, &QToolButton::clicked, this, [ this ] { stepTimebase( -1 ); } );
    stepLayout->addWidget( minus );
    timebaseValue = label( QString(), "stepperValue" );
    timebaseValue->setAlignment( Qt::AlignCenter );
    timebaseValue->setMinimumWidth( 108 );
    timebaseValue->setAccessibleName( tr( "Timebase" ) );
    stepLayout->addWidget( timebaseValue );
    auto *plus = iconButton( "plus", tr( "Increase timebase" ), 16 );
    plus->setObjectName( "stepButton" );
    plus->setToolTip( tr( "Slower timebase · +" ) );
    connect( plus, &QToolButton::clicked, this, [ this ] { stepTimebase( 1 ); } );
    stepLayout->addWidget( plus );
    layout->addWidget( stepper );

    layout->addSpacing( 6 );
    layout->addWidget( divider( "dockDivider", 24 ) );
    layout->addSpacing( 6 );

    triggerChip = new QToolButton();
    triggerChip->setObjectName( "triggerChip" );
    triggerChip->setAccessibleName( tr( "Trigger settings" ) );
    triggerChip->setToolTip( tr( "Trigger mode, source, edge, level and position" ) );
    triggerChip->setFixedHeight( 36 );
    QHBoxLayout *chipLayout = new QHBoxLayout( triggerChip );
    chipLayout->setContentsMargins( 12, 0, 10, 0 );
    chipLayout->setSpacing( 7 );
    auto add = [ chipLayout ]( QLabel *part ) {
        part->setAttribute( Qt::WA_TransparentForMouseEvents );
        chipLayout->addWidget( part );
        return part;
    };
    add( label( tr( "Trigger" ), "chipKey" ) );
    triggerSource = add( label( QString(), "chipValue" ) );
    triggerEdge = add( glyph( "rise", 16 ) );
    triggerLevel = add( label( QString(), "chipValue" ) );
    add( label( QStringLiteral( "·" ), "chipKey" ) );
    triggerMode = add( label( QString(), "chipValue" ) );
    add( glyph( "chev", 14 ) );
    connect( triggerChip, &QToolButton::clicked, this, &InstrumentShell::showTriggerPopover );
    layout->addWidget( triggerChip );
}


void InstrumentShell::buildTriggerPopover() {
    triggerPopover = new QFrame( this, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint );
    triggerPopover->setObjectName( "popoverWindow" );
    triggerPopover->setAttribute( Qt::WA_TranslucentBackground );
    QVBoxLayout *outer = new QVBoxLayout( triggerPopover );
    outer->setContentsMargins( 0, 0, 0, 0 );
    QFrame *panel = new QFrame();
    panel->setObjectName( "popover" );
    outer->addWidget( panel );
    QVBoxLayout *layout = new QVBoxLayout( panel );
    layout->setContentsMargins( 6, 8, 6, 12 );
    layout->setSpacing( 2 );
    layout->addWidget( inspector->takeTriggerSection() );

    QWidget *positionRow = new QWidget();
    QHBoxLayout *positionLayout = new QHBoxLayout( positionRow );
    positionLayout->setContentsMargins( 11, 0, 11, 0 );
    positionLayout->setSpacing( 8 );
    QLabel *caption = tinyLabel( tr( "Position" ) );
    caption->setMinimumWidth( 62 );
    positionLayout->addWidget( caption );
    triggerPosition = label( QString(), "monoValue" );
    triggerPosition->setAccessibleName( tr( "Trigger position" ) );
    positionLayout->addWidget( triggerPosition, 1 );
    auto *center = pillButton( tr( "Center" ), QString(), tr( "Put the trigger point in the middle of the screen" ) );
    center->setObjectName( "smallButton" );
    connect( center, &QToolButton::clicked, this, [ this ] {
        scope->trigger.position = .5;
        emit triggerCentered();
        setTimebase( scope->horizontal.timebase );
        scopeCanvas->update();
    } );
    positionLayout->addWidget( center );
    layout->addWidget( positionRow );
    triggerPopover->setFixedWidth( 340 );
}


void InstrumentShell::showTriggerPopover() {
    triggerPopover->adjustSize();
    const QPoint anchor = triggerChip->mapToGlobal( QPoint( triggerChip->width(), 0 ) );
    QPoint position( anchor.x() - triggerPopover->width(), anchor.y() - triggerPopover->height() - 8 );
    if ( QScreen *screen = triggerChip->screen() ) {
        const QRect area = screen->availableGeometry();
        position.setX( std::clamp( position.x(), area.left() + 8, std::max( area.left() + 8, area.right() - triggerPopover->width() - 8 ) ) );
        position.setY( std::max( area.top() + 8, position.y() ) );
    }
    triggerPopover->move( position );
    triggerPopover->show();
}


bool InstrumentShell::eventFilter( QObject *watched, QEvent *event ) {
    if ( watched == stage && ( event->type() == QEvent::Resize || event->type() == QEvent::Show ) )
        placeOverlays();
    return QWidget::eventFilter( watched, event );
}


void InstrumentShell::placeOverlays() {
    if ( !stage || !dock )
        return;
    dock->adjustSize();
    dock->move( std::max( 8, ( stage->width() - dock->width() ) / 2 ), stage->height() - dock->height() - 18 );
    dock->raise();
    if ( toast && !toast->text().isEmpty() ) {
        toast->setMaximumWidth( std::max( 200, stage->width() - 80 ) );
        toast->adjustSize();
        toast->move( ( stage->width() - toast->width() ) / 2, dock->y() - toast->height() - 10 );
        toast->raise();
    }
}


void InstrumentShell::updateTriggerSummary() {
    if ( !triggerChip || scope->voltage.empty() )
        return;
    const int source = std::clamp( scope->trigger.source, 0, int( scope->voltage.size() ) - 1 );
    triggerSource->setText( scope->voltage[ size_t( source ) ].name );
    triggerSource->setStyleSheet( QStringLiteral( "color:%1;" ).arg( instrumentTheme().channel( unsigned( source ) ).name() ) );
    const QString edge = scope->trigger.slope == Dso::Slope::Negative ? "fall" : "rise";
    if ( triggerEdge->property( "vectorGlyph" ).toString() != edge ) {
        triggerEdge->setProperty( "vectorGlyph", edge );
        triggerEdge->setPixmap( vectorIcon( edge ).pixmap( triggerEdge->size(), devicePixelRatioF() ) );
    }
    triggerLevel->setText( valueToString( scope->voltage[ size_t( source ) ].trigger, UNIT_VOLTS, 3 ) );
    switch ( scope->trigger.mode ) {
    case Dso::TriggerMode::NORMAL:
        triggerMode->setText( tr( "Normal" ) );
        break;
    case Dso::TriggerMode::SINGLE:
        triggerMode->setText( tr( "Single" ) );
        break;
    case Dso::TriggerMode::ROLL:
        triggerMode->setText( tr( "Roll" ) );
        break;
    default:
        triggerMode->setText( tr( "Auto" ) );
    }
    const int width = triggerChip->layout()->sizeHint().width();
    if ( triggerChip->width() != width ) {
        triggerChip->setFixedWidth( width );
        placeOverlays();
    }
}


void InstrumentShell::showRunState( const QString &text, const char *state ) {
    runState->setText( text );
    if ( runState->property( "state" ).toString() == QLatin1String( state ) )
        return;
    runState->setProperty( "state", QString::fromLatin1( state ) );
    runState->style()->unpolish( runState );
    runState->style()->polish( runState );
}


void InstrumentShell::refreshGlyphs() {
    for ( QLabel *part : findChildren< QLabel * >( "glyph" ) ) {
        const QString icon = part->property( "vectorGlyph" ).toString();
        part->setPixmap( vectorIcon( icon ).pixmap( part->size(), devicePixelRatioF() ) );
    }
}


void InstrumentShell::showShortcuts() {
    QMessageBox box( this );
    box.setWindowTitle( tr( "Keyboard and mouse" ) );
    box.setIcon( QMessageBox::NoIcon );
    box.setTextFormat( Qt::RichText );
    auto key = []( QKeyCombination combination ) { return QKeySequence( combination ).toString( QKeySequence::NativeText ); };
    box.setText( tr( "<table cellspacing='0' cellpadding='3'>"
                     "<tr><td colspan='2'><b>Acquisition</b></td></tr>"
                     "<tr><td>Space</td><td>Run / stop</td></tr>"
                     "<tr><td>S</td><td>Single capture</td></tr>"
                     "<tr><td>A</td><td>Auto setup</td></tr>"
                     "<tr><td>R</td><td>Restart a slow roll</td></tr>"
                     "<tr><td>− / +</td><td>Faster / slower timebase</td></tr>"
                     "<tr><td colspan='2'><b>View</b></td></tr>"
                     "<tr><td>%1 %2 %3</td><td>Oscilloscope, spectrum, XY</td></tr>"
                     "<tr><td>C / V</td><td>Time cursors A–B / level cursors Y1–Y2</td></tr>"
                     "<tr><td>Z</td><td>Zoom between cursors</td></tr>"
                     "<tr><td>G / P / H</td><td>Grid / phosphor / histogram</td></tr>"
                     "<tr><td>I</td><td>Show or hide the setup panel</td></tr>"
                     "<tr><td colspan='2'><b>Files</b></td></tr>"
                     "<tr><td>%4 / %5</td><td>Export the plot / print it</td></tr>"
                     "<tr><td>%6</td><td>Quick save the plot to Pictures › OpenHantek</td></tr>"
                     "<tr><td colspan='2'><b>On the plot</b></td></tr>"
                     "<tr><td>Scroll</td><td>Timebase; over a channel tag: its V/div; on the right edge: trigger level</td></tr>"
                     "<tr><td>Drag</td><td>Channel tags move traces; T moves the trigger; A/B and Y1/Y2 measure</td></tr>"
                     "<tr><td>Double-click</td><td>Centre a trace or the trigger; trigger level to 50 %</td></tr>"
                     "<tr><td>Overview</td><td>Drag to pan, drag its handles to zoom, double-click for the full record</td></tr>"
                     "</table>" )
                     .arg( key( Qt::CTRL | Qt::Key_1 ), key( Qt::CTRL | Qt::Key_2 ), key( Qt::CTRL | Qt::Key_3 ),
                           key( Qt::CTRL | Qt::Key_E ), key( Qt::CTRL | Qt::Key_P ), key( Qt::CTRL | Qt::SHIFT | Qt::Key_E ) ) );
    box.exec();
}


void InstrumentShell::setGridVisible( bool visible ) { gridRail->setChecked( visible ); }


void InstrumentShell::setZoom( bool on ) { zoomRail->setChecked( on ); }


void InstrumentShell::setInspectorVisible( bool visible ) {
    if ( inspectorReveal->isExpanded() != visible )
        toggleInspector();
}


void InstrumentShell::showZoomWindow( double startDivision, double endDivision ) {
    if ( view->viewMode != 0 )
        setViewMode( 0 );
    view->zoomStart = std::clamp( std::min( startDivision, endDivision ), MARGIN_LEFT, MARGIN_RIGHT - .02 );
    view->zoomEnd = std::clamp( std::max( startDivision, endDivision ), view->zoomStart + .02, MARGIN_RIGHT );
    view->zoom = true;
    {
        QSignalBlocker blocker( zoomRail );
        zoomRail->setChecked( true );
    }
    overview->update();
    scopeCanvas->refreshHandles();
    emit zoomToggled( true );
}


void InstrumentShell::setTimeMarkers( double a, double b ) {
    scope->setMarker( 0, std::clamp( a, MARGIN_LEFT, MARGIN_RIGHT ) );
    scope->setMarker( 1, std::clamp( b, MARGIN_LEFT, MARGIN_RIGHT ) );
    setCursors( true );
    measurements->markersChanged();
    overview->markersChanged();
    scopeCanvas->update();
}


void InstrumentShell::setLevelMarkers( unsigned source, double a, double b ) {
    view->voltageCursorSource = std::min( source, unsigned( scope->voltage.size() - 1 ) );
    view->voltageCursor[ 0 ] = std::clamp( a, MARGIN_BOTTOM, MARGIN_TOP );
    view->voltageCursor[ 1 ] = std::clamp( b, MARGIN_BOTTOM, MARGIN_TOP );
    setVoltageCursors( true );
}


void InstrumentShell::refreshDisplay() {
    gridRail->setChecked( view->gridVisible );
    scopeCanvas->setGridVisible( view->gridVisible );
    scopeCanvas->refreshHandles();
    emit displayOptionsChanged();
}


void InstrumentShell::addStatusWidget( QWidget *widget ) { headerExtras->layout()->addWidget( widget ); }


void InstrumentShell::setDocumentName( const QString &name ) {
    documentName->setText( name.isEmpty() ? tr( "Default settings" ) : name );
}


void InstrumentShell::showMessage( const QString &text, int timeoutMs ) {
    toast->setText( text );
    toast->setToolTip( text );
    toast->setVisible( !text.isEmpty() );
    placeOverlays();
    if ( timeoutMs > 0 )
        messageTimer->start( timeoutMs );
    else
        messageTimer->stop();
}


void InstrumentShell::requestRunning( bool run ) {
    if ( sampling != run )
        emit runStopRequested();
}


void InstrumentShell::setConnected( bool connected, const QString &message ) {
    this->connected = connected;
    connectionState->setText( demo ? tr( "Demo mode" ) : connected ? tr( "Connected" ) : tr( "Disconnected" ) );
    connectionState->setVisible( !connected );
    scopeCanvas->setBanner( connected ? QString() : tr( "Oscilloscope disconnected · waiting for it to return" ) );
    if ( !message.isEmpty() )
        showMessage( message, connected ? 4000 : 0 );
}


void InstrumentShell::toggleInspector() {
    inspectorReveal->setExpanded( !inspectorReveal->isExpanded() );
    view->inspectorVisible = inspectorReveal->isExpanded();
    inspectorButton->setChecked( view->inspectorVisible );
    emit inspectorToggled( view->inspectorVisible );
}


void InstrumentShell::updateChannelChrome() {
    QLayout *legendLayout = legendRow->layout();
    while ( QLayoutItem *item = legendLayout->takeAt( 0 ) ) {
        if ( item->widget() )
            item->widget()->deleteLater();
        delete item;
    }
    const InstrumentTheme &theme = instrumentTheme();
    for ( ChannelID channel = 0; channel < scope->voltage.size(); ++channel ) {
        if ( !scope->voltage[ channel ].used )
            continue;
        const QString detail = channel >= spec->channels
                                   ? Dso::mathModeString( Dso::getMathMode( scope->voltage[ channel ] ) ) + QStringLiteral( " · " )
                                   : QString();
        const bool clipped = isClipped( channel );
        QString text = QStringLiteral( "<span style='color:%1'>●</span>&nbsp;&nbsp;<span style='color:%2;font-weight:600'>%3</span>"
                                       "&nbsp;&nbsp;%4%5" )
                           .arg( theme.channel( channel ).name(), clipped ? theme.alert.name() : theme.ink.name(),
                                 scope->voltage[ channel ].name, detail,
                                 valueToString( scope->gain( channel ), UNIT_VOLTS, 3 ) + tr( "/div" ) );
        if ( clipped )
            text += QStringLiteral( "&nbsp;&nbsp;<span style='color:%1'>%2</span>" ).arg( theme.alert.name(), tr( "clipped" ) );
        QLabel *chip = label( text, "legendChip" );
        chip->setTextFormat( Qt::RichText );
        chip->setToolTip( clipped ? tr( "The input exceeds the range of this V/div setting; choose a larger V/div" ) : QString() );
        legendLayout->addWidget( chip );
    }
    if ( measurements ) {
        measurements->channelUsedChanged();
        measurements->resetStatistics();
    }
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
    if ( running )
        showRunState( tr( "Acquiring" ), "neutral" );
    else
        showRunState( tr( "Stopped" ), "alert" );
}


void InstrumentShell::setTimebase( double timebase ) {
    timebaseValue->setText( valueToString( timebase, UNIT_SECONDS, 3 ) + tr( "/div" ) );
    if ( inspector ) {
        inspector->setTimebase( timebase );
        inspector->timebaseChanged( timebase );
    }
    if ( triggerPosition )
        triggerPosition->setText( valueToString( ( scope->trigger.position - .5 ) * timebase * DIVS_TIME, UNIT_SECONDS, 3 ) );
    if ( scopeCanvas )
        scopeCanvas->update();
    if ( measurements )
        measurements->resetStatistics();
    placeOverlays();
}


void InstrumentShell::setSamplerate( double samplerate ) {
    if ( inspector )
        inspector->setSamplerate( samplerate );
    rateInfo->setText( valueToString( samplerate, UNIT_SAMPLES, 3 ) + tr( "/s" ) );
}


void InstrumentShell::showNew( std::shared_ptr< PPresult > analysedData ) {
    scopeCanvas->showNew( analysedData );
    measurements->accumulate( analysedData );

    static const qint64 READOUT_INTERVAL_MS = 80;
    if ( readoutClock.isValid() && readoutClock.elapsed() < READOUT_INTERVAL_MS )
        return;
    readoutClock.restart();

    overview->showNew( analysedData );
    measurements->showNew( analysedData );

    if ( analysedData ) {
        unsigned clipped = 0;
        for ( ChannelID channel = 0; channel < analysedData->channelCount() && channel < 32; ++channel )
            if ( !analysedData->data( channel )->valid )
                clipped |= 1u << channel;
        if ( clipped != clippedChannels ) {
            clippedChannels = clipped;
            updateChannelChrome();
        }
        const unsigned samples = unsigned(
            std::min( double( analysedData->sampleCount() ), scope->horizontal.samplerate * scope->horizontal.timebase * 10 ) );
        pointsInfo->setText( valueToString( samples, UNIT_SAMPLES, 3 ) );
        pointsInfo->setToolTip( tr( "%L1 samples per channel on screen" ).arg( samples ) );
        if ( sampling ) {
            if ( analysedData->softwareTriggerTriggered )
                showRunState( tr( "Triggered" ), "ok" );
            else
                showRunState( scope->trigger.mode == Dso::TriggerMode::AUTO ? tr( "Not triggered" ) : tr( "Waiting for trigger" ),
                              "alert" );
        }
    }
    triggerPosition->setText(
        valueToString( ( scope->trigger.position - 0.5 ) * scope->horizontal.timebase * DIVS_TIME, UNIT_SECONDS, 3 ) );
    updateTriggerSummary();
}

void InstrumentShell::setDarkMode( bool dark ) {
    applyInstrumentTheme( qApp, dark );
    view->theme = int( dark ? Dso::Themes::THEME_DARK : Dso::Themes::THEME_LIGHT );
    QSettings settings;
    settings.setValue( "view/theme", view->theme );
    refreshVectorIcons( this );
    refreshGlyphs();
    if ( auto *shadow = qobject_cast< QGraphicsDropShadowEffect * >( dock->graphicsEffect() ) )
        shadow->setColor( shadowColor() );
    inspector->refreshTheme();
    updateChannelChrome();
    updateTriggerSummary();
    overview->update();
    scopeCanvas->update();
    emit darkModeChanged( dark );
}
void InstrumentShell::setCursors( bool visible ) {
    const bool changed = view->cursorsVisible != visible;
    view->cursorsVisible = visible;
    {
        QSignalBlocker blocker( cursorRail );
        cursorRail->setChecked( visible );
    }
    if ( scopeCanvas )
        scopeCanvas->update();
    if ( measurements && changed )
        measurements->cursorsVisibilityChanged( visible );
    emit cursorsToggled( visible );
}
void InstrumentShell::setVoltageCursors( bool visible ) {
    view->voltageCursorsVisible = visible;
    {
        QSignalBlocker blocker( levelRail );
        levelRail->setChecked( visible );
    }
    for ( int i = 0; i < cursorSourceActions.size(); ++i )
        cursorSourceActions[ i ]->setChecked( unsigned( i ) == view->voltageCursorSource );
    if ( scopeCanvas )
        scopeCanvas->update();
    emit voltageCursorsToggled( visible );
}
void InstrumentShell::setViewMode( int mode ) {
    mode = std::clamp( mode, 0, int( viewActions.size() ) - 1 );
    view->viewMode = mode;
    shownView = mode;
    viewActions[ mode ]->setChecked( true );
    viewPicker->setText( viewActions[ mode ]->text().section( '\t', 0, 0 ) );
    scopeCanvas->setViewMode( mode );
    cursorRail->setEnabled( mode != 2 );
    levelRail->setEnabled( mode != 2 );
    zoomRail->setEnabled( mode == 0 );
    overviewReveal->setExpanded( mode == 0 );
    inspector->setViewMode( mode );
    emit viewModeChanged( mode );
}
void InstrumentShell::stepTimebase( int direction ) {
    const double current = scope->horizontal.timebase;
    double chosen = current;
    const auto &steps = timebaseSteps();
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
    setVoltageCursors( view->voltageCursorsVisible );
    {
        QSignalBlocker block( zoomRail );
        zoomRail->setChecked( view->zoom );
    }
    gridRail->setChecked( view->gridVisible );
    scopeCanvas->setGridVisible( view->gridVisible );
    if ( view->viewMode != shownView )
        setViewMode( view->viewMode );
    setInspectorVisible( view->inspectorVisible );
    scopeCanvas->refreshHandles();
    overview->update();
    updateTriggerSummary();
    emit zoomToggled( view->zoom );
}

void InstrumentShell::setExportMenu( QMenu *menu ) {
    exportControl->setMenu( menu );
    exportControl->setPopupMode( QToolButton::InstantPopup );
}

void InstrumentShell::setDeviceMenu( QMenu *menu ) {
    deviceButton->setMenu( menu );
    deviceButton->setPopupMode( QToolButton::InstantPopup );
    deviceButton->setProperty( "hasMenu", menu != nullptr );
    deviceButton->style()->unpolish( deviceButton );
    deviceButton->style()->polish( deviceButton );
}
