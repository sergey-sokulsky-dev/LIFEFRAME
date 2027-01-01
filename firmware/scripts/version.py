# Читает версии из файла VERSION и передаёт их в обе прошивки.
import os
import re

Import("env")

path = os.path.join(env["PROJECT_DIR"], "..", "VERSION")
with open(path, encoding="utf-8") as f:
    found = dict(re.findall(r"^(app|bios)\s*=\s*(\d+\.\d+\.\d+)\s*$", f.read(), re.M))

for key in ("app", "bios"):
    if key not in found:
        print("VERSION: нет строки %s=X.Y.Z" % key)
        env.Exit(1)

env.Append(CPPDEFINES=[("APP_VERSION", found["app"]), ("BIOS_VERSION", found["bios"])])
