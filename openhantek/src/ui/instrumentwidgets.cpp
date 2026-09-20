// SPDX-License-Identifier: GPL-2.0-or-later

#include <QBoxLayout>
#include <QButtonGroup>
#include <QFontDatabase>
#include <QLabel>
#include <QSignalBlocker>
#include <QStyle>
#include <QToolButton>

#include "instrumentwidgets.h"


Segmented::Segmented( QWidget *parent ) : QWidget( parent ) {
    setObjectName( "segmented" );
    setSizePolicy( QSizePolicy::Preferred, QSizePolicy::Fixed );
    rowLayout = new QHBoxLayout( this );
    rowLayout->setContentsMargins( 0, 0, 0, 0 );
    rowLayout->setSpacing( 0 ); // segments share the divider drawn by the stylesheet
    group = new QButtonGroup( this );
    group->setExclusive( true );
}


void Segmented::addSegment( const QString &text, const QString &toolTip ) {
    QToolButton *segment = new QToolButton( this );
    segment->setText( text );
    segment->setCheckable( true );
    segment->setFocusPolicy( Qt::StrongFocus );
    segment->setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Fixed );
    if ( !toolTip.isEmpty() )
        segment->setToolTip( toolTip );
    // Only the first segment suppresses its left divider; the container draws
    // the outer border, so every other segment keeps one.
    segment->setProperty( "segFirst", segments.isEmpty() ? "true" : "false" );
    if ( segments.isEmpty() )
        segment->setChecked( true );

    const int index = segments.size();
    segments.append( segment );
    group->addButton( segment, index );
    rowLayout->addWidget( segment );
    connect( segment, &QToolButton::clicked, this, [ this, index ]() { emit activated( index ); } );
}


void Segmented::clear() {
    for ( QToolButton *segment : segments ) {
        group->removeButton( segment );
        rowLayout->removeWidget( segment );
        segment->deleteLater();
    }
    segments.clear();
}


int Segmented::count() const { return segments.size(); }


int Segmented::currentIndex() const { return group->checkedId(); }


void Segmented::setCurrentIndex( int index ) {
    if ( index < 0 || index >= segments.size() )
        return;
    QSignalBlocker blocker( group );
    segments.at( index )->setChecked( true );
}


namespace InstrumentUi {

QFont monoFont( int pixelSize ) {
    QFont font = QFontDatabase::systemFont( QFontDatabase::FixedFont );
    font.setPixelSize( pixelSize );
    // Digits must not jitter as a reading changes, which is the whole point of
    // using a mono face for the numbers in the first place.
    font.setStyleHint( QFont::Monospace );
    return font;
}


QLabel *label( const QString &text, const char *objectName ) {
    QLabel *created = new QLabel( text );
    created->setObjectName( QString::fromLatin1( objectName ) );
    return created;
}


QLabel *eyebrow( const QString &text ) { return label( text, "eyebrow" ); }
QLabel *tinyLabel( const QString &text ) { return label( text, "tinyLabel" ); }
QLabel *monoValue( const QString &text ) { return label( text, "monoValue" ); }
QLabel *badge( const QString &text ) { return label( text, "badge" ); }
QLabel *faint( const QString &text ) { return label( text, "faintLabel" ); }


QLabel *monoInfo( const QString &text ) {
    QLabel *created = label( text, "monoInfo" );
    created->setFont( monoFont( 10 ) );
    return created;
}


QWidget *sectionBar( const QString &title, QWidget *trailing, bool tall ) {
    QWidget *bar = new QWidget();
    bar->setObjectName( tall ? "sectionBarTall" : "sectionBar" );
    QHBoxLayout *layout = new QHBoxLayout( bar );
    layout->setContentsMargins( 11, 0, 11, 0 );
    layout->setSpacing( 8 );
    layout->addWidget( eyebrow( title ) );
    layout->addStretch( 1 );
    if ( trailing )
        layout->addWidget( trailing );
    return bar;
}


QWidget *hairline() {
    QWidget *line = new QWidget();
    line->setObjectName( "hairline" );
    line->setFixedHeight( 1 );
    line->setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Fixed );
    return line;
}


static QToolButton *makeButton( const QString &text, const QString &toolTip, const char *objectName ) {
    QToolButton *button = new QToolButton();
    button->setObjectName( QString::fromLatin1( objectName ) );
    button->setText( text );
    button->setToolButtonStyle( Qt::ToolButtonTextBesideIcon );
    button->setCursor( Qt::ArrowCursor );
    if ( !toolTip.isEmpty() )
        button->setToolTip( toolTip );
    return button;
}


QToolButton *toolButton( const QString &text, const QString &toolTip ) {
    return makeButton( text, toolTip, "toolButton" );
}


QToolButton *quietButton( const QString &text, const QString &toolTip ) {
    return makeButton( text, toolTip, "quietButton" );
}


QToolButton *railButton( const QString &toolTip ) {
    QToolButton *button = makeButton( QString(), toolTip, "railButton" );
    button->setToolButtonStyle( Qt::ToolButtonIconOnly );
    button->setCheckable( true );
    return button;
}


QWidget *stretchSpacer() {
    QWidget *spacer = new QWidget();
    spacer->setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Preferred );
    spacer->setAttribute( Qt::WA_TransparentForMouseEvents );
    return spacer;
}

} // namespace InstrumentUi
