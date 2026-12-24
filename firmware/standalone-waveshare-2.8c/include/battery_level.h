#pragma once

// Charge estimee d'une cellule lithium d'apres sa tension. Approximatif : la tension monte
// pendant la charge et baisse sous l'effort. -1 = pas de batterie.
inline int batteryPercent(float volts) {
  struct Point { float volts; int percent; };
  static const Point curve[] = {{3.20f, 0}, {3.40f, 3}, {3.58f, 10}, {3.67f, 20}, {3.72f, 30}, {3.75f, 40},
                                {3.79f, 50}, {3.84f, 60}, {3.90f, 70}, {3.97f, 80}, {4.05f, 90}, {4.15f, 100}};
  if (volts < 2.5f) return -1;
  if (volts <= curve[0].volts) return 0;
  for (int i = 1; i < 12; ++i) {
    const Point &a = curve[i - 1], &b = curve[i];
    if (volts < b.volts) return a.percent + static_cast<int>((volts - a.volts) / (b.volts - a.volts) * (b.percent - a.percent) + 0.5f);
  }
  return 100;
}
