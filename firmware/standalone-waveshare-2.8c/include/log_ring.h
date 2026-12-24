#pragma once
#include <stddef.h>
#include <stdint.h>

// Journal circulaire placé en mémoire RTC : il survit à un plantage, pas à une coupure.
// Après une coupure ou un changement de firmware, le contenu est quelconque : tout est vérifié.
template <size_t N>
struct LogRing {
  static constexpr uint32_t kMagic = 0x464C4F47;
  uint32_t magic;
  uint32_t head;
  uint32_t used;
  char data[N];

  bool valid() const { return magic == kMagic && head < N && used <= N; }
  void clear() {
    magic = kMagic;
    head = used = 0;
  }
  void append(const char* text, size_t length) {
    if (!valid()) clear();
    for (size_t i = 0; i < length; ++i) {
      data[head] = text[i];
      head = (head + 1) % N;
      if (used < N) ++used;
    }
  }
  // Copie du plus ancien au plus récent ; out doit contenir N + 1 octets.
  size_t copy(char* out) const {
    size_t count = 0;
    if (valid()) {
      const size_t start = (head + N - used) % N;
      for (; count < used; ++count) {
        const unsigned char c = static_cast<unsigned char>(data[(start + count) % N]);
        out[count] = c == '\n' || (c >= 32 && c != 127) ? static_cast<char>(c) : '?';
      }
    }
    out[count] = '\0';
    return count;
  }
};
