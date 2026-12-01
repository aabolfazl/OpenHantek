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
class QFrame;
class QTimer;
class OverviewStrip;
class PPresult;
class QLabel;
class QMenu;
class QToolButton;
class ScopeCanvas;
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
    void setDeviceMenu( QMenu *menu );
    void addStatusWidget( QWidget *widget );
    void setDocumentName( const QString &name );
    bool isSampling() const { return sampling; }
    bool isConnected() const { return connected; }
    bool isDemo() const { return demo; }
    bool isClipped( ChannelID channel ) const { return clippedChannels & ( 1u << channel ); }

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
    void requestRunning( bool run );
    void requestSingle() { emit singleRequested(); }
    void requestAutoSetup() { emit autoSetupRequested(); }
    void setGridVisible( bool visible );
    void setZoom( bool on );
    void setInspectorVisible( bool visible );
    void showShortcuts();
    void showZoomWindow( double startDivision, double endDivision );
    void setTimeMarkers( double a, double b );
    void setLevelMarkers( unsigned source, double a, double b );
    void refreshDisplay();
    void showTriggerPopover();

  signals:
    void runStopRequested();
    void singleRequested();
    void autoSetupRequested();
    void viewModeChanged( int mode );
    void cursorsToggled( bool enabled );
    void voltageCursorsToggled( bool enabled );
    void zoomToggled( bool enabled );
    void gridToggled( bool visible );
    void inspectorToggled( bool visible );
    void darkModeChanged( bool dark );
    void displayOptionsChanged();
    void timebaseSelected( double timebase );
    void triggerCentered();
    void settingsRequested();

  protected:
    bool eventFilter( QObject *watched, QEvent *event ) override;

  private:
    void toggleInspector();
    QWidget *buildHeader( const QString &deviceName, bool demoMode );
    QWidget *buildLegendRow();
    void buildDock();
    void buildTriggerPopover();
    void placeOverlays();
    void updateTriggerSummary();
    void refreshGlyphs();
    void showRunState( const QString &text, const char *state );

    DsoSettingsScope *scope;
    DsoSettingsView *view;
    const Dso::ControlSpecification *spec;

    ScopeCanvas *scopeCanvas = nullptr;
    OverviewStrip *overview = nullptr;
    MeasurementPanel *measurements = nullptr;
    Inspector *inspector = nullptr;

    bool sampling = true;
    bool connected = true;
    bool demo = false;
    int shownView = 0;
    unsigned clippedChannels = 0;

    QWidget *stage = nullptr;
    QToolButton *viewPicker = nullptr;
    QList< QAction * > viewActions;
    QLabel *documentName = nullptr;
    QLabel *connectionState = nullptr;
    QLabel *runState = nullptr;
    QLabel *rateInfo = nullptr;
    QLabel *pointsInfo = nullptr;
    QWidget *headerExtras = nullptr;
    QToolButton *deviceButton = nullptr;
    QToolButton *exportControl = nullptr;
    QToolButton *inspectorButton = nullptr;

    QWidget *legendRow = nullptr;
    QToolButton *cursorRail = nullptr;
    QToolButton *levelRail = nullptr;
    QToolButton *zoomRail = nullptr;
    QToolButton *gridRail = nullptr;
    QList< QAction * > cursorSourceActions;

    QFrame *dock = nullptr;
    QToolButton *runStopButton = nullptr;
    QLabel *timebaseValue = nullptr;
    QToolButton *triggerChip = nullptr;
    QLabel *triggerSource = nullptr;
    QLabel *triggerEdge = nullptr;
    QLabel *triggerLevel = nullptr;
    QLabel *triggerMode = nullptr;
    QFrame *triggerPopover = nullptr;
    QLabel *triggerPosition = nullptr;

    QLabel *toast = nullptr;
    QTimer *messageTimer = nullptr;
    AnimatedReveal *inspectorReveal = nullptr;
    AnimatedReveal *overviewReveal = nullptr;
    QElapsedTimer readoutClock;
};
