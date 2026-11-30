// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QWidget>
#include <memory>

class PPresult;
struct DsoSettingsScope;
struct DsoSettingsView;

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
    int drag = 0;
    double anchor = 0, initialLeft = 0, initialRight = 0;
};
