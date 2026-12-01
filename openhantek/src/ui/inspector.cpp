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
#include <cmath>

#include "animatedreveal.h"
#include "inspector.h"

#include "hantekdso/controlspecification.h"
#include "instrumenttheme.h"
#include "instrumentwidgets.h"
#include "post/analysissettings.h"
#include "scopesettings.h"
#include "utils/printutils.h"
#include "viewsettings.h"

using namespace InstrumentUi;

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

static const int SECTION_PAD = 11;


InspectorSection::InspectorSection( const QString &title, QWidget *trailing, QWidget *parent ) : QWidget( parent ) {
    setObjectName( "inspectorSection" );
    QVBoxLayout *outer = new QVBoxLayout( this );
    outer->setContentsMargins( 0, 0, 0, 0 );
    outer->setSpacing( 0 );
    auto *heading = sectionBar( title, trailing );
    heading->setObjectName( "inspectorSectionHeading" );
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


Inspector::Inspector( DsoSettingsScope *scope, const Dso::ControlSpecification *spec, DsoSettingsView *view, QWidget *parent )
    : QWidget( parent ), scope( scope ), spec( spec ), view( view ) {
    setObjectName( "inspector" );

    QVBoxLayout *outer = new QVBoxLayout( this );
    outer->setContentsMargins( 0, 0, 0, 0 );
    outer->setSpacing( 0 );

    auto *close = iconButton( "close", tr( "Hide the setup panel · I" ) );
    connect( close, &QToolButton::clicked, this, &Inspector::closeRequested );
    auto *heading = sectionBar( tr( "Setup" ), close, true );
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
    columnLayout->addWidget( triggerSection = buildTrigger() );
    columnLayout->addWidget( buildAcquisition() );
    columnLayout->addWidget( spectrumSection = buildSpectrum() );
    spectrumSection->setVisible( view->viewMode == 1 );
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

    QWidget *header = new QWidget();
    QHBoxLayout *headerLayout = new QHBoxLayout( header );
    headerLayout->setContentsMargins( 0, 0, 0, 0 );
    headerLayout->setSpacing( 7 );

    const QColor accent = instrumentTheme().channel( channel );
    row.tag = new QLabel( isMath ? QStringLiteral( "ƒ" ) : QString::number( channel + 1 ) );
    row.tag->setObjectName( "channelTag" );
    row.tag->setAlignment( Qt::AlignCenter );
    row.tag->setFont( monoFont( 10 ) );
    row.tag->setStyleSheet( QString( "color:%1; border:1px solid %1; border-radius:1px;"
                                     "min-width:15px; max-width:15px; min-height:15px; max-height:15px;" )
                                .arg( accent.name() ) );
    headerLayout->addWidget( row.tag );

    QLabel *name = new QLabel( isMath ? tr( "Math" ) : tr( "Channel %1" ).arg( channel + 1 ) );
    name->setObjectName( "eyebrow" );
    headerLayout->addWidget( name );
    if ( isMath )
        headerLayout->addWidget( faint( tr( "derived" ) ) );
    headerLayout->addStretch( 1 );

    row.toggle = new ChannelSwitch( channel, &view->reducedMotion );
    row.toggle->setObjectName( "toggle" );
    row.toggle->setAccessibleName( isMath ? tr( "Math channel" ) : tr( "Channel %1 enabled" ).arg( channel + 1 ) );
    if ( scope->toolTipVisible )
        row.toggle->setToolTip( tr( "Show this channel" ) );
    headerLayout->addWidget( row.toggle );
    cardLayout->addWidget( header );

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
        details->setObjectName( "mathDetails" );
        auto *detailsLayout = new QVBoxLayout( details );
        detailsLayout->setContentsMargins( 0, 8, 0, 0 );
        detailsLayout->setSpacing( 8 );
        detailsLayout->addWidget( scaleRow );
        detailsLayout->addWidget( secondRow );
        cardLayout->addWidget( details );
    } else
        cardLayout->addWidget( secondRow );

    row.scaleRow = scaleRow;
    row.secondRow = secondRow;
    channelRows.append( row );


    connect( row.toggle, &QCheckBox::toggled, this, [ this, channel ]( bool checked ) {
        scope->voltage[ channel ].used = checked;
        scope->voltage[ channel ].visible = checked;
        channelRows[ int( channel ) ].scaleRow->setEnabled( checked );
        channelRows[ int( channel ) ].secondRow->setEnabled( checked );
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
    InspectorSection *section = new InspectorSection( tr( "Channels" ), faint( tr( "%1 + math" ).arg( spec->channels ) ) );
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

    triggerFilter = new Segmented();
    triggerFilter->addSegment( tr( "Off" ), tr( "Trigger on every edge, including fast ones" ) );
    triggerFilter->addSegment( tr( "Low" ), tr( "Average 20 samples before detecting the edge" ) );
    triggerFilter->addSegment( tr( "High" ), tr( "Average 400 samples: for slow or noisy signals" ) );
    triggerFilter->setAccessibleName( tr( "Trigger noise filter" ) );
    section->addLabelledRow( tr( "Filter" ), triggerFilter );
    connect( triggerFilter, &Segmented::activated, this, [ this ]( int index ) {
        scope->trigger.smooth = index;
        emit triggerSmoothChanged( index );
    } );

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

    if ( !spec->calfreqSteps.isEmpty() && !spec->isDemoDevice ) {
        calibrationOutput = new InstrumentComboBox();
        calibrationOutput->setFont( monoFont( 11 ) );
        calibrationOutput->setAccessibleName( tr( "Calibration output frequency" ) );
        calibrationOutput->setToolTip( tr( "Frequency of the square wave on the probe compensation terminal" ) );
        for ( double frequency : spec->calfreqSteps )
            calibrationOutput->addItem( valueToString( frequency, UNIT_HERTZ, frequency < 10e3 ? 3 : 0 ), frequency );
        section->addLabelledRow( tr( "Cal. output" ), calibrationOutput );
        connect( calibrationOutput, &QComboBox::currentIndexChanged, this, [ this ]( int index ) {
            if ( index < 0 )
                return;
            scope->horizontal.calfreq = calibrationOutput->itemData( index ).toDouble();
            emit calfreqChanged( scope->horizontal.calfreq );
        } );
    }

    if ( spec->isDemoDevice ) {
        auto *signal = new InstrumentComboBox();
        signal->setAccessibleName( tr( "Demo signal" ) );
        signal->addItems( { tr( "Sine · 1 kHz" ), tr( "Ramp + square" ), tr( "Pulse · 1 kHz" ) } );
        section->addLabelledRow( tr( "Demo signal" ), signal );
        connect( signal, &QComboBox::currentIndexChanged, this, &Inspector::demoWaveformChanged );
    }
    return section;
}


InspectorSection *Inspector::buildSpectrum() {
    InspectorSection *section = new InspectorSection( tr( "Spectrum" ) );

    spectrumSpan = new InstrumentComboBox();
    spectrumSpan->setFont( monoFont( 11 ) );
    spectrumSpan->setAccessibleName( tr( "Spectrum span" ) );
    spectrumSpan->setToolTip( tr( "Frequency range shown, from 0 Hz; at most half the sample rate" ) );
    section->addLabelledRow( tr( "Span" ), spectrumSpan );
    connect( spectrumSpan, &QComboBox::currentIndexChanged, this, [ this ]( int index ) {
        if ( index < 0 )
            return;
        scope->horizontal.frequencybase = spectrumSpan->itemData( index ).toDouble() / DIVS_TIME;
        emit spectrumDisplayChanged();
    } );

    spectrumScale = new InstrumentComboBox();
    spectrumScale->setFont( monoFont( 11 ) );
    spectrumScale->setAccessibleName( tr( "Spectrum scale" ) );
    for ( double step : { 1., 2., 5., 10., 20. } )
        spectrumScale->addItem( tr( "%1 dB/div" ).arg( step ), step );
    section->addLabelledRow( tr( "Scale" ), spectrumScale );
    connect( spectrumScale, &QComboBox::currentIndexChanged, this, [ this ]( int index ) {
        if ( index < 0 )
            return;
        view->spectrumScale = spectrumScale->itemData( index ).toDouble();
        emit spectrumDisplayChanged();
    } );

    spectrumTop = new InstrumentComboBox();
    spectrumTop->setFont( monoFont( 11 ) );
    spectrumTop->setAccessibleName( tr( "Spectrum reference level" ) );
    spectrumTop->setToolTip( tr( "Level of the top graticule line" ) );
    section->addLabelledRow( tr( "Top" ), spectrumTop );
    connect( spectrumTop, &QComboBox::currentIndexChanged, this, [ this ]( int index ) {
        if ( index < 0 )
            return;
        view->spectrumTop = spectrumTop->itemData( index ).toDouble();
        emit spectrumDisplayChanged();
    } );

    windowFunction = new InstrumentComboBox();
    windowFunction->setFont( monoFont( 11 ) );
    windowFunction->setAccessibleName( tr( "FFT window" ) );
    windowFunction->setToolTip( tr( "Hann or Hamming for general use, flat top for accurate amplitudes, rectangular for "
                                    "transients that fit the record" ) );
    for ( auto window : Dso::WindowFunctionEnum )
        windowFunction->addItem( Dso::windowFunctionString( window ), int( window ) );
    section->addLabelledRow( tr( "Window" ), windowFunction );
    connect( windowFunction, &QComboBox::currentIndexChanged, this, [ this ]( int index ) {
        if ( index >= 0 )
            emit windowFunctionChanged( Dso::WindowFunction( windowFunction->itemData( index ).toInt() ) );
    } );

    spectrumPeaks = new QToolButton();
    spectrumPeaks->setObjectName( "miniToggle" );
    spectrumPeaks->setText( tr( "Peak per channel" ) );
    spectrumPeaks->setAccessibleName( tr( "Spectrum peak markers" ) );
    spectrumPeaks->setCheckable( true );
    section->addLabelledRow( tr( "Markers" ), spectrumPeaks );
    connect( spectrumPeaks, &QToolButton::toggled, this, [ this ]( bool on ) {
        view->spectrumPeaks = on;
        emit spectrumDisplayChanged();
    } );

    refreshSpectrumControls();
    return section;
}


void Inspector::refreshSpectrumControls( double samplerate ) {
    QSignalBlocker blockSpan( spectrumSpan ), blockScale( spectrumScale ), blockTop( spectrumTop ), blockPeaks( spectrumPeaks );
    const double nyquist = ( samplerate > 0 ? samplerate : scope->horizontal.samplerate ) / 2;
    spectrumSpan->clear();
    for ( double decade = 1; decade <= nyquist; decade *= 10 )
        for ( double mantissa : { 1., 2., 5. } )
            if ( decade * mantissa >= 10 && decade * mantissa <= nyquist )
                spectrumSpan->addItem( valueToString( decade * mantissa, UNIT_HERTZ, 3 ), decade * mantissa );
    if ( spectrumSpan->count() == 0 )
        spectrumSpan->addItem( valueToString( nyquist, UNIT_HERTZ, 3 ), nyquist );
    const double wanted = scope->horizontal.frequencybase * DIVS_TIME;
    int chosen = 0;
    for ( int i = 0; i < spectrumSpan->count(); ++i )
        if ( spectrumSpan->itemData( i ).toDouble() <= wanted * 1.0001 )
            chosen = i;
    spectrumSpan->setCurrentIndex( chosen );
    const double span = spectrumSpan->itemData( chosen ).toDouble();
    if ( std::abs( span - wanted ) > 1e-9 * span ) {
        scope->horizontal.frequencybase = span / DIVS_TIME;
        emit spectrumDisplayChanged();
    }

    const int scaleIndex = spectrumScale->findData( view->spectrumScale );
    spectrumScale->setCurrentIndex( scaleIndex >= 0 ? scaleIndex : spectrumScale->findData( 10. ) );
    view->spectrumScale = spectrumScale->currentData().toDouble();

    const QString unit = QStringLiteral( "dB" ) + scope->analysis.dBsuffix();
    spectrumTop->clear();
    for ( int level = 60; level >= -120; level -= 10 )
        spectrumTop->addItem( QStringLiteral( "%1%2 %3" ).arg( level > 0 ? "+" : "" ).arg( level ).arg( unit ), double( level ) );
    const int topIndex = spectrumTop->findData( std::round( view->spectrumTop / 10 ) * 10 );
    spectrumTop->setCurrentIndex( topIndex >= 0 ? topIndex : spectrumTop->findData( 20. ) );
    view->spectrumTop = spectrumTop->currentData().toDouble();

    spectrumPeaks->setChecked( view->spectrumPeaks );
}


void Inspector::setWindowFunction( Dso::WindowFunction window ) {
    QSignalBlocker blocker( windowFunction );
    windowFunction->setCurrentIndex( windowFunction->findData( int( window ) ) );
}


void Inspector::setViewMode( int mode ) {
    spectrumSection->setVisible( mode == 1 );
}


void Inspector::setSamplerateSteps( const QList< double > &steps ) {
    if ( steps.isEmpty() )
        return;
    QSignalBlocker blocker( sampleRate );
    sampleRate->clear();
    for ( double rate : steps )
        if ( sampleRate->findData( rate ) < 0 )
            sampleRate->addItem( valueToString( rate, UNIT_SAMPLES, 3 ) + tr( "/s" ), rate );
    const int index = sampleRate->findData( scope->horizontal.samplerate );
    if ( index >= 0 )
        sampleRate->setCurrentIndex( index );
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
    auto *intensity = traceIntensity = new QSlider( Qt::Horizontal );
    intensity->setAccessibleName( tr( "Trace intensity" ) );
    intensity->setRange( 10, 100 );
    intensity->setValue( view->traceIntensity );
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
    auto *grid = gridIntensity = new QSlider( Qt::Horizontal );
    grid->setAccessibleName( tr( "Grid intensity" ) );
    grid->setRange( 0, 100 );
    grid->setValue( view->gridIntensity );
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
    timebaseChanged( scope->horizontal.timebase );
    setTriggerMode( scope->trigger.mode );
    updateTriggerLevel();
    triggerFilter->setCurrentIndex( std::clamp( scope->trigger.smooth, 0, triggerFilter->count() - 1 ) );
    if ( calibrationOutput ) {
        QSignalBlocker blocker( calibrationOutput );
        const int index = calibrationOutput->findData( scope->horizontal.calfreq );
        if ( index >= 0 )
            calibrationOutput->setCurrentIndex( index );
    }
    {
        QSignalBlocker trace( traceIntensity ), grid( gridIntensity );
        traceIntensity->setValue( view->traceIntensity );
        gridIntensity->setValue( view->gridIntensity );
    }
    for ( auto &channel : scope->voltage )
        channel.visible = channel.used;
    refreshSpectrumControls();
    refreshTheme();
}


void Inspector::stepGain( ChannelID channel, int direction ) {
    if ( int( channel ) >= channelRows.size() || !scope->voltage[ channel ].used )
        return;
    QComboBox *scale = channelRows[ int( channel ) ].scale;
    const int next = std::clamp( scale->currentIndex() + ( direction > 0 ? 1 : -1 ), 0, scale->count() - 1 );
    if ( next != scale->currentIndex() )
        scale->setCurrentIndex( next );
}


static int nearestLogIndex( const std::vector< double > &values, double wanted ) {
    int best = -1;
    double bestDistance = 0;
    for ( size_t i = 0; i < values.size(); ++i ) {
        if ( !( values[ i ] > 0 ) )
            continue;
        const double distance = std::abs( std::log( values[ i ] / wanted ) );
        if ( best < 0 || distance < bestDistance - 1e-12 ) {
            best = int( i );
            bestDistance = distance;
        }
    }
    return best;
}


bool Inspector::applyChannelEnabled( ChannelID channel, bool enabled ) {
    if ( int( channel ) >= channelRows.size() )
        return false;
    channelRows[ int( channel ) ].toggle->setChecked( enabled );
    return true;
}


double Inspector::applyGain( ChannelID channel, double voltsPerDiv ) {
    if ( int( channel ) >= channelRows.size() || !( voltsPerDiv > 0 ) )
        return 0;
    const bool isMath = channel >= spec->channels;
    std::vector< double > values = isMath ? scope->mathGainSteps : scope->gainSteps;
    for ( double &value : values )
        value *= scope->voltage[ channel ].probeAttn;
    const int index = nearestLogIndex( values, voltsPerDiv );
    if ( index < 0 )
        return 0;
    channelRows[ int( channel ) ].scale->setCurrentIndex( index );
    return scope->gain( channel );
}


bool Inspector::applyProbe( ChannelID channel, double attenuation ) {
    if ( int( channel ) >= channelRows.size() || !channelRows[ int( channel ) ].probe || !( attenuation > 0 ) )
        return false;
    QComboBox *probe = channelRows[ int( channel ) ].probe;
    int index = probe->findData( attenuation );
    if ( index < 0 ) {
        QSignalBlocker blocker( probe );
        probe->addItem( QString::number( attenuation, 'g', 12 ) + QStringLiteral( "×" ), attenuation );
        index = probe->count() - 1;
    }
    probe->setCurrentIndex( index );
    return true;
}


bool Inspector::applyCoupling( ChannelID channel, Dso::Coupling coupling ) {
    if ( int( channel ) >= channelRows.size() || channel >= spec->channels )
        return false;
    QComboBox *misc = channelRows[ int( channel ) ].misc;
    const int index = misc->findText( Dso::couplingString( coupling ) );
    if ( index < 0 )
        return false;
    misc->setCurrentIndex( index );
    return true;
}


bool Inspector::applyInverted( ChannelID channel, bool inverted ) {
    if ( int( channel ) >= channelRows.size() || !channelRows[ int( channel ) ].invert )
        return false;
    channelRows[ int( channel ) ].invert->setChecked( inverted );
    return true;
}


bool Inspector::applyMathMode( const QString &operation ) {
    if ( channelRows.isEmpty() )
        return false;
    QComboBox *misc = channelRows.last().misc;
    for ( int i = 0; i < misc->count(); ++i )
        if ( misc->itemText( i ).compare( operation.trimmed(), Qt::CaseInsensitive ) == 0 ) {
            misc->setCurrentIndex( i );
            return true;
        }
    return false;
}


double Inspector::applyTimebase( double secondsPerDiv ) {
    if ( !( secondsPerDiv > 0 ) )
        return 0;
    std::vector< double > offered;
    for ( int i = 0; i < timebase->count(); ++i )
        offered.push_back( timebase->itemData( i ).toDouble() );
    const int index = nearestLogIndex( offered, secondsPerDiv );
    if ( index < 0 )
        return 0;
    timebase->setCurrentIndex( index );
    return offered[ size_t( index ) ];
}


bool Inspector::applyTriggerMode( Dso::TriggerMode mode ) {
    const int index = offeredModes.indexOf( mode );
    if ( index < 0 )
        return false;
    scope->trigger.mode = mode;
    triggerMode->setCurrentIndex( index );
    emit triggerModeChanged( mode );
    return true;
}


void Inspector::applyTriggerSlope( Dso::Slope slope ) {
    scope->trigger.slope = slope;
    triggerEdge->setCurrentIndex( int( slope ) );
    emit triggerSlopeChanged( slope );
}


bool Inspector::applyTriggerSource( int source ) {
    if ( source < 0 || source >= triggerSource->count() )
        return false;
    triggerSource->setCurrentIndex( source );
    return true;
}


void Inspector::applyTriggerLevel( double volts ) {
    const auto ch = ChannelID( std::clamp( scope->trigger.source, 0, int( scope->voltage.size() ) - 1 ) );
    scope->voltage[ ch ].trigger = volts;
    updateTriggerLevel();
    emit triggerLevelChanged( ch, volts );
}


void Inspector::applyTriggerFilter( int smooth ) {
    smooth = std::clamp( smooth, 0, triggerFilter->count() - 1 );
    scope->trigger.smooth = smooth;
    triggerFilter->setCurrentIndex( smooth );
    emit triggerSmoothChanged( smooth );
}


QStringList Inspector::couplingNames( ChannelID channel ) const {
    QStringList names;
    if ( int( channel ) < channelRows.size() && channel < spec->channels )
        for ( int i = 0; i < channelRows[ int( channel ) ].misc->count(); ++i )
            names << channelRows[ int( channel ) ].misc->itemText( i );
    return names;
}


QStringList Inspector::mathOperationNames() const {
    QStringList names;
    if ( !channelRows.isEmpty() )
        for ( int i = 0; i < channelRows.last().misc->count(); ++i )
            names << channelRows.last().misc->itemText( i );
    return names;
}


void Inspector::setChannelUsed( ChannelID channel, bool used ) {
    if ( int( channel ) >= channelRows.size() )
        return;
    QSignalBlocker blocker( channelRows[ int( channel ) ].toggle );
    channelRows[ int( channel ) ].toggle->setChecked( used );
    channelRows[ int( channel ) ].scaleRow->setEnabled( used );
    channelRows[ int( channel ) ].secondRow->setEnabled( used );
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
    int index = probe->findData( attenuation );
    if ( index < 0 ) {
        probe->addItem( QString::number( attenuation, 'g', 12 ) + QStringLiteral( "×" ), attenuation );
        index = probe->count() - 1;
    }
    probe->setCurrentIndex( index );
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
    if ( spectrumSpan )
        refreshSpectrumControls( samplerate );
}


void Inspector::setTimebase( double timebaseValue ) {
    QSignalBlocker blocker( timebase );
    if ( timebase->property( "maximumTimebase" ).toDouble() != scope->horizontal.maxTimebase ) {
        timebase->clear();
        for ( double base : timebaseSteps() )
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
void Inspector::setSampling( bool running ) { Q_UNUSED( running ) }
QWidget *Inspector::takeTriggerSection() {
    columnLayout->removeWidget( triggerSection );
    return triggerSection;
}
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
