#pragma once
#include <QString>

/// Things Qt does on Windows that cost a lot of memory or time for nothing.
namespace engine {
/// Before the first window.
void slim();
/// Gets out of the way what the first window would wait for.
void hurry();
/// Like QFontDatabase::addApplicationFont.
int addFont(const QString& file);
}
