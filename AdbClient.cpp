#include "AdbClient.h"
#include <algorithm>
#include <QMap>
#include <QMutex>
#include <QMutexLocker>
#include <QProcess>
#include <QRegularExpression>

namespace {
QMutex g_mutex;
QString g_adb = "adb";
QString g_serial;
QMap<QString, QString> g_env;
}

void AdbClient::configure(const QString& adbPath, const QString& serial) {
    QMutexLocker l(&g_mutex);
    g_adb = adbPath;
    g_serial = serial;
}

void AdbClient::setEnv(const QString& key, const QString& value) {
    QMutexLocker l(&g_mutex);
    if (value.isEmpty()) g_env.remove(key); else g_env.insert(key, value);
}

QProcessEnvironment AdbClient::environment() {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    QMutexLocker l(&g_mutex);
    for (auto it = g_env.cbegin(); it != g_env.cend(); ++it) env.insert(it.key(), it.value());
    return env;
}

CmdResult AdbClient::run(const QString& program, const QStringList& args, int timeoutMs,
                         const QByteArray& input) {
    CmdResult r;
    QProcess p;
    p.setProcessEnvironment(environment());
#ifdef Q_OS_WIN
    // .bat/.cmd tools (sdkmanager, avdmanager): ';' in args breaks batch parsing unless every arg is quoted
    if (program.endsWith(".bat", Qt::CaseInsensitive) || program.endsWith(".cmd", Qt::CaseInsensitive)) {
        QStringList q;
        for (const QString& a : args) q << "\"" + a + "\"";
        p.setProgram(program);
        p.setNativeArguments(q.join(' '));
        p.start();
    } else {
        p.start(program, args);
    }
#else
    p.start(program, args);
#endif
    if (!p.waitForStarted(5000)) {
        r.err = "اجرا نشد: " + program;
        return r;
    }
    if (!input.isEmpty()) { p.write(input); }
    p.closeWriteChannel();
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(2000);
        r.err = "زمان دستور تمام شد";
        return r;
    }
    r.code = p.exitCode();
    r.out = QString::fromUtf8(p.readAllStandardOutput());
    r.err = QString::fromUtf8(p.readAllStandardError());
    r.ok = (p.exitStatus() == QProcess::NormalExit && r.code == 0);
    return r;
}

CmdResult AdbClient::adb(const QStringList& args, int timeoutMs) {
    QString adbPath, serial;
    { QMutexLocker l(&g_mutex); adbPath = g_adb; serial = g_serial; }
    QStringList full;
    if (!serial.isEmpty()) full << "-s" << serial;
    full << args;
    return run(adbPath, full, timeoutMs);
}

CmdResult AdbClient::shell(const QString& cmd, int timeoutMs) {
    return adb({"shell", cmd}, timeoutMs);
}

QString AdbClient::shq(const QString& s) {
    QString t = s;
    t.replace("'", "'\\''");
    return "'" + t + "'";
}

bool AdbClient::isBooted() {
    auto r = shell("getprop sys.boot_completed", 4000);
    return r.ok && r.out.trimmed() == "1";
}

CmdResult AdbClient::install(const QStringList& apks) {
    QStringList a;
    if (apks.size() == 1) a << "install" << "-r" << apks.first();
    else a << "install-multiple" << "-r" << apks;
    return adb(a, 300000);
}

QString AdbClient::explainInstallError(const QString& output) {
    static const QMap<QString, QString> m = {
        {"INSTALL_FAILED_ALREADY_EXISTS", "این برنامه از قبل نصب است."},
        {"INSTALL_FAILED_INSUFFICIENT_STORAGE", "فضای ذخیره‌سازی کافی نیست."},
        {"INSTALL_FAILED_OLDER_SDK", "این برنامه به نسخه‌ی جدیدتری از اندروید نیاز دارد."},
        {"INSTALL_FAILED_NEWER_SDK", "این برنامه برای نسخه‌ی قدیمی‌تر اندروید است."},
        {"INSTALL_FAILED_NO_MATCHING_ABIS", "معماری پردازنده‌ی برنامه (مثلاً فقط ARM) با ایمیج x86_64 سازگار نیست."},
        {"INSTALL_FAILED_UPDATE_INCOMPATIBLE", "امضای نسخه‌ی نصب‌شده با این فایل فرق دارد؛ ابتدا حذفش کنید."},
        {"INSTALL_PARSE_FAILED_NOT_APK", "فایل APK معتبر نیست."},
        {"INSTALL_PARSE_FAILED_NO_CERTIFICATES", "فایل امضا نشده است."},
        {"INSTALL_FAILED_MISSING_SPLIT", "برنامه Split است؛ همه‌ی فایل‌های APK را با هم انتخاب کنید."},
        {"INSTALL_FAILED_INVALID_APK", "فایل APK خراب است."},
    };
    static QRegularExpression re(R"(Failure \[([A-Z_]+))");
    auto mt = re.match(output);
    if (!mt.hasMatch()) return output.trimmed();
    QString code = mt.captured(1);
    return m.value(code, "خطای نصب: " + code);
}

CmdResult AdbClient::uninstall(const QString& pkg) { return adb({"uninstall", pkg}, 60000); }

QStringList AdbClient::thirdPartyPackages() {
    QStringList out;
    auto r = shell("pm list packages -3", 20000);
    for (const QString& l : r.out.split('\n', Qt::SkipEmptyParts)) {
        QString s = l.trimmed();
        if (s.startsWith("package:")) out << s.mid(8);
    }
    out.sort();
    return out;
}

QString AdbClient::packageInfo(const QString& pkg) {
    auto r = shell("dumpsys package " + shq(pkg) +
                   " | grep -E 'versionName|versionCode|firstInstallTime|lastUpdateTime' | head -n 6", 15000);
    return r.out.trimmed();
}

QList<FileEntry> AdbClient::listDir(const QString& path, QString* error) {
    QList<FileEntry> list;
    // /sdcard is a symlink: trailing slash makes ls list the contents; -L resolves links to dirs
    QString p = path.endsWith('/') ? path : path + "/";
    auto r = shell("ls -lAL " + shq(p), 15000);
    static QRegularExpression re(R"(^([\-dlcbps])\S*\s+\d+\s+\S+\s+\S+\s+(\d+)\s+\S+\s+\S+\s+(.+)$)");
    for (QString line : r.out.split('\n', Qt::SkipEmptyParts)) {
        line = line.trimmed();
        auto m = re.match(line);
        if (!m.hasMatch()) continue;
        FileEntry e;
        e.isDir = (m.captured(1) == "d");
        e.size = m.captured(2).toLongLong();
        e.name = m.captured(3);
        int arrow = e.name.indexOf(" -> ");
        if (arrow > 0) e.name = e.name.left(arrow);
        list << e;
    }
    std::sort(list.begin(), list.end(), [](const FileEntry& a, const FileEntry& b) {
        if (a.isDir != b.isDir) return a.isDir;
        return a.name.toLower() < b.name.toLower();
    });
    if (list.isEmpty() && error &&
        (r.out.contains("No such file") || r.out.contains("Permission denied") || (!r.ok && !r.err.isEmpty())))
        *error = (r.out + r.err).trimmed();
    return list;
}

QStringList AdbClient::search(const QString& dir, const QString& term) {
    auto r = shell("find " + shq(dir) + " -iname " + shq("*" + term + "*") + " 2>/dev/null | head -n 300", 60000);
    QStringList out;
    for (const QString& l : r.out.split('\n', Qt::SkipEmptyParts)) out << l.trimmed();
    return out;
}

CmdResult AdbClient::push(const QString& l, const QString& r) { return adb({"push", l, r}, 600000); }
CmdResult AdbClient::pull(const QString& r, const QString& l) { return adb({"pull", r, l}, 600000); }
CmdResult AdbClient::mkdir(const QString& p) { return shell("mkdir -p " + shq(p)); }
CmdResult AdbClient::remove(const QString& p) { return shell("rm -rf " + shq(p)); }
CmdResult AdbClient::rename(const QString& a, const QString& b) { return shell("mv " + shq(a) + " " + shq(b)); }
