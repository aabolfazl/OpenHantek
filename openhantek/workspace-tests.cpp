// SPDX-License-Identifier: GPL-2.0-or-later
#include "hantekdso/controlspecification.h"
#include "hantekdso/triggering.h"
#include "post/ppresult.h"
#include "scopesettings.h"
#include "ui/animatedreveal.h"
#include "ui/inspector.h"
#include "ui/instrumentshell.h"
#include "ui/instrumenttheme.h"
#include "ui/instrumentwidgets.h"
#include "ui/measurementpanel.h"
#include "ui/overviewstrip.h"
#include "ui/scopecanvas.h"
#include "ui/waveformgeometry.h"
#include "viewsettings.h"
#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QMenu>
#include <QSlider>
#include <QTableWidget>
#include <QTemporaryFile>
#include <QToolButton>
#include <QVBoxLayout>
#include <QXmlStreamReader>
#include <QtTest>
#include <cmath>

class WorkspaceTests : public QObject {
    Q_OBJECT
    DsoSettingsScope scope;
    DsoSettingsView view;
    std::shared_ptr< PPresult > signal( double secondFrequency = 1000 ) {
        auto result = std::make_shared< PPresult >( 3 );
        for ( unsigned ch = 0; ch < 2; ++ch ) {
            auto *d = result->modifiableData( ch );
            d->voltage.interval = 1e-6;
            d->frequency = ch ? secondFrequency : 1000;
            d->vmin = -1;
            d->vmax = 1;
            d->rms = std::sqrt( .5 );
            d->spectrum.interval = 100;
            d->spectrum.samples.assign( 501, -100 );
            d->spectrum.samples[ 10 ] = -3;
            for ( int i = 0; i < 10000; ++i )
                d->voltage.samples.push_back( std::sin( i * 1e-6 * d->frequency * 2 * M_PI - ( ch ? M_PI / 3 : 0 ) ) );
        }
        return result;
    }
    QString phase( MeasurementPanel &panel ) {
        for ( auto *label : panel.findChildren< QLabel * >() )
            if ( label->text().startsWith( "Δφ" ) )
                return label->text();
        return {};
    }
  private slots:
    void init() {
        scope = DsoSettingsScope();
        view = DsoSettingsView();
        scope.voltage.resize( 3 );
        scope.spectrum.resize( 3 );
        for ( unsigned ch = 0; ch < 3; ++ch ) {
            scope.voltage[ ch ].name = ch < 2 ? QString( "CH%1" ).arg( ch + 1 ) : "MATH";
            scope.voltage[ ch ].used = ch < 2;
            scope.voltage[ ch ].gainStepIndex = 5;
        }
        QVERIFY( applyInstrumentTheme( qApp, true ) );
    }
    void segmentedControlSupportsAccessibleStateChanges() {
        Segmented control;
        control.addSegment( "Light" );
        control.addSegment( "Dark" );
        QSignalSpy activated( &control, &Segmented::activated );
        control.setCurrentIndex( 1 );
        QCOMPARE( activated.count(), 0 );
        control.findChildren< QToolButton * >().first()->setChecked( true );
        QCOMPARE( activated.count(), 1 );
        QCOMPARE( activated.first().first().toInt(), 0 );
    }
    void triggerCrossesQuantizedPlateauWithoutFalseFlatTrigger() {
        Dso::ControlSamplerateLimits limits;
        Dso::ControlSettings controls( &limits, 2 );
        controls.trigger.source = 0;
        controls.trigger.level.resize( 3, 0 );
        controls.trigger.position = .5;
        controls.trigger.slope = Dso::Slope::Positive;
        controls.samplerate.current = 1e6;
        controls.samplerate.target.duration = .01;
        Triggering triggering( &scope, controls );
        DSOsamples samples;
        samples.data.resize( 3 );
        samples.samplerate = 1e6;
        for ( int i = 0; i < 20000; ++i )
            samples.data[ 0 ].push_back( std::round( 25 * std::sin( i * 2 * M_PI / 1000 ) ) / 25 );
        QVERIFY( triggering.searchTriggeredPosition( samples ) > 0 );
        controls.trigger.slope = Dso::Slope::Negative;
        QVERIFY( triggering.searchTriggeredPosition( samples ) > 0 );
        controls.trigger.slope = Dso::Slope::Positive;
        for ( int i = 0; i < 20000; ++i )
            samples.data[ 0 ][ i ] = i % 1000 < 200 ? 1. : 0.;
        QVERIFY( triggering.searchTriggeredPosition( samples ) > 0 );
        controls.trigger.slope = Dso::Slope::Negative;
        for ( double &sample : samples.data[ 0 ] )
            sample = -sample;
        QVERIFY( triggering.searchTriggeredPosition( samples ) > 0 );
        std::fill( samples.data[ 0 ].begin(), samples.data[ 0 ].end(), 0.0 );
        QCOMPARE( triggering.searchTriggeredPosition( samples ), 0 );
        std::fill( samples.data[ 0 ].begin(), samples.data[ 0 ].end(), 1.0 );
        QCOMPARE( triggering.searchTriggeredPosition( samples ), 0 );
    }
    void phaseRequiresMatchingFrequencies() {
        MeasurementPanel panel( &scope, &view );
        panel.showNew( signal() );
        auto reading = phase( panel );
        QVERIFY2( reading.contains( "-60.00" ), qPrintable( reading ) );
        panel.showNew( signal( 500 ) );
        QCOMPARE( phase( panel ), QString( "Δφ —" ) );
        scope.voltage[ 1 ].used = false;
        panel.showNew( signal() );
        QCOMPARE( phase( panel ), QString( "Δφ —" ) );
    }
    void mathVisibilityAndInputMask() {
        Dso::ControlSpecification spec( 2 );
        Inspector inspector( &scope, &spec, &view );
        MeasurementPanel panel( &scope, &view );
        auto *table = panel.findChild< QTableWidget * >();
        panel.channelUsedChanged();
        QVERIFY( table->isRowHidden( 2 ) );
        QCheckBox *math = nullptr;
        for ( auto *box : inspector.findChildren< QCheckBox * >() )
            if ( box->accessibleName() == "Math channel" )
                math = box;
        QVERIFY( math );
        unsigned mask = 0;
        connect( &inspector, &Inspector::usedChannelChanged, this, [ & ]( ChannelID, unsigned used ) { mask = used; } );
        math->click();
        panel.channelUsedChanged();
        QCOMPARE( mask, 3u );
        QVERIFY( scope.voltage[ 2 ].used );
        QVERIFY( !table->isRowHidden( 2 ) );
        math->click();
        panel.channelUsedChanged();
        QCOMPARE( mask, 0u );
        QVERIFY( table->isRowHidden( 2 ) );
    }
    void cursorsClampAndNotify() {
        view.cursorsVisible = true;
        scope.setMarker( 0, -1 );
        scope.setMarker( 1, 1 );
        ScopeCanvas canvas( &scope, &view );
        canvas.resize( 800, 500 );
        canvas.show();
        const auto r = canvas.plotRect();
        const QPoint from( qRound( r.left() + .4 * r.width() ), qRound( r.center().y() ) );
        QSignalSpy changed( &canvas, &ScopeCanvas::markersChanged );
        QTest::mousePress( &canvas, Qt::LeftButton, Qt::NoModifier, from );
        QTest::mouseMove( &canvas, QPoint( canvas.width() + 100, from.y() ) );
        QTest::mouseRelease( &canvas, Qt::LeftButton, Qt::NoModifier, QPoint( canvas.width() + 100, from.y() ) );
        QCOMPARE( scope.getMarker( 0 ), 5.0 );
        QVERIFY( changed.count() >= 1 );
    }
    void overviewPansClampsAndResizesWithoutMovingCursors() {
        OverviewStrip overview( &scope, &view );
        overview.resize( 1001, 33 );
        overview.show();
        scope.setMarker( 0, -2 );
        scope.setMarker( 1, 2 );
        QSignalSpy changed( &overview, &OverviewStrip::viewportChanged );
        auto drag = [ & ]( int from, int to ) {
            QTest::mousePress( &overview, Qt::LeftButton, Qt::NoModifier, QPoint( from, 22 ) );
            QTest::mouseMove( &overview, QPoint( to, 22 ) );
            QTest::mouseRelease( &overview, Qt::LeftButton, Qt::NoModifier, QPoint( to, 22 ) );
        };
        drag( 500, 700 );
        QVERIFY( view.zoom );
        QVERIFY( std::abs( view.zoomStart - 1 ) < .02 );
        QVERIFY( std::abs( view.zoomEnd - 3 ) < .02 );
        QCOMPARE( scope.getMarker( 0 ), -2. );
        QCOMPARE( scope.getMarker( 1 ), 2. );
        drag( 700, 1500 );
        QCOMPARE( view.zoomEnd, 5. );
        QCOMPARE( view.zoomStart, 3. );
        drag( 800, 1000 );
        QVERIFY( view.zoomEnd - view.zoomStart >= .0199 );
        QTest::keyClick( &overview, Qt::Key_Escape );
        QVERIFY( !view.zoom );
        QTest::keyClick( &overview, Qt::Key_Left );
        QVERIFY( view.zoom );
        QTest::mouseDClick( &overview, Qt::LeftButton, Qt::NoModifier, QPoint( 500, 20 ) );
        QVERIFY( !view.zoom );
        QVERIFY( changed.count() >= 5 );
    }
    void zoomedCursorsAndTriggerUseViewportCoordinates() {
        view.zoom = true;
        view.zoomStart = 1;
        view.zoomEnd = 3;
        view.cursorsVisible = true;
        scope.setMarker( 0, 1.5 );
        scope.setMarker( 1, 2.5 );
        ScopeCanvas canvas( &scope, &view );
        canvas.resize( 864, 500 );
        canvas.show();
        auto r = canvas.plotRect();
        QTest::mousePress( &canvas, Qt::LeftButton, Qt::NoModifier, QPoint( r.left() + r.width() * .25, r.center().y() ) );
        QTest::mouseMove( &canvas, QPoint( r.center().x(), r.center().y() ) );
        QTest::mouseRelease( &canvas, Qt::LeftButton );
        QVERIFY( std::abs( scope.getMarker( 0 ) - 2 ) < .02 );
        QCOMPARE( view.zoomStart, 1. );
        QTest::mousePress( &canvas, Qt::LeftButton, Qt::NoModifier, QPoint( r.center().x(), r.top() - 5 ) );
        QTest::mouseRelease( &canvas, Qt::LeftButton );
        QVERIFY( std::abs( scope.trigger.position - .7 ) < .002 );
    }
    void denseRenderingPreservesNarrowSpikesAndTimeOrder() {
        std::vector< double > samples( 10000, 0 );
        samples[ 321 ] = 5;
        samples[ 322 ] = -4;
        const auto saved = samples;
        auto trace = WaveformGeometry::trace( samples, 0, 9999, 200, Dso::INTERPOLATION_LINEAR );
        QVERIFY( trace.contains( QPointF( 321, 5 ) ) );
        QVERIFY( trace.contains( QPointF( 322, -4 ) ) );
        for ( int i = 1; i < trace.size(); ++i )
            QVERIFY( trace[ i ].x() > trace[ i - 1 ].x() );
        QVERIFY( trace.size() <= 4 * 201 );
        QCOMPARE( samples, saved );
    }
    void interpolationPreservesSamplesAndDC() {
        std::vector< double > dc( 32, 1.25 );
        for ( double x = 0; x < 31; x += .13 )
            QVERIFY( std::abs( WaveformGeometry::sincValue( dc, x ) - 1.25 ) < 1e-10 );
        std::vector< double > samples;
        for ( int i = 0; i < 64; ++i )
            samples.push_back( std::sin( i * M_PI / 8 ) );
        const auto original = samples;
        for ( auto method :
              { Dso::INTERPOLATION_OFF, Dso::INTERPOLATION_LINEAR, Dso::INTERPOLATION_STEP, Dso::INTERPOLATION_SINC } ) {
            auto trace = WaveformGeometry::trace( samples, 0, 63, 800, method );
            for ( int i = 0; i < 64; ++i )
                QVERIFY( trace.contains( QPointF( i, samples[ i ] ) ) );
            for ( const auto &p : trace )
                QVERIFY( std::isfinite( p.y() ) );
        }
        QVERIFY( std::abs( WaveformGeometry::sincValue( samples, 20.5 ) - std::sin( 20.5 * M_PI / 8 ) ) < .002 );
        QCOMPARE( samples, original );
    }
    void popupSelectsWithKeyboardAndSingleChoiceDoesNotOpen() {
        InstrumentComboBox box;
        box.addItems( { "1×", "10×", "100×" } );
        box.show();
        box.showPopup();
        QVERIFY( box.view()->isVisible() );
        QTest::keyClick( box.view(), Qt::Key_Down );
        QTest::keyClick( box.view(), Qt::Key_Return );
        QCOMPARE( box.currentIndex(), 1 );
        QVERIFY( !box.view()->isVisible() );
        box.clear();
        box.addItem( "DC" );
        box.showPopup();
        QVERIFY( !box.view()->isVisible() );
    }
    void inspectorControlsEmitTheSelectedValues() {
        Dso::ControlSpecification spec( 2 );
        spec.isDemoDevice = true;
        Inspector inspector( &scope, &spec, &view );
        inspector.show();
        auto combo = [ & ]( const QString &name ) -> QComboBox * {
            for ( auto *c : inspector.findChildren< QComboBox * >() )
                if ( c->accessibleName() == name )
                    return c;
            return nullptr;
        };
        QSignalSpy gain( &inspector, &Inspector::gainChanged ), probe( &inspector, &Inspector::probeAttnChanged );
        combo( "Channel 1 scale" )->setCurrentIndex( 3 );
        QCOMPARE( scope.voltage[ 0 ].gainStepIndex, 3u );
        QCOMPARE( gain.count(), 1 );
        combo( "Channel 1 probe" )->setCurrentIndex( 1 );
        QCOMPARE( scope.voltage[ 0 ].probeAttn, 10. );
        QCOMPARE( probe.count(), 1 );
        QSignalSpy source( &inspector, &Inspector::triggerSourceChanged );
        combo( "Trigger source" )->setCurrentIndex( 1 );
        QCOMPARE( scope.trigger.source, 1 );
        QCOMPARE( source.count(), 1 );
        QSignalSpy timebase( &inspector, &Inspector::timebaseSelected );
        combo( "Timebase" )->setCurrentIndex( 4 );
        QCOMPARE( timebase.first().first().toDouble(), 2e-5 );
        QSignalSpy demo( &inspector, &Inspector::demoWaveformChanged );
        combo( "Demo signal" )->setCurrentIndex( 2 );
        QCOMPARE( demo.first().first().toInt(), 2 );
        QSignalSpy interpolation( &inspector, &Inspector::interpolationChanged );
        combo( "Trace interpolation" )->setCurrentIndex( 3 );
        QCOMPARE( view.interpolation, Dso::INTERPOLATION_SINC );
        QCOMPARE( interpolation.count(), 1 );
        inspector.loadSettings();
        QCOMPARE( gain.count(), 2 );
        QCOMPARE( interpolation.count(), 1 );
    }
    void shellControlsAndOverviewAreConnected() {
        Dso::ControlSpecification spec( 2 );
        InstrumentShell shell( &scope, &view, &spec, "DEMO", true );
        shell.resize( 1200, 850 );
        shell.show();
        auto button = [ & ]( const QString &text ) -> QToolButton * {
            for ( auto *b : shell.findChildren< QToolButton * >() )
                if ( b->text() == text )
                    return b;
            return nullptr;
        };
        QSignalSpy run( &shell, &InstrumentShell::runStopRequested ), single( &shell, &InstrumentShell::singleRequested ),
            autoSetup( &shell, &InstrumentShell::autoSetupRequested );
        button( "Stop" )->click();
        QCOMPARE( run.count(), 1 );
        button( "Single" )->click();
        QCOMPARE( single.count(), 1 );
        button( "Auto setup" )->click();
        QCOMPARE( autoSetup.count(), 1 );
        shell.setSampling( false );
        QVERIFY( button( "Run" ) );
        button( "Cursors" )->click();
        QVERIFY( view.cursorsVisible );
        auto *overview = shell.findChild< OverviewStrip * >();
        QTest::mouseClick( overview, Qt::LeftButton, Qt::NoModifier, QPoint( overview->width() * .7, 22 ) );
        QVERIFY( view.zoom );
        for ( auto *b : shell.findChildren< QToolButton * >() )
            if ( b->toolTip() == "Zoom between cursors" )
                QVERIFY( b->isChecked() );
        button( "Spectrum" )->click();
        QTRY_VERIFY( !overview->isVisible() );
        QVERIFY( !button( "Cursors" )->isEnabled() );
        button( "XY" )->click();
        QTRY_VERIFY( !overview->isVisible() );
        button( "Oscilloscope" )->click();
        QVERIFY( overview->isVisible() );
        QSignalSpy timebase( &shell, &InstrumentShell::timebaseSelected );
        scope.horizontal.timebase = 1e-3;
        shell.stepTimebase( -1 );
        QCOMPARE( timebase.last().first().toDouble(), 5e-4 );
        scope.horizontal.timebase = 1e-6;
        shell.stepTimebase( -1 );
        QCOMPARE( timebase.last().first().toDouble(), 1e-6 );
    }
    void panelMotionIsContinuousAndReversible() {
        QWidget window;
        auto *layout = new QVBoxLayout( &window );
        auto *child = new QWidget();
        child->setFixedSize( 240, 100 );
        bool reduced = false;
        auto *panel = new AnimatedReveal( child, Qt::Vertical, &reduced );
        layout->addWidget( panel );
        layout->addStretch();
        window.resize( 300, 300 );
        window.show();
        QTest::qWait( 20 );
        panel->setExpanded( false );
        QCOMPARE( panel->height(), 100 );
        QVERIFY( panel->isAnimating() );
        QTest::qWait( 80 );
        QVERIFY( panel->height() > 0 && panel->height() < 100 );
        const int middle = panel->height();
        panel->setExpanded( true );
        QCOMPARE( panel->height(), middle );
        QTRY_VERIFY( !panel->isAnimating() );
        QCOMPARE( panel->height(), 100 );
        QVERIFY( child->isVisible() );
        QVERIFY( child->isEnabled() );
        panel->setExpanded( false );
        QTRY_VERIFY( !panel->isAnimating() );
        QCOMPARE( panel->height(), 0 );
        QVERIFY( !child->isVisible() );
        reduced = true;
        panel->setExpanded( true );
        QCOMPARE( panel->height(), 100 );
        QVERIFY( !panel->isAnimating() );
        panel->setExpanded( false );
        QCOMPARE( panel->height(), 0 );
    }
    void mathMeasurementRowAnimatesWithoutDisablingOtherChannels() {
        MeasurementPanel panel( &scope, &view );
        panel.resize( 800, 180 );
        panel.show();
        auto *table = panel.findChild< QTableWidget * >();
        QVERIFY( table->isRowHidden( 2 ) );
        scope.voltage[ 2 ].used = true;
        panel.channelUsedChanged();
        QTest::qWait( 80 );
        QVERIFY( table->rowHeight( 2 ) > 0 && table->rowHeight( 2 ) < 28 );
        scope.voltage[ 2 ].used = false;
        panel.channelUsedChanged();
        QTRY_VERIFY( table->isRowHidden( 2 ) );
        QVERIFY( !table->isRowHidden( 0 ) );
        QVERIFY( !table->isRowHidden( 1 ) );
        QVERIFY( table->isEnabled() );
        QCOMPARE( table->height(), 79 );
        view.reducedMotion = true;
        scope.voltage[ 2 ].used = true;
        panel.channelUsedChanged();
        QCOMPARE( table->rowHeight( 2 ), 28 );
        QCOMPARE( table->height(), 107 );
    }
    void stoppedCaptureExportsVectorsInBothThemes() {
        ScopeCanvas canvas( &scope, &view );
        canvas.resize( 800, 500 );
        canvas.showNew( signal() );
        for ( bool dark : { true, false } ) {
            QVERIFY( applyInstrumentTheme( qApp, dark ) );
            for ( int mode = 0; mode < 3; ++mode ) {
                canvas.setViewMode( mode );
                QTemporaryFile file( QDir::tempPath() + "/openhantek-test-XXXXXX.svg" );
                QVERIFY( file.open() );
                const auto name = file.fileName();
                file.close();
                QVERIFY( canvas.exportSvg( name ) );
                QVERIFY( file.open() );
                auto bytes = file.readAll();
                QXmlStreamReader xml( bytes );
                while ( !xml.atEnd() )
                    xml.readNext();
                QVERIFY( !xml.hasError() );
                QVERIFY( bytes.contains( "<svg" ) );
                QVERIFY( bytes.contains( "<path" ) );
                QVERIFY( !bytes.contains( "<image" ) );
                QVERIFY( bytes.contains( instrumentTheme().plot.name().toUtf8() ) );
            }
        }
    }
};
QTEST_MAIN( WorkspaceTests )
#include "workspace-tests.moc"
