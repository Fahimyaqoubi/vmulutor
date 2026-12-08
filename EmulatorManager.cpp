#include "EmulatorManager.h"
#include "AdbClient.h"
#include <QDir>
#include <QFileInfo>
#include <QThread>
#include <QElapsedTimer>
#include <atomic>

static std::atomic<int> g_bootToken{0};

#ifdef Q_OS_WIN
static const char* EXE = ".exe"; static const char* BAT = ".bat";
#else
static const char* EXE = ""; static const char* BAT = "";
#endif

EmulatorManager::EmulatorManager(QObject* parent) : QObject(parent) {
    QSettings s;
    sdk_ = s.value("sdkRoot").toString();
    if (sdk_.isEmpty()) sdk_ = qEnvironmentVariable("ANDROID_SDK_ROOT");
    if (sdk_.isEmpty()) sdk_ = qEnvironmentVariable("ANDROID_HOME");
#ifdef Q_OS_WIN
    if (sdk_.isEmpty()) sdk_ = qEnvironmentVariable("LOCALAPPDATA") + "/Android/Sdk";
#endif
    AdbClient::setEnv("ANDROID_SDK_ROOT", sdk_);
    AdbClient::setEnv("ANDROID_AVD_HOME", s.value("avdHome").toString());
    proc_.setProcessChannelMode(QProcess::MergedChannels);
    connect(&proc_, &QProcess::readyRead, this, [this] {
        for (const QString& l : QString::fromUtf8(proc_.readAll()).split('\n', Qt::SkipEmptyParts))
            emit logLine(l.trimmed());
    });
    connect(&proc_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) { emit finished(code); });
    connect(&proc_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            emit logLine("اجرای emulator ناموفق بود: " + proc_.errorString());
            emit finished(-1);
        }
    });
}

void EmulatorManager::setSdkRoot(const QString& p) {
    sdk_ = p;
    QSettings().setValue("sdkRoot", p);
    AdbClient::setEnv("ANDROID_SDK_ROOT", p);
}

QString EmulatorManager::tool(const QString& rel) const { return QDir(sdk_).filePath(rel); }
QString EmulatorManager::emulatorExe() const { return tool(QString("emulator/emulator") + EXE); }
QString EmulatorManager::adbExe() const { return tool(QString("platform-tools/adb") + EXE); }

bool EmulatorManager::sdkValid() const {
    return QFileInfo::exists(emulatorExe()) && QFileInfo::exists(adbExe());
}

QStringList EmulatorManager::listAvds() const {
    if (!QFileInfo::exists(emulatorExe())) return {};
    auto r = AdbClient::run(emulatorExe(), {"-list-avds"}, 15000);
    QStringList out;
    for (const QString& l : r.out.split('\n', Qt::SkipEmptyParts)) {
        QString t = l.trimmed();
        if (!t.isEmpty() && !t.startsWith("INFO") && !t.startsWith("WARNING")) out << t;
    }
    return out;
}

bool EmulatorManager::installSystemImage(QString* log) {
    QString sm = tool(QString("cmdline-tools/latest/bin/sdkmanager") + BAT);
    if (!QFileInfo::exists(sm)) { *log = "sdkmanager پیدا نشد (Command-line Tools را نصب کنید)."; return false; }
    QByteArray yes = QByteArray("y\n").repeated(30);
    auto r = AdbClient::run(sm, {"--sdk_root=" + sdk_, "--install", kImage, "emulator", "platform-tools"}, 3600000, yes);
    *log = (r.out + r.err).right(2000);
    return r.ok;
}

bool EmulatorManager::createAvd(const QString& name, QString* log) {
    QString am = tool(QString("cmdline-tools/latest/bin/avdmanager") + BAT);
    if (!QFileInfo::exists(am)) { *log = "avdmanager پیدا نشد."; return false; }
    auto r = AdbClient::run(am, {"create", "avd", "-n", name, "-k", kImage, "-d", "pixel_6"}, 120000, "no\n");
    *log = (r.out + r.err).trimmed();
    return r.ok;
}

void EmulatorManager::setAvdHome(const QString& dir) {
    QSettings().setValue("avdHome", dir);
    AdbClient::setEnv("ANDROID_AVD_HOME", dir);
}

QString EmulatorManager::avdHome() const { return QSettings().value("avdHome").toString(); }

void EmulatorManager::start(const QString& avd, const Profile& p, const QStringList& extraArgs) {
    if (isRunning()) return;
    AdbClient::configure(adbExe(), serial());
    QStringList a{"-avd", avd, "-port", QString::number(kPort),
                  "-gpu", p.gpuMode, "-memory", QString::number(p.ramMB),
                  "-cores", QString::number(p.cores), "-no-boot-anim"};
    a << extraArgs;
    proc_.setProcessEnvironment(AdbClient::environment());
    // NOTE: no -wipe-data: user data/apps persist in the AVD userdata image.
    emit logLine(QString("emulator %1").arg(a.join(' ')));
    proc_.start(emulatorExe(), a);
}

void EmulatorManager::stop() {
    if (!isRunning()) return;
    AdbClient::adb({"emu", "kill"}, 10000);
    if (!proc_.waitForFinished(20000)) proc_.kill();
}

void EmulatorManager::kill() { if (isRunning()) proc_.kill(); }
int EmulatorManager::newBootToken() { return ++g_bootToken; }
int EmulatorManager::currentToken() { return g_bootToken.load(); }
void EmulatorManager::cancelBoot() { ++g_bootToken; }

bool EmulatorManager::waitBoot(int timeoutSec, int token) {
    QElapsedTimer t; t.start();
    while (t.elapsed() < timeoutSec * 1000LL) {
        if (token != g_bootToken.load()) return false;   // cancelled (stop/restart)
        if (AdbClient::isBooted()) return true;
        QThread::msleep(2000);
    }
    return false;
}
