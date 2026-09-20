// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QElapsedTimer>
#include <QList>
#include <QWidget>
#include <memory>

#include "hantekprotocol/types.h"

class Inspector;
class MeasurementPanel;
class OverviewStrip;
class PPresult;
class QLabel;
class QMenu;
class QToolButton;
class ScopeCanvas;
class Segmented;
class AnimatedReveal;

struct DsoSettingsScope;
struct DsoSettingsView;
namespace Dso {
struct ControlSpecification;
}

////////////////////////////////////////////////////////////////////////////////
/// \brief The whole instrument workspace, from title bar to status strip.
///
/// Laid out as in the design: a title bar, a tool bar, a narrow icon rail down
/// the left, the plot column in the middle, the inspector on the right and a
/// status strip along the bottom. It is a plain QWidget rather than a
/// QMainWindow arrangement - none of these regions is a dock, and none of them
/// is meant to be torn off.
class InstrumentShell : public QWidget {
    Q_OBJECT

  public:
    InstrumentShell( DsoSettingsScope *scope, DsoSettingsView *view, const Dso::ControlSpecification *spec,
                     const QString &deviceName, bool demoMode, QWidget *parent = nullptr );

    Inspector *inspectorPanel() const { return inspector; }
    ScopeCanvas *canvas() const { return scopeCanvas; }
    void setExportMenu( QMenu *menu );

  public slots:
    void showNew( std::shared_ptr< PPresult > analysedData );
    /// \brief Reflect whether acquisition is running.
    void setSampling( bool running );
    void setTimebase( double timebase );
    void setSamplerate( double samplerate );
    void updateChannelChrome();
    void setDarkMode( bool dark );
    void setCursors( bool visible );
    void setViewMode( int mode );
    void stepTimebase( int direction );
    void syncSettings();

  signals:
    void runStopRequested();
    void singleRequested();
    void autoSetupRequested();
    void viewModeChanged( int mode ); ///< 0 oscilloscope, 1 spectrum, 2 XY
    void cursorsToggled( bool enabled );
    void timebaseSelected( double timebase );
    void triggerCentered();
    void settingsRequested();

  private:
    QWidget *buildTitleBar( const QString &deviceName, bool demoMode );
    QWidget *buildToolBar();
    QWidget *buildIconRail();
    QWidget *buildPlotHeading();
    QWidget *buildPlotFooter();
    QWidget *buildTimeControl();
    QWidget *buildStatusStrip( bool demoMode );

    DsoSettingsScope *scope;
    DsoSettingsView *view;
    const Dso::ControlSpecification *spec;

    ScopeCanvas *scopeCanvas = nullptr;
    OverviewStrip *overview = nullptr;
    MeasurementPanel *measurements = nullptr;
    Inspector *inspector = nullptr;

    bool sampling = true;
    QToolButton *exportControl = nullptr;
    QToolButton *runStopButton = nullptr;
    QToolButton *cursorButton = nullptr;
    QToolButton *cursorRail = nullptr;
    QToolButton *gridRail = nullptr;
    QToolButton *zoomRail = nullptr;
    QToolButton *traceRail = nullptr;
    AnimatedReveal *inspectorReveal = nullptr;
    AnimatedReveal *overviewReveal = nullptr;
    Segmented *viewSwitch = nullptr;
    QLabel *acquisitionState = nullptr;
    QLabel *plotInfoRate = nullptr;
    QLabel *plotInfoPoints = nullptr;
    QLabel *plotCoupling = nullptr;
    QLabel *triggerChip = nullptr;
    QLabel *timebaseValue = nullptr;
    QLabel *statusAcquiring = nullptr;
    QLabel *statusSamples = nullptr;
    QWidget *legendRow = nullptr;
    /// Wall clock since the readouts last changed; see showNew().
    QElapsedTimer readoutClock;
};
