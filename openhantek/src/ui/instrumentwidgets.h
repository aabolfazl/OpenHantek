// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QComboBox>
#include <QFont>
#include <QIcon>
#include <QList>
#include <QString>
#include <QWidget>
#include <vector>

class QBoxLayout;
class QLabel;
class QToolButton;
class QButtonGroup;
class QMenu;

class InstrumentComboBox : public QComboBox {
  public:
    explicit InstrumentComboBox( QWidget *parent = nullptr );
    void showPopup() override;
};

class Segmented : public QWidget {
    Q_OBJECT

  public:
    explicit Segmented( QWidget *parent = nullptr );

    void addSegment( const QString &text, const QString &toolTip = QString() );
    void clear();
    void setSegmentIcon( int index, const QString &name );

    int count() const;
    int currentIndex() const;
    void setCurrentIndex( int index );

  signals:
    void activated( int index );

  private:
    QBoxLayout *rowLayout;
    QButtonGroup *group;
    QList< QToolButton * > segments;
};


namespace InstrumentUi {

QFont monoFont( int pixelSize );
QIcon vectorIcon( const QString &name, int role = 0 );
void setVectorIcon( QToolButton *button, const QString &name );
QToolButton *iconButton( const QString &icon, const QString &toolTip, int size = 18 );
QToolButton *pillButton( const QString &text, const QString &icon, const QString &toolTip, bool primary = false );
void refreshVectorIcons( QWidget *root );
QMenu *popupMenu( QWidget *parent );

QLabel *label( const QString &text, const char *objectName );
QLabel *eyebrow( const QString &text );
QLabel *tinyLabel( const QString &text );
QLabel *monoInfo( const QString &text );
QLabel *monoValue( const QString &text );
QLabel *badge( const QString &text );
QLabel *faint( const QString &text );

QWidget *sectionBar( const QString &title, QWidget *trailing = nullptr, bool tall = false );

QWidget *hairline();

QToolButton *toolButton( const QString &text, const QString &toolTip = QString() );
QToolButton *quietButton( const QString &text, const QString &toolTip = QString() );
QToolButton *railButton( const QString &toolTip );

QWidget *stretchSpacer();

const std::vector< double > &timebaseSteps();

}
