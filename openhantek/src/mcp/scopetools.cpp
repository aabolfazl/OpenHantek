// SPDX-License-Identifier: GPL-2.0-or-later

#include "scopetools.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QImage>
#include <QJsonArray>
#include <QPixmap>
#include <QTimer>
#include <algorithm>
#include <cmath>
#include <memory>

#include "hantekdso/controlspecification.h"
#include "hantekdso/enums.h"
#include "mcpserver.h"
#include "post/measurements.h"
#include "post/ppresult.h"
#include "scopesettings.h"
#include "ui/inspector.h"
#include "ui/instrumentshell.h"
#include "ui/measurementpanel.h"
#include "ui/scopecanvas.h"
#include "utils/printutils.h"
#include "viewsettings.h"

namespace {

using Measurements::Kind;

QString tr( const char *text ) { return QCoreApplication::translate( "ScopeTools", text ); }

QJsonValue number( double value, int digits = 7 ) {
    if ( !std::isfinite( value ) )
        return QJsonValue( QJsonValue::Null );
    return QString::number( value, 'g', digits ).toDouble();
}

QJsonObject schema( const QJsonObject &properties, const QStringList &required = {} ) {
    QJsonObject out{ { "type", "object" }, { "properties", properties }, { "additionalProperties", false } };
    if ( !required.isEmpty() )
        out[ "required" ] = QJsonArray::fromStringList( required );
    return out;
}

QJsonObject numberProperty( const QString &description ) { return QJsonObject{ { "type", "number" }, { "description", description } }; }

QJsonObject integerProperty( const QString &description, int minimum, int maximum ) {
    return QJsonObject{ { "type", "integer" }, { "description", description }, { "minimum", minimum }, { "maximum", maximum } };
}

QJsonObject booleanProperty( const QString &description ) { return QJsonObject{ { "type", "boolean" }, { "description", description } }; }

QJsonObject enumProperty( const QString &description, const QStringList &values ) {
    return QJsonObject{ { "type", "string" }, { "description", description }, { "enum", QJsonArray::fromStringList( values ) } };
}

QJsonObject stringArrayProperty( const QString &description, const QStringList &values = {} ) {
    QJsonObject items{ { "type", "string" } };
    if ( !values.isEmpty() )
        items[ "enum" ] = QJsonArray::fromStringList( values );
    return QJsonObject{ { "type", "array" }, { "description", description }, { "items", items } };
}

QJsonObject readOnly() {
    return QJsonObject{ { "readOnlyHint", true }, { "destructiveHint", false }, { "idempotentHint", true }, { "openWorldHint", false } };
}

QJsonObject control( bool idempotent = true ) {
    return QJsonObject{
        { "readOnlyHint", false }, { "destructiveHint", false }, { "idempotentHint", idempotent }, { "openWorldHint", false } };
}

QString triggerModeKey( Dso::TriggerMode mode ) {
    switch ( mode ) {
    case Dso::TriggerMode::AUTO:
        return "auto";
    case Dso::TriggerMode::NORMAL:
        return "normal";
    case Dso::TriggerMode::SINGLE:
        return "single";
    case Dso::TriggerMode::ROLL:
        return "roll";
    }
    return "auto";
}

QString slopeKey( Dso::Slope slope ) {
    return slope == Dso::Slope::Negative ? "falling" : slope == Dso::Slope::Both ? "both" : "rising";
}

const QStringList FILTER_KEYS = { "off", "low", "high" };
const QStringList VIEW_KEYS = { "time", "spectrum", "xy" };

QString unitName( Unit unit ) { return unit == UNIT_VOLTSQUARE ? QStringLiteral( "V²" ) : QStringLiteral( "V" ); }

QString quantityUnit( Kind kind, Unit voltageUnit ) {
    switch ( Measurements::quantity( kind ) ) {
    case Measurements::Quantity::Voltage:
        return unitName( voltageUnit );
    case Measurements::Quantity::Time:
        return "s";
    case Measurements::Quantity::Frequency:
        return "Hz";
    case Measurements::Quantity::Percent:
        return "%";
    }
    return QString();
}

void waitUntil( QObject *context, int timeoutMs, const std::function< bool() > &done, const std::function< void( bool ) > &finished ) {
    if ( done() ) {
        finished( true );
        return;
    }
    auto *timer = new QTimer( context );
    auto clock = std::make_shared< QElapsedTimer >();
    clock->start();
    timer->setInterval( 20 );
    QObject::connect( timer, &QTimer::timeout, context, [ timer, clock, timeoutMs, done, finished ] {
        const bool ok = done();
        if ( !ok && clock->elapsed() < timeoutMs )
            return;
        timer->stop();
        timer->deleteLater();
        finished( ok );
    } );
    timer->start();
}

class Tools {
  public:
    explicit Tools( const ScopeToolContext &c ) : c( c ) {}

    int channelIndex( const QJsonValue &value ) const {
        const int count = int( c.scope->voltage.size() );
        if ( value.isDouble() ) {
            const int n = value.toInt();
            return n >= 1 && n <= count ? n - 1 : -1;
        }
        const QString text = value.toString().trimmed();
        for ( int i = 0; i < count; ++i )
            if ( c.scope->voltage[ size_t( i ) ].name.compare( text, Qt::CaseInsensitive ) == 0 )
                return i;
        if ( text.compare( "math", Qt::CaseInsensitive ) == 0 || text.compare( "m", Qt::CaseInsensitive ) == 0 )
            return count - 1;
        bool ok = false;
        const int n = text.toInt( &ok );
        return ok && n >= 1 && n <= count ? n - 1 : -1;
    }

    QStringList channelNames() const {
        QStringList names;
        for ( const auto &channel : c.scope->voltage )
            names << channel.name;
        return names;
    }

    bool isMath( int channel ) const { return channel >= int( c.spec->channels ); }

    double triggerTime( double division ) const {
        return ( division - ( c.scope->trigger.position * DIVS_TIME + MARGIN_LEFT ) ) * c.scope->horizontal.timebase;
    }

    double divisionAt( double seconds ) const {
        return seconds / c.scope->horizontal.timebase + c.scope->trigger.position * DIVS_TIME + MARGIN_LEFT;
    }

    double levelVolts( unsigned source, double division ) const {
        return ( division - c.scope->voltage[ source ].offset ) * c.scope->gain( source );
    }

    QJsonObject displayState() const {
        return QJsonObject{ { "view", VIEW_KEYS.value( c.view->viewMode, "time" ) },
                            { "zoom", c.view->zoom ? QJsonValue( QJsonObject{ { "start_s", number( triggerTime( c.view->zoomStart ) ) },
                                                                              { "end_s", number( triggerTime( c.view->zoomEnd ) ) } } )
                                                   : QJsonValue( false ) },
                            { "grid", c.view->gridVisible },
                            { "phosphor", c.view->digitalPhosphor },
                            { "histogram", c.scope->histogram } };
    }

    QJsonObject cursorState() const {
        const double a = triggerTime( c.scope->getMarker( 0 ) ), b = triggerTime( c.scope->getMarker( 1 ) );
        const unsigned source = std::min( c.view->voltageCursorSource, unsigned( c.scope->voltage.size() - 1 ) );
        const double y1 = levelVolts( source, c.view->voltageCursor[ 0 ] ), y2 = levelVolts( source, c.view->voltageCursor[ 1 ] );
        return QJsonObject{ { "time_visible", c.view->cursorsVisible },
                            { "a_s", number( a ) },
                            { "b_s", number( b ) },
                            { "delta_s", number( b - a ) },
                            { "inverse_delta_hz", std::abs( b - a ) > 0 ? number( 1 / std::abs( b - a ) ) : QJsonValue() },
                            { "level_visible", c.view->voltageCursorsVisible },
                            { "level_channel", c.scope->voltage[ source ].name },
                            { "level_a_v", number( y1 ) },
                            { "level_b_v", number( y2 ) },
                            { "level_delta_v", number( y2 - y1 ) } };
    }

    QJsonObject channelState( int ch ) const {
        const auto &v = c.scope->voltage[ size_t( ch ) ];
        QJsonObject out{ { "name", v.name },
                         { "enabled", v.used },
                         { "volts_per_div", number( c.scope->gain( unsigned( ch ) ) ) },
                         { "offset_div", number( v.offset ) } };
        if ( isMath( ch ) ) {
            out[ "operation" ] = Dso::mathModeString( Dso::getMathMode( v ) );
        } else {
            out[ "probe" ] = number( v.probeAttn );
            out[ "coupling" ] = Dso::couplingString( c.scope->coupling( ChannelID( ch ), c.spec ) );
            out[ "inverted" ] = v.inverted;
        }
        return out;
    }

    QJsonObject acquisitionState() const {
        const auto data = c.shell->canvas()->data();
        return QJsonObject{ { "running", c.shell->isSampling() },
                            { "triggered", data ? data->softwareTriggerTriggered : false },
                            { "samplerate_hz", number( c.scope->horizontal.samplerate ) },
                            { "timebase_s_per_div", number( c.scope->horizontal.timebase ) },
                            { "screen_s", number( c.scope->horizontal.timebase * DIVS_TIME ) },
                            { "record_samples", data ? int( data->sampleCount() ) : 0 },
                            { "view", VIEW_KEYS.value( c.view->viewMode, "time" ) } };
    }

    QJsonObject triggerState() const {
        const int source = std::clamp( c.scope->trigger.source, 0, int( c.scope->voltage.size() ) - 1 );
        return QJsonObject{ { "mode", triggerModeKey( c.scope->trigger.mode ) },
                            { "source", c.scope->voltage[ size_t( source ) ].name },
                            { "slope", slopeKey( c.scope->trigger.slope ) },
                            { "level_v", number( c.scope->voltage[ size_t( source ) ].trigger ) },
                            { "position", number( c.scope->trigger.position ) },
                            { "position_s_from_centre",
                              number( ( c.scope->trigger.position - .5 ) * DIVS_TIME * c.scope->horizontal.timebase ) },
                            { "filter", FILTER_KEYS.value( c.scope->trigger.smooth, "off" ) } };
    }

    QJsonObject status() const {
        QJsonArray channels;
        for ( int ch = 0; ch < int( c.scope->voltage.size() ); ++ch )
            channels.append( channelState( ch ) );
        return QJsonObject{
            { "device",
              QJsonObject{ { "model", c.deviceName }, { "demo", c.shell->isDemo() }, { "connected", c.shell->isConnected() } } },
            { "acquisition", acquisitionState() },
            { "trigger", triggerState() },
            { "channels", channels },
            { "cursors", cursorState() },
            { "display", displayState() },
            { "spectrum", QJsonObject{ { "span_hz", number( c.scope->horizontal.frequencybase * DIVS_TIME ) },
                                       { "db_per_div", number( c.view->spectrumScale ) },
                                       { "top_db", number( c.view->spectrumTop ) },
                                       { "unit", "dB" + c.scope->analysis.dBsuffix() } } } };
    }

    QJsonObject measurementsOf( int ch, const QList< Kind > &kinds, bool withStatistics ) const {
        const auto *panel = c.shell->measurementPanel();
        const auto data = c.shell->canvas()->data();
        const Unit unit = data && ch < int( data->channelCount() ) ? data->data( ChannelID( ch ) )->voltageUnit : UNIT_VOLTS;
        const auto &values = panel->values( ChannelID( ch ) );
        QJsonObject out;
        for ( Kind kind : kinds ) {
            const double value = values[ kind ];
            QJsonObject entry{ { "value", number( value ) },
                               { "unit", quantityUnit( kind, unit ) },
                               { "display", Measurements::format( kind, value, unit ) } };
            if ( withStatistics ) {
                const auto &s = panel->statistic( ChannelID( ch ), kind );
                entry[ "statistics" ] = QJsonObject{ { "count", int( s.count ) },
                                                     { "mean", s.count ? number( s.mean ) : QJsonValue() },
                                                     { "min", s.count ? number( s.minimum ) : QJsonValue() },
                                                     { "max", s.count ? number( s.maximum ) : QJsonValue() },
                                                     { "stddev", s.count > 1 ? number( s.deviation() ) : QJsonValue() } };
            }
            out[ Measurements::key( kind ) ] = entry;
        }
        return out;
    }

    void announce( const QString &what ) const { c.shell->showMessage( tr( "Assistant: %1" ).arg( what ), 5000 ); }

    ScopeToolContext c;
};

}


QString scopeToolInstructions() {
    return QStringLiteral(
        "OpenHantek controls a Hantek USB oscilloscope (2 input channels plus a MATH channel, 8-bit samples). The user "
        "watches the same window: every change you make appears on their screen at once, and they may change settings "
        "too, so read get_status before acting on assumptions. Units: volts at the probe tip, seconds, hertz; times are "
        "relative to the trigger point (negative means before it); spectrum levels are dB against the configured "
        "reference (dBV by default). For an unknown signal call autoset first, then refine with configure_channel, "
        "configure_timebase and configure_trigger. Prefer get_measurements for numbers; use get_waveform with a small "
        "max_points to inspect shape, get_spectrum for frequency content, and get_screenshot to see what the user sees. "
        "capture_single arms a one-shot capture and waits for the trigger. When you find something, show it to the user "
        "on their screen: set_view switches between time, spectrum and XY, set_zoom magnifies a time window around the "
        "event, and set_cursors places the A/B and level cursors on it so the readout shows the numbers. Requested "
        "scales snap to the nearest step the instrument offers; the reply states the value actually applied." );
}


void registerScopeTools( McpServer *server, const ScopeToolContext &context ) {
    auto tools = std::make_shared< Tools >( context );
    const QStringList channels = tools->channelNames();
    QStringList measurementKeys;
    for ( int i = 0; i < Measurements::KindCount; ++i )
        measurementKeys << Measurements::key( Kind( i ) );
    const QStringList couplings = context.shell->inspectorPanel()->couplingNames( 0 );
    const QStringList operations = context.shell->inspectorPanel()->mathOperationNames();
    const QString channelHelp = QStringLiteral( "Channel name: %1" ).arg( channels.join( ", " ) );

    server->addTool(
        { "get_status", "Read the instrument setup",
          "Device, run state, sample rate, timebase, trigger, every channel's scale/probe/coupling/offset, cursors and "
          "spectrum settings.",
          schema( {} ), readOnly(), [ tools ]( const QJsonObject &, const McpServer::Reply &reply ) {
              reply( McpServer::jsonResult( tools->status() ) );
          } } );

    server->addTool(
        { "get_measurements", "Read automatic measurements",
          "Measurements of the latest acquisition over the measurement gate (the screen, or cursors A-B when that gate "
          "is set). Values are null when not measurable, e.g. a period with fewer than two edges on screen.",
          schema( { { "channels", stringArrayProperty( "Channels to measure; default: every enabled channel.", channels ) },
                    { "measurements",
                      stringArrayProperty( "Measurements to return; default: the set shown in the measurement panel.",
                                           measurementKeys ) },
                    { "statistics", booleanProperty( "Include count, mean, min, max and standard deviation over the "
                                                     "acquisitions since the statistics were last reset." ) } } ),
          readOnly(), [ tools ]( const QJsonObject &arguments, const McpServer::Reply &reply ) {
              auto &c = tools->c;
              if ( !c.shell->canvas()->data() ) {
                  reply( McpServer::errorResult( "No acquisition yet; start the scope with run or capture_single." ) );
                  return;
              }
              QList< Kind > kinds;
              for ( const auto &value : arguments.value( "measurements" ).toArray() ) {
                  const Kind kind = Measurements::fromKey( value.toString() );
                  if ( kind == Kind::Count_ ) {
                      reply( McpServer::errorResult( QStringLiteral( "Unknown measurement '%1'." ).arg( value.toString() ) ) );
                      return;
                  }
                  kinds << kind;
              }
              if ( kinds.isEmpty() )
                  kinds = c.shell->measurementPanel()->selection();
              QList< int > selected;
              for ( const auto &value : arguments.value( "channels" ).toArray() ) {
                  const int ch = tools->channelIndex( value );
                  if ( ch < 0 ) {
                      reply( McpServer::errorResult( QStringLiteral( "Unknown channel '%1'." ).arg( value.toString() ) ) );
                      return;
                  }
                  selected << ch;
              }
              if ( selected.isEmpty() )
                  for ( int ch = 0; ch < int( c.scope->voltage.size() ); ++ch )
                      if ( c.scope->voltage[ size_t( ch ) ].used )
                          selected << ch;
              QJsonObject result{ { "gate", c.view->measurementGateCursors && c.view->cursorsVisible ? "cursors" : "screen" } };
              QJsonObject perChannel;
              for ( int ch : selected ) {
                  if ( !c.scope->voltage[ size_t( ch ) ].used ) {
                      perChannel[ c.scope->voltage[ size_t( ch ) ].name ] = QJsonObject{ { "enabled", false } };
                      continue;
                  }
                  QJsonObject values = tools->measurementsOf( ch, kinds, arguments.value( "statistics" ).toBool() );
                  if ( c.shell->isClipped( ChannelID( ch ) ) )
                      values[ "clipped" ] = true;
                  perChannel[ c.scope->voltage[ size_t( ch ) ].name ] = values;
              }
              result[ "channels" ] = perChannel;
              reply( McpServer::jsonResult( result ) );
          } } );

    server->addTool(
        { "get_waveform", "Read waveform samples",
          "Samples of one channel from the latest acquisition, in volts against seconds from the trigger. Long spans are "
          "reduced to a min/max pair per bucket so narrow spikes survive.",
          schema( { { "channel", enumProperty( channelHelp, channels ) },
                    { "start_s", numberProperty( "Window start in seconds from the trigger; default: left screen edge." ) },
                    { "end_s", numberProperty( "Window end in seconds from the trigger; default: right screen edge." ) },
                    { "max_points", integerProperty( "Most points (or min/max buckets) to return; default 500.", 2, 10000 ) } },
                  { "channel" } ),
          readOnly(), [ tools ]( const QJsonObject &arguments, const McpServer::Reply &reply ) {
              auto &c = tools->c;
              const auto data = c.shell->canvas()->data();
              const int ch = tools->channelIndex( arguments.value( "channel" ) );
              if ( ch < 0 ) {
                  reply( McpServer::errorResult( "Unknown channel." ) );
                  return;
              }
              if ( !data || ch >= int( data->channelCount() ) || data->data( ChannelID( ch ) )->voltage.samples.empty() ) {
                  reply( McpServer::errorResult( "No samples for this channel; is it enabled and acquiring?" ) );
                  return;
              }
              const DataChannel *d = data->data( ChannelID( ch ) );
              const auto &samples = d->voltage.samples;
              const double interval = d->voltage.interval;
              const double timebase = c.scope->horizontal.timebase;
              const double position = c.scope->trigger.position;
              auto indexAt = [ & ]( double seconds ) {
                  return Measurements::sampleIndexAt( data->triggeredPosition, position, timebase, interval,
                                                      seconds / timebase + position * DIVS_TIME + MARGIN_LEFT );
              };
              const double start = arguments.contains( "start_s" ) ? arguments.value( "start_s" ).toDouble()
                                                                     : -position * DIVS_TIME * timebase;
              const double end = arguments.contains( "end_s" ) ? arguments.value( "end_s" ).toDouble()
                                                                 : ( 1 - position ) * DIVS_TIME * timebase;
              const double zero = indexAt( 0 );
              const long last = long( samples.size() ) - 1;
              const long first = std::clamp( long( std::floor( indexAt( std::min( start, end ) ) ) ), 0L, last );
              const long stop = std::clamp( long( std::ceil( indexAt( std::max( start, end ) ) ) ), 0L, last );
              if ( stop <= first ) {
                  reply( McpServer::errorResult( "The requested window holds no samples of this record." ) );
                  return;
              }
              const int maxPoints = std::clamp( arguments.contains( "max_points" ) ? arguments.value( "max_points" ).toInt() : 500,
                                                2, 10000 );
              const long count = stop - first + 1;
              QJsonArray times, values, minima, maxima;
              QJsonObject result{ { "channel", c.scope->voltage[ size_t( ch ) ].name },
                                  { "unit", unitName( d->voltageUnit ) },
                                  { "sample_interval_s", number( interval ) },
                                  { "start_s", number( ( double( first ) - zero ) * interval ) },
                                  { "end_s", number( ( double( stop ) - zero ) * interval ) },
                                  { "samples_in_window", int( count ) },
                                  { "triggered", data->softwareTriggerTriggered } };
              if ( count <= maxPoints ) {
                  for ( long i = first; i <= stop; ++i ) {
                      times.append( number( ( double( i ) - zero ) * interval ) );
                      values.append( number( samples[ size_t( i ) ], 5 ) );
                  }
                  result[ "mode" ] = "samples";
                  result[ "time_s" ] = times;
                  result[ "value" ] = values;
              } else {
                  for ( int bucket = 0; bucket < maxPoints; ++bucket ) {
                      const long from = first + long( double( count ) * bucket / maxPoints );
                      const long to = std::max( from, first + long( double( count ) * ( bucket + 1 ) / maxPoints ) - 1 );
                      const auto range = std::minmax_element( samples.begin() + from, samples.begin() + to + 1 );
                      times.append( number( ( double( from ) - zero ) * interval ) );
                      minima.append( number( *range.first, 5 ) );
                      maxima.append( number( *range.second, 5 ) );
                  }
                  result[ "mode" ] = "minmax";
                  result[ "bucket_s" ] = number( double( count ) / maxPoints * interval );
                  result[ "time_s" ] = times;
                  result[ "min" ] = minima;
                  result[ "max" ] = maxima;
              }
              reply( McpServer::jsonResult( result ) );
          } } );

    server->addTool(
        { "get_spectrum", "Read the frequency spectrum",
          "Strongest tones of each channel's FFT of the latest acquisition, interpolated between bins, with optional "
          "decimated spectrum trace.",
          schema( { { "channels", stringArrayProperty( "Channels; default: every enabled channel.", channels ) },
                    { "peaks", integerProperty( "How many tones per channel; default 5.", 1, 20 ) },
                    { "max_frequency_hz", numberProperty( "Highest frequency considered; default: the spectrum span." ) },
                    { "points", integerProperty( "Also return the spectrum reduced to this many points (max per bucket); "
                                                 "default 0 (none).",
                                                 0, 4000 ) } } ),
          readOnly(), [ tools ]( const QJsonObject &arguments, const McpServer::Reply &reply ) {
              auto &c = tools->c;
              const auto data = c.shell->canvas()->data();
              if ( !data ) {
                  reply( McpServer::errorResult( "No acquisition yet." ) );
                  return;
              }
              QList< int > selected;
              for ( const auto &value : arguments.value( "channels" ).toArray() ) {
                  const int ch = tools->channelIndex( value );
                  if ( ch < 0 ) {
                      reply( McpServer::errorResult( QStringLiteral( "Unknown channel '%1'." ).arg( value.toString() ) ) );
                      return;
                  }
                  selected << ch;
              }
              if ( selected.isEmpty() )
                  for ( int ch = 0; ch < int( c.scope->voltage.size() ); ++ch )
                      if ( c.scope->voltage[ size_t( ch ) ].used )
                          selected << ch;
              const double maxFrequency = arguments.contains( "max_frequency_hz" )
                                              ? arguments.value( "max_frequency_hz" ).toDouble()
                                              : c.scope->horizontal.frequencybase * DIVS_TIME;
              const int peakCount = std::clamp( arguments.contains( "peaks" ) ? arguments.value( "peaks" ).toInt() : 5, 1, 20 );
              const int points = std::clamp( arguments.value( "points" ).toInt(), 0, 4000 );
              QJsonObject perChannel;
              for ( int ch : selected ) {
                  if ( ch >= int( data->channelCount() ) )
                      continue;
                  const DataChannel *d = data->data( ChannelID( ch ) );
                  QJsonObject entry{ { "bin_width_hz", number( d->spectrum.interval ) } };
                  QJsonArray peaks;
                  for ( const auto &peak :
                        Measurements::spectrumPeaks( d->spectrum.samples, d->spectrum.interval, maxFrequency, peakCount ) )
                      peaks.append( QJsonObject{ { "frequency_hz", number( peak.frequency ) }, { "level", number( peak.level, 4 ) } } );
                  entry[ "peaks" ] = peaks;
                  if ( points > 0 && d->spectrum.interval > 0 && !d->spectrum.samples.empty() ) {
                      const size_t bins = std::min( d->spectrum.samples.size(), size_t( maxFrequency / d->spectrum.interval ) + 1 );
                      QJsonArray frequencies, levels;
                      const int buckets = int( std::min< size_t >( size_t( points ), bins ) );
                      for ( int bucket = 0; bucket < buckets; ++bucket ) {
                          const size_t from = bins * size_t( bucket ) / size_t( buckets );
                          const size_t to = std::max( from + 1, bins * size_t( bucket + 1 ) / size_t( buckets ) );
                          const double level = *std::max_element( d->spectrum.samples.begin() + long( from ),
                                                                  d->spectrum.samples.begin() + long( to ) );
                          frequencies.append( number( double( from ) * d->spectrum.interval ) );
                          levels.append( number( level, 4 ) );
                      }
                      entry[ "trace" ] = QJsonObject{ { "frequency_hz", frequencies }, { "level", levels } };
                  }
                  perChannel[ c.scope->voltage[ size_t( ch ) ].name ] = entry;
              }
              reply( McpServer::jsonResult(
                  QJsonObject{ { "unit", "dB" + c.scope->analysis.dBsuffix() }, { "channels", perChannel } } ) );
          } } );

    server->addTool(
        { "get_screenshot", "See the screen",
          "PNG image of the plot (or of the whole workspace) exactly as the user sees it.",
          schema( { { "target", enumProperty( "What to capture; default plot.", { "plot", "workspace" } ) },
                    { "max_width", integerProperty( "Scale down to at most this width in pixels; default 1200.", 200, 4000 ) } } ),
          readOnly(), [ tools ]( const QJsonObject &arguments, const McpServer::Reply &reply ) {
              auto &c = tools->c;
              QWidget *target = arguments.value( "target" ).toString() == QLatin1String( "workspace" )
                                    ? static_cast< QWidget * >( c.shell )
                                    : static_cast< QWidget * >( c.shell->canvas() );
              QImage image = target->grab().toImage();
              const int maxWidth = std::clamp( arguments.contains( "max_width" ) ? arguments.value( "max_width" ).toInt() : 1200,
                                               200, 4000 );
              if ( image.width() > maxWidth )
                  image = image.scaledToWidth( maxWidth, Qt::SmoothTransformation );
              QByteArray png;
              QBuffer buffer( &png );
              buffer.open( QIODevice::WriteOnly );
              image.save( &buffer, "PNG" );
              reply( QJsonObject{
                  { "content",
                    QJsonArray{ QJsonObject{ { "type", "image" },
                                             { "data", QString::fromLatin1( png.toBase64() ) },
                                             { "mimeType", "image/png" } },
                                QJsonObject{ { "type", "text" },
                                             { "text", QStringLiteral( "%1x%2 PNG" ).arg( image.width() ).arg( image.height() ) } } } },
                  { "isError", false } } );
          } } );

    server->addTool(
        { "configure_channel", "Set up a channel",
          "Enable or disable a channel and set its scale, probe factor, coupling, vertical position, inversion, or the "
          "MATH operation. Only the given fields change.",
          schema( { { "channel", enumProperty( channelHelp, channels ) },
                    { "enabled", booleanProperty( "Show and acquire the channel." ) },
                    { "volts_per_div", numberProperty( "Vertical scale at the probe tip; snaps to the nearest step." ) },
                    { "probe", numberProperty( "Probe attenuation factor, e.g. 1 or 10 (input channels only)." ) },
                    { "coupling", enumProperty( "Input coupling (input channels only).", couplings ) },
                    { "offset_div", numberProperty( "Vertical position of the trace's zero line, -4 to 4 divisions." ) },
                    { "inverted", booleanProperty( "Mirror the trace about zero (input channels only)." ) },
                    { "operation", enumProperty( "MATH channel operation.", operations ) } },
                  { "channel" } ),
          control(), [ tools ]( const QJsonObject &arguments, const McpServer::Reply &reply ) {
              auto &c = tools->c;
              auto *inspector = c.shell->inspectorPanel();
              const int ch = tools->channelIndex( arguments.value( "channel" ) );
              if ( ch < 0 ) {
                  reply( McpServer::errorResult( "Unknown channel." ) );
                  return;
              }
              const bool math = tools->isMath( ch );
              QStringList problems;
              if ( math && ( arguments.contains( "probe" ) || arguments.contains( "coupling" ) || arguments.contains( "inverted" ) ) )
                  problems << "probe, coupling and inverted apply to input channels only";
              if ( !math && arguments.contains( "operation" ) )
                  problems << "operation applies to the MATH channel only";
              if ( arguments.contains( "volts_per_div" ) && !( arguments.value( "volts_per_div" ).toDouble() > 0 ) )
                  problems << "volts_per_div must be positive";
              if ( arguments.contains( "probe" ) && !( arguments.value( "probe" ).toDouble() > 0 ) )
                  problems << "probe must be positive";
              const double offset = arguments.value( "offset_div" ).toDouble();
              if ( arguments.contains( "offset_div" ) && ( offset < MARGIN_BOTTOM || offset > MARGIN_TOP ) )
                  problems << "offset_div must be between -4 and 4";
              Dso::Coupling coupling = Dso::Coupling::DC;
              if ( arguments.contains( "coupling" ) ) {
                  const QString wanted = arguments.value( "coupling" ).toString().toUpper();
                  coupling = wanted == "AC" ? Dso::Coupling::AC : wanted == "GND" ? Dso::Coupling::GND : Dso::Coupling::DC;
                  if ( !inspector->couplingNames( ChannelID( ch ) ).contains( Dso::couplingString( coupling ) ) )
                      problems << QStringLiteral( "coupling %1 is not available on this device" ).arg( wanted );
              }
              if ( arguments.contains( "operation" ) &&
                   !inspector->mathOperationNames().contains( arguments.value( "operation" ).toString(), Qt::CaseInsensitive ) )
                  problems << "unknown operation";
              if ( !problems.isEmpty() ) {
                  reply( McpServer::errorResult( problems.join( "; " ) + "." ) );
                  return;
              }
              QStringList notes, changes;
              const QString name = c.scope->voltage[ size_t( ch ) ].name;
              if ( arguments.contains( "enabled" ) ) {
                  inspector->applyChannelEnabled( ChannelID( ch ), arguments.value( "enabled" ).toBool() );
                  changes << ( arguments.value( "enabled" ).toBool() ? tr( "on" ) : tr( "off" ) );
              }
              if ( arguments.contains( "probe" ) ) {
                  inspector->applyProbe( ChannelID( ch ), arguments.value( "probe" ).toDouble() );
                  changes << QStringLiteral( "%1×" ).arg( arguments.value( "probe" ).toDouble() );
              }
              if ( arguments.contains( "volts_per_div" ) ) {
                  const double wanted = arguments.value( "volts_per_div" ).toDouble();
                  const double applied = inspector->applyGain( ChannelID( ch ), wanted );
                  if ( std::abs( applied - wanted ) > 1e-9 * wanted )
                      notes << QStringLiteral( "volts_per_div %1 snapped to %2" ).arg( wanted ).arg( applied );
                  changes << valueToString( applied, UNIT_VOLTS, 3 ) + "/div";
              }
              if ( arguments.contains( "coupling" ) ) {
                  inspector->applyCoupling( ChannelID( ch ), coupling );
                  changes << Dso::couplingString( coupling );
              }
              if ( arguments.contains( "inverted" ) ) {
                  inspector->applyInverted( ChannelID( ch ), arguments.value( "inverted" ).toBool() );
                  changes << ( arguments.value( "inverted" ).toBool() ? tr( "inverted" ) : tr( "not inverted" ) );
              }
              if ( arguments.contains( "operation" ) ) {
                  inspector->applyMathMode( arguments.value( "operation" ).toString() );
                  changes << arguments.value( "operation" ).toString();
              }
              if ( arguments.contains( "offset_div" ) ) {
                  c.scope->voltage[ size_t( ch ) ].offset = offset;
                  c.shell->canvas()->refreshHandles();
                  changes << QStringLiteral( "offset %1 div" ).arg( offset );
              }
              if ( !changes.isEmpty() )
                  tools->announce( name + " " + changes.join( ", " ) );
              QJsonObject result{ { "channel", tools->channelState( ch ) } };
              if ( !notes.isEmpty() )
                  result[ "notes" ] = QJsonArray::fromStringList( notes );
              reply( McpServer::jsonResult( result ) );
          } } );

    server->addTool(
        { "configure_timebase", "Set the timebase",
          "Horizontal scale and where the trigger point sits on screen. The instrument picks the sample rate that fits.",
          schema( { { "seconds_per_div", numberProperty( "Horizontal scale; snaps to the nearest 1-2-5 step offered." ) },
                    { "trigger_position",
                      numberProperty( "Trigger point as a fraction of the screen width: 0 left edge, 0.5 centre, 1 right "
                                      "edge." ) } } ),
          control(), [ tools ]( const QJsonObject &arguments, const McpServer::Reply &reply ) {
              auto &c = tools->c;
              QStringList notes, changes;
              if ( arguments.contains( "trigger_position" ) ) {
                  const double position = arguments.value( "trigger_position" ).toDouble();
                  if ( position < 0 || position > 1 ) {
                      reply( McpServer::errorResult( "trigger_position must be between 0 and 1." ) );
                      return;
                  }
              }
              if ( arguments.contains( "seconds_per_div" ) ) {
                  const double wanted = arguments.value( "seconds_per_div" ).toDouble();
                  if ( !( wanted > 0 ) ) {
                      reply( McpServer::errorResult( "seconds_per_div must be positive." ) );
                      return;
                  }
                  const double applied = c.shell->inspectorPanel()->applyTimebase( wanted );
                  if ( std::abs( applied - wanted ) > 1e-9 * wanted )
                      notes << QStringLiteral( "seconds_per_div %1 snapped to %2" ).arg( wanted ).arg( applied );
                  changes << valueToString( applied, UNIT_SECONDS, 3 ) + "/div";
              }
              if ( arguments.contains( "trigger_position" ) ) {
                  c.shell->canvas()->setTriggerPosition( arguments.value( "trigger_position" ).toDouble() );
                  changes << tr( "trigger at %1 %" ).arg( arguments.value( "trigger_position" ).toDouble() * 100 );
              }
              if ( !changes.isEmpty() )
                  tools->announce( tr( "timebase " ) + changes.join( ", " ) );
              QJsonObject result{ { "acquisition", tools->acquisitionState() }, { "trigger", tools->triggerState() } };
              if ( !notes.isEmpty() )
                  result[ "notes" ] = QJsonArray::fromStringList( notes );
              reply( McpServer::jsonResult( result ) );
          } } );

    server->addTool(
        { "configure_trigger", "Set up the trigger",
          "Trigger mode, source channel, edge, level and noise filter. Only the given fields change. Roll mode is only "
          "offered above 100 ms/div.",
          schema( { { "mode", enumProperty( "auto: free-runs without a trigger; normal: waits for one; single: one shot; "
                                            "roll: continuous scrolling at slow timebases.",
                                            { "auto", "normal", "single", "roll" } ) },
                    { "source", enumProperty( channelHelp, channels ) },
                    { "slope", enumProperty( "Edge that triggers.", { "rising", "falling" } ) },
                    { "level_v", numberProperty( "Trigger level in volts on the source channel." ) },
                    { "filter", enumProperty( "Noise filter: averages 1, 20 or 400 samples before detecting the edge.",
                                              FILTER_KEYS ) } } ),
          control(), [ tools ]( const QJsonObject &arguments, const McpServer::Reply &reply ) {
              auto &c = tools->c;
              auto *inspector = c.shell->inspectorPanel();
              int source = -1;
              if ( arguments.contains( "source" ) ) {
                  source = tools->channelIndex( arguments.value( "source" ) );
                  if ( source < 0 ) {
                      reply( McpServer::errorResult( "Unknown source channel." ) );
                      return;
                  }
              }
              Dso::TriggerMode mode = c.scope->trigger.mode;
              if ( arguments.contains( "mode" ) ) {
                  const QString key = arguments.value( "mode" ).toString();
                  mode = key == "normal"   ? Dso::TriggerMode::NORMAL
                         : key == "single" ? Dso::TriggerMode::SINGLE
                         : key == "roll"   ? Dso::TriggerMode::ROLL
                                           : Dso::TriggerMode::AUTO;
              }
              QStringList changes;
              if ( arguments.contains( "mode" ) ) {
                  if ( !inspector->applyTriggerMode( mode ) ) {
                      reply( McpServer::errorResult( "That trigger mode is not offered at the current timebase (roll needs "
                                                     "more than 100 ms/div)." ) );
                      return;
                  }
                  changes << triggerModeKey( mode );
              }
              if ( source >= 0 ) {
                  inspector->applyTriggerSource( source );
                  changes << c.scope->voltage[ size_t( source ) ].name;
              }
              if ( arguments.contains( "slope" ) ) {
                  inspector->applyTriggerSlope( arguments.value( "slope" ).toString() == "falling" ? Dso::Slope::Negative
                                                                                                    : Dso::Slope::Positive );
                  changes << arguments.value( "slope" ).toString();
              }
              if ( arguments.contains( "level_v" ) ) {
                  inspector->applyTriggerLevel( arguments.value( "level_v" ).toDouble() );
                  c.shell->canvas()->refreshHandles();
                  changes << valueToString( arguments.value( "level_v" ).toDouble(), UNIT_VOLTS, 3 );
              }
              if ( arguments.contains( "filter" ) ) {
                  inspector->applyTriggerFilter( std::max( 0, int( FILTER_KEYS.indexOf( arguments.value( "filter" ).toString() ) ) ) );
                  changes << tr( "filter %1" ).arg( arguments.value( "filter" ).toString() );
              }
              if ( !changes.isEmpty() )
                  tools->announce( tr( "trigger " ) + changes.join( ", " ) );
              reply( McpServer::jsonResult( QJsonObject{ { "trigger", tools->triggerState() } } ) );
          } } );

    auto runState = [ tools ]( bool run, const McpServer::Reply &reply ) {
        auto &c = tools->c;
        if ( !c.shell->isConnected() ) {
            reply( McpServer::errorResult( "The oscilloscope is disconnected." ) );
            return;
        }
        c.shell->requestRunning( run );
        tools->announce( run ? tr( "run" ) : tr( "stop" ) );
        waitUntil(
            c.shell, 1500, [ shell = c.shell, run ] { return shell->isSampling() == run; },
            [ tools, reply ]( bool ) { reply( McpServer::jsonResult( QJsonObject{ { "acquisition", tools->acquisitionState() } } ) ); } );
    };
    server->addTool( { "run", "Run continuously", "Start continuous acquisition in the current trigger mode.", schema( {} ),
                       control(), [ runState ]( const QJsonObject &, const McpServer::Reply &reply ) { runState( true, reply ); } } );
    server->addTool( { "stop", "Stop acquisition", "Stop acquiring and hold the last record on screen.", schema( {} ), control(),
                       [ runState ]( const QJsonObject &, const McpServer::Reply &reply ) { runState( false, reply ); } } );

    server->addTool(
        { "autoset", "Find the signal",
          "Pick scale, position, trigger level and timebase from the signal currently acquired, like the Auto setup "
          "button.",
          schema( {} ), control( false ), [ tools ]( const QJsonObject &, const McpServer::Reply &reply ) {
              auto &c = tools->c;
              if ( !c.shell->canvas()->data() ) {
                  reply( McpServer::errorResult( "Autoset needs an acquisition to work from; call run first." ) );
                  return;
              }
              c.shell->requestAutoSetup();
              tools->announce( tr( "auto setup" ) );
              reply( McpServer::jsonResult( tools->status() ) );
          } } );

    server->addTool(
        { "capture_single", "Capture one triggered record",
          "Arm a single-shot capture, wait for the trigger and return the measurements of the captured record. The scope "
          "stays stopped on that record afterwards; run returns to the previous mode.",
          schema( { { "timeout_ms", integerProperty( "How long to wait for the trigger; default 5000.", 100, 60000 ) } } ),
          control( false ), [ tools ]( const QJsonObject &arguments, const McpServer::Reply &reply ) {
              auto &c = tools->c;
              if ( !c.shell->isConnected() ) {
                  reply( McpServer::errorResult( "The oscilloscope is disconnected." ) );
                  return;
              }
              const int timeout =
                  std::clamp( arguments.contains( "timeout_ms" ) ? arguments.value( "timeout_ms" ).toInt() : 5000, 100, 60000 );
              const auto before = c.shell->canvas()->data();
              const unsigned startTag = before ? before->tag : 0;
              const bool hadData = bool( before );
              c.shell->requestSingle();
              tools->announce( tr( "single capture" ) );
              waitUntil(
                  c.shell, timeout,
                  [ shell = c.shell, startTag, hadData ] {
                      const auto data = shell->canvas()->data();
                      return !shell->isSampling() && data && ( !hadData || data->tag != startTag );
                  },
                  [ tools, reply, timeout ]( bool captured ) {
                      if ( !captured ) {
                          reply( McpServer::errorResult(
                              QStringLiteral( "No trigger within %1 ms. The scope is still armed in single mode; call stop "
                                              "to disarm, or check the trigger source and level." )
                                  .arg( timeout ) ) );
                          return;
                      }
                      auto &c = tools->c;
                      const QList< Kind > kinds{ Kind::Frequency, Kind::PeakPeak, Kind::Rms, Kind::Mean, Kind::DutyCycle };
                      QJsonObject perChannel;
                      for ( int ch = 0; ch < int( c.scope->voltage.size() ); ++ch )
                          if ( c.scope->voltage[ size_t( ch ) ].used )
                              perChannel[ c.scope->voltage[ size_t( ch ) ].name ] = tools->measurementsOf( ch, kinds, false );
                      const auto data = c.shell->canvas()->data();
                      reply( McpServer::jsonResult( QJsonObject{ { "captured", true },
                                                                 { "triggered", data->softwareTriggerTriggered },
                                                                 { "measurements", perChannel } } ) );
                  } );
          } } );

    server->addTool(
        { "set_view", "Switch the display",
          "Show the time-domain trace, the spectrum, or CH1 against CH2 (XY) in the user's window.",
          schema( { { "view", enumProperty( "time: voltage over time; spectrum: frequency content; xy: CH1 on X against CH2 on Y.",
                                            VIEW_KEYS ) } },
                  { "view" } ),
          control(), [ tools ]( const QJsonObject &arguments, const McpServer::Reply &reply ) {
              const int mode = int( VIEW_KEYS.indexOf( arguments.value( "view" ).toString() ) );
              if ( mode < 0 ) {
                  reply( McpServer::errorResult( "Unknown view; use time, spectrum or xy." ) );
                  return;
              }
              tools->c.shell->setViewMode( mode );
              tools->announce( tr( "%1 view" ).arg( VIEW_KEYS[ mode ] ) );
              reply( McpServer::jsonResult( QJsonObject{ { "display", tools->displayState() } } ) );
          } } );

    server->addTool(
        { "set_zoom", "Magnify a time window",
          "Magnify part of the current record in the user's window, e.g. around a glitch or an edge. Times are seconds "
          "from the trigger and must lie on the current screen; change configure_timebase first to reach further. "
          "Switches to the time view.",
          schema( { { "start_s", numberProperty( "Left edge of the magnified window, seconds from the trigger." ) },
                    { "end_s", numberProperty( "Right edge of the magnified window, seconds from the trigger." ) },
                    { "off", booleanProperty( "true shows the whole record again." ) } } ),
          control(), [ tools ]( const QJsonObject &arguments, const McpServer::Reply &reply ) {
              auto &c = tools->c;
              if ( arguments.value( "off" ).toBool() ) {
                  c.shell->setZoom( false );
                  tools->announce( tr( "zoom off" ) );
                  reply( McpServer::jsonResult( QJsonObject{ { "display", tools->displayState() } } ) );
                  return;
              }
              if ( !arguments.contains( "start_s" ) || !arguments.contains( "end_s" ) ) {
                  reply( McpServer::errorResult( "Give start_s and end_s, or off: true." ) );
                  return;
              }
              const double start = arguments.value( "start_s" ).toDouble(), end = arguments.value( "end_s" ).toDouble();
              const double left = tools->triggerTime( MARGIN_LEFT ), right = tools->triggerTime( MARGIN_RIGHT );
              if ( !( end > start ) || end <= left || start >= right ) {
                  reply( McpServer::errorResult( QStringLiteral( "The window must have end_s > start_s and overlap the screen, which "
                                                                 "spans %1 s to %2 s from the trigger." )
                                                     .arg( left )
                                                     .arg( right ) ) );
                  return;
              }
              c.shell->showZoomWindow( tools->divisionAt( start ), tools->divisionAt( end ) );
              tools->announce( tr( "zoom %1 … %2" ).arg( valueToString( start, UNIT_SECONDS, 3 ), valueToString( end, UNIT_SECONDS, 3 ) ) );
              QJsonObject result{ { "display", tools->displayState() } };
              if ( start < left || end > right )
                  result[ "notes" ] = QJsonArray{ "The window was clipped to the screen." };
              reply( McpServer::jsonResult( result ) );
          } } );

    server->addTool(
        { "set_cursors", "Place the measurement cursors",
          "Put time cursors A and B and/or the two level cursors where the user should look; the plot's readout then "
          "shows the time difference, frequency and level difference. Only the given fields change.",
          schema( { { "time_visible", booleanProperty( "Show or hide the time cursors A and B." ) },
                    { "a_s", numberProperty( "Cursor A in seconds from the trigger; shows the time cursors." ) },
                    { "b_s", numberProperty( "Cursor B in seconds from the trigger; shows the time cursors." ) },
                    { "level_visible", booleanProperty( "Show or hide the level cursors." ) },
                    { "level_channel", enumProperty( "Channel the level cursors read. " + channelHelp, channels ) },
                    { "level_a_v", numberProperty( "First level cursor in volts on level_channel; shows the level cursors." ) },
                    { "level_b_v", numberProperty( "Second level cursor in volts on level_channel; shows the level cursors." ) } } ),
          control(), [ tools ]( const QJsonObject &arguments, const McpServer::Reply &reply ) {
              auto &c = tools->c;
              if ( c.view->viewMode == 2 ) {
                  reply( McpServer::errorResult( "Cursors are not available in the XY view; call set_view first." ) );
                  return;
              }
              QStringList changes;
              if ( arguments.contains( "a_s" ) || arguments.contains( "b_s" ) ) {
                  const double a = arguments.contains( "a_s" ) ? tools->divisionAt( arguments.value( "a_s" ).toDouble() ) : c.scope->getMarker( 0 );
                  const double b = arguments.contains( "b_s" ) ? tools->divisionAt( arguments.value( "b_s" ).toDouble() ) : c.scope->getMarker( 1 );
                  c.shell->setTimeMarkers( a, b );
                  changes << tr( "time cursors" );
              } else if ( arguments.contains( "time_visible" ) ) {
                  c.shell->setCursors( arguments.value( "time_visible" ).toBool() );
              }
              unsigned source = std::min( c.view->voltageCursorSource, unsigned( c.scope->voltage.size() - 1 ) );
              if ( arguments.contains( "level_channel" ) ) {
                  const int ch = tools->channelIndex( arguments.value( "level_channel" ) );
                  if ( ch < 0 ) {
                      reply( McpServer::errorResult( "Unknown level_channel." ) );
                      return;
                  }
                  source = unsigned( ch );
              }
              const auto &channel = c.scope->voltage[ source ];
              auto toDivision = [ &c, source, &channel ]( double volts ) { return volts / c.scope->gain( source ) + channel.offset; };
              if ( arguments.contains( "level_a_v" ) || arguments.contains( "level_b_v" ) || arguments.contains( "level_channel" ) ) {
                  const double a = arguments.contains( "level_a_v" ) ? toDivision( arguments.value( "level_a_v" ).toDouble() ) : c.view->voltageCursor[ 0 ];
                  const double b = arguments.contains( "level_b_v" ) ? toDivision( arguments.value( "level_b_v" ).toDouble() ) : c.view->voltageCursor[ 1 ];
                  c.shell->setLevelMarkers( source, a, b );
                  changes << tr( "level cursors on %1" ).arg( channel.name );
              } else if ( arguments.contains( "level_visible" ) ) {
                  c.shell->setVoltageCursors( arguments.value( "level_visible" ).toBool() );
              }
              if ( !changes.isEmpty() )
                  tools->announce( changes.join( ", " ) );
              reply( McpServer::jsonResult( QJsonObject{ { "cursors", tools->cursorState() } } ) );
          } } );

    server->addTool(
        { "set_display", "Change display options",
          "Grid, phosphor persistence (older traces fade out) and the histogram beside the time view. Only the given "
          "fields change.",
          schema( { { "grid", booleanProperty( "Show the graticule." ) },
                    { "phosphor", booleanProperty( "Keep fading copies of earlier traces, to reveal jitter and rare events." ) },
                    { "histogram", booleanProperty( "Show the voltage histogram beside the time view." ) } } ),
          control(), [ tools ]( const QJsonObject &arguments, const McpServer::Reply &reply ) {
              auto &c = tools->c;
              QStringList changes;
              if ( arguments.contains( "grid" ) ) {
                  c.view->gridVisible = arguments.value( "grid" ).toBool();
                  changes << ( c.view->gridVisible ? tr( "grid on" ) : tr( "grid off" ) );
              }
              if ( arguments.contains( "phosphor" ) ) {
                  c.view->digitalPhosphor = arguments.value( "phosphor" ).toBool();
                  changes << ( c.view->digitalPhosphor ? tr( "phosphor on" ) : tr( "phosphor off" ) );
              }
              if ( arguments.contains( "histogram" ) ) {
                  c.scope->histogram = arguments.value( "histogram" ).toBool();
                  changes << ( c.scope->histogram ? tr( "histogram on" ) : tr( "histogram off" ) );
              }
              c.shell->refreshDisplay();
              if ( !changes.isEmpty() )
                  tools->announce( changes.join( ", " ) );
              reply( McpServer::jsonResult( QJsonObject{ { "display", tools->displayState() } } ) );
          } } );
}
