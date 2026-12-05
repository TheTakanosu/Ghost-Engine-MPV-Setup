#include "queuepanel.h"

#include "theme.h"

#include <QContextMenuEvent>
#include <QHBoxLayout>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

namespace {

constexpr int kRowRole = Qt::UserRole;   // the row's place in the shown list

// One row: a cover, the song and its artist; a section's heading in bold.
class RowDelegate : public QStyledItemDelegate {
public:
    explicit RowDelegate(const QList<QueuePanel::Row> *rows, QObject *parent)
        : QStyledItemDelegate(parent), m_rows(rows) {}

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &index) const override
    {
        const qreal z = theme::zoom();
        const auto *row = rowAt(index);
        if (row && row->kind == QueuePanel::Row::Header)
            return QSize(0, qRound(40 * z));
        return QSize(0, qRound(58 * z));
    }

    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const auto *row = rowAt(index);
        if (!row)
            return;
        const qreal z = theme::zoom();
        const theme::Palette &c = theme::c();
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        QRect r = option.rect.adjusted(qRound(8 * z), 0, -qRound(8 * z), 0);
        if (row->kind == QueuePanel::Row::Header) {
            QFont f = option.font;
            f.setPointSizeF(f.pointSizeF() * 1.12);
            f.setWeight(QFont::Bold);
            p->setFont(f);
            p->setPen(c.textBright);
            QRect text = r.adjusted(qRound(8 * z), qRound(10 * z), 0, 0);
            if (!row->artist.isEmpty()) {
                QFont b = option.font;
                b.setWeight(QFont::DemiBold);
                const int w = QFontMetrics(b).horizontalAdvance(row->artist) + qRound(8 * z);
                p->setFont(b);
                p->setPen((option.state & QStyle::State_MouseOver) ? c.textBright : c.muted);
                p->drawText(QRect(r.right() - w, text.top(), w, text.height()), Qt::AlignLeft | Qt::AlignVCenter, row->artist);
                text.setRight(r.right() - w - qRound(8 * z));
                p->setFont(f);
                p->setPen(c.textBright);
            }
            p->drawText(text, Qt::AlignLeft | Qt::AlignVCenter,
                        QFontMetrics(f).elidedText(row->title, Qt::ElideRight, text.width()));
            p->restore();
            return;
        }
        if (option.state & QStyle::State_MouseOver) {
            QPainterPath bg;
            bg.addRoundedRect(QRectF(r).adjusted(0, qRound(2 * z), 0, -qRound(2 * z)), 6 * z, 6 * z);
            p->fillPath(bg, c.raised);
        }
        const int side = qRound(44 * z);
        const QRect cover(r.left() + qRound(8 * z), r.center().y() - side / 2, side, side);
        QPainterPath clip;
        clip.addRoundedRect(QRectF(cover), 4 * z, 4 * z);
        if (!row->cover.isNull()) {
            p->save();
            p->setClipPath(clip);
            const QPixmap scaled = row->cover.scaled(cover.size() * p->device()->devicePixelRatioF(),
                                                     Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
            QRectF source(0, 0, scaled.width(), scaled.height());
            const qreal want = qreal(scaled.height());   // square: the middle of a wide picture
            if (scaled.width() > want)
                source = QRectF((scaled.width() - want) / 2, 0, want, want);
            p->drawPixmap(QRectF(cover), scaled, source);
            p->restore();
        } else {
            p->fillPath(clip, theme::placeholderFor(row->title));
        }
        const int textLeft = cover.right() + qRound(12 * z);
        const QRect text(textLeft, r.top(), r.right() - textLeft - qRound(6 * z), r.height());
        QFont title = option.font;
        title.setWeight(QFont::DemiBold);
        const QFontMetrics tm(title);
        const QFontMetrics sm(option.font);
        const int gap = qRound(2 * z);
        const int top = text.center().y() - (tm.height() + gap + sm.height()) / 2;
        p->setFont(title);
        p->setPen(row->playing ? c.accentText : c.textBright);
        p->drawText(QRect(text.left(), top, text.width(), tm.height()), Qt::AlignLeft | Qt::AlignVCenter,
                    tm.elidedText(row->title, Qt::ElideRight, text.width()));
        QString sub = row->artist;
        if (row->suggested)
            sub = sub.isEmpty() ? QStringLiteral("Suggested") : QStringLiteral("Suggested  ·  ") + sub;
        p->setFont(option.font);
        p->setPen(c.muted);
        p->drawText(QRect(text.left(), top + tm.height() + gap, text.width(), sm.height()), Qt::AlignLeft | Qt::AlignVCenter,
                    sm.elidedText(sub, Qt::ElideRight, text.width()));
        p->restore();
    }

    const QueuePanel::Row *rowAt(const QModelIndex &index) const
    {
        const int i = index.data(kRowRole).toInt();
        return i >= 0 && i < m_rows->size() ? &m_rows->at(i) : nullptr;
    }

    const QList<QueuePanel::Row> *m_rows;
};

} // namespace

QueuePanel::QueuePanel(QWidget *parent) : QWidget(parent)
{
    setObjectName("panel");
    setAttribute(Qt::WA_StyledBackground);
    setMinimumWidth(qRound(340 * theme::zoom()));
    theme::style(this, "QPushButton#qTab { background: transparent; border: none; border-bottom: 2px solid transparent;"
        "  padding: 6px 2px; margin-right: 14px; font-size: 11pt; font-weight: 700; color: @muted; }"
        "QPushButton#qTab:hover { color: @textBright; }"
        "QPushButton#qTab:checked { color: @textBright; border-bottom-color: @accent; }"
        "QListWidget { background: transparent; border: none; outline: none; }"
        "QListWidget::item { background: transparent; border: none; }");

    m_queueTab = new QPushButton("Queue");
    m_recentTab = new QPushButton("Recently played");
    for (QPushButton *tab : {m_queueTab, m_recentTab}) {
        tab->setObjectName("qTab");
        tab->setCheckable(true);
        tab->setCursor(Qt::PointingHandCursor);
    }
    m_queueTab->setChecked(true);
    connect(m_queueTab, &QPushButton::clicked, this, [this] { showTab(false); });
    connect(m_recentTab, &QPushButton::clicked, this, [this] { showTab(true); });
    auto *close = new QPushButton(QString(QChar(0xE8BB)));
    close->setObjectName("glyph");
    close->setToolTip("Hide the queue");
    close->setCursor(Qt::PointingHandCursor);
    connect(close, &QPushButton::clicked, this, [this] { if (onClose) onClose(); });
    auto *top = new QHBoxLayout;
    top->setContentsMargins(16, 10, 10, 4);
    top->setSpacing(0);
    top->addWidget(m_queueTab);
    top->addWidget(m_recentTab);
    top->addStretch(1);
    top->addWidget(close, 0, Qt::AlignVCenter);

    m_list = new QListWidget;
    m_list->setMouseTracking(true);
    m_list->viewport()->setMouseTracking(true);
    m_list->setSelectionMode(QAbstractItemView::NoSelection);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setUniformItemSizes(false);
    m_list->setItemDelegate(new RowDelegate(m_recentShown ? &m_recent : &m_queue, m_list));
    m_list->viewport()->installEventFilter(this);
    m_list->viewport()->setCursor(Qt::PointingHandCursor);

    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 8);
    column->setSpacing(4);
    column->addLayout(top);
    column->addWidget(m_list, 1);
}

void QueuePanel::showTab(bool recent)
{
    m_queueTab->setChecked(!recent);
    m_recentTab->setChecked(recent);
    if (recent == m_recentShown)
        return;
    m_recentShown = recent;
    m_list->itemDelegate()->deleteLater();
    m_list->setItemDelegate(new RowDelegate(recent ? &m_recent : &m_queue, m_list));
    fill(recent ? m_recent : m_queue);
    m_list->verticalScrollBar()->setValue(0);
    if (onTab)
        onTab();
}

void QueuePanel::setQueue(const QList<Row> &rows)
{
    m_queue = rows;
    if (!m_recentShown)
        fill(m_queue);
}

void QueuePanel::setRecent(const QList<Row> &rows)
{
    m_recent = rows;
    if (m_recentShown)
        fill(m_recent);
}

void QueuePanel::fill(const QList<Row> &rows)
{
    // Filled again on every change of what plays: the place in the list is
    // kept, so a song ending doesn't throw the view back to the top.
    const int scrolled = m_list->verticalScrollBar()->value();
    m_list->setUpdatesEnabled(false);
    if (m_list->count() != rows.size()) {
        m_list->clear();
        for (int i = 0; i < rows.size(); ++i) {
            auto *item = new QListWidgetItem;
            item->setData(kRowRole, i);
            m_list->addItem(item);
        }
    }
    // Same count: the rows are painted from the list itself, nothing to redo
    // but the sizes (a header where a song was).
    m_list->doItemsLayout();
    m_list->setUpdatesEnabled(true);
    m_list->verticalScrollBar()->setValue(scrolled);
    m_list->viewport()->update();
}

bool QueuePanel::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_list->viewport())
        return QWidget::eventFilter(watched, event);
    const QList<Row> &rows = m_recentShown ? m_recent : m_queue;
    if (event->type() == QEvent::MouseButtonRelease) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        QListWidgetItem *item = m_list->itemAt(mouse->position().toPoint());
        if (!item || mouse->button() != Qt::LeftButton)
            return false;
        const int i = item->data(kRowRole).toInt();
        if (i < 0 || i >= rows.size())
            return false;
        const Row &row = rows[i];
        if (row.kind == Row::Header) {
            // Its button is at the right end of the heading.
            if (!row.artist.isEmpty() && mouse->position().x() > m_list->viewport()->width() * 0.6 && onClearQueue)
                onClearQueue();
            return true;
        }
        if (m_recentShown) {
            if (onPlayRecent)
                onPlayRecent(row.index);
        } else if (!row.playing && onPlay) {
            onPlay(row.index);
        }
        return true;
    }
    if (event->type() == QEvent::MouseButtonDblClick)
        return true;   // a second click is one more play, not a double one
    if (event->type() == QEvent::ContextMenu) {
        auto *menuEvent = static_cast<QContextMenuEvent *>(event);
        if (QListWidgetItem *item = m_list->itemAt(menuEvent->pos()))
            menuFor(item, menuEvent->globalPos());
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void QueuePanel::menuFor(QListWidgetItem *item, const QPoint &global)
{
    const QList<Row> &rows = m_recentShown ? m_recent : m_queue;
    const int i = item->data(kRowRole).toInt();
    if (i < 0 || i >= rows.size() || rows[i].kind == Row::Header)
        return;
    const Row row = rows[i];
    const bool recent = m_recentShown;
    QMenu menu(this);
    if (recent) {
        menu.addAction("Play", this, [this, row] { if (onPlayRecent) onPlayRecent(row.index); });
        menu.addAction("Add to queue", this, [this, row] { if (onQueueRecent) onQueueRecent(row.index); });
    } else {
        if (!row.playing)
            menu.addAction("Play", this, [this, row] { if (onPlay) onPlay(row.index); });
        if (row.queued)
            menu.addAction("Remove from queue", this, [this, row] { if (onRemove) onRemove(row.index); });
    }
    if (!row.artist.isEmpty())
        menu.addAction("Go to artist", this, [this, row, recent] { if (onArtist) onArtist(row.index, recent); });
    if (!menu.isEmpty())
        menu.exec(global);
}
