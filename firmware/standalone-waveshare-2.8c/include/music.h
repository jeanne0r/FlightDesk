#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

// Webradios de Blasmusik.
constexpr int kMusicStations = 4;

struct MusicInfo {
  char title[160];
  char status[40];
  int station;
  bool active;
};

const char* musicStationLabel(int station);
void musicPlay(int station);
void musicStop();  // rend l'audio disponible avant de revenir
bool musicActive();
MusicInfo musicInfo();
void musicFillStatus(JsonObject out);
