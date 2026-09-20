// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QWidget>
#include <memory>

class PPresult;
struct DsoSettingsScope;
struct DsoSettingsView;

////////////////////////////////////////////////////////////////////////////////
/// \brief The "ACQUISITION OVERVIEW" ribbon above the plot.
///
/// Shows the whole capture compressed to a 33px strip, with the span between
/// the two markers - what the zoomed scope shows - outlined inside it.
///
/// It draws from PPresult::vaChannelVoltage, the same vertices the GL scope
/// draws, so no scaling of its own is needed: those are already in scope
/// coordinates. Per pixel column only a min/max pair is kept, which is what
/// makes a 10 k sample record legible at a few hundred pixels wide.
class OverviewStrip : public QWidget {
    Q_OBJECT

  public:
    OverviewStrip( DsoSettingsScope *scope, DsoSettingsView *view, QWidget *parent = nullptr );

  public slots:
    void showNew( std::shared_ptr< PPresult > analysedData );
    void markersChanged();

  protected:
    void paintEvent( QPaintEvent *event ) override;

  private:
    DsoSettingsScope *scope;
    DsoSettingsView *view;
    std::shared_ptr< PPresult > lastData;
};
