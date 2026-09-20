// SPDX-License-Identifier: GPL-2.0-or-later

#include <QApplication>
#include <QFile>
#include <QPalette>
#include <QRegularExpression>
#include <QWidget>

#include "instrumenttheme.h"


static InstrumentTheme currentTheme = InstrumentTheme::forMode( true );


InstrumentTheme InstrumentTheme::forMode( bool darkTheme ) {
    InstrumentTheme t;
    t.dark = darkTheme;
    if ( darkTheme ) {
        t.bg = QColor( "#222426" );
        t.panel = QColor( "#2b2d2f" );
        t.bar = QColor( "#303234" );
        t.raised = QColor( "#383b3e" );
        t.field = QColor( "#242628" );
        t.line = QColor( "#46494b" );
        t.soft = QColor( "#393d3f" );
        t.ink = QColor( "#e5e7e8" );
        t.muted = QColor( "#a2a9ad" );
        t.faint = QColor( "#828b91" );
        t.plot = QColor( "#101315" );
        t.plotbar = QColor( "#1c2022" );
        t.selection = QColor( "#40474c" );
        t.focus = QColor( "#80b8e0" );
        t.yellow = QColor( "#e1c34a" );
        t.blue = QColor( "#51b2eb" );
        t.green = QColor( "#87be8c" );
        t.violet = QColor( "#c6a1df" );
    } else {
        t.bg = QColor( "#eceeed" );
        t.panel = QColor( "#f2f3f2" );
        t.bar = QColor( "#e2e4e3" );
        t.raised = QColor( "#fafbfa" );
        t.field = QColor( "#ffffff" );
        t.line = QColor( "#b9bdbf" );
        t.soft = QColor( "#d2d6d7" );
        t.ink = QColor( "#24282b" );
        t.muted = QColor( "#535c62" );
        t.faint = QColor( "#737c80" );
        t.plot = QColor( "#fbfcfa" );
        t.plotbar = QColor( "#edf0ec" );
        t.selection = QColor( "#d3dce1" );
        t.focus = QColor( "#006eaa" );
        t.yellow = QColor( "#8d6500" );
        t.blue = QColor( "#006eaa" );
        t.green = QColor( "#286333" );
        t.violet = QColor( "#80439d" );
    }
    return t;
}


QColor InstrumentTheme::channel( unsigned index ) const {
    switch ( index ) {
    case 0:
        return yellow;
    case 1:
        return blue;
    case 2:
        return violet;
    default:
        return violet; // MATH and anything beyond the named channels
    }
}


const InstrumentTheme &instrumentTheme() { return currentTheme; }


bool applyInstrumentTheme( QApplication *app, bool darkTheme ) {
    currentTheme = InstrumentTheme::forMode( darkTheme );

    QFile qss( ":/style/instrument.qss" );
    if ( !qss.open( QIODevice::ReadOnly | QIODevice::Text ) )
        return false;
    QString sheet = QString::fromUtf8( qss.readAll() );
    qss.close();

    const InstrumentTheme &t = currentTheme;
    const QList< QPair< QString, QColor > > colors = {
        { "bg", t.bg },
        { "panel", t.panel },
        { "bar", t.bar },
        { "raised", t.raised },
        { "field", t.field },
        { "line", t.line },
        { "soft", t.soft },
        { "ink", t.ink },
        { "muted", t.muted },
        { "faint", t.faint },
        { "plotbar", t.plotbar },
        { "plot", t.plot },
        { "selection", t.selection },
        { "focus", t.focus },
        { "yellow", t.yellow },
        { "blue", t.blue },
        { "green", t.green },
        { "violet", t.violet },
    };
    // "\\b" stops "@plot" from swallowing the front of "@plotbar".
    for ( const auto &c : colors )
        sheet.replace( QRegularExpression( "@" + c.first + "\\b" ), c.second.name() );
    sheet.replace( "@variant", darkTheme ? "dark" : "light" );

    QPalette palette = app->palette();
    palette.setColor( QPalette::Window, t.panel );
    palette.setColor( QPalette::Base, t.field );
    palette.setColor( QPalette::Button, t.raised );
    palette.setColor( QPalette::Text, t.ink );
    palette.setColor( QPalette::WindowText, t.ink );
    palette.setColor( QPalette::ButtonText, t.ink );
    palette.setColor( QPalette::Highlight, t.selection );
    palette.setColor( QPalette::HighlightedText, t.ink );
    app->setPalette( palette );
    app->setStyleSheet( sheet );
    for ( QWidget *w : app->allWidgets() )
        w->update();
    return true;
}
