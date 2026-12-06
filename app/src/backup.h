#pragma once

#include <QString>

// A backup of what is the user's own (Batin, 2026-12-05): the lists in
// Music\Ghost Engine, the listening history, the profile's pictures and the
// playlist covers, and the settings, in one zip. Left out: the caches and
// the songs kept for offline (they come again by themselves), and anything
// that signs in (cookies stay out of a file that may be passed around).
namespace backup {

// Where a backup is suggested: Documents, named by the day.
QString suggestedPath();

// Writes the zip; false with a reason in *error.
bool create(const QString &zipPath, QString *error);

// Checks that the zip is a Ghost Engine backup, then puts its files and
// settings in place: a list or picture of the same name is replaced, one the
// backup does not have is kept. The current ones are backed up first, next to
// the suggested path ("before restore"), its path in *saved.
bool restore(const QString &zipPath, QString *error, QString *saved);

// Unpacks a zip into a folder (names keep their letters). For a Google
// Takeout export, too.
bool unzip(const QString &zipPath, const QString &folder, QString *error);

} // namespace backup
