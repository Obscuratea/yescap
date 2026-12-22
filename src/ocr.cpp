// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ocr.h"
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <cmath>
#include <memory>
#include <tesseract/baseapi.h>
#include <tesseract/resultiterator.h>

const QList<Ocr::Language> &Ocr::known()
{
    static const auto L = [](const char *code, const char *name) { return Language{QString::fromLatin1(code), QString::fromUtf8(name)}; };
    static const QList<Language> all{
        L("ara", "Arabic"), L("ben", "Bengali"), L("bul", "Bulgarian"), L("cat", "Catalan"), L("chi_sim", "Chinese (simplified)"),
        L("chi_tra", "Chinese (traditional)"), L("hrv", "Croatian"), L("ces", "Czech"), L("dan", "Danish"), L("nld", "Dutch"), L("eng", "English"),
        L("est", "Estonian"), L("fin", "Finnish"), L("fra", "French"), L("deu", "German"), L("ell", "Greek"), L("heb", "Hebrew"), L("hin", "Hindi"),
        L("hun", "Hungarian"), L("isl", "Icelandic"), L("ind", "Indonesian"), L("ita", "Italian"), L("jpn", "Japanese"), L("kor", "Korean"),
        L("lav", "Latvian"), L("lit", "Lithuanian"), L("nor", "Norwegian"), L("fas", "Persian"), L("pol", "Polish"), L("por", "Portuguese"),
        L("ron", "Romanian"), L("rus", "Russian"), L("srp", "Serbian"), L("slk", "Slovak"), L("slv", "Slovenian"), L("spa", "Spanish"),
        L("swe", "Swedish"), L("tam", "Tamil"), L("tha", "Thai"), L("tur", "Turkish"), L("ukr", "Ukrainian"), L("vie", "Vietnamese")};
    return all;
}

QString Ocr::nameOf(const QString &code)
{
    for (const Language &l : known()) {
        if (l.code == code)
            return l.name;
    }
    return code;
}

QString Ocr::ownFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/yescap/tessdata");
}

// Tesseract takes one folder, so the languages from the system are linked into ours.
static void linkSystemLanguages()
{
    const QString own = Ocr::ownFolder();
    QDir().mkpath(own);
    const auto links = QDir(own).entryInfoList({QStringLiteral("*.traineddata")}, QDir::Files | QDir::System | QDir::Hidden);
    for (const QFileInfo &l : links) {
        if (l.isSymLink() && !l.exists())
            QFile::remove(l.filePath()); // uninstalled since
    }
    const QStringList folders{qEnvironmentVariable("TESSDATA_PREFIX"), QStringLiteral("/usr/share/tessdata"),
        QStringLiteral("/usr/share/tesseract-ocr/5/tessdata"), QStringLiteral("/usr/share/tesseract/tessdata"), QStringLiteral("/usr/local/share/tessdata")};
    for (const QString &folder : folders) {
        if (folder.isEmpty())
            continue;
        const auto files = QDir(folder).entryInfoList({QStringLiteral("*.traineddata")}, QDir::Files);
        for (const QFileInfo &f : files)
            QFile::link(f.filePath(), own + QLatin1Char('/') + f.fileName()); // keeps what is there
    }
}

QStringList Ocr::installed()
{
    linkSystemLanguages();
    QStringList out;
    const auto files = QDir(ownFolder()).entryInfoList({QStringLiteral("*.traineddata")}, QDir::Files);
    for (const QFileInfo &f : files) {
        if (f.completeBaseName() != QLatin1String("osd") && f.completeBaseName() != QLatin1String("equ"))
            out << f.completeBaseName();
    }
    return out;
}

OcrResult Ocr::read(const QImage &picture, const QStringList &languages)
{
    OcrResult out;
    const QStringList here = installed();
    QStringList use;
    for (const QString &l : languages) {
        if (here.contains(l))
            use << l;
    }
    if (use.isEmpty())
        use = here.contains(QLatin1String("eng")) ? QStringList{QStringLiteral("eng")} : here.mid(0, 1);
    tesseract::TessBaseAPI api;
    if (use.isEmpty() || api.Init(ownFolder().toUtf8().constData(), use.join(QLatin1Char('+')).toUtf8().constData(), tesseract::OEM_LSTM_ONLY) != 0) {
        out.error = use.isEmpty() ? QStringLiteral("No language for reading text yet. Add one in the settings.")
                                  : QStringLiteral("Tesseract could not load %1.").arg(use.join(QStringLiteral(", ")));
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
