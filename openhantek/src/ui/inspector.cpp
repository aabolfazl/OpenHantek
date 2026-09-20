// SPDX-License-Identifier: GPL-2.0-or-later

#include <QBoxLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QPainter>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QStyleOption>
#include <QToolButton>

#include <algorithm>

#include "animatedreveal.h"
#include "inspector.h"

#include "hantekdso/controlspecification.h"
#include "instrumenttheme.h"
#include "instrumentwidgets.h"
#include "scopesettings.h"
#include "utils/printutils.h"
#include "viewsettings.h"

using namespace InstrumentUi;

// A compact native check control, painted with vectors at the display's scale.
// QCheckBox keeps keyboard, focus and accessibility behaviour intact.
class ChannelSwitch final : public QCheckBox {
  public:
    explicit ChannelSwitch( unsigned channel, const bool *reduced ) : channel( channel ), reduced( reduced ) {
        setFixedSize( 29, 17 );
        motion.setDuration( 140 );
        motion.setEasingCurve( QEasingCurve::InOutCubic );
        connect( &motion, &QVariantAnimation::valueChanged, this, [ this ]( const QVariant &v ) {
            position = v.toReal();
            update();
        } );
        connect( this, &QCheckBox::toggled, this, [ this ]( bool checked ) {
            motion.stop();
            if ( !isVisible() || *this->reduced ) {
                position = checked ? 1. : 0.;
                update();
                return;
            }
            motion.setStartValue( position );
            motion.setEndValue( checked ? 1. : 0. );
            motion.start();
        } );
    }

  protected:
    bool hitButton( const QPoint &p ) const override { return rect().contains( p ); }
    void paintEvent( QPaintEvent * ) override {
        const auto &t = instrumentTheme();
        QPainter p( this );
        p.setRenderHint( QPainter::Antialiasing );
        QColor accent = t.channel( channel );
        QColor track = isChecked() ? accent : t.line;
        if ( !isEnabled() )
            track.setAlphaF( .4 );
        p.setPen( Qt::NoPen );
        p.setBrush( track );
        p.drawRoundedRect( QRectF( 1, 2, 27, 13 ), 6.5, 6.5 );
        p.setBrush( isChecked() ? ( t.dark ? QColor( "#25292c" ) : QColor( "#ffffff" ) ) : t.muted );
        if ( motion.state() != QAbstractAnimation::Running )
            position = isChecked() ? 1. : 0.;
        p.drawEllipse( QRectF( 3 + 13 * position, 4, 9, 9 ) );
        if ( hasFocus() ) {
            p.setBrush( Qt::NoBrush );
            p.setPen( QPen( t.focus, 1 ) );
            p.drawRoundedRect( QRectF( .5, .5, 28, 16 ), 7, 7 );
        }
    }

  private:
    unsigned channel;
    const bool *reduced;
    QVariantAnimation motion;
    qreal position = 0;
};

/// Padding inside an inspector section, matching the design's 11px gutter.
static const int SECTION_PAD = 11;


InspectorSection::InspectorSection( const QString &title, QWidget *trailing, QWidget *parent ) : QWidget( parent ) {
    setObjectName( "inspectorSection" );
    QVBoxLayout *outer = new QVBoxLayout( this );
    outer->setContentsMargins( 0, 0, 0, 0 );
    outer->setSpacing( 0 );
    auto *heading = sectionBar( title, trailing );
    heading->setObjectName( "inspectorSectionHeading" );
    auto *glyph = new QLabel();
    glyph->setFixedSize( 14, 14 );
    const QString icon = title == tr( "Vertical" )      ? "wave"
                         : title == tr( "Trigger" )     ? "trigger"
                         : title == tr( "Acquisition" ) ? "clock"
                                                        : "sliders";
    glyph->setProperty( "vectorGlyph", icon );
    glyph->setPixmap( vectorIcon( icon ).pixmap( QSize( 14, 14 ), devicePixelRatioF() ) );
    static_cast< QHBoxLayout * >( heading->layout() )->insertWidget( 0, glyph );
    outer->addWidget( heading );

    QWidget *body = new QWidget();
    bodyLayout = new QVBoxLayout( body );
    bodyLayout->setContentsMargins( SECTION_PAD, 3, SECTION_PAD, 12 );
    bodyLayout->setSpacing( 9 );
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

    liveBadge = badge( tr( "LIVE" ) );
    liveBadge->setObjectName( "liveBadge" );
    auto *heading = sectionBar( tr( "Instrument setup" ), liveBadge, true );
    heading->setObjectName( "inspectorHeading" );
    outer->addWidget( heading );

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
    card->setObjectName( isMath ? "mathCard" : "channelCard" );
    QVBoxLayout *cardLayout = new QVBoxLayout( card );
    cardLayout->setContentsMargins( 10, isMath ? 5 : 9, 10, isMath ? 5 : 9 );
    cardLayout->setSpacing( 8 );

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

    row.toggle = new ChannelSwitch( channel, &view->reducedMotion );
    row.toggle->setObjectName( "toggle" );
    row.toggle->setAccessibleName( isMath ? tr( "Math channel" ) : tr( "Channel %1 enabled" ).arg( channel + 1 ) );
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
    scaleCaption->hide();
    row.scale = new InstrumentComboBox();
    row.scale->setObjectName( "scaleSelect" );
    row.scale->setFont( monoFont( 20 ) );
    row.scale->setAccessibleName( tr( "Channel %1 scale" ).arg( channel + 1 ) );
    if ( scope->toolTipVisible )
        row.scale->setToolTip( tr( "Voltage range per vertical screen division" ) );
    scaleLayout->addWidget( row.scale, 1 );
    scaleLayout->addWidget( tinyLabel( tr( "/ div" ) ) );
    if ( !isMath )
        cardLayout->addWidget( scaleRow );

    // Probe and coupling, or the math operation.
    QWidget *secondRow = new QWidget();
    QHBoxLayout *secondLayout = new QHBoxLayout( secondRow );
    secondLayout->setContentsMargins( 0, 0, 0, 0 );
    secondLayout->setSpacing( 6 );
    QLabel *secondCaption = tinyLabel( isMath ? tr( "Operation" ) : tr( "Probe" ) );
    secondCaption->setMinimumWidth( 31 );
    secondLayout->addWidget( secondCaption );

    if ( isMath ) {
        row.misc = new InstrumentComboBox();
        row.misc->setFont( monoFont( 11 ) );
        row.misc->setAccessibleName( tr( "Math operation" ) );
        for ( auto mode : Dso::MathModeEnum )
            row.misc->addItem( Dso::mathModeString( mode ) );
        if ( scope->toolTipVisible )
            row.misc->setToolTip( tr( "Select the mathematical operation for this channel" ) );
        secondLayout->addWidget( row.misc, 1 );
    } else {
        row.probe = new InstrumentComboBox();
        row.probe->setObjectName( "miniSelect" );
        row.probe->setAccessibleName( tr( "Channel %1 probe" ).arg( channel + 1 ) );
        row.probe->setFont( monoFont( 11 ) );
        row.probe->addItem( QStringLiteral( "1×" ), 1 );
        row.probe->addItem( QStringLiteral( "10×" ), 10 );
        row.probe->addItem( QStringLiteral( "100×" ), 100 );
        if ( scope->toolTipVisible )
            row.probe->setToolTip( tr( "Probe attenuation" ) );
        secondLayout->addWidget( row.probe );

        row.misc = new InstrumentComboBox();
        row.misc->setObjectName( "miniSelect" );
        row.misc->setAccessibleName( tr( "Channel %1 coupling" ).arg( channel + 1 ) );
        row.misc->setFont( monoFont( 11 ) );
        for ( Dso::Coupling c : spec->couplings )
            if ( c == Dso::Coupling::DC || scope->hasACcoupling || scope->hasACmodification )
                row.misc->addItem( Dso::couplingString( c ) );
        if ( scope->toolTipVisible )
            row.misc->setToolTip( tr( "Select DC or AC coupling" ) );
        if ( row.misc->count() == 1 ) {
            row.misc->setProperty( "fixedChoice", true );
            row.misc->setFocusPolicy( Qt::NoFocus );
            row.misc->setToolTip( tr( "This device supports DC coupling only" ) );
        }
        secondLayout->addWidget( row.misc );

        // A compact latching button rather than a labelled checkbox: a check box
        // plus the word "Invert" does not fit beside the probe and coupling
        // selects inside a 270px panel, and the label ends up elided to "Inv".
        row.invert = new QToolButton();
        row.invert->setObjectName( "miniToggle" );
        row.invert->setText( tr( "Invert" ) );
        row.invert->setAccessibleName( tr( "Channel %1 invert" ).arg( channel + 1 ) );
        row.invert->setCheckable( true );
        if ( scope->toolTipVisible )
            row.invert->setToolTip( tr( "Mirror this channel on the time axis" ) );
        secondLayout->addWidget( row.invert );
    }
    if ( isMath ) {
        cardLayout->setSpacing( 0 );
        auto *details = new QWidget();
        auto *detailsLayout = new QVBoxLayout( details );
        detailsLayout->setContentsMargins( 0, 8, 0, 0 );
        detailsLayout->setSpacing( 8 );
        detailsLayout->addWidget( scaleRow );
        detailsLayout->addWidget( secondRow );
        row.reveal = new AnimatedReveal( details, Qt::Vertical, &view->reducedMotion );
        row.reveal->setObjectName( "mathReveal" );
        cardLayout->addWidget( row.reveal );
    } else
        cardLayout->addWidget( secondRow );

    row.scaleRow = scaleRow;
    row.secondRow = secondRow;
    channelRows.append( row );

    // ---- signals

    connect( row.toggle, &QCheckBox::toggled, this, [ this, channel ]( bool checked ) {
        scope->voltage[ channel ].used = checked;
        scope->voltage[ channel ].visible = checked;
        channelRows[ int( channel ) ].scaleRow->setEnabled( checked );
        channelRows[ int( channel ) ].secondRow->setEnabled( checked );
        if ( channel >= spec->channels ) {
            channelRows[ int( channel ) ].reveal->setExpanded( checked );
        }
        emit usedChannelChanged( channel, checked ? ( channel >= spec->channels ? 3 : 1 ) : 0 );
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
    InspectorSection *section = new InspectorSection( tr( "Vertical" ), faint( tr( "%1 channels" ).arg( spec->channels ) ) );
    for ( ChannelID channel = 0; channel < scope->voltage.size(); ++channel ) {

        section->addRow( buildChannelCard( channel ) );
    }
    return section;
}


InspectorSection *Inspector::buildTrigger() {
    InspectorSection *section = new InspectorSection( tr( "Trigger" ) );

    triggerMode = new Segmented();
    rebuildTriggerModes( spec->triggerModes.size() );
    section->addRow( triggerMode );

    triggerSource = new InstrumentComboBox();
    triggerSource->setFont( monoFont( 11 ) );
    triggerSource->setAccessibleName( tr( "Trigger source" ) );
    for ( ChannelID channel = 0; channel < spec->channels; ++channel )
        triggerSource->addItem( tr( "Channel %1" ).arg( channel + 1 ) );
    triggerSource->addItem( tr( "Math" ) );
    section->addLabelledRow( tr( "Source" ), triggerSource );

    triggerEdge = new Segmented();
    triggerEdge->addSegment( tr( "Rising" ) );
    triggerEdge->addSegment( tr( "Falling" ) );
    triggerEdge->setSegmentIcon( 0, "rise" );
    triggerEdge->setSegmentIcon( 1, "fall" );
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
    triggerLevel->setAccessibleName( tr( "Trigger level" ) );
    levelLayout->addStretch( 1 );
    triggerLevelValue = monoValue( QStringLiteral( "0.00 V" ) );
    triggerLevelValue->setFont( monoFont( 11 ) );
    triggerLevelValue->setMinimumWidth( 54 );
    triggerLevelValue->setAlignment( Qt::AlignRight | Qt::AlignVCenter );
    levelLayout->addWidget( triggerLevelValue );
    section->addRow( levelRow );
    section->addRow( triggerLevel );
    connect( triggerLevel, &QSlider::valueChanged, this, [ this ]( int value ) {
        auto ch = ChannelID( scope->trigger.source );
        scope->voltage[ ch ].trigger = value / 100.0 * scope->gain( ch ) * 4.0;
        triggerLevelValue->setText( valueToString( scope->voltage[ ch ].trigger, UNIT_VOLTS, 3 ) );
        emit triggerLevelChanged( ch, scope->voltage[ ch ].trigger );
    } );

    connect( triggerMode, &Segmented::activated, this, [ this ]( int index ) {
        scope->trigger.mode = offeredModes.value( index, Dso::TriggerMode::AUTO );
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
        updateTriggerLevel();
        emit triggerSourceChanged( index );
    } );

    return section;
}


InspectorSection *Inspector::buildAcquisition() {
    InspectorSection *section = new InspectorSection( tr( "Acquisition" ) );

    sampleRate = new InstrumentComboBox();
    sampleRate->setFont( monoFont( 11 ) );
    sampleRate->setAccessibleName( tr( "Sample rate" ) );
    section->addLabelledRow( tr( "Sample rate" ), sampleRate );

    timebase = new InstrumentComboBox();
    timebase->setFont( monoFont( 11 ) );
    timebase->setAccessibleName( tr( "Timebase" ) );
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

    if ( spec->isDemoDevice ) {
        auto *signal = new InstrumentComboBox();
        signal->setAccessibleName( tr( "Demo signal" ) );
        signal->addItems( { tr( "Sine · 1 kHz" ), tr( "Ramp + square" ), tr( "Pulse · 1 kHz" ) } );
        section->addLabelledRow( tr( "Demo signal" ), signal );
        connect( signal, &QComboBox::currentIndexChanged, this, &Inspector::demoWaveformChanged );
    }
    return section;
}


InspectorSection *Inspector::buildDisplay() {
    InspectorSection *section = new InspectorSection( tr( "Display" ) );
    interpolation = new InstrumentComboBox();
    interpolation->setAccessibleName( tr( "Trace interpolation" ) );
    interpolation->addItem( tr( "Samples" ), Dso::INTERPOLATION_OFF );
    interpolation->addItem( tr( "Linear" ), Dso::INTERPOLATION_LINEAR );
    interpolation->addItem( tr( "Sample & hold" ), Dso::INTERPOLATION_STEP );
    interpolation->addItem( tr( "Sinc · band-limited" ), Dso::INTERPOLATION_SINC );
    interpolation->setToolTip( tr( "Display interpolation only; measurements and exported sample data stay unchanged. Sinc suits "
                                   "band-limited signals and may ring near pulse edges. Zoom in to see individual sample dots." ) );
    section->addLabelledRow( tr( "Trace" ), interpolation );
    connect( interpolation, &QComboBox::currentIndexChanged, this, [ this ]( int index ) {
        view->interpolation = Dso::InterpolationMode( interpolation->itemData( index ).toInt() );
        emit interpolationChanged();
    } );
    auto *intensity = new QSlider( Qt::Horizontal );
    intensity->setAccessibleName( tr( "Trace intensity" ) );
    intensity->setRange( 10, 100 );
    intensity->setValue( 90 );
    auto sliderRow = [ & ]( const QString &title, QSlider *slider ) {
        auto *row = new QWidget();
        auto *layout = new QHBoxLayout( row );
        layout->setContentsMargins( 0, 0, 0, 0 );
        layout->setSpacing( 8 );
        layout->addWidget( slider, 1 );
        auto *reading = monoInfo( QString::number( slider->value() ) + "%" );
        reading->setFixedWidth( 31 );
        reading->setAlignment( Qt::AlignRight | Qt::AlignVCenter );
        connect( slider, &QSlider::valueChanged, reading,
                 [ reading ]( int value ) { reading->setText( QString::number( value ) + "%" ); } );
        layout->addWidget( reading );
        section->addLabelledRow( title, row );
    };
    sliderRow( tr( "Intensity" ), intensity );
    auto *grid = new QSlider( Qt::Horizontal );
    grid->setAccessibleName( tr( "Grid intensity" ) );
    grid->setRange( 0, 100 );
    grid->setValue( 35 );
    sliderRow( tr( "Grid" ), grid );
    connect( intensity, &QSlider::valueChanged, this, &Inspector::traceIntensityChanged );
    connect( grid, &QSlider::valueChanged, this, &Inspector::gridIntensityChanged );
    return section;
}


void Inspector::rebuildTriggerModes( size_t ) {
    const auto mode = scope->trigger.mode;
    offeredModes.clear();
    triggerMode->clear();
    for ( auto m : { Dso::TriggerMode::AUTO, Dso::TriggerMode::NORMAL, Dso::TriggerMode::SINGLE, Dso::TriggerMode::ROLL } ) {
        if ( std::find( spec->triggerModes.begin(), spec->triggerModes.end(), m ) == spec->triggerModes.end() )
            continue;
        if ( m == Dso::TriggerMode::ROLL && scope->horizontal.timebase <= .1 && mode != m )
            continue;
        offeredModes.append( m );
        triggerMode->addSegment( Dso::triggerModeString( m ) );
    }
    setTriggerMode( mode );
}
void Inspector::timebaseChanged( double ) { rebuildTriggerModes( 0 ); }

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
    QSignalBlocker block( interpolation );
    interpolation->setCurrentIndex( interpolation->findData( view->interpolation ) );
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
    updateTriggerLevel();
    refreshTheme();
}


void Inspector::setChannelUsed( ChannelID channel, bool used ) {
    if ( int( channel ) >= channelRows.size() )
        return;
    QSignalBlocker blocker( channelRows[ int( channel ) ].toggle );
    channelRows[ int( channel ) ].toggle->setChecked( used );
    channelRows[ int( channel ) ].scaleRow->setEnabled( used );
    channelRows[ int( channel ) ].secondRow->setEnabled( used );
    if ( channel >= spec->channels ) {
        channelRows[ int( channel ) ].reveal->setExpanded( used );
    }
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


void Inspector::setTriggerMode( Dso::TriggerMode mode ) { triggerMode->setCurrentIndex( offeredModes.indexOf( mode ) ); }

void Inspector::setTriggerSlope( Dso::Slope slope ) { triggerEdge->setCurrentIndex( int( slope ) ); }


void Inspector::setTriggerSource( int source ) {
    QSignalBlocker blocker( triggerSource );
    triggerSource->setCurrentIndex( source );
}


void Inspector::setSamplerate( double samplerate ) {
    QSignalBlocker blocker( sampleRate );
    if ( sampleRate->count() == 0 ) {
        for ( const auto &rate : spec->fixedSampleRates )
            if ( sampleRate->findData( rate.samplerate ) < 0 )
                sampleRate->addItem( valueToString( rate.samplerate, UNIT_SAMPLES, 3 ) + tr( "/s" ), rate.samplerate );
    }
    const int index = sampleRate->findData( samplerate );
    if ( index >= 0 )
        sampleRate->setCurrentIndex( index );
}


void Inspector::setTimebase( double timebaseValue ) {
    QSignalBlocker blocker( timebase );
    if ( timebase->property( "maximumTimebase" ).toDouble() != scope->horizontal.maxTimebase ) {
        timebase->clear();
        for ( double base : { 1e-6, 2e-6, 5e-6, 1e-5, 2e-5, 5e-5, 1e-4, 2e-4, 5e-4, 1e-3, 2e-3,
                              5e-3, 1e-2, 2e-2, 5e-2, .1,   .2,   .5,   1.,   2.,   5.,   10. } )
            if ( base <= scope->horizontal.maxTimebase || base == timebaseValue )
                timebase->addItem( valueToString( base, UNIT_SECONDS, 3 ) + tr( "/div" ), base );
        timebase->setProperty( "maximumTimebase", scope->horizontal.maxTimebase );
    }
    const int index = timebase->findData( timebaseValue );
    if ( index >= 0 )
        timebase->setCurrentIndex( index );
}

void Inspector::updateTriggerLevel() {
    auto ch = ChannelID( scope->trigger.source );
    if ( ch >= scope->voltage.size() )
        return;
    QSignalBlocker blocker( triggerLevel );
    triggerLevel->setValue( qRound( scope->voltage[ ch ].trigger / scope->gain( ch ) / 4 * 100 ) );
    triggerLevelValue->setText( valueToString( scope->voltage[ ch ].trigger, UNIT_VOLTS, 3 ) );
}
void Inspector::setSampling( bool running ) { liveBadge->setText( running ? tr( "LIVE" ) : tr( "HOLD" ) ); }
void Inspector::refreshTheme() {
    for ( int i = 0; i < channelRows.size(); ++i ) {
        QString color = instrumentTheme().channel( i ).name();
        QColor tint = instrumentTheme().channel( i );
        tint.setAlpha( 25 );
        channelRows[ i ].tag->setStyleSheet( QString( "color:%1;background:rgba(%2,%3,%4,24);border:none;border-radius:3px;min-"
                                                      "width:19px;max-width:19px;min-height:19px;max-height:19px;" )
                                                 .arg( color )
                                                 .arg( tint.red() )
                                                 .arg( tint.green() )
                                                 .arg( tint.blue() ) );
        channelRows[ i ].scale->setStyleSheet( QString( "color:%1;" ).arg( color ) );
    }
    refreshVectorIcons( this );
    for ( auto *label : findChildren< QLabel * >() ) {
        const auto icon = label->property( "vectorGlyph" ).toString();
        if ( !icon.isEmpty() )
            label->setPixmap( vectorIcon( icon ).pixmap( QSize( 14, 14 ), devicePixelRatioF() ) );
    }
}
