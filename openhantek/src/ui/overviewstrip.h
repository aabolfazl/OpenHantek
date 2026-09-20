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
/// the viewport outlined inside it. Dragging pans/resizes that viewport without
/// moving the independent measurement cursors.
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

  signals:
    void viewportChanged();

  protected:
    void paintEvent( QPaintEvent *event ) override;
    void mousePressEvent( QMouseEvent *event ) override;
    void mouseMoveEvent( QMouseEvent *event ) override;
    void mouseReleaseEvent( QMouseEvent *event ) override;
    void mouseDoubleClickEvent( QMouseEvent *event ) override;
    void keyPressEvent( QKeyEvent *event ) override;

  private:
    DsoSettingsScope *scope;
    DsoSettingsView *view;
    std::shared_ptr< PPresult > lastData;
    void moveSelection( double x );
    double divisionAt( double x ) const;
    int drag = 0; // 1: pan, 2: left edge, 3: right edge
    double anchor = 0, initialLeft = 0, initialRight = 0;
};
