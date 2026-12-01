// SPDX-License-Identifier: GPL-2.0-or-later
#include "configdialog/configdialog.h"
#include "dsosettings.h"
#include "exporting/exportcsv.h"
#include "exporting/exporterregistry.h"
#include "exporting/exportjson.h"
#include "mainwindow.h"
#include "mcp/mcpserver.h"
#include "ui/animatedreveal.h"
#include "ui/inspector.h"
#include "ui/instrumentshell.h"
#include "ui/measurementpanel.h"
#include "ui/instrumenttheme.h"
#include "ui/overviewstrip.h"
#include "ui/scopecanvas.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFrame>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QShortcut>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QTableWidget>
#include <QToolButton>
#include <QtTest>
#include <functional>

int runWorkspaceSmoke( MainWindow *window, DsoSettings *settings, ExporterRegistry *registry ) {
    auto *shell = window->findChild< InstrumentShell * >();
    auto *canvas = shell->canvas();
    auto *inspector = shell->inspectorPanel();
    auto &scope = settings->scope;
    auto &view = settings->view;
    const bool originalDark = instrumentTheme().dark;
    settings->alwaysSave = false;
    shell->measurementPanel()->setStatisticsVisible( false );
    qApp->setAttribute( Qt::AA_DontUseNativeDialogs, true );
    int failures = 0, passed = 0;
    QStringList lines;
    auto check = [ & ]( bool ok, const QString &name ) {
        lines << QString( ok ? "PASS | %1" : "FAIL | %1" ).arg( name );
        qInfo().noquote() << lines.last();
        if ( ok )
            ++passed;
        else
            ++failures;
    };
    auto wait = [ & ]( auto condition, int timeout = 3000 ) {
        QElapsedTimer timer;
        timer.start();
        while ( !condition() && timer.elapsed() < timeout )
            QTest::qWait( 20 );
        return condition();
    };
    auto button = [ & ]( const QString &text ) -> QToolButton * {
        for ( auto *b : shell->findChildren< QToolButton * >() )
            if ( b->text() == text || b->accessibleName() == text || b->toolTip() == text )
                return b;
        return nullptr;
    };
    auto combo = [ & ]( const QString &name ) -> QComboBox * {
        for ( auto *c : shell->findChildren< QComboBox * >() )
            if ( c->accessibleName() == name )
                return c;
        return nullptr;
    };
    auto toggle = [ & ]( const QString &name ) -> QCheckBox * {
        for ( auto *c : shell->findChildren< QCheckBox * >() )
            if ( c->accessibleName() == name )
                return c;
        return nullptr;
    };
    auto slider = [ & ]( const QString &name ) -> QSlider * {
        for ( auto *s : shell->findChildren< QSlider * >() )
            if ( s->accessibleName() == name )
                return s;
        return nullptr;
    };
    auto sameSamples = []( const std::shared_ptr< PPresult > &a, const std::shared_ptr< PPresult > &b ) {
        if ( !a || !b )
            return false;
        for ( unsigned ch = 0; ch < 2; ++ch )
            if ( a->data( ch )->voltage.samples != b->data( ch )->voltage.samples ||
                 a->data( ch )->voltage.interval != b->data( ch )->voltage.interval )
                return false;
        return true;
    };
    auto fresh = [ & ] {
        auto old = canvas->data();
        return wait( [ & ] { return canvas->data() && canvas->data() != old; } );
    };
    auto drag = [ & ]( QWidget *widget, QPoint from, QPoint to ) {
        QTest::mousePress( widget, Qt::LeftButton, Qt::NoModifier, from );
        QTest::mouseMove( widget, to );
        QTest::mouseRelease( widget, Qt::LeftButton, Qt::NoModifier, to );
        QTest::qWait( 30 );
    };
    check( wait( [ & ] { return bool( canvas->data() ); } ), "Live demo delivers analysed samples" );
    if ( !canvas->data() )
        return 1;
    button( "Auto" )->click();
    toggle( "Channel 1 enabled" )->setChecked( true );
    toggle( "Channel 2 enabled" )->setChecked( true );
    toggle( "Math channel" )->setChecked( false );
    combo( "Demo signal" )->setCurrentIndex( 0 );
    combo( "Trigger source" )->setCurrentIndex( 0 );
    button( "Rising" )->click();
    slider( "Trigger level" )->setValue( 0 );
    button( "Auto setup" )->click();
    fresh();
    check( std::abs( canvas->data()->data( 0 )->frequency - 1000 ) < 15, "Sine demo frequency and auto setup" );
    button( "Run or stop acquisition" )->click();
    QTest::qWait( 150 );
    const auto held = canvas->data();
    QTest::qWait( 180 );
    check( sameSamples( held, canvas->data() ) && button( "Run" ), "Stop holds the actual capture" );
    button( "Single" )->click();
    check(
        wait( [ & ] { return canvas->data()->tag != held->tag && canvas->data()->softwareTriggerTriggered && button( "Run" ); } ),
        "Single acquires one new triggered capture then stops" );
    for ( int i = 0; i < 3; ++i ) {
        const unsigned tag = canvas->data()->tag;
        button( "Single" )->click();
        check( wait( [ & ] { return canvas->data()->tag != tag && canvas->data()->softwareTriggerTriggered && button( "Run" ); } ),
               QString( "Single re-arm %1 captures a new record" ).arg( i + 1 ) );
    }
    button( "Auto" )->click();
    check( fresh(), "Auto trigger resumes acquisition" );
    for ( int ch = 0; ch < 2; ++ch ) {
        auto *enable = toggle( QString( "Channel %1 enabled" ).arg( ch + 1 ) );
        enable->click();
        check( !scope.voltage[ ch ].used && shell->findChild< QTableWidget * >()->item( ch, 1 )->text().isEmpty(),
               QString( "CH%1 off hides trace and clears measurements" ).arg( ch + 1 ) );
        enable->click();
        fresh();
        check( scope.voltage[ ch ].used && !canvas->data()->data( ch )->voltage.samples.empty(),
               QString( "CH%1 on restores data" ).arg( ch + 1 ) );
    }
    for ( int ch = 0; ch < 2; ++ch ) {
        auto *probe = combo( QString( "Channel %1 probe" ).arg( ch + 1 ) );
        probe->setCurrentIndex( 0 );
        fresh();
        double before = canvas->data()->data( ch )->vmax - canvas->data()->data( ch )->vmin;
        probe->setCurrentIndex( 1 );
        QTest::qWait( 100 );
        fresh();
        double after = canvas->data()->data( ch )->vmax - canvas->data()->data( ch )->vmin;
        check( std::abs( after / before - 10 ) < .15, QString( "CH%1 probe ×10 changes measured volts" ).arg( ch + 1 ) );
        probe->setCurrentIndex( 0 );
        fresh();
        auto *scale = combo( QString( "Channel %1 scale" ).arg( ch + 1 ) );
        int old = scale->currentIndex();
        scale->setCurrentIndex( std::min( old + 1, scale->count() - 1 ) );
        QTest::qWait( 100 );
        fresh();
        double scaled = canvas->data()->data( ch )->vmax - canvas->data()->data( ch )->vmin;
        check( std::abs( scaled - before ) < .15,
               QString( "CH%1 scale changes divisions without changing signal amplitude" ).arg( ch + 1 ) );
        scale->setCurrentIndex( old );
        fresh();
        auto *coupling = combo( QString( "Channel %1 coupling" ).arg( ch + 1 ) );
        coupling->showPopup();
        check( coupling->count() == 1 && !coupling->view()->isVisible(),
               QString( "CH%1 DC-only control has no empty popup" ).arg( ch + 1 ) );
    }
    combo( "Demo signal" )->setCurrentIndex( 2 );
    fresh();
    for ( int ch = 0; ch < 2; ++ch ) {
        auto *invert = button( QString( "Channel %1 invert" ).arg( ch + 1 ) );
        invert->setChecked( false );
        QTest::qWait( 100 );
        fresh();
        const double before = canvas->data()->data( ch )->dc;
        invert->click();
        QTest::qWait( 100 );
        fresh();
        check( before > .05 && canvas->data()->data( ch )->dc < -.05,
               QString( "CH%1 inversion changes actual pulse polarity" ).arg( ch + 1 ) );
        invert->click();
        fresh();
    }
    slider( "Trigger level" )->setValue( 0 );
    const unsigned pulseTag = canvas->data()->tag;
    button( "Single" )->click();
    check( wait( [ & ] { return canvas->data()->tag != pulseTag && canvas->data()->softwareTriggerTriggered && button( "Run" ); } ),
           "Single triggers on a pulse departing from a zero-level baseline" );
    button( "Auto" )->click();
    combo( "Demo signal" )->setCurrentIndex( 1 );
    QTest::qWait( 100 );
    fresh();
    check( canvas->data()->data( 0 )->frequency > 0 && canvas->data()->data( 1 )->frequency > 0, "Ramp and square demo captures" );
    combo( "Demo signal" )->setCurrentIndex( 0 );
    fresh();
    auto *source = combo( "Trigger source" );
    source->setCurrentIndex( 1 );
    button( "Falling" )->click();
    QTest::qWait( 100 );
    fresh();
    check( scope.trigger.source == 1 && scope.trigger.slope == Dso::Slope::Negative && canvas->data()->softwareTriggerTriggered,
           "CH2 falling-edge trigger is acquired" );
    source->setCurrentIndex( 0 );
    button( "Rising" )->click();
    slider( "Trigger level" )->setValue( 100 );
    button( "Normal" )->click();
    QTest::qWait( 250 );
    const auto waiting = canvas->data();
    QTest::qWait( 300 );
    check( sameSamples( canvas->data(), waiting ) && !canvas->data()->softwareTriggerTriggered,
           "Normal trigger waits when level is outside signal" );
    slider( "Trigger level" )->setValue( 0 );
    check( fresh(), "Normal trigger resumes at a valid level" );
    button( "Auto" )->click();
    auto *rate = combo( "Sample rate" );
    for ( double value : { 1e6, 2e6 } ) {
        int i = rate->findData( value );
        rate->setCurrentIndex( i );
        QTest::qWait( 150 );
        fresh();
        check( i >= 0 && std::abs( 1 / canvas->data()->data( 0 )->voltage.interval - value ) < 1,
               QString( "Actual sample interval at %1 MS/s" ).arg( value / 1e6 ) );
    }
    auto *timebase = combo( "Timebase" );
    timebase->setCurrentIndex( timebase->findData( .001 ) );
    fresh();
    button( "Decrease timebase" )->click();
    check( scope.horizontal.timebase == .0005 && timebase->currentData().toDouble() == .0005,
           "Timebase minus updates inspector and acquisition setting" );
    button( "Increase timebase" )->click();
    check( scope.horizontal.timebase == .001, "Timebase plus uses next 1–2–5 step" );
    toggle( "Math channel" )->click();
    auto *math = combo( "Math operation" );
    for ( int i = 0; i < math->count(); ++i ) {
        math->setCurrentIndex( i );
        QTest::qWait( 70 );
        bool received = fresh();
        const auto &m = canvas->data()->data( 2 )->voltage.samples;
        bool finite = !m.empty() && std::all_of( m.begin(), m.end(), []( double v ) { return std::isfinite( v ); } );
        check( received && finite, "Math capture: " + math->currentText() );
    }
    math->setCurrentIndex( 0 );
    QTest::qWait( 100 );
    fresh();
    const auto mathFrame = canvas->data();
    check( std::abs( mathFrame->data( 2 )->voltage.samples[ 100 ] - mathFrame->data( 0 )->voltage.samples[ 100 ] -
                     mathFrame->data( 1 )->voltage.samples[ 100 ] ) < 1e-8,
           "Math addition matches original channel samples" );
    toggle( "Math channel" )->click();
    button( "Run or stop acquisition" )->click();
    QTest::qWait( 150 );
    check( wait( [ & ] { return button( "Run" ); } ), "Stop acknowledged after math operations" );
    auto settled = canvas->data();
    QElapsedTimer stable;
    stable.start();
    check( wait( [ & ] {
               if ( !sameSamples( settled, canvas->data() ) ) {
                   settled = canvas->data();
                   stable.restart();
               }
               return stable.elapsed() > 300;
           } ),
           "Stopped capture settles after the in-flight block" );
    const auto stopped = canvas->data();
    view.zoom = false;
    view.zoomStart = -1;
    view.zoomEnd = 1;
    canvas->refreshHandles();
    auto beforeImage = canvas->grab().toImage();
    auto *overview = shell->findChild< OverviewStrip * >();
    drag( overview, QPoint( overview->width() / 2, 22 ), QPoint( overview->width() * .7, 22 ) );
    check( view.zoom && view.zoomStart > -1, "Overview drag changes the viewport" );
    check( canvas->grab().toImage() != beforeImage, "Overview drag redraws the held plot" );
    check( sameSamples( canvas->data(), stopped ), "Overview drag preserves held samples" );
    double priorWidth = view.zoomEnd - view.zoomStart;
    int right = qRound( 8.5 + ( view.zoomEnd + 5 ) / 10 * ( overview->width() - 17 ) );
    drag( overview, QPoint( right, 22 ), QPoint( right - 40, 22 ) );
    check( view.zoomEnd - view.zoomStart < priorWidth, "Overview edge changes zoom width" );
    QTest::mouseDClick( overview, Qt::LeftButton, Qt::NoModifier, QPoint( overview->width() / 2, 22 ) );
    check( !view.zoom, "Overview double-click restores full capture" );
    button( "Time cursors · C" )->setChecked( true );
    auto r = canvas->plotRect();
    scope.setMarker( 0, -1 );
    scope.setMarker( 1, 1 );
    drag( canvas, QPoint( r.left() + .4 * r.width(), r.center().y() ), QPoint( r.left() + .3 * r.width(), r.center().y() ) );
    check( std::abs( scope.getMarker( 0 ) + 2 ) < .03, "Cursor A dragging changes measured interval" );
    const double offset = scope.voltage[ 0 ].offset;
    drag( canvas, QPoint( 20, r.center().y() - offset / 8 * r.height() ), QPoint( 20, r.center().y() - r.height() / 8 ) );
    check( std::abs( scope.voltage[ 0 ].offset - 1 ) < .03, "Channel marker dragging changes vertical position" );
    for ( const QString &name : { QString( "Trace intensity" ), QString( "Grid intensity" ) } ) {
        auto *control = slider( name );
        int previous = control->value();
        beforeImage = canvas->grab().toImage();
        control->setValue( 20 );
        check( canvas->grab().toImage() != beforeImage, name + " changes rendering" );
        control->setValue( previous );
    }
    beforeImage = canvas->grab().toImage();
    button( "Grid · G" )->click();
    check( canvas->grab().toImage() != beforeImage, "Grid toggle changes plot" );
    button( "Grid · G" )->click();
    for ( int mode = 0; mode < 4; ++mode ) {
        combo( "Trace interpolation" )->setCurrentIndex( mode );
        check( sameSamples( canvas->data(), stopped ),
               QString( "Interpolation %1 leaves captured samples unchanged" ).arg( mode ) );
    }
    combo( "Trace interpolation" )->setCurrentIndex( 1 );
    auto *picker = shell->findChild< QToolButton * >( "viewPicker" );
    for ( int index : { 1, 2, 0 } ) {
        picker->menu()->actions()[ index ]->trigger();
        const QString mode = picker->text();
        QString name = "/tmp/openhantek-check-" + mode.toLower() + ".svg";
        check( canvas->exportSvg( name ), mode + " exports held vector plot" );
    }
    const auto &spectrum = stopped->data( 0 )->spectrum;
    auto peak = std::max_element( spectrum.samples.begin() + 1, spectrum.samples.end() );
    const double peakHz = ( peak - spectrum.samples.begin() ) * spectrum.interval;
    check( std::abs( peakHz - 1000 ) < spectrum.interval * 2, "FFT peak matches the 1 kHz source" );
    ExporterCSV csv;
    csv.create( registry );
    csv.samples( stopped );
    QFile csvFile( "/tmp/openhantek-check.csv" );
    check( csvFile.open( QIODevice::WriteOnly ), "Open CSV test file" );
    check( csv.writeTo( &csvFile ), "CSV writes the held capture without waiting for acquisition" );
    csvFile.close();
    ExporterJSON json;
    json.create( registry );
    json.samples( stopped );
    QFile jsonFile( "/tmp/openhantek-check.json" );
    check( jsonFile.open( QIODevice::WriteOnly ), "Open JSON test file" );
    check( json.writeTo( &jsonFile ), "JSON writes the held capture without waiting for acquisition" );
    jsonFile.close();
    check( jsonFile.open( QIODevice::ReadOnly ), "Read JSON test file" );
    QJsonParseError error;
    auto doc = QJsonDocument::fromJson( jsonFile.readAll(), &error );
    check( error.error == QJsonParseError::NoError && doc.isArray() && doc.array().size() == int( stopped->sampleCount() ),
           "JSON parses and preserves the complete sample count" );
    check( std::abs( doc.array()[ 100 ].toObject()[ scope.voltage[ 0 ].name ].toDouble() -
                     stopped->data( 0 )->voltage.samples[ 100 ] ) < 1e-8,
           "JSON voltage matches held sample" );
    for ( bool dark : { true, false } ) {
        shell->setDarkMode( dark );
        QTest::qWait( 50 );
        auto *probe = combo( "Channel 1 probe" );
        probe->showPopup();
        QTest::qWait( 50 );
        check( probe->view()->isVisible(), QString( "Probe popup opens in %1 theme" ).arg( dark ? "dark" : "light" ) );
        probe->view()->window()->grab().save( QString( "/tmp/openhantek-popup-%1.png" ).arg( dark ? "dark" : "light" ) );
        probe->hidePopup();
        auto *menu = button( "Export" )->menu();
        menu->popup( button( "Export" )->mapToGlobal( QPoint( 0, button( "Export" )->height() ) ) );
        QTest::qWait( 50 );
        check( menu->isVisible() && menu->actions().size() == 8,
               QString( "Curated export menu opens in %1 theme" ).arg( dark ? "dark" : "light" ) );
        menu->grab().save( QString( "/tmp/openhantek-export-%1.png" ).arg( dark ? "dark" : "light" ) );
        menu->hide();
        shell->showTriggerPopover();
        QTest::qWait( 50 );
        auto *popover = shell->findChild< QFrame * >( "popoverWindow" );
        check( popover && popover->isVisible() && button( "Normal" ) && popover->isAncestorOf( button( "Normal" ) ),
               QString( "Trigger popover holds the trigger controls in %1 theme" ).arg( dark ? "dark" : "light" ) );
        if ( popover ) {
            popover->grab().save( QString( "/tmp/openhantek-trigger-%1.png" ).arg( dark ? "dark" : "light" ) );
            popover->hide();
        }
        window->grab().save( QString( "/tmp/openhantek-verified-%1.png" ).arg( dark ? "dark" : "light" ) );
    }
    shell->showZoomWindow( -1.5, .5 );
    QTest::qWait( 80 );
    check( view.zoom && view.viewMode == 0, "Zoomed view renders" );
    window->grab().save( "/tmp/openhantek-verified-zoom.png" );
    shell->setZoom( false );
    shell->setViewMode( 1 );
    QTest::qWait( 80 );
    window->grab().save( "/tmp/openhantek-verified-spectrum.png" );
    shell->setViewMode( 0 );
    auto saveAction = [ & ]( QAction *action, const QString &path ) {
        QFile::remove( path );
        bool dialogSeen = false;
        QTimer poll;
        poll.setInterval( 30 );
        QObject::connect( &poll, &QTimer::timeout, [ & ] {
            if ( auto *dialog = qobject_cast< QFileDialog * >( QApplication::activeModalWidget() ) ) {
                dialogSeen = true;
                dialog->setOption( QFileDialog::DontConfirmOverwrite, true );
                dialog->setDirectory( QFileInfo( path ).absolutePath() );
                dialog->selectFile( QFileInfo( path ).fileName() );
                if ( auto *edit = dialog->findChild< QLineEdit * >( "fileNameEdit" ) )
                    edit->setText( QFileInfo( path ).fileName() );
                QMetaObject::invokeMethod( dialog, "accept", Qt::QueuedConnection );
            }
        } );
        poll.start();
        QTimer watchdog;
        watchdog.start( 3000 );
        QObject::connect( &watchdog, &QTimer::timeout, [ & ] {
            if ( auto *dialog = qobject_cast< QDialog * >( QApplication::activeModalWidget() ) )
                dialog->reject();
        } );
        action->trigger();
        wait( [ & ] { return dialogSeen && QFileInfo( path ).size() > 0; }, 3500 );
        check( dialogSeen && QFileInfo( path ).size() > 0, "Export menu saves " + path );
    };
    auto *menu = button( "Export" )->menu();
    saveAction( menu->actions()[ 1 ], "/tmp/openhantek-menu-plot.png" );
    saveAction( menu->actions()[ 2 ], "/tmp/openhantek-menu-window.png" );
    saveAction( menu->actions()[ 4 ], "/tmp/openhantek-menu.csv" );
    saveAction( menu->actions()[ 5 ], "/tmp/openhantek-menu.json" );
    auto cancelModal = [ & ]( auto action, const QString &name ) {
        bool seen = false;
        QTimer timer;
        timer.setInterval( 50 );
        QObject::connect( &timer, &QTimer::timeout, [ & ] {
            if ( auto *d = qobject_cast< QDialog * >( QApplication::activeModalWidget() ) ) {
                seen = true;
                d->reject();
                timer.stop();
            }
        } );
        timer.start();
        action();
        QTest::qWait( 100 );
        check( seen, name );
    };
    cancelModal( [ & ] { menu->actions()[ 0 ]->trigger(); }, "Cancel SVG save leaves the capture intact" );
    cancelModal( [ & ] { button( "Settings" )->click(); }, "Settings opens and cancels" );
    const bool oldReduced = view.reducedMotion;
    const QVariant oldStoredMotion = QSettings().value( "view/reducedMotion" );
    const auto oldInterpolation = view.interpolation;
    const int oldScale = view.exportScaleValue;
    const auto oldWindow = settings->analysis.spectrumWindow;
    auto openSettings = [ & ]() -> DsoConfigDialog * {
        button( "Settings" )->click();
        QTest::qWait( 30 );
        return qobject_cast< DsoConfigDialog * >( QApplication::activeModalWidget() );
    };
    shell->setDarkMode( originalDark );
    QPointer< DsoConfigDialog > preferences = openSettings();
    check( preferences, "Redesigned settings opens" );
    if ( preferences ) {
        check( !QPixmap( ":/images/OpenHantek.png" ).isNull() && !QPixmap( ":/config/instrument-detail.png" ).isNull(),
               "Generated settings art and launcher asset bundled" );
        auto *nav = preferences->findChild< QListWidget * >( "settingsNavigation" );
        check( nav && nav->count() == 5 && nav->item( 4 )->text() == "MCP server", "Five settings sections, MCP server last" );
        auto *light = preferences->findChild< QAbstractButton * >( "lightAppearance" );
        auto *dark = preferences->findChild< QAbstractButton * >( "darkAppearance" );
        light->setChecked( true );
        QTest::qWait( 100 );
        check( !instrumentTheme().dark, "Light appearance previews immediately, including accessibility changes" );
        preferences->grab().save( "/tmp/openhantek-settings-light.png" );
        dark->setChecked( true );
        QTest::qWait( 100 );
        check( instrumentTheme().dark, "Dark appearance previews immediately" );
        preferences->grab().save( "/tmp/openhantek-settings-dark.png" );
        for ( int page = 1; page < 5; ++page ) {
            nav->setCurrentRow( page );
            QTest::qWait( 180 );
            preferences->grab().save( QString( "/tmp/openhantek-settings-page-%1.png" ).arg( page ) );
            check( preferences->size() == QSize( 800, 640 ), QString( "Settings page %1 preserves window geometry" ).arg( page ) );
        }
        auto *mcpEnabled = preferences->findChild< QCheckBox * >( "mcpEnabled" );
        QLabel *mcpStatus = nullptr;
        for ( auto *l : preferences->findChildren< QLabel * >() )
            if ( l->accessibleName() == "MCP server status" )
                mcpStatus = l;
        check( mcpEnabled && mcpStatus && mcpEnabled->isVisible() &&
                   mcpStatus->text() == ( window->mcp()->isListening() ? "Listening" : "Off" ),
               "MCP server settings page shows the server state" );
        auto *motion = preferences->findChild< QCheckBox * >( "reduceMotion" );
        motion->setChecked( !oldReduced );
        check( view.reducedMotion == !oldReduced, "Reduce motion previews immediately" );
        preferences->reject();
        QTest::qWait( 30 );
        check( instrumentTheme().dark == originalDark && view.reducedMotion == oldReduced,
               "Cancel restores appearance and motion" );
    }
    preferences = openSettings();
    if ( preferences ) {
        auto *motion = preferences->findChild< QCheckBox * >( "reduceMotion" );
        motion->setChecked( true );
        for ( auto *c : preferences->findChildren< QComboBox * >() ) {
            if ( c->accessibleName() == "Trace interpolation" )
                c->setCurrentIndex( 2 );
            if ( c->accessibleName() == "Spectrum window" )
                c->setCurrentIndex( ( c->currentIndex() + 1 ) % c->count() );
        }
        for ( auto *spin : preferences->findChildren< QSpinBox * >() )
            if ( spin->accessibleName() == "Image scale" )
                spin->setValue( 2 );
        check( view.interpolation == oldInterpolation && view.exportScaleValue == oldScale,
               "Acquisition settings remain staged before Apply" );
        preferences->findChild< QPushButton * >( "settingsApply" )->click();
        check( view.interpolation == Dso::INTERPOLATION_STEP &&
                   combo( "Trace interpolation" )->currentData().toInt() == Dso::INTERPOLATION_STEP,
               "Apply synchronizes trace interpolation with inspector" );
        check( view.exportScaleValue == 2 && settings->analysis.spectrumWindow != oldWindow,
               "Apply updates image export and spectrum analysis" );
        check( QSettings().value( "view/reducedMotion" ).toBool(), "Motion preference persisted" );
        motion->setChecked( false );
        preferences->reject();
        QTest::qWait( 30 );
        check( view.reducedMotion, "Cancel after Apply returns to last applied state" );
    }
    view.interpolation = oldInterpolation;
    view.exportScaleValue = oldScale;
    view.reducedMotion = oldReduced;
    settings->analysis.spectrumWindow = oldWindow;
    if ( oldStoredMotion.isValid() )
        QSettings().setValue( "view/reducedMotion", oldStoredMotion );
    else
        QSettings().remove( "view/reducedMotion" );
    shell->setDarkMode( originalDark );
    shell->syncSettings();
    settings->alwaysSave = false;
    view.reducedMotion = false;
    const QRect workspaceGeometry = window->geometry();
    auto *mathDetails = shell->findChild< QWidget * >( "mathDetails" );
    auto *displaySection = combo( "Trace interpolation" );
    toggle( "Math channel" )->setChecked( true );
    QTest::qWait( 80 );
    const int plotHeight = canvas->height();
    const QRect detailsBefore( mathDetails->mapTo( window, QPoint() ), mathDetails->size() );
    const QPoint displayBefore = displaySection->mapTo( window, QPoint() );
    toggle( "Math channel" )->click();
    QTest::qWait( 80 );
    check( canvas->height() == plotHeight && QRect( mathDetails->mapTo( window, QPoint() ), mathDetails->size() ) == detailsBefore &&
               displaySection->mapTo( window, QPoint() ) == displayBefore,
           QString( "Turning math off keeps the plot and the setup panel still (plot %1 → %2 px)" )
               .arg( plotHeight )
               .arg( canvas->height() ) );
    for ( int n = 0; n < 8; ++n ) {
        toggle( "Math channel" )->click();
        QTest::qWait( 25 );
    }
    toggle( "Math channel" )->setChecked( false );
    QTest::qWait( 80 );
    check( canvas->height() == plotHeight && displaySection->mapTo( window, QPoint() ) == displayBefore,
           "Rapid math toggles leave the layout where it was" );
    check( window->geometry() == workspaceGeometry && window->isEnabled() && inspector->isEnabled(),
           "Math transitions preserve window geometry and enabled controls" );
    check( scope.voltage[ 0 ].used && scope.voltage[ 1 ].used, "Math does not disable physical channels" );
    view.reducedMotion = oldReduced;

    cancelModal( [ & ] { window->findChild< QAction * >( "actionShortcuts" )->trigger(); }, "Keyboard help opens and closes" );
    window->activateWindow();
    QApplication::setActiveWindow( window );
    shell->setFocus();
    QTest::qWait( 30 );
    qInfo() << "Keyboard test focus:" << QApplication::activeWindow() << QApplication::focusWidget() << qApp->applicationState();
    bool cursors = view.cursorsVisible;
    QTest::keyClick( shell, Qt::Key_C );
    check( view.cursorsVisible != cursors, "C shortcut toggles time cursors" );
    bool visible = inspector->isVisible();
    QTest::keyClick( shell, Qt::Key_I );
    check( wait( [ & ] { return inspector->isVisible() != visible; } ), "I shortcut toggles inspector" );
    QTest::keyClick( shell, Qt::Key_I );
    wait( [ & ] { return inspector->isVisible() == visible; } );
    QTest::qWait( 220 );
    bool grid = button( "Grid · G" )->isChecked();
    QTest::keyClick( shell, Qt::Key_G );
    check( button( "Grid · G" )->isChecked() != grid, "G shortcut toggles grid" );
    QTest::keyClick( shell, Qt::Key_G );
    QSignalSpy autoRequests( shell, &InstrumentShell::autoSetupRequested );
    QTest::keyClick( shell, Qt::Key_A );
    check( autoRequests.count() == 1, "A shortcut requests auto setup" );
    QSignalSpy singleRequests( shell, &InstrumentShell::singleRequested );
    QTest::keyClick( shell, Qt::Key_S );
    check( singleRequests.count() == 1, "S shortcut requests single capture" );
    wait( [ & ] { return button( "Run" ); } );
    QTest::keyClick( shell, Qt::Key_Space );
    check( wait( [ & ] { return button( "Stop" ); } ), "Space shortcut resumes acquisition" );
    QHash< QString, QObject * > keyOwners;
    QStringList clashes;
    auto claim = [ & ]( const QKeySequence &key, QObject *owner ) {
        const QString text = key.toString();
        if ( text.isEmpty() )
            return;
        if ( keyOwners.contains( text ) && keyOwners[ text ] != owner )
            clashes << text;
        keyOwners[ text ] = owner;
    };
    for ( auto *action : window->findChildren< QAction * >() )
        for ( const auto &key : action->shortcuts() )
            claim( key, action );
    for ( auto *shortcut : window->findChildren< QShortcut * >() )
        claim( shortcut->key(), shortcut );
    check( clashes.isEmpty(), "No two commands share a keyboard shortcut " + clashes.join( ' ' ) );
    QStringList menuTitles;
    for ( auto *menuAction : window->menuBar()->actions() )
        menuTitles << menuAction->text().remove( '&' );
    check( menuTitles == QStringList( { "File", "Export", "View", "Oscilloscope", "Help" } ),
           "Menu bar is File, Export, View, Oscilloscope, Help" );
    QStringList fixedColourIcons;
    int menuIcons = 0;
    for ( auto *menuAction : window->menuBar()->actions() )
        for ( auto *item : menuAction->menu()->actions() )
            if ( !item->icon().isNull() ) {
                ++menuIcons;
#ifdef Q_OS_MACOS
                if ( !item->icon().isMask() )
                    fixedColourIcons << item->text();
#endif
            }
    check( menuIcons >= 20 && fixedColourIcons.isEmpty(),
           QString( "%1 menu icons follow the menu's own light/dark appearance %2" ).arg( menuIcons ).arg( fixedColourIcons.join( ", " ) ) );
    auto *gridAction = window->findChild< QAction * >( "actionGrid" );
    shell->setGridVisible( false );
    check( gridAction && !gridAction->isChecked(), "Grid menu item follows the rail" );
    gridAction->trigger();
    check( gridAction->isChecked() && button( "Grid · G" )->isChecked(), "Grid menu item drives the rail" );
    auto *spectrumAction = window->findChild< QAction * >( "actionViewSpectrum" );
    spectrumAction->trigger();
    check( view.viewMode == 1 && !window->findChild< QAction * >( "actionHistogram" )->isEnabled(),
           "View menu switches to spectrum and disables histogram" );
    window->findChild< QAction * >( "actionViewScope" )->trigger();
    check( view.viewMode == 0 && window->findChild< QAction * >( "actionViewScope" )->isChecked(),
           "View menu returns to the oscilloscope" );
    shell->setCursors( !view.cursorsVisible );
    check( window->findChild< QAction * >( "actionTimeCursors" )->isChecked() == view.cursorsVisible,
           "Time cursor menu item follows the workspace" );
    shell->setCursors( !view.cursorsVisible );
    auto *panelButton = button( "Setup panel · I" );
    panelButton->click();
    check( wait( [ & ] { return !inspector->isVisible(); } ), "Inspector hides" );
    panelButton->click();
    check( wait( [ & ] { return inspector->isVisible(); } ), "Inspector restores" );
    QTest::qWait( 220 );
    window->resize( 1200, 800 );
    QTest::qWait( 50 );
    check( inspector->width() <= 320 && canvas->height() >= 260,
           QString( "Compact window retains plot and scrollable inspector (%1 px panel, %2 px plot)" )
               .arg( inspector->width() )
               .arg( canvas->height() ) );
    shell->setDarkMode( originalDark );
    lines << QString( "TOTAL | %1 passed | %2 failed" ).arg( passed ).arg( failures );
    lines << "NOT HARDWARE-VERIFIED | USB connection/reconnection, analogue coupling, calibration, physical printer output.";
    QFile report( "/tmp/openhantek-feature-checks.txt" );
    if ( report.open( QIODevice::WriteOnly ) )
        report.write( lines.join( '\n' ).toUtf8() );
    return failures ? 1 : 0;
}
