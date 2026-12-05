#include "wrapped.h"

#include "profile.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QSettings>
#include <algorithm>

Wrapped::Wrapped(QObject *parent) : QObject(parent)
{
    // The last answer, so it is known at once after a restart.
    read(QJsonDocument::fromJson(QSettings().value("wrapped/events").toByteArray()).object());
}

void Wrapped::check()
{
    const QDateTime last = QSettings().value("wrapped/checkedAt").toDateTime();
    if (last.isValid() && last.secsTo(QDateTime::currentDateTime()) < 20 * 3600)
        return;
    QNetworkRequest request{QUrl(QString::fromLatin1(kEvents))};
    request.setTransferTimeout(15000);
    QNetworkReply *reply = m_net.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        QSettings settings;
        settings.setValue("wrapped/checkedAt", QDateTime::currentDateTime());
        // Not there (404) or no answer: as it was. Only a file that reads
        // replaces the last answer.
        if (reply->error() != QNetworkReply::NoError)
            return;
        const QByteArray body = reply->readAll();
        const QJsonDocument doc = QJsonDocument::fromJson(body);
        if (!doc.isObject())
            return;
        settings.setValue("wrapped/events", doc.toJson(QJsonDocument::Compact));
        read(doc.object());
        emit changed();
    });
}

void Wrapped::read(const QJsonObject &events)
{
    // {"wrapped": {"year": 2027, "opens": "2027-12-01", "closes": "2028-01-15",
    //              "page": "https://..."}}
    const QJsonObject w = events.value("wrapped").toObject();
    m_year = w.value("year").toInt();
    m_opens = QDate::fromString(w.value("opens").toString(), Qt::ISODate);
    m_closes = QDate::fromString(w.value("closes").toString(), Qt::ISODate);
    m_page = QUrl(w.value("page").toString());
    // Only a page of our own: the summary is never handed anywhere else.
    if (m_page.scheme() != QLatin1String("https") ||
        !(m_page.host() == QLatin1String("thetakanosu.github.io") ||
          m_page.host().endsWith(QLatin1String(".thetakanosu.github.io"))))
        m_page = QUrl();
}

bool Wrapped::open(const ListeningStats &stats) const
{
    const QDate today = QDate::currentDate();
    if (!m_year || !m_page.isValid() || !m_opens.isValid() || !m_closes.isValid() || today < m_opens || today > m_closes)
        return false;
    const QJsonObject y = stats.year(m_year);
    return y.value("songPlays").toInt() + y.value("videoPlays").toInt() >= 20;
}

namespace {

QJsonArray top(const QJsonObject &all, int count)
{
    QList<QJsonObject> items;
    for (const QJsonValue &v : all)
        items << v.toObject();
    std::stable_sort(items.begin(), items.end(), [](const QJsonObject &a, const QJsonObject &b) {
        return a.value("plays").toInt() > b.value("plays").toInt();
    });
    QJsonArray out;
    for (int i = 0; i < qMin(count, int(items.size())); ++i) {
        QJsonObject o;
        for (const char *field : {"title", "artist", "name", "id", "plays"})
            if (items[i].contains(QLatin1String(field)))
                o[QLatin1String(field)] = items[i].value(QLatin1String(field));
        out << o;
    }
    return out;
}

QString busiest(const QJsonObject &counts)
{
    QString best;
    int most = -1;
    for (auto it = counts.begin(); it != counts.end(); ++it)
        if (it.value().toInt() > most) {
            most = it.value().toInt();
            best = it.key();
        }
    return best;
}

} // namespace

QJsonObject Wrapped::summary(const ListeningStats &stats, int year)
{
    const QJsonObject y = stats.year(year);
    QJsonObject s;
    s["v"] = 1;
    s["year"] = year;
    s["songPlays"] = y.value("songPlays").toInt();
    s["videoPlays"] = y.value("videoPlays").toInt();
    s["songMinutes"] = int(y.value("songSeconds").toInteger() / 60);
    s["videoMinutes"] = int(y.value("videoSeconds").toInteger() / 60);
    s["songCount"] = y.value("songs").toObject().size();
    s["artistCount"] = y.value("artists").toObject().size();
    s["topSongs"] = top(y.value("songs").toObject(), 5);
    s["topArtists"] = top(y.value("artists").toObject(), 5);
    s["topVideos"] = top(y.value("videos").toObject(), 5);
    s["busiestDay"] = busiest(y.value("days").toObject());
    s["busiestHour"] = busiest(y.value("hours").toObject()).toInt();
    s["from"] = y.value("from");
    return s;
}

QUrl Wrapped::pageFor(const ListeningStats &stats) const
{
    QUrl url = m_page;
    const QByteArray data = QJsonDocument(summary(stats, m_year)).toJson(QJsonDocument::Compact);
    url.setFragment(QString::fromLatin1(data.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals)));
    return url;
}
