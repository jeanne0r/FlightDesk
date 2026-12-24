#!/usr/bin/env python3
"""Lit /crash sur la carte et traduit les adresses en lignes de code.

python3 tools/crash.py 192.168.1.159
La traduction exige le firmware.elf du firmware qui a planté.
"""
import glob
import hashlib
import json
import os
import subprocess
import sys
import urllib.request

here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
crash = json.load(urllib.request.urlopen("http://%s:8081/crash" % sys.argv[1], timeout=10))
if not crash["found"]:
    sys.exit("Aucun plantage enregistré (code %s)." % crash["err"])
print(json.dumps(crash, indent=1))
for elf in glob.glob(os.path.join(here, ".pio", "build", "*", "firmware.elf")) + \
        glob.glob(os.path.join(here, ".pio", "elf", "*.elf")):
    with open(elf, "rb") as f:
        sha = hashlib.sha256(f.read()).hexdigest()
    if len(crash["crash_sha"]) >= 8 and sha.startswith(crash["crash_sha"]):
        tool = glob.glob(os.path.expanduser(
            "~/.platformio/packages/toolchain-xtensa-esp32s3/bin/xtensa-esp32s3-elf-addr2line"))[0]
        subprocess.run([tool, "-pfiaC", "-e", elf, "0x" + crash["pc"]] + ["0x" + a for a in crash["backtrace"]])
        break
else:
    print("Pas de firmware.elf correspondant : le plantage vient d'un autre firmware.")
