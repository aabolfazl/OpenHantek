// SPDX-License-Identifier: GPL-2.0-or-later

#include <QBoxLayout>
#include <QLabel>
#include <QToolButton>

#include "instrumentshell.h"

#include "glscope.h"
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
    columnLayout->addWidget( overview );

    columnLayout->addWidget( buildDomainRow() );

    scopeCanvas = new ScopeCanvas( scope, view );
    // The plot is the point of the window: everything else is fixed height, so
    // give it a floor as well as the stretch, or a tall measurement panel can
    // squeeze it to nothing.
    scopeCanvas->setMinimumHeight( 260 );
    columnLayout->addWidget( scopeCanvas, 1 );

    columnLayout->addWidget( buildAxisRow() );
    columnLayout->addWidget( buildPlotFooter() );
    columnLayout->addWidget( buildTimeControl() );

    measurements = new MeasurementPanel( scope, view );
    columnLayout->addWidget( measurements );

    bodyLayout->addWidget( column, 1 );

    inspector = new Inspector( scope, spec, view );
    bodyLayout->addWidget( inspector );

    root->addWidget( body, 1 );
    root->addWidget( buildStatusStrip( demoMode ) );

    connect( scopeCanvas, &ScopeCanvas::markersChanged, overview, &OverviewStrip::markersChanged );

    updateChannelChrome();
    setTimebase( scope->horizontal.timebase );
    setSamplerate( scope->horizontal.samplerate );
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
    return bar;
}


QWidget *InstrumentShell::buildToolBar() {
    QWidget *bar = new QWidget();
    bar->setObjectName( "toolBarRow" );
    QHBoxLayout *layout = new QHBoxLayout( bar );
    layout->setContentsMargins( 12, 0, 12, 0 );
    layout->setSpacing( 5 );

    runStopButton = toolButton( tr( "Stop" ), tr( "Start and stop the sampling" ) );
    connect( runStopButton, &QToolButton::clicked, this, &InstrumentShell::runStopRequested );
    layout->addWidget( runStopButton );

    QToolButton *single = toolButton( tr( "Single" ), tr( "Capture a single triggered frame" ) );
    connect( single, &QToolButton::clicked, this, &InstrumentShell::singleRequested );
    layout->addWidget( single );

    QToolButton *autoSetup = quietButton( tr( "Auto setup" ), tr( "Pick a timebase and range that fit the signal" ) );
    connect( autoSetup, &QToolButton::clicked, this, &InstrumentShell::autoSetupRequested );
    layout->addWidget( autoSetup );

    layout->addStretch( 1 );

    viewSwitch = new Segmented();
    viewSwitch->addSegment( tr( "Oscilloscope" ) );
    viewSwitch->addSegment( tr( "Spectrum" ) );
    viewSwitch->addSegment( tr( "XY" ) );
    viewSwitch->setMinimumWidth( 260 );
    connect( viewSwitch, &Segmented::activated, this, &InstrumentShell::viewModeChanged );
    layout->addWidget( viewSwitch );

    layout->addStretch( 1 );

    QToolButton *exportButton = quietButton( tr( "Export" ), tr( "Export the capture" ) );
    connect( exportButton, &QToolButton::clicked, this, &InstrumentShell::exportRequested );
    layout->addWidget( exportButton );

    return bar;
}


QWidget *InstrumentShell::buildIconRail() {
    QWidget *rail = new QWidget();
    rail->setObjectName( "iconRail" );
    QVBoxLayout *layout = new QVBoxLayout( rail );
    layout->setContentsMargins( 4, 8, 4, 8 );
    layout->setSpacing( 7 );

    // Icons come from the theme-matched set the application already ships.
    const QString iconPath = instrumentTheme().dark ? ":/images/darktheme/" : ":/images/lighttheme/";
    const struct {
        const char *icon;
        const char *toolTip;
    } entries[] = {
        { "play.svg", QT_TR_NOOP( "Acquisition" ) },   { "measure.svg", QT_TR_NOOP( "Cursors" ) },
        { "zoom.svg", QT_TR_NOOP( "Zoom" ) },          { "phosphor.svg", QT_TR_NOOP( "Persistence" ) },
        { "histogram.svg", QT_TR_NOOP( "Histogram" ) },
    };
    for ( const auto &entry : entries ) {
        QToolButton *button = railButton( tr( entry.toolTip ) );
        button->setIcon( QIcon( iconPath + QString::fromLatin1( entry.icon ) ) );
        button->setIconSize( QSize( 16, 16 ) );
        layout->addWidget( button );
    }
    layout->addStretch( 1 );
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


QWidget *InstrumentShell::buildDomainRow() {
    QWidget *row = new QWidget();
    row->setObjectName( "domainRow" );
    QHBoxLayout *layout = new QHBoxLayout( row );
    layout->setContentsMargins( 12, 0, 12, 0 );
    layout->setSpacing( 12 );

    layout->addWidget( faint( tr( "TIME DOMAIN" ) ) );
    domainCoupling = monoInfo( QString() );
    layout->addWidget( domainCoupling );
    layout->addStretch( 1 );

    // The design's trigger chip: source, edge and level, in the plot's corner
    // where the eye already is rather than only in the inspector.
    triggerSummary = monoInfo( QString() );
    layout->addWidget( triggerSummary );
    return row;
}


QWidget *InstrumentShell::buildAxisRow() {
    QWidget *row = new QWidget();
    row->setObjectName( "axisRow" );
    QHBoxLayout *layout = new QHBoxLayout( row );
    layout->setContentsMargins( 12, 0, 12, 0 );
    layout->setSpacing( 0 );
    // One tick label per division boundary, spread evenly: the plot is exactly
    // DIVS_TIME divisions wide, so the labels line up with the grid.
    for ( int tick = 0; tick <= int( DIVS_TIME ) / 2; ++tick ) {
        QLabel *entry = faint( QString() );
        entry->setAlignment( tick == 0 ? Qt::AlignLeft : ( tick == int( DIVS_TIME ) / 2 ? Qt::AlignRight : Qt::AlignCenter ) );
        axisLabels.append( entry );
        layout->addWidget( entry, 1 );
    }
    return row;
}


void InstrumentShell::updateAxisLabels() {
    const int count = axisLabels.size();
    if ( count < 2 )
        return;
    // Labels run from the left edge to the right edge of the plot, with T = 0
    // at the centre, matching the "T = 0 at center" note in the footer.
    const double halfSpan = scope->horizontal.timebase * DIVS_TIME / 2.0;
    for ( int i = 0; i < count; ++i ) {
        const double fraction = double( i ) / double( count - 1 );
        const double time = -halfSpan + fraction * halfSpan * 2.0;
        axisLabels[ i ]->setText( valueToString( time, UNIT_SECONDS, 3 ) );
    }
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
    layout->addWidget( monoInfo( tr( "T = 0 at center" ) ) );
    return footer;
}


QWidget *InstrumentShell::buildTimeControl() {
    QWidget *row = new QWidget();
    row->setObjectName( "timeControl" );
    QHBoxLayout *layout = new QHBoxLayout( row );
    layout->setContentsMargins( 12, 0, 12, 0 );
    layout->setSpacing( 8 );

    layout->addWidget( tinyLabel( tr( "Timebase" ) ) );
    timebaseValue = monoValue( QString() );
    timebaseValue->setFont( monoFont( 11 ) );
    timebaseValue->setMinimumWidth( 111 );
    timebaseValue->setAlignment( Qt::AlignCenter );
    layout->addWidget( timebaseValue );

    layout->addSpacing( 9 );
    layout->addWidget( tinyLabel( tr( "Position" ) ) );
    triggerChip = monoValue( QString() );
    triggerChip->setFont( monoFont( 11 ) );
    layout->addWidget( triggerChip );

    layout->addStretch( 1 );

    QToolButton *cursors = quietButton( tr( "Cursors" ), tr( "Show the measurement cursors" ) );
    cursors->setCheckable( true );
    connect( cursors, &QToolButton::toggled, this, &InstrumentShell::cursorsToggled );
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
        QLabel *entry = monoInfo( QStringLiteral( "— %1  %2" )
                                      .arg( scope->voltage[ channel ].name,
                                            valueToString( scope->gain( channel ), UNIT_VOLTS, 3 ) + tr( "/div" ) ) );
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
    runStopButton->setText( running ? tr( "Stop" ) : tr( "Start" ) );
    statusAcquiring->setText( running ? tr( "Acquiring" ) : tr( "Stopped" ) );
}


void InstrumentShell::setTimebase( double timebase ) {
    timebaseValue->setText( valueToString( timebase, UNIT_SECONDS, 3 ) + tr( " / div" ) );
    updateAxisLabels();
}


void InstrumentShell::updateTriggerSummary() {
    const ChannelID source = ChannelID( scope->trigger.source );
    const QString sourceName =
        source < scope->voltage.size() ? scope->voltage[ source ].name : tr( "MATH" );
    const QString edge = scope->trigger.slope == Dso::Slope::Positive ? QStringLiteral( "↗" )
                         : scope->trigger.slope == Dso::Slope::Negative
                             ? QStringLiteral( "↘" )
                             : QStringLiteral( "↕" );
    const double level = source < scope->voltage.size() ? scope->voltage[ source ].trigger : 0.0;
    triggerSummary->setText( QStringLiteral( "T │ %1 %2 %3" )
                                 .arg( sourceName, edge, valueToString( level, UNIT_VOLTS, 3 ) ) );

    const Dso::Coupling coupling = scope->coupling( 0, spec );
    domainCoupling->setText( tr( "%1 coupled" ).arg( Dso::couplingString( coupling ) ) );
}


void InstrumentShell::setSamplerate( double samplerate ) {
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
        const unsigned samples = analysedData->sampleCount();
        plotInfoPoints->setText( valueToString( samples, UNIT_SAMPLES, 3 ) );
        statusSamples->setText( tr( "%L1 samples / channel" ).arg( samples ) );
        plotCoupling->setText( analysedData->softwareTriggerTriggered ? tr( "Triggered" ) : tr( "Auto" ) );
    }
    // Trigger position as a time from the centre of the screen, which is where
    // the design puts T = 0.
    const double fromCentre = ( scope->trigger.position - 0.5 ) * scope->horizontal.timebase * DIVS_TIME;
    triggerChip->setText( valueToString( fromCentre, UNIT_SECONDS, 3 ) );
    updateTriggerSummary();
}
