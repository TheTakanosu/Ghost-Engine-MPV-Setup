#pragma once

#include <QColor>
#include <QDialog>
#include <QFont>
#include <QImage>
#include <QPixmap>
#include <QString>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QFontComboBox;
class QLabel;
class QPlainTextEdit;
class QSlider;

// A few lines of a song as a picture to share (Batin and a friend of his,
// 2026-12-05): Spotify's lyrics card, with more say over it. The lines
// (editable), the background (the cover's colour, the cover blurred, a
// colour or a picture of one's own), the font, its size and alignment, and
// the shape (a story, 1080x1920, or a square post, 1080x1080). Copied as a
// picture or saved as a PNG; nothing is sent anywhere.
namespace lyriccard {

enum class Ground { CoverColour, BlurredCover, Colour, Picture };
enum class Shape { Story, Square };

struct Spec {
    QString lines;
    QString title;
    QString artist;
    QPixmap cover;
    Ground ground = Ground::CoverColour;
    QColor colour;          // Ground::Colour
    QImage picture;         // Ground::Picture
    QFont font;             // family, weight and italic; the size is fitted
    int size = 64;          // the lines' size in px at 1080 wide, largest allowed
    Qt::Alignment align = Qt::AlignLeft;
    Shape shape = Shape::Story;
    bool songOnCard = true;  // the cover, title and artist over the lines
    bool mark = true;        // "Ghost Engine" and the ghost at the foot
};

// The picture at its full size (1080 wide).
QImage render(const Spec &spec);
// The colour taken from a cover for its ground.
QColor coverColour(const QPixmap &cover);

} // namespace lyriccard

class LyricCardDialog : public QDialog {
public:
    LyricCardDialog(const QString &lines, const QString &title, const QString &artist, const QPixmap &cover,
                    QWidget *parent = nullptr);

private:
    class Preview;
    void refresh();
    void copyPicture();
    void savePicture();

    lyriccard::Spec m_spec;
    Preview *m_preview;
    QPlainTextEdit *m_lines;
    QComboBox *m_ground;
    QFontComboBox *m_font;
    QSlider *m_size;
    QCheckBox *m_bold;
    QCheckBox *m_italic;
    QButtonGroup *m_align;
    QComboBox *m_shape;
    QCheckBox *m_songOnCard;
    QCheckBox *m_mark;
    QLabel *m_note;
};
