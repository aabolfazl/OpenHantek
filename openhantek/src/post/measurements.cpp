// SPDX-License-Identifier: GPL-2.0-or-later

#include "measurements.h"

#include <QCoreApplication>
#include <algorithm>

#include "viewconstants.h"

namespace Measurements {

namespace {

struct Definition {
    const char *key;
    const char *label;
    const char *description;
    Quantity quantity;
};

const Definition definitions[ KindCount ] = {
    { "frequency", QT_TRANSLATE_NOOP( "Measurements", "Frequency" ),
      QT_TRANSLATE_NOOP( "Measurements", "Reciprocal of the period" ), Quantity::Frequency },
    { "period", QT_TRANSLATE_NOOP( "Measurements", "Period" ),
      QT_TRANSLATE_NOOP( "Measurements", "Mean time between rising 50 % crossings" ), Quantity::Time },
    { "peakPeak", QT_TRANSLATE_NOOP( "Measurements", "Peak–peak" ),
      QT_TRANSLATE_NOOP( "Measurements", "Maximum minus minimum" ), Quantity::Voltage },
    { "maximum", QT_TRANSLATE_NOOP( "Measurements", "Maximum" ), QT_TRANSLATE_NOOP( "Measurements", "Highest sample" ),
      Quantity::Voltage },
    { "minimum", QT_TRANSLATE_NOOP( "Measurements", "Minimum" ), QT_TRANSLATE_NOOP( "Measurements", "Lowest sample" ),
      Quantity::Voltage },
    { "mean", QT_TRANSLATE_NOOP( "Measurements", "Mean" ),
      QT_TRANSLATE_NOOP( "Measurements", "Arithmetic mean (DC component)" ), Quantity::Voltage },
    { "rms", QT_TRANSLATE_NOOP( "Measurements", "RMS" ), QT_TRANSLATE_NOOP( "Measurements", "True RMS, DC included" ),
      Quantity::Voltage },
    { "acRms", QT_TRANSLATE_NOOP( "Measurements", "AC RMS" ),
      QT_TRANSLATE_NOOP( "Measurements", "RMS with the mean removed" ), Quantity::Voltage },
    { "cycleMean", QT_TRANSLATE_NOOP( "Measurements", "Cycle mean" ),
      QT_TRANSLATE_NOOP( "Measurements", "Mean over whole periods only, unbiased by a partial cycle" ), Quantity::Voltage },
    { "cycleRms", QT_TRANSLATE_NOOP( "Measurements", "Cycle RMS" ),
      QT_TRANSLATE_NOOP( "Measurements", "True RMS over whole periods only" ), Quantity::Voltage },
    { "amplitude", QT_TRANSLATE_NOOP( "Measurements", "Amplitude" ), QT_TRANSLATE_NOOP( "Measurements", "Top minus base" ),
      Quantity::Voltage },
    { "top", QT_TRANSLATE_NOOP( "Measurements", "Top" ),
      QT_TRANSLATE_NOOP( "Measurements", "Most common high level; the maximum when there is no flat top" ),
      Quantity::Voltage },
    { "base", QT_TRANSLATE_NOOP( "Measurements", "Base" ),
      QT_TRANSLATE_NOOP( "Measurements", "Most common low level; the minimum when there is no flat base" ),
      Quantity::Voltage },
    { "positiveWidth", QT_TRANSLATE_NOOP( "Measurements", "+Width" ),
      QT_TRANSLATE_NOOP( "Measurements", "Mean time from a rising to the next falling 50 % crossing" ), Quantity::Time },
    { "negativeWidth", QT_TRANSLATE_NOOP( "Measurements", "−Width" ),
      QT_TRANSLATE_NOOP( "Measurements", "Mean time from a falling to the next rising 50 % crossing" ), Quantity::Time },
    { "dutyCycle", QT_TRANSLATE_NOOP( "Measurements", "Duty" ),
      QT_TRANSLATE_NOOP( "Measurements", "Positive width as a share of the period" ), Quantity::Percent },
    { "riseTime", QT_TRANSLATE_NOOP( "Measurements", "Rise time" ),
      QT_TRANSLATE_NOOP( "Measurements", "Mean 10 % to 90 % time of the rising edges" ), Quantity::Time },
    { "fallTime", QT_TRANSLATE_NOOP( "Measurements", "Fall time" ),
      QT_TRANSLATE_NOOP( "Measurements", "Mean 90 % to 10 % time of the falling edges" ), Quantity::Time },
    { "overshoot", QT_TRANSLATE_NOOP( "Measurements", "Overshoot" ),
      QT_TRANSLATE_NOOP( "Measurements", "Maximum above top, as a share of the amplitude" ), Quantity::Percent },
};

constexpr double NaN = std::numeric_limits< double >::quiet_NaN();

double crossing( const std::vector< double > &s, long from, long to, double level, bool upward ) {
    for ( long k = std::max( from + 1, 1L ); k <= to; ++k ) {
        const double a = s[ size_t( k - 1 ) ], b = s[ size_t( k ) ];
        if ( upward ? ( a <= level && b > level ) : ( a >= level && b < level ) )
            return double( k - 1 ) + ( level - a ) / ( b - a );
    }
    return NaN;
}

double meanOf( double sum, unsigned count ) { return count ? sum / count : NaN; }

}


QString key( Kind kind ) { return QString::fromLatin1( definitions[ int( kind ) ].key ); }
QString label( Kind kind ) { return QCoreApplication::translate( "Measurements", definitions[ int( kind ) ].label ); }
QString description( Kind kind ) {
    return QCoreApplication::translate( "Measurements", definitions[ int( kind ) ].description );
}
Quantity quantity( Kind kind ) { return definitions[ int( kind ) ].quantity; }


Kind fromKey( const QString &text ) {
    for ( int i = 0; i < KindCount; ++i )
        if ( text == QLatin1String( definitions[ i ].key ) )
            return Kind( i );
    return Kind::Count_;
}


QStringList defaultKeys() {
    return { key( Kind::Frequency ), key( Kind::PeakPeak ), key( Kind::Rms ),
             key( Kind::Mean ),      key( Kind::Period ),   key( Kind::DutyCycle ) };
}


QString format( Kind kind, double value, Unit voltageUnit ) {
    if ( !std::isfinite( value ) )
        return QStringLiteral( "—" );
    const double rounded = QString::number( value, 'g', 4 ).toDouble();
    switch ( quantity( kind ) ) {
    case Quantity::Voltage:
        return valueToString( std::abs( value ) < 1e-9 ? 0.0 : rounded, voltageUnit, 4 );
    case Quantity::Time:
        return valueToString( rounded, UNIT_SECONDS, 4 );
    case Quantity::Frequency:
        return valueToString( rounded, UNIT_HERTZ, 4 );
    case Quantity::Percent:
        return QString::number( value, 'f', 2 ) + QStringLiteral( " %" );
    }
    return QString();
}


Values measure( const std::vector< double > &s, size_t begin, size_t end, double interval, double fallbackFrequency ) {
    Values out;
    end = std::min( end, s.size() );
    if ( begin >= end || end - begin < 2 || !( interval > 0 ) )
        return out;

    double minimum = s[ begin ], maximum = s[ begin ], sum = 0, sumSquares = 0;
    for ( size_t i = begin; i < end; ++i ) {
        const double v = s[ i ];
        minimum = std::min( minimum, v );
        maximum = std::max( maximum, v );
        sum += v;
        sumSquares += v * v;
    }
    const double n = double( end - begin );
    const double mean = sum / n;
    out[ Kind::Maximum ] = maximum;
    out[ Kind::Minimum ] = minimum;
    out[ Kind::PeakPeak ] = maximum - minimum;
    out[ Kind::Mean ] = mean;
    out[ Kind::Rms ] = std::sqrt( sumSquares / n );
    out[ Kind::AcRms ] = std::sqrt( std::max( 0.0, sumSquares / n - mean * mean ) );

    const double span = maximum - minimum;
    if ( !( span > 1e-12 * std::max( 1.0, std::abs( maximum ) ) ) ) {
        out[ Kind::Top ] = out[ Kind::Base ] = mean;
        out[ Kind::Amplitude ] = 0;
        if ( fallbackFrequency > 0 ) {
            out[ Kind::Frequency ] = fallbackFrequency;
            out[ Kind::Period ] = 1 / fallbackFrequency;
        }
        return out;
    }

    constexpr int BINS = 100;
    std::array< unsigned, BINS > hist{};
    std::array< double, BINS > binSum{};
    for ( size_t i = begin; i < end; ++i ) {
        const int b = std::min( BINS - 1, int( ( s[ i ] - minimum ) / span * BINS ) );
        ++hist[ size_t( b ) ];
        binSum[ size_t( b ) ] += s[ i ];
    }
    auto level = [ & ]( int from, int to, double fallback ) {
        unsigned total = 0, best = 0;
        int bestBin = from;
        for ( int b = from; b < to; ++b ) {
            total += hist[ size_t( b ) ];
            if ( hist[ size_t( b ) ] > best ) {
                best = hist[ size_t( b ) ];
                bestBin = b;
            }
        }
        return ( total && best >= 0.05 * total ) ? binSum[ size_t( bestBin ) ] / best : fallback;
    };
    const double base = level( 0, BINS / 2, minimum );
    const double top = level( BINS / 2, BINS, maximum );
    const double amplitude = top - base;
    out[ Kind::Top ] = top;
    out[ Kind::Base ] = base;
    out[ Kind::Amplitude ] = amplitude;
    if ( amplitude > 0 )
        out[ Kind::Overshoot ] = std::max( 0.0, ( maximum - top ) / amplitude * 100 );

    std::vector< double > rising, falling;
    double riseSum = 0, fallSum = 0;
    unsigned riseCount = 0, fallCount = 0;
    if ( amplitude > 0 ) {
        const double low = base + .1 * amplitude, mid = base + .5 * amplitude, high = base + .9 * amplitude;
        enum { UNKNOWN, LOW, HIGH } state = UNKNOWN;
        long lastLow = -1, lastHigh = -1;
        for ( long i = long( begin ); i < long( end ); ++i ) {
            const double v = s[ size_t( i ) ];
            if ( v < low ) {
                if ( state == HIGH ) {
                    const double t90 = crossing( s, lastHigh, i, high, false );
                    const double t50 = crossing( s, lastHigh, i, mid, false );
                    const double t10 = crossing( s, lastHigh, i, low, false );
                    if ( std::isfinite( t50 ) )
                        falling.push_back( t50 );
                    if ( std::isfinite( t90 ) && std::isfinite( t10 ) ) {
                        fallSum += t10 - t90;
                        ++fallCount;
                    }
                }
                state = LOW;
                lastLow = i;
            } else if ( v > high ) {
                if ( state == LOW ) {
                    const double t10 = crossing( s, lastLow, i, low, true );
                    const double t50 = crossing( s, lastLow, i, mid, true );
                    const double t90 = crossing( s, lastLow, i, high, true );
                    if ( std::isfinite( t50 ) )
                        rising.push_back( t50 );
                    if ( std::isfinite( t90 ) && std::isfinite( t10 ) ) {
                        riseSum += t90 - t10;
                        ++riseCount;
                    }
                }
                state = HIGH;
                lastHigh = i;
            }
        }
    }
    out[ Kind::RiseTime ] = meanOf( riseSum, riseCount ) * interval;
    out[ Kind::FallTime ] = meanOf( fallSum, fallCount ) * interval;

    double period = NaN;
    if ( rising.size() >= 2 )
        period = ( rising.back() - rising.front() ) / double( rising.size() - 1 ) * interval;
    else if ( falling.size() >= 2 )
        period = ( falling.back() - falling.front() ) / double( falling.size() - 1 ) * interval;
    else if ( fallbackFrequency > 0 )
        period = 1 / fallbackFrequency;
    if ( period > 0 ) {
        out[ Kind::Period ] = period;
        out[ Kind::Frequency ] = 1 / period;
    }
    const std::vector< double > &cycles = rising.size() >= 2 ? rising : falling;
    if ( cycles.size() >= 2 ) {
        const size_t from = size_t( std::ceil( cycles.front() ) ), to = size_t( std::ceil( cycles.back() ) );
        double cycleSum = 0, cycleSquares = 0;
        for ( size_t i = from; i < to; ++i ) {
            cycleSum += s[ i ];
            cycleSquares += s[ i ] * s[ i ];
        }
        if ( to > from ) {
            out[ Kind::CycleMean ] = cycleSum / double( to - from );
            out[ Kind::CycleRms ] = std::sqrt( cycleSquares / double( to - from ) );
        }
    }

    auto widths = [ interval ]( const std::vector< double > &from, const std::vector< double > &to ) {
        double total = 0;
        unsigned count = 0;
        size_t j = 0;
        for ( double t : from ) {
            while ( j < to.size() && to[ j ] <= t )
                ++j;
            if ( j == to.size() )
                break;
            total += to[ j ] - t;
            ++count;
        }
        return meanOf( total, count ) * interval;
    };
    out[ Kind::PositiveWidth ] = widths( rising, falling );
    out[ Kind::NegativeWidth ] = widths( falling, rising );
    if ( std::isfinite( out[ Kind::PositiveWidth ] ) && period > 0 )
        out[ Kind::DutyCycle ] = out[ Kind::PositiveWidth ] / period * 100;
    return out;
}


void Statistic::add( double value ) {
    if ( !std::isfinite( value ) )
        return;
    ++count;
    const double delta = value - mean;
    mean += delta / count;
    m2 += delta * ( value - mean );
    minimum = std::min( minimum, value );
    maximum = std::max( maximum, value );
}


double sampleIndexAt( int triggeredPosition, double triggerPosition, double timebase, double interval, double division ) {
    if ( !( interval > 0 ) )
        return NaN;
    const double perDivision = timebase / interval;
    const double first = triggeredPosition ? triggeredPosition - triggerPosition * DIVS_TIME * perDivision - 1 : 0;
    return first + ( division - MARGIN_LEFT ) * perDivision;
}


std::vector< SpectrumPeak > spectrumPeaks( const std::vector< double > &s, double binWidth, double maxFrequency, int count,
                                           size_t firstBin, size_t minimumSeparation ) {
    std::vector< SpectrumPeak > peaks;
    if ( s.size() < firstBin + 3 || !( binWidth > 0 ) || count <= 0 )
        return peaks;
    size_t last = s.size() - 2;
    if ( maxFrequency > 0 )
        last = std::min( last, size_t( maxFrequency / binWidth ) );
    std::vector< size_t > candidates;
    for ( size_t i = std::max< size_t >( firstBin, 1 ); i <= last; ++i )
        if ( s[ i ] > s[ i - 1 ] && s[ i ] > s[ i + 1 ] )
            candidates.push_back( i );
    std::sort( candidates.begin(), candidates.end(), [ &s ]( size_t a, size_t b ) { return s[ a ] > s[ b ]; } );
    std::vector< size_t > taken;
    for ( size_t bin : candidates ) {
        if ( int( taken.size() ) >= count )
            break;
        bool separate = true;
        for ( size_t other : taken )
            if ( ( bin > other ? bin - other : other - bin ) < minimumSeparation )
                separate = false;
        if ( !separate )
            continue;
        taken.push_back( bin );
        const double a = s[ bin - 1 ], b = s[ bin ], c = s[ bin + 1 ];
        const double denominator = a - 2 * b + c;
        const double delta = std::abs( denominator ) > 1e-12 ? std::clamp( .5 * ( a - c ) / denominator, -.5, .5 ) : 0.0;
        peaks.push_back( { ( double( bin ) + delta ) * binWidth, b - .25 * ( a - c ) * delta } );
    }
    return peaks;
}


double valueAt( const std::vector< double > &samples, double index ) {
    if ( samples.empty() || !std::isfinite( index ) || index < 0 || index > double( samples.size() - 1 ) )
        return NaN;
    const size_t i = size_t( index );
    if ( i + 1 >= samples.size() )
        return samples.back();
    const double f = index - double( i );
    return samples[ i ] + ( samples[ i + 1 ] - samples[ i ] ) * f;
}

}
