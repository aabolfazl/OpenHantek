// SPDX-License-Identifier: GPL-2.0-or-later

#include <QGridLayout>
#include <QSignalBlocker>

#include "scopecanvas.h"

#include "glscope.h"
#include "instrumenttheme.h"
#include "scopesettings.h"
#include "viewconstants.h"
#include "viewsettings.h"
#include "widgets/levelslider.h"


ScopeCanvas::ScopeCanvas( DsoSettingsScope *scope, DsoSettingsView *view, QWidget *parent )
    : QWidget( parent ), scope( scope ), view( view ) {
    setObjectName( "plotShell" );

    glScope = GlScope::createNormal( scope, view, this );

    // Offsets: one handle per voltage channel, then one per spectrum channel.
    offsetSlider = new LevelSlider( Qt::RightArrow );
    if ( scope->toolTipVisible )
        offsetSlider->setToolTip( tr( "Trace position, drag the channel name up or down" ) );
    const int channelCount = int( scope->voltage.size() );
    for ( ChannelID channel = 0; channel < scope->voltage.size(); ++channel ) {
        offsetSlider->addSlider( scope->voltage[ channel ].name, int( channel ) );
        offsetSlider->setColor( channel, view->colors->voltage[ channel ] );
        offsetSlider->setLimits( int( channel ), -DIVS_VOLTAGE / 2, DIVS_VOLTAGE / 2 );
        offsetSlider->setStep( int( channel ), 0.2 );
        offsetSlider->setValue( int( channel ), scope->voltage[ channel ].offset );
        offsetSlider->setIndexVisible( channel, scope->voltage[ channel ].used );
    }
    for ( ChannelID channel = 0; channel < scope->spectrum.size(); ++channel ) {
        const int index = channelCount + int( channel );
        offsetSlider->addSlider( scope->spectrum[ channel ].name, index );
        offsetSlider->setColor( unsigned( index ), view->colors->spectrum[ channel ] );
        offsetSlider->setLimits( index, -DIVS_VOLTAGE / 2, DIVS_VOLTAGE / 2 );
        offsetSlider->setStep( index, 0.2 );
        offsetSlider->setValue( index, scope->spectrum[ channel ].offset );
        offsetSlider->setIndexVisible( unsigned( index ), scope->spectrum[ channel ].used );
    }

    triggerPositionSlider = new LevelSlider( Qt::DownArrow );
    if ( scope->toolTipVisible )
        triggerPositionSlider->setToolTip( tr( "Trigger position, drag the arrow left or right" ) );
    triggerPositionSlider->addSlider();
    triggerPositionSlider->setLimits( 0, 0.0, 1.0 );
    triggerPositionSlider->setStep( 0, 0.2 / double( DIVS_TIME ) );
    triggerPositionSlider->setValue( 0, scope->trigger.position );
    triggerPositionSlider->setIndexVisible( 0, true );

    triggerLevelSlider = new LevelSlider( Qt::LeftArrow );
    if ( scope->toolTipVisible )
        triggerLevelSlider->setToolTip( tr( "Trigger level, drag the arrow up or down" ) );
    for ( ChannelID channel = 0; channel < scope->voltage.size(); ++channel ) {
        triggerLevelSlider->addSlider( int( channel ) );
        triggerLevelSlider->setColor( channel, channel == ChannelID( scope->trigger.source )
                                                   ? view->colors->voltage[ channel ]
                                                   : view->colors->voltage[ channel ].darker() );
        adaptTriggerLevelRange( channel );
        triggerLevelSlider->setValue( int( channel ), scope->voltage[ channel ].trigger );
        triggerLevelSlider->setIndexVisible( channel, scope->voltage[ channel ].used );
    }

    markerSlider = new LevelSlider( Qt::UpArrow );
    if ( scope->toolTipVisible )
        markerSlider->setToolTip( tr( "Measure or zoom marker '1' and '2', drag left or right" ) );
    for ( int marker = 0; marker < 2; ++marker ) {
        markerSlider->addSlider( QString::number( marker + 1 ), marker );
        markerSlider->setLimits( marker, MARGIN_LEFT, MARGIN_RIGHT );
        markerSlider->setStep( marker, MARKER_STEP );
        markerSlider->setValue( marker, scope->horizontal.cursor.pos[ marker ].x() );
        markerSlider->setIndexVisible( unsigned( marker ), true );
    }

    // The handles live outside the canvas, so the grid keeps a gutter on each
    // side sized by the slider itself rather than by a guessed constant.
    QGridLayout *layout = new QGridLayout( this );
    layout->setContentsMargins( 0, 0, 0, 0 );
    layout->setSpacing( 0 );
    layout->setColumnMinimumWidth( 0, triggerPositionSlider->preMargin() );
    layout->setColumnMinimumWidth( 2, triggerPositionSlider->postMargin() );
    layout->setRowMinimumHeight( 0, offsetSlider->preMargin() );
    layout->setRowMinimumHeight( 2, offsetSlider->postMargin() );
    layout->setColumnStretch( 1, 1 );
    layout->setRowStretch( 1, 1 );
    layout->addWidget( triggerPositionSlider, 0, 1, Qt::AlignBottom );
    layout->addWidget( offsetSlider, 1, 0, Qt::AlignRight );
    layout->addWidget( glScope, 1, 1 );
    layout->addWidget( triggerLevelSlider, 1, 2, Qt::AlignLeft );
    layout->addWidget( markerSlider, 2, 1, Qt::AlignTop );

    // ---- handles

    connect( offsetSlider, &LevelSlider::valueChanged, this,
             [ this, channelCount ]( int index, double value, bool pressed, QPoint globalPos ) {
                 Q_UNUSED( pressed )
                 Q_UNUSED( globalPos )
                 if ( index < channelCount ) {
                     this->scope->voltage[ ChannelID( index ) ].offset = value;
                     adaptTriggerLevelRange( ChannelID( index ) );
                     emit voltageOffsetChanged( ChannelID( index ), value );
                 } else {
                     this->scope->spectrum[ ChannelID( index - channelCount ) ].offset = value;
                 }
                 glScope->generateGrid();
             } );

    connect( triggerPositionSlider, &LevelSlider::valueChanged, this,
             [ this ]( int index, double value, bool pressed, QPoint globalPos ) {
                 Q_UNUSED( pressed )
                 Q_UNUSED( globalPos )
                 if ( index != 0 )
                     return;
                 this->scope->trigger.position = value;
                 emit triggerPositionChanged( value );
             } );

    connect( triggerLevelSlider, &LevelSlider::valueChanged, this,
             [ this ]( int index, double value, bool pressed, QPoint globalPos ) {
                 Q_UNUSED( pressed )
                 Q_UNUSED( globalPos )
                 this->scope->voltage[ ChannelID( index ) ].trigger = value;
                 emit triggerLevelChanged( ChannelID( index ), value );
             } );

    connect( markerSlider, &LevelSlider::valueChanged, this, [ this ]( int index, double value ) {
        this->scope->setMarker( unsigned( index ), value );
        glScope->updateCursor();
        emit markersChanged();
    } );
}


void ScopeCanvas::adaptTriggerLevelRange( ChannelID channel ) {
    const double gain = scope->gain( channel );
    const double offset = scope->voltage[ channel ].offset;
    triggerLevelSlider->setLimits( int( channel ), ( -DIVS_VOLTAGE / 2 - offset ) * gain,
                                   ( DIVS_VOLTAGE / 2 - offset ) * gain );
    triggerLevelSlider->setStep( int( channel ), gain * 0.05 );
}


void ScopeCanvas::refreshHandles() {
    for ( ChannelID channel = 0; channel < scope->voltage.size(); ++channel ) {
        adaptTriggerLevelRange( channel );
        triggerLevelSlider->setColor( channel, channel == ChannelID( scope->trigger.source )
                                                   ? view->colors->voltage[ channel ]
                                                   : view->colors->voltage[ channel ].darker() );
    }
}


void ScopeCanvas::setChannelVisible( ChannelID channel, bool visible ) {
    offsetSlider->setIndexVisible( channel, visible );
    triggerLevelSlider->setIndexVisible( channel, visible );
}


void ScopeCanvas::showNew( std::shared_ptr< PPresult > analysedData ) { glScope->showData( analysedData ); }
