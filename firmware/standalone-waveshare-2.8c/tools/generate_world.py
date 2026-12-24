#!/usr/bin/env python3
"""Génère data/world.bin (continents, 1 bit par point) et include/world_airports.h.

python3 tools/generate_world.py <dossier>, qui contient :
  land.geojson et lakes.geojson : ne_50m_land et ne_50m_lakes de Natural Earth (domaine public)
  airports.csv : OurAirports (domaine public)
"""
import csv
import json
import os
import sys
from datetime import datetime, timedelta, timezone
from zoneinfo import ZoneInfo

from PIL import Image, ImageDraw

W, H = 2160, 1080
OVER = 2
here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
source = sys.argv[1]

AIRPORTS = """
GVA Genève Europe/Zurich
ZRH Zurich Europe/Zurich
LHR Londres Europe/London
CDG Paris Europe/Paris
NCE Nice Europe/Paris
AMS Amsterdam Europe/Amsterdam
BRU Bruxelles Europe/Brussels
FRA Francfort Europe/Berlin
MUC Munich Europe/Berlin
BER Berlin Europe/Berlin
VIE Vienne Europe/Vienna
PRG Prague Europe/Prague
WAW Varsovie Europe/Warsaw
BUD Budapest Europe/Budapest
OTP Bucarest Europe/Bucharest
CPH Copenhague Europe/Copenhagen
OSL Oslo Europe/Oslo
ARN Stockholm Europe/Stockholm
HEL Helsinki Europe/Helsinki
DUB Dublin Europe/Dublin
EDI Édimbourg Europe/London
KEF Reykjavik Atlantic/Reykjavik
MAD Madrid Europe/Madrid
BCN Barcelone Europe/Madrid
LIS Lisbonne Europe/Lisbon
MXP Milan Europe/Rome
FCO Rome Europe/Rome
ATH Athènes Europe/Athens
IST Istanbul Europe/Istanbul
TLV Tel-Aviv Asia/Jerusalem
CAI Le Caire Africa/Cairo
CMN Casablanca Africa/Casablanca
TUN Tunis Africa/Tunis
DSS Dakar Africa/Dakar
LOS Lagos Africa/Lagos
ADD Addis-Abeba Africa/Addis_Ababa
NBO Nairobi Africa/Nairobi
JNB Johannesburg Africa/Johannesburg
CPT Le Cap Africa/Johannesburg
DXB Dubaï Asia/Dubai
DOH Doha Asia/Qatar
RUH Riyad Asia/Riyadh
DEL Delhi Asia/Kolkata
BOM Bombay Asia/Kolkata
CMB Colombo Asia/Colombo
BKK Bangkok Asia/Bangkok
SIN Singapour Asia/Singapore
KUL Kuala Lumpur Asia/Kuala_Lumpur
CGK Jakarta Asia/Jakarta
SGN Saïgon Asia/Ho_Chi_Minh
MNL Manille Asia/Manila
HKG Hong Kong Asia/Hong_Kong
TPE Taipei Asia/Taipei
PVG Shanghai Asia/Shanghai
PEK Pékin Asia/Shanghai
ICN Séoul Asia/Seoul
KIX Osaka Asia/Tokyo
HND Tokyo Asia/Tokyo
PER Perth Australia/Perth
MEL Melbourne Australia/Melbourne
SYD Sydney Australia/Sydney
BNE Brisbane Australia/Brisbane
AKL Auckland Pacific/Auckland
HNL Honolulu Pacific/Honolulu
ANC Anchorage America/Anchorage
YVR Vancouver America/Vancouver
SEA Seattle America/Los_Angeles
SFO San Francisco America/Los_Angeles
LAX Los Angeles America/Los_Angeles
LAS Las Vegas America/Los_Angeles
PHX Phoenix America/Phoenix
DEN Denver America/Denver
DFW Dallas America/Chicago
IAH Houston America/Chicago
ORD Chicago America/Chicago
ATL Atlanta America/New_York
MIA Miami America/New_York
JFK New York America/New_York
IAD Washington America/New_York
BOS Boston America/New_York
YYZ Toronto America/Toronto
YUL Montréal America/Toronto
MEX Mexico America/Mexico_City
CUN Cancún America/Cancun
PTY Panama America/Panama
BOG Bogota America/Bogota
LIM Lima America/Lima
SCL Santiago America/Santiago
EZE Buenos Aires America/Argentina/Buenos_Aires
GIG Rio America/Sao_Paulo
GRU São Paulo America/Sao_Paulo
"""


def raster():
    image = Image.new("1", (W * OVER, H * OVER), 0)
    draw = ImageDraw.Draw(image)

    def paint(name, inside):
        with open(os.path.join(source, name), encoding="utf-8") as f:
            features = json.load(f)["features"]
        for feature in features:
            geometry = feature["geometry"]
            polygons = [geometry["coordinates"]] if geometry["type"] == "Polygon" else geometry["coordinates"]
            for rings in polygons:
                for i, ring in enumerate(rings):
                    points = [((p[0] + 180) / 360 * W * OVER, (90 - p[1]) / 180 * H * OVER) for p in ring]
                    draw.polygon(points, fill=inside if i == 0 else 1 - inside)

    paint("land.geojson", 1)
    paint("lakes.geojson", 0)
    small = image.convert("L").resize((W, H), Image.BOX).point(lambda v: 255 if v >= 128 else 0).convert("1")
    return small.tobytes()


def last_sunday(year, month):
    day = datetime(year, month + 1, 1) - timedelta(days=1)
    return day - timedelta(days=(day.weekday() + 1) % 7)


def nth_sunday(year, month, n):
    day = datetime(year, month, 1)
    return day + timedelta(days=(6 - day.weekday()) % 7 + 7 * (n - 1))


# Début et fin de l'heure d'été, en UTC, selon le décalage d'hiver.
RULES = {
    1: lambda y, o: (last_sunday(y, 3) + timedelta(hours=1), last_sunday(y, 10) + timedelta(hours=1)),
    2: lambda y, o: (nth_sunday(y, 3, 2) + timedelta(hours=2) - o, nth_sunday(y, 11, 1) + timedelta(hours=1) - o),
    3: lambda y, o: (nth_sunday(y, 10, 1) + timedelta(hours=2) - o, nth_sunday(y, 4, 1) + timedelta(hours=2) - o),
    4: lambda y, o: (last_sunday(y, 9) + timedelta(hours=2) - o, nth_sunday(y, 4, 1) + timedelta(hours=2) - o),
}


def classify(zone):
    """Compare chaque règle au fuseau réel, demi-heure par demi-heure, de 2026 à 2028."""
    start = datetime(2026, 1, 1)
    steps = [start + timedelta(minutes=30 * i) for i in range(48 * 365 * 3)]
    real = [t.replace(tzinfo=timezone.utc).astimezone(zone).utcoffset() for t in steps[::1]]
    standard = min(real)
    if max(real) == standard:
        return standard, 0
    for rule, limits in RULES.items():
        years = {y: limits(y, standard) for y in (2026, 2027, 2028)}
        good = True
        for t, offset in zip(steps, real):
            begin, end = years[t.year]
            summer = begin <= t < end if begin < end else not end <= t < begin
            if offset != standard + (timedelta(hours=1) if summer else timedelta(0)):
                good = False
                break
        if good:
            return standard, rule
    return standard, 5


def main():
    os.makedirs(os.path.join(here, "data"), exist_ok=True)
    with open(os.path.join(here, "data", "world.bin"), "wb") as f:
        f.write(raster())
    with open(os.path.join(source, "airports.csv"), encoding="utf-8") as f:
        known = {row["iata_code"]: row for row in csv.DictReader(f)
                 if row["iata_code"] and row["type"] == "large_airport"}
    zones = {}
    lines = []
    for line in AIRPORTS.strip().splitlines():
        code, rest = line.split(" ", 1)
        name, zone = rest.rsplit(" ", 1)
        if zone not in zones:
            zones[zone] = classify(ZoneInfo(zone))
        offset, rule = zones[zone]
        row = known[code]
        lines.append('    {"%s", "%s", %.4ff, %.4ff, %d, %d},' % (
            name, code, float(row["latitude_deg"]), float(row["longitude_deg"]), offset.total_seconds() // 60, rule))
        print(code, name, row["municipality"], row["iso_country"], offset, rule)
    with open(os.path.join(here, "include", "world_airports.h"), "w", encoding="utf-8") as f:
        f.write("#pragma once\n// Fichier généré par tools/generate_world.py. Positions : OurAirports (domaine public).\n"
                "#include <stdint.h>\n\nstruct WorldAirport {\n  const char* name;\n  const char* code;\n"
                "  float lat, lon;\n  int16_t utcMinutes;  // heure d'hiver\n"
                "  uint8_t summerRule;  // voir include/world_clock.h\n};\n\n"
                "constexpr WorldAirport kWorldAirports[] = {\n" + "\n".join(lines) + "\n};\n"
                "constexpr int kWorldAirportCount = sizeof(kWorldAirports) / sizeof(kWorldAirports[0]);\n")


main()
