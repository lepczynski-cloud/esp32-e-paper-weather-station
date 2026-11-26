// SPDX-License-Identifier: GPL-3.0-only
#include "gallery.h"
#include <LittleFS.h>
#include <vector>
#include <algorithm>
#include <cstring>
#include "app_config.h"

namespace Gallery {
namespace {
std::vector<String> files;
void scan() {
  files.clear();
  File dir = LittleFS.open("/gallery");
  if (!dir || !dir.isDirectory()) return;
  File file = dir.openNextFile();
  while (file) {
    String full = file.name();
    if (!full.startsWith("/gallery/"))
      full = "/gallery/" + full.substring(full.lastIndexOf('/') + 1);
    if (!file.isDirectory() && full.endsWith(".epd") &&
        file.size() == kFileBytes && files.size() < AppConfig::kMaxGalleryImages) {
      files.push_back(full);
    }
    file = dir.openNextFile();
  }
  std::sort(files.begin(), files.end(), [](const String& a, const String& b) { return a.compareTo(b) < 0; });
}
}
bool begin() {
  if (!LittleFS.begin(true)) return false;
  if (!LittleFS.exists("/gallery")) LittleFS.mkdir("/gallery");
  scan();
  return true;
}
int count() { scan(); return files.size(); }
String nameAt(int index) { scan(); return index >= 0 && index < (int)files.size() ? files[index] : String(); }
bool validName(const String& name) {
  if (name.length() < 1 || name.length() > 30) return false;
  for (size_t i = 0; i < name.length(); ++i) {
    char c = name[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
  }
  return true;
}
bool exists(const String& name) { return LittleFS.exists("/gallery/" + name + ".epd"); }
bool remove(const String& name) {
  if (!validName(name)) return false;
  bool removed = LittleFS.remove("/gallery/" + name + ".epd");
  scan();
  return removed;
}
bool load(int index, uint8_t* buffer, size_t capacity) {
  if (!buffer || capacity < kPayloadBytes) return false;
  const String path = nameAt(index);
  if (path.isEmpty()) return false;
  File f = LittleFS.open(path, "r");
  if (!f || f.size() != kFileBytes) return false;
  const uint8_t header[8] = {'E','P','D','1',0x18,0x03,0x10,0x01};
  uint8_t actual[8];
  if (f.read(actual,8) != 8 || memcmp(actual, header,8) != 0) return false;
  const size_t bytes = f.read(buffer,kPayloadBytes);
  f.close();
  return bytes == kPayloadBytes;
}
}
