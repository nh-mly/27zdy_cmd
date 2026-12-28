#include "Logger.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QMutexLocker>
#include <cstdio>
namespace {
QString logPath; QMutex logMutex;
void handler(QtMsgType type, const QMessageLogContext&, const QString& text) {
    QMutexLocker lock(&logMutex);
    const auto line = QStringLiteral("%1 [%2] %3\n").arg(QDateTime::currentDateTime().toString(Qt::ISODateWithMs)).arg(static_cast<int>(type)).arg(text).toUtf8();
    QFile file(logPath); if (file.open(QIODevice::Append)) file.write(line);
    std::fwrite(line.constData(), 1, static_cast<size_t>(line.size()), stderr);
}
}
void rm::Logger::install(const QString& directory) {
    QDir().mkpath(directory); logPath = directory + "/terminal-" + QDateTime::currentDateTime().toString("yyyyMMdd") + ".log";
    auto files = QDir(directory).entryInfoList({"terminal-*.log"}, QDir::Files, QDir::Time);
    for (qsizetype i = 6; i < files.size(); ++i) QFile::remove(files[i].absoluteFilePath());
    qInstallMessageHandler(handler);
}
