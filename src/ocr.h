#pragma once
#include <QImage>
#include <QRectF>
#include <QString>
#include <QVector>

struct Word { QString text; QRectF box; int line = 0; };
struct OcrResult { QVector<Word> words; QString error; };

// Reads the text in a picture. Slow; call it from another thread.
OcrResult readText(const QImage &picture);
