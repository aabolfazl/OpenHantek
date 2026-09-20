// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QFont>
#include <QList>
#include <QString>
#include <QWidget>

class QBoxLayout;
class QLabel;
class QToolButton;
class QButtonGroup;

////////////////////////////////////////////////////////////////////////////////
/// \brief A row of mutually exclusive buttons drawn as one joined control.
///
/// Used wherever the design shows two or three equally weighted choices side by
/// side - view mode, trigger mode, edge - instead of hiding them in a combo box.
class Segmented : public QWidget {
    Q_OBJECT

  public:
    explicit Segmented( QWidget *parent = nullptr );

    void addSegment( const QString &text, const QString &toolTip = QString() );
    void clear();

    int count() const;
    int currentIndex() const;
    /// \brief Select a segment without emitting activated().
    void setCurrentIndex( int index );

  signals:
    /// \brief A segment was chosen by the user; setCurrentIndex() is silent.
    void activated( int index );

  private:
    QBoxLayout *rowLayout;
    QButtonGroup *group;
    QList< QToolButton * > segments;
};


/// \brief Small builders for the recurring pieces of the design.
///
/// These set object names rather than inline styles, so every rule stays in
/// res/style/instrument.qss and both themes are handled in one place.
namespace InstrumentUi {

/// \brief The monospaced face used for every numeric readout.
QFont monoFont( int pixelSize );

QLabel *label( const QString &text, const char *objectName );
QLabel *eyebrow( const QString &text );      ///< 11px semibold section title
QLabel *tinyLabel( const QString &text );    ///< 11px muted control label
QLabel *monoInfo( const QString &text );     ///< 10px muted readout
QLabel *monoValue( const QString &text );    ///< 11px ink readout
QLabel *badge( const QString &text );        ///< hairline-boxed tag: DEMO, LIVE
QLabel *faint( const QString &text );        ///< 10px tertiary hint

/// \brief The tinted strip that heads a panel or an inspector group.
/// \param trailing optional right aligned widget, e.g. a badge
/// \param tall 27px as used by panels, instead of the 25px inspector variant
QWidget *sectionBar( const QString &title, QWidget *trailing = nullptr, bool tall = false );

/// \brief A 1px separator in the "soft" hairline colour.
QWidget *hairline();

/// \brief A bordered button for the tool bar.
QToolButton *toolButton( const QString &text, const QString &toolTip = QString() );
/// \brief A borderless button for secondary tool bar actions.
QToolButton *quietButton( const QString &text, const QString &toolTip = QString() );
/// \brief A square icon button for the left rail.
QToolButton *railButton( const QString &toolTip );

/// \brief An expanding spacer for a horizontal layout.
QWidget *stretchSpacer();

} // namespace InstrumentUi
