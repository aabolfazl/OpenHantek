// SPDX-License-Identifier: GPL-2.0-or-later

#include <QBoxLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QToolButton>

#include <algorithm>

#include "inspector.h"

#include "hantekdso/controlspecification.h"
#include "instrumenttheme.h"
#include "instrumentwidgets.h"
#include "scopesettings.h"
#include "utils/printutils.h"
#include "viewsettings.h"

using namespace InstrumentUi;

/// Padding inside an inspector section, matching the design's 11px gutter.
static const int SECTION_PAD = 11;


InspectorSection::InspectorSection( const QString &title, QWidget *trailing, QWidget *parent ) : QWidget( parent ) {
    setObjectName( "inspectorSection" );
    QVBoxLayout *outer = new QVBoxLayout( this );
    outer->setContentsMargins( 0, 0, 0, 0 );
    outer->setSpacing( 0 );
    outer->addWidget( sectionBar( title, trailing ) );

    QWidget *body = new QWidget();
    bodyLayout = new QVBoxLayout( body );
    bodyLayout->setContentsMargins( SECTION_PAD, 10, SECTION_PAD, SECTION_PAD );
    bodyLayout->setSpacing( 7 );
    outer->addWidget( body );
}


void InspectorSection::addRow( QWidget *row ) { bodyLayout->addWidget( row ); }


void InspectorSection::addLabelledRow( const QString &text, QWidget *control ) {
    QWidget *row = new QWidget();
    QHBoxLayout *layout = new QHBoxLayout( row );
    layout->setContentsMargins( 0, 0, 0, 0 );
    layout->setSpacing( 8 );
    QLabel *caption = tinyLabel( text );
    caption->setMinimumWidth( 62 );
    layout->addWidget( caption );
    layout->addWidget( control, 1 );
    bodyLayout->addWidget( row );
}


// ---------------------------------------------------------------- Inspector

Inspector::Inspector( DsoSettingsScope *scope, const Dso::ControlSpecification *spec, DsoSettingsView *view, QWidget *parent )
    : QWidget( parent ), scope( scope ), spec( spec ), view( view ) {
    setObjectName( "inspector" );

    QVBoxLayout *outer = new QVBoxLayout( this );
    outer->setContentsMargins( 0, 0, 0, 0 );
    outer->setSpacing( 0 );

    QLabel *live = badge( tr( "LIVE" ) );
    outer->addWidget( sectionBar( tr( "Instrument setup" ), live, true ) );

    QScrollArea *scrollArea = new QScrollArea();
    scrollArea->setObjectName( "inspectorScroll" );
    scrollArea->setWidgetResizable( true );
    scrollArea->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
    scrollArea->setFrameShape( QFrame::NoFrame );

    QWidget *column = new QWidget();
    column->setObjectName( "inspectorBody" );
    columnLayout = new QVBoxLayout( column );
    columnLayout->setContentsMargins( 0, 0, 0, 0 );
    columnLayout->setSpacing( 0 );

    columnLayout->addWidget( buildVertical() );
    columnLayout->addWidget( buildTrigger() );
    columnLayout->addWidget( buildAcquisition() );
    columnLayout->addWidget( buildDisplay() );
    columnLayout->addStretch( 1 );

    scrollArea->setWidget( column );
    outer->addWidget( scrollArea, 1 );

    loadSettings();
}


QWidget *Inspector::buildChannelCard( ChannelID channel ) {
    const bool isMath = channel >= spec->channels;
    ChannelRow row;

    QWidget *card = new QWidget();
    card->setObjectName( "channelCard" );
    QVBoxLayout *cardLayout = new QVBoxLayout( card );
    cardLayout->setContentsMargins( 0, 0, 0, 0 );
    cardLayout->setSpacing( 7 );

    // Header: coloured tag, name, role, enable toggle.
    QWidget *header = new QWidget();
    QHBoxLayout *headerLayout = new QHBoxLayout( header );
    headerLayout->setContentsMargins( 0, 0, 0, 0 );
    headerLayout->setSpacing( 7 );

    const QColor accent = instrumentTheme().channel( channel );
    row.tag = new QLabel( isMath ? QStringLiteral( "ƒ" ) : QString::number( channel + 1 ) );
    row.tag->setObjectName( "channelTag" );
    row.tag->setAlignment( Qt::AlignCenter );
    row.tag->setFont( monoFont( 10 ) );
    // The tag is the one place a channel colour appears in the inspector, so it
    // is set from the theme rather than the stylesheet, which is colour-blind.
    row.tag->setStyleSheet( QString( "color:%1; border:1px solid %1; border-radius:1px;"
                                     "min-width:15px; max-width:15px; min-height:15px; max-height:15px;" )
                                .arg( accent.name() ) );
    headerLayout->addWidget( row.tag );

    QLabel *name = new QLabel( isMath ? tr( "Math" ) : tr( "Channel %1" ).arg( channel + 1 ) );
    name->setObjectName( "eyebrow" );
    headerLayout->addWidget( name );
    headerLayout->addWidget( faint( isMath ? tr( "derived" ) : ( channel == 0 ? tr( "Input" ) : tr( "Output" ) ) ) );
    headerLayout->addStretch( 1 );

    row.toggle = new QCheckBox();
    row.toggle->setObjectName( "toggle" );
    if ( scope->toolTipVisible )
        row.toggle->setToolTip( tr( "Show this channel" ) );
    headerLayout->addWidget( row.toggle );
    cardLayout->addWidget( header );

    // Scale.
    QWidget *scaleRow = new QWidget();
    QHBoxLayout *scaleLayout = new QHBoxLayout( scaleRow );
    scaleLayout->setContentsMargins( 0, 0, 0, 0 );
    scaleLayout->setSpacing( 8 );
    QLabel *scaleCaption = tinyLabel( tr( "Scale" ) );
    scaleCaption->setMinimumWidth( 42 );
    scaleLayout->addWidget( scaleCaption );
    row.scale = new QComboBox();
    row.scale->setObjectName( "scaleSelect" );
    row.scale->setFont( monoFont( 13 ) );
    if ( scope->toolTipVisible )
        row.scale->setToolTip( tr( "Voltage range per vertical screen division" ) );
    scaleLayout->addWidget( row.scale, 1 );
    scaleLayout->addWidget( tinyLabel( tr( "/ div" ) ) );
    cardLayout->addWidget( scaleRow );

    // Probe and coupling, or the math operation.
    QWidget *secondRow = new QWidget();
    QHBoxLayout *secondLayout = new QHBoxLayout( secondRow );
    secondLayout->setContentsMargins( 0, 0, 0, 0 );
    secondLayout->setSpacing( 8 );
    QLabel *secondCaption = tinyLabel( isMath ? tr( "Operation" ) : tr( "Probe" ) );
    secondCaption->setMinimumWidth( 42 );
    secondLayout->addWidget( secondCaption );

    if ( isMath ) {
        row.misc = new QComboBox();
        row.misc->setFont( monoFont( 11 ) );
        for ( auto mode : Dso::MathModeEnum )
            row.misc->addItem( Dso::mathModeString( mode ) );
        if ( scope->toolTipVisible )
            row.misc->setToolTip( tr( "Select the mathematical operation for this channel" ) );
        secondLayout->addWidget( row.misc, 1 );
    } else {
        row.probe = new QComboBox();
        row.probe->setObjectName( "miniSelect" );
        row.probe->setFont( monoFont( 11 ) );
        row.probe->addItem( QStringLiteral( "1×" ), 1 );
        row.probe->addItem( QStringLiteral( "10×" ), 10 );
        row.probe->addItem( QStringLiteral( "100×" ), 100 );
        if ( scope->toolTipVisible )
            row.probe->setToolTip( tr( "Probe attenuation" ) );
        secondLayout->addWidget( row.probe );

        row.misc = new QComboBox();
        row.misc->setObjectName( "miniSelect" );
        row.misc->setFont( monoFont( 11 ) );
        for ( Dso::Coupling c : spec->couplings )
            if ( c == Dso::Coupling::DC || scope->hasACcoupling || scope->hasACmodification )
                row.misc->addItem( Dso::couplingString( c ) );
        if ( scope->toolTipVisible )
            row.misc->setToolTip( tr( "Select DC or AC coupling" ) );
        secondLayout->addWidget( row.misc );

        // A compact latching button rather than a labelled checkbox: a check box
        // plus the word "Invert" does not fit beside the probe and coupling
        // selects inside a 270px panel, and the label ends up elided to "Inv".
        row.invert = new QToolButton();
        row.invert->setObjectName( "miniToggle" );
        row.invert->setText( tr( "Invert" ) );
        row.invert->setCheckable( true );
        if ( scope->toolTipVisible )
            row.invert->setToolTip( tr( "Mirror this channel on the time axis" ) );
        secondLayout->addWidget( row.invert );
    }
    cardLayout->addWidget( secondRow );

    channelRows.append( row );

    // ---- signals

    connect( row.toggle, &QCheckBox::toggled, this, [ this, channel ]( bool checked ) {
        scope->voltage[ channel ].used = checked;
        scope->voltage[ channel ].visible = checked;
        emit usedChannelChanged( channel, checked );
    } );
    connect( row.scale, &QComboBox::currentIndexChanged, this, [ this, channel ]( int index ) {
        if ( index < 0 )
            return;
        scope->voltage[ channel ].gainStepIndex = unsigned( index );
        emit gainChanged( channel, scope->gain( channel ) );
    } );
    if ( row.probe ) {
        connect( row.probe, &QComboBox::currentIndexChanged, this, [ this, channel ]( int index ) {
            if ( index < 0 )
                return;
            const double attenuation = channelRows[ int( channel ) ].probe->itemData( index ).toDouble();
            scope->voltage[ channel ].probeAttn = attenuation;
            refreshGainStrings( channel );
            // Probe first: it scales the gain that the next signal reports.
            emit probeAttnChanged( channel, attenuation );
            emit gainChanged( channel, scope->gain( channel ) );
        } );
    }
    if ( row.invert ) {
        connect( row.invert, &QToolButton::toggled, this, [ this, channel ]( bool checked ) {
            scope->voltage[ channel ].inverted = checked;
            emit invertedChanged( channel, checked );
        } );
    }
    connect( row.misc, &QComboBox::currentIndexChanged, this, [ this, channel, isMath ]( int index ) {
        if ( index < 0 )
            return;
        scope->voltage[ channel ].couplingOrMathIndex = unsigned( index );
        if ( isMath ) {
            refreshGainStrings( channel );
            emit mathModeChanged( Dso::getMathMode( scope->voltage[ channel ] ) );
        } else {
            emit couplingChanged( channel, scope->coupling( channel, spec ) );
        }
    } );

    return card;
}


InspectorSection *Inspector::buildVertical() {
    InspectorSection *section =
        new InspectorSection( tr( "Vertical" ), faint( tr( "%1 channels" ).arg( spec->channels ) ) );
    for ( ChannelID channel = 0; channel < scope->voltage.size(); ++channel ) {
        if ( channel )
            section->addRow( hairline() );
        section->addRow( buildChannelCard( channel ) );
    }
    return section;
}


InspectorSection *Inspector::buildTrigger() {
    InspectorSection *section = new InspectorSection( tr( "Trigger" ) );

    triggerMode = new Segmented();
    rebuildTriggerModes( spec->triggerModes.size() );
    section->addRow( triggerMode );

    triggerSource = new QComboBox();
    triggerSource->setFont( monoFont( 11 ) );
    for ( ChannelID channel = 0; channel < spec->channels; ++channel )
        triggerSource->addItem( tr( "Channel %1" ).arg( channel + 1 ) );
    triggerSource->addItem( tr( "Math" ) );
    section->addLabelledRow( tr( "Source" ), triggerSource );

    triggerEdge = new Segmented();
    for ( Dso::Slope slope : Dso::SlopeEnum )
        triggerEdge->addSegment( Dso::slopeString( slope ) );
    section->addLabelledRow( tr( "Edge" ), triggerEdge );

    QWidget *levelRow = new QWidget();
    QHBoxLayout *levelLayout = new QHBoxLayout( levelRow );
    levelLayout->setContentsMargins( 0, 0, 0, 0 );
    levelLayout->setSpacing( 8 );
    QLabel *levelCaption = tinyLabel( tr( "Level" ) );
    levelCaption->setMinimumWidth( 62 );
    levelLayout->addWidget( levelCaption );
    triggerLevel = new QSlider( Qt::Horizontal );
    triggerLevel->setRange( -100, 100 );
    levelLayout->addWidget( triggerLevel, 1 );
    triggerLevelValue = monoValue( QStringLiteral( "0.00 V" ) );
    triggerLevelValue->setFont( monoFont( 11 ) );
    triggerLevelValue->setMinimumWidth( 54 );
    triggerLevelValue->setAlignment( Qt::AlignRight | Qt::AlignVCenter );
    levelLayout->addWidget( triggerLevelValue );
    section->addRow( levelRow );

    connect( triggerMode, &Segmented::activated, this, [ this ]( int index ) {
        scope->trigger.mode = spec->triggerModes[ size_t( index ) ];
        emit triggerModeChanged( scope->trigger.mode );
    } );
    connect( triggerEdge, &Segmented::activated, this, [ this ]( int index ) {
        scope->trigger.slope = Dso::Slope( index );
        emit triggerSlopeChanged( scope->trigger.slope );
    } );
    connect( triggerSource, &QComboBox::currentIndexChanged, this, [ this ]( int index ) {
        if ( index < 0 )
            return;
        scope->trigger.source = index;
        emit triggerSourceChanged( index );
    } );

    return section;
}


InspectorSection *Inspector::buildAcquisition() {
    InspectorSection *section = new InspectorSection( tr( "Acquisition" ) );

    sampleRate = new QComboBox();
    sampleRate->setFont( monoFont( 11 ) );
    section->addLabelledRow( tr( "Sample rate" ), sampleRate );

    timebase = new QComboBox();
    timebase->setFont( monoFont( 11 ) );
    section->addLabelledRow( tr( "Timebase" ), timebase );

    connect( sampleRate, &QComboBox::currentIndexChanged, this, [ this ]( int index ) {
        if ( index < 0 )
            return;
        emit samplerateChanged( sampleRate->itemData( index ).toDouble() );
    } );
    connect( timebase, &QComboBox::currentIndexChanged, this, [ this ]( int index ) {
        if ( index < 0 )
            return;
        emit timebaseSelected( timebase->itemData( index ).toDouble() );
    } );

    return section;
}


InspectorSection *Inspector::buildDisplay() {
    InspectorSection *section = new InspectorSection( tr( "Display" ) );
    section->addRow( faint( tr( "Interpolation, phosphor and colours live in Settings." ) ) );
    return section;
}


void Inspector::rebuildTriggerModes( size_t count ) {
    count = std::min( std::max( count, size_t( 1 ) ), spec->triggerModes.size() );
    if ( count == visibleTriggerModes )
        return;
    const int previous = triggerMode->currentIndex();
    triggerMode->clear();
    for ( size_t i = 0; i < count; ++i )
        triggerMode->addSegment( Dso::triggerModeString( spec->triggerModes[ i ] ) );
    visibleTriggerModes = count;
    if ( previous >= 0 && previous < int( count ) )
        triggerMode->setCurrentIndex( previous );
}


void Inspector::timebaseChanged( double timebaseValue ) {
    if ( scope->trigger.mode == Dso::TriggerMode::ROLL )
        return;
    rebuildTriggerModes( timebaseValue > 0.1 ? spec->triggerModes.size() : spec->triggerModes.size() - 1 );
}


void Inspector::refreshGainStrings( ChannelID channel ) {
    ChannelRow &row = channelRows[ int( channel ) ];
    const bool isMath = channel >= spec->channels;
    const std::vector< double > &steps = isMath ? scope->mathGainSteps : scope->gainSteps;
    const double attenuation = scope->voltage[ channel ].probeAttn;

    QSignalBlocker blocker( row.scale );
    const int previous = row.scale->currentIndex();
    row.scale->clear();
    for ( double step : steps )
        row.scale->addItem( valueToString( step * attenuation, UNIT_VOLTS, 3 ) );
    row.scale->setCurrentIndex( previous < 0 ? int( scope->voltage[ channel ].gainStepIndex ) : previous );
}


void Inspector::loadSettings() {
    for ( ChannelID channel = 0; channel < scope->voltage.size(); ++channel ) {
        refreshGainStrings( channel );
        setChannelUsed( channel, scope->voltage[ channel ].used );
        setGain( channel, scope->voltage[ channel ].gainStepIndex );
        setProbeAttn( channel, scope->voltage[ channel ].probeAttn );
        if ( channel < spec->channels ) {
            setCoupling( channel, scope->voltage[ channel ].couplingOrMathIndex );
            setInverted( channel, scope->voltage[ channel ].inverted );
        } else {
            setMathMode( scope->voltage[ channel ].couplingOrMathIndex );
        }
    }
    setTriggerMode( scope->trigger.mode );
    setTriggerSlope( scope->trigger.slope );
    setTriggerSource( scope->trigger.source );
    setSamplerate( scope->horizontal.samplerate );
    setTimebase( scope->horizontal.timebase );
    // Applies the ROLL rule to the freshly built segments: it is only valid
    // above 100 ms/div and must not be on offer at ordinary timebases.
    timebaseChanged( scope->horizontal.timebase );
    setTriggerMode( scope->trigger.mode );
}


void Inspector::setChannelUsed( ChannelID channel, bool used ) {
    if ( int( channel ) >= channelRows.size() )
        return;
    QSignalBlocker blocker( channelRows[ int( channel ) ].toggle );
    channelRows[ int( channel ) ].toggle->setChecked( used );
}


void Inspector::setGain( ChannelID channel, unsigned gainStepIndex ) {
    if ( int( channel ) >= channelRows.size() )
        return;
    QSignalBlocker blocker( channelRows[ int( channel ) ].scale );
    channelRows[ int( channel ) ].scale->setCurrentIndex( int( gainStepIndex ) );
}


void Inspector::setCoupling( ChannelID channel, unsigned couplingIndex ) {
    if ( int( channel ) >= channelRows.size() || !channelRows[ int( channel ) ].misc )
        return;
    QSignalBlocker blocker( channelRows[ int( channel ) ].misc );
    channelRows[ int( channel ) ].misc->setCurrentIndex( int( couplingIndex ) );
}


void Inspector::setProbeAttn( ChannelID channel, double attenuation ) {
    if ( int( channel ) >= channelRows.size() || !channelRows[ int( channel ) ].probe )
        return;
    QComboBox *probe = channelRows[ int( channel ) ].probe;
    QSignalBlocker blocker( probe );
    const int index = probe->findData( int( attenuation ) );
    probe->setCurrentIndex( index < 0 ? 0 : index );
}


void Inspector::setInverted( ChannelID channel, bool inverted ) {
    if ( int( channel ) >= channelRows.size() || !channelRows[ int( channel ) ].invert )
        return;
    QSignalBlocker blocker( channelRows[ int( channel ) ].invert );
    channelRows[ int( channel ) ].invert->setChecked( inverted );
}


void Inspector::setMathMode( unsigned mathModeIndex ) {
    if ( channelRows.isEmpty() )
        return;
    ChannelRow &row = channelRows.last();
    if ( !row.misc )
        return;
    QSignalBlocker blocker( row.misc );
    row.misc->setCurrentIndex( int( mathModeIndex ) );
}


void Inspector::setTriggerMode( Dso::TriggerMode mode ) {
    const int index =
        int( std::find( spec->triggerModes.begin(), spec->triggerModes.end(), mode ) - spec->triggerModes.begin() );
    triggerMode->setCurrentIndex( index ); // a hidden ROLL is out of range and ignored
}


void Inspector::setTriggerSlope( Dso::Slope slope ) { triggerEdge->setCurrentIndex( int( slope ) ); }


void Inspector::setTriggerSource( int source ) {
    QSignalBlocker blocker( triggerSource );
    triggerSource->setCurrentIndex( source );
}


void Inspector::setSamplerate( double samplerate ) {
    QSignalBlocker blocker( sampleRate );
    if ( sampleRate->count() == 0 ) {
        for ( double rate : { 1e5, 2e5, 5e5, 1e6, 2e6, 5e6, 1e7, 2e7, 3e7, 4.8e7 } )
            sampleRate->addItem( valueToString( rate, UNIT_SAMPLES, 3 ) + tr( "/s" ), rate );
    }
    const int index = sampleRate->findData( samplerate );
    if ( index >= 0 )
        sampleRate->setCurrentIndex( index );
}


void Inspector::setTimebase( double timebaseValue ) {
    QSignalBlocker blocker( timebase );
    if ( timebase->count() == 0 ) {
        for ( double base : { 1e-6, 2e-6, 5e-6, 1e-5, 2e-5, 5e-5, 1e-4, 2e-4, 5e-4, 1e-3, 2e-3, 5e-3, 1e-2, 2e-2, 5e-2,
                              1e-1, 2e-1, 5e-1, 1e0 } )
            timebase->addItem( valueToString( base, UNIT_SECONDS, 3 ) + tr( "/div" ), base );
    }
    const int index = timebase->findData( timebaseValue );
    if ( index >= 0 )
        timebase->setCurrentIndex( index );
}
