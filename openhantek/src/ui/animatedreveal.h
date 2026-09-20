// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QApplication>
#include <QResizeEvent>
#include <QVariantAnimation>
#include <QWidget>
#include <algorithm>

// Clips a stable child instead of squeezing its layout while a panel opens.
// Reversals start at the current extent; there are no deferred hide callbacks.
class AnimatedReveal : public QWidget {
  public:
    AnimatedReveal( QWidget *content, Qt::Orientation axis, const bool *reducedMotion, QWidget *parent = nullptr )
        : QWidget( parent ), content( content ), axis( axis ), reducedMotion( reducedMotion ) {
        content->setParent( this );
        content->ensurePolished();
        content->show();
        motion.setEasingCurve( QEasingCurve::InOutCubic );
        connect( &motion, &QVariantAnimation::valueChanged, this, [ this ]( const QVariant &v ) { setExtent( v.toInt() ); } );
        connect( &motion, &QVariantAnimation::finished, this, [ this ] {
            setExtent( expanded ? fullExtent() : 0 );
            this->content->setVisible( expanded );
        } );
        setExtent( fullExtent() );
    }
    bool isExpanded() const { return expanded; }
    bool isAnimating() const { return motion.state() == QAbstractAnimation::Running; }
    void setExpanded( bool value, bool animate = true ) {
        if ( value == expanded && initialized )
            return;
        initialized = true;
        expanded = value;
        motion.stop();
        const int start = axis == Qt::Horizontal ? width() : height();
        const int end = value ? fullExtent() : 0;
        if ( !value && content->isAncestorOf( QApplication::focusWidget() ) )
            content->window()->setFocus();
        if ( !animate || !isVisible() || ( reducedMotion && *reducedMotion ) ) {
            setExtent( end );
            content->setVisible( value );
            return;
        }
        content->show();
        motion.setDuration( 180 );
        motion.setStartValue( start );
        motion.setEndValue( end );
        motion.start();
    }
    QSize sizeHint() const override {
        QSize size = content->sizeHint();
        if ( axis == Qt::Horizontal )
            size.setWidth( expanded ? fullExtent() : 0 );
        else
            size.setHeight( expanded ? fullExtent() : 0 );
        return size;
    }

  protected:
    void resizeEvent( QResizeEvent *event ) override {
        QWidget::resizeEvent( event );
        content->setGeometry( 0, 0, axis == Qt::Horizontal ? fullExtent() : width(),
                              axis == Qt::Vertical ? fullExtent() : height() );
    }

  private:
    int fullExtent() const {
        QSize size = content->sizeHint().expandedTo( content->minimumSizeHint() ).expandedTo( content->minimumSize() );
        return axis == Qt::Horizontal ? size.width() : size.height();
    }
    void setExtent( int value ) {
        if ( axis == Qt::Horizontal )
            setFixedWidth( value );
        else
            setFixedHeight( value );
        updateGeometry();
    }
    QWidget *content;
    Qt::Orientation axis;
    const bool *reducedMotion;
    QVariantAnimation motion;
    bool expanded = true, initialized = false;
};
