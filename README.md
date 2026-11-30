# Mobile Environmental Monitoring Station

A portable, battery-powered station that measures air quality, temperature, humidity and noise while you move around a city, tags every measurement with its GPS position, and shows the results on a live web map.

Built around an **Arduino UNO R4 WiFi**. Data is sent to **ThingSpeak** over a phone hotspot, and a single-page web app draws it as colored zones on a map of Switzerland.

> **Live map:** https://ryanprivat09.github.io/IoT-SmartCity-Lausanne/

## How it works

1. The Arduino reads all sensors continuously for **20 seconds** and computes the **average** of each measurement over that window.
2. It reads the current position from the GPS (NMEA `GGA` sentences, checksum verified).
3. Every 20 seconds, **if the GPS has a valid fix**, it uploads the averages and the position to a ThingSpeak channel through the phone's WiFi hotspot.
4. The web page downloads the channel data, groups the measurements into **150 m squares**, averages them, and colors each square according to the selected variable.

No measurement is sent without a position, so every point on the map is a real, located measurement.

## Hardware

| Component | Measures | Connection |
|---|---|---|
| Arduino UNO R4 WiFi | Microcontroller + WiFi | – |
| DHT22 | Temperature, humidity | OUT → D4 |
| SDS011 | PM2.5 and PM10 particles | TXD → D8 (SoftwareSerial, 9600 baud) |
| KY-037 | Noise (relative value) | AO → A0 |
| GPS NEO-6M | Position, satellites | TX → D0 (Serial1, 9600 baud) |

All sensors are powered from 5V and GND. The station runs on its own from a USB-C power bank; a computer is only needed to upload the code.

## ThingSpeak channel layout

| Field | Content |
|---|---|
| field1 | Temperature (°C) |
| field2 | Humidity (%) |
| field3 | PM2.5 (µg/m³) |
| field4 | PM10 (µg/m³) |
| field5 | Noise (relative value, 0–1023) |
| field6 | Number of GPS satellites |
| latitude / longitude | Position of each measurement |

The channel must be set to **public** (*Sharing → Share channel view with everyone*) so the web map can read it.

## Setup

### 1. Arduino

1. Install the Arduino IDE and select the board **Arduino UNO R4 WiFi**.
2. Install the library **"DHT sensor library"** by Adafruit (`WiFiS3` and `SoftwareSerial` are included with the board).
3. Copy `secrets_example.h` to `secrets.h` and fill in:
  - your phone hotspot name and password,
  - your ThingSpeak **Write API Key**.
4. Upload the sketch. Open the Serial Monitor at **115200 baud** to follow what the station is doing.

`secrets.h` contains private credentials and is excluded from this repository by `.gitignore`. **Never commit it.**

### 2. Phone hotspot

- Use the **2.4 GHz** band (the UNO R4 WiFi does not support 5 GHz).
- On iPhone, enable *Maximize Compatibility*; on Android, choose the 2.4 GHz band.
- Make sure the name and password match `secrets.h` exactly.

### 3. Web map

1. Open `index.html` and replace the channel ID with your own public ThingSpeak channel ID:
   ```js
   const CANAL_ID = "YOUR_CHANNEL_ID";
   ```
   With an empty value, the page runs in **demo mode** with invented data.
2. Open the file in a browser, or publish it with GitHub Pages (*Settings → Pages → Deploy from a branch → `main` / root*).

## Using the station

- Go **outside** with a clear view of the sky. The first GPS fix can take from 30 seconds to a few minutes, longer after a cold start.
- Let the SDS011 stabilize for a few dozen seconds after power-up.
- Keep the phone nearby with the hotspot active.
- Watch the Serial Monitor (if connected): `Position : lat, lon` then `Envoyé ! Mesure n° …` means a measurement was uploaded.

## Web map features

- Choose the variable to display: PM2.5, PM10, temperature, humidity, noise or number of satellites.
- Filter by period: all data, last 24 hours, 7 days or 30 days.
- Click a square to see all averages for that area, the number of measurements and the time of the last one.
- Switch between grey map, color map and aerial photo (swisstopo base maps built with [Leaflet](https://leafletjs.com/)).
- Automatic refresh every 30 seconds.
- Fixed color scales for PM2.5 and PM10 based on WHO guideline values; relative color scales for the other variables.

## Limitations

- The **noise value is relative** (peak-to-peak amplitude of the KY-037 signal over 50 ms), **not decibels**. It is useful to compare places with each other, not to measure absolute sound levels.
- Each measurement is a **20-second average**, while WHO guideline values refer to 24 hours or one year. Comparing the two is **only indicative**.
- The DHT22 is a low-cost sensor and the SDS011 is a consumer-grade particle sensor; neither replaces calibrated reference instruments.
- The free ThingSpeak plan accepts at most one update every 15 seconds.
- Data is sent over unencrypted HTTP (port 80), so the write API key travels in clear text.

## Project structure

```
.
├── station.ino          # Arduino sketch (rename to match your file)
├── secrets_example.h    # Template for credentials
├── index.html           # Live map web page
└── README.md
```

## Credits

Base maps © [swisstopo](https://www.swisstopo.admin.ch/), place names © Esri, maps powered by [Leaflet](https://leafletjs.com/). Data hosted on [ThingSpeak](https://thingspeak.com/).

## License

MIT
