#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

// Audio I2S du FlightDesk Waveshare 2.8C (micro INMP441 + ampli MAX98357A).
//
// Brochage sur le connecteur 12 broches :
//   BCLK  -> GPIO19 (D-)   partagé micro SCK + ampli BCLK
//   LRCLK -> GPIO20 (D+)   partagé micro WS  + ampli LRC
//   DOUT  -> GPIO0  (GP0)  ampli DIN
//   DIN   <- GPIO43 (TXD)  micro SD
//
// Conséquences :
//   - l'USB natif (GPIO19/20) n'est plus utilisable (le Type-C passe par le CH343) ;
//   - GPIO43 est la sortie TX de l'UART0 : le port série est fermé dès que l'audio
//     démarre. Les diagnostics passent ensuite par http://<ip>:8081/status ;
//   - ne pas appuyer sur BOOT pendant que le haut-parleur joue (GPIO0 est une sortie).

#ifndef FLIGHTDESK_AUDIO
#define FLIGHTDESK_AUDIO 1
#endif

constexpr int kAudioPinBclk = 19;
constexpr int kAudioPinLrclk = 20;
constexpr int kAudioPinDout = 0;
constexpr int kAudioPinDin = 43;
constexpr uint32_t kAudioSampleRate = 16000;
constexpr uint32_t kAudioMaxRecordMs = 5000;

// Initialise l'I2S et lance la tâche audio. Ferme Serial (GPIO43).
bool audioBegin();

// Demandes asynchrones, exécutées par la tâche audio. Retournent false si occupé.
bool audioRequestTone(uint16_t frequencyHz, uint16_t durationMs);
bool audioRequestChime();
bool audioRequestEcho(uint32_t recordMs);  // enregistre puis rejoue
bool audioRequestLevel(uint32_t durationMs);

void audioSetVolume(uint8_t percent);  // 0..100
uint8_t audioVolume();
bool audioReady();
bool audioBusy();

void audioFillStatus(JsonObject out);
