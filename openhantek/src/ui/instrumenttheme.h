// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QColor>
#include <QString>

class QApplication;

struct InstrumentTheme {
    QColor bg;
    QColor panel;
    QColor bar;
    QColor raised;
    QColor field;
    QColor line;
    QColor soft;
    QColor ink;
    QColor muted;
    QColor faint;
    QColor plot;
    QColor plotbar;
    QColor selection;
    QColor focus;
    QColor yellow;
    QColor blue;
    QColor green;
    QColor violet;
    QColor alert;
    QColor card;
    QColor hover;
    QColor active;
    QColor wash;
    QColor strong;
    QColor primary;
    QColor onPrimary;
    QColor segment;

    bool dark = true;

    static InstrumentTheme forMode( bool darkTheme );

    QColor channel( unsigned index ) const;
};

const InstrumentTheme &instrumentTheme();

bool applyInstrumentTheme( QApplication *app, bool darkTheme );
