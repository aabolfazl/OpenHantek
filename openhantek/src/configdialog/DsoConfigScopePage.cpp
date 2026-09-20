// SPDX-License-Identifier: GPL-2.0-or-later

#include "DsoConfigScopePage.h"
#include "ui/instrumentwidgets.h"

DsoConfigScopePage::DsoConfigScopePage( DsoSettings *settings, QWidget *parent ) : QWidget( parent ), settings( settings ) {
    // Initialize lists for comboboxes
    QStringList interpolationStrings;
    interpolationStrings << tr( "Off" ) << tr( "Linear" ) << tr( "Step" ) << tr( "Sinc" );
    QList< double > timebaseSteps = { 1.0, 2.0, 5.0, 10.0 };

    // Horizontal group
    maxTimebaseLabel = new QLabel( tr( "Slowest timebase" ) );
    maxTimebaseSiSpinBox = new SiSpinBox( UNIT_SECONDS );
    maxTimebaseSiSpinBox->setSteps( timebaseSteps );
    maxTimebaseSiSpinBox->setMinimum( 0.1 );  // default 1000 ms/div (scopesettings.h)
    maxTimebaseSiSpinBox->setMaximum( 10.0 ); // possible steps: 100, 200, 500, 1000, 2000, 5000, 10000 ms
    maxTimebaseSiSpinBox->setValue( settings->scope.horizontal.maxTimebase );

    acquireIntervalLabel = new QLabel( tr( "Minimum frame interval" ) );
    acquireIntervalSiSpinBox = new SiSpinBox( UNIT_SECONDS );
    acquireIntervalSiSpinBox->setSteps( timebaseSteps );
    acquireIntervalSiSpinBox->setMinimum( 1e-3 );   // minimal 1 ms holdOff
    acquireIntervalSiSpinBox->setMaximum( 100e-3 ); // up to 100 ms holdOff
    acquireIntervalSiSpinBox->setValue( settings->scope.horizontal.acquireInterval );

    // Graph group
    horizontalLayout = new QGridLayout();
    int row = 0;
    horizontalLayout->addWidget( maxTimebaseLabel, row, 0 );
    horizontalLayout->addWidget( maxTimebaseSiSpinBox, row, 1 );
    horizontalLayout->addWidget( acquireIntervalLabel, ++row, 0 );
    horizontalLayout->addWidget( acquireIntervalSiSpinBox, row, 1 );
    horizontalGroup = new QGroupBox( tr( "Timing" ) );
    horizontalGroup->setLayout( horizontalLayout );

    digitalPhosphorDepthLabel = new QLabel( tr( "Persistence depth" ) );
    digitalPhosphorDepthSpinBox = new QSpinBox();
    digitalPhosphorDepthSpinBox->setMinimum( 2 );
    digitalPhosphorDepthSpinBox->setMaximum( 99 );
    digitalPhosphorDepthSpinBox->setValue( int( settings->view.digitalPhosphorDepth ) );
    interpolationLabel = new QLabel( tr( "Interpolation" ) );
    interpolationComboBox = new InstrumentComboBox();
    interpolationComboBox->addItems( interpolationStrings );
    interpolationComboBox->setCurrentIndex( settings->view.interpolation );

    graphLayout = new QGridLayout();
    row = 0;
    graphLayout->addWidget( digitalPhosphorDepthLabel, row, 0 );
    graphLayout->addWidget( digitalPhosphorDepthSpinBox, row, 1 );
    graphLayout->addWidget( interpolationLabel, ++row, 0 );
    graphLayout->addWidget( interpolationComboBox, row, 1 );

    graphGroup = new QGroupBox( tr( "Trace display" ) );
    graphGroup->setLayout( graphLayout );

    // Zoom group
    zoomImageCheckBox = new QCheckBox( tr( "Export 1:1 zoomed screen in double height" ) );
    zoomImageCheckBox->setChecked( settings->view.zoomImage );
    zoomHeightLabel = new QLabel( tr( "Zoom area height factor" ) );
    zoomHeightComboBox = new InstrumentComboBox();
    zoomHeightComboBox->addItems( { "1", "2", "4", "8", "16" } );
    zoomHeightComboBox->setCurrentIndex( settings->view.zoomHeightIndex );
    exportScaleLabel = new QLabel( tr( "Image scale" ) );
    exportScaleSpinBox = new QSpinBox();
    exportScaleSpinBox->setMinimum( 1 );
    exportScaleSpinBox->setMaximum( 16 );
    exportScaleSpinBox->setValue( settings->view.exportScaleValue );
    zoomLayout = new QGridLayout();
    row = 0;
    // The vector workspace exports its visible viewport directly.
    zoomHeightLabel->setParent( this );
    zoomHeightLabel->hide();
    zoomHeightComboBox->setParent( this );
    zoomHeightComboBox->hide();
    zoomImageCheckBox->setParent( this );
    zoomImageCheckBox->hide();
    zoomLayout->addWidget( exportScaleLabel, row, 0 );
    zoomLayout->addWidget( exportScaleSpinBox, row, 1 );
    zoomGroup = new QGroupBox( tr( "Image export" ) );
    zoomGroup->setLayout( zoomLayout );

    // Configuration group
    saveOnExitCheckBox = new QCheckBox( tr( "Save settings on exit" ) );
    saveOnExitCheckBox->setChecked( settings->alwaysSave );
    defaultSettingsCheckBox = new QCheckBox( tr( "Apply default settings after next restart" ) );
    defaultSettingsCheckBox->setChecked( 0 == settings->configVersion );
    saveNowButton = new QPushButton( tr( "Save settings now" ) );
    hasACmodificationCheckBox = new QCheckBox( tr( "Hardware AC modification · requires restart" ) );
    hasACmodificationCheckBox->setChecked( settings->scope.hasACmodification );
    toolTipVisibleCheckBox = new QCheckBox( tr( "Show tooltips · requires restart" ) );
    toolTipVisibleCheckBox->setChecked( settings->scope.toolTipVisible );
    doNotTranslateCheckBox = new QCheckBox( tr( "International interface · requires restart" ) );
    doNotTranslateCheckBox->setChecked( settings->scope.doNotTranslate );
    configurationLayout = new QGridLayout();
    row = 0;
    configurationLayout->addWidget( saveOnExitCheckBox, row, 0 );
    saveNowButton->setParent( this );
    saveNowButton->hide();
    configurationLayout->addWidget( defaultSettingsCheckBox, ++row, 0, 1, 2 );
    configurationLayout->addWidget( toolTipVisibleCheckBox, ++row, 0, 1, 2 );
    configurationLayout->addWidget( doNotTranslateCheckBox, ++row, 0, 1, 2 );
    if ( settings->scope.hasACcoupling ) {
        hasACmodificationCheckBox->setChecked( true ); // check but do not show the box
    } else {
        configurationLayout->addWidget( hasACmodificationCheckBox, ++row, 0, 1, 2 ); // show it
    }
    configurationGroup = new QGroupBox( tr( "Configuration" ) );
    configurationGroup->setObjectName( "configurationGroup" );
    configurationGroup->setLayout( configurationLayout );

    mainLayout = new QVBoxLayout();
    mainLayout->setContentsMargins( 0, 0, 0, 0 );
    mainLayout->setSpacing( 16 );
    mainLayout->addWidget( horizontalGroup );
    mainLayout->addWidget( graphGroup );
    mainLayout->addWidget( zoomGroup );
    mainLayout->addWidget( configurationGroup );
    mainLayout->addStretch( 1 );

    setLayout( mainLayout );
    for ( auto *grid : { horizontalLayout, graphLayout, zoomLayout } ) {
        grid->setColumnStretch( 0, 1 );
        grid->setColumnMinimumWidth( 1, 160 );
        grid->setVerticalSpacing( 12 );
    }
    maxTimebaseSiSpinBox->setAccessibleName( tr( "Slowest timebase" ) );
    acquireIntervalSiSpinBox->setAccessibleName( tr( "Minimum frame interval" ) );
    interpolationComboBox->setAccessibleName( tr( "Trace interpolation" ) );
    digitalPhosphorDepthSpinBox->setAccessibleName( tr( "Persistence depth" ) );
    exportScaleSpinBox->setSuffix( tr( " ×" ) );
    exportScaleSpinBox->setAccessibleName( tr( "Image scale" ) );
}

/// \brief Saves the new settings.
void DsoConfigScopePage::saveSettings() {
    settings->scope.hasACmodification = hasACmodificationCheckBox->isChecked();
    settings->scope.toolTipVisible = toolTipVisibleCheckBox->isChecked();
    settings->scope.doNotTranslate = doNotTranslateCheckBox->isChecked();
    settings->scope.horizontal.maxTimebase = maxTimebaseSiSpinBox->value();
    settings->scope.horizontal.acquireInterval = acquireIntervalSiSpinBox->value();
    settings->view.interpolation = Dso::InterpolationMode( interpolationComboBox->currentIndex() );
    settings->view.digitalPhosphorDepth = unsigned( digitalPhosphorDepthSpinBox->value() );
    settings->alwaysSave = saveOnExitCheckBox->isChecked();
    settings->configVersion = defaultSettingsCheckBox->isChecked() ? 0 : CONFIG_VERSION;
    settings->view.zoomImage = zoomImageCheckBox->isChecked();
    settings->view.zoomHeightIndex = zoomHeightComboBox->currentIndex();
    settings->view.exportScaleValue = exportScaleSpinBox->value();
}
