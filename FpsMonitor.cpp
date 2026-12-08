#include "FpsMonitor.h"
#include "AdbClient.h"
#include <QRegularExpression>
#include <algorithm>

void FpsMonitor::start() {
    if (!timer_) {
        timer_ = new QTimer(this);          // created inside the worker thread
        timer_->setInterval(1000);
        connect(timer_, &QTimer::timeout, this, &FpsMonitor::tick);
    }
    lastMax_ = 0; layer_.clear(); pkg_.clear(); tick_ = 0;
    timer_->start();
}

void FpsMonitor::stop() { if (timer_) timer_->stop(); }

void FpsMonitor::refreshTarget() {
    auto foc = AdbClient::shell("dumpsys window | grep -E 'mCurrentFocus|mFocusedApp'", 5000);
    static const QRegularExpression pkgRe(R"(([A-Za-z][\w]*(?:\.[\w]+)+)/)");
    auto pm = pkgRe.match(foc.out);
    if (!pm.hasMatch()) { pkg_.clear(); layer_.clear(); return; }
    QString pkg = pm.captured(1);
    if (pkg != pkg_) { pkg_ = pkg; lastMax_ = 0; }

    auto layers = AdbClient::shell("dumpsys SurfaceFlinger --list", 5000);
    QString best, any;
    for (const QString& l : layers.out.split('\n', Qt::SkipEmptyParts)) {
        QString s = l.trimmed();
        if (!s.contains(pkg)) continue;
        if (any.isEmpty()) any = s;
        if (s.startsWith("SurfaceView") && s.contains("BLAST")) { best = s; break; }
        if (best.isEmpty() && s.contains("BLAST")) best = s;
    }
    layer_ = best.isEmpty() ? any : best;
}

void FpsMonitor::tick() {
    bool refresh = layer_.isEmpty() || (tick_++ % 3 == 0);
    if (refresh) refreshTarget();
    if (layer_.isEmpty()) { emit fps(0, pkg_); return; }

    auto lat = AdbClient::shell("dumpsys SurfaceFlinger --latency " + AdbClient::shq(layer_), 5000);
    QList<qint64> presents;
    const QStringList lines = lat.out.split('\n', Qt::SkipEmptyParts);
    for (int i = 1; i < lines.size(); ++i) {
        QStringList c = lines[i].simplified().split(' ');
        if (c.size() < 3) continue;
        bool ok = false;
        qint64 v = c[1].toLongLong(&ok);
        if (ok && v > 0 && v != Q_INT64_C(9223372036854775807)) presents << v;
    }
    if (presents.isEmpty()) { layer_.clear(); emit fps(0, pkg_); return; }   // layer vanished: re-detect
    qint64 tmax = *std::max_element(presents.begin(), presents.end());
    if (tmax == lastMax_) { emit fps(0, pkg_); return; }                      // no new frames
    lastMax_ = tmax;
    int n = 0;
    for (qint64 v : presents) if (v >= tmax - 1000000000LL) ++n;
    emit fps(n, pkg_);
}
