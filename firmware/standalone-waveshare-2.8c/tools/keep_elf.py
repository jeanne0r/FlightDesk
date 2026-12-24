# Garde le firmware.elf envoyé : tools/crash.py en a besoin pour traduire un plantage.
Import("env")
import os
import shutil
import time


def keep_elf(source, target, env):
    keep = os.path.join(env.subst("$PROJECT_DIR"), ".pio", "elf")
    os.makedirs(keep, exist_ok=True)
    elf = os.path.join(env.subst("$BUILD_DIR"), "firmware.elf")
    shutil.copy2(elf, os.path.join(keep, time.strftime("%Y%m%d-%H%M%S") + ".elf"))
    for old in sorted(f for f in os.listdir(keep) if f.endswith(".elf"))[:-10]:
        os.remove(os.path.join(keep, old))


env.AddPostAction("upload", keep_elf)
