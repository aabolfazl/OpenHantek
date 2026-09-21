// SPDX-License-Identifier: GPL-2.0-or-later

#include <QBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QTableWidget>

#include <cmath>

#include "measurementpanel.h"

#include "instrumenttheme.h"
#include "instrumentwidgets.h"
#include "post/ppresult.h"
#include "scopesettings.h"
#include "utils/printutils.h"
#include "viewsettings.h"

using namespace InstrumentUi;

enum MeasurementColumn { COL_CHANNEL = 0, COL_FREQUENCY, COL_PEAK_PEAK, COL_RMS, COL_PERIOD, COL_COUNT };


/// \brief Time of the trace's first upward crossing of its own mid level.
///
/// The mid level rather than zero, so the crossing is found whatever DC offset
/// the signal carries. The crossing is interpolated between the two straddling
/// samples: at 1 MSa/s a whole sample is a microsecond, which is coarse enough
/// to swamp the phase reading it feeds. Negative when there is no crossing.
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

    QVBoxLayout *outer = new QVBoxLayout( this );
    outer->setContentsMargins( 0, 0, 0, 0 );
    outer->setSpacing( 0 );

    captureState = faint( tr( "Live · full acquisition" ) );
    outer->addWidget( sectionBar( tr( "Measurements" ), captureState, true ) );

    table = new QTableWidget();
    table->setObjectName( "measurementTable" );
    table->setColumnCount( COL_COUNT );
    table->setHorizontalHeaderLabels( { tr( "Channel" ), tr( "Frequency" ), tr( "Peak–peak" ), tr( "RMS" ), tr( "Period" ) } );
    table->verticalHeader()->setVisible( false );
    table->setSelectionMode( QAbstractItemView::NoSelection );
    table->setEditTriggers( QAbstractItemView::NoEditTriggers );
    table->setFocusPolicy( Qt::NoFocus );
    table->setShowGrid( true );
    table->setAlternatingRowColors( true );
    table->setFrameShape( QFrame::NoFrame );
    table->setVerticalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
    table->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
    table->horizontalHeader()->setSectionResizeMode( QHeaderView::Stretch );
    table->horizontalHeader()->setSectionResizeMode( 0, QHeaderView::Fixed );
    table->setColumnWidth( 0, 105 );
    table->horizontalHeader()->setDefaultAlignment( Qt::AlignRight | Qt::AlignVCenter );
    table->horizontalHeaderItem( 0 )->setTextAlignment( Qt::AlignLeft | Qt::AlignVCenter );
    table->horizontalHeader()->setHighlightSections( false );
    table->horizontalHeader()->setFixedHeight( 23 );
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

    table->verticalHeader()->setMinimumSectionSize( 0 );
    rebuildRows();
    channelUsedChanged();
}


void MeasurementPanel::rebuildRows() {
    const InstrumentTheme &theme = instrumentTheme();
    table->setRowCount( int( scope->voltage.size() ) );
    for ( ChannelID channel = 0; channel < scope->voltage.size(); ++channel ) {
        const int row = int( channel );
        table->setRowHeight( row, 28 );
        for ( int column = 0; column < COL_COUNT; ++column ) {
            QTableWidgetItem *item = new QTableWidgetItem();
            item->setTextAlignment( column == COL_CHANNEL ? ( Qt::AlignLeft | Qt::AlignVCenter )
                                                          : ( Qt::AlignRight | Qt::AlignVCenter ) );
            table->setItem( row, column, item );
        }
        QTableWidgetItem *nameItem = table->item( row, COL_CHANNEL );
        nameItem->setText( scope->voltage[ channel ].name );
        nameItem->setForeground( theme.channel( channel ) );
    }
    // The table never scrolls: it is sized to exactly the rows it has, so the
    // panel takes only the height it needs and the plot keeps the rest.
    table->setFixedHeight( 23 + 28 * int( scope->voltage.size() ) );
}


void MeasurementPanel::channelUsedChanged() {
    const InstrumentTheme &theme = instrumentTheme();
    const bool target = !scope->voltage.empty() && scope->voltage.back().used;
    if ( target != mathVisible ) {
        mathVisible = target;
        // Deliberately not animated. This panel sits below the plot, and the
        // plot is the widget with the stretch - so growing this panel shrinks
        // the plot and this panel's top edge travels *upwards*. Animating it
        // therefore read as the MATH row opening in two directions at once,
        // because the inspector's own card reveal grows downwards at the same
        // time. One row appearing is not worth a second, contradictory motion.
        setMathHeight( target ? 28 : 0 );
    }
    for ( ChannelID channel = 0; channel < scope->voltage.size(); ++channel ) {
        const bool used = scope->voltage[ channel ].used;
        for ( int column = 0; column < COL_COUNT; ++column ) {
            QTableWidgetItem *item = table->item( int( channel ), column );
            if ( !item )
                continue;
            if ( column == COL_CHANNEL )
                item->setForeground( used ? theme.channel( channel ) : theme.faint );
            else {
                item->setForeground( used ? theme.ink : theme.faint );
                if ( !used )
                    item->setText( QString() );
            }
        }
    }
}


void MeasurementPanel::setMathHeight( int height ) {
    mathHeight = height;
    const int row = table->rowCount() - 1;
    if ( row < 0 )
        return;
    table->setRowHidden( row, height == 0 );
    if ( height > 0 )
        table->setRowHeight( row, height );
    table->setFixedHeight( 23 + 28 * row + height );
}


void MeasurementPanel::showNew( std::shared_ptr< PPresult > analysedData ) {
    if ( !analysedData )
        return;

    for ( ChannelID channel = 0; channel < scope->voltage.size(); ++channel ) {
        const int row = int( channel );
        if ( row >= table->rowCount() )
            break;
        const DataChannel *data = channel < analysedData->channelCount() ? analysedData->data( channel ) : nullptr;
        const bool used = scope->voltage[ channel ].used;

        if ( !data || !used ) {
            for ( int column = COL_FREQUENCY; column < COL_COUNT; ++column )
                table->item( row, column )->setText( QString() );
            continue;
        }

        const Unit unit = data->voltageUnit;
        table->item( row, COL_FREQUENCY )->setText( valueToString( data->frequency, UNIT_HERTZ, 4 ) );
        table->item( row, COL_PEAK_PEAK )->setText( valueToString( data->vmax - data->vmin, unit, 4 ) );
        table->item( row, COL_RMS )->setText( valueToString( data->rms, unit, 4 ) );
        // Period is the reciprocal of the measured frequency; with no periodic
        // signal the frequency is 0 and there is no period to report.
        table->item( row, COL_PERIOD )
            ->setText( data->frequency > 0.0 ? valueToString( 1.0 / data->frequency, UNIT_SECONDS, 4 ) : QString() );
    }
    channelUsedChanged();

    // Phase between the first two channels. Both traces start from the same
    // trigger, so comparing where each first crosses its own mid level gives
    // the shift directly. Blanked rather than guessed when either channel is
    // off or has no periodic signal to refer the shift to.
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
                // Fold into a single period and report the shorter direction,
                // so a small lag never reads as a nearly whole cycle of lead.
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
