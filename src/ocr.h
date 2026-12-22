// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QImage>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QVector>

struct Word { QString text; QRectF box; int line = 0; };
struct OcrResult { QVector<Word> words; QString error; };

namespace Ocr {
struct Language { QString code, name; };
QStringList installed();              // Tesseract's codes: eng, deu, chi_sim...
const QList<Language> &known();       // the ones that can be downloaded
QString nameOf(const QString &code);
QString ownFolder();                  // where downloaded languages go

// Reads the text in a picture, in all these languages at once. Slow; call it from another thread.
OcrResult read(const QImage &picture, const QStringList &languages);
}
