// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "hantekprotocol/types.h"
#include <QColor>
#include <QList>
#include <QPainterPath>
#include <QPointF>
#include <QWidget>
#include <memory>
class PPresult;
class QPainter;
struct DsoSettingsScope;
struct DsoSettingsView;

class ScopeCanvas : public QWidget {
    Q_OBJECT
  public:
    enum Handle {
        NO_HANDLE = -1,
        MARKER_A = 0,
        MARKER_B = 1,
        TRIGGER_POSITION = 2,
        TRIGGER_LEVEL = 3,
        LEVEL_1 = 4,
        LEVEL_2 = 5,
        XY_PAN = 6,
        CHANNEL_OFFSET = 10
    };
    struct ReadoutLine {
        QColor color;
        QString text;
    };
    struct Peak {
        bool valid = false;
        double frequency = 0;
        double level = 0;
    };
    Peak spectrumPeak( ChannelID channel ) const;

    ScopeCanvas( DsoSettingsScope *, DsoSettingsView *, QWidget *parent = nullptr );
    void refreshHandles();
    void setChannelVisible( ChannelID, bool );
    void setViewMode( int );
    void setGridVisible( bool );
    void setTraceIntensity( int );
    void setGridIntensity( int );
    void setBanner( const QString &text );
    QString banner() const { return bannerText; }
    bool exportSvg( const QString &path );
    std::shared_ptr< PPresult > data() const { return lastData; }
    QRectF plotRect() const;
    int handleAt( QPointF position ) const;
    QList< ReadoutLine > readout() const;
  public slots:
    void showNew( std::shared_ptr< PPresult > );
    void setTriggerPosition( double position );
  signals:
    void voltageOffsetChanged( ChannelID, double );
    void triggerPositionChanged( double );
    void triggerLevelChanged( ChannelID, double );
    void markersChanged();
    void voltageCursorsChanged();
    void gainStepRequested( ChannelID channel, int direction );
    void timebaseStepRequested( int direction );

  protected:
    void paintEvent( QPaintEvent * ) override;
    void mousePressEvent( QMouseEvent * ) override;
    void mouseMoveEvent( QMouseEvent * ) override;
    void mouseReleaseEvent( QMouseEvent * ) override;
    void mouseDoubleClickEvent( QMouseEvent * ) override;
    void wheelEvent( QWheelEvent * ) override;

  private:
    void paintScope( QPainter & );
    void moveHandle( QPointF );
    double leftDivision() const;
    double spanDivisions() const;
    double divisionToX( double division ) const;
    double divisionToY( double division ) const;
    double channelTagY( ChannelID channel ) const;
    double decibelToY( double decibel ) const;
    QString spectrumUnit() const;
    DsoSettingsScope *scope;
    DsoSettingsView *view;
    std::shared_ptr< PPresult > lastData;
    int mode = 0, dragging = NO_HANDLE;
    double grabOffset = 0;
    QPointF grabPoint;
    double grabX = 0, grabY = 0;
    int wheelRemainder = 0;
    QString bannerText;
    unsigned historyTag = ~0u;
    QSize historySize;
    QList< QList< QPainterPath > > trails;
};
