#pragma once

#include <QList>
#include <QPointer>
#include <QWidget>
#include <functional>

class QLabel;
class QPushButton;

// The first-run tour (1.8.0, Batin's idea): the window dims, one part of it
// at a time stays lit with a short note beside it, Next / Skip tour. Shown
// once on a new install; Settings shows it again. Plain light and a card,
// no animation: what it says matters first.
class Tour : public QWidget {
public:
    struct Step {
        QPointer<QWidget> target;            // lit; none or hidden: the note in the middle
        std::function<QWidget *()> pick;     // or chosen as the step opens (a widget that may be hidden)
        QString title;
        QString text;
    };
    Tour(QWidget *window, const QList<Step> &steps);
    std::function<void()> onDone;

protected:
    void paintEvent(QPaintEvent *) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void mousePressEvent(QMouseEvent *) override {}
    void keyPressEvent(QKeyEvent *event) override;

private:
    void show(int index);
    void finish();
    QRect hole() const;
    void placeCard();

    QList<Step> m_steps;
    int m_index = 0;
    QPointer<QWidget> m_target;
    QWidget *m_card;
    QLabel *m_count;
    QLabel *m_title;
    QLabel *m_text;
    QPushButton *m_skip;
    QPushButton *m_next;
};
