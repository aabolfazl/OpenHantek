// SPDX-License-Identifier: GPL-2.0-or-later

#include <QPainter>
#include <QPaintEvent>

#include <algorithm>
#include <limits>

#include "overviewstrip.h"

#include "instrumenttheme.h"
#include "instrumentwidgets.h"
#include "post/ppresult.h"
#include "scopesettings.h"
#include "viewconstants.h"
#include "viewsettings.h"

/// Strip height from the design.
static const int STRIP_HEIGHT = 33;


OverviewStrip::OverviewStrip( DsoSettingsScope *scope, DsoSettingsView *view, QWidget *parent )
    : QWidget( parent ), scope( scope ), view( view ) {
    setObjectName( "overviewStrip" );
    setFixedHeight( STRIP_HEIGHT );
    setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Fixed );
}


void OverviewStrip::showNew( std::shared_ptr< PPresult > analysedData ) {
    lastData = analysedData;
    update();
}


void OverviewStrip::markersChanged() { update(); }


void OverviewStrip::paintEvent( QPaintEvent *event ) {
    Q_UNUSED( event )
    const InstrumentTheme &theme = instrumentTheme();
    QPainter painter( this );
    painter.setRenderHint( QPainter::Antialiasing, view->antialiasing );

    painter.fillRect( rect(), theme.plotbar );

    // QRectF first: QRect::adjusted() takes ints, so a half pixel inset for
    // crisp single pixel strokes would silently truncate to no inset at all.
    const QRectF plot = QRectF( rect() ).adjusted( 0.5, 0.5, -0.5, -0.5 );

    if ( lastData ) {
        const double xSpan = MARGIN_RIGHT - MARGIN_LEFT;
        const double ySpan = MARGIN_TOP - MARGIN_BOTTOM;
        const int columns = std::max( 1, int( plot.width() ) );

        for ( ChannelID channel = 0; channel < lastData->channelCount(); ++channel ) {
            if ( channel >= scope->voltage.size() || !scope->voltage[ channel ].used )
                continue;
            if ( channel >= lastData->vaChannelVoltage.size() )
                continue;
            const ChannelGraph &graph = lastData->vaChannelVoltage[ channel ];
            if ( graph.empty() )
                continue;

            std::vector< float > columnMin( size_t( columns ), std::numeric_limits< float >::max() );
            std::vector< float > columnMax( size_t( columns ), -std::numeric_limits< float >::max() );
            for ( const QVector3D &vertex : graph ) {
                const double xNorm = ( double( vertex.x() ) - MARGIN_LEFT ) / xSpan;
                if ( xNorm < 0.0 || xNorm > 1.0 )
                    continue;
                const size_t column = size_t( std::min( columns - 1, int( xNorm * columns ) ) );
                columnMin[ column ] = std::min( columnMin[ column ], vertex.y() );
                columnMax[ column ] = std::max( columnMax[ column ], vertex.y() );
            }

            painter.setPen( QPen( theme.channel( channel ), 1 ) );
            for ( int column = 0; column < columns; ++column ) {
                const size_t index = size_t( column );
                if ( columnMin[ index ] > columnMax[ index ] )
                    continue; // no sample landed in this column
                const double x = plot.left() + column;
                const double yTop = plot.bottom() - ( double( columnMax[ index ] ) - MARGIN_BOTTOM ) / ySpan * plot.height();
                const double yBottom = plot.bottom() - ( double( columnMin[ index ] ) - MARGIN_BOTTOM ) / ySpan * plot.height();
                painter.drawLine( QPointF( x, yTop ), QPointF( x, yBottom ) );
            }
        }
    }

    // The marker span: what the zoomed scope shows.
    const double marker0 = scope->getMarker( 0 );
    const double marker1 = scope->getMarker( 1 );
    const double span = MARGIN_RIGHT - MARGIN_LEFT;
    const double left = plot.left() + ( std::min( marker0, marker1 ) - MARGIN_LEFT ) / span * plot.width();
    const double right = plot.left() + ( std::max( marker0, marker1 ) - MARGIN_LEFT ) / span * plot.width();
    const QRectF window( left, plot.top() + 2.5, std::max( 3.0, right - left ), plot.height() - 5.0 );

    painter.setPen( QPen( theme.muted, 1 ) );
    painter.setBrush( Qt::NoBrush );
    painter.drawRect( window );
    // The two grip marks the design puts inside the window's edges.
    painter.setPen( Qt::NoPen );
    painter.setBrush( theme.muted );
    painter.drawRect( QRectF( window.left() + 2, window.top() + 4, 2, 9 ) );
    painter.drawRect( QRectF( window.right() - 4, window.top() + 4, 2, 9 ) );

    // Label, drawn over the trace with the strip's own background behind it.
    const QString caption = tr( "ACQUISITION OVERVIEW" );
    QFont captionFont = InstrumentUi::monoFont( 9 );
    painter.setFont( captionFont );
    const QFontMetricsF metrics( captionFont );
    const QRectF captionRect( 10, 6, metrics.horizontalAdvance( caption ) + 7, metrics.height() );
    painter.fillRect( captionRect, theme.plotbar );
    painter.setPen( theme.muted );
    painter.drawText( captionRect, Qt::AlignLeft | Qt::AlignVCenter, caption );

    painter.setPen( QPen( theme.line, 1 ) );
    painter.setBrush( Qt::NoBrush );
    painter.drawLine( QPointF( 0, height() - 0.5 ), QPointF( width(), height() - 0.5 ) );
}
