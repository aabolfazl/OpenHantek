// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QList>
#include <QWidget>

#include "hantekdso/enums.h"
#include "hantekdso/mathmodes.h"
#include "hantekprotocol/types.h"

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

////////////////////////////////////////////////////////////////////////////////
/// \brief One titled, optionally collapsible group inside the inspector.
class InspectorSection : public QWidget {
    Q_OBJECT

  public:
    /// \param trailing right aligned widget in the section bar, e.g. "2 channels"
    InspectorSection( const QString &title, QWidget *trailing = nullptr, QWidget *parent = nullptr );

    /// \brief The layout callers add their controls to.
    QVBoxLayout *body() const { return bodyLayout; }

    void addRow( QWidget *row );
    void addLabelledRow( const QString &label, QWidget *control );

  private:
    QVBoxLayout *bodyLayout;
};


////////////////////////////////////////////////////////////////////////////////
/// \brief The right hand "Instrument setup" panel.
///
/// This replaces the four separate dock windows with the single scrolling
/// column of the design: Vertical, Trigger, Acquisition, Display. It owns no
/// settings - it reads DsoSettingsScope and emits the same signals the docks
/// did, so the wiring in MainWindow stays the same shape.
class Inspector : public QWidget {
    Q_OBJECT

  public:
    Inspector( DsoSettingsScope *scope, const Dso::ControlSpecification *spec, DsoSettingsView *view, QWidget *parent = nullptr );

    /// \brief Push the current settings into the controls.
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

  public slots:
    /// \brief ROLL is only offered above 100 ms/div, as in the original dock.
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
    void samplerateChanged( double samplerate );
    void timebaseSelected( double timebase );
    void triggerLevelChanged( ChannelID channel, double level );
    void traceIntensityChanged( int value );
    void gridIntensityChanged( int value );
    void demoWaveformChanged( int value );
    void interpolationChanged();

  private:
    struct ChannelRow {
        QCheckBox *toggle = nullptr;
        QComboBox *scale = nullptr;
        QComboBox *misc = nullptr;     ///< coupling for real channels, operation for MATH
        QComboBox *probe = nullptr;    ///< absent for MATH
        QToolButton *invert = nullptr; ///< absent for MATH
        AnimatedReveal *reveal = nullptr;
        QWidget *scaleRow = nullptr;
        QWidget *secondRow = nullptr;
        QLabel *tag = nullptr; ///< the coloured channel chip
    };

    QWidget *buildChannelCard( ChannelID channel );
    InspectorSection *buildVertical();
    InspectorSection *buildTrigger();
    InspectorSection *buildAcquisition();
    InspectorSection *buildDisplay();
    void rebuildTriggerModes( size_t count );
    void refreshGainStrings( ChannelID channel );

    DsoSettingsScope *scope;
    const Dso::ControlSpecification *spec;
    DsoSettingsView *view;

    QVBoxLayout *columnLayout = nullptr;
    QList< ChannelRow > channelRows;

    Segmented *triggerMode = nullptr;
    Segmented *triggerEdge = nullptr;
    QComboBox *triggerSource = nullptr;
    QSlider *triggerLevel = nullptr;
    QLabel *triggerLevelValue = nullptr;
    QComboBox *sampleRate = nullptr;
    QComboBox *timebase = nullptr;
    QComboBox *interpolation = nullptr;
    size_t visibleTriggerModes = 0;
    QList< Dso::TriggerMode > offeredModes;
    QLabel *liveBadge = nullptr;
};
