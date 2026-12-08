#include "SystemInfo.h"
#include "AdbClient.h"
#include <QDir>
#include <QFile>
#include <QStorageInfo>
#include <QThread>
#include <algorithm>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
QString ps(const QString& script) {
#ifdef Q_OS_WIN
    auto r = AdbClient::run("powershell", {"-NoProfile", "-Command", script}, 15000);
    return r.out.trimmed();
#else
    Q_UNUSED(script); return {};
#endif
}
}

HostInfo SystemInfo::detect(const QString& emulatorExe, const QString& dataDir) {
    HostInfo h;
    h.cores = std::max(1, QThread::idealThreadCount());
#ifdef Q_OS_WIN
    MEMORYSTATUSEX m; m.dwLength = sizeof(m);
    if (GlobalMemoryStatusEx(&m)) h.ramMB = m.ullTotalPhys / (1024 * 1024);
    QString cpu = ps("(Get-CimInstance Win32_Processor | Select -First 1).Name");
    if (!cpu.isEmpty()) h.cpu = cpu;
    QString gpu = ps("(Get-CimInstance Win32_VideoController | % { $_.Name }) -join ' | '");
    if (!gpu.isEmpty()) h.gpu = gpu;
#else
    QFile mi("/proc/meminfo");
    if (mi.open(QIODevice::ReadOnly)) {
        for (const QByteArray& l : mi.readAll().split('\n'))
            if (l.startsWith("MemTotal:")) h.ramMB = l.simplified().split(' ').value(1).toULongLong() / 1024;
    }
    QFile ci("/proc/cpuinfo");
    if (ci.open(QIODevice::ReadOnly))
        for (const QByteArray& l : ci.readAll().split('\n'))
            if (l.startsWith("model name")) { h.cpu = QString::fromUtf8(l.mid(l.indexOf(':') + 1)).trimmed(); break; }
#endif
    QStorageInfo st(dataDir.isEmpty() ? QDir::homePath() : dataDir);
    h.freeDiskMB = st.bytesAvailable() / (1024 * 1024);

    if (!emulatorExe.isEmpty()) {
        auto r = AdbClient::run(emulatorExe, {"-accel-check"}, 15000);
        QString t = (r.out + r.err).trimmed();
        h.accelOk = r.ok;
        h.accelMsg = t.isEmpty() ? "بررسی شتاب انجام نشد" : t.split('\n').first();
    } else {
        h.accelMsg = "SDK انتخاب نشده";
    }
    return h;
}

Profile SystemInfo::preset(int level, const HostInfo& h) {
    Profile p;
    int half = std::max(1, h.cores / 2);
    switch (level) {
    case 0: p = {"Low", 1536, std::min(2, half), "swiftshader_indirect"}; break;
    case 1: p = {"Medium", 2048, std::min(3, half), "auto"}; break;
    case 2: p = {"High", 4096, std::min(6, half), "host"}; break;
    default: p = {"Ultra", 6144, std::min(8, half), "host"}; break;
    }
    // never allocate more than ~half of physical RAM
    if (h.ramMB > 0) p.ramMB = std::min<int>(p.ramMB, int(h.ramMB / 2));
    p.ramMB = std::max(p.ramMB, 1024);
    if (!h.accelOk) { p.gpuMode = "swiftshader_indirect"; p.cores = 1; }
    return p;
}

Profile SystemInfo::recommend(const HostInfo& h) {
    int level = 0;
    if (h.ramMB >= 16000) level = 3;
    else if (h.ramMB >= 8000) level = 2;
    else if (h.ramMB >= 4000) level = 1;
    // integrated-only GPU: cap at Medium
    bool dedicated = h.gpu.contains("NVIDIA", Qt::CaseInsensitive) ||
                     h.gpu.contains("Radeon RX", Qt::CaseInsensitive) ||
                     h.gpu.contains("Arc", Qt::CaseInsensitive);
    if (!dedicated) level = std::min(level, 1);
    return preset(level, h);
}

QString SystemInfo::describe(const HostInfo& h) {
    return QString("پردازنده: %1 (%2 هسته)\nرم: %3 MB\nگرافیک: %4\nفضای آزاد: %5 MB\nشتاب سخت‌افزاری: %6 — %7")
        .arg(h.cpu).arg(h.cores).arg(h.ramMB).arg(h.gpu).arg(h.freeDiskMB)
        .arg(h.accelOk ? "فعال" : "غیرفعال").arg(h.accelMsg);
}
