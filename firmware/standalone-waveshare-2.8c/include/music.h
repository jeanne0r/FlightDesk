#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

// Musique en ligne : extraits de 30 s de Brassaranka (Deezer) et webradios de Blasmusik.
enum class MusicSource : uint8_t { Brassaranka, Radio };

struct MusicInfo {
  char title[160];
  char detail[64];  // artiste et numero, ou nom de la radio
  char status[40];
  MusicSource source;
  bool active;
};

void musicPlay(MusicSource source);
void musicSkip(int step);  // morceau ou radio suivante (+1), precedente (-1)
void musicStop();          // rend l'audio disponible avant de revenir
bool musicActive();
MusicInfo musicInfo();
void musicFillStatus(JsonObject out);
