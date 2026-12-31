#pragma once
#include <QString>

/// Things Qt does on Windows that cost a lot of memory for nothing.
namespace engine {
/// Before the first window.
void slim();
/// Like QFontDatabase::addApplicationFont.
int addFont(const QString& file);
}
