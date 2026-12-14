# Standalone Xiaozhi Ball V2 Firmware

This firmware is the autonomous FlightDesk target for the Xiaozhi Ball V2.

It does not depend on the FlightDesk simulator/backend. The ESP32 fetches live
traffic directly from Internet APIs, renders the round radar locally, handles
touch locally and calls Gemini directly when a key is configured. The radar map
loads tiles directly over Wi-Fi. Map data © [OpenStreetMap](https://www.openstreetmap.org/copyright), available under the ODbL.

## Optional build-time defaults

```bash
cd firmware/standalone-xiaozhi-v2
cp include/secrets.example.h include/secrets.h
```

Use `include/secrets.h` to supply default credentials at build time:

```cpp
#define FLIGHTDESK_WIFI_SSID "..."
#define FLIGHTDESK_WIFI_PASSWORD "..."
#define FLIGHTDESK_GEMINI_API_KEY "..."
```

Do not commit `include/secrets.h`.

## Configure Wi-Fi on the Ball

If the Ball cannot join Wi-Fi, it displays its **FlightDesk-Ball** access point
and a temporary password. Join that network on a phone, then open
`http://192.168.4.1` and enter the network name and password. The Ball saves
the network after it connects. **REGL → WI-FI** opens the same setup while the
Ball is already connected.

## Build

```bash
pio run
```

USB upload:

```bash
pio run -t upload
```

First migration from an ESPHome firmware already installed on the Ball:

```bash
esphome upload /path/to/flightdesk-ball-v2.yaml \
  --device 192.168.1.198 \
  --file .pio/build/xiaozhi_ball_v2/firmware.bin
```

This standalone firmware includes ArduinoOTA with hostname
`flightdesk-ball-v2` for later network updates after it has been installed.

## Current Scope

- Direct Wi-Fi connection.
- Live ADS-B traffic around a configurable Swiss postal code, using adsb.fi,
  adsb.lol and Airplanes.live in that order. Traffic is polled 10 seconds after
  each successful response. A failed cycle waits 30 seconds before retrying.
- Radar icons distinguish helicopters and use different sizes for different
  aircraft classes, using the aircraft type and ADS-B category.
- Local radar rendering on GC9A01A 240x240.
- CST816 touch handling.
- Range menu: 20, 50, 100, 250 km.
- Selected-aircraft popup with departure, destination and a photo when available.
  Airport names and other API labels use plain Latin text on the screen.
  Tap the photo to enlarge it. **SUIVRE** keeps an aircraft centred and draws
  up to 96 recent positions received by ADS-B.
- The settings screen saves display brightness, speaker volume, and LED intensity on the device.
- **REGL → PREFS** selects a woman’s or man’s French voice, trash or mild jokes, and the assistant’s topic scope. Speech always uses Vaud numbers (septante, huitante, nonante). The male voice requires the Gemini key configured on the Ball.
- The secondary physical button toggles the internal RGB light. It breathes at
  rest and pulses with the speaker during voice playback.
- Enter a four-digit Swiss postal code on the numeric keypad to change the saved radar center.
- **DÉTAILS** on an aircraft opens two Gemini anecdotes; **ENCORE** requests more.
- **GAG NUL** in the menu generates a new aviation joke and rejects text repeats
  from the last 128 jokes, including across reboots.
- **MÉTÉO** shows whole-degree temperatures, current conditions and a three-day
  forecast from Open-Meteo with daily highs, lows and rain probability.
- Gemini voice assistant for nearby traffic.
- **ÉCOUTER / STOP** reads the assistant reply, anecdotes, jokes and a compact
  weather forecast through the Xiaozhi speaker. Audio is downloaded before playback.
- Gemini key setup on `http://<xiaozhi-ip>/ai`; the key is stored on the device.
- Drag the radar to move the map. **HOME** recenters it on the selected postal code.
  The radar buttons hide after eight seconds without a touch. The first touch
  only brings them back. Choose **REGL → PREFS → BARRE FIXE** to keep them visible.
- A green OpenStreetMap background matched to the radar center and range.
- ArduinoOTA for later standalone updates.

## Ball V3 radar

The radar estimates motion from ground track and speed for up to 10 seconds
from the reported position. Small corrections blend over 1.5 seconds. Touch
selection uses the same position. Follow mode keeps the target centered and
records only measured points. A late or disconnected feed shows its age in
seconds. Individual positions expire after 45 seconds including provider
`seen_pos` when available. `/status` reports `traffic_age_s` (-1 if unavailable).

Weather, jokes, aircraft details and microphone requests share the existing
network worker. RETOUR dismisses pending work and ignores late responses.
Wait for PARLE MAINTENANT before speaking. A network call already sent can
finish in the background before the next one starts. Check `panel_busy` and
`firmware` under `/status` for the active screen and build family.

Tap the microphone between SUIVRE and DETAILS to ask about the selected
flight. The radar IA button uses the followed flight when applicable.
The callsign appears above the microphone status. The request includes the
available route, operator, aircraft data and up to four recent track points
for the followed aircraft. Repeated microphone taps keep the conversation.
After panning, radar questions refer to the map center instead of the home town.

When enabled, the LEDs breathe green at rest, pulse amber while recording,
pulse violet during a request or audio preparation and follow playback in
blue. The side switch and LED power setting apply in every mode. Weather
speech uses full French labels and reads the minimum before the maximum.
