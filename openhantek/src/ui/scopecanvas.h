// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QWidget>
#include <memory>

#include "hantekprotocol/types.h"

class GlScope;
class LevelSlider;
class PPresult;
struct DsoSettingsScope;
struct DsoSettingsView;

////////////////////////////////////////////////////////////////////////////////
/// \brief The plot canvas: the GL scope with its handles arranged around it.
///
/// Trace offsets sit on the left, the trigger level on the right, the trigger
/// position above and the two time markers below, as in the design. GlScope
/// and LevelSlider are reused as components - this class owns only the
/// arrangement and the handle bookkeeping.
class ScopeCanvas : public QWidget {
    Q_OBJECT

  public:
    ScopeCanvas( DsoSettingsScope *scope, DsoSettingsView *view, QWidget *parent = nullptr );

    GlScope *scopeView() const { return glScope; }

    /// \brief Re-read gains and offsets after the settings changed.
    void refreshHandles();
    /// \brief Show or hide a channel's offset handle.
    void setChannelVisible( ChannelID channel, bool visible );

  public slots:
    void showNew( std::shared_ptr< PPresult > analysedData );

  signals:
    void voltageOffsetChanged( ChannelID channel, double value );
    void triggerPositionChanged( double value );
    void triggerLevelChanged( ChannelID channel, double value );
    void markersChanged();

  private:
    void adaptTriggerLevelRange( ChannelID channel );

    DsoSettingsScope *scope;
    DsoSettingsView *view;

    GlScope *glScope = nullptr;
    LevelSlider *offsetSlider = nullptr;
    LevelSlider *triggerPositionSlider = nullptr;
    LevelSlider *triggerLevelSlider = nullptr;
    LevelSlider *markerSlider = nullptr;
};
