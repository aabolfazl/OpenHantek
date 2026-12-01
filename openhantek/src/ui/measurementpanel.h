// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QList>
#include <QWidget>
#include <array>
#include <memory>
#include <vector>

#include "hantekprotocol/types.h"
#include "post/measurements.h"

class PPresult;
class QLabel;
class QMenu;
class QTableWidget;
class QToolButton;
class Segmented;
struct DsoSettingsScope;
struct DsoSettingsView;

class MeasurementPanel : public QWidget {
    Q_OBJECT

  public:
    MeasurementPanel( DsoSettingsScope *scope, DsoSettingsView *view, QWidget *parent = nullptr );

    void accumulate( const std::shared_ptr< PPresult > &analysedData );
    const Measurements::Values &values( ChannelID channel ) const { return latest[ channel ]; }
    const Measurements::Statistic &statistic( ChannelID channel, Measurements::Kind kind ) const {
        return statistics[ channel ][ size_t( kind ) ];
    }
    QList< Measurements::Kind > selection() const { return selected; }
    void setSelection( const QList< Measurements::Kind > &kinds );

  public slots:
    void showNew( std::shared_ptr< PPresult > analysedData );
    void channelUsedChanged();
    void setSampling( bool running );
    void setStatisticsVisible( bool visible );
    void resetStatistics();
    void cursorsVisibilityChanged( bool visible );
    void setGateCursors( bool gate );
    void markersChanged();

  signals:
    void cursorsRequested();

  protected:
    void resizeEvent( QResizeEvent *event ) override;

  private:
    void updateDensity();
    void rebuildTable();
    void render();
    void fillMenu();
    void saveSelection();
    void measureFrame( const std::shared_ptr< PPresult > &data, bool addToStatistics );
    void gateChanged();

    DsoSettingsScope *scope;
    DsoSettingsView *view;
    QTableWidget *table;
    QLabel *captureState;
    QLabel *phaseLabel;
    QLabel *phaseDetail;
    QLabel *couplingLabel;
    QToolButton *statisticsButton;
    QToolButton *resetButton;
    QToolButton *addButton;
    Segmented *gate;
    QMenu *menu;

    QList< int > analysisColumns() const;
    QList< Measurements::Kind > selected;
    QList< int > extras;
    std::vector< Measurements::Values > latest;
    std::vector< Unit > units;
    std::vector< std::array< Measurements::Statistic, Measurements::KindCount > > statistics;
    std::shared_ptr< PPresult > lastData;
    std::shared_ptr< PPresult > lastMeasured;
    unsigned lastAccumulatedTag = 0;
    QList< QPair< ChannelID, Measurements::Kind > > statisticRows;
};
