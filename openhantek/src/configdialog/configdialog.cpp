// SPDX-License-Identifier: GPL-2.0-or-later
#include "configdialog.h"
#include "DsoConfigAnalysisPage.h"
#include "DsoConfigScopePage.h"
#include "dsosettings.h"
#include "ui/instrumenttheme.h"
#include "ui/instrumentwidgets.h"
#include <QAbstractButton>
#include <QButtonGroup>
#include <QCheckBox>
#include <QFontDatabase>
#include <QGraphicsOpacityEffect>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QShortcut>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <cmath>
using namespace InstrumentUi;

namespace {
// Native vector previews stay sharp at every display scale.
class ThemeChoice : public QAbstractButton {
  public:
    ThemeChoice( bool dark, const QString &name ) : dark( dark ) {
        setText( name );
        setAccessibleName( name + tr( " appearance" ) );
        setCheckable( true );
        setFixedSize( 156, 116 );
        setFocusPolicy( Qt::StrongFocus );
    }

  protected:
    void paintEvent( QPaintEvent * ) override {
        QPainter p( this );
        p.setRenderHint( QPainter::Antialiasing );
        const auto &ui = instrumentTheme();
        const auto preview = InstrumentTheme::forMode( dark );
        const QRectF frame( 3, 3, width() - 6, 84 );
        p.setPen( QPen( isChecked() || hasFocus() ? ui.focus : ui.line, isChecked() ? 2 : 1 ) );
        p.setBrush( preview.panel );
        p.drawRoundedRect( frame, 6, 6 );
        p.setPen( Qt::NoPen );
        p.setBrush( preview.plot );
        p.drawRect( QRectF( 9, 22, 109, 58 ) );
        p.setPen( QPen( preview.soft, .6 ) );
        for ( int x = 23; x < 115; x += 18 )
            p.drawLine( x, 23, x, 79 );
        for ( int y = 34; y < 79; y += 15 )
            p.drawLine( 10, y, 116, y );
        p.setBrush( Qt::NoBrush );
        for ( int ch = 0; ch < 2; ++ch ) {
            QPainterPath trace;
            for ( int x = 10; x < 117; ++x ) {
                double y = 51 + std::sin( ( x - 10 ) * .11 + ch * .9 ) * ( ch ? 10 : 18 );
                if ( x == 10 )
                    trace.moveTo( x, y );
                else
                    trace.lineTo( x, y );
            }
            p.setPen( QPen( preview.channel( ch ), 1.4 ) );
            p.drawPath( trace );
        }
        p.setPen( QPen( preview.muted, 2 ) );
        p.drawLine( 126, 30, 140, 30 );
        p.drawLine( 126, 42, 140, 42 );
        p.drawLine( 126, 63, 140, 63 );
        p.setPen( Qt::NoPen );
        p.setBrush( preview.faint );
        for ( int x = 12; x < 28; x += 7 )
            p.drawEllipse( QPointF( x, 13 ), 1.5, 1.5 );
        p.setPen( ui.ink );
        p.drawText( QRect( 0, 91, width(), 22 ), Qt::AlignCenter, text() );
    }

  private:
    bool dark;
};
QWidget *scrollPage( QWidget *page ) {
    auto *scroll = new QScrollArea();
    scroll->setWidgetResizable( true );
    scroll->setFrameShape( QFrame::NoFrame );
    scroll->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
    scroll->setWidget( page );
    return scroll;
}
} // namespace

DsoConfigDialog::DsoConfigDialog( DsoSettings *settings, QWidget *parent )
    : QDialog( parent ), settings( settings ), savedDark( instrumentTheme().dark ),
      savedReducedMotion( settings->view.reducedMotion ) {
    setWindowTitle( tr( "Settings" ) );
    setObjectName( "settingsDialog" );
    setAttribute( Qt::WA_DeleteOnClose );
    QFont font = QFontDatabase::systemFont( QFontDatabase::GeneralFont );
    font.setPixelSize( 12 );
    setFont( font );
    resize( 800, 640 );
    setMinimumSize( 740, 580 );
    auto *root = new QHBoxLayout( this );
    root->setContentsMargins( 0, 0, 0, 0 );
    root->setSpacing( 0 );
    auto *sidebar = new QWidget();
    sidebar->setObjectName( "settingsSidebar" );
    sidebar->setFixedWidth( 174 );
    auto *side = new QVBoxLayout( sidebar );
    side->setContentsMargins( 12, 20, 12, 16 );
    side->setSpacing( 18 );
    auto *brand = new QWidget();
    auto *brandRow = new QHBoxLayout( brand );
    brandRow->setContentsMargins( 2, 0, 0, 0 );
    brandRow->setSpacing( 9 );
    auto *icon = new QLabel();
    icon->setPixmap( QPixmap( ":/images/OpenHantek.png" ).scaled( 80, 80, Qt::KeepAspectRatio, Qt::SmoothTransformation ) );
    icon->setFixedSize( 40, 40 );
    icon->setScaledContents( true );
    brandRow->addWidget( icon );
    auto *brandText = new QVBoxLayout();
    brandText->setSpacing( 3 );
    brandText->addWidget( label( "OpenHantek", "appName" ) );
    brandText->addWidget( label( tr( "Settings" ), "settingsHint" ) );
    brandRow->addLayout( brandText );
    side->addWidget( brand );
    contentsWidget = new QListWidget();
    contentsWidget->setObjectName( "settingsNavigation" );
    contentsWidget->setAccessibleName( tr( "Settings sections" ) );
    contentsWidget->setIconSize( QSize( 18, 18 ) );
    contentsWidget->setSpacing( 3 );
    contentsWidget->setFrameShape( QFrame::NoFrame );
    const QStringList sections{ tr( "Appearance" ), tr( "Acquisition" ), tr( "Analysis" ), tr( "Application" ) };
    for ( const QString &name : sections ) {
        auto *item = new QListWidgetItem( name, contentsWidget );
        item->setSizeHint( QSize( 142, 34 ) );
    }
    refreshIcons();
    side->addWidget( contentsWidget, 1 );
    side->addWidget( label( tr( "USB oscilloscope" ), "settingsHint" ) );
    root->addWidget( sidebar );

    auto *main = new QWidget();
    auto *mainLayout = new QVBoxLayout( main );
    mainLayout->setContentsMargins( 24, 24, 24, 16 );
    mainLayout->setSpacing( 14 );
    heading = label( {}, "settingsTitle" );
    description = label( {}, "settingsHint" );
    description->setWordWrap( true );
    auto *pageHeader = new QVBoxLayout();
    pageHeader->setSpacing( 5 );
    pageHeader->addWidget( heading );
    pageHeader->addWidget( description );
    mainLayout->addLayout( pageHeader );
    pagesWidget = new QStackedWidget();
    pagesWidget->setObjectName( "settingsPages" );
    pagesWidget->addWidget( scrollPage( buildAppearance() ) );
    scopePage = new DsoConfigScopePage( settings );
    pagesWidget->addWidget( scrollPage( scopePage ) );
    analysisPage = new DsoConfigAnalysisPage( settings );
    pagesWidget->addWidget( scrollPage( analysisPage ) );
    auto *general = new QWidget();
    auto *generalLayout = new QVBoxLayout( general );
    generalLayout->setContentsMargins( 0, 0, 0, 0 );
    generalLayout->setSpacing( 16 );
    auto *configuration = scopePage->findChild< QGroupBox * >( "configurationGroup" );
    generalLayout->addWidget( configuration );
    generalLayout->addStretch();
    pagesWidget->addWidget( scrollPage( general ) );
    auto *fade = new QGraphicsOpacityEffect( pagesWidget );
    fade->setOpacity( 1 );
    pagesWidget->setGraphicsEffect( fade );
    pageMotion = new QPropertyAnimation( fade, "opacity", this );
    pageMotion->setDuration( 120 );
    pageMotion->setEasingCurve( QEasingCurve::OutCubic );
    mainLayout->addWidget( pagesWidget, 1 );
    mainLayout->addWidget( hairline() );
    auto *buttons = new QHBoxLayout();
    buttons->setSpacing( 8 );
    buttons->addWidget( label( tr( "Changes apply to this instrument." ), "settingsHint" ) );
    buttons->addStretch();
    auto *cancel = new QPushButton( tr( "Cancel" ) );
    cancel->setObjectName( "settingsCancel" );
    auto *applyButton = new QPushButton( tr( "Apply" ) );
    applyButton->setObjectName( "settingsApply" );
    auto *done = new QPushButton( tr( "Done" ) );
    done->setDefault( true );
    done->setObjectName( "settingsDone" );
    buttons->addWidget( cancel );
    buttons->addWidget( applyButton );
    buttons->addWidget( done );
    mainLayout->addLayout( buttons );
    root->addWidget( main, 1 );
    connect( cancel, &QPushButton::clicked, this, &DsoConfigDialog::reject );
    connect( applyButton, &QPushButton::clicked, this, &DsoConfigDialog::apply );
    connect( done, &QPushButton::clicked, this, &DsoConfigDialog::accept );
    connect( new QShortcut( QKeySequence::Close, this ), &QShortcut::activated, this, &DsoConfigDialog::reject );
    connect( contentsWidget, &QListWidget::currentRowChanged, this, &DsoConfigDialog::changePage );
    contentsWidget->setCurrentRow( 0 );
}

QWidget *DsoConfigDialog::buildAppearance() {
    auto *page = new QWidget();
    auto *layout = new QVBoxLayout( page );
    layout->setContentsMargins( 0, 0, 0, 0 );
    layout->setSpacing( 16 );
    auto *art = new QLabel();
    art->setObjectName( "settingsArtwork" );
    art->setFixedHeight( 96 );
    const QPixmap source( ":/config/instrument-detail.png" );
    art->setPixmap( source.scaled( 1120, 192, Qt::IgnoreAspectRatio, Qt::SmoothTransformation ) );
    art->setScaledContents( true );
    art->setMinimumWidth( 0 );
    art->setSizePolicy( QSizePolicy::Ignored, QSizePolicy::Fixed );
    art->setAlignment( Qt::AlignCenter );
    layout->addWidget( art );
    auto *appearance = new QGroupBox( tr( "Interface" ) );
    auto *box = new QVBoxLayout( appearance );
    box->setSpacing( 12 );
    auto *choices = new QHBoxLayout();
    choices->setSpacing( 16 );
    themes = new QButtonGroup( this );
    for ( int i = 0; i < 2; ++i ) {
        auto *choice = new ThemeChoice( i == 1, i ? tr( "Dark" ) : tr( "Light" ) );
        choice->setObjectName( i ? "darkAppearance" : "lightAppearance" );
        themes->addButton( choice, i );
        choice->setChecked( savedDark == ( i == 1 ) );
        choices->addWidget( choice );
    }
    choices->addStretch();
    box->addLayout( choices );
    auto *hint = label( tr( "Preview immediately. Cancel restores your previous appearance." ), "settingsHint" );
    hint->setWordWrap( true );
    box->addWidget( hint );
    layout->addWidget( appearance );
    auto *motion = new QGroupBox( tr( "Motion" ) );
    auto *motionLayout = new QVBoxLayout( motion );
    motionLayout->setSpacing( 8 );
    reduceMotion = new QCheckBox( tr( "Reduce motion" ) );
    reduceMotion->setObjectName( "reduceMotion" );
    reduceMotion->setChecked( savedReducedMotion );
    motionLayout->addWidget( reduceMotion );
    auto *motionHint = label( tr( "Use instant changes instead of gentle panel and page transitions." ), "settingsHint" );
    motionHint->setWordWrap( true );
    motionLayout->addWidget( motionHint );
    layout->addWidget( motion );
    layout->addStretch();
    connect( themes, &QButtonGroup::idToggled, this, [ this ]( int id, bool checked ) {
        if ( !checked )
            return;
        emit appearancePreview( id == 1 );
        refreshIcons();
    } );
    connect( reduceMotion, &QCheckBox::toggled, this, [ this ]( bool checked ) { settings->view.reducedMotion = checked; } );
    return page;
}
void DsoConfigDialog::refreshIcons() {
    const QStringList icons{ "sun", "wave", "spectrum", "sliders" };
    for ( int i = 0; i < contentsWidget->count(); ++i )
        contentsWidget->item( i )->setIcon( vectorIcon( icons[ i ] ) );
    update();
}
void DsoConfigDialog::changePage( int page ) {
    if ( page < 0 )
        return;
    const QStringList descriptions{ tr( "A clear workspace, in any light." ), tr( "Timing, traces and exported images." ),
                                    tr( "Spectrum processing and signal measurements." ),
                                    tr( "Preferences, configuration and hardware options." ) };
    heading->setText( contentsWidget->item( page )->text() );
    description->setText( descriptions[ page ] );
    pageMotion->stop();
    pagesWidget->setCurrentIndex( page );
    if ( isVisible() && !settings->view.reducedMotion ) {
        pageMotion->setStartValue( .78 );
        pageMotion->setEndValue( 1. );
        pageMotion->start();
    } else
        static_cast< QGraphicsOpacityEffect * >( pagesWidget->graphicsEffect() )->setOpacity( 1 );
}
void DsoConfigDialog::apply() {
    scopePage->saveSettings();
    analysisPage->saveSettings();
    savedDark = themes->checkedId() == 1;
    savedReducedMotion = reduceMotion->isChecked();
    settings->view.reducedMotion = savedReducedMotion;
    settings->view.theme = int( savedDark ? Dso::Themes::THEME_DARK : Dso::Themes::THEME_LIGHT );
    QSettings().setValue( "view/theme", settings->view.theme );
    QSettings().setValue( "view/reducedMotion", savedReducedMotion );
    emit appearancePreview( savedDark );
    emit settingsApplied();
}
void DsoConfigDialog::accept() {
    apply();
    QDialog::accept();
}
void DsoConfigDialog::reject() {
    settings->view.reducedMotion = savedReducedMotion;
    emit appearancePreview( savedDark );
    QDialog::reject();
}
