#pragma once

#include <QPixmap>
#include <QWidget>
#include <functional>

class QListWidget;
class QListWidgetItem;
class QPushButton;

// Spotify's queue, at the right where the now playing view is (Batin,
// 2026-12-05): two tabs. Queue: what plays now, what was queued (Add to
// queue, Play next), then the rest of the list. Recently played: the last
// plays from the listening history. The app fills it; this only shows it
// and says what was clicked.
class QueuePanel : public QWidget {
public:
    struct Row {
        enum Kind { Header, Song } kind = Song;
        QString title;
        QString artist;      // a Header's: its button ("Clear queue"), if any
        QPixmap cover;
        int index = -1;      // the place in mpv's list (Queue) or in the history (Recently played)
        bool playing = false;
        bool queued = false;      // added with Add to queue / Play next
        bool suggested = false;   // added by Autoplay or Recommended
    };

    explicit QueuePanel(QWidget *parent = nullptr);

    void setQueue(const QList<Row> &rows);
    void setRecent(const QList<Row> &rows);
    bool recentShown() const { return m_recentShown; }

    std::function<void()> onClose;
    std::function<void()> onTab;   // the other tab chosen: fill it
    std::function<void()> onClearQueue;
    std::function<void(int index)> onPlay;          // a Queue row: play that place
    std::function<void(int index)> onRemove;        // a queued row taken out
    std::function<void(int index)> onPlayRecent;    // a Recently played row
    std::function<void(int index)> onQueueRecent;
    std::function<void(int index, bool recent)> onArtist;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void showTab(bool recent);
    void fill(const QList<Row> &rows);
    void menuFor(QListWidgetItem *item, const QPoint &global);

    QPushButton *m_queueTab;
    QPushButton *m_recentTab;
    QListWidget *m_list;
    QList<Row> m_queue;
    QList<Row> m_recent;
    bool m_recentShown = false;
};
