// SPDX-License-Identifier: GPL-2.0-or-later
#include "scopecanvas.h"
#include "instrumenttheme.h"
#include "instrumentwidgets.h"
#include "post/ppresult.h"
#include "scopesettings.h"
#include "utils/printutils.h"
#include "viewsettings.h"
#include "waveformgeometry.h"
#include <QFileInfo>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSvgGenerator>
#include <algorithm>
#include <array>
#include <cmath>

using namespace InstrumentUi;
ScopeCanvas::ScopeCanvas( DsoSettingsScope *s, DsoSettingsView *v, QWidget *p ) : QWidget( p ), scope( s ), view( v ) {
    setObjectName( "scopeCanvas" );
    // paintScope() begins by filling the whole rect, so nothing underneath is
    // ever visible. Saying so lets Qt skip painting the background and the
    // siblings beneath this widget on every frame - that was about half of the
    // main thread's paint work, spent on pixels this widget then overwrote.
    setAttribute( Qt::WA_OpaquePaintEvent );
    setMouseTracking( true );
    setMinimumSize( 360, 220 );
    setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Expanding );
    setAccessibleName( tr( "Oscilloscope plot" ) );
    setToolTip( tr( "Drag the numbered channel markers to offset traces. Drag T to move the trigger. Drag A and B to measure." ) );
}
QRectF ScopeCanvas::plotRect() const { return QRectF( 40, 32, std::max( 1, width() - 64 ), std::max( 1, height() - 58 ) ); }
void ScopeCanvas::refreshHandles() {
    trails.clear();
    update();
}
void ScopeCanvas::setChannelVisible( ChannelID, bool ) { update(); }
void ScopeCanvas::setViewMode( int m ) {
    mode = m;
    trails.clear();
    update();
}
void ScopeCanvas::setGridVisible( bool v ) {
    gridVisible = v;
    update();
}
void ScopeCanvas::setTraceIntensity( int v ) {
    traceIntensity = v;
    update();
}
void ScopeCanvas::setGridIntensity( int v ) {
    gridIntensity = v;
    update();
}
void ScopeCanvas::showNew( std::shared_ptr< PPresult > d ) {
    lastData = std::move( d );
    update();
}
void ScopeCanvas::paintEvent( QPaintEvent * ) {
    QPainter p( this );
    paintScope( p );
}

void ScopeCanvas::paintScope( QPainter &p ) {
    const auto &t = instrumentTheme();
    p.fillRect( rect(), t.plot );
    p.setFont( monoFont( 9 ) );
    p.setPen( t.faint );
    p.drawText( QRectF( 13, 7, 210, 16 ), Qt::AlignLeft | Qt::AlignVCenter,
                mode == 1   ? tr( "FREQUENCY DOMAIN · FFT" )
                : mode == 2 ? tr( "XY · CH1 × CH2" )
                            : tr( "TIME DOMAIN" ) );
    const QString methods[] = { tr( "SAMPLES" ), tr( "LINEAR" ), tr( "SAMPLE & HOLD" ), tr( "SINC" ) };
    if ( mode == 0 ) {
        p.drawText( QRectF( 140, 7, 280, 16 ), Qt::AlignLeft | Qt::AlignVCenter,
                    methods[ std::clamp( int( view->interpolation ), 0, 3 ) ] + tr( " · 8-BIT SAMPLES" ) );
    }
    const unsigned source = std::min( unsigned( scope->trigger.source ), unsigned( scope->voltage.size() - 1 ) );
    const QString trigger = QStringLiteral( "T │ %1  %2  %3" )
                                .arg( scope->voltage[ source ].name,
                                      scope->trigger.slope == Dso::Slope::Negative ? QStringLiteral( "↘" ) : QStringLiteral( "↗" ),
                                      valueToString( scope->voltage[ source ].trigger, UNIT_VOLTS, 3 ) );
    p.setPen( t.yellow );
    p.drawText( QRectF( width() - 250, 7, 236, 16 ), Qt::AlignRight | Qt::AlignVCenter, trigger );
    const QRectF r = plotRect();
    const double leftDiv = view->zoom && mode == 0 ? view->zoomStart : -5.0;
    const double rightDiv = view->zoom && mode == 0 ? view->zoomEnd : 5.0;
    const double spanDiv = std::max( 0.02, rightDiv - leftDiv );
    auto xPixel = [ & ]( double div ) { return r.left() + ( div - leftDiv ) / spanDiv * r.width(); };
    auto yPixel = [ & ]( double div ) { return r.center().y() - div / 8.0 * r.height(); };
    QColor grid = t.dark ? QColor( "#344047" ) : QColor( "#c5cdd0" );
    grid.setAlphaF( gridIntensity / 100.0 );
    if ( gridVisible ) {
        p.setPen( QPen( grid, 1 ) );
        for ( int i = 0; i <= 10; ++i ) {
            const double x = std::round( r.left() + r.width() * i / 10.0 ) + .5;
            p.drawLine( QPointF( x, r.top() ), QPointF( x, r.bottom() ) );
        }
        for ( int i = 0; i <= 8; ++i ) {
            const double y = std::round( r.top() + r.height() * i / 8.0 ) + .5;
            p.drawLine( QPointF( r.left(), y ), QPointF( r.right(), y ) );
        }
        QColor center = t.line;
        center.setAlphaF( .65 );
        p.setPen( QPen( center, 1 ) );
        p.drawLine( QPointF( r.center().x(), r.top() ), QPointF( r.center().x(), r.bottom() ) );
        p.drawLine( QPointF( r.left(), r.center().y() ), QPointF( r.right(), r.center().y() ) );
        for ( int i = 0; i <= 50; ++i ) {
            const double x = r.left() + r.width() * i / 50.;
            p.drawLine( QPointF( x, r.center().y() - 2 ), QPointF( x, r.center().y() + 2 ) );
        }
    }
    p.setFont( monoFont( 9 ) );
    p.setPen( t.faint );
    for ( int i = 0; i <= 10; ++i ) {
        if ( r.width() < 900 && i % 2 && i != 5 )
            continue;
        QString text;
        if ( mode == 1 )
            text = valueToString( i * scope->horizontal.frequencybase, UNIT_HERTZ, 3 );
        else if ( mode == 2 )
            text = valueToString( ( i - 5 ) * scope->gain( 0 ), UNIT_VOLTS, 3 );
        else
            text =
                valueToString( ( leftDiv + spanDiv * i / 10.0 + 5.0 - 10.0 * scope->trigger.position ) * scope->horizontal.timebase,
                               UNIT_SECONDS, 3 );
        p.drawText( QRectF( r.left() + r.width() * i / 10. - 38, r.bottom() + 7, 76, 14 ), Qt::AlignHCenter, text );
    }
    if ( mode == 1 ) {
        for ( int i = 0; i <= 8; i += 2 )
            p.drawText( QRectF( 2, r.top() + r.height() * i / 8. - 6, 33, 14 ), Qt::AlignRight,
                        QString::number( 20 - i * 20 ) + " dB" );
    }
    p.save();
    p.setClipRect( r.adjusted( -1, -1, 1, 1 ) );
    p.setRenderHint( QPainter::Antialiasing, view->antialiasing );
    if ( historySize != size() || !view->digitalPhosphor )
        trails.clear();
    historySize = size();
    const bool newFrame = lastData && historyTag != lastData->tag;
    if ( lastData ) {
        while ( trails.size() < int( lastData->channelCount() ) )
            trails.append( QList< QPainterPath >() );
        for ( unsigned ch = 0; ch < lastData->channelCount() && ch < scope->voltage.size(); ++ch ) {
            if ( !scope->voltage[ ch ].used || ( mode == 2 && ch != 0 ) )
                continue;
            const auto *d = lastData->data( ch );
            const auto &samples = mode == 1 ? d->spectrum.samples : d->voltage.samples;
            if ( samples.empty() )
                continue;
            const double interval = mode == 1 ? d->spectrum.interval : d->voltage.interval;
            if ( interval <= 0 )
                continue;
            QPainterPath path;
            QPolygonF dots;
            bool started = false;
            bool decimated = false; ///< set below; drives the antialiasing choice
            auto point = [ & ]( double x, double y ) {
                if ( !std::isfinite( x ) || !std::isfinite( y ) ) {
                    started = false;
                    return;
                }
                QPointF pt( x, std::clamp( y, r.top() - r.height() * 2, r.bottom() + r.height() * 2 ) );
                if ( !started ) {
                    path.moveTo( pt );
                    started = true;
                } else
                    path.lineTo( pt );
            };
            if ( mode == 2 && lastData->channelCount() > 1 && scope->voltage[ 1 ].used ) {
                const auto &s2 = lastData->data( 1 )->voltage.samples;
                size_t n = std::min( samples.size(), s2.size() );
                // A bounded contiguous record preserves XY trajectories without aliasing the step size.
                n = std::min( n, size_t( 20000 ) );
                for ( size_t i = 0; i < n; ++i )
                    point( r.center().x() + samples[ i ] / scope->gain( 0 ) / 10 * r.width(),
                           yPixel( s2[ i ] / scope->gain( 1 ) ) );
            } else if ( mode != 2 ) {
                double first = mode == 1 ? 0
                                         : ( lastData->triggeredPosition
                                                 ? lastData->triggeredPosition -
                                                       scope->trigger.position * 10 * scope->horizontal.timebase / interval - 1
                                                 : 0 );
                double perDiv = mode == 1 ? scope->horizontal.frequencybase / interval : scope->horizontal.timebase / interval;
                const double a = mode == 1 ? 0 : first + ( leftDiv + 5 ) * perDiv;
                const double count = mode == 1 ? 10 * perDiv : spanDiv * perDiv;
                const int columns = std::max( 1, int( r.width() * devicePixelRatioF() ) );
                const auto method = mode == 1 ? Dso::INTERPOLATION_LINEAR : view->interpolation;
                auto toPixel = [ & ]( QPointF sample ) {
                    return QPointF( r.left() + ( sample.x() - a ) / count * r.width(),
                                    mode == 1 ? r.top() + ( 20 - sample.y() ) / 160 * r.height()
                                              : yPixel( sample.y() / scope->gain( ch ) + scope->voltage[ ch ].offset ) );
                };
                // Above one sample per column, trace() returns min/max per column
                // and the path becomes a staircase of axis-aligned vertical
                // segments. Antialiasing those is the single most expensive
                // thing this widget does - 83% of the main thread in a profile -
                // and it buys nothing, because a vertical edge lands on a pixel
                // boundary either way. It stays on when the record is sparse
                // enough to draw real diagonals, which is where it shows.
                decimated = count > columns;
                const auto geometry = WaveformGeometry::trace( samples, a, count, columns, method );
                for ( auto sample : geometry ) {
                    const auto pt = toPixel( sample );
                    if ( method == Dso::INTERPOLATION_OFF )
                        dots.append( pt );
                    else
                        point( pt.x(), pt.y() );
                }
                // When zoom separates samples, their dots distinguish measured from reconstructed values.
                if ( mode == 0 && method != Dso::INTERPOLATION_OFF && r.width() / count >= 7 ) {
                    for ( long i = std::max( 0L, long( std::ceil( a ) ) );
                          i <= std::min( long( samples.size() ) - 1, long( std::floor( a + count ) ) ); ++i )
                        dots.append( toPixel( QPointF( i, samples[ size_t( i ) ] ) ) );
                }
            }

            QColor trace = t.channel( ch );
            trace.setAlphaF( std::max( .1, traceIntensity / 100.0 ) );
            // See the note where "decimated" is set: this covers the trace and
            // its phosphor trails, which are the same geometry.
            p.setRenderHint( QPainter::Antialiasing, view->antialiasing && !decimated );
            if ( view->digitalPhosphor ) {
                auto &history = trails[ int( ch ) ];
                for ( int i = 0; i < history.size(); ++i ) {
                    QColor faded = trace;
                    faded.setAlphaF( .07 + .22 * ( i + 1 ) / std::max( 1, int( history.size() ) ) );
                    p.setPen( QPen( faded, 1.0 ) );
                    p.drawPath( history[ i ] );
                }
                if ( newFrame ) {
                    history.append( path );
                    while ( history.size() > int( view->digitalPhosphorDepth ) )
                        history.removeFirst();
                }
            }
            // A pen with a real width makes Qt build a stroked outline for the
            // whole path and scan-convert it; on a decimated record that is a
            // ~14000 segment outline and QScanConverter::end() alone was 93% of
            // the main thread. A cosmetic pen takes the plain line path instead.
            // Width still applies when zoomed in, where the curve is visible.
            p.setPen( QPen( trace, decimated ? 0 : 1.15 ) );
            p.drawPath( path );
            // The sample dots are round caps, so they do need smoothing.
            p.setRenderHint( QPainter::Antialiasing, view->antialiasing );
            p.setPen( QPen( trace, 2.5, Qt::SolidLine, Qt::RoundCap ) );
            p.drawPoints( dots );
            if ( scope->histogram && mode == 0 ) {
                std::array< unsigned, 100 > bins{};
                unsigned highest = 1;
                for ( double sample : d->voltage.samples ) {
                    int bin = int( ( .5 - ( sample / scope->gain( ch ) + scope->voltage[ ch ].offset ) / 8 ) * 100 );
                    if ( bin >= 0 && bin < 100 )
                        highest = std::max( highest, ++bins[ size_t( bin ) ] );
                }
                QColor fill = trace;
                fill.setAlphaF( .4 );
                p.setPen( Qt::NoPen );
                p.setBrush( fill );
                for ( int bin = 0; bin < 100; ++bin ) {
                    double w = double( bins[ size_t( bin ) ] ) / highest * r.width() * .1;
                    p.drawRect( QRectF( r.right() - w, r.top() + r.height() * bin / 100, w, r.height() / 100 ) );
                }
            }
        }
    }
    if ( lastData )
        historyTag = lastData->tag;
    p.restore();
    if ( mode == 0 ) {
        p.setFont( monoFont( 9 ) );
        for ( unsigned ch = 0; ch < scope->voltage.size(); ++ch ) {
            if ( !scope->voltage[ ch ].used )
                continue;
            double y = std::clamp( yPixel( scope->voltage[ ch ].offset ), r.top() + 6, r.bottom() - 6 );
            p.setPen( QPen( t.channel( ch ), 1 ) );
            p.setBrush( t.plot );
            p.drawRect( QRectF( 12, y - 7, 18, 14 ) );
            p.drawText( QRectF( 12, y - 7, 18, 14 ), Qt::AlignCenter, ch < 2 ? QString::number( ch + 1 ) : QStringLiteral( "M" ) );
            p.drawLine( QPointF( 31, y ), QPointF( r.left(), y ) );
        }
        const double tx = xPixel( scope->trigger.position * 10 - 5 );
        p.setPen( Qt::NoPen );
        p.setBrush( t.yellow );
        p.drawPolygon( QPolygonF{ QPointF( tx - 4, r.top() - 8 ), QPointF( tx + 4, r.top() - 8 ), QPointF( tx, r.top() - 2 ) } );
        double level =
            std::clamp( yPixel( scope->voltage[ source ].trigger / scope->gain( source ) + scope->voltage[ source ].offset ),
                        r.top(), r.bottom() );
        p.setPen( QPen( t.yellow, 1 ) );
        p.drawLine( QPointF( r.right(), level ), QPointF( r.right() + 6, level ) );
        p.drawText( QRectF( r.right() + 7, level - 7, 14, 14 ), Qt::AlignCenter, "T" );
        if ( view->cursorsVisible ) {
            for ( int i = 0; i < 2; ++i ) {
                double x = xPixel( scope->getMarker( i ) );
                if ( x < r.left() || x > r.right() )
                    continue;
                p.setPen( QPen( t.muted, 1, Qt::DashLine ) );
                p.drawLine( QPointF( x, r.top() ), QPointF( x, r.bottom() ) );
                p.fillRect( QRectF( x - 8, r.top(), 16, 15 ), t.selection );
                p.setPen( t.ink );
                p.drawText( QRectF( x - 8, r.top(), 16, 15 ), Qt::AlignCenter, i ? "B" : "A" );
            }
            const double dt = std::abs( scope->getMarker( 1 ) - scope->getMarker( 0 ) ) * scope->horizontal.timebase;
            QString reading = QStringLiteral( "Δt %1    1/Δt %2" )
                                  .arg( valueToString( dt, UNIT_SECONDS, 4 ),
                                        dt > 0 ? valueToString( 1 / dt, UNIT_HERTZ, 4 ) : QStringLiteral( "—" ) );
            QRectF box( r.right() - 275, r.bottom() - 27, 270, 21 );
            p.fillRect( box, t.plotbar );
            p.setPen( t.ink );
            p.drawText( box, Qt::AlignCenter, reading );
        }
    }
    if ( !lastData ) {
        p.setPen( t.muted );
        p.drawText( r, Qt::AlignCenter, tr( "Waiting for acquisition…" ) );
    }
}
void ScopeCanvas::mousePressEvent( QMouseEvent *e ) {
    const auto pos = e->position();
    const auto r = plotRect();
    if ( mode != 0 || e->button() != Qt::LeftButton )
        return;
    dragging = -1;
    if ( pos.x() < r.left() ) {
        for ( unsigned ch = 0; ch < scope->voltage.size(); ++ch )
            if ( scope->voltage[ ch ].used &&
                 std::abs( pos.y() - ( r.center().y() - scope->voltage[ ch ].offset / 8 * r.height() ) ) < 12 )
                dragging = 10 + int( ch );
    } else if ( pos.x() > r.right() )
        dragging = 3;
    else if ( pos.y() < r.top() )
        dragging = 2;
    else if ( view->cursorsVisible ) {
        const double left = view->zoom ? view->zoomStart : -5.;
        const double span = view->zoom ? view->zoomEnd - view->zoomStart : 10.;
        for ( int i = 0; i < 2; ++i )
            if ( std::abs( pos.x() - ( r.left() + ( scope->getMarker( i ) - left ) / span * r.width() ) ) < 12 )
                dragging = i;
    }
    if ( dragging >= 0 ) {
        grabMouse();
        moveHandle( pos );
    }
}
void ScopeCanvas::mouseMoveEvent( QMouseEvent *e ) {
    if ( dragging >= 0 )
        moveHandle( e->position() );
}
void ScopeCanvas::mouseReleaseEvent( QMouseEvent * ) {
    if ( dragging >= 0 )
        releaseMouse();
    dragging = -1;
}
void ScopeCanvas::moveHandle( QPointF pos ) {
    const auto r = plotRect();
    double x = std::clamp( ( pos.x() - r.left() ) / r.width(), 0., 1. );
    double y = std::clamp( ( r.center().y() - pos.y() ) / r.height() * 8, -4., 4. );
    const double division = view->zoom ? view->zoomStart + x * ( view->zoomEnd - view->zoomStart ) : x * 10 - 5;
    if ( dragging < 2 ) {
        scope->setMarker( dragging, division );
        emit markersChanged();
    } else if ( dragging == 2 ) {
        scope->trigger.position = ( division + 5 ) / 10;
        emit triggerPositionChanged( scope->trigger.position );
    } else if ( dragging == 3 ) {
        unsigned ch = unsigned( scope->trigger.source );
        scope->voltage[ ch ].trigger = ( y - scope->voltage[ ch ].offset ) * scope->gain( ch );
        emit triggerLevelChanged( ch, scope->voltage[ ch ].trigger );
    } else {
        unsigned ch = unsigned( dragging - 10 );
        scope->voltage[ ch ].offset = y;
        emit voltageOffsetChanged( ch, y );
    }
    refreshHandles();
}
bool ScopeCanvas::exportSvg( const QString &path ) {
    QSvgGenerator generator;
    generator.setFileName( path );
    generator.setSize( size() );
    generator.setViewBox( rect() );
    generator.setTitle( "OpenHantek acquisition" );
    QPainter painter;
    if ( !painter.begin( &generator ) )
        return false;
    paintScope( painter );
    painter.end();
    return QFileInfo( path ).size() > 0;
}
