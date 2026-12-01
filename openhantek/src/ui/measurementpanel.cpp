// SPDX-License-Identifier: GPL-2.0-or-later

#include <QBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QSignalBlocker>
#include <QStyle>
#include <QTableWidget>
#include <QToolButton>

#include <algorithm>
#include <cmath>

#include "measurementpanel.h"

#include "instrumenttheme.h"
#include "instrumentwidgets.h"
#include "post/ppresult.h"
#include "scopesettings.h"
#include "utils/printutils.h"
#include "viewconstants.h"
#include "viewsettings.h"

using namespace InstrumentUi;
using Measurements::Kind;

static const int ROW_HEIGHT = 28;
static const int HEADER_HEIGHT = 23;
static const int MAX_STATISTIC_ROWS = 6;

enum StatisticColumn { STAT_NAME = 0, STAT_CURRENT, STAT_MEAN, STAT_MIN, STAT_MAX, STAT_DEVIATION, STAT_COUNT, STAT_COLUMNS };
enum AnalysisColumn { EXTRA_POWER = 0, EXTRA_THD, EXTRA_NOTE };


static double risingMidCrossing( const DataChannel *channel ) {
    const std::vector< double > &samples = channel->voltage.samples;
    if ( samples.size() < 2 || channel->voltage.interval <= 0.0 )
        return -1.0;
    const double mid = ( channel->vmin + channel->vmax ) / 2.0;
    for ( size_t i = 1; i < samples.size(); ++i ) {
        if ( samples[ i - 1 ] <= mid && samples[ i ] > mid ) {
            const double rise = samples[ i ] - samples[ i - 1 ];
            const double fraction = rise > 0.0 ? ( mid - samples[ i - 1 ] ) / rise : 0.0;
            return ( double( i - 1 ) + fraction ) * channel->voltage.interval;
        }
    }
    return -1.0;
}


MeasurementPanel::MeasurementPanel( DsoSettingsScope *scope, DsoSettingsView *view, QWidget *parent )
    : QWidget( parent ), scope( scope ), view( view ) {
    setObjectName( "measurementPanel" );
    setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Fixed );

    for ( const QString &key : view->measurements.isEmpty() ? Measurements::defaultKeys() : view->measurements ) {
        const Kind kind = Measurements::fromKey( key );
        if ( kind != Kind::Count_ && !selected.contains( kind ) )
            selected.append( kind );
    }
    const size_t channels = scope->voltage.size();
    latest.assign( channels, Measurements::Values() );
    units.assign( channels, UNIT_VOLTS );
    statistics.resize( channels );

    QVBoxLayout *outer = new QVBoxLayout( this );
    outer->setContentsMargins( 0, 0, 0, 0 );
    outer->setSpacing( 0 );

    QWidget *controls = new QWidget();
    QHBoxLayout *controlsLayout = new QHBoxLayout( controls );
    controlsLayout->setContentsMargins( 0, 0, 0, 0 );
    controlsLayout->setSpacing( 6 );
    captureState = faint( tr( "Live · full acquisition" ) );
    controlsLayout->addWidget( captureState );
    controlsLayout->addSpacing( 6 );

    gate = new Segmented();
    gate->addSegment( tr( "Screen" ), tr( "Measure the whole screen" ) );
    gate->addSegment( tr( "A–B" ), tr( "Measure only between cursors A and B" ) );
    gate->setAccessibleName( tr( "Measurement gate" ) );
    gate->setCurrentIndex( view->measurementGateCursors && view->cursorsVisible ? 1 : 0 );
    connect( gate, &Segmented::activated, this, [ this ]( int index ) { setGateCursors( index == 1 ); } );
    controlsLayout->addWidget( gate );

    statisticsButton = quietButton( tr( "Statistics" ), tr( "Show mean, minimum, maximum and deviation over acquisitions" ) );
    setVectorIcon( statisticsButton, "stats" );
    statisticsButton->setCheckable( true );
    statisticsButton->setChecked( view->measurementStatistics );
    connect( statisticsButton, &QToolButton::toggled, this, &MeasurementPanel::setStatisticsVisible );
    controlsLayout->addWidget( statisticsButton );

    resetButton = quietButton( QString(), tr( "Reset statistics" ) );
    resetButton->setAccessibleName( tr( "Reset statistics" ) );
    setVectorIcon( resetButton, "reset" );
    resetButton->setVisible( view->measurementStatistics );
    connect( resetButton, &QToolButton::clicked, this, &MeasurementPanel::resetStatistics );
    controlsLayout->addWidget( resetButton );

    addButton = quietButton( tr( "Measure" ), tr( "Choose the measurements shown" ) );
    setVectorIcon( addButton, "plus" );
    menu = popupMenu( this );
    addButton->setMenu( menu );
    addButton->setPopupMode( QToolButton::InstantPopup );
    connect( menu, &QMenu::aboutToShow, this, &MeasurementPanel::fillMenu );
    controlsLayout->addWidget( addButton );

    outer->addWidget( sectionBar( tr( "Measurements" ), controls, true ) );

    table = new QTableWidget();
    table->setObjectName( "measurementTable" );
    table->verticalHeader()->setVisible( false );
    table->verticalHeader()->setMinimumSectionSize( 0 );
    table->verticalHeader()->setDefaultSectionSize( ROW_HEIGHT );
    table->setSelectionMode( QAbstractItemView::NoSelection );
    table->setEditTriggers( QAbstractItemView::NoEditTriggers );
    table->setFocusPolicy( Qt::NoFocus );
    table->setShowGrid( true );
    table->setAlternatingRowColors( true );
    table->setFrameShape( QFrame::NoFrame );
    table->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
    table->horizontalHeader()->setDefaultAlignment( Qt::AlignRight | Qt::AlignVCenter );
    table->horizontalHeader()->setHighlightSections( false );
    table->horizontalHeader()->setFixedHeight( HEADER_HEIGHT );
    table->setFont( monoFont( 12 ) );
    outer->addWidget( table );

    QWidget *foot = new QWidget();
    QHBoxLayout *footLayout = new QHBoxLayout( foot );
    footLayout->setContentsMargins( 12, 0, 12, 0 );
    footLayout->setSpacing( 7 );
    foot->setFixedHeight( 24 );
    phaseLabel = monoInfo( QStringLiteral( "CH1 → CH2" ) );
    footLayout->addWidget( phaseLabel );
    phaseDetail = monoInfo( QString() );
    footLayout->addWidget( phaseDetail );
    footLayout->addStretch( 1 );
    couplingLabel = monoInfo( QString() );
    footLayout->addWidget( couplingLabel );
    outer->addWidget( foot );

    rebuildTable();
}


void MeasurementPanel::setSelection( const QList< Kind > &kinds ) {
    selected = kinds;
    saveSelection();
    rebuildTable();
}


void MeasurementPanel::saveSelection() {
    view->measurements.clear();
    for ( Kind kind : std::as_const( selected ) )
        view->measurements << Measurements::key( kind );
}


void MeasurementPanel::fillMenu() {
    menu->clear();
    for ( int i = 0; i < Measurements::KindCount; ++i ) {
        const Kind kind = Kind( i );
        QAction *action = menu->addAction( Measurements::label( kind ) );
        action->setCheckable( true );
        action->setChecked( selected.contains( kind ) );
        action->setToolTip( Measurements::description( kind ) );
        connect( action, &QAction::toggled, this, [ this, kind ]( bool on ) {
            auto kinds = selected;
            if ( on && !kinds.contains( kind ) )
                kinds.append( kind );
            else if ( !on )
                kinds.removeAll( kind );
            setSelection( kinds );
        } );
    }
    menu->addSeparator();
    connect( menu->addAction( tr( "Restore default set" ) ), &QAction::triggered, this, [ this ] {
        QList< Kind > kinds;
        for ( const QString &key : Measurements::defaultKeys() )
            kinds << Measurements::fromKey( key );
        setSelection( kinds );
    } );
}


QList< int > MeasurementPanel::analysisColumns() const {
    QList< int > columns;
    if ( scope->analysis.calculateDummyLoad && scope->analysis.dummyLoad > 0 )
        columns << EXTRA_POWER;
    if ( scope->analysis.calculateTHD )
        columns << EXTRA_THD;
    if ( scope->analysis.showNoteValue )
        columns << EXTRA_NOTE;
    return columns;
}


void MeasurementPanel::rebuildTable() {
    const InstrumentTheme &theme = instrumentTheme();
    table->clear();
    extras = view->measurementStatistics ? QList< int >() : analysisColumns();
    QHeaderView *header = table->horizontalHeader();
    if ( !view->measurementStatistics ) {
        QStringList titles{ tr( "Channel" ) };
        for ( Kind kind : std::as_const( selected ) )
            titles << Measurements::label( kind );
        for ( int extra : std::as_const( extras ) )
            titles << ( extra == EXTRA_POWER ? tr( "Power" ) : extra == EXTRA_THD ? tr( "THD" ) : tr( "Note" ) );
        table->setColumnCount( int( titles.size() ) );
        table->setHorizontalHeaderLabels( titles );
        for ( int column = 1; column <= selected.size(); ++column )
            table->horizontalHeaderItem( column )->setToolTip( Measurements::description( selected[ column - 1 ] ) );
        for ( int i = 0; i < extras.size(); ++i )
            table->horizontalHeaderItem( int( selected.size() ) + 1 + i )
                ->setToolTip( extras[ i ] == EXTRA_POWER
                                  ? tr( "RMS power into %1 Ω, set in Settings › Analysis" ).arg( scope->analysis.dummyLoad )
                              : extras[ i ] == EXTRA_THD ? tr( "Total harmonic distortion from the spectrum" )
                                                         : tr( "Nearest musical note (A = 440 Hz) and its deviation in cent" ) );
        table->setRowCount( int( scope->voltage.size() ) );
        for ( ChannelID channel = 0; channel < scope->voltage.size(); ++channel ) {
            for ( int column = 0; column < table->columnCount(); ++column ) {
                QTableWidgetItem *item = new QTableWidgetItem();
                item->setTextAlignment( column == 0 ? ( Qt::AlignLeft | Qt::AlignVCenter ) : ( Qt::AlignRight | Qt::AlignVCenter ) );
                table->setItem( int( channel ), column, item );
            }
            table->item( int( channel ), 0 )->setText( scope->voltage[ channel ].name );
            table->item( int( channel ), 0 )->setForeground( theme.channel( channel ) );
            table->setRowHeight( int( channel ), ROW_HEIGHT );
        }
        table->setVerticalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
        header->setSectionResizeMode( QHeaderView::Stretch );
        header->setSectionResizeMode( 0, QHeaderView::Fixed );
        table->setColumnWidth( 0, 105 );
    } else {
        statisticRows.clear();
        for ( ChannelID channel = 0; channel < scope->voltage.size(); ++channel )
            if ( scope->voltage[ channel ].used )
                for ( Kind kind : std::as_const( selected ) )
                    statisticRows.append( { channel, kind } );
        table->setColumnCount( STAT_COLUMNS );
        table->setHorizontalHeaderLabels(
            { tr( "Measurement" ), tr( "Current" ), tr( "Mean" ), tr( "Minimum" ), tr( "Maximum" ), tr( "σ" ), tr( "Count" ) } );
        table->setRowCount( int( statisticRows.size() ) );
        for ( int row = 0; row < statisticRows.size(); ++row ) {
            for ( int column = 0; column < STAT_COLUMNS; ++column ) {
                QTableWidgetItem *item = new QTableWidgetItem();
                item->setTextAlignment( column == 0 ? ( Qt::AlignLeft | Qt::AlignVCenter ) : ( Qt::AlignRight | Qt::AlignVCenter ) );
                table->setItem( row, column, item );
            }
            const auto [ channel, kind ] = statisticRows[ row ];
            QTableWidgetItem *name = table->item( row, STAT_NAME );
            name->setText( scope->voltage[ channel ].name + QStringLiteral( "  " ) + Measurements::label( kind ) );
            name->setForeground( theme.channel( channel ) );
            name->setToolTip( Measurements::description( kind ) );
            table->setRowHeight( row, ROW_HEIGHT );
        }
        table->setVerticalScrollBarPolicy( statisticRows.size() > MAX_STATISTIC_ROWS ? Qt::ScrollBarAsNeeded
                                                                                     : Qt::ScrollBarAlwaysOff );
        header->setSectionResizeMode( QHeaderView::Stretch );
        header->setSectionResizeMode( 0, QHeaderView::Fixed );
        table->setColumnWidth( 0, 190 );
    }
    if ( QTableWidgetItem *first = table->horizontalHeaderItem( 0 ) )
        first->setTextAlignment( Qt::AlignLeft | Qt::AlignVCenter );
    updateDensity();
    channelUsedChanged();
}


void MeasurementPanel::resizeEvent( QResizeEvent *event ) {
    QWidget::resizeEvent( event );
    updateDensity();
}


void MeasurementPanel::updateDensity() {
    const QFontMetrics metrics( table->font() );
    const int reading = metrics.horizontalAdvance( QStringLiteral( "−888.88 mV" ) );
    const int columns = table->columnCount() - 1;
    const int nameWidth = view->measurementStatistics ? 190 : 105;
    const bool compact = nameWidth + columns * ( reading + 24 ) > width();
    if ( table->property( "compact" ).toBool() != compact ) {
        table->setProperty( "compact", compact );
        table->style()->unpolish( table );
        table->style()->polish( table );
        table->horizontalHeader()->style()->unpolish( table->horizontalHeader() );
        table->horizontalHeader()->style()->polish( table->horizontalHeader() );
    }
    table->setColumnWidth( 0, compact ? ( view->measurementStatistics ? 128 : 64 ) : nameWidth );
}


void MeasurementPanel::channelUsedChanged() {
    if ( !view->measurementStatistics && analysisColumns() != extras ) {
        rebuildTable();
        return;
    }
    const InstrumentTheme &theme = instrumentTheme();
    if ( view->measurementStatistics ) {
        QList< QPair< ChannelID, Kind > > expected;
        for ( ChannelID channel = 0; channel < scope->voltage.size(); ++channel )
            if ( scope->voltage[ channel ].used )
                for ( Kind kind : std::as_const( selected ) )
                    expected.append( { channel, kind } );
        if ( expected != statisticRows ) {
            rebuildTable();
            return;
        }
        table->setFixedHeight( HEADER_HEIGHT +
                               ROW_HEIGHT * std::clamp( int( scope->voltage.size() * size_t( selected.size() ) ), 1, MAX_STATISTIC_ROWS ) );
        render();
        return;
    }
    for ( ChannelID channel = 0; channel < scope->voltage.size(); ++channel ) {
        const bool used = scope->voltage[ channel ].used;
        table->setRowHidden( int( channel ), false );
        for ( int column = 0; column < table->columnCount(); ++column ) {
            QTableWidgetItem *item = table->item( int( channel ), column );
            if ( !item )
                continue;
            if ( column == 0 )
                item->setForeground( used ? theme.channel( channel ) : theme.faint );
            else {
                item->setForeground( used ? theme.ink : theme.faint );
                if ( !used )
                    item->setText( QString() );
            }
        }
    }
    table->setFixedHeight( HEADER_HEIGHT + ROW_HEIGHT * int( scope->voltage.size() ) );
}


void MeasurementPanel::measureFrame( const std::shared_ptr< PPresult > &data, bool addToStatistics ) {
    const bool gateCursors = view->measurementGateCursors && view->cursorsVisible;
    const double left = gateCursors ? std::min( scope->getMarker( 0 ), scope->getMarker( 1 ) ) : MARGIN_LEFT;
    const double right = gateCursors ? std::max( scope->getMarker( 0 ), scope->getMarker( 1 ) ) : MARGIN_RIGHT;
    for ( ChannelID channel = 0; channel < scope->voltage.size(); ++channel ) {
        if ( channel >= data->channelCount() || !scope->voltage[ channel ].used ) {
            latest[ channel ] = Measurements::Values();
            continue;
        }
        const DataChannel *d = data->data( channel );
        const auto &samples = d->voltage.samples;
        const double interval = d->voltage.interval;
        const double from = Measurements::sampleIndexAt( data->triggeredPosition, scope->trigger.position,
                                                         scope->horizontal.timebase, interval, left );
        const double to = Measurements::sampleIndexAt( data->triggeredPosition, scope->trigger.position,
                                                       scope->horizontal.timebase, interval, right );
        if ( !std::isfinite( from ) || !std::isfinite( to ) || samples.empty() ) {
            latest[ channel ] = Measurements::Values();
            continue;
        }
        const size_t begin = size_t( std::clamp( std::floor( from ), 0.0, double( samples.size() ) ) );
        const size_t end = size_t( std::clamp( std::ceil( to ) + 1, 0.0, double( samples.size() ) ) );
        latest[ channel ] = Measurements::measure( samples, begin, end, interval, gateCursors ? 0.0 : d->frequency );
        units[ channel ] = d->voltageUnit;
        if ( addToStatistics )
            for ( int kind = 0; kind < Measurements::KindCount; ++kind )
                statistics[ channel ][ size_t( kind ) ].add( latest[ channel ].value[ size_t( kind ) ] );
    }
}


void MeasurementPanel::accumulate( const std::shared_ptr< PPresult > &analysedData ) {
    if ( !analysedData || analysedData == lastMeasured )
        return;
    const bool newRecord = analysedData->tag == 0 || analysedData->tag != lastAccumulatedTag;
    lastMeasured = analysedData;
    lastAccumulatedTag = analysedData->tag;
    measureFrame( analysedData, newRecord );
}


void MeasurementPanel::render() {
    if ( !view->measurementStatistics ) {
        if ( analysisColumns() != extras )
            rebuildTable();
        for ( ChannelID channel = 0; channel < scope->voltage.size(); ++channel ) {
            const int row = int( channel );
            if ( row >= table->rowCount() )
                break;
            const bool show = scope->voltage[ channel ].used && lastData;
            for ( int column = 1; column <= selected.size() && column < table->columnCount(); ++column ) {
                const Kind kind = selected[ column - 1 ];
                table->item( row, column )
                    ->setText( show ? Measurements::format( kind, latest[ channel ][ kind ], units[ channel ] ) : QString() );
            }
            const DataChannel *data = show && channel < lastData->channelCount() ? lastData->data( channel ) : nullptr;
            for ( int i = 0; i < extras.size(); ++i ) {
                const int column = int( selected.size() ) + 1 + i;
                if ( column >= table->columnCount() )
                    break;
                QString text;
                if ( data && extras[ i ] == EXTRA_POWER )
                    text = valueToString( data->rms * data->rms / scope->analysis.dummyLoad, UNIT_WATTS, 3 );
                else if ( data && extras[ i ] == EXTRA_THD )
                    text = data->thd > 0 ? QStringLiteral( "%1 %" ).arg( data->thd * 100, 0, 'f', data->thd < 1 ? 1 : 0 ) : tr( "—" );
                else if ( data && extras[ i ] == EXTRA_NOTE )
                    text = data->note;
                table->item( row, column )->setText( text );
            }
        }
        return;
    }
    for ( int row = 0; row < statisticRows.size() && row < table->rowCount(); ++row ) {
        const auto [ channel, kind ] = statisticRows[ row ];
        const Measurements::Statistic &s = statistics[ channel ][ size_t( kind ) ];
        const Unit unit = units[ channel ];
        auto put = [ & ]( int column, const QString &text ) { table->item( row, column )->setText( text ); };
        put( STAT_CURRENT, lastData ? Measurements::format( kind, latest[ channel ][ kind ], unit ) : QString() );
        const bool any = s.count > 0;
        const double nan = std::numeric_limits< double >::quiet_NaN();
        put( STAT_MEAN, Measurements::format( kind, any ? s.mean : nan, unit ) );
        put( STAT_MIN, Measurements::format( kind, any ? s.minimum : nan, unit ) );
        put( STAT_MAX, Measurements::format( kind, any ? s.maximum : nan, unit ) );
        put( STAT_DEVIATION, Measurements::format( kind, s.count > 1 ? s.deviation() : nan, unit ) );
        put( STAT_COUNT, QString::number( s.count ) );
    }
}


void MeasurementPanel::showNew( std::shared_ptr< PPresult > analysedData ) {
    if ( !analysedData )
        return;
    accumulate( analysedData );
    lastData = analysedData;
    render();

    QString phaseText;
    QString detailText;
    if ( scope->voltage.size() >= 2 && analysedData->channelCount() >= 2 && scope->voltage[ 0 ].used && scope->voltage[ 1 ].used ) {
        const DataChannel *first = analysedData->data( 0 );
        const DataChannel *second = analysedData->data( 1 );
        if ( first && second && first->frequency > 0.0 &&
             std::abs( first->frequency - second->frequency ) / first->frequency < .02 ) {
            const double firstCrossing = risingMidCrossing( first );
            const double secondCrossing = risingMidCrossing( second );
            if ( firstCrossing >= 0.0 && secondCrossing >= 0.0 ) {
                const double period = 1.0 / first->frequency;
                double shift = std::fmod( secondCrossing - firstCrossing, period );
                if ( shift > period / 2.0 )
                    shift -= period;
                else if ( shift < -period / 2.0 )
                    shift += period;
                const double degrees = -shift / period * 360.0;
                phaseText = QStringLiteral( "Δφ  %1°" ).arg( degrees, 0, 'f', 2 );
                detailText =
                    tr( "CH2 %1 %2" )
                        .arg( shift > 0 ? tr( "lags" ) : tr( "leads" ), valueToString( std::abs( shift ), UNIT_SECONDS, 4 ) );
            }
        }
    }
    phaseDetail->setText( phaseText.isEmpty() ? tr( "Δφ —" ) : phaseText + QStringLiteral( "   " ) + detailText );

    if ( !scope->voltage.empty() )
        couplingLabel->setText( scope->hasACcoupling ? tr( "AC/DC coupling" ) : tr( "DC coupling" ) );
}


void MeasurementPanel::setSampling( bool running ) {
    captureState->setText( running ? tr( "Live · full acquisition" ) : tr( "Held acquisition" ) );
}


void MeasurementPanel::setStatisticsVisible( bool visible ) {
    view->measurementStatistics = visible;
    {
        QSignalBlocker blocker( statisticsButton );
        statisticsButton->setChecked( visible );
    }
    resetButton->setVisible( visible );
    rebuildTable();
}


void MeasurementPanel::resetStatistics() {
    for ( auto &channel : statistics )
        for ( auto &s : channel )
            s.reset();
    lastAccumulatedTag = 0;
    if ( lastMeasured )
        measureFrame( lastMeasured, true );
    render();
}


void MeasurementPanel::gateChanged() {
    for ( auto &channel : statistics )
        for ( auto &s : channel )
            s.reset();
    if ( lastMeasured )
        measureFrame( lastMeasured, true );
    render();
}


void MeasurementPanel::setGateCursors( bool on ) {
    view->measurementGateCursors = on;
    if ( on && !view->cursorsVisible )
        emit cursorsRequested();
    gate->setCurrentIndex( on && view->cursorsVisible ? 1 : 0 );
    gateChanged();
}


void MeasurementPanel::cursorsVisibilityChanged( bool visible ) {
    if ( !visible && view->measurementGateCursors ) {
        view->measurementGateCursors = false;
        gate->setCurrentIndex( 0 );
        gateChanged();
    } else if ( visible && view->measurementGateCursors ) {
        gate->setCurrentIndex( 1 );
        gateChanged();
    }
}


void MeasurementPanel::markersChanged() {
    if ( view->measurementGateCursors && view->cursorsVisible )
        gateChanged();
}
