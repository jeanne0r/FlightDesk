#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Décode au fil de l'eau la réponse SSE de Gemini TTS (stream: true) : extrait le Base64 de
// chaque "data":"..." des événements step.delta et l'écrit en PCM dans le tampon fourni.
// Accepte des morceaux coupés n'importe où. Sans dépendance Arduino, donc testable sur PC.
class SpeechStreamParser {
 public:
  SpeechStreamParser(uint8_t* out, size_t capacity) : out_(out), capacity_(capacity) {}

  void feed(const uint8_t* data, size_t size) {
    for (size_t i = 0; i < size; ++i) step(static_cast<char>(data[i]));
  }
  size_t bytes() const { return length_; }
  bool completed() const { return completed_; }
  bool failed() const { return failed_; }
  bool overflow() const { return overflow_; }

 private:
  enum class Mode : uint8_t { Search, Colon, Quote, Value, Escape, Unicode };

  void step(char c) {
    if (c == '\n') {
      endLine();
      return;
    }
    if (headLength_ < sizeof(head_) - 1) head_[headLength_++] = c;
    if (audioEvent_) scan(c);
  }

  void endLine() {
    head_[headLength_] = '\0';
    if (headLength_ && head_[headLength_ - 1] == '\r') head_[headLength_ - 1] = '\0';
    if (!strncmp(head_, "event:", 6)) {
      const char* name = head_ + 6;
      while (*name == ' ') ++name;
      audioEvent_ = !strcmp(name, "step.delta");
      if (!strcmp(name, "interaction.completed")) completed_ = true;
      if (!strcmp(name, "error")) failed_ = true;
    }
    headLength_ = 0;
    mode_ = Mode::Search;
    matched_ = 0;
  }

  void scan(char c) {
    static const char kKey[] = "\"data\"";
    switch (mode_) {
      case Mode::Search:
        matched_ = c == kKey[matched_] ? matched_ + 1 : (c == '"' ? 1 : 0);
        if (matched_ == sizeof(kKey) - 1) {
          matched_ = 0;
          mode_ = Mode::Colon;
        }
        break;
      case Mode::Colon:
        if (c == ':') mode_ = Mode::Quote;
        else if (c != ' ') mode_ = Mode::Search;
        break;
      case Mode::Quote:
        if (c == '"') {
          mode_ = Mode::Value;
          bits_ = bitCount_ = 0;
        } else if (c != ' ') {
          mode_ = Mode::Search;
        }
        break;
      case Mode::Value:
        if (c == '"') mode_ = Mode::Search;
        else if (c == '\\') mode_ = Mode::Escape;
        else base64(c);
        break;
      case Mode::Escape:
        if (c == 'u') {
          mode_ = Mode::Unicode;
          unicode_ = unicodeDigits_ = 0;
        } else {
          base64(c);
          mode_ = Mode::Value;
        }
        break;
      case Mode::Unicode:
        unicode_ = unicode_ * 16 + (c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
        if (++unicodeDigits_ == 4) {
          base64(static_cast<char>(unicode_));
          mode_ = Mode::Value;
        }
        break;
    }
  }

  void base64(char c) {
    int v;
    if (c >= 'A' && c <= 'Z') v = c - 'A';
    else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
    else if (c >= '0' && c <= '9') v = c - '0' + 52;
    else if (c == '+') v = 62;
    else if (c == '/') v = 63;
    else return;  // '=' : les bits restants sont du remplissage
    bits_ = (bits_ << 6) | v;
    bitCount_ += 6;
    if (bitCount_ < 8) return;
    bitCount_ -= 8;
    if (length_ < capacity_) out_[length_++] = static_cast<uint8_t>(bits_ >> bitCount_);
    else overflow_ = true;
    bits_ &= (1U << bitCount_) - 1;
  }

  uint8_t* out_;
  size_t capacity_;
  size_t length_ = 0;
  char head_[48] = {};
  size_t headLength_ = 0;
  bool audioEvent_ = false, completed_ = false, failed_ = false, overflow_ = false;
  Mode mode_ = Mode::Search;
  size_t matched_ = 0;
  uint32_t bits_ = 0, bitCount_ = 0, unicode_ = 0, unicodeDigits_ = 0;
};
