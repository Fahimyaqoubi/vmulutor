#pragma once
// Thin, thread-safe wrapper around adb. All device features go through here.
#include <QList>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

struct CmdResult {
    bool ok = false;      // process finished with exit code 0
    int code = -1;
    QString out;
    QString err;
};

struct FileEntry {
    QString name;
    bool isDir = false;
    qint64 size = 0;
};

class AdbClient {
public:
    static void configure(const QString& adbPath, const QString& serial);
    static void setEnv(const QString& key, const QString& value);   // empty value removes
    static QProcessEnvironment environment();
    static CmdResult run(const QString& program, const QStringList& args,
                         int timeoutMs = 30000, const QByteArray& input = {});
    static CmdResult adb(const QStringList& args, int timeoutMs = 30000);
    static CmdResult shell(const QString& cmd, int timeoutMs = 15000);
    static QString shq(const QString& s);              // shell-quote for device

    static bool isBooted();
    static CmdResult install(const QStringList& apks); // 1 file: install, many: split install
    static QString explainInstallError(const QString& output);
    static CmdResult uninstall(const QString& pkg);
    static QStringList thirdPartyPackages();
    static QString packageInfo(const QString& pkg);

    static QList<FileEntry> listDir(const QString& path, QString* error = nullptr);
    static QStringList search(const QString& dir, const QString& term);
    static CmdResult push(const QString& local, const QString& remote);
    static CmdResult pull(const QString& remote, const QString& local);
    static CmdResult mkdir(const QString& path);
    static CmdResult remove(const QString& path);
    static CmdResult rename(const QString& from, const QString& to);
};
