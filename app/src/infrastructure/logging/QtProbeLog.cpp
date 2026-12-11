#include "infrastructure/logging/QtProbeLog.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>

#include "infrastructure/logging/FileLog.h"

namespace vc::infra {

std::string QtProbeLog::open() {
    close();
    const QString folder = QFileInfo(fileLogPath()).absolutePath();
    QDir().mkpath(folder);
    const QString path = folder + "/probe-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".log";
    file_.setFileName(path);
    if (!file_.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return {};
    }
    file_.write("\xEF\xBB\xBF");  // UTF-8 byte order mark, as virtualcrew.log: Windows tools then do not read it as ANSI
    return QDir::toNativeSeparators(path).toStdString();
}

void QtProbeLog::write(const std::string& line) {
    if (!file_.isOpen()) {
        return;
    }
    const QString text = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz") + " " +
                         QString::fromStdString(line) + "\n";
    file_.write(text.toUtf8());
    file_.flush();
}

void QtProbeLog::close() {
    if (file_.isOpen()) {
        file_.close();
    }
}

}  // namespace vc::infra
