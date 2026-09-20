// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "hantekprotocol/types.h"
#include <QList>
#include <QPainterPath>
#include <QPointF>
#include <QWidget>
#include <memory>
class PPresult;
class QPainter;
struct DsoSettingsScope;
struct DsoSettingsView;

// One vector drawing path for the on-screen instrument and its SVG export.
// Samples remain in volts/seconds, so changing ranges also works while stopped.
class ScopeCanvas : public QWidget {
    Q_OBJECT
  public:
    ScopeCanvas( DsoSettingsScope *, DsoSettingsView *, QWidget *parent = nullptr );
    void refreshHandles();
    void setChannelVisible( ChannelID, bool );
    void setViewMode( int );
    void setGridVisible( bool );
    void setTraceIntensity( int );
    void setGridIntensity( int );
    bool exportSvg( const QString &path );
    std::shared_ptr< PPresult > data() const { return lastData; }
    QRectF plotRect() const;
  public slots:
    void showNew( std::shared_ptr< PPresult > );
  signals:
    void voltageOffsetChanged( ChannelID, double );
    void triggerPositionChanged( double );
    void triggerLevelChanged( ChannelID, double );
    void markersChanged();

  protected:
    void paintEvent( QPaintEvent * ) override;
    void mousePressEvent( QMouseEvent * ) override;
    void mouseMoveEvent( QMouseEvent * ) override;
    void mouseReleaseEvent( QMouseEvent * ) override;

  private:
    void paintScope( QPainter & );
    void moveHandle( QPointF );
    DsoSettingsScope *scope;
    DsoSettingsView *view;
    std::shared_ptr< PPresult > lastData;
    int mode = 0, dragging = -1, traceIntensity = 90, gridIntensity = 35;
    bool gridVisible = true;
    unsigned historyTag = ~0u;
    QSize historySize;
    QList< QList< QPainterPath > > trails;
};
