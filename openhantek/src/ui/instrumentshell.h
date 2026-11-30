// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QElapsedTimer>
#include <QList>
#include <QWidget>
#include <memory>

#include "hantekprotocol/types.h"

class Inspector;
class MeasurementPanel;
class QAction;
class QTimer;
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

class InstrumentShell : public QWidget {
    Q_OBJECT

  public:
    InstrumentShell( DsoSettingsScope *scope, DsoSettingsView *view, const Dso::ControlSpecification *spec,
                     const QString &deviceName, bool demoMode, QWidget *parent = nullptr );

    Inspector *inspectorPanel() const { return inspector; }
    ScopeCanvas *canvas() const { return scopeCanvas; }
    MeasurementPanel *measurementPanel() const { return measurements; }
    void setExportMenu( QMenu *menu );
    void addStatusWidget( QWidget *widget );
    void setDocumentName( const QString &name );

  public slots:
    void showNew( std::shared_ptr< PPresult > analysedData );
    void setSampling( bool running );
    void setTimebase( double timebase );
    void setSamplerate( double samplerate );
    void updateChannelChrome();
    void setDarkMode( bool dark );
    void setCursors( bool visible );
    void setVoltageCursors( bool visible );
    void setViewMode( int mode );
    void stepTimebase( int direction );
    void syncSettings();
    void showMessage( const QString &text, int timeoutMs = 0 );
    void setConnected( bool connected, const QString &message = QString() );

  signals:
    void runStopRequested();
    void singleRequested();
    void autoSetupRequested();
    void viewModeChanged( int mode );
    void cursorsToggled( bool enabled );
    void timebaseSelected( double timebase );
    void triggerCentered();
    void settingsRequested();

  private:
    void toggleInspector();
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
    QToolButton *levelRail = nullptr;
    QAction *timeCursorAction = nullptr;
    QAction *levelCursorAction = nullptr;
    QList< QAction * > cursorSourceActions;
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
    QLabel *statusConnection = nullptr;
    QLabel *statusMessage = nullptr;
    QLabel *documentName = nullptr;
    QWidget *statusExtras = nullptr;
    QTimer *messageTimer = nullptr;
    bool demo = false;
    QWidget *legendRow = nullptr;
    QElapsedTimer readoutClock;
};
