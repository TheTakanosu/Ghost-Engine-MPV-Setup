#pragma once

#include <QAbstractScrollArea>
#include <QComboBox>
#include <QCoreApplication>
#include <QEvent>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QWidget>

// The wheel scrolls the page, not a list or slider the pointer passes over
// on the way: one tick on the region list made it Afghanistan (its first
// country) and YouTube then found nothing (Batın, 2026-11-08); scrolling the
// lyric card's form changed its Blur, Size and Font as the pointer crossed
// them (2026-12-05). A list or slider takes the wheel only once it was clicked.
class WheelGuard : public QObject
{
public:
    using QObject::QObject;

    // Guards every combo box, slider and spin box under root.
    static void protect(QWidget *root)
    {
        auto *guard = new WheelGuard(root);
        QList<QWidget *> wheeled;
        for (QComboBox *box : root->findChildren<QComboBox *>())
            wheeled << box;
        for (QAbstractSlider *slider : root->findChildren<QAbstractSlider *>())
            if (!qobject_cast<QScrollBar *>(slider))
                wheeled << slider;
        for (QAbstractSpinBox *spin : root->findChildren<QAbstractSpinBox *>())
            wheeled << spin;
        for (QWidget *w : wheeled) {
            w->setFocusPolicy(Qt::StrongFocus);
            w->installEventFilter(guard);
        }
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Wheel) {
            auto *widget = static_cast<QWidget *>(watched);
            if (!widget->hasFocus()) {
                // On to the page, which scrolls.
                for (QWidget *up = widget->parentWidget(); up; up = up->parentWidget())
                    if (auto *area = qobject_cast<QAbstractScrollArea *>(up)) {
                        QCoreApplication::sendEvent(area->viewport(), event);
                        break;
                    }
                return true;
            }
        }
        return false;
    }
};
