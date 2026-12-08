#pragma once
// Persistent user preferences (auto-saved; registry on Windows).
#include <QSettings>
#include <QVariant>

namespace Prefs {
inline QSettings& store() { static QSettings s; return s; }
template <class T> T get(const QString& key, const T& def) {
    return store().value(key, QVariant::fromValue(def)).template value<T>();
}
inline void set(const QString& key, const QVariant& v) { store().setValue(key, v); }
}
