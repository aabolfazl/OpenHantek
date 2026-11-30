// SPDX-License-Identifier: GPL-2.0-or-later
#include "dsosettings.h"
#include "exporting/exportcsv.h"
#include "exporting/exporterregistry.h"
#include "exporting/exportjson.h"
#include "mainwindow.h"
#include "ui/inspector.h"
#include "ui/instrumentshell.h"
#include "ui/measurementpanel.h"
#include "ui/overviewstrip.h"
#include "ui/scopecanvas.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSlider>
#include <QTableWidget>
#include <QToolButton>
#include <QtTest>
#include <algorithm>
#include <cmath>

int runHardwareChecks( MainWindow *window, DsoSettings *settings, ExporterRegistry *registry ) {
    auto *shell = window->findChild< InstrumentShell * >();
    auto *canvas = shell->canvas();
    auto *inspector = shell->inspectorPanel();
    auto &scope = settings->scope;
    auto &view = settings->view;
    settings->alwaysSave = false;
    shell->measurementPanel()->setStatisticsVisible( false );
    QStringList lines;
    int failures = 0;
    QJsonArray captures;
    auto check = [ & ]( bool ok, const QString &name ) {
        lines << QString( ok ? "PASS | %1" : "FAIL | %1" ).arg( name );
        qInfo().noquote() << lines.last();
        failures += !ok;
        QFile file( "/tmp/openhantek-hardware-checks.txt" );
        if ( file.open( QIODevice::WriteOnly ) )
            file.write( lines.join( '\n' ).toUtf8() );
    };
    auto wait = [ & ]( auto condition, int timeout = 4000 ) {
        QElapsedTimer timer;
        timer.start();
        while ( !condition() && timer.elapsed() < timeout )
            QTest::qWait( 20 );
        return condition();
    };
    auto button = [ & ]( const QString &name ) -> QToolButton * {
        for ( auto *b : shell->findChildren< QToolButton * >() )
            if ( b->text() == name || b->accessibleName() == name || b->toolTip() == name )
                return b;
        return nullptr;
    };
    auto combo = [ & ]( const QString &name ) -> QComboBox * {
        for ( auto *c : inspector->findChildren< QComboBox * >() )
            if ( c->accessibleName() == name )
                return c;
        return nullptr;
    };
    auto toggle = [ & ]( const QString &name ) -> QCheckBox * {
        for ( auto *c : inspector->findChildren< QCheckBox * >() )
            if ( c->accessibleName() == name )
                return c;
        return nullptr;
    };
    auto *level = inspector->findChildren< QSlider * >().first();
    for ( auto *s : inspector->findChildren< QSlider * >() )
        if ( s->accessibleName() == "Trigger level" )
            level = s;
    auto fresh = [ & ] {
        const unsigned previous = canvas->data() ? canvas->data()->tag : 0;
        return wait( [ & ] { return canvas->data() && canvas->data()->tag != previous; } );
    };
    auto settle = [ & ] {
        QTest::qWait( 220 );
        return fresh();
    };
    auto record = [ & ]( const QString &name ) {
        auto data = canvas->data();
        if ( !data )
            return;
        QJsonObject entry{ { "name", name }, { "tag", int( data->tag ) }, { "triggered", data->softwareTriggerTriggered } };
        QJsonArray channels;
        for ( unsigned ch = 0; ch < 2; ++ch ) {
            const auto *d = data->data( ch );
            channels.append( QJsonObject{ { "channel", int( ch + 1 ) },
                                          { "frequency", d->frequency },
                                          { "min", d->vmin },
                                          { "max", d->vmax },
                                          { "rms", d->rms },
                                          { "dc", d->dc },
                                          { "valid", d->valid },
                                          { "sample_interval", d->voltage.interval },
                                          { "count", int( d->voltage.samples.size() ) },
                                          { "probe", scope.voltage[ ch ].probeAttn },
                                          { "v_div", scope.gain( ch ) } } );
        }
        entry[ "channels" ] = channels;
        captures.append( entry );
        QFile meta( "/tmp/openhantek-hardware-captures.json" );
        if ( meta.open( QIODevice::WriteOnly ) )
            meta.write(
                QJsonDocument(
                    QJsonObject{ { "device", settings->deviceName }, { "serial", settings->deviceID }, { "captures", captures } } )
                    .toJson() );
        ExporterJSON exporter;
        exporter.create( registry );
        exporter.samples( data );
        QFile raw( "/tmp/openhantek-hardware-" + name + ".json" );
        if ( raw.open( QIODevice::WriteOnly ) )
            exporter.writeTo( &raw );
        qInfo().noquote() << "CAPTURE" << name << QJsonDocument( channels ).toJson( QJsonDocument::Compact );
    };
    check( !combo( "Demo signal" ), "Physical-device workspace has no simulated signal selector" );
    check( wait( [ & ] { return bool( canvas->data() ); } ), "USB delivers analysed physical samples" );
    if ( !canvas->data() )
        return 1;
    record( "initial" );
    button( "Auto" )->click();
    for ( int ch = 1; ch <= 2; ++ch ) {
        toggle( QString( "Channel %1 enabled" ).arg( ch ) )->setChecked( true );
        button( QString( "Channel %1 invert" ).arg( ch ) )->setChecked( false );
        combo( QString( "Channel %1 probe" ).arg( ch ) )->setCurrentIndex( 0 );
        auto *scale = combo( QString( "Channel %1 scale" ).arg( ch ) );
        scale->setCurrentIndex( scale->count() - 1 );
    }
    toggle( "Math channel" )->setChecked( false );
    combo( "Sample rate" )->setCurrentIndex( combo( "Sample rate" )->findData( 1e6 ) );
    combo( "Timebase" )->setCurrentIndex( combo( "Timebase" )->findData( .0005 ) );
    check( settle(), "New hardware record after setting both input ranges" );
    record( "wide-range" );
    for ( int index = 0; index < combo( "Channel 1 scale" )->count(); ++index ) {
        for ( int ch = 1; ch <= 2; ++ch )
            combo( QString( "Channel %1 scale" ).arg( ch ) )->setCurrentIndex( index );
        check( settle(), QString( "USB acquisition at range index %1" ).arg( index ) );
        record( QString( "range-%1" ).arg( index ) );
    }
    for ( int ch = 1; ch <= 2; ++ch ) {
        auto *scale = combo( QString( "Channel %1 scale" ).arg( ch ) );
        scale->setCurrentIndex( scale->count() - 1 );
    }
    for ( int ch = 1; ch <= 2; ++ch )
        combo( QString( "Channel %1 probe" ).arg( ch ) )->setCurrentIndex( 1 );
    settle();
    button( "Auto setup" )->click();
    settle();
    record( "auto-setup" );
    for ( int ch = 0; ch < 2; ++ch ) {
        const auto *d = canvas->data()->data( ch );
        check( std::isfinite( d->frequency ) && d->frequency > 900 && d->frequency < 1100,
               QString( "CH%1 detects the 1 kHz fixture" ).arg( ch + 1 ) );
        check( d->valid, QString( "CH%1 auto setup avoids ADC clipping" ).arg( ch + 1 ) );
    }
    auto midTrigger = [ & ]( int ch ) {
        const auto *d = canvas->data()->data( ch );
        level->setValue( qRound( ( d->vmax + d->vmin ) * .5 / scope.gain( ch ) / 4 * 100 ) );
    };
    auto *source = combo( "Trigger source" );
    for ( int ch = 0; ch < 2; ++ch )
        for ( const auto &edge : { QString( "Rising" ), QString( "Falling" ) } ) {
            button( "Auto" )->click();
            source->setCurrentIndex( ch );
            settle();
            midTrigger( ch );
            button( edge )->click();
            settle();
            const unsigned tag = canvas->data()->tag;
            button( "Single" )->click();
            check(
                wait( [ & ] { return canvas->data()->tag != tag && canvas->data()->softwareTriggerTriggered && button( "Run" ); } ),
                QString( "CH%1 %2 single acquires a new USB record and stops" ).arg( ch + 1 ).arg( edge ) );
        }
    for ( int rearm = 0; rearm < 3; ++rearm ) {
        const unsigned tag = canvas->data()->tag;
        button( "Single" )->click();
        check( wait( [ & ] { return canvas->data()->tag != tag && canvas->data()->softwareTriggerTriggered && button( "Run" ); } ),
               QString( "Single re-arm %1 receives a fresh hardware record" ).arg( rearm + 1 ) );
    }
    button( "Auto" )->click();
    settle();
    source->setCurrentIndex( 0 );
    button( "Rising" )->click();
    level->setValue( -100 );
    button( "Normal" )->click();
    QTest::qWait( 400 );
    const auto waiting = canvas->data();
    QTest::qWait( 400 );
    check( !canvas->data()->softwareTriggerTriggered &&
               canvas->data()->data( 0 )->voltage.samples == waiting->data( 0 )->voltage.samples,
           "Normal trigger holds when threshold is outside the signal" );
    midTrigger( 0 );
    check( fresh(), "Normal trigger resumes on a valid physical edge" );
    button( "Auto" )->click();
    for ( int ch = 1; ch <= 2; ++ch ) {
        auto *enabled = toggle( QString( "Channel %1 enabled" ).arg( ch ) );
        enabled->click();
        QTest::qWait( 300 );
        check( !scope.voltage[ ch - 1 ].used && shell->findChild< QTableWidget * >()->item( ch - 1, 1 )->text().isEmpty(),
               QString( "CH%1 disabled clears its measurements" ).arg( ch ) );
        enabled->click();
        check( settle(), QString( "CH%1 enabled receives physical samples" ).arg( ch ) );
        const double dc = canvas->data()->data( ch - 1 )->dc;
        auto *invert = button( QString( "Channel %1 invert" ).arg( ch ) );
        invert->click();
        settle();
        check( dc * canvas->data()->data( ch - 1 )->dc < 0, QString( "CH%1 inversion changes measured polarity" ).arg( ch ) );
        invert->click();
        settle();
        const auto *d = canvas->data()->data( ch - 1 );
        const double before = d->vmax - d->vmin;
        auto *probe = combo( QString( "Channel %1 probe" ).arg( ch ) );
        probe->setCurrentIndex( 2 );
        settle();
        d = canvas->data()->data( ch - 1 );
        check( std::abs( ( d->vmax - d->vmin ) / before - 10 ) < .5,
               QString( "CH%1 software probe factor scales captured volts" ).arg( ch ) );
        probe->setCurrentIndex( 1 );
        settle();
    }
    for ( double rate : { 1e6, 2e6, 5e6, 10e6, 15e6 } ) {
        auto *control = combo( "Sample rate" );
        int index = control->findData( rate );
        control->setCurrentIndex( index );
        check( settle() && index >= 0 && std::abs( 1 / canvas->data()->data( 0 )->voltage.interval - rate ) < 1,
               QString( "Both-channel USB capture at %1 MS/s" ).arg( rate / 1e6 ) );
        record( QString( "rate-%1M" ).arg( rate / 1e6 ) );
    }
    combo( "Sample rate" )->setCurrentIndex( combo( "Sample rate" )->findData( 2e6 ) );
    settle();
    toggle( "Math channel" )->setChecked( true );
    combo( "Math operation" )->setCurrentIndex( 0 );
    settle();
    auto data = canvas->data();
    bool sum = true;
    for ( size_t i = 0; i < data->data( 2 )->voltage.samples.size(); ++i )
        sum &= std::abs( data->data( 2 )->voltage.samples[ i ] - data->data( 0 )->voltage.samples[ i ] -
                         data->data( 1 )->voltage.samples[ i ] ) < 1e-8;
    check( sum && !data->data( 2 )->voltage.samples.empty(), "Math sum equals the two physical channel samples" );
    toggle( "Math channel" )->setChecked( false );
    settle();
    button( "Run or stop acquisition" )->click();
    QTest::qWait( 400 );
    const auto held = canvas->data();
    QTest::qWait( 400 );
    check( button( "Run" ) && canvas->data()->tag == held->tag &&
               canvas->data()->data( 0 )->voltage.samples == held->data( 0 )->voltage.samples,
           "Stop holds the USB record and its samples" );
    view.zoom = false;
    view.zoomStart = -1;
    view.zoomEnd = 1;
    canvas->refreshHandles();
    auto *overview = shell->findChild< OverviewStrip * >();
    auto drag = [ & ]( QPoint from, QPoint to ) {
        QTest::mousePress( overview, Qt::LeftButton, Qt::NoModifier, from );
        QTest::mouseMove( overview, to );
        QTest::mouseRelease( overview, Qt::LeftButton, Qt::NoModifier, to );
        QTest::qWait( 40 );
    };
    auto beforeImage = canvas->grab().toImage();
    drag( QPoint( overview->width() / 2, 22 ), QPoint( overview->width() * .7, 22 ) );
    check( view.zoom && view.zoomStart > -1 && canvas->grab().toImage() != beforeImage, "Overview pans the held physical capture" );
    double width = view.zoomEnd - view.zoomStart;
    int right = qRound( ( view.zoomEnd + 5 ) / 10 * ( overview->width() - 1 ) + .5 );
    drag( QPoint( right, 22 ), QPoint( right - 40, 22 ) );
    check( view.zoomEnd - view.zoomStart < width, "Overview edge resizes the physical-capture viewport" );
    QTest::mouseDClick( overview, Qt::LeftButton, Qt::NoModifier, QPoint( overview->width() / 2, 22 ) );
    check( !view.zoom, "Overview double-click restores full capture" );
    for ( int mode = 0; mode < 4; ++mode ) {
        combo( "Trace interpolation" )->setCurrentIndex( mode );
        check( canvas->data()->data( 0 )->voltage.samples == held->data( 0 )->voltage.samples,
               QString( "Display interpolation %1 preserves physical samples" ).arg( mode ) );
    }
    combo( "Trace interpolation" )->setCurrentIndex( 1 );
    record( "verified" );
    ExporterCSV csv;
    csv.create( registry );
    csv.samples( canvas->data() );
    QFile csvFile( "/tmp/openhantek-hardware-verified.csv" );
    check( csvFile.open( QIODevice::WriteOnly ) && csv.writeTo( &csvFile ), "CSV writes the held physical samples" );
    for ( const auto &mode : { QString( "Spectrum" ), QString( "XY" ), QString( "Oscilloscope" ) } ) {
        button( mode )->click();
        QTest::qWait( 80 );
        check( canvas->exportSvg( "/tmp/openhantek-hardware-" + mode.toLower() + ".svg" ),
               mode + " exports a vector plot from USB data" );
    }
    check( canvas->data()->tag == held->tag, "Views and exports preserve the held acquisition" );
    window->grab().save( "/tmp/openhantek-hardware-verified.png" );
    button( "Auto" )->click();
    check( fresh(), "Continuous USB acquisition resumes after all checks" );
    settings->saveToFile( "/tmp/openhantek-hardware-session.ini" );
    lines << QString( "RESULT | %1 passed, %2 failed" ).arg( lines.size() - failures ).arg( failures );
    lines << "Physical USB fixture; no EEPROM writes, calibration, unplug/replug or independent metrology tested.";
    QFile report( "/tmp/openhantek-hardware-checks.txt" );
    if ( report.open( QIODevice::WriteOnly ) )
        report.write( lines.join( '\n' ).toUtf8() );
    qInfo().noquote() << lines.join( '\n' );
    return failures ? 1 : 0;
}
