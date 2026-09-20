// SPDX-License-Identifier: GPL-2.0-or-later

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>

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
    setMouseTracking( true );
    setFocusPolicy( Qt::StrongFocus );
    setAccessibleName( tr( "Acquisition zoom navigator" ) );
    setToolTip( tr( "Drag the window to pan; drag either edge to resize. Click to center. Double-click or Escape for full capture. "
                    "Arrow keys pan." ) );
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
    const double marker0 = view->zoomStart;
    const double marker1 = view->zoomEnd;
    const double span = MARGIN_RIGHT - MARGIN_LEFT;
    const double left = plot.left() + ( std::min( marker0, marker1 ) - MARGIN_LEFT ) / span * plot.width();
    const double right = plot.left() + ( std::max( marker0, marker1 ) - MARGIN_LEFT ) / span * plot.width();
    const QRectF window( left, plot.top() + 2.5, std::max( 3.0, right - left ), plot.height() - 5.0 );

    painter.setPen( QPen( view->zoom ? theme.ink : theme.faint, 1 ) );
    QColor tint = theme.selection;
    tint.setAlpha( view->zoom ? 100 : 35 );
    painter.setBrush( tint );
    painter.drawRoundedRect( window, 2, 2 );
    // The two grip marks the design puts inside the window's edges.
    painter.setPen( Qt::NoPen );
    painter.setBrush( theme.muted );
    painter.drawRect( QRectF( window.left() + 2, window.top() + 4, 2, 9 ) );
    painter.drawRect( QRectF( window.right() - 4, window.top() + 4, 2, 9 ) );

    // Label, drawn over the trace with the strip's own background behind it.
    const QString caption =
        view->zoom ? tr( "ZOOM %1× · DRAG TO PAN" ).arg( 10 / ( marker1 - marker0 ), 0, 'f', 1 ) : tr( "OVERVIEW · DRAG TO ZOOM" );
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

double OverviewStrip::divisionAt( double x ) const { return ( x - .5 ) / std::max( 1, width() - 1 ) * 10 - 5; }

void OverviewStrip::mousePressEvent( QMouseEvent *event ) {
    if ( event->button() != Qt::LeftButton )
        return;
    anchor = divisionAt( event->position().x() );
    initialLeft = view->zoomStart;
    initialRight = view->zoomEnd;
    const double tolerance = 7.0 / std::max( 1, width() - 1 ) * 10;
    drag = std::abs( anchor - initialLeft ) < tolerance ? 2 : std::abs( anchor - initialRight ) < tolerance ? 3 : 1;
    if ( drag == 1 && ( anchor < initialLeft || anchor > initialRight ) ) {
        const double span = initialRight - initialLeft;
        initialLeft = std::clamp( anchor - span / 2, -5., 5. - span );
        initialRight = initialLeft + span;
    }
    grabMouse();
    moveSelection( event->position().x() );
}
void OverviewStrip::moveSelection( double x ) {
    const double delta = divisionAt( x ) - anchor;
    constexpr double minimumSpan = .02;
    if ( drag == 1 ) {
        view->zoomStart = std::clamp( initialLeft + delta, -5., 5. - ( initialRight - initialLeft ) );
        view->zoomEnd = view->zoomStart + initialRight - initialLeft;
    } else if ( drag == 2 ) {
        view->zoomStart = std::clamp( initialLeft + delta, -5., initialRight - minimumSpan );
    } else if ( drag == 3 ) {
        view->zoomEnd = std::clamp( initialRight + delta, initialLeft + minimumSpan, 5. );
    }
    view->zoom = true;
    setCursor( drag == 1 ? Qt::ClosedHandCursor : Qt::SizeHorCursor );
    emit viewportChanged();
    update();
}
void OverviewStrip::mouseMoveEvent( QMouseEvent *event ) {
    if ( drag ) {
        moveSelection( event->position().x() );
    } else {
        const double x = divisionAt( event->position().x() );
        const double tolerance = 7.0 / std::max( 1, width() - 1 ) * 10;
        setCursor( std::abs( x - view->zoomStart ) < tolerance || std::abs( x - view->zoomEnd ) < tolerance ? Qt::SizeHorCursor
                                                                                                            : Qt::OpenHandCursor );
    }
}
void OverviewStrip::mouseReleaseEvent( QMouseEvent *event ) {
    if ( drag && event->button() == Qt::LeftButton ) {
        moveSelection( event->position().x() );
        releaseMouse();
        drag = 0;
        setCursor( Qt::OpenHandCursor );
    }
}
void OverviewStrip::mouseDoubleClickEvent( QMouseEvent *event ) {
    if ( event->button() == Qt::LeftButton ) {
        drag = 0;
        releaseMouse();
        view->zoom = false;
        emit viewportChanged();
        update();
    }
}
void OverviewStrip::keyPressEvent( QKeyEvent *event ) {
    if ( event->key() == Qt::Key_Escape ) {
        view->zoom = false;
    } else if ( event->key() == Qt::Key_Left || event->key() == Qt::Key_Right ) {
        const double span = view->zoomEnd - view->zoomStart;
        const double step = span * ( event->modifiers() & Qt::ShiftModifier ? .5 : .1 );
        view->zoomStart = std::clamp( view->zoomStart + ( event->key() == Qt::Key_Right ? step : -step ), -5., 5. - span );
        view->zoomEnd = view->zoomStart + span;
        view->zoom = true;
    } else {
        QWidget::keyPressEvent( event );
        return;
    }
    emit viewportChanged();
    update();
}
