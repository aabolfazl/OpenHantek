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
        t.bg = QColor( "#212121" );
        t.panel = QColor( "#212121" );
        t.bar = QColor( "#212121" );
        t.raised = QColor( "#303030" );
        t.card = QColor( "#2a2a2a" );
        t.field = QColor( "#2c2c2c" );
        t.line = QColor( "#343434" );
        t.soft = QColor( "#2c2c2c" );
        t.strong = QColor( "#454545" );
        t.ink = QColor( "#ececec" );
        t.muted = QColor( "#b4b4b4" );
        t.faint = QColor( "#8b8b8b" );
        t.plot = QColor( "#1a1a1a" );
        t.plotbar = QColor( "#1a1a1a" );
        t.selection = QColor( "#3a3a3a" );
        t.focus = QColor( "#8ab4f8" );
        t.yellow = QColor( "#f4c04e" );
        t.blue = QColor( "#5ab0ff" );
        t.green = QColor( "#3ecf8e" );
        t.violet = QColor( "#c18cff" );
        t.alert = QColor( "#ff7b72" );
        t.hover = QColor( 255, 255, 255, 18 );
        t.active = QColor( 255, 255, 255, 28 );
        t.wash = QColor( 255, 255, 255, 15 );
        t.primary = QColor( "#f3f3f3" );
        t.onPrimary = QColor( "#111111" );
        t.segment = QColor( "#474747" );
    } else {
        t.bg = QColor( "#ffffff" );
        t.panel = QColor( "#ffffff" );
        t.bar = QColor( "#ffffff" );
        t.raised = QColor( "#ffffff" );
        t.card = QColor( "#f7f7f7" );
        t.field = QColor( "#f3f3f3" );
        t.line = QColor( "#e6e6e6" );
        t.soft = QColor( "#efefef" );
        t.strong = QColor( "#d6d6d6" );
        t.ink = QColor( "#0d0d0d" );
        t.muted = QColor( "#5d5d5d" );
        t.faint = QColor( "#8f8f8f" );
        t.plot = QColor( "#fcfcfc" );
        t.plotbar = QColor( "#fcfcfc" );
        t.selection = QColor( "#ebebeb" );
        t.focus = QColor( "#1f7ae0" );
        t.yellow = QColor( "#c99200" );
        t.blue = QColor( "#1f7ae0" );
        t.green = QColor( "#10a37f" );
        t.violet = QColor( "#8b5cf6" );
        t.alert = QColor( "#d93f3c" );
        t.hover = QColor( 0, 0, 0, 13 );
        t.active = QColor( 0, 0, 0, 20 );
        t.wash = QColor( 0, 0, 0, 11 );
        t.primary = QColor( "#0d0d0d" );
        t.onPrimary = QColor( "#ffffff" );
        t.segment = QColor( "#ffffff" );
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
        return violet;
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
        { "alert", t.alert },
        { "card", t.card },
        { "hover", t.hover },
        { "active", t.active },
        { "wash", t.wash },
        { "strong", t.strong },
        { "primary", t.primary },
        { "onprimary", t.onPrimary },
        { "segment", t.segment },
    };
    for ( const auto &c : colors ) {
        const QString value = c.second.alpha() == 255 ? c.second.name()
                                                      : QStringLiteral( "rgba(%1,%2,%3,%4)" )
                                                            .arg( c.second.red() )
                                                            .arg( c.second.green() )
                                                            .arg( c.second.blue() )
                                                            .arg( c.second.alpha() );
        sheet.replace( QRegularExpression( "@" + c.first + "\\b" ), value );
    }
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
