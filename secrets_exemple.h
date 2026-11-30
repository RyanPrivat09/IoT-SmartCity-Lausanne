/*
  TEMPLATE for the secrets file.

  Instructions:
    1. Copy this file and name the copy "secrets.h"
       (in the same folder as station_mobile.ino).
    2. Replace the values below with your real ones.
    3. NEVER publish secrets.h (it is listed in .gitignore,
       so git ignores it automatically).
*/
#pragma once

// Name and password of the phone's hotspot (internet sharing)
// (note: the UNO R4 WiFi only works on 2.4 GHz)
#define WIFI_NOM               "HotspotName"
#define WIFI_MOT_DE_PASSE      "HotspotPassword"

// ThingSpeak > your channel > "API Keys" tab > "Write API Key"
#define THINGSPEAK_CLE_ECRITURE "XXXXXXXXXXXXXXXX"