// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QList>
#include <QWidget>

#include "hantekdso/enums.h"
#include "hantekdso/mathmodes.h"
#include "hantekprotocol/types.h"
#include "post/analysissettings.h"

class QBoxLayout;
class QCheckBox;
class QComboBox;
class QLabel;
class QSlider;
class QToolButton;
class QVBoxLayout;
class Segmented;
class AnimatedReveal;

struct DsoSettingsScope;
struct DsoSettingsView;
namespace Dso {
struct ControlSpecification;
}

class InspectorSection : public QWidget {
    Q_OBJECT

  public:
    InspectorSection( const QString &title, QWidget *trailing = nullptr, QWidget *parent = nullptr );

    QVBoxLayout *body() const { return bodyLayout; }

    void addRow( QWidget *row );
    void addLabelledRow( const QString &label, QWidget *control );

  private:
    QVBoxLayout *bodyLayout;
};


class Inspector : public QWidget {
    Q_OBJECT

  public:
    Inspector( DsoSettingsScope *scope, const Dso::ControlSpecification *spec, DsoSettingsView *view, QWidget *parent = nullptr );

    void loadSettings();
    void refreshTheme();
    void updateTriggerLevel();
    void setSampling( bool running );

    void setChannelUsed( ChannelID channel, bool used );
    void setGain( ChannelID channel, unsigned gainStepIndex );
    void setCoupling( ChannelID channel, unsigned couplingIndex );
    void setProbeAttn( ChannelID channel, double attenuation );
    void setInverted( ChannelID channel, bool inverted );
    void setMathMode( unsigned mathModeIndex );
    void setTriggerMode( Dso::TriggerMode mode );
    void setTriggerSlope( Dso::Slope slope );
    void setTriggerSource( int source );
    void setSamplerate( double samplerate );
    void setTimebase( double timebase );
    void stepGain( ChannelID channel, int direction );
    void setSamplerateSteps( const QList< double > &steps );
    void setWindowFunction( Dso::WindowFunction window );
    void setViewMode( int mode );

    bool applyChannelEnabled( ChannelID channel, bool enabled );
    double applyGain( ChannelID channel, double voltsPerDiv );
    bool applyProbe( ChannelID channel, double attenuation );
    bool applyCoupling( ChannelID channel, Dso::Coupling coupling );
    bool applyInverted( ChannelID channel, bool inverted );
    bool applyMathMode( const QString &operation );
    double applyTimebase( double secondsPerDiv );
    bool applyTriggerMode( Dso::TriggerMode mode );
    void applyTriggerSlope( Dso::Slope slope );
    bool applyTriggerSource( int source );
    void applyTriggerLevel( double volts );
    void applyTriggerFilter( int smooth );
    QStringList couplingNames( ChannelID channel ) const;
    QStringList mathOperationNames() const;
    QWidget *takeTriggerSection();

  public slots:
    void timebaseChanged( double timebase );

  signals:
    void usedChannelChanged( ChannelID channel, unsigned used );
    void gainChanged( ChannelID channel, double gain );
    void probeAttnChanged( ChannelID channel, double probeAttn );
    void couplingChanged( ChannelID channel, Dso::Coupling coupling );
    void invertedChanged( ChannelID channel, bool inverted );
    void mathModeChanged( Dso::MathMode mode );
    void triggerModeChanged( Dso::TriggerMode mode );
    void triggerSlopeChanged( Dso::Slope slope );
    void triggerSourceChanged( int source );
    void triggerSmoothChanged( int smooth );
    void calfreqChanged( double frequency );
    void samplerateChanged( double samplerate );
    void timebaseSelected( double timebase );
    void triggerLevelChanged( ChannelID channel, double level );
    void traceIntensityChanged( int value );
    void gridIntensityChanged( int value );
    void demoWaveformChanged( int value );
    void interpolationChanged();
    void spectrumDisplayChanged();
    void windowFunctionChanged( Dso::WindowFunction window );
    void closeRequested();

  private:
    struct ChannelRow {
        QCheckBox *toggle = nullptr;
        QComboBox *scale = nullptr;
        QComboBox *misc = nullptr;
        QComboBox *probe = nullptr;
        QToolButton *invert = nullptr;
        QWidget *scaleRow = nullptr;
        QWidget *secondRow = nullptr;
        QLabel *tag = nullptr;
    };

    QWidget *buildChannelCard( ChannelID channel );
    InspectorSection *buildVertical();
    InspectorSection *buildTrigger();
    InspectorSection *buildAcquisition();
    InspectorSection *buildSpectrum();
    InspectorSection *buildDisplay();
    void refreshSpectrumControls( double samplerate = 0 );
    void rebuildTriggerModes( size_t count );
    void refreshGainStrings( ChannelID channel );

    DsoSettingsScope *scope;
    const Dso::ControlSpecification *spec;
    DsoSettingsView *view;

    QVBoxLayout *columnLayout = nullptr;
    QList< ChannelRow > channelRows;

    Segmented *triggerMode = nullptr;
    Segmented *triggerEdge = nullptr;
    Segmented *triggerFilter = nullptr;
    QComboBox *triggerSource = nullptr;
    QComboBox *calibrationOutput = nullptr;
    QSlider *traceIntensity = nullptr;
    QSlider *gridIntensity = nullptr;
    InspectorSection *spectrumSection = nullptr;
    QComboBox *spectrumSpan = nullptr;
    QComboBox *spectrumScale = nullptr;
    QComboBox *spectrumTop = nullptr;
    QComboBox *windowFunction = nullptr;
    QToolButton *spectrumPeaks = nullptr;
    QSlider *triggerLevel = nullptr;
    QLabel *triggerLevelValue = nullptr;
    QComboBox *sampleRate = nullptr;
    QComboBox *timebase = nullptr;
    QComboBox *interpolation = nullptr;
    size_t visibleTriggerModes = 0;
    QList< Dso::TriggerMode > offeredModes;
    InspectorSection *triggerSection = nullptr;
};
