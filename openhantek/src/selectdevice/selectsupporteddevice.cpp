// SPDX-License-Identifier: GPL-2.0-or-later

#include "selectsupporteddevice.h"

#include <QBoxLayout>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QFileInfo>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QTreeView>
#include <QUrl>
#include <algorithm>

#include "deviceslistmodel.h"
#include "documents.h"
#include "dsomodel.h"
#include "modelregistry.h"
#include "usb/finddevices.h"

namespace {
QString userManualLink() {
    if ( QFile::exists( DocPath + UserManualName ) )
        return QUrl::fromLocalFile( QFileInfo( DocPath + UserManualName ).absoluteFilePath() ).toString();
    return DocUrl + UserManualName;
}
}


SelectSupportedDevice::SelectSupportedDevice( QWidget *parent ) : QDialog( parent ) {
    qRegisterMetaType< UniqueUSBid >( "UniqueUSBid" );
    setObjectName( "deviceDialog" );
    setWindowTitle( tr( "OpenHantek" ) );
    setMinimumSize( 540, 390 );

    auto *layout = new QVBoxLayout( this );
    layout->setContentsMargins( 24, 22, 24, 18 );
    layout->setSpacing( 8 );

    title = new QLabel( tr( "Connect an oscilloscope" ) );
    title->setObjectName( "deviceTitle" );
    subtitle = new QLabel( tr( "Plug in a supported USB oscilloscope; OpenHantek detects it and loads its firmware." ) );
    subtitle->setObjectName( "deviceHint" );
    subtitle->setWordWrap( true );
    layout->addWidget( title );
    layout->addWidget( subtitle );
    layout->addSpacing( 8 );

    emptyState = new QLabel();
    emptyState->setObjectName( "deviceEmpty" );
    emptyState->setWordWrap( true );
    emptyState->setTextFormat( Qt::RichText );
    emptyState->setAlignment( Qt::AlignLeft | Qt::AlignTop );
    emptyState->setOpenExternalLinks( true );
    deviceList = new QTreeView();
    deviceList->setObjectName( "deviceList" );
    deviceList->setAccessibleName( tr( "Oscilloscopes found" ) );
    deviceList->setRootIsDecorated( false );
    deviceList->setHeaderHidden( true );
    deviceList->setUniformRowHeights( true );
    deviceList->setSelectionMode( QAbstractItemView::SingleSelection );
    deviceList->setSelectionBehavior( QAbstractItemView::SelectRows );
    deviceList->setEditTriggers( QAbstractItemView::NoEditTriggers );
    deviceList->setIconSize( QSize( 10, 10 ) );
    pages = new QStackedWidget();
    pages->addWidget( emptyState );
    pages->addWidget( deviceList );
    layout->addWidget( pages, 1 );

    statusText = new QLabel();
    statusText->setObjectName( "deviceStatus" );
    statusText->setWordWrap( true );
    statusText->setTextFormat( Qt::RichText );
    statusText->setOpenExternalLinks( true );
    statusText->hide();
    layout->addWidget( statusText );

    QStringList models;
    for ( const DSOModel *model : ModelRegistry::get()->models() )
        if ( model->name != QLatin1String( "DEMO" ) )
            models << model->name;
    auto *supported = new QLabel( tr( "Supported: %1" ).arg( models.join( QStringLiteral( " · " ) ) ) );
    supported->setObjectName( "deviceHint" );
    supported->setWordWrap( true );
    layout->addWidget( supported );
    layout->addSpacing( 10 );

    auto *buttons = new QHBoxLayout();
    buttons->setSpacing( 8 );
    auto *manual = new QPushButton( tr( "User Manual" ) );
    auto *quit = new QPushButton( tr( "Quit" ) );
    demoButton = new QPushButton( tr( "Demo Mode" ) );
    demoButton->setToolTip( tr( "Explore every function with simulated signals, without a device" ) );
    connectButton = new QPushButton( tr( "Connect" ) );
    connectButton->setObjectName( "deviceConnect" );
    connectButton->setEnabled( false );
    for ( QPushButton *button : { manual, quit, demoButton } )
        button->setAutoDefault( false );
    connectButton->setDefault( true );
    buttons->addWidget( manual );
    buttons->addStretch( 1 );
    buttons->addWidget( quit );
    buttons->addWidget( demoButton );
    buttons->addWidget( connectButton );
    layout->addLayout( buttons );

    connect( manual, &QPushButton::clicked, this, [] { QDesktopServices::openUrl( QUrl( userManualLink() ) ); } );
    connect( quit, &QPushButton::clicked, this, [] { QCoreApplication::quit(); } );
    connect( demoButton, &QPushButton::clicked, this, [ this ] {
        demoModeClicked = true;
        QCoreApplication::quit();
    } );
    connect( connectButton, &QPushButton::clicked, this, &SelectSupportedDevice::connectSelected );
    connect( deviceList, &QTreeView::doubleClicked, this, [ this ] {
        if ( connectButton->isEnabled() )
            connectSelected();
    } );
}


QString SelectSupportedDevice::searchingText() const {
    QString text = tr( "<p><b>Searching for oscilloscopes…</b></p>"
                       "<p>A DSO-6022BL starts in oscilloscope mode only if its H/P button is pressed in before it is "
                       "plugged in.</p>" );
#if defined( Q_OS_WIN )
    text += tr( "<p>Windows needs the USB driver installed once; the <a href='%1'>user manual</a> shows how.</p>" )
                .arg( userManualLink() );
#elif defined( Q_OS_LINUX )
    QFile libRules( "/usr/lib/udev/rules.d/60-openhantek.rules" );
    QFile etcRules( "/etc/udev/rules.d/60-openhantek.rules" );
    if ( !libRules.exists() && !etcRules.exists() )
        text += tr( "<p>USB access needs the udev rules file in <b>%1</b> or <b>%2</b>.</p>" )
                    .arg( etcRules.fileName(), libRules.fileName() );
#endif
    text += tr( "<p>No device at hand? <b>Demo Mode</b> runs the whole program on simulated signals.</p>" );
    return text;
}


UniqueUSBid SelectSupportedDevice::currentId() const {
    const QModelIndex index = deviceList->currentIndex();
    return index.isValid() ? index.siblingAtColumn( 0 ).data( Qt::UserRole ).value< UniqueUSBid >() : 0;
}


void SelectSupportedDevice::selectRow( UniqueUSBid preferred ) {
    const QAbstractItemModel *model = deviceList->model();
    int row = -1;
    for ( int r = 0; r < model->rowCount() && row < 0; ++r )
        if ( preferred && model->index( r, 0 ).data( Qt::UserRole ).value< UniqueUSBid >() == preferred )
            row = r;
    for ( int r = 0; r < model->rowCount() && row < 0; ++r )
        if ( model->index( r, 0 ).data( Qt::UserRole + 1 ).toBool() )
            row = r;
    if ( row < 0 && model->rowCount() > 0 )
        row = 0;
    if ( row >= 0 )
        deviceList->setCurrentIndex( model->index( row, 0 ) );
}


void SelectSupportedDevice::refreshStatus() {
    const QAbstractItemModel *model = deviceList->model();
    const bool empty = !model || model->rowCount() == 0;
    pages->setCurrentWidget( empty ? static_cast< QWidget * >( emptyState ) : deviceList );
    const QModelIndex index = empty ? QModelIndex() : deviceList->currentIndex().siblingAtColumn( 0 );
    const bool ready = index.data( Qt::UserRole + 1 ).toBool();
    connectButton->setEnabled( ready );
    QString status;
    if ( !index.isValid() )
        status.clear();
    else if ( ready )
        status = tr( "<b>Ready.</b> Before measuring, read the <a href='%1'>user manual</a> on safe operation." )
                     .arg( userManualLink() );
    else if ( index.data( Qt::UserRole + 2 ).toBool() )
        status = tr( "<b>Loading firmware…</b> The device restarts and appears again within a few seconds. "
                     "If nothing happens for 30 s, unplug it and restart OpenHantek." );
    else
        status = tr( "<b>Cannot connect.</b> %1" ).arg( index.data( Qt::UserRole + 3 ).toString().toHtmlEscaped() );
    statusText->setText( status );
    statusText->setVisible( !status.isEmpty() );
}


void SelectSupportedDevice::connectSelected() {
    selectedDevice = currentId();
    if ( selectedDevice )
        QCoreApplication::quit();
}


std::unique_ptr< ScopeDevice > SelectSupportedDevice::showSelectDeviceModal( libusb_context *context, int verboseLevel,
                                                                             bool autoConnect ) {
    auto findDevices = std::make_unique< FindDevices >( context, verboseLevel );
    auto model = std::make_unique< DevicesListModel >( findDevices.get(), verboseLevel );
    deviceList->setModel( model.get() );
    deviceList->header()->setStretchLastSection( false );
    deviceList->header()->setSectionResizeMode( 0, QHeaderView::Stretch );
    deviceList->header()->setSectionResizeMode( 1, QHeaderView::ResizeToContents );
    connect( deviceList->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &SelectSupportedDevice::refreshStatus );
    emptyState->setText( searchingText() );

    int mostDevicesSeen = 0;
    auto poll = [ & ] {
        const UniqueUSBid previous = currentId();
        if ( findDevices->updateDeviceList() ) {
            model->updateDeviceList();
            selectRow( previous );
        } else {
            model->retryFailed();
        }
        mostDevicesSeen = std::max( mostDevicesSeen, model->rowCount( QModelIndex() ) );
        refreshStatus();
        int ready = 0;
        for ( int row = 0; row < model->rowCount( QModelIndex() ); ++row )
            ready += model->index( row, 0 ).data( Qt::UserRole + 1 ).toBool();
        if ( autoConnect && ready == 1 && mostDevicesSeen == 1 && connectButton->isEnabled() )
            connectSelected();
    };
    QTimer timer;
    timer.setInterval( 1000 );
    connect( &timer, &QTimer::timeout, this, poll );
    timer.start();
    QTimer::singleShot( 0, this, poll );

    show();
    QCoreApplication::exec();
    timer.stop();
    close();
    if ( demoModeClicked )
        return std::unique_ptr< ScopeDevice >( new ScopeDevice() );
    return selectedDevice ? findDevices->takeDevice( selectedDevice ) : nullptr;
}


bool SelectSupportedDevice::showLibUSBFailedDialogModel( int error ) {
    title->setText( tr( "USB is not available" ) );
    subtitle->setText( tr( "OpenHantek could not start USB access, so it cannot look for oscilloscopes." ) );
    emptyState->setText( tr( "<p><b>libusb:</b> %1</p>"
                             "<p>Demo Mode still runs the whole program on simulated signals.</p>" )
                             .arg( libUsbErrorString( error ).toHtmlEscaped() ) );
    pages->setCurrentWidget( emptyState );
    connectButton->setEnabled( false );
    show();
    QCoreApplication::exec();
    close();
    return demoModeClicked;
}
