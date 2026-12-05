#include "lyriccard.h"

#include "icons.h"
#include "theme.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QColorDialog>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFontComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

namespace lyriccard {

namespace {

constexpr int kWidth = 1080;
constexpr int kMargin = 96;

// The middle of `source`, cut to fill `box` (a CSS cover).
void drawFilled(QPainter &p, const QRectF &box, const QImage &source)
{
    if (source.isNull())
        return;
    const qreal scale = qMax(box.width() / source.width(), box.height() / source.height());
    const QSizeF drawn(source.width() * scale, source.height() * scale);
    p.drawImage(QRectF(box.center().x() - drawn.width() / 2, box.center().y() - drawn.height() / 2,
                       drawn.width(), drawn.height()), source);
}

// A soft blur without a blur filter: down to a few dozen pixels and up
// again, twice, smoothly each time.
QImage blurred(const QImage &source, const QSize &size)
{
    QImage small = source.scaled(36, 36, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    QImage mid = small.scaled(size / 6, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    mid = mid.scaled(48, 48, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    return mid.scaled(size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
}

qreal luminance(const QColor &c)
{
    return 0.2126 * c.redF() + 0.7152 * c.greenF() + 0.0722 * c.blueF();
}

} // namespace

QColor coverColour(const QPixmap &cover)
{
    if (cover.isNull())
        return QColor(70, 52, 140);
    // The most colourful of the cover's 16x16 colours, weighed by how much
    // of it there is: an average of a cover is mostly brown.
    const QImage small = cover.toImage().scaled(16, 16, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QColor best = small.pixelColor(8, 8);
    qreal bestScore = -1;
    for (int y = 0; y < small.height(); ++y)
        for (int x = 0; x < small.width(); ++x) {
            const QColor c = small.pixelColor(x, y);
            const qreal score = c.hsvSaturationF() * (0.35 + c.valueF());
            if (score > bestScore) {
                bestScore = score;
                best = c;
            }
        }
    return QColor::fromHsv(best.hsvHue(), qBound(60, best.hsvSaturation(), 200), qBound(80, best.value(), 170));
}

QImage render(const Spec &spec)
{
    const int height = spec.shape == Shape::Story ? 1920 : 1080;
    QImage image(kWidth, height, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::black);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.setRenderHint(QPainter::TextAntialiasing);
    const QRectF all(0, 0, kWidth, height);

    // The ground, and whether the words on it are light.
    bool light = true;
    switch (spec.ground) {
    case Ground::CoverColour:
    case Ground::Colour: {
        const QColor base = spec.ground == Ground::Colour && spec.colour.isValid() ? spec.colour : coverColour(spec.cover);
        QLinearGradient ground(all.topLeft(), all.bottomLeft());
        ground.setColorAt(0, base.lighter(112));
        ground.setColorAt(1, base.darker(135));
        p.fillRect(all, ground);
        light = luminance(base) < 0.6;
        break;
    }
    case Ground::BlurredCover:
        drawFilled(p, all, blurred(spec.cover.toImage(), image.size()));
        p.fillRect(all, QColor(0, 0, 0, 105));
        break;
    case Ground::Picture:
        drawFilled(p, all, spec.picture);
        p.fillRect(all, QColor(0, 0, 0, 80));
        break;
    }
    const QColor ink = light ? QColor(255, 255, 255) : QColor(18, 18, 18);
    QColor soft = ink;
    soft.setAlphaF(light ? 0.72 : 0.68);

    // Measure first: the song's row, the lines, the mark; then place the
    // whole block in the middle.
    const qreal textWidth = kWidth - 2 * kMargin;
    const qreal coverSide = 132;
    QFont titleFont(QStringLiteral("Segoe UI"));
    titleFont.setPixelSize(40);
    titleFont.setWeight(QFont::Bold);
    QFont artistFont(QStringLiteral("Segoe UI"));
    artistFont.setPixelSize(32);
    QFont markFont(QStringLiteral("Segoe UI"));
    markFont.setPixelSize(30);
    markFont.setWeight(QFont::DemiBold);
    const qreal songRow = spec.songOnCard ? coverSide + 64 : 0;
    const qreal markRow = spec.mark ? 60 + 56 : 0;
    const qreal room = height - 2 * kMargin - songRow - markRow;

    const QString words = spec.lines.trimmed();
    const int flags = int(spec.align) | Qt::AlignTop | Qt::TextWordWrap;
    QFont lineFont = spec.font;
    int size = qBound(28, spec.size, 140);
    QRectF used;
    for (;; size -= 2) {
        lineFont.setPixelSize(size);
        used = QFontMetricsF(lineFont).boundingRect(QRectF(0, 0, textWidth, 100000), flags, words);
        if (used.height() <= room || size <= 28)
            break;
    }
    const qreal block = songRow + used.height();
    // The block in the middle of what the mark leaves; on a story a little
    // above it, as Spotify's.
    qreal y = qMax<qreal>(kMargin, (height - markRow - block) / 2 - (spec.shape == Shape::Story ? 40 : 0));

    if (spec.songOnCard) {
        const QRectF coverBox(kMargin, y, coverSide, coverSide);
        QPainterPath round;
        round.addRoundedRect(coverBox, 14, 14);
        p.save();
        p.setClipPath(round);
        if (spec.cover.isNull())
            p.fillRect(coverBox, QColor(255, 255, 255, 40));
        else
            drawFilled(p, coverBox, spec.cover.toImage());
        p.restore();
        const qreal textLeft = coverBox.right() + 32;
        const QRectF titleBox(textLeft, y + 22, kWidth - kMargin - textLeft, 52);
        p.setFont(titleFont);
        p.setPen(ink);
        p.drawText(titleBox, Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetricsF(titleFont).elidedText(spec.title, Qt::ElideRight, titleBox.width()));
        p.setFont(artistFont);
        p.setPen(soft);
        const QRectF artistBox(textLeft, titleBox.bottom() + 4, titleBox.width(), 44);
        p.drawText(artistBox, Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetricsF(artistFont).elidedText(spec.artist, Qt::ElideRight, artistBox.width()));
        y += songRow;
    }

    p.setFont(lineFont);
    p.setPen(ink);
    p.drawText(QRectF(kMargin, y, textWidth, used.height() + 4), flags, words);

    if (spec.mark) {
        const qreal ghost = 46;
        const QString name = QStringLiteral("Ghost Engine");
        const qreal nameWidth = QFontMetricsF(markFont).horizontalAdvance(name);
        const qreal total = ghost + 14 + nameWidth;
        const qreal left = spec.align & Qt::AlignHCenter ? (kWidth - total) / 2 : kMargin;
        const qreal top = height - kMargin - ghost;
        QColor shadow = ink;
        shadow.setAlphaF(0.25);
        icons::paintGhost(p, QRectF(left, top, ghost, ghost), soft, shadow);
        p.setFont(markFont);
        p.setPen(soft);
        p.drawText(QRectF(left + ghost + 14, top, nameWidth + 4, ghost), Qt::AlignLeft | Qt::AlignVCenter, name);
    }
    p.end();
    return image;
}

} // namespace lyriccard

using namespace lyriccard;

// The picture as it will be, scaled to the room it has.
class LyricCardDialog::Preview : public QWidget {
public:
    QImage image;
    QSize sizeHint() const override { return {338, 600}; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (image.isNull())
            return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const QSizeF fit = QSizeF(image.size()).scaled(QSizeF(size()), Qt::KeepAspectRatio);
        const QRectF box((width() - fit.width()) / 2, (height() - fit.height()) / 2, fit.width(), fit.height());
        QPainterPath round;
        round.addRoundedRect(box, 12, 12);
        p.setClipPath(round);
        p.drawImage(box, image);
    }
};

LyricCardDialog::LyricCardDialog(const QString &lines, const QString &title, const QString &artist,
                                 const QPixmap &cover, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Share lyrics as a picture"));
    m_spec.lines = lines;
    m_spec.title = title;
    m_spec.artist = artist;
    m_spec.cover = cover;
    // The last look chosen, kept (not the picture of one's own).
    const QSettings settings;
    m_spec.ground = Ground(qBound(0, settings.value("lyriccard/ground", 0).toInt(), 2));
    m_spec.colour = QColor(settings.value("lyriccard/colour", QStringLiteral("#3a2a6e")).toString());
    m_spec.font = QFont(settings.value("lyriccard/font", QStringLiteral("Segoe UI")).toString());
    m_spec.font.setWeight(settings.value("lyriccard/bold", true).toBool() ? QFont::Bold : QFont::Normal);
    m_spec.font.setItalic(settings.value("lyriccard/italic", false).toBool());
    m_spec.size = settings.value("lyriccard/size", 72).toInt();
    m_spec.align = settings.value("lyriccard/centre", false).toBool() ? Qt::AlignHCenter : Qt::AlignLeft;
    m_spec.shape = Shape(qBound(0, settings.value("lyriccard/shape", 0).toInt(), 1));
    m_spec.songOnCard = settings.value("lyriccard/song", true).toBool();
    m_spec.mark = settings.value("lyriccard/mark", true).toBool();

    m_preview = new Preview;
    m_preview->setMinimumSize(300, 534);

    auto label = [](const QString &text) {
        auto *l = new QLabel(text);
        l->setObjectName("statLabel");
        return l;
    };
    m_lines = new QPlainTextEdit(lines);
    m_lines->setPlaceholderText(QStringLiteral("The lines to share"));
    m_lines->setMinimumHeight(110);
    // A box one can see is there to type in.
    m_lines->setStyleSheet(QStringLiteral("QPlainTextEdit { background: rgba(255,255,255,0.06); border: 1px solid "
                                          "rgba(255,255,255,0.12); border-radius: 8px; padding: 6px; }"));

    m_ground = new QComboBox;
    m_ground->addItems({QStringLiteral("The cover's colour"), QStringLiteral("The cover, blurred"),
                        QStringLiteral("A colour..."), QStringLiteral("A picture...")});
    m_ground->setCurrentIndex(int(m_spec.ground));

    m_font = new QFontComboBox;
    m_font->setCurrentFont(m_spec.font);
    m_bold = new QCheckBox(QStringLiteral("Bold"));
    m_bold->setChecked(m_spec.font.weight() >= QFont::DemiBold);
    m_italic = new QCheckBox(QStringLiteral("Italic"));
    m_italic->setChecked(m_spec.font.italic());
    m_size = new QSlider(Qt::Horizontal);
    m_size->setRange(36, 130);
    m_size->setValue(m_spec.size);

    auto *left = new QPushButton(QStringLiteral("Left"));
    auto *centre = new QPushButton(QStringLiteral("Centre"));
    m_align = new QButtonGroup(this);
    for (QPushButton *b : {left, centre}) {
        b->setCheckable(true);
        b->setObjectName("chip");
        b->setCursor(Qt::PointingHandCursor);
    }
    m_align->addButton(left, 0);
    m_align->addButton(centre, 1);
    (m_spec.align & Qt::AlignHCenter ? centre : left)->setChecked(true);

    m_shape = new QComboBox;
    m_shape->addItems({QStringLiteral("Story (9:16)"), QStringLiteral("Square post (1:1)")});
    m_shape->setCurrentIndex(int(m_spec.shape));
    m_songOnCard = new QCheckBox(QStringLiteral("Show the song (cover, title, artist)"));
    m_songOnCard->setChecked(m_spec.songOnCard);
    m_mark = new QCheckBox(QStringLiteral("Ghost Engine at the bottom"));
    m_mark->setChecked(m_spec.mark);

    auto *form = new QGridLayout;
    form->setHorizontalSpacing(14);
    form->setVerticalSpacing(10);
    int row = 0;
    form->addWidget(label(QStringLiteral("Lines")), row, 0, Qt::AlignTop);
    form->addWidget(m_lines, row++, 1);
    form->addWidget(label(QStringLiteral("Background")), row, 0);
    form->addWidget(m_ground, row++, 1);
    form->addWidget(label(QStringLiteral("Font")), row, 0);
    auto *fontRow = new QHBoxLayout;
    fontRow->addWidget(m_font, 1);
    fontRow->addWidget(m_bold);
    fontRow->addWidget(m_italic);
    form->addLayout(fontRow, row++, 1);
    form->addWidget(label(QStringLiteral("Size")), row, 0);
    form->addWidget(m_size, row++, 1);
    form->addWidget(label(QStringLiteral("Align")), row, 0);
    auto *alignRow = new QHBoxLayout;
    alignRow->addWidget(left);
    alignRow->addWidget(centre);
    alignRow->addStretch();
    form->addLayout(alignRow, row++, 1);
    form->addWidget(label(QStringLiteral("Shape")), row, 0);
    form->addWidget(m_shape, row++, 1);
    form->addWidget(m_songOnCard, row++, 1);
    form->addWidget(m_mark, row++, 1);

    m_note = label(QString());
    m_note->setWordWrap(true);
    auto *copy = new QPushButton(QStringLiteral("Copy picture"));
    copy->setObjectName("primary");
    copy->setCursor(Qt::PointingHandCursor);
    copy->setDefault(true);
    auto *save = new QPushButton(QStringLiteral("Save as..."));
    auto *close = new QPushButton(QStringLiteral("Close"));
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(m_note, 1);
    buttons->addWidget(close);
    buttons->addWidget(save);
    buttons->addWidget(copy);

    auto *controls = new QVBoxLayout;
    controls->addLayout(form);
    controls->addStretch();
    controls->addLayout(buttons);
    auto *main = new QHBoxLayout(this);
    main->setContentsMargins(20, 20, 20, 20);
    main->setSpacing(24);
    main->addWidget(m_preview);
    main->addLayout(controls, 1);
    resize(980, 680);

    // Typing redraws once it pauses: the picture is 1080 wide.
    auto *soon = new QTimer(this);
    soon->setSingleShot(true);
    soon->setInterval(120);
    connect(soon, &QTimer::timeout, this, &LyricCardDialog::refresh);
    connect(m_lines, &QPlainTextEdit::textChanged, soon, qOverload<>(&QTimer::start));
    connect(m_size, &QSlider::valueChanged, soon, qOverload<>(&QTimer::start));
    for (QCheckBox *box : {m_bold, m_italic, m_songOnCard, m_mark})
        connect(box, &QCheckBox::toggled, this, &LyricCardDialog::refresh);
    connect(m_font, &QFontComboBox::currentFontChanged, this, &LyricCardDialog::refresh);
    connect(m_shape, &QComboBox::currentIndexChanged, this, &LyricCardDialog::refresh);
    connect(m_align, &QButtonGroup::idClicked, this, &LyricCardDialog::refresh);
    int lastGround = m_ground->currentIndex();
    connect(m_ground, &QComboBox::activated, this, [this, lastGround](int index) mutable {
        if (index == int(Ground::Colour)) {
            const QColor picked = QColorDialog::getColor(m_spec.colour, this, QStringLiteral("Background colour"));
            if (!picked.isValid()) {
                const QSignalBlocker quiet(m_ground);
                m_ground->setCurrentIndex(lastGround);
                return;
            }
            m_spec.colour = picked;
        } else if (index == int(Ground::Picture)) {
            const QString file = QFileDialog::getOpenFileName(this, QStringLiteral("Choose a background"),
                QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
                QStringLiteral("Pictures (*.png *.jpg *.jpeg *.webp *.bmp *.gif)"));
            const QImage picture(file);
            if (file.isEmpty() || picture.isNull()) {
                const QSignalBlocker quiet(m_ground);
                m_ground->setCurrentIndex(lastGround);
                return;
            }
            m_spec.picture = picture.width() > 2160 ? picture.scaledToWidth(2160, Qt::SmoothTransformation) : picture;
        }
        lastGround = index;
        refresh();
    });
    connect(copy, &QPushButton::clicked, this, &LyricCardDialog::copyPicture);
    connect(save, &QPushButton::clicked, this, &LyricCardDialog::savePicture);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    refresh();
}

void LyricCardDialog::refresh()
{
    m_spec.lines = m_lines->toPlainText();
    m_spec.ground = Ground(m_ground->currentIndex());
    m_spec.font = m_font->currentFont();
    m_spec.font.setWeight(m_bold->isChecked() ? QFont::Bold : QFont::Normal);
    m_spec.font.setItalic(m_italic->isChecked());
    m_spec.size = m_size->value();
    m_spec.align = m_align->checkedId() == 1 ? Qt::AlignHCenter : Qt::AlignLeft;
    m_spec.shape = Shape(m_shape->currentIndex());
    m_spec.songOnCard = m_songOnCard->isChecked();
    m_spec.mark = m_mark->isChecked();
    m_preview->image = lyriccard::render(m_spec);
    m_preview->update();
    m_note->clear();

    QSettings settings;
    if (m_spec.ground != Ground::Picture)
        settings.setValue("lyriccard/ground", int(m_spec.ground));
    settings.setValue("lyriccard/colour", m_spec.colour.name());
    settings.setValue("lyriccard/font", m_spec.font.family());
    settings.setValue("lyriccard/bold", m_bold->isChecked());
    settings.setValue("lyriccard/italic", m_italic->isChecked());
    settings.setValue("lyriccard/size", m_spec.size);
    settings.setValue("lyriccard/centre", m_align->checkedId() == 1);
    settings.setValue("lyriccard/shape", int(m_spec.shape));
    settings.setValue("lyriccard/song", m_spec.songOnCard);
    settings.setValue("lyriccard/mark", m_spec.mark);
}

void LyricCardDialog::copyPicture()
{
    QApplication::clipboard()->setImage(lyriccard::render(m_spec));
    m_note->setText(QStringLiteral("Copied: paste it into a chat or a story."));
}

void LyricCardDialog::savePicture()
{
    QString name = m_spec.title.isEmpty() ? QStringLiteral("lyrics") : m_spec.title + QStringLiteral(" lyrics");
    name.replace(QRegularExpression(QStringLiteral(R"([\\/:*?"<>|]+)")), QStringLiteral(" "));
    const QString file = QFileDialog::getSaveFileName(this, QStringLiteral("Save the picture"),
        QDir(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)).filePath(name.trimmed() + QStringLiteral(".png")),
        QStringLiteral("PNG picture (*.png)"));
    if (file.isEmpty())
        return;
    if (lyriccard::render(m_spec).save(file, "PNG"))
        m_note->setText(QStringLiteral("Saved."));
    else
        m_note->setText(QStringLiteral("The picture couldn't be saved there."));
}
