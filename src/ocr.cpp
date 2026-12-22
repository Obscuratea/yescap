#include "ocr.h"
#include <memory>
#include <tesseract/baseapi.h>
#include <tesseract/resultiterator.h>

OcrResult readText(const QImage &picture)
{
    OcrResult out;
    tesseract::TessBaseAPI api;
    if (api.Init(nullptr, "eng", tesseract::OEM_LSTM_ONLY) != 0) {
        out.error = QStringLiteral("The English text data for Tesseract is missing (package tesseract-data-eng).");
        return out;
    }
    api.SetPageSegMode(tesseract::PSM_SPARSE_TEXT);
    // Screen text is small. Tesseract reads best when letters are about 30 pixels high.
    const qreal pixels = qreal(picture.width()) * picture.height();
    const qreal scale = std::clamp(std::sqrt(16e6 / std::max(pixels, 1.0)), 1.0, 3.0);
    const QImage grey = picture.scaled(picture.size() * scale, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_Grayscale8);
    api.SetImage(grey.constBits(), grey.width(), grey.height(), 1, grey.bytesPerLine());
    api.SetSourceResolution(int(96 * scale));
    if (api.Recognize(nullptr) != 0) {
        out.error = QStringLiteral("Tesseract could not read this picture.");
        return out;
    }
    const std::unique_ptr<tesseract::ResultIterator> it(api.GetIterator());
    if (!it)
        return out;
    int line = -1;
    do {
        if (it->IsAtBeginningOf(tesseract::RIL_TEXTLINE))
            ++line;
        const std::unique_ptr<char[]> text(it->GetUTF8Text(tesseract::RIL_WORD));
        int l, t, r, b;
        if (!text || it->Confidence(tesseract::RIL_WORD) < 35 || !it->BoundingBox(tesseract::RIL_WORD, &l, &t, &r, &b))
            continue;
        const QString s = QString::fromUtf8(text.get()).trimmed();
        if (!s.isEmpty())
            out.words << Word{s, QRectF(l / scale, t / scale, (r - l) / scale, (b - t) / scale), line};
    } while (it->Next(tesseract::RIL_WORD));
    return out;
}
