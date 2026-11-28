# Third-party dependencies and attribution

This independent project targets the Elecrow CrowPanel 5.79-inch e-paper board,
but does not redistribute files from Elecrow's example code or image demos.

| Library/service | Purpose | License/terms |
| --- | --- | --- |
| [GxEPD2](https://github.com/ZinggJM/GxEPD2) 1.6.8 | E-paper driver | GPLv3 |
| [Adafruit GFX](https://github.com/adafruit/Adafruit-GFX-Library) | Fonts/graphics | BSD |
| [ArduinoJson](https://github.com/bblanchon/ArduinoJson) 7.4.2 | JSON | MIT |
| [QRCode](https://github.com/ricmoo/QRCode) 0.0.1 | On-device QR generation | MIT |
| [Adafruit DHT](https://github.com/adafruit/DHT-sensor-library) 1.4.7 | DHT11 | MIT |
| [Adafruit Unified Sensor](https://github.com/adafruit/Adafruit_Sensor) 1.1.15 | Sensor library dependency | Apache-2.0 |
| [Arduino-ESP32](https://github.com/espressif/arduino-esp32) | ESP32 Arduino framework | LGPL + component licenses |
| [ESP Web Tools](https://github.com/esphome/esp-web-tools) | Browser USB installer | MIT |
| [Open-Meteo](https://open-meteo.com/) | Weather/AQI | CC BY 4.0 data; free API for eligible non-commercial use |
| [Unsplash License](https://unsplash.com/license) | 10 source photographs converted for e-paper | Free-use photography, NOT CC0 |

See [PHOTO_CREDITS.md](PHOTO_CREDITS.md) for all ten photographers and URLs.
These image files retain their source-license conditions, independent from the
firmware licenses. Main weather station source is GPL-3.0-only because of
GxEPD2; standalone ESP32-C3 source is MIT. Site layout and original JS/CSS
may be reused under the repository GPL-3.0-only license; this grant does not
relicense the third-party photos.

Public trust anchors in `ca_roots.h` are not private keys. Their certification
chains can change over time and must be maintained.

Weather attribution: [Weather data by Open-Meteo.com](https://open-meteo.com/)
([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)).

Compatibility references to Elecrow, ESP32 or other brands do not imply
endorsement, sponsorship or affiliation.
