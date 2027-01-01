# Защита для [env:bios].
import os

Import("env")

FACTORY_SIZE = 0x190000  # раздел factory из partitions.csv


# PlatformIO Upload берёт смещение ota_0, поэтому BIOS им прошивать нельзя.
def block_upload(*args, **kwargs):
    print("BIOS нельзя прошивать через Upload. Используйте: ./flash_bios.sh --keep")
    env.Exit(1)


# Штатная проверка считает секции ELF, а готовый .bin чуть больше, поэтому меряем файл.
def check_bin_size(source, target, env):
    size = os.path.getsize(str(target[0]))
    print("BIOS .bin: %d из %d байт раздела factory" % (size, FACTORY_SIZE))
    if size > FACTORY_SIZE:
        print("ERROR: BIOS .bin exceeds factory partition by %d bytes" % (size - FACTORY_SIZE))
        os.remove(str(target[0]))
        env.Exit(1)


env.AddPreAction("upload", block_upload)
env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", check_bin_size)
