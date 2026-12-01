// SPDX-License-Identifier: GPL-2.0-or-later
#include "scopecanvas.h"
#include "instrumenttheme.h"
#include "instrumentwidgets.h"
#include "post/measurements.h"
#include "post/ppresult.h"
#include "scopesettings.h"
#include "utils/printutils.h"
#include "viewsettings.h"
#include "waveformgeometry.h"
#include <QFileInfo>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSvgGenerator>
#include <algorithm>
#include <array>
#include <cmath>

using namespace InstrumentUi;
ScopeCanvas::ScopeCanvas( DsoSettingsScope *s, DsoSettingsView *v, QWidget *p ) : QWidget( p ), scope( s ), view( v ) {
    setObjectName( "scopeCanvas" );
    setAttribute( Qt::WA_OpaquePaintEvent );
    setMouseTracking( true );
    setMinimumSize( 360, 220 );
    setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Expanding );
    setAccessibleName( tr( "Oscilloscope plot" ) );
    setToolTip( tr( "Drag a channel tag to move its trace; scroll over it to change V/div; double-click it to centre it.\n"
                    "Scroll over the plot to change the timebase.\n"
                    "Drag the T marker or click the top edge to move the trigger; double-click to centre it.\n"
                    "Drag or click the right edge to set the trigger level; double-click it for 50 %.\n"
                    "Drag A/B (time) and Y1/Y2 (level) to measure." ) );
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
    view->gridVisible = v;
    update();
}
void ScopeCanvas::setTraceIntensity( int v ) {
    view->traceIntensity = v;
    update();
}
void ScopeCanvas::setGridIntensity( int v ) {
    view->gridIntensity = v;
    update();
}
void ScopeCanvas::setTriggerPosition( double position ) {
    scope->trigger.position = std::clamp( position, 0.0, 1.0 );
    emit triggerPositionChanged( scope->trigger.position );
    refreshHandles();
}
void ScopeCanvas::setBanner( const QString &text ) {
    if ( bannerText == text )
        return;
    bannerText = text;
    update();
}
double ScopeCanvas::leftDivision() const { return view->zoom && mode == 0 ? view->zoomStart : MARGIN_LEFT; }
double ScopeCanvas::spanDivisions() const {
    return std::max( 0.02, ( view->zoom && mode == 0 ? view->zoomEnd : MARGIN_RIGHT ) - leftDivision() );
}
double ScopeCanvas::divisionToX( double division ) const {
    const QRectF r = plotRect();
    return r.left() + ( division - leftDivision() ) / spanDivisions() * r.width();
}
double ScopeCanvas::divisionToY( double division ) const {
    const QRectF r = plotRect();
    return r.center().y() - division / DIVS_VOLTAGE * r.height();
}
double ScopeCanvas::channelTagY( ChannelID channel ) const {
    const QRectF r = plotRect();
    return std::clamp( divisionToY( scope->voltage[ channel ].offset ), r.top() + 6, r.bottom() - 6 );
}


QString ScopeCanvas::spectrumUnit() const { return QStringLiteral( "dB" ) + scope->analysis.dBsuffix(); }


double ScopeCanvas::decibelToY( double decibel ) const {
    const QRectF r = plotRect();
    return r.top() + ( view->spectrumTop - decibel ) / ( view->spectrumScale * DIVS_VOLTAGE ) * r.height();
}


ScopeCanvas::Peak ScopeCanvas::spectrumPeak( ChannelID channel ) const {
    Peak peak;
    if ( !lastData || channel >= lastData->channelCount() )
        return peak;
    const DataChannel *d = lastData->data( channel );
    const auto found = Measurements::spectrumPeaks( d->spectrum.samples, d->spectrum.interval,
                                                    DIVS_TIME * scope->horizontal.frequencybase, 1 );
    if ( found.empty() )
        return peak;
    peak.valid = true;
    peak.frequency = found.front().frequency;
    peak.level = found.front().level;
    return peak;
}


QList< ScopeCanvas::ReadoutLine > ScopeCanvas::readout() const {
    QList< ReadoutLine > lines;
    const auto &t = instrumentTheme();
    if ( mode == 1 ) {
        const QString unit = spectrumUnit();
        auto level = [ & ]( double decibel ) {
            return std::isfinite( decibel ) ? QString::number( decibel, 'f', 1 ) + QStringLiteral( " " ) + unit
                                            : QStringLiteral( "—" );
        };
        auto frequencyAt = [ & ]( double division ) { return ( division - MARGIN_LEFT ) * scope->horizontal.frequencybase; };
        if ( view->spectrumPeaks && lastData )
            for ( ChannelID ch = 0; ch < lastData->channelCount() && ch < scope->voltage.size(); ++ch ) {
                if ( !scope->voltage[ ch ].used )
                    continue;
                const Peak peak = spectrumPeak( ch );
                if ( peak.valid )
                    lines.append( { t.channel( ch ), tr( "%1  peak %2   %3" )
                                                         .arg( scope->voltage[ ch ].name,
                                                               valueToString( peak.frequency, UNIT_HERTZ, 5 ), level( peak.level ) ) } );
            }
        if ( view->cursorsVisible ) {
            const double fa = frequencyAt( scope->getMarker( 0 ) ), fb = frequencyAt( scope->getMarker( 1 ) );
            lines.append( { t.ink, QStringLiteral( "A %1   B %2   Δf %3" )
                                       .arg( valueToString( fa, UNIT_HERTZ, 4 ), valueToString( fb, UNIT_HERTZ, 4 ),
                                             valueToString( std::abs( fb - fa ), UNIT_HERTZ, 4 ) ) } );
            if ( lastData )
                for ( ChannelID ch = 0; ch < lastData->channelCount() && ch < scope->voltage.size(); ++ch ) {
                    if ( !scope->voltage[ ch ].used )
                        continue;
                    const DataChannel *d = lastData->data( ch );
                    if ( !( d->spectrum.interval > 0 ) )
                        continue;
                    const double la = Measurements::valueAt( d->spectrum.samples, fa / d->spectrum.interval );
                    const double lb = Measurements::valueAt( d->spectrum.samples, fb / d->spectrum.interval );
                    lines.append( { t.channel( ch ), QStringLiteral( "%1  A %2   B %3" )
                                                         .arg( scope->voltage[ ch ].name, level( la ), level( lb ) ) } );
                }
        }
        if ( view->voltageCursorsVisible ) {
            const double y1 = view->spectrumTop - ( MARGIN_TOP - view->voltageCursor[ 0 ] ) * view->spectrumScale;
            const double y2 = view->spectrumTop - ( MARGIN_TOP - view->voltageCursor[ 1 ] ) * view->spectrumScale;
            lines.append( { t.ink, QStringLiteral( "Y1 %1   Y2 %2   ΔY %3 dB" )
                                       .arg( level( y1 ), level( y2 ), QString::number( std::abs( y1 - y2 ), 'f', 1 ) ) } );
        }
        return lines;
    }
    if ( mode != 0 )
        return lines;
    auto show = []( double value, Unit unit ) {
        return std::isfinite( value ) ? valueToString( std::abs( value ) < 1e-9 ? 0.0 : value, unit, 4 )
                                      : QStringLiteral( "—" );
    };
    if ( view->cursorsVisible ) {
        const double a = scope->getMarker( 0 ), b = scope->getMarker( 1 );
        const double dt = std::abs( b - a ) * scope->horizontal.timebase;
        lines.append( { t.ink, QStringLiteral( "Δt %1    1/Δt %2" )
                                   .arg( valueToString( dt, UNIT_SECONDS, 4 ),
                                         dt > 0 ? valueToString( 1 / dt, UNIT_HERTZ, 4 ) : QStringLiteral( "—" ) ) } );
        if ( lastData ) {
            for ( ChannelID ch = 0; ch < lastData->channelCount() && ch < scope->voltage.size(); ++ch ) {
                if ( !scope->voltage[ ch ].used )
                    continue;
                const DataChannel *d = lastData->data( ch );
                const auto &samples = d->voltage.samples;
                auto at = [ & ]( double division ) {
                    return Measurements::valueAt(
                        samples, Measurements::sampleIndexAt( lastData->triggeredPosition, scope->trigger.position,
                                                              scope->horizontal.timebase, d->voltage.interval, division ) );
                };
                const double va = at( a ), vb = at( b );
                lines.append( { t.channel( ch ), QStringLiteral( "%1  A %2   B %3   ΔV %4" )
                                                     .arg( scope->voltage[ ch ].name, show( va, d->voltageUnit ),
                                                           show( vb, d->voltageUnit ), show( vb - va, d->voltageUnit ) ) } );
            }
        }
    }
    if ( view->voltageCursorsVisible && !scope->voltage.empty() ) {
        const ChannelID ch = std::min( ChannelID( view->voltageCursorSource ), ChannelID( scope->voltage.size() - 1 ) );
        const double gain = scope->gain( ch ), offset = scope->voltage[ ch ].offset;
        const Unit unit = lastData && ch < lastData->channelCount() ? lastData->data( ch )->voltageUnit : UNIT_VOLTS;
        const double y1 = ( view->voltageCursor[ 0 ] - offset ) * gain, y2 = ( view->voltageCursor[ 1 ] - offset ) * gain;
        lines.append( { t.channel( ch ), QStringLiteral( "%1  Y1 %2   Y2 %3   ΔY %4" )
                                             .arg( scope->voltage[ ch ].name, show( y1, unit ), show( y2, unit ),
                                                   show( std::abs( y1 - y2 ), unit ) ) } );
    }
    return lines;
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
                : mode == 2 ? tr( "XY · X = CH1  Y = CH2" )
                            : tr( "TIME DOMAIN" ) );
    const QString methods[] = { tr( "SAMPLES" ), tr( "LINEAR" ), tr( "SAMPLE & HOLD" ), tr( "SINC" ) };
    if ( mode == 0 ) {
        p.drawText( QRectF( 140, 7, 280, 16 ), Qt::AlignLeft | Qt::AlignVCenter,
                    methods[ std::clamp( int( view->interpolation ), 0, 3 ) ] + tr( " · 8-BIT SAMPLES" ) );
    } else if ( mode == 1 ) {
        p.drawText( QRectF( 180, 7, 300, 16 ), Qt::AlignLeft | Qt::AlignVCenter,
                    tr( "%1 · %2 dB/div · %3/div" )
                        .arg( spectrumUnit() )
                        .arg( view->spectrumScale )
                        .arg( valueToString( scope->horizontal.frequencybase, UNIT_HERTZ, 3 ) ) );
    }
    const unsigned source = std::min( unsigned( scope->trigger.source ), unsigned( scope->voltage.size() - 1 ) );
    const QString trigger = QStringLiteral( "T │ %1  %2  %3" )
                                .arg( scope->voltage[ source ].name,
                                      scope->trigger.slope == Dso::Slope::Negative ? QStringLiteral( "↘" ) : QStringLiteral( "↗" ),
                                      valueToString( scope->voltage[ source ].trigger, UNIT_VOLTS, 3 ) );
    p.setPen( t.yellow );
    p.drawText( QRectF( width() - 250, 7, 236, 16 ), Qt::AlignRight | Qt::AlignVCenter, trigger );
    const QRectF r = plotRect();
    const double leftDiv = leftDivision();
    const double spanDiv = spanDivisions();
    auto xPixel = [ & ]( double div ) { return divisionToX( div ); };
    auto yPixel = [ & ]( double div ) { return divisionToY( div ); };
    QColor grid = t.dark ? QColor( "#344047" ) : QColor( "#c5cdd0" );
    grid.setAlphaF( view->gridIntensity / 100.0 );
    if ( view->gridVisible ) {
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
            text = valueToString( ( i - 5 - scope->voltage[ 0 ].offset ) * scope->gain( 0 ), UNIT_VOLTS, 3 );
        else
            text =
                valueToString( ( leftDiv + spanDiv * i / 10.0 + 5.0 - 10.0 * scope->trigger.position ) * scope->horizontal.timebase,
                               UNIT_SECONDS, 3 );
        p.drawText( QRectF( r.left() + r.width() * i / 10. - 38, r.bottom() + 7, 76, 14 ), Qt::AlignHCenter, text );
    }
    if ( mode == 1 ) {
        for ( int i = 0; i <= 8; i += 2 )
            p.drawText( QRectF( 0, r.top() + r.height() * i / 8. - 6, 37, 14 ), Qt::AlignRight,
                        QString::number( view->spectrumTop - i * view->spectrumScale, 'f', 0 ) );
    } else if ( mode == 2 && scope->voltage.size() > 1 ) {
        for ( int i = 0; i <= 8; i += 2 )
            p.drawText( QRectF( 0, r.top() + r.height() * i / 8. - 6, 37, 14 ), Qt::AlignRight,
                        valueToString( ( 4 - i - scope->voltage[ 1 ].offset ) * scope->gain( 1 ), UNIT_VOLTS, 2 ) );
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
            bool decimated = false;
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
                n = std::min( n, size_t( 20000 ) );
                const double x0 = scope->voltage[ 0 ].offset, y0 = scope->voltage[ 1 ].offset;
                for ( size_t i = 0; i < n; ++i )
                    point( r.center().x() + ( samples[ i ] / scope->gain( 0 ) + x0 ) / DIVS_TIME * r.width(),
                           yPixel( s2[ i ] / scope->gain( 1 ) + y0 ) );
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
                                    mode == 1 ? decibelToY( sample.y() )
                                              : yPixel( sample.y() / scope->gain( ch ) + scope->voltage[ ch ].offset ) );
                };
                decimated = count > columns;
                const auto geometry = WaveformGeometry::trace( samples, a, count, columns, method );
                for ( auto sample : geometry ) {
                    const auto pt = toPixel( sample );
                    if ( method == Dso::INTERPOLATION_OFF )
                        dots.append( pt );
                    else
                        point( pt.x(), pt.y() );
                }
                if ( mode == 0 && method != Dso::INTERPOLATION_OFF && r.width() / count >= 7 ) {
                    for ( long i = std::max( 0L, long( std::ceil( a ) ) );
                          i <= std::min( long( samples.size() ) - 1, long( std::floor( a + count ) ) ); ++i )
                        dots.append( toPixel( QPointF( i, samples[ size_t( i ) ] ) ) );
                }
            }

            QColor trace = t.channel( ch );
            trace.setAlphaF( std::max( .1, view->traceIntensity / 100.0 ) );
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
            if ( decimated && p.device() == this ) {
                p.setPen( QPen( trace, 0 ) );
                const double step = 1.0 / std::max( 1.0, devicePixelRatioF() );
                for ( const QPointF &shift : { QPointF( 0, 0 ), QPointF( -step, 0 ), QPointF( step, 0 ), QPointF( 0, step ) } ) {
                    p.translate( shift );
                    p.drawPath( path );
                    p.translate( -shift );
                }
            } else {
                p.setPen( QPen( trace, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin ) );
                p.drawPath( path );
            }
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
            const double y = channelTagY( ch );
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
    }
    if ( mode == 1 && view->spectrumPeaks && lastData ) {
        p.setFont( monoFont( 9 ) );
        for ( ChannelID ch = 0; ch < lastData->channelCount() && ch < scope->voltage.size(); ++ch ) {
            if ( !scope->voltage[ ch ].used )
                continue;
            const Peak peak = spectrumPeak( ch );
            if ( !peak.valid )
                continue;
            const double x = divisionToX( peak.frequency / scope->horizontal.frequencybase + MARGIN_LEFT );
            const double y = std::clamp( decibelToY( peak.level ), r.top() + 10, r.bottom() );
            p.setPen( Qt::NoPen );
            p.setBrush( t.channel( ch ) );
            p.drawPolygon( QPolygonF{ QPointF( x - 4, y - 10 ), QPointF( x + 4, y - 10 ), QPointF( x, y - 4 ) } );
        }
    }
    if ( mode == 0 || mode == 1 ) {
        p.setFont( monoFont( 9 ) );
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
        }
        if ( view->voltageCursorsVisible && !scope->voltage.empty() ) {
            const unsigned source = std::min( view->voltageCursorSource, unsigned( scope->voltage.size() - 1 ) );
            QColor level = mode == 1 ? t.muted : t.channel( source );
            level.setAlphaF( .8 );
            for ( int i = 0; i < 2; ++i ) {
                const double y = std::round( yPixel( view->voltageCursor[ i ] ) ) + .5;
                p.setPen( QPen( level, 1, Qt::DashLine ) );
                p.drawLine( QPointF( r.left(), y ), QPointF( r.right(), y ) );
                const QRectF tag( r.right() - 24, y - 7, 22, 14 );
                p.fillRect( tag, t.selection );
                p.setPen( t.ink );
                p.drawText( tag, Qt::AlignCenter, i ? QStringLiteral( "Y2" ) : QStringLiteral( "Y1" ) );
            }
        }
        const auto lines = readout();
        if ( !lines.isEmpty() ) {
            const QFontMetricsF metrics( p.font() );
            double widest = 0;
            for ( const auto &line : lines )
                widest = std::max( widest, metrics.horizontalAdvance( line.text ) );
            const double lineHeight = 15;
            const QRectF box( r.right() - widest - 30, r.bottom() - lines.size() * lineHeight - 14, widest + 24,
                              lines.size() * lineHeight + 8 );
            p.fillRect( box, t.plotbar );
            for ( int i = 0; i < lines.size(); ++i ) {
                p.setPen( lines[ i ].color );
                p.drawText( QRectF( box.left() + 12, box.top() + 4 + i * lineHeight, widest, lineHeight ),
                            Qt::AlignLeft | Qt::AlignVCenter, lines[ i ].text );
            }
        }
    }
    if ( !lastData ) {
        p.setPen( t.muted );
        p.drawText( r, Qt::AlignCenter, tr( "Waiting for acquisition…" ) );
    }
    if ( !bannerText.isEmpty() ) {
        QFont font = monoFont( 12 );
        font.setWeight( QFont::DemiBold );
        p.setFont( font );
        const QFontMetricsF metrics( font );
        const QSizeF size( metrics.horizontalAdvance( bannerText ) + 40, 34 );
        const QRectF box( r.center().x() - size.width() / 2, r.top() + r.height() * .18, size.width(), size.height() );
        p.setPen( QPen( t.alert, 1 ) );
        p.setBrush( t.plotbar );
        p.drawRect( box.adjusted( .5, .5, -.5, -.5 ) );
        p.setPen( t.alert );
        p.drawText( box, Qt::AlignCenter, bannerText );
    }
}
int ScopeCanvas::handleAt( QPointF pos ) const {
    const auto r = plotRect();
    if ( mode == 2 )
        return r.contains( pos ) && scope->voltage.size() > 1 ? XY_PAN : NO_HANDLE;
    if ( mode == 1 && !r.contains( pos ) )
        return NO_HANDLE;
    if ( pos.x() < r.left() ) {
        int best = NO_HANDLE;
        double bestDistance = 12;
        for ( ChannelID ch = 0; ch < scope->voltage.size(); ++ch ) {
            const double distance = std::abs( pos.y() - channelTagY( ch ) );
            if ( scope->voltage[ ch ].used && distance < bestDistance ) {
                best = CHANNEL_OFFSET + int( ch );
                bestDistance = distance;
            }
        }
        return best;
    }
    if ( pos.x() > r.right() )
        return TRIGGER_LEVEL;
    if ( pos.y() < r.top() )
        return TRIGGER_POSITION;
    int best = NO_HANDLE;
    double bestDistance = 12;
    if ( view->cursorsVisible )
        for ( int i = 0; i < 2; ++i ) {
            const double distance = std::abs( pos.x() - divisionToX( scope->getMarker( i ) ) );
            if ( distance < bestDistance ) {
                best = MARKER_A + i;
                bestDistance = distance;
            }
        }
    if ( view->voltageCursorsVisible )
        for ( int i = 0; i < 2; ++i ) {
            const double distance = std::abs( pos.y() - divisionToY( view->voltageCursor[ i ] ) );
            if ( distance < std::min( bestDistance, 9.0 ) ) {
                best = LEVEL_1 + i;
                bestDistance = distance;
            }
        }
    return best;
}
void ScopeCanvas::mousePressEvent( QMouseEvent *e ) {
    if ( e->button() != Qt::LeftButton )
        return;
    const auto pos = e->position();
    dragging = handleAt( pos );
    if ( dragging == NO_HANDLE )
        return;
    if ( dragging == XY_PAN ) {
        grabPoint = pos;
        grabX = scope->voltage[ 0 ].offset;
        grabY = scope->voltage[ 1 ].offset;
        grabMouse();
        return;
    }
    const double pointer = ( plotRect().center().y() - pos.y() ) / plotRect().height() * DIVS_VOLTAGE;
    if ( dragging >= CHANNEL_OFFSET ) {
        grabOffset = scope->voltage[ dragging - CHANNEL_OFFSET ].offset - pointer;
        grabMouse();
        return;
    }
    if ( dragging == LEVEL_1 || dragging == LEVEL_2 ) {
        grabOffset = view->voltageCursor[ dragging - LEVEL_1 ] - pointer;
        grabMouse();
        return;
    }
    grabOffset = 0;
    grabMouse();
    moveHandle( pos );
}
void ScopeCanvas::mouseMoveEvent( QMouseEvent *e ) {
    if ( dragging != NO_HANDLE ) {
        moveHandle( e->position() );
        return;
    }
    switch ( handleAt( e->position() ) ) {
    case MARKER_A:
    case MARKER_B:
    case TRIGGER_POSITION:
        setCursor( Qt::SizeHorCursor );
        break;
    case XY_PAN:
        setCursor( Qt::SizeAllCursor );
        break;
    case NO_HANDLE:
        unsetCursor();
        break;
    default:
        setCursor( Qt::SizeVerCursor );
    }
}
void ScopeCanvas::mouseReleaseEvent( QMouseEvent * ) {
    if ( dragging != NO_HANDLE )
        releaseMouse();
    dragging = NO_HANDLE;
}
void ScopeCanvas::mouseDoubleClickEvent( QMouseEvent *e ) {
    if ( e->button() != Qt::LeftButton )
        return;
    const int handle = handleAt( e->position() );
    if ( handle == XY_PAN ) {
        for ( ChannelID ch : { 0u, 1u } ) {
            scope->voltage[ ch ].offset = 0;
            emit voltageOffsetChanged( ch, 0 );
        }
    } else if ( handle >= CHANNEL_OFFSET ) {
        const ChannelID ch = ChannelID( handle - CHANNEL_OFFSET );
        scope->voltage[ ch ].offset = 0;
        emit voltageOffsetChanged( ch, 0 );
    } else if ( handle == TRIGGER_POSITION ) {
        scope->trigger.position = .5;
        emit triggerPositionChanged( .5 );
    } else if ( handle == TRIGGER_LEVEL && lastData ) {
        const ChannelID ch = ChannelID( std::clamp( scope->trigger.source, 0, int( scope->voltage.size() ) - 1 ) );
        if ( ch < lastData->channelCount() ) {
            const DataChannel *d = lastData->data( ch );
            scope->voltage[ ch ].trigger = ( d->vmin + d->vmax ) / 2;
            emit triggerLevelChanged( ch, scope->voltage[ ch ].trigger );
        }
    }
    dragging = NO_HANDLE;
    refreshHandles();
}
void ScopeCanvas::wheelEvent( QWheelEvent *e ) {
    if ( mode != 0 ) {
        e->ignore();
        return;
    }
    e->accept();
    wheelRemainder += e->angleDelta().y();
    const int steps = wheelRemainder / 120;
    if ( steps == 0 )
        return;
    wheelRemainder -= steps * 120;
    const QPointF pos = e->position();
    const QRectF r = plotRect();
    const int handle = handleAt( pos );
    if ( handle >= CHANNEL_OFFSET ) {
        emit gainStepRequested( ChannelID( handle - CHANNEL_OFFSET ), steps > 0 ? -1 : 1 );
    } else if ( pos.x() > r.right() ) {
        const ChannelID ch = ChannelID( std::clamp( scope->trigger.source, 0, int( scope->voltage.size() ) - 1 ) );
        scope->voltage[ ch ].trigger += steps * .1 * scope->gain( ch );
        const double limit = ( DIVS_VOLTAGE / 2 ) * scope->gain( ch );
        scope->voltage[ ch ].trigger =
            std::clamp( scope->voltage[ ch ].trigger, -limit - scope->voltage[ ch ].offset * scope->gain( ch ),
                        limit - scope->voltage[ ch ].offset * scope->gain( ch ) );
        emit triggerLevelChanged( ch, scope->voltage[ ch ].trigger );
        refreshHandles();
    } else if ( pos.x() >= r.left() ) {
        for ( int i = 0; i < std::abs( steps ); ++i )
            emit timebaseStepRequested( steps > 0 ? -1 : 1 );
    }
}
void ScopeCanvas::moveHandle( QPointF pos ) {
    const auto r = plotRect();
    const double x = std::clamp( ( pos.x() - r.left() ) / r.width(), 0., 1. );
    const double pointer = ( r.center().y() - pos.y() ) / r.height() * DIVS_VOLTAGE;
    const double y = std::clamp( pointer + grabOffset, MARGIN_BOTTOM, MARGIN_TOP );
    const double division = leftDivision() + x * spanDivisions();
    if ( dragging == MARKER_A || dragging == MARKER_B ) {
        scope->setMarker( unsigned( dragging ), division );
        emit markersChanged();
    } else if ( dragging == TRIGGER_POSITION ) {
        scope->trigger.position = ( division - MARGIN_LEFT ) / DIVS_TIME;
        emit triggerPositionChanged( scope->trigger.position );
    } else if ( dragging == TRIGGER_LEVEL ) {
        const ChannelID ch = ChannelID( std::clamp( scope->trigger.source, 0, int( scope->voltage.size() ) - 1 ) );
        scope->voltage[ ch ].trigger = ( y - scope->voltage[ ch ].offset ) * scope->gain( ch );
        emit triggerLevelChanged( ch, scope->voltage[ ch ].trigger );
    } else if ( dragging == LEVEL_1 || dragging == LEVEL_2 ) {
        view->voltageCursor[ dragging - LEVEL_1 ] = y;
        emit voltageCursorsChanged();
    } else if ( dragging == XY_PAN ) {
        const double dx = ( pos.x() - grabPoint.x() ) / r.width() * DIVS_TIME;
        const double dy = ( grabPoint.y() - pos.y() ) / r.height() * DIVS_VOLTAGE;
        scope->voltage[ 0 ].offset = std::clamp( grabX + dx, MARGIN_BOTTOM, MARGIN_TOP );
        scope->voltage[ 1 ].offset = std::clamp( grabY + dy, MARGIN_BOTTOM, MARGIN_TOP );
        emit voltageOffsetChanged( 0, scope->voltage[ 0 ].offset );
        emit voltageOffsetChanged( 1, scope->voltage[ 1 ].offset );
    } else if ( dragging >= CHANNEL_OFFSET ) {
        const ChannelID ch = ChannelID( dragging - CHANNEL_OFFSET );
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
