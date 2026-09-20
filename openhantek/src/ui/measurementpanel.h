// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QVariantAnimation>
#include <QWidget>
#include <memory>
#include <vector>

#include "hantekprotocol/types.h"

class PPresult;
class QLabel;
class QTableWidget;
struct DsoSettingsScope;
struct DsoSettingsView;

////////////////////////////////////////////////////////////////////////////////
/// \brief The "Measurements" panel below the plot.
///
/// One row per channel with the five readings the design shows, plus the
/// channel-to-channel phase line underneath. Every value already exists on
/// DataChannel after post processing, so this only formats and lays out.
class MeasurementPanel : public QWidget {
    Q_OBJECT

  public:
    MeasurementPanel( DsoSettingsScope *scope, DsoSettingsView *view, QWidget *parent = nullptr );

  public slots:
    void showNew( std::shared_ptr< PPresult > analysedData );
    /// \brief Grey out the row of a channel that has been switched off.
    void channelUsedChanged();
    void setSampling( bool running );

  private:
    void rebuildRows();

    DsoSettingsScope *scope;
    DsoSettingsView *view;
    QTableWidget *table;
    QVariantAnimation rowMotion;
    bool mathVisible = true;
    int mathHeight = 28;
    void setMathHeight( int height );
    QLabel *captureState;
    QLabel *phaseLabel;
    QLabel *phaseDetail;
    QLabel *couplingLabel;
};
