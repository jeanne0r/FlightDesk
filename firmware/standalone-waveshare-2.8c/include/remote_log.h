#pragma once
#include <Arduino.h>

// Écrit sur le port série et dans le journal consultable par /logs.
// Ne pas utiliser depuis une interruption.
class RemoteLog : public Print {
 public:
  void begin();  // à appeler une fois, avant toute écriture ; garde le journal précédent
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* data, size_t length) override;
  String current();
  const char* previous() const { return previous_ ? previous_ : ""; }

 private:
  SemaphoreHandle_t mutex_ = nullptr;
  char* previous_ = nullptr;
  bool lineStart_ = true;
};

extern RemoteLog Log;
