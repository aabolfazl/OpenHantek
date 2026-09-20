// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "hantekdso/enums.h"
#include <QPolygonF>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace WaveformGeometry {
// Windowed sinc is display reconstruction, never an input to measurements.
inline double sincValue( const std::vector< double > &samples, double index ) {
    const auto nearest = long( std::round( index ) );
    if ( std::abs( index - nearest ) < 1e-10 && nearest >= 0 && nearest < long( samples.size() ) )
        return samples[ size_t( nearest ) ];
    constexpr int radius = 8;
    double sum = 0, weight = 0;
    for ( long i = std::max( 0L, long( std::ceil( index - radius ) ) );
          i <= std::min( long( samples.size() ) - 1, long( std::floor( index + radius ) ) ); ++i ) {
        const double x = index - i;
        const double w = std::sin( M_PI * x ) / ( M_PI * x ) * ( .5 + .5 * std::cos( M_PI * x / radius ) );
        sum += samples[ size_t( i ) ] * w;
        weight += w;
    }
    return std::abs( weight ) > 1e-10 ? sum / weight : 0;
}

// Coordinates are original sample index and voltage, independent of the viewport.
// Dense records retain first/min/max/last in chronological order, including single-sample pulses.
inline QPolygonF trace( const std::vector< double > &samples, double first, double count, int columns,
                        Dso::InterpolationMode interpolation ) {
    QPolygonF output;
    if ( samples.empty() || count <= 0 || columns <= 0 )
        return output;
    const long begin = std::max( 0L, long( std::floor( first ) ) );
    const long end = std::min( long( samples.size() ) - 1, long( std::ceil( first + count ) ) );
    if ( begin > end )
        return output;
    if ( count > columns ) {
        long previous = -1;
        for ( int col = 0; col <= columns; ++col ) {
            const long a = std::max( begin, long( std::ceil( first + count * col / columns ) ) );
            const long b = std::min( end + 1, long( std::ceil( first + count * ( col + 1 ) / columns ) ) );
            if ( a >= b )
                continue;
            auto mm = std::minmax_element( samples.begin() + a, samples.begin() + b );
            std::array< long, 4 > indexes{ a, long( mm.first - samples.begin() ), long( mm.second - samples.begin() ), b - 1 };
            std::sort( indexes.begin(), indexes.end() );
            for ( long i : indexes )
                if ( i > previous ) {
                    output.append( QPointF( i, samples[ size_t( i ) ] ) );
                    previous = i;
                }
        }
    } else {
        const int subdivisions =
            interpolation == Dso::INTERPOLATION_SINC ? std::clamp( int( std::ceil( columns / count ) ), 2, 32 ) : 1;
        for ( long i = begin; i <= end; ++i ) {
            if ( interpolation == Dso::INTERPOLATION_STEP && i > begin )
                output.append( QPointF( i, samples[ size_t( i - 1 ) ] ) );
            output.append( QPointF( i, samples[ size_t( i ) ] ) );
            if ( i < end )
                for ( int sub = 1; sub < subdivisions; ++sub ) {
                    const double x = i + double( sub ) / subdivisions;
                    output.append( QPointF( x, sincValue( samples, x ) ) );
                }
        }
    }
    return output;
}
} // namespace WaveformGeometry
