#pragma once
// Drives the real Android Emulator (QEMU + WHPX/AEHD) and SDK tools. No fake Android.
#include <QObject>
#include <QProcess>
#include <QSettings>
#include "SystemInfo.h"

class EmulatorManager : public QObject {
    Q_OBJECT
public:
    static constexpr const char* kImage = "system-images;android-36;google_apis;x86_64";
    static constexpr int kPort = 5554;

    explicit EmulatorManager(QObject* parent = nullptr);
    QString sdkRoot() const { return sdk_; }
    void setSdkRoot(const QString& p);
    bool sdkValid() const;
    QString emulatorExe() const;
    QString adbExe() const;
    QString serial() const { return QString("emulator-%1").arg(kPort); }

    QStringList listAvds() const;
    bool installSystemImage(QString* log);            // blocking (call from worker thread)
    bool createAvd(const QString& name, QString* log);// blocking
    bool isRunning() const { return proc_.state() != QProcess::NotRunning; }
    void start(const QString& avd, const Profile& p, const QStringList& extraArgs);
    void setAvdHome(const QString& dir);              // empty = default (~/.android/avd)
    QString avdHome() const;
    void stop();                                      // blocking graceful stop (used on app exit)
    void kill();                                      // hard kill of the emulator process
    static int newBootToken();                        // each boot wait gets a token...
    static int currentToken();
    static void cancelBoot();                         // ...and is cancelled when it is no longer current
    static bool waitBoot(int timeoutSec, int token);  // blocking

signals:
    void logLine(const QString& line);
    void finished(int exitCode);

private:
    QString tool(const QString& rel) const;
    QString sdk_;
    QProcess proc_;
};
