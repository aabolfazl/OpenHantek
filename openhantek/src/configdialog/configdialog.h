// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QDialog>
class DsoConfigAnalysisPage;
class DsoConfigScopePage;
class DsoSettings;
class QListWidget;
class QStackedWidget;
class QLabel;
class QCheckBox;
class QButtonGroup;
class QPropertyAnimation;

class DsoConfigDialog : public QDialog {
    Q_OBJECT
  public:
    DsoConfigDialog( DsoSettings *settings, QWidget *parent = nullptr );
  public slots:
    void accept() override;
    void reject() override;
    void apply();
  signals:
    void appearancePreview( bool dark );
    void settingsApplied();

  private:
    void changePage( int page );
    void refreshIcons();
    QWidget *buildAppearance();
    DsoSettings *settings;
    DsoConfigScopePage *scopePage;
    DsoConfigAnalysisPage *analysisPage;
    QListWidget *contentsWidget;
    QStackedWidget *pagesWidget;
    QLabel *heading, *description;
    QCheckBox *reduceMotion;
    QButtonGroup *themes;
    QPropertyAnimation *pageMotion;
    bool savedDark, savedReducedMotion;
};
