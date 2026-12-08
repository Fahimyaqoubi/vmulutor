#pragma once
// Tiny runtime translator. English text is the key; Persian lives in I18n.cpp.
#include <QString>

namespace I18n {
void setLang(const QString& lang);   // "fa" | "en"
QString lang();
bool isRtl();
QString t(const char* key);          // falls back to the English key
}
