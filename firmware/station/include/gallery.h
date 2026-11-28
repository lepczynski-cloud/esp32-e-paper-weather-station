// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <Arduino.h>
#include <stddef.h>

namespace Gallery {
constexpr int kWidth = 792;
constexpr int kHeight = 272;
constexpr size_t kPayloadBytes = (kWidth / 8) * kHeight;
constexpr size_t kFileBytes = kPayloadBytes + 8;

bool begin();
bool filesystemAvailable();
int count();
String nameAt(int index);
bool load(int index, uint8_t* buffer, size_t capacity);
bool validName(const String& name);
bool remove(const String& name);
bool exists(const String& name);
bool restoreDefaults();
}  // namespace Gallery
