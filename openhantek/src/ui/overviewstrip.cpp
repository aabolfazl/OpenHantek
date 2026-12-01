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

static const int STRIP_HEIGHT = 46;
static const double GRIP_TOLERANCE = 10.0;


OverviewStrip::OverviewStrip( DsoSettingsScope *scope, DsoSettingsView *view, QWidget *parent )
    : QWidget( parent ), scope( scope ), view( view ) {
    setObjectName( "overviewStrip" );
    setFixedHeight( STRIP_HEIGHT );
    setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Fixed );
    setMouseTracking( true );
    setFocusPolicy( Qt::StrongFocus );
    setAccessibleName( tr( "Acquisition zoom navigator" ) );
    setToolTip( tr( "Drag the window to pan; drag a handle to zoom. Click to center. Double-click or Escape for the full record. "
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

    painter.fillRect( rect(), theme.plot );

    const QRectF plot = QRectF( rect() ).adjusted( 8.5, 6.5, -8.5, -7.5 );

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

            QColor trace = theme.channel( channel );
            trace.setAlpha( 190 );
            painter.setPen( QPen( trace, 1 ) );
            for ( int column = 0; column < columns; ++column ) {
                const size_t index = size_t( column );
                if ( columnMin[ index ] > columnMax[ index ] )
                    continue;
                const double x = plot.left() + column;
                const double yTop = plot.bottom() - ( double( columnMax[ index ] ) - MARGIN_BOTTOM ) / ySpan * plot.height();
                const double yBottom = plot.bottom() - ( double( columnMin[ index ] ) - MARGIN_BOTTOM ) / ySpan * plot.height();
                painter.drawLine( QPointF( x, yTop ), QPointF( x, yBottom ) );
            }
        }
    }

    const double marker0 = view->zoomStart;
    const double marker1 = view->zoomEnd;
    const double span = MARGIN_RIGHT - MARGIN_LEFT;
    const double left = plot.left() + ( std::min( marker0, marker1 ) - MARGIN_LEFT ) / span * plot.width();
    const double right = plot.left() + ( std::max( marker0, marker1 ) - MARGIN_LEFT ) / span * plot.width();
    const QRectF window( left, 5.5, std::max( 3.0, right - left ), height() - 12.0 );

    painter.setRenderHint( QPainter::Antialiasing, true );
    if ( view->zoom ) {
        QColor shade = theme.plot;
        shade.setAlpha( 170 );
        painter.fillRect( QRectF( 0, 0, window.left(), height() - 1 ), shade );
        painter.fillRect( QRectF( window.right(), 0, width() - window.right(), height() - 1 ), shade );
    }
    painter.setPen( QPen( view->zoom ? theme.muted : theme.faint, 1.5 ) );
    painter.setBrush( Qt::NoBrush );
    painter.drawRoundedRect( window, 6, 6 );

    for ( double edge : { window.left(), window.right() } ) {
        const QRectF grip( edge - 6, window.center().y() - 12, 12, 24 );
        painter.setPen( QPen( theme.strong, 1 ) );
        painter.setBrush( theme.raised );
        painter.drawRoundedRect( grip, 4, 4 );
        painter.setPen( QPen( theme.faint, 1 ) );
        painter.drawLine( QPointF( grip.center().x() - 1.5, grip.top() + 7 ), QPointF( grip.center().x() - 1.5, grip.bottom() - 7 ) );
        painter.drawLine( QPointF( grip.center().x() + 1.5, grip.top() + 7 ), QPointF( grip.center().x() + 1.5, grip.bottom() - 7 ) );
    }

    painter.setRenderHint( QPainter::Antialiasing, false );
    painter.setPen( QPen( theme.line, 1 ) );
    painter.drawLine( QPointF( 0, height() - 0.5 ), QPointF( width(), height() - 0.5 ) );
}

double OverviewStrip::divisionAt( double x ) const {
    const double inner = std::max( 1, width() - 17 );
    return ( x - 8.5 ) / inner * 10 - 5;
}

void OverviewStrip::mousePressEvent( QMouseEvent *event ) {
    if ( event->button() != Qt::LeftButton )
        return;
    anchor = divisionAt( event->position().x() );
    initialLeft = view->zoomStart;
    initialRight = view->zoomEnd;
    const double tolerance = GRIP_TOLERANCE / std::max( 1, width() - 17 ) * 10;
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
        const double tolerance = GRIP_TOLERANCE / std::max( 1, width() - 17 ) * 10;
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
