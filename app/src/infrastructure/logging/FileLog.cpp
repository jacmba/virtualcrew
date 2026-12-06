#include "infrastructure/logging/FileLog.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QMutexLocker>
#include <QStandardPaths>

namespace vc::infra {

namespace {

QMutex g_mutex;
QFile g_file;
QtMessageHandler g_previous = nullptr;

QString folder() {
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/VirtualCrew";
}

const char* levelName(QtMsgType type) {
    switch (type) {
        case QtDebugMsg: return "DEBUG";
        case QtInfoMsg: return "INFO";
        case QtWarningMsg: return "WARN";
        case QtCriticalMsg: return "ERROR";
        case QtFatalMsg: return "FATAL";
    }
    return "?";
}

void handler(QtMsgType type, const QMessageLogContext& context, const QString& message) {
    {
        QMutexLocker lock(&g_mutex);
        if (g_file.isOpen()) {
            const QString line = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz") + " [" +
                                 levelName(type) + "] " + message + "\n";
            g_file.write(line.toUtf8());
            g_file.flush();
        }
    }
    if (g_previous) {
        g_previous(type, context, message);
    }
}

}  // namespace

QString fileLogPath() {
    return folder() + "/virtualcrew.log";
}

void installFileLog() {
    QDir().mkpath(folder());
    const QString path = fileLogPath();
    const QString previous = folder() + "/virtualcrew.previous.log";
    QFile::remove(previous);
    QFile::rename(path, previous);

    g_file.setFileName(path);
    g_file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text);  // on failure: no file, still forwards
    g_previous = qInstallMessageHandler(handler);
}

}  // namespace vc::infra
