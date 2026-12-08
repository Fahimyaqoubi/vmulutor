#pragma once
// Real FPS of the foreground app/game inside Android, read from SurfaceFlinger
// (works for GL/Vulkan SurfaceView games, not only normal UI).
// Low overhead: the foreground app/layer is re-detected every 3 s, FPS sampled every 1 s.
#include <QObject>
#include <QTimer>

class FpsMonitor : public QObject {
    Q_OBJECT
public:
    explicit FpsMonitor(QObject* parent = nullptr) : QObject(parent) {}
public slots:
    void start();
    void stop();
signals:
    void fps(double value, const QString& package);
private:
    void tick();
    void refreshTarget();
    QTimer* timer_ = nullptr;
    qint64 lastMax_ = 0;
    QString pkg_, layer_;
    int tick_ = 0;
};
