// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QColor>
#include <QString>

class QApplication;

////////////////////////////////////////////////////////////////////////////////
/// \brief The instrument workspace palette.
///
/// Names and values are taken verbatim from the UI design's CSS custom
/// properties, so the two can be compared without translating between them.
struct InstrumentTheme {
    QColor bg;        ///< window background, behind the panels
    QColor panel;     ///< panel surfaces: rail, tool bar, inspector
    QColor bar;       ///< section bars and the title/status bars
    QColor raised;    ///< buttons, slider handles
    QColor field;     ///< text entry and select backgrounds
    QColor line;      ///< borders between surfaces
    QColor soft;      ///< hairlines inside a surface
    QColor ink;       ///< primary text
    QColor muted;     ///< secondary text, labels
    QColor faint;     ///< tertiary text, hints
    QColor plot;      ///< the scope canvas
    QColor plotbar;   ///< overview strip and plot footer
    QColor selection; ///< active segment, checked toggle
    QColor focus;     ///< focus ring
    QColor yellow;    ///< channel 1
    QColor blue;      ///< channel 2
    QColor green;     ///< channel 3
    QColor violet;    ///< math channel

    bool dark = true;

    /// \brief The palette for one of the two themes.
    static InstrumentTheme forMode( bool darkTheme );

    /// \brief Per channel accent, matching the design's channel tags.
    QColor channel( unsigned index ) const;
};

/// \brief The theme currently applied by applyInstrumentTheme().
const InstrumentTheme &instrumentTheme();

/// \brief Load res/style/instrument.qss, substitute the palette, apply it.
/// \return false if the stylesheet resource could not be read.
bool applyInstrumentTheme( QApplication *app, bool darkTheme );
