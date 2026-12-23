#!/usr/bin/env python3
"""Builds data/airfields.bin, the airfield list stored in the board's flash.

The file is already included. To refresh it, download
https://davidmegginson.github.io/ourairports-data/airports.csv and run:
    python tools/make_airfields.py airports.csv
Each 32-byte record: latitude and longitude (degrees x 100000), kind, name.
"""
import csv, pathlib, re, struct, sys, unicodedata

LARGE, MEDIUM, GLIDING, SMALL = range(4)
NAME_BYTES = 23

# Clubs listed under the club's name rather than the place
SITE_NAMES = {
    "GB-0022": "Nympsfield", "GB-0025": "Eyres Field", "GB-0032": "The Park",
    "GB-0196": "Long Mynd", "GB-0376": "Sutton Bank", "GB-0383": "Llantysilio",
    "GB-0392": "Usk", "GB-0408": "Parham", "GB-0421": "Snitterfield",
    "GB-0429": "Lleweni Parc", "GB-0615": "Dunstable Downs",
}
NOISE = re.compile(r"\b(International|Intl|Regional|Municipal|Airport|Airfield|Aerodrome|Airstrip|"
                   r"Air Base|Air Field|Landing Strip|Glider Field|Gliderport|Gliding Club|Glider Club|"
                   r"Glider Airfield)\b", re.I)

def short_name(row):
    if row["ident"] in SITE_NAMES:
        return SITE_NAMES[row["ident"]]
    name = re.sub(r"\(.*?\)|/.*", "", row["name"])
    name = " ".join(NOISE.sub("", name).split()).strip(" -,") or row["name"]
    name = unicodedata.normalize("NFKD", name).encode("ascii", "ignore").decode().strip()
    name = name or row["ident"]
    if len(name) > NAME_BYTES - 1:
        name = name[:NAME_BYTES - 1].rsplit(" ", 1)[0]
    return name

def kind(row):
    if re.search(r"glid|soaring|segelflug|vol a voile|vol à voile", row["name"] + " " + row["keywords"], re.I):
        return GLIDING
    return {"large_airport": LARGE, "medium_airport": MEDIUM, "small_airport": SMALL}.get(row["type"])

out = bytearray()
count = 0
for row in csv.DictReader(open(sys.argv[1], encoding="utf-8")):
    if row["type"] not in ("large_airport", "medium_airport", "small_airport"):
        continue
    out += struct.pack("<iiB23s", round(float(row["latitude_deg"]) * 1e5),
                       round(float(row["longitude_deg"]) * 1e5), kind(row), short_name(row).encode())
    count += 1
dest = pathlib.Path(__file__).resolve().parent.parent / "data" / "airfields.bin"
dest.parent.mkdir(exist_ok=True)
dest.write_bytes(out)
print(f"{count} airfields, {len(out) / 1e6:.2f} MB")
