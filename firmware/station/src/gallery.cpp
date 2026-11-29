// SPDX-License-Identifier: GPL-3.0-only
#include "gallery.h"

#include <LittleFS.h>
#include <algorithm>
#include <cstring>
#include <vector>

#include "app_config.h"
#include "generated_gallery.h"

namespace Gallery {
namespace {
std::vector<String> files;
bool filesystemReady = false;
bool embeddedFallback = false;
constexpr char kDefaultsMarker[] = "/gallery/.defaults-v3";
constexpr const char* kLegacyDefaultFiles[] = {
    "/gallery/cyber-hacker.epd",
    "/gallery/system-failure-lab.epd",
};
const uint8_t kHeader[8] = {'E', 'P', 'D', '1', 0x18, 0x03, 0x10, 0x01};

void scan() {
  files.clear();
  if (!filesystemReady) return;

  File directory = LittleFS.open("/gallery");
  if (!directory || !directory.isDirectory()) return;

  File file = directory.openNextFile();
  while (file) {
    String full = file.name();
    if (!full.startsWith("/gallery/")) {
      full = "/gallery/" + full.substring(full.lastIndexOf('/') + 1);
    }
    if (!file.isDirectory() && full.endsWith(".epd") &&
        file.size() == kFileBytes &&
        files.size() < AppConfig::kMaxGalleryImages) {
      files.push_back(full);
    }
    file = directory.openNextFile();
  }

  std::sort(files.begin(), files.end(),
            [](const String& first, const String& second) {
              return first.compareTo(second) < 0;
            });
}

bool writeEmbeddedImage(const size_t index, const bool overwrite) {
  if (!filesystemReady || index >= EmbeddedGallery::kCount) return false;
  const EmbeddedGallery::Image& image = EmbeddedGallery::kImages[index];
  const String path = String("/gallery/") + image.name + ".epd";
  if (LittleFS.exists(path.c_str()) && !overwrite) return true;
  if (overwrite && LittleFS.exists(path.c_str())) LittleFS.remove(path.c_str());

  File output = LittleFS.open(path.c_str(), "w");
  if (!output) return false;
  bool ok = output.write(kHeader, sizeof(kHeader)) == sizeof(kHeader);
  uint8_t chunk[256] = {};
  size_t offset = 0;
  while (ok && offset < image.size) {
    const size_t count =
        (image.size - offset) < sizeof(chunk) ? image.size - offset
                                               : sizeof(chunk);
    memcpy_P(chunk, image.data + offset, count);
    ok = output.write(chunk, count) == count;
    offset += count;
  }
  output.close();
  if (!ok) LittleFS.remove(path.c_str());
  return ok;
}

bool seedEmbeddedDefaults(const bool force) {
  if (!filesystemReady) return false;
  const bool needsMigration = !LittleFS.exists(kDefaultsMarker);
  if (!force && !needsMigration) return true;

  // Retire only former built-in filenames. User-created images keep their
  // names and remain untouched during a normal firmware update.
  for (const char* path : kLegacyDefaultFiles) {
    if (LittleFS.exists(path)) LittleFS.remove(path);
  }

  bool complete = true;
  for (size_t i = 0; i < EmbeddedGallery::kCount; ++i) {
    if (!writeEmbeddedImage(i, true)) complete = false;
  }

  if (complete) {
    LittleFS.remove("/gallery/.defaults-v2");
    File marker = LittleFS.open(kDefaultsMarker, "w");
    if (marker) {
      marker.print("v3\n");
      marker.close();
    } else {
      complete = false;
    }
  }
  scan();
  return complete;
}

bool loadEmbedded(const int index, uint8_t* buffer, const size_t capacity) {
  if (!buffer || capacity < kPayloadBytes || index < 0 ||
      static_cast<size_t>(index) >= EmbeddedGallery::kCount) {
    return false;
  }
  const EmbeddedGallery::Image& image = EmbeddedGallery::kImages[index];
  if (image.size != kPayloadBytes) return false;
  memcpy_P(buffer, image.data, image.size);
  return true;
}
}  // namespace

bool begin() {
  filesystemReady = LittleFS.begin(true, "/littlefs", 10, "littlefs");
  if (!filesystemReady) {
    Serial.println("LittleFS unavailable; using embedded recovery gallery");
    return EmbeddedGallery::kCount > 0;
  }
  if (!LittleFS.exists("/gallery")) LittleFS.mkdir("/gallery");
  embeddedFallback = !seedEmbeddedDefaults(false);
  scan();
  if (embeddedFallback) {
    Serial.println("Could not seed LittleFS gallery; using embedded images");
  }
  return true;
}

bool filesystemAvailable() { return filesystemReady; }

int count() {
  if (!filesystemReady || embeddedFallback) {
    return static_cast<int>(EmbeddedGallery::kCount);
  }
  scan();
  return static_cast<int>(files.size());
}

String nameAt(const int index) {
  if (!filesystemReady || embeddedFallback) {
    if (index < 0 || static_cast<size_t>(index) >= EmbeddedGallery::kCount) {
      return String();
    }
    return String(EmbeddedGallery::kImages[index].name);
  }
  scan();
  return index >= 0 && index < static_cast<int>(files.size()) ? files[index]
                                                              : String();
}

bool validName(const String& name) {
  if (name.length() < 1 || name.length() > 30) return false;
  for (size_t i = 0; i < name.length(); ++i) {
    const char character = name[i];
    if (!((character >= 'a' && character <= 'z') ||
          (character >= 'A' && character <= 'Z') ||
          (character >= '0' && character <= '9') || character == '-' ||
          character == '_')) {
      return false;
    }
  }
  return true;
}

bool exists(const String& name) {
  const String path = "/gallery/" + name + ".epd";
  return filesystemReady && LittleFS.exists(path.c_str());
}

bool remove(const String& name) {
  if (!filesystemReady || !validName(name)) return false;
  const String path = "/gallery/" + name + ".epd";
  const bool removed = LittleFS.remove(path.c_str());
  scan();
  return removed;
}

bool restoreDefaults() {
  if (!filesystemReady) return false;
  const bool restored = seedEmbeddedDefaults(true);
  embeddedFallback = !restored;
  return restored;
}

bool load(const int index, uint8_t* buffer, const size_t capacity) {
  if (!buffer || capacity < kPayloadBytes) return false;
  if (!filesystemReady || embeddedFallback) {
    return loadEmbedded(index, buffer, capacity);
  }

  const String path = nameAt(index);
  if (path.isEmpty()) return false;
  File file = LittleFS.open(path.c_str(), "r");
  if (!file || file.size() != kFileBytes) return false;

  uint8_t actual[8] = {};
  if (file.read(actual, sizeof(actual)) != sizeof(actual) ||
      memcmp(actual, kHeader, sizeof(kHeader)) != 0) {
    file.close();
    return false;
  }
  const size_t bytes = file.read(buffer, kPayloadBytes);
  file.close();
  return bytes == kPayloadBytes;
}
}  // namespace Gallery
