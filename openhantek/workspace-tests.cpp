// SPDX-License-Identifier: GPL-2.0-or-later
#include "hantekdso/controlspecification.h"
#include "hantekdso/triggering.h"
#include "mcp/mcpserver.h"
#include "mcp/scopetools.h"
#include "post/measurements.h"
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
#include <QLineEdit>
#include <QMenu>
#include <QWheelEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSlider>
#include <QTableWidget>
#include <QTcpSocket>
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
    struct McpReply {
        bool done = false;
        int status = 0;
        QJsonValue message;
    };
    static McpReply mcp( McpServer &server, const QJsonValue &message, const McpServer::Headers &headers = {},
                         int timeoutMs = 5000 ) {
        auto state = std::make_shared< McpReply >();
        server.handleMessage( message, headers, [ state ]( int status, const QJsonObject &reply ) {
            state->done = true;
            state->status = status;
            state->message = reply;
        } );
        QElapsedTimer clock;
        clock.start();
        while ( !state->done && clock.elapsed() < timeoutMs )
            QTest::qWait( 5 );
        return *state;
    }
    static QJsonObject rpcRequest( const QString &method, const QJsonObject &params = {}, int id = 1 ) {
        return QJsonObject{ { "jsonrpc", "2.0" }, { "id", id }, { "method", method }, { "params", params } };
    }
    static QJsonValue callTool( McpServer &server, const QString &name, const QJsonObject &arguments = {} ) {
        const auto reply = mcp( server, rpcRequest( "tools/call", { { "name", name }, { "arguments", arguments } } ) );
        return reply.message[ "result" ];
    }
    static QJsonValue structured( const QJsonValue &result ) { return result[ "structuredContent" ]; }
    struct HttpReply {
        int status = 0;
        QByteArray head;
        QByteArray body;
    };
    static HttpReply http( quint16 port, const QByteArray &raw ) {
        HttpReply reply;
        QTcpSocket socket;
        socket.connectToHost( QHostAddress::LocalHost, port );
        QElapsedTimer clock;
        clock.start();
        while ( socket.state() != QAbstractSocket::ConnectedState && clock.elapsed() < 3000 )
            QTest::qWait( 5 );
        socket.write( raw );
        QByteArray data;
        while ( clock.elapsed() < 5000 ) {
            QTest::qWait( 5 );
            data += socket.readAll();
            const int end = data.indexOf( "\r\n\r\n" );
            if ( end < 0 )
                continue;
            const QByteArray head = data.left( end );
            int length = 0;
            for ( const QByteArray &line : head.split( '\n' ) )
                if ( line.toLower().startsWith( "content-length:" ) )
                    length = line.mid( 15 ).trimmed().toInt();
            if ( data.size() >= end + 4 + length ) {
                reply.status = head.mid( 9, 3 ).toInt();
                reply.head = head;
                reply.body = data.mid( end + 4, length );
                break;
            }
        }
        return reply;
    }
    static QByteArray post( const QByteArray &body, const QList< QByteArray > &headers ) {
        QByteArray raw = "POST /mcp HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\n"
                         "Accept: application/json, text/event-stream\r\nContent-Length: " +
                         QByteArray::number( body.size() ) + "\r\n";
        for ( const QByteArray &header : headers )
            raw += header + "\r\n";
        return raw + "\r\n" + body;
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
    void legacyProbeFactorIsDisplayedWithoutTruncation() {
        Dso::ControlSpecification spec( 2 );
        scope.voltage[ 0 ].probeAttn = 24.;
        Inspector inspector( &scope, &spec, &view );
        QComboBox *probe = nullptr;
        for ( auto *c : inspector.findChildren< QComboBox * >() )
            if ( c->accessibleName() == "Channel 1 probe" )
                probe = c;
        QVERIFY( probe );
        inspector.setProbeAttn( 0, 24. );
        QCOMPARE( probe->currentData().toDouble(), 24. );
        QCOMPARE( probe->currentText(), QStringLiteral( "24×" ) );
        inspector.setProbeAttn( 0, 1.5 );
        QCOMPARE( probe->currentData().toDouble(), 1.5 );
        QCOMPARE( probe->currentText(), QStringLiteral( "1.5×" ) );
        probe->setCurrentIndex( probe->findData( 10 ) );
        QCOMPARE( scope.voltage[ 0 ].probeAttn, 10. );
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
        QVERIFY( !table->isRowHidden( 2 ) );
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
        QVERIFY( !table->isRowHidden( 2 ) );
        QVERIFY( table->item( 2, 1 )->text().isEmpty() );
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
        overview.resize( 1017, 46 );
        overview.show();
        scope.setMarker( 0, -2 );
        scope.setMarker( 1, 2 );
        QSignalSpy changed( &overview, &OverviewStrip::viewportChanged );
        auto drag = [ & ]( int from, int to ) {
            QTest::mousePress( &overview, Qt::LeftButton, Qt::NoModifier, QPoint( from, 22 ) );
            QTest::mouseMove( &overview, QPoint( to, 22 ) );
            QTest::mouseRelease( &overview, Qt::LeftButton, Qt::NoModifier, QPoint( to, 22 ) );
        };
        drag( 508, 708 );
        QVERIFY( view.zoom );
        QVERIFY( std::abs( view.zoomStart - 1 ) < .02 );
        QVERIFY( std::abs( view.zoomEnd - 3 ) < .02 );
        QCOMPARE( scope.getMarker( 0 ), -2. );
        QCOMPARE( scope.getMarker( 1 ), 2. );
        drag( 708, 1508 );
        QCOMPARE( view.zoomEnd, 5. );
        QCOMPARE( view.zoomStart, 3. );
        drag( 808, 1008 );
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
        combo( "Timebase" )->setCurrentIndex( combo( "Timebase" )->findData( 2e-5 ) );
        QCOMPARE( timebase.first().first().toDouble(), 2e-5 );
        QCOMPARE( combo( "Timebase" )->itemData( 0 ).toDouble(), 1e-7 );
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
                if ( b->text() == text || b->toolTip() == text )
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
        button( "Time cursors · C" )->click();
        QVERIFY( view.cursorsVisible );
        auto *overview = shell.findChild< OverviewStrip * >();
        QTest::mouseClick( overview, Qt::LeftButton, Qt::NoModifier, QPoint( overview->width() * .7, 22 ) );
        QVERIFY( view.zoom );
        QVERIFY( button( "Zoom between cursors · Z" )->isChecked() );
        auto *picker = shell.findChild< QToolButton * >( "viewPicker" );
        const auto views = picker->menu()->actions();
        QCOMPARE( views.size(), 3 );
        views[ 1 ]->trigger();
        QCOMPARE( picker->text(), QStringLiteral( "Spectrum" ) );
        QTRY_VERIFY( !overview->isVisible() );
        QVERIFY( button( "Time cursors · C" )->isEnabled() );
        views[ 2 ]->trigger();
        QTRY_VERIFY( !overview->isVisible() );
        QVERIFY( !button( "Time cursors · C" )->isEnabled() );
        views[ 0 ]->trigger();
        QCOMPARE( picker->text(), QStringLiteral( "Oscilloscope" ) );
        QVERIFY( overview->isVisible() );
        QVERIFY( !shell.findChild< QWidget * >( "dock" )->isHidden() );
        button( "Trigger mode, source, edge, level and position" )->click();
        QTRY_VERIFY( shell.findChild< QFrame * >( "popoverWindow" )->isVisible() );
        shell.findChild< QFrame * >( "popoverWindow" )->hide();
        QSignalSpy timebase( &shell, &InstrumentShell::timebaseSelected );
        scope.horizontal.timebase = 1e-3;
        shell.stepTimebase( -1 );
        QCOMPARE( timebase.last().first().toDouble(), 5e-4 );
        scope.horizontal.timebase = 1e-6;
        shell.stepTimebase( -1 );
        QCOMPARE( timebase.last().first().toDouble(), 5e-7 );
        scope.horizontal.timebase = 1e-7;
        shell.stepTimebase( -1 );
        QCOMPARE( timebase.last().first().toDouble(), 1e-7 );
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
    void analysisColumnsShowPowerThdAndNote() {
        MeasurementPanel panel( &scope, &view );
        panel.resize( 1400, 180 );
        panel.show();
        auto *table = panel.findChild< QTableWidget * >();
        const int plain = table->columnCount();
        scope.analysis.calculateDummyLoad = true;
        scope.analysis.dummyLoad = 50;
        scope.analysis.calculateTHD = true;
        scope.analysis.showNoteValue = true;
        auto data = signal();
        data->modifiableData( 0 )->thd = 0.0123;
        data->modifiableData( 0 )->note = QStringLiteral( "♪ C6-2" );
        panel.showNew( data );
        QCOMPARE( table->columnCount(), plain + 3 );
        QCOMPARE( table->horizontalHeaderItem( plain )->text(), QStringLiteral( "Power" ) );
        QCOMPARE( table->horizontalHeaderItem( plain + 1 )->text(), QStringLiteral( "THD" ) );
        QCOMPARE( table->horizontalHeaderItem( plain + 2 )->text(), QStringLiteral( "Note" ) );
        QCOMPARE( table->item( 0, plain )->text(), valueToString( 0.5 / 50, UNIT_WATTS, 3 ) );
        QCOMPARE( table->item( 0, plain + 1 )->text(), QStringLiteral( "1.2 %" ) );
        QCOMPARE( table->item( 0, plain + 2 )->text(), QStringLiteral( "♪ C6-2" ) );
        scope.analysis.calculateDummyLoad = scope.analysis.calculateTHD = scope.analysis.showNoteValue = false;
        panel.channelUsedChanged();
        QCOMPARE( table->columnCount(), plain );
    }

    void mathMeasurementRowKeepsTheLayoutStill() {
        MeasurementPanel panel( &scope, &view );
        panel.resize( 800, 180 );
        panel.show();
        auto *table = panel.findChild< QTableWidget * >();
        QVERIFY( !table->isRowHidden( 2 ) );
        QCOMPARE( table->height(), 107 );
        scope.voltage[ 2 ].used = true;
        panel.channelUsedChanged();
        QVERIFY( !table->isRowHidden( 2 ) );
        QCOMPARE( table->rowHeight( 2 ), 28 );
        QCOMPARE( table->height(), 107 );
        scope.voltage[ 2 ].used = false;
        panel.channelUsedChanged();
        QVERIFY( !table->isRowHidden( 0 ) && !table->isRowHidden( 1 ) && !table->isRowHidden( 2 ) );
        QVERIFY( table->isEnabled() );
        QCOMPARE( table->height(), 107 );
    }


    static std::vector< double > squareWave() {
        std::vector< double > samples;
        for ( int i = 0; i < 10000; ++i ) {
            const int phase = i % 1000;
            double v;
            if ( phase < 10 )
                v = 3.3 * phase / 10.0;
            else if ( phase < 250 )
                v = 3.3;
            else if ( phase < 260 )
                v = 3.3 * ( 1 - ( phase - 250 ) / 10.0 );
            else
                v = 0;
            samples.push_back( v );
        }
        return samples;
    }
    void measurementsOfAPulseTrain() {
        using namespace Measurements;
        const auto samples = squareWave();
        const Values v = measure( samples, 0, samples.size(), 1e-6 );
        QVERIFY2( std::abs( v[ Kind::Frequency ] - 1000 ) < .01, qPrintable( QString::number( v[ Kind::Frequency ] ) ) );
        QVERIFY( std::abs( v[ Kind::Period ] - 1e-3 ) < 1e-8 );
        QVERIFY( std::abs( v[ Kind::Top ] - 3.3 ) < 1e-9 );
        QVERIFY( std::abs( v[ Kind::Base ] ) < 1e-9 );
        QVERIFY( std::abs( v[ Kind::Amplitude ] - 3.3 ) < 1e-9 );
        QVERIFY( std::abs( v[ Kind::PeakPeak ] - 3.3 ) < 1e-9 );
        QVERIFY2( std::abs( v[ Kind::PositiveWidth ] - 250e-6 ) < 1e-8,
                  qPrintable( QString::number( v[ Kind::PositiveWidth ] ) ) );
        QVERIFY( std::abs( v[ Kind::NegativeWidth ] - 750e-6 ) < 1e-8 );
        QVERIFY( std::abs( v[ Kind::DutyCycle ] - 25 ) < .01 );
        QVERIFY2( std::abs( v[ Kind::RiseTime ] - 8e-6 ) < 1e-8, qPrintable( QString::number( v[ Kind::RiseTime ] ) ) );
        QVERIFY( std::abs( v[ Kind::FallTime ] - 8e-6 ) < 1e-8 );
        QCOMPARE( v[ Kind::Overshoot ], 0. );
        QVERIFY( std::abs( v[ Kind::Mean ] - 3.3 * .25 ) < .01 );
    }
    void measurementsOfASineAndOfAFlatLine() {
        using namespace Measurements;
        std::vector< double > sine;
        for ( int i = 0; i < 10000; ++i )
            sine.push_back( .5 + 2 * std::sin( 2 * M_PI * 1234.5 * i * 1e-6 ) );
        const Values v = measure( sine, 0, sine.size(), 1e-6 );
        QVERIFY( std::abs( v[ Kind::Frequency ] - 1234.5 ) < .5 );
        QVERIFY( std::abs( v[ Kind::Mean ] - .5 ) > .03 );
        QVERIFY2( std::abs( v[ Kind::CycleMean ] - .5 ) < .002, qPrintable( QString::number( v[ Kind::CycleMean ] ) ) );
        QVERIFY2( std::abs( v[ Kind::CycleRms ] - std::sqrt( .25 + 2 ) ) < .002,
                  qPrintable( QString::number( v[ Kind::CycleRms ] ) ) );
        QVERIFY( std::abs( v[ Kind::AcRms ] - 2 / std::sqrt( 2. ) ) < .05 );
        QVERIFY( std::abs( v[ Kind::PeakPeak ] - 4 ) < .001 );
        QVERIFY( std::abs( v[ Kind::DutyCycle ] - 50 ) < .5 );
        QVERIFY( v[ Kind::Top ] <= v[ Kind::Maximum ] && v[ Kind::Top ] > v[ Kind::Maximum ] - .05 );

        const std::vector< double > flat( 1000, 1.25 );
        const Values f = measure( flat, 0, flat.size(), 1e-6 );
        QCOMPARE( f[ Kind::Mean ], 1.25 );
        QCOMPARE( f[ Kind::Amplitude ], 0. );
        QVERIFY( std::isnan( f[ Kind::Frequency ] ) );
        QVERIFY( std::isnan( f[ Kind::RiseTime ] ) );
        QCOMPARE( format( Kind::Frequency, f[ Kind::Frequency ] ), QStringLiteral( "—" ) );
        QCOMPARE( format( Kind::Period, 0.99999e-3 ), QStringLiteral( "1.000 ms" ) );
        QCOMPARE( format( Kind::Frequency, 999.99 ), QStringLiteral( "1.000 kHz" ) );
        const Values g = measure( flat, 0, flat.size(), 1e-6, 50 );
        QCOMPARE( g[ Kind::Frequency ], 50. );
        QVERIFY( std::isnan( measure( flat, 10, 10, 1e-6 )[ Kind::Mean ] ) );
    }
    void statisticsAreStableAndSkipUnmeasurableFrames() {
        Measurements::Statistic s;
        for ( double x : { 1., 2., std::nan( "" ), 3., 4. } )
            s.add( x );
        QCOMPARE( s.count, 4u );
        QCOMPARE( s.mean, 2.5 );
        QCOMPARE( s.minimum, 1. );
        QCOMPARE( s.maximum, 4. );
        QVERIFY( std::abs( s.deviation() - 1.2909944487 ) < 1e-9 );
        s.reset();
        QCOMPARE( s.count, 0u );
    }
    void panelAccumulatesOncePerRecordAndResets() {
        using Measurements::Kind;
        view.measurementStatistics = true;
        MeasurementPanel panel( &scope, &view );
        panel.show();
        auto first = signal();
        first->tag = 1;
        panel.accumulate( first );
        panel.accumulate( first );
        auto second = signal();
        second->tag = 2;
        panel.showNew( second );
        QCOMPARE( panel.statistic( 0, Kind::Frequency ).count, 2u );
        auto refreshed = signal();
        refreshed->tag = 2;
        panel.accumulate( refreshed );
        QCOMPARE( panel.statistic( 0, Kind::Frequency ).count, 2u );
        QVERIFY( std::abs( panel.statistic( 0, Kind::Frequency ).mean - 1000 ) < .5 );
        panel.resetStatistics();
        QCOMPARE( panel.statistic( 0, Kind::Frequency ).count, 1u );
        auto *table = panel.findChild< QTableWidget * >();
        QCOMPARE( table->columnCount(), 7 );
        QCOMPARE( table->rowCount(), 2 * int( panel.selection().size() ) );
        QCOMPARE( table->item( 0, 6 )->text(), QStringLiteral( "1" ) );
        panel.setStatisticsVisible( false );
        QCOMPARE( table->columnCount(), 1 + int( panel.selection().size() ) );
        QVERIFY( !view.measurementStatistics );
    }
    void selectionPersistsAndGateNarrowsTheWindow() {
        using Measurements::Kind;
        MeasurementPanel panel( &scope, &view );
        panel.setSelection( { Kind::Frequency, Kind::RiseTime } );
        QCOMPARE( view.measurements, QStringList( { "frequency", "riseTime" } ) );
        MeasurementPanel restored( &scope, &view );
        QCOMPARE( restored.selection(), QList< Kind >( { Kind::Frequency, Kind::RiseTime } ) );

        panel.showNew( signal() );
        QVERIFY( std::abs( panel.values( 0 )[ Kind::Frequency ] - 1000 ) < .5 );
        view.cursorsVisible = true;
        scope.setMarker( 0, 0 );
        scope.setMarker( 1, .3 );
        QSignalSpy requested( &panel, &MeasurementPanel::cursorsRequested );
        panel.setGateCursors( true );
        QCOMPARE( requested.count(), 0 );
        QVERIFY( std::isnan( panel.values( 0 )[ Kind::Frequency ] ) );
        QVERIFY( panel.values( 0 )[ Kind::PeakPeak ] < 2 );
        panel.cursorsVisibilityChanged( false );
        QVERIFY( !view.measurementGateCursors );
        QVERIFY( std::abs( panel.values( 0 )[ Kind::Frequency ] - 1000 ) < .5 );
    }


    void cursorReadoutGivesTimeLevelAndChannelValues() {
        ScopeCanvas canvas( &scope, &view );
        canvas.resize( 800, 500 );
        canvas.showNew( signal() );
        QVERIFY( canvas.readout().isEmpty() );
        view.cursorsVisible = true;
        scope.setMarker( 0, -5 );
        scope.setMarker( 1, -4.75 );
        auto lines = canvas.readout();
        QCOMPARE( lines.size(), 3 );
        QVERIFY2( lines[ 0 ].text.startsWith( "Δt 250.0 µs" ), qPrintable( lines[ 0 ].text ) );
        QVERIFY2( lines[ 1 ].text.contains( "B 1.000 V" ), qPrintable( lines[ 1 ].text ) );
        QVERIFY2( lines[ 1 ].text.contains( "A 0 V" ), qPrintable( lines[ 1 ].text ) );
        QVERIFY2( lines[ 1 ].text.contains( "ΔV 1.000 V" ), qPrintable( lines[ 1 ].text ) );
        view.voltageCursorsVisible = true;
        view.voltageCursorSource = 1;
        scope.voltage[ 1 ].offset = 1;
        lines = canvas.readout();
        QCOMPARE( lines.size(), 4 );
        QVERIFY2( lines.last().text.startsWith( "CH2  Y1 0 V" ), qPrintable( lines.last().text ) );
        QVERIFY2( lines.last().text.contains( "Y2 -2.000 V" ), qPrintable( lines.last().text ) );
        QVERIFY2( lines.last().text.endsWith( "ΔY 2.000 V" ), qPrintable( lines.last().text ) );
    }
    void levelCursorsDragWithoutJumping() {
        view.voltageCursorsVisible = true;
        ScopeCanvas canvas( &scope, &view );
        canvas.resize( 800, 500 );
        canvas.show();
        const auto r = canvas.plotRect();
        const double y1 = r.center().y() - view.voltageCursor[ 0 ] / 8 * r.height();
        const QPoint grab( qRound( r.center().x() ), qRound( y1 + 4 ) );
        QCOMPARE( canvas.handleAt( grab ), int( ScopeCanvas::LEVEL_1 ) );
        QSignalSpy changed( &canvas, &ScopeCanvas::voltageCursorsChanged );
        QTest::mousePress( &canvas, Qt::LeftButton, Qt::NoModifier, grab );
        QTest::mouseMove( &canvas, grab - QPoint( 0, qRound( r.height() / 8 ) ) );
        QTest::mouseRelease( &canvas, Qt::LeftButton, Qt::NoModifier, grab - QPoint( 0, qRound( r.height() / 8 ) ) );
        QVERIFY2( std::abs( view.voltageCursor[ 0 ] - 2 ) < .02, qPrintable( QString::number( view.voltageCursor[ 0 ] ) ) );
        QVERIFY( changed.count() >= 1 );
    }
    void plotGesturesStepScalesAndCentre() {
        ScopeCanvas canvas( &scope, &view );
        canvas.resize( 800, 500 );
        canvas.show();
        canvas.showNew( signal() );
        const auto r = canvas.plotRect();
        auto wheel = [ & ]( QPointF at, int delta ) {
            QWheelEvent event( at, canvas.mapToGlobal( at ), QPoint(), QPoint( 0, delta ), Qt::NoButton, Qt::NoModifier,
                               Qt::NoScrollPhase, false );
            QApplication::sendEvent( &canvas, &event );
        };
        QSignalSpy timebase( &canvas, &ScopeCanvas::timebaseStepRequested ), gain( &canvas, &ScopeCanvas::gainStepRequested );
        wheel( r.center(), 120 );
        QCOMPARE( timebase.last().first().toInt(), -1 );
        wheel( r.center(), 60 );
        QCOMPARE( timebase.count(), 1 );
        wheel( r.center(), -60 );
        wheel( r.center(), -120 );
        QCOMPARE( timebase.last().first().toInt(), 1 );
        scope.voltage[ 1 ].offset = -2;
        const QPointF tag( 20, r.center().y() + 2. / 8 * r.height() );
        wheel( tag, -120 );
        QCOMPARE( gain.count(), 1 );
        QCOMPARE( gain.last().at( 0 ).toUInt(), 1u );
        QCOMPARE( gain.last().at( 1 ).toInt(), 1 );
        QTest::mouseDClick( &canvas, Qt::LeftButton, Qt::NoModifier, tag.toPoint() );
        QCOMPARE( scope.voltage[ 1 ].offset, 0. );
        scope.trigger.position = .2;
        QTest::mouseDClick( &canvas, Qt::LeftButton, Qt::NoModifier, QPoint( qRound( r.center().x() ), qRound( r.top() - 4 ) ) );
        QCOMPARE( scope.trigger.position, .5 );
        QTest::mouseDClick( &canvas, Qt::LeftButton, Qt::NoModifier, QPoint( qRound( r.right() + 8 ), qRound( r.top() + 10 ) ) );
        QCOMPARE( scope.voltage[ 0 ].trigger, 0. );
    }
    void inspectorStepsGainAndExposesTriggerFilter() {
        Dso::ControlSpecification spec( 2 );
        Inspector inspector( &scope, &spec, &view );
        QSignalSpy gain( &inspector, &Inspector::gainChanged ), smooth( &inspector, &Inspector::triggerSmoothChanged );
        inspector.stepGain( 0, 1 );
        QCOMPARE( scope.voltage[ 0 ].gainStepIndex, 6u );
        QCOMPARE( gain.count(), 1 );
        scope.voltage[ 0 ].gainStepIndex = unsigned( scope.gainSteps.size() - 1 );
        inspector.loadSettings();
        const auto before = gain.count();
        inspector.stepGain( 0, 1 );
        QCOMPARE( gain.count(), before );
        QCOMPARE( scope.voltage[ 0 ].gainStepIndex, unsigned( scope.gainSteps.size() - 1 ) );
        Segmented *filter = nullptr;
        for ( auto *s : inspector.findChildren< Segmented * >() )
            if ( s->accessibleName() == "Trigger noise filter" )
                filter = s;
        QVERIFY( filter );
        QCOMPARE( filter->count(), 3 );
        auto *high = filter->findChildren< QToolButton * >().at( 2 );
        high->click();
        QCOMPARE( scope.trigger.smooth, 2 );
        QCOMPARE( smooth.last().first().toInt(), 2 );
    }
    void shellReportsConnectionAndMessages() {
        Dso::ControlSpecification spec( 2 );
        InstrumentShell shell( &scope, &view, &spec, "DSO-6022BE", false );
        shell.resize( 1200, 850 );
        shell.show();
        auto labelNamed = [ & ]( const QString &name ) -> QLabel * {
            for ( auto *l : shell.findChildren< QLabel * >() )
                if ( l->accessibleName() == name )
                    return l;
            return nullptr;
        };
        QVERIFY( labelNamed( "Device connection" ) );
        shell.setConnected( false, "Oscilloscope disconnected. Waiting for reconnect..." );
        QCOMPARE( labelNamed( "Device connection" )->text(), QStringLiteral( "Disconnected" ) );
        QVERIFY( !shell.canvas()->banner().isEmpty() );
        QCOMPARE( labelNamed( "Status message" )->text(), QStringLiteral( "Oscilloscope disconnected. Waiting for reconnect..." ) );
        shell.setConnected( true, "Oscilloscope reconnected" );
        QVERIFY( shell.canvas()->banner().isEmpty() );
        QCOMPARE( labelNamed( "Device connection" )->text(), QStringLiteral( "Connected" ) );
        shell.showMessage( "brief", 30 );
        QTRY_VERIFY( labelNamed( "Status message" )->text().isEmpty() );
        auto *edit = new QLineEdit();
        shell.addStatusWidget( edit );
        QVERIFY( shell.isAncestorOf( edit ) );
        shell.setViewMode( 1 );
        QCOMPARE( view.viewMode, 1 );
        shell.setVoltageCursors( true );
        QVERIFY( view.voltageCursorsVisible );
    }


    void spectrumPeakCursorsAndLevelsRead() {
        ScopeCanvas canvas( &scope, &view );
        canvas.resize( 800, 500 );
        canvas.setViewMode( 1 );
        auto data = signal();
        canvas.showNew( data );
        auto peak = canvas.spectrumPeak( 0 );
        QVERIFY( peak.valid );
        QCOMPARE( peak.frequency, 1000. );
        QCOMPARE( peak.level, -3. );
        data->modifiableData( 0 )->spectrum.samples[ 11 ] = -20;
        peak = canvas.spectrumPeak( 0 );
        QVERIFY2( std::abs( peak.frequency - 1035.09 ) < .01, qPrintable( QString::number( peak.frequency ) ) );
        QVERIFY( peak.level > -3 );
        data->modifiableData( 1 )->spectrum.samples[ 1 ] = 10;
        QCOMPARE( canvas.spectrumPeak( 1 ).frequency, 1000. );

        auto lines = canvas.readout();
        QCOMPARE( lines.size(), 2 );
        QVERIFY2( lines[ 0 ].text.startsWith( "CH1  peak 1.0351 kHz" ), qPrintable( lines[ 0 ].text ) );
        view.spectrumPeaks = false;
        view.cursorsVisible = true;
        view.voltageCursorsVisible = true;
        scope.setMarker( 0, -4 );
        scope.setMarker( 1, -3 );
        data->modifiableData( 0 )->spectrum.samples[ 11 ] = -100;
        lines = canvas.readout();
        QCOMPARE( lines.size(), 4 );
        QVERIFY2( lines[ 0 ].text == "A 1.000 kHz   B 2.000 kHz   Δf 1.000 kHz", qPrintable( lines[ 0 ].text ) );
        QVERIFY2( lines[ 1 ].text == "CH1  A -3.0 dBV   B -100.0 dBV", qPrintable( lines[ 1 ].text ) );
        QVERIFY2( lines[ 3 ].text == "Y1 -10.0 dBV   Y2 -30.0 dBV   ΔY 20.0 dB", qPrintable( lines[ 3 ].text ) );
        QCOMPARE( canvas.handleAt( QPointF( 20, canvas.plotRect().center().y() ) ), int( ScopeCanvas::NO_HANDLE ) );
        QCOMPARE( canvas.handleAt( QPointF( canvas.plotRect().right() + 8, 100 ) ), int( ScopeCanvas::NO_HANDLE ) );
    }
    void measurementTableTightensRatherThanTruncates() {
        MeasurementPanel panel( &scope, &view );
        auto *table = panel.findChild< QTableWidget * >();
        panel.resize( 1400, 180 );
        panel.show();
        QVERIFY( !table->property( "compact" ).toBool() );
        QCOMPARE( table->columnWidth( 0 ), 105 );
        panel.resize( 560, 180 );
        QTRY_VERIFY( table->property( "compact" ).toBool() );
        QCOMPARE( table->columnWidth( 0 ), 64 );
    }
    void xyHonoursPositionsAndPans() {
        ScopeCanvas canvas( &scope, &view );
        canvas.resize( 800, 500 );
        canvas.show();
        canvas.setViewMode( 2 );
        canvas.showNew( signal() );
        const auto r = canvas.plotRect();
        const QPoint from = r.center().toPoint();
        QCOMPARE( canvas.handleAt( from ), int( ScopeCanvas::XY_PAN ) );
        QSignalSpy moved( &canvas, &ScopeCanvas::voltageOffsetChanged );
        const QPoint to = from + QPoint( qRound( r.width() / 10 ), -qRound( r.height() / 8 ) );
        QTest::mousePress( &canvas, Qt::LeftButton, Qt::NoModifier, from );
        QTest::mouseMove( &canvas, to );
        QTest::mouseRelease( &canvas, Qt::LeftButton, Qt::NoModifier, to );
        QVERIFY2( std::abs( scope.voltage[ 0 ].offset - 1 ) < .02, qPrintable( QString::number( scope.voltage[ 0 ].offset ) ) );
        QVERIFY( std::abs( scope.voltage[ 1 ].offset - 1 ) < .02 );
        QVERIFY( moved.count() >= 2 );
        QTest::mouseDClick( &canvas, Qt::LeftButton, Qt::NoModifier, from );
        QCOMPARE( scope.voltage[ 0 ].offset, 0. );
        QCOMPARE( scope.voltage[ 1 ].offset, 0. );
        QVERIFY( canvas.readout().isEmpty() );
    }
    void inspectorSpectrumControlsFollowTheSampleRate() {
        Dso::ControlSpecification spec( 2 );
        scope.horizontal.samplerate = 1e6;
        Inspector inspector( &scope, &spec, &view );
        inspector.show();
        auto combo = [ & ]( const QString &name ) -> QComboBox * {
            for ( auto *c : inspector.findChildren< QComboBox * >() )
                if ( c->accessibleName() == name )
                    return c;
            return nullptr;
        };
        QComboBox *span = combo( "Spectrum span" );
        QVERIFY( span );
        QVERIFY( !span->isVisible() );
        inspector.setViewMode( 1 );
        QVERIFY( span->isVisible() );
        QCOMPARE( span->itemData( span->count() - 1 ).toDouble(), 500e3 );
        QCOMPARE( span->currentData().toDouble(), 10e3 );
        QSignalSpy display( &inspector, &Inspector::spectrumDisplayChanged );
        inspector.setSamplerate( 10e3 );
        QCOMPARE( span->currentData().toDouble(), 5e3 );
        QCOMPARE( scope.horizontal.frequencybase, 500. );
        QVERIFY( display.count() >= 1 );
        combo( "Spectrum scale" )->setCurrentIndex( combo( "Spectrum scale" )->findData( 5. ) );
        QCOMPARE( view.spectrumScale, 5. );
        combo( "Spectrum reference level" )->setCurrentIndex( combo( "Spectrum reference level" )->findData( -10. ) );
        QCOMPARE( view.spectrumTop, -10. );
        QSignalSpy window( &inspector, &Inspector::windowFunctionChanged );
        inspector.setWindowFunction( Dso::WindowFunction::HANN );
        QCOMPARE( window.count(), 0 );
        combo( "FFT window" )->setCurrentIndex( combo( "FFT window" )->findData( int( Dso::WindowFunction::FLATTOP ) ) );
        QCOMPARE( window.count(), 1 );
        inspector.setViewMode( 2 );
        QVERIFY( !span->isVisible() );
        inspector.setSamplerateSteps( { 1e5, 2e5, 5e5 } );
        QCOMPARE( combo( "Sample rate" )->count(), 3 );
    }

    void mcpSpeaksBothProtocolEras() {
        McpServer server;
        server.setInstructions( "test instructions" );
        server.addTool( { "echo", "Echo", "Returns x.",
                          QJsonObject{ { "type", "object" }, { "properties", QJsonObject{ { "x", QJsonObject{ { "type", "number" } } } } } },
                          QJsonObject{ { "readOnlyHint", true } },
                          []( const QJsonObject &arguments, const McpServer::Reply &reply ) {
                              reply( McpServer::jsonResult( QJsonObject{ { "x", arguments.value( "x" ) } } ) );
                          } } );

        auto init = mcp( server, rpcRequest( "initialize", { { "protocolVersion", "2025-06-18" } } ) );
        QCOMPARE( init.status, 200 );
        QCOMPARE( init.message[ "result" ][ "protocolVersion" ].toString(), QStringLiteral( "2025-06-18" ) );
        QCOMPARE( init.message[ "result" ][ "serverInfo" ][ "name" ].toString(), QStringLiteral( "openhantek" ) );
        QCOMPARE( init.message[ "result" ][ "instructions" ].toString(), QStringLiteral( "test instructions" ) );
        init = mcp( server, rpcRequest( "initialize", { { "protocolVersion", "1999-01-01" } } ) );
        QCOMPARE( init.message[ "result" ][ "protocolVersion" ].toString(), QStringLiteral( "2025-11-25" ) );

        auto note = mcp( server, QJsonObject{ { "jsonrpc", "2.0" }, { "method", "notifications/initialized" } } );
        QCOMPARE( note.status, 202 );
        QVERIFY( note.message.toObject().isEmpty() );
        QCOMPARE( mcp( server, rpcRequest( "ping" ) ).message[ "result" ].toObject(), QJsonObject() );

        auto list = mcp( server, rpcRequest( "tools/list" ) );
        QCOMPARE( list.message[ "result" ][ "tools" ][ 0 ][ "name" ].toString(), QStringLiteral( "echo" ) );
        QVERIFY( !list.message[ "result" ].toObject().contains( "resultType" ) );
        QCOMPARE( structured( callTool( server, "echo", { { "x", 4 } } ) )[ "x" ].toInt(), 4 );
        QCOMPARE( mcp( server, rpcRequest( "tools/call", { { "name", "nope" } } ) ).message[ "error" ][ "code" ].toInt(), -32602 );
        QVERIFY( mcp( server, rpcRequest( "tools/call", { { "name", "echo" }, { "arguments", 3 } } ) )
                     .message[ "result" ][ "isError" ]
                     .toBool() );
        QCOMPARE( mcp( server, rpcRequest( "nope/nope" ) ).status, 200 );
        QCOMPARE( mcp( server, QJsonArray{ rpcRequest( "ping" ) } ).status, 400 );

        const QJsonObject meta{ { "io.modelcontextprotocol/protocolVersion", "2026-07-28" },
                                { "io.modelcontextprotocol/clientCapabilities", QJsonObject() } };
        auto modern = [ & ]( const QString &method, QJsonObject params, McpServer::Headers headers ) {
            params[ "_meta" ] = meta;
            return mcp( server, rpcRequest( method, params ), headers );
        };
        const McpServer::Headers listHeaders{ { "mcp-protocol-version", "2026-07-28" }, { "mcp-method", "tools/list" } };
        auto modernList = modern( "tools/list", {}, listHeaders );
        QCOMPARE( modernList.status, 200 );
        QCOMPARE( modernList.message[ "result" ][ "resultType" ].toString(), QStringLiteral( "complete" ) );
        auto discover = modern( "server/discover", {}, { { "mcp-protocol-version", "2026-07-28" }, { "mcp-method", "server/discover" } } );
        QVERIFY( discover.message[ "result" ][ "supportedVersions" ].toArray().contains( QJsonValue( "2026-07-28" ) ) );
        QCOMPARE( discover.message[ "result" ][ "_meta" ][ "io.modelcontextprotocol/serverInfo" ][ "name" ].toString(),
                  QStringLiteral( "openhantek" ) );
        auto call = modern( "tools/call", { { "name", "echo" }, { "arguments", QJsonObject{ { "x", 7 } } } },
                            { { "mcp-protocol-version", "2026-07-28" }, { "mcp-method", "tools/call" }, { "mcp-name", "=?base64?ZWNobw==?=" } } );
        QCOMPARE( call.status, 200 );
        QCOMPARE( call.message[ "result" ][ "structuredContent" ][ "x" ].toInt(), 7 );
        QCOMPARE( call.message[ "result" ][ "resultType" ].toString(), QStringLiteral( "complete" ) );

        auto wrongMethod = modern( "tools/list", {}, { { "mcp-protocol-version", "2026-07-28" }, { "mcp-method", "tools/call" } } );
        QCOMPARE( wrongMethod.status, 400 );
        QCOMPARE( wrongMethod.message[ "error" ][ "code" ].toInt(), -32020 );
        auto wrongName = modern( "tools/call", { { "name", "echo" } },
                                 { { "mcp-protocol-version", "2026-07-28" }, { "mcp-method", "tools/call" }, { "mcp-name", "other" } } );
        QCOMPARE( wrongName.message[ "error" ][ "code" ].toInt(), -32020 );
        QCOMPARE( modern( "tools/list", {}, { { "mcp-method", "tools/list" } } ).message[ "error" ][ "code" ].toInt(), -32020 );
        auto mismatch = modern( "tools/list", {}, { { "mcp-protocol-version", "2025-06-18" }, { "mcp-method", "tools/list" } } );
        QCOMPARE( mismatch.status, 400 );
        QCOMPARE( mismatch.message[ "error" ][ "code" ].toInt(), -32020 );
        auto unsupported = mcp( server, rpcRequest( "tools/list" ), { { "mcp-protocol-version", "2030-01-01" } } );
        QCOMPARE( unsupported.status, 400 );
        QCOMPARE( unsupported.message[ "error" ][ "code" ].toInt(), -32022 );
        QVERIFY( unsupported.message[ "error" ][ "data" ][ "supported" ].toArray().contains( QJsonValue( "2025-06-18" ) ) );
        auto unknownModern = modern( "nope/nope", {}, { { "mcp-protocol-version", "2026-07-28" }, { "mcp-method", "nope/nope" } } );
        QCOMPARE( unknownModern.status, 404 );
        QCOMPARE( unknownModern.message[ "error" ][ "code" ].toInt(), -32601 );
    }

    void mcpHttpTransportGuardsTheEndpoint() {
        McpServer server;
        server.setToken( "secret" );
        QVERIFY( server.listen( 0 ) );
        const quint16 port = server.port();
        QVERIFY( port > 0 );
        QCOMPARE( server.endpoint(), QStringLiteral( "http://127.0.0.1:%1/mcp" ).arg( port ) );
        const QByteArray initialize =
            QJsonDocument( rpcRequest( "initialize", { { "protocolVersion", "2025-11-25" } } ) ).toJson( QJsonDocument::Compact );
        const QByteArray auth = "Authorization: Bearer secret";

        auto ok = http( port, post( initialize, { auth } ) );
        QCOMPARE( ok.status, 200 );
        QVERIFY( ok.head.contains( "Content-Type: application/json" ) );
        QCOMPARE( QJsonDocument::fromJson( ok.body )[ "result" ][ "protocolVersion" ].toString(), QStringLiteral( "2025-11-25" ) );
        auto noToken = http( port, post( initialize, {} ) );
        QCOMPARE( noToken.status, 401 );
        QVERIFY( noToken.head.contains( "WWW-Authenticate" ) );
        QCOMPARE( http( port, post( initialize, { auth, "Origin: http://evil.example" } ) ).status, 403 );
        QCOMPARE( http( port, post( initialize, { auth, "Origin: http://localhost:3000" } ) ).status, 200 );
        QByteArray rebound = post( initialize, { auth } );
        rebound.replace( "Host: 127.0.0.1", "Host: evil.example:80" );
        QCOMPARE( http( port, rebound ).status, 403 );
        QCOMPARE( http( port, "GET /mcp HTTP/1.1\r\nHost: 127.0.0.1\r\n" + auth + "\r\n\r\n" ).status, 405 );
        QByteArray elsewhere = post( initialize, { auth } );
        elsewhere.replace( "POST /mcp", "POST /other" );
        QCOMPARE( http( port, elsewhere ).status, 404 );
        auto notification = http( port, post( R"({"jsonrpc":"2.0","method":"notifications/initialized"})", { auth } ) );
        QCOMPARE( notification.status, 202 );
        QVERIFY( notification.body.isEmpty() );
        QCOMPARE( http( port, post( "[" + initialize + "]", { auth } ) ).status, 400 );
        QCOMPARE( http( port, post( "{not json", { auth } ) ).status, 400 );
        QByteArray twice = post( initialize, { auth } );
        twice += twice;
        auto first = http( port, twice );
        QCOMPARE( first.status, 200 );
        server.close();
        QVERIFY( !server.isListening() );
    }

    void runStateIsGreenOnlyWhenTriggered() {
        Dso::ControlSpecification spec( 2 );
        InstrumentShell shell( &scope, &view, &spec, "DEMO", true );
        shell.show();
        QLabel *state = nullptr;
        for ( auto *candidate : shell.findChildren< QLabel * >() )
            if ( candidate->accessibleName() == "Acquisition state" )
                state = candidate;
        QVERIFY( state );
        const QColor green = instrumentTheme().green, alert = instrumentTheme().alert;
        auto frame = signal();
        frame->softwareTriggerTriggered = true;
        QTest::qWait( 100 );
        shell.showNew( frame );
        QCOMPARE( state->text(), QStringLiteral( "Triggered" ) );
        QCOMPARE( state->palette().color( QPalette::WindowText ), green );
        frame = signal();
        frame->softwareTriggerTriggered = false;
        QTest::qWait( 100 );
        shell.showNew( frame );
        QCOMPARE( state->palette().color( QPalette::WindowText ), alert );
        shell.setSampling( false );
        QCOMPARE( state->text(), QStringLiteral( "Stopped" ) );
        QCOMPARE( state->palette().color( QPalette::WindowText ), alert );
    }

    void clippedChannelIsMarked() {
        Dso::ControlSpecification spec( 2 );
        InstrumentShell shell( &scope, &view, &spec, "DEMO", true );
        shell.show();
        auto clipped = signal();
        clipped->modifiableData( 0 )->valid = false;
        QTest::qWait( 100 );
        shell.showNew( clipped );
        QVERIFY( shell.isClipped( 0 ) && !shell.isClipped( 1 ) );
        bool marked = false;
        for ( auto *chip : shell.findChildren< QLabel * >( "legendChip" ) )
            marked |= chip->text().contains( "CH1" ) && chip->text().contains( "clipped" );
        QVERIFY( marked );
        QTest::qWait( 100 );
        shell.showNew( signal() );
        QVERIFY( !shell.isClipped( 0 ) );
    }

    void mcpToolsShowWhatTheyFound() {
        Dso::ControlSpecification spec( 2 );
        spec.isDemoDevice = true;
        InstrumentShell shell( &scope, &view, &spec, "DEMO", true );
        shell.resize( 1200, 850 );
        shell.show();
        McpServer server;
        registerScopeTools( &server, { &shell, &scope, &view, &spec, "DEMO" } );
        shell.showNew( signal() );

        QSignalSpy views( &shell, &InstrumentShell::viewModeChanged );
        auto spectrum = structured( callTool( server, "set_view", { { "view", "spectrum" } } ) );
        QCOMPARE( view.viewMode, 1 );
        QCOMPARE( spectrum[ "display" ][ "view" ].toString(), QStringLiteral( "spectrum" ) );
        QCOMPARE( views.count(), 1 );
        QVERIFY( callTool( server, "set_view", { { "view", "polar" } } )[ "isError" ].toBool() );

        const double tb = scope.horizontal.timebase;
        auto zoomed = structured( callTool( server, "set_zoom", { { "start_s", -tb }, { "end_s", tb } } ) );
        QCOMPARE( view.viewMode, 0 );
        QVERIFY( view.zoom );
        QVERIFY( std::abs( zoomed[ "display" ][ "zoom" ][ "start_s" ].toDouble() + tb ) < tb * 1e-6 );
        QVERIFY( std::abs( zoomed[ "display" ][ "zoom" ][ "end_s" ].toDouble() - tb ) < tb * 1e-6 );
        QVERIFY( callTool( server, "set_zoom", { { "start_s", 100 * tb }, { "end_s", 200 * tb } } )[ "isError" ].toBool() );
        callTool( server, "set_zoom", { { "off", true } } );
        QVERIFY( !view.zoom );

        const double gain = scope.gain( 0 );
        auto cursors = structured( callTool( server, "set_cursors",
                                             { { "a_s", 0 }, { "b_s", tb / 2 }, { "level_channel", "CH1" },
                                               { "level_a_v", gain }, { "level_b_v", -gain } } ) );
        QVERIFY( view.cursorsVisible && view.voltageCursorsVisible );
        QVERIFY( std::abs( cursors[ "cursors" ][ "delta_s" ].toDouble() - tb / 2 ) < tb * 1e-6 );
        QVERIFY( std::abs( cursors[ "cursors" ][ "inverse_delta_hz" ].toDouble() - 2 / tb ) < 1e-3 / tb );
        QVERIFY( std::abs( cursors[ "cursors" ][ "level_delta_v" ].toDouble() + 2 * gain ) < gain * 1e-6 );

        QSignalSpy display( &shell, &InstrumentShell::displayOptionsChanged );
        auto shown = structured( callTool( server, "set_display", { { "grid", false }, { "phosphor", true } } ) );
        QVERIFY( !view.gridVisible && view.digitalPhosphor );
        QVERIFY( !shown[ "display" ][ "grid" ].toBool() );
        QCOMPARE( display.count(), 1 );
        QCOMPARE( structured( callTool( server, "get_status" ) )[ "display" ][ "phosphor" ].toBool(), true );
    }

    void mcpToolsDriveTheInstrument() {
        Dso::ControlSpecification spec( 2 );
        spec.isDemoDevice = true;
        InstrumentShell shell( &scope, &view, &spec, "DEMO", true );
        shell.resize( 1200, 850 );
        shell.show();
        McpServer server;
        registerScopeTools( &server, { &shell, &scope, &view, &spec, "DEMO" } );
        QVERIFY( server.toolNames().contains( "capture_single" ) );
        auto *inspector = shell.inspectorPanel();

        QVERIFY( callTool( server, "get_measurements" )[ "isError" ].toBool() );
        shell.showNew( signal() );

        auto status = structured( callTool( server, "get_status" ) );
        QCOMPARE( status[ "channels" ][ 0 ][ "name" ].toString(), QStringLiteral( "CH1" ) );
        QVERIFY( status[ "device" ][ "demo" ].toBool() );
        QCOMPARE( status[ "trigger" ][ "slope" ].toString(), QStringLiteral( "rising" ) );

        auto measured = structured( callTool( server, "get_measurements",
                                              { { "channels", QJsonArray{ "CH1" } },
                                                { "measurements", QJsonArray{ "frequency", "peakPeak" } },
                                                { "statistics", true } } ) );
        QVERIFY( std::abs( measured[ "channels" ][ "CH1" ][ "frequency" ][ "value" ].toDouble() - 1000 ) < 1 );
        QCOMPARE( measured[ "channels" ][ "CH1" ][ "frequency" ][ "unit" ].toString(), QStringLiteral( "Hz" ) );
        QVERIFY( std::abs( measured[ "channels" ][ "CH1" ][ "peakPeak" ][ "value" ].toDouble() - 2 ) < .01 );
        QVERIFY( measured[ "channels" ][ "CH1" ][ "frequency" ][ "statistics" ][ "count" ].toInt() >= 1 );
        QVERIFY( callTool( server, "get_measurements", { { "measurements", QJsonArray{ "bogus" } } } )[ "isError" ].toBool() );

        auto overview = structured( callTool( server, "get_waveform", { { "channel", "CH1" }, { "max_points", 100 } } ) );
        QCOMPARE( overview[ "mode" ].toString(), QStringLiteral( "minmax" ) );
        QCOMPARE( overview[ "min" ].toArray().size(), 100 );
        auto detail = structured(
            callTool( server, "get_waveform", { { "channel", "CH1" }, { "start_s", 0 }, { "end_s", 50e-6 } } ) );
        QCOMPARE( detail[ "mode" ].toString(), QStringLiteral( "samples" ) );
        QCOMPARE( detail[ "value" ].toArray().size(), 51 );
        QVERIFY( std::abs( detail[ "value" ][ 0 ].toDouble() ) < 1e-6 );
        QVERIFY( std::abs( detail[ "time_s" ][ 50 ].toDouble() - 50e-6 ) < 1e-9 );

        auto spectrum = structured( callTool( server, "get_spectrum", { { "channels", QJsonArray{ "CH1" } }, { "points", 20 } } ) );
        QCOMPARE( spectrum[ "channels" ][ "CH1" ][ "peaks" ][ 0 ][ "frequency_hz" ].toDouble(), 1000. );
        QCOMPARE( spectrum[ "channels" ][ "CH1" ][ "peaks" ][ 0 ][ "level" ].toDouble(), -3. );
        QCOMPARE( spectrum[ "channels" ][ "CH1" ][ "trace" ][ "level" ].toArray().size(), 20 );

        auto shot = callTool( server, "get_screenshot", { { "max_width", 400 } } );
        QCOMPARE( shot[ "content" ][ 0 ][ "mimeType" ].toString(), QStringLiteral( "image/png" ) );
        QVERIFY( QByteArray::fromBase64( shot[ "content" ][ 0 ][ "data" ].toString().toLatin1() ).startsWith( "\x89PNG" ) );

        QSignalSpy gain( inspector, &Inspector::gainChanged );
        auto scaled = callTool( server, "configure_channel", { { "channel", "CH1" }, { "volts_per_div", 0.3 } } );
        QCOMPARE( scope.gain( 0 ), 0.2 );
        QCOMPARE( gain.count(), 1 );
        QVERIFY( structured( scaled )[ "notes" ].toArray().first().toString().contains( "snapped" ) );
        QVERIFY( callTool( server, "configure_channel", { { "channel", "MATH" }, { "probe", 10 } } )[ "isError" ].toBool() );
        callTool( server, "configure_channel", { { "channel", "CH2" }, { "enabled", false } } );
        QVERIFY( !scope.voltage[ 1 ].used );
        callTool( server, "configure_channel", { { "channel", "CH1" }, { "offset_div", 1.5 }, { "probe", 10 } } );
        QCOMPARE( scope.voltage[ 0 ].offset, 1.5 );
        QCOMPARE( scope.voltage[ 0 ].probeAttn, 10. );

        QSignalSpy timebase( inspector, &Inspector::timebaseSelected );
        QSignalSpy position( shell.canvas(), &ScopeCanvas::triggerPositionChanged );
        callTool( server, "configure_timebase", { { "seconds_per_div", 0.0021 }, { "trigger_position", 0.25 } } );
        QCOMPARE( timebase.last().first().toDouble(), 2e-3 );
        QCOMPARE( scope.trigger.position, .25 );
        QCOMPARE( position.count(), 1 );

        QSignalSpy level( inspector, &Inspector::triggerLevelChanged ), slope( inspector, &Inspector::triggerSlopeChanged );
        callTool( server, "configure_trigger",
                  { { "source", "CH2" }, { "slope", "falling" }, { "level_v", 0.5 }, { "filter", "high" } } );
        QCOMPARE( scope.trigger.source, 1 );
        QCOMPARE( scope.trigger.slope, Dso::Slope::Negative );
        QCOMPARE( scope.voltage[ 1 ].trigger, 0.5 );
        QCOMPARE( scope.trigger.smooth, 2 );
        QCOMPARE( level.last().at( 1 ).toDouble(), 0.5 );
        QCOMPARE( slope.count(), 1 );
        QVERIFY( callTool( server, "configure_trigger", { { "mode", "roll" } } )[ "isError" ].toBool() );

        QSignalSpy autoSetup( &shell, &InstrumentShell::autoSetupRequested );
        callTool( server, "autoset" );
        QCOMPARE( autoSetup.count(), 1 );

        connect( &shell, &InstrumentShell::runStopRequested, &shell, [ &shell ] { shell.setSampling( !shell.isSampling() ); } );
        shell.setSampling( true );
        QVERIFY( !structured( callTool( server, "stop" ) )[ "acquisition" ][ "running" ].toBool() );
        QVERIFY( structured( callTool( server, "run" ) )[ "acquisition" ][ "running" ].toBool() );

        auto timedOut = callTool( server, "capture_single", { { "timeout_ms", 150 } } );
        QVERIFY( timedOut[ "isError" ].toBool() );
        QVERIFY( timedOut[ "content" ][ 0 ][ "text" ].toString().contains( "No trigger" ) );
        connect( &shell, &InstrumentShell::singleRequested, this, [ this, &shell ] {
            QTimer::singleShot( 60, &shell, [ this, &shell ] {
                shell.setSampling( false );
                auto data = signal();
                data->tag = 99;
                data->softwareTriggerTriggered = true;
                shell.showNew( data );
            } );
        } );
        auto captured = structured( callTool( server, "capture_single", { { "timeout_ms", 3000 } } ) );
        QVERIFY( captured[ "captured" ].toBool() );
        QVERIFY( std::abs( captured[ "measurements" ][ "CH1" ][ "frequency" ][ "value" ].toDouble() - 1000 ) < 1 );

        QLabel *message = nullptr;
        for ( auto *l : shell.findChildren< QLabel * >() )
            if ( l->accessibleName() == "Status message" )
                message = l;
        QVERIFY( message && message->text().startsWith( "Assistant:" ) );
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
