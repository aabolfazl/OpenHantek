// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QString>
#include <QStringList>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

#include "utils/printutils.h"

namespace Measurements {

enum class Kind : int {
    Frequency,
    Period,
    PeakPeak,
    Maximum,
    Minimum,
    Mean,
    Rms,
    AcRms,
    CycleMean,
    CycleRms,
    Amplitude,
    Top,
    Base,
    PositiveWidth,
    NegativeWidth,
    DutyCycle,
    RiseTime,
    FallTime,
    Overshoot,
    Count_
};
constexpr int KindCount = int( Kind::Count_ );

enum class Quantity { Voltage, Time, Frequency, Percent };

QString key( Kind kind );
QString label( Kind kind );
QString description( Kind kind );
Quantity quantity( Kind kind );
Kind fromKey( const QString &key );
QStringList defaultKeys();
QString format( Kind kind, double value, Unit voltageUnit = UNIT_VOLTS );

struct Values {
    Values() { value.fill( std::numeric_limits< double >::quiet_NaN() ); }
    double operator[]( Kind kind ) const { return value[ size_t( kind ) ]; }
    double &operator[]( Kind kind ) { return value[ size_t( kind ) ]; }
    std::array< double, KindCount > value;
};

Values measure( const std::vector< double > &samples, size_t begin, size_t end, double interval, double fallbackFrequency = 0 );

struct Statistic {
    unsigned count = 0;
    double mean = 0;
    double m2 = 0;
    double minimum = std::numeric_limits< double >::infinity();
    double maximum = -std::numeric_limits< double >::infinity();
    void add( double value );
    double deviation() const { return count > 1 ? std::sqrt( m2 / ( count - 1 ) ) : 0.0; }
    void reset() { *this = Statistic(); }
};

double sampleIndexAt( int triggeredPosition, double triggerPosition, double timebase, double interval, double division );

double valueAt( const std::vector< double > &samples, double index );

struct SpectrumPeak {
    double frequency = 0;
    double level = 0;
};

std::vector< SpectrumPeak > spectrumPeaks( const std::vector< double > &spectrum, double binWidth, double maxFrequency,
                                           int count, size_t firstBin = 3, size_t minimumSeparation = 4 );

}
