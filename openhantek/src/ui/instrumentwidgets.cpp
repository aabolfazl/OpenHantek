// SPDX-License-Identifier: GPL-2.0-or-later

#include <QBoxLayout>
#include <QButtonGroup>
#include <QFontDatabase>
#include <QLabel>
#include <QSignalBlocker>
#include <QStyle>
#include <QToolButton>

#include "instrumenttheme.h"
#include "instrumentwidgets.h"
#include <QHash>
#include <QIconEngine>
#include <QListView>
#include <QMenu>
#include <QPainter>
#include <QProxyStyle>
#include <QStyleFactory>
#include <QStyledItemDelegate>
#include <QSvgRenderer>

namespace {
class PopupStyle final : public QProxyStyle {
  public:
    PopupStyle() : QProxyStyle( QStyleFactory::create( "Fusion" ) ) {}
    int styleHint( StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *result ) const override {
        if ( hint == SH_ComboBox_PopupFrameStyle )
            return QFrame::NoFrame;
        if ( hint == SH_ComboBox_Popup )
            return false;
        return QProxyStyle::styleHint( hint, option, widget, result );
    }
    int pixelMetric( PixelMetric metric, const QStyleOption *option, const QWidget *widget ) const override {
        if ( metric == PM_SmallIconSize )
            return 16;
        return QProxyStyle::pixelMetric( metric, option, widget );
    }
};
class ChoiceDelegate final : public QStyledItemDelegate {
  public:
    explicit ChoiceDelegate( QComboBox *box ) : QStyledItemDelegate( box ), box( box ) {}
    QSize sizeHint( const QStyleOptionViewItem &, const QModelIndex &index ) const override {
        return QSize( QFontMetrics( InstrumentUi::monoFont( 11 ) ).horizontalAdvance( index.data().toString() ) + 50, 28 );
    }
    void paint( QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index ) const override {
        const auto &t = instrumentTheme();
        p->save();
        p->setRenderHint( QPainter::Antialiasing );
        const auto r = QRectF( option.rect ).adjusted( 3, 1, -3, -1 );
        p->setPen( Qt::NoPen );
        p->setBrush( option.state & QStyle::State_Selected ? t.selection : t.raised );
        p->drawRoundedRect( r, 4, 4 );
        p->setPen( t.ink );
        p->setFont( InstrumentUi::monoFont( 11 ) );
        p->drawText( r.adjusted( 27, 0, -10, 0 ), Qt::AlignVCenter | Qt::AlignLeft, index.data().toString() );
        if ( index.row() == box->currentIndex() ) {
            p->setPen( QPen( t.ink, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin ) );
            const auto c = r.center();
            p->drawPolyline( QPolygonF{ QPointF( r.left() + 9, c.y() ), QPointF( r.left() + 12, c.y() + 3 ),
                                        QPointF( r.left() + 18, c.y() - 4 ) } );
        }
        p->restore();
    }

  private:
    QComboBox *box;
};
}

InstrumentComboBox::InstrumentComboBox( QWidget *parent ) : QComboBox( parent ) {
    auto *popupStyle = new PopupStyle();
    popupStyle->setParent( this );
    setStyle( popupStyle );
    auto *list = new QListView( this );
    list->setObjectName( "choiceList" );
    list->setUniformItemSizes( true );
    list->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
    list->setVerticalScrollMode( QAbstractItemView::ScrollPerPixel );
    setView( list );
    QWidget *popup = list->window();
    popup->setObjectName( "choicePopup" );
    popup->setWindowFlag( Qt::FramelessWindowHint );
    popup->setAttribute( Qt::WA_TranslucentBackground );
    popup->setAutoFillBackground( false );
    if ( auto *frame = qobject_cast< QFrame * >( popup ) )
        frame->setFrameShape( QFrame::NoFrame );
    setItemDelegate( new ChoiceDelegate( this ) );
    setMaxVisibleItems( 10 );
}
void InstrumentComboBox::showPopup() {
    if ( count() < 2 )
        return;
    int width = this->width();
    for ( int i = 0; i < count(); ++i )
        width = std::max( width, itemDelegate()->sizeHint( {}, model()->index( i, 0 ) ).width() + 12 );
    view()->setMinimumWidth( width );
    QComboBox::showPopup();
}

QMenu *InstrumentUi::popupMenu( QWidget *parent ) {
    auto *menu = new QMenu( parent );
    menu->setObjectName( "instrumentMenu" );
    menu->setWindowFlag( Qt::FramelessWindowHint );
    menu->setAttribute( Qt::WA_TranslucentBackground );
    menu->setAutoFillBackground( false );
    auto *style = new PopupStyle();
    style->setParent( menu );
    menu->setStyle( style );
    return menu;
}


Segmented::Segmented( QWidget *parent ) : QWidget( parent ) {
    setObjectName( "segmented" );
    setAttribute( Qt::WA_StyledBackground, true );
    setSizePolicy( QSizePolicy::Preferred, QSizePolicy::Fixed );
    rowLayout = new QHBoxLayout( this );
    rowLayout->setContentsMargins( 0, 0, 0, 0 );
    rowLayout->setSpacing( 0 );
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
    segment->setProperty( "segFirst", segments.isEmpty() ? "true" : "false" );
    if ( segments.isEmpty() )
        segment->setChecked( true );

    const int index = segments.size();
    segments.append( segment );
    group->addButton( segment, index );
    rowLayout->addWidget( segment );
    connect( segment, &QToolButton::toggled, this, [ this, index ]( bool checked ) {
        if ( checked )
            emit activated( index );
    } );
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
    QSignalBlocker blocker( segments.at( index ) );
    segments.at( index )->setChecked( true );
}


void Segmented::setSegmentIcon( int index, const QString &name ) {
    if ( index < 0 || index >= segments.size() )
        return;
    InstrumentUi::setVectorIcon( segments[ index ], name );
    segments[ index ]->setToolButtonStyle( Qt::ToolButtonTextBesideIcon );
}

namespace InstrumentUi {

QFont monoFont( int pixelSize ) {
    QFont font = QFontDatabase::systemFont( QFontDatabase::FixedFont );
    font.setPixelSize( pixelSize );
    font.setStretch( 100 );
#ifdef Q_OS_MACOS
    font.setFamily( "Menlo" );
#endif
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
QLabel *badge( const QString &text ) {
    auto *b = label( text, "badge" );
    b->setFixedHeight( 16 );
    b->setAlignment( Qt::AlignCenter );
    return b;
}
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


QToolButton *toolButton( const QString &text, const QString &toolTip ) { return makeButton( text, toolTip, "toolButton" ); }


QToolButton *quietButton( const QString &text, const QString &toolTip ) { return makeButton( text, toolTip, "quietButton" ); }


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


const std::vector< double > &timebaseSteps() {
    static const std::vector< double > steps = { 1e-7, 2e-7, 5e-7, 1e-6, 2e-6, 5e-6, 1e-5, 2e-5, 5e-5, 1e-4, 2e-4, 5e-4,
                                                 1e-3, 2e-3, 5e-3, 1e-2, 2e-2, 5e-2, .1,   .2,   .5,   1.,   2.,   5.,   10. };
    return steps;
}

}

namespace {
QByteArray iconSvg( const QString &name ) {
    static const QHash< QString, QByteArray > shapes = {
        { "image",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><rect x="3" y="4" width="18" height="16" rx="2"/><circle cx="8" cy="9" r="1.5"/><path d="m3 17 6-5 4 3 4-6 4 5"/></svg>)svg" },
        { "table",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><rect x="3" y="4" width="18" height="16" rx="2"/><path d="M3 10h18M9 10v10M15 10v10M3 15h18"/></svg>)svg" },
        { "code",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="m8 6-5 6 5 6m8-12 5 6-5 6m-3-15-2 18"/></svg>)svg" },
        { "print",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M7 8V3h10v5M7 17H3V9h18v8h-4M7 14h10v7H7zM17 11h1"/></svg>)svg" },
        { "wave",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M2 12h3c2 0 2-8 5-8s2 16 5 16 3-8 5-8h2"/></svg>)svg" },
        { "pause",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M8 5v14M16 5v14" stroke-width="3"/></svg>)svg" },
        { "play",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="m8 5 11 7-11 7Z" fill="@color" stroke="none"/></svg>)svg" },
        { "single",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M3 16h5V8h8v8h5M20 5v3"/></svg>)svg" },
        { "auto",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="m13 2-9 12h7l-1 8 10-13h-8Z"/></svg>)svg" },
        { "spectrum",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M3 19V15m4 4V10m5 9V3m5 16V9m4 10v-5"/></svg>)svg" },
        { "xy",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M4 3v17h17"/><ellipse cx="13" cy="11" rx="4" ry="8" transform="rotate(40 13 11)"/></svg>)svg" },
        { "export",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M12 15V3m-4 4 4-4 4 4M5 12v8h14v-8"/></svg>)svg" },
        { "panel",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><rect x="3" y="4" width="18" height="16" rx="2"/><path d="M15 4v16"/></svg>)svg" },
        { "cursor",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M6 3v18M18 3v18M3 8h18M3 16h18" stroke-dasharray="2 3"/><path d="M4 3h4m8 18h4"/></svg>)svg" },
        { "zoom",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><circle cx="10" cy="10" r="6"/><path d="m15 15 6 6M7 10h6m-3-3v6"/></svg>)svg" },
        { "fit",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M3 9V3h6m6 0h6v6M3 15v6h6m6 0h6v-6"/></svg>)svg" },
        { "grid",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><rect x="3" y="3" width="18" height="18" rx="2"/><path d="M9 3v18m6-18v18M3 9h18M3 15h18"/></svg>)svg" },
        { "help",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="9"/><path d="M9.5 9a2.5 2.5 0 0 1 5 0c0 2-2.5 2-2.5 4m0 3v.1"/></svg>)svg" },
        { "chev",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="m8 10 4 4 4-4"/></svg>)svg" },
        { "trigger",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M3 17h7V7h11m-15 5 4-4 4 4"/></svg>)svg" },
        { "rise",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M3 18h8V6h10m-14 5 4-5 4 5"/></svg>)svg" },
        { "fall",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M3 6h8v12h10m-14-5 4 5 4-5"/></svg>)svg" },
        { "usb",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M12 21V3m-3 3 3-3 3 3M12 15l-5-4V8m5 10 5-5V9"/><circle cx="7" cy="6" r="2"/><path d="M15 6h4v3h-4Z"/></svg>)svg" },
        { "clock",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="8"/><path d="M12 7v5l3 2"/></svg>)svg" },
        { "close",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="m6 6 12 12M6 18 18 6"/></svg>)svg" },
        { "camera",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M3 7h5l2-3h4l2 3h5v13H3Z"/><circle cx="12" cy="13" r="4"/></svg>)svg" },
        { "file",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M5 3h9l5 5v13H5Zm9 0v6h5M8 13h8m-8 4h8"/></svg>)svg" },
        { "sliders",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M3 6h5m5 0h8M3 12h11m5 0h2M3 18h3m5 0h10"/><circle cx="10" cy="6" r="2"/><circle cx="16" cy="12" r="2"/><circle cx="8" cy="18" r="2"/></svg>)svg" },
        { "sun",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="4"/><path d="M12 1v3m0 16v3M1 12h3m16 0h3M4 4l2 2m12 12 2 2M4 20l2-2M18 6l2-2"/></svg>)svg" },
        { "moon",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M20 15.5A8.5 8.5 0 0 1 8.5 4 8.5 8.5 0 1 0 20 15.5Z"/></svg>)svg" },
        { "check",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 16 16" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="m3 8 3 3 7-7"/></svg>)svg" },
        { "plus",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M12 5v14M5 12h14"/></svg>)svg" },
        { "reset",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M4 12a8 8 0 1 0 2.5-5.8M4 4v4h4"/></svg>)svg" },
        { "stats",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M3 20h18M6 16V9m6 7V4m6 12v-5"/><path d="M4 9h4m2-5h4m2 7h4"/></svg>)svg" },
        { "level",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M3 7h18M3 17h18" stroke-dasharray="2 3"/><path d="M12 9v6m-2-4 2-2 2 2m-4 2 2 2 2-2"/></svg>)svg" },
        { "folder",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M3 6a1 1 0 0 1 1-1h5l2 2h9a1 1 0 0 1 1 1v10a1 1 0 0 1-1 1H4a1 1 0 0 1-1-1Z"/><path d="M3 10h18"/></svg>)svg" },
        { "save",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M5 3h11l4 4v13a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1V4a1 1 0 0 1 1-1Z"/><path d="M8 3v5h7V3M7 21v-7h10v7"/></svg>)svg" },
        { "book",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M12 6c-2-1.5-5-2-8-2v14c3 0 6 .5 8 2 2-1.5 5-2 8-2V4c-3 0-6 .5-8 2Zm0 0v14"/></svg>)svg" },
        { "minus",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M5 12h14"/></svg>)svg" },
        { "glow",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M2 12h3c2 0 2-7 5-7s2 14 5 14 3-7 5-7h2"/><path d="M2 15h3c2 0 2-7 5-7s2 14 5 14" stroke-opacity=".4"/></svg>)svg" },
        { "histogram",
          R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="@color" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M3 20h18"/><rect x="5" y="14" width="3" height="6"/><rect x="10.5" y="5" width="3" height="15"/><rect x="16" y="10" width="3" height="10"/></svg>)svg" },
    };
    return shapes.value( name );
}
class VectorIconEngine final : public QIconEngine {
  public:
    VectorIconEngine( QString n, int role ) : name( std::move( n ) ), role( role ) {}
    QIconEngine *clone() const override { return new VectorIconEngine( name, role ); }
    void paint( QPainter *p, const QRect &r, QIcon::Mode mode, QIcon::State ) override {
        auto svg = iconSvg( name );
        const auto &t = instrumentTheme();
        const QColor color = mode == QIcon::Disabled ? t.faint : role == 1 ? t.onPrimary : role == 2 ? t.ink : t.muted;
        svg.replace( "@color", color.name().toUtf8() );
        QSvgRenderer renderer( svg );
        renderer.render( p, QRectF( r ) );
    }
    QPixmap pixmap( const QSize &s, QIcon::Mode m, QIcon::State st ) override { return scaledPixmap( s, m, st, 1.0 ); }
    QPixmap scaledPixmap( const QSize &s, QIcon::Mode m, QIcon::State st, qreal scale ) override {
        QPixmap pm( s * std::max( scale, 1.0 ) );
        pm.fill( Qt::transparent );
        QPainter p( &pm );
        paint( &p, QRect( QPoint(), pm.size() ), m, st );
        p.end();
        pm.setDevicePixelRatio( std::max( scale, 1.0 ) );
        return pm;
    }

  private:
    QString name;
    int role;
};
}
namespace InstrumentUi {
QIcon vectorIcon( const QString &name, int role ) { return QIcon( new VectorIconEngine( name, role ) ); }
void setVectorIcon( QToolButton *b, const QString &name ) {
    b->setProperty( "vectorIcon", name );
    b->setIcon( vectorIcon( name, b->property( "vectorIconRole" ).toInt() ) );
    const int size = b->property( "vectorIconSize" ).isValid() ? b->property( "vectorIconSize" ).toInt() : 15;
    b->setIconSize( QSize( size, size ) );
}
QToolButton *iconButton( const QString &icon, const QString &toolTip, int size ) {
    QToolButton *button = new QToolButton();
    button->setObjectName( "iconButton" );
    button->setToolButtonStyle( Qt::ToolButtonIconOnly );
    button->setToolTip( toolTip );
    button->setAccessibleName( toolTip );
    button->setCursor( Qt::ArrowCursor );
    button->setProperty( "vectorIconSize", size );
    setVectorIcon( button, icon );
    return button;
}
QToolButton *pillButton( const QString &text, const QString &icon, const QString &toolTip, bool primary ) {
    QToolButton *button = new QToolButton();
    button->setObjectName( primary ? "primaryButton" : "ghostButton" );
    button->setText( text );
    button->setToolTip( toolTip );
    button->setToolButtonStyle( icon.isEmpty() ? Qt::ToolButtonTextOnly : Qt::ToolButtonTextBesideIcon );
    button->setCursor( Qt::ArrowCursor );
    button->setProperty( "vectorIconRole", primary ? 1 : 0 );
    button->setProperty( "vectorIconSize", 16 );
    if ( !icon.isEmpty() )
        setVectorIcon( button, icon );
    return button;
}
void refreshVectorIcons( QWidget *root ) {
    for ( auto *b : root->findChildren< QToolButton * >() ) {
        auto name = b->property( "vectorIcon" ).toString();
        if ( !name.isEmpty() )
            setVectorIcon( b, name );
    }
}
}
