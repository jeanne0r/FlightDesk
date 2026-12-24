#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

#include "jingles.h"

// Audio I2S du FlightDesk Waveshare 2.8C (micro INMP441 + ampli MAX98357A).
//
// Brochage sur le connecteur 12 broches :
//   BCLK  -> GPIO19 (D-)   partagé micro SCK + ampli BCLK
//   LRCLK -> GPIO20 (D+)   partagé micro WS  + ampli LRC
//   DOUT  -> GPIO43 (TXD)  ampli DIN
//   DIN   <- GPIO44 (RXD)  micro SD
//
// GPIO0 est abandonné : C23 (1 µF) sur IO0 donne ~22 µs de montée, pour des bits de 0,98 µs.
//
// Conséquences :
//   - GPIO19/20 sont aussi les lignes du port USB-C marqué "USB" : l'alimenter avec un
//     câble charge seule (sans données), jamais avec un câble data branché à un PC/chargeur ;
//   - le port USB-C marqué "UART" fait basculer U10 vers le CH343 : TXD/RXD de J9 sont
//     alors déconnectés de l'ESP, l'audio est muet (sans risque). Le réserver au flash ;
//   - le port série (UART0 sur GPIO43/44) est fermé quand l'audio démarre.
//     Diagnostics ensuite via http://<ip>:8081/status.

#ifndef FLIGHTDESK_AUDIO
#define FLIGHTDESK_AUDIO 1
#endif

constexpr int kAudioPinBclk = 19;
constexpr int kAudioPinLrclk = 20;
constexpr int kAudioPinDout = 43;
constexpr int kAudioPinDin = 44;
constexpr uint32_t kAudioSampleRate = 16000;
constexpr uint32_t kAudioMaxRecordMs = 5000;

// Initialise l'I2S et lance la tâche audio. Ferme Serial (GPIO43/44).
bool audioBegin();

// Demandes asynchrones, exécutées par la tâche audio. Retournent false si occupé.
bool audioRequestTone(uint16_t frequencyHz, uint16_t durationMs);
bool audioRequestJingle(Jingle which);  // par-dessus la musique si besoin
bool audioRequestEcho(uint32_t recordMs);  // enregistre puis rejoue
bool audioRequestLevel(uint32_t durationMs);

// Autotest : note jouee et captee simultanement, sans envoi hors de l'appareil.
bool audioRequestLoopback(uint16_t frequencyHz, uint32_t durationMs);
const int16_t* audioLoopbackCapture(size_t& count);  // nullptr si aucune capture
bool audioRequestLinesCheck();                       // refait la mesure clock_lines
void audioSetDrive(uint8_t clock, uint8_t data);     // force des sorties, 0..3

void audioSetVolume(uint8_t percent);  // 0..100
uint8_t audioVolume();
bool audioReady();
bool audioBusy();

void audioFillStatus(JsonObject out);

// Captures and playback run on the existing I2S task.
bool audioCaptureQuestion();
bool audioQuestionIdle();  // derniere ecoute terminee sans que personne parle
bool audioSpeechHeard();   // quelqu'un est en train de parler
// Ownership of encoded passes to the caller (free), including cancelled jobs.
bool audioTakeQuestion(char*& encoded);
// Lecture vocale en flux : Begin rend le tampon PCM 16 kHz (nullptr si occupe), Written
// annonce le total d'echantillons deja ecrits, Play lance la lecture, End clot le flux.
int16_t* audioSpeechBegin(size_t& capacity);
void audioSpeechWritten(size_t samples);
void audioSpeechEnd();
bool audioSpeechPlay();
bool audioSpeechPlaying();
void audioCancelVoice();
// Musique : tampon circulaire (taille puissance de 2) rempli par music.cpp. Les compteurs
// d'echantillons ne reviennent jamais a zero, Flush saute ce qui n'est pas encore joue.
bool audioMusicStart(const int16_t* ring, size_t capacity);
void audioMusicWritten(uint32_t total);
uint32_t audioMusicPlayed();
uint32_t audioMusicBuffered();
uint32_t audioMusicFlush();
uint32_t audioMusicStalls();
bool audioMusicPlaying();
void audioMusicStop();
