# Injecte le hash git court dans le firmware (affiché dans /status, champ "git").
import subprocess

try:
    rev = subprocess.check_output(["git", "rev-parse", "--short", "HEAD"]).strip().decode("utf-8")
    dirty = subprocess.call(["git", "diff", "--quiet", "HEAD"]) != 0
    if dirty:
        rev += "-dirty"
except Exception:
    rev = "unknown"
print("'-DFLIGHTDESK_GIT_REV=\"%s\"'" % rev)
