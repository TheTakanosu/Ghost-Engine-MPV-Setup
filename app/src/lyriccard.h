#pragma once

#include <QColor>
#include <QFont>
#include <QImage>
#include <QPixmap>
#include <QPointF>
#include <QString>
#include <QWidget>

class QButtonGroup;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QSlider;
class QSpinBox;
class ToggleSwitch;

// A few lines of a song as a picture to share (Batin and a friend of his,
// 2026-12-05): Spotify's lyrics card, with more say over it. The lines
// (editable), the background (the cover's colour, the cover blurred, a
// colour, or a picture of one's own: chosen or pasted, moved, zoomed,
// blurred and dimmed), the font, its size, colour and alignment, the shape
// (story, square, 4:5 or any ratio), and who shared it (name and picture).
// Copied as a picture or saved as a PNG; nothing is sent anywhere.
namespace lyriccard {

enum class Ground { CoverColour, BlurredCover, Colour, Picture };
enum class Shape { Story, Square, Portrait, Custom };
enum class Ink { Auto, Light, Dark };

struct Spec {
    QString lines;
    QString title;
    QString artist;
    QPixmap cover;
    Ground ground = Ground::CoverColour;
    QColor colour;           // Ground::Colour
    QImage picture;          // Ground::Picture
    QPointF pan;             // the picture moved, -1..1 of what can move each way
    qreal zoom = 1;          // the picture zoomed in, 1..4
    int blur = 0;            // 0..100, the picture's or the cover's (the blurred cover starts at 60)
    int dim = 30;            // 0..80, darkening over a picture or cover
    QFont font;              // family, weight and italic; the size is fitted
    int size = 64;           // the lines' size in px at 1080 wide, largest allowed
    Qt::Alignment align = Qt::AlignLeft;
    Ink ink = Ink::Auto;
    Shape shape = Shape::Story;
    int ratioW = 9, ratioH = 16;   // Shape::Custom
    bool songOnCard = true;  // the cover, title and artist over the lines
    bool mark = true;        // "Ghost Engine" and the ghost at the foot
    QString userName;        // shown at the foot, right, when set
    QPixmap userPicture;     // beside the name, when set
};

QSize sizeOf(const Spec &spec);   // 1080 wide, the height by the shape
// The picture; `scale` below 1 for a quick preview of the same layout.
QImage render(const Spec &spec, qreal scale = 1.0);
// The colour taken from a cover for its ground.
QColor coverColour(const QPixmap &cover);

} // namespace lyriccard

// Opened over the app's window (not a window of its own), with the app
// dimmed behind it; Escape or Close shuts it.
class LyricCardDialog : public QWidget {
public:
    struct Who { QString name, handle; QPixmap picture; };
    LyricCardDialog(const QString &lines, const QString &title, const QString &artist, const QPixmap &cover,
                    const Who &who, QWidget *host);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void paintEvent(QPaintEvent *) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    class Preview;
    void refresh();
    void readControls();
    void save();
    void showPictureControls();
    bool usePicture(const QImage &picture);
    void copyPicture();
    void savePicture();
    void fitToHost();

    lyriccard::Spec m_spec;
    Who m_who;
    QWidget *m_panel;
    Preview *m_preview;
    QPlainTextEdit *m_lines;
    QComboBox *m_ground;
    QWidget *m_pictureRow;
    QWidget *m_blurRow;
    QSlider *m_blur;
    QSlider *m_dim;
    QComboBox *m_font;
    QPushButton *m_bold;
    QPushButton *m_italic;
    QSlider *m_size;
    QButtonGroup *m_align;
    QComboBox *m_ink;
    QComboBox *m_shape;
    QWidget *m_ratioRow;
    QSpinBox *m_ratioW;
    QSpinBox *m_ratioH;
    ToggleSwitch *m_songOnCard;
    ToggleSwitch *m_mark;
    ToggleSwitch *m_showName;
    ToggleSwitch *m_showPicture;
    QLabel *m_note;
    int m_lastGround = 0;
};
