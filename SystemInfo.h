#pragma once
// Host hardware detection + automatic graphics/resource profile selection.
#include <QString>

struct HostInfo {
    QString cpu = "نامشخص";
    int cores = 1;
    quint64 ramMB = 0;
    QString gpu = "نامشخص";
    quint64 freeDiskMB = 0;
    bool accelOk = false;      // hardware virtualization (WHPX/AEHD/KVM) usable
    QString accelMsg;
};

struct Profile {
    QString name;              // Low / Medium / High / Ultra
    int ramMB = 2048;
    int cores = 2;
    QString gpuMode;           // emulator -gpu value: host | swiftshader_indirect | auto
};

namespace SystemInfo {
HostInfo detect(const QString& emulatorExe, const QString& dataDir);
Profile preset(int level, const HostInfo& h);   // 0 Low .. 3 Ultra
Profile recommend(const HostInfo& h);
QString describe(const HostInfo& h);
}
