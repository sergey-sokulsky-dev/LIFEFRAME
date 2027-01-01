#pragma once

#define LIFEFRAME_STR_HELPER(x) #x
#define LIFEFRAME_STR(x) LIFEFRAME_STR_HELPER(x)

// Версии задаются в файле VERSION, их передаёт scripts/version.py.
#ifndef APP_VERSION
#define APP_VERSION 0.0.0
#endif
#ifndef BIOS_VERSION
#define BIOS_VERSION 0.0.0
#endif

namespace AppConfig {
constexpr const char* BIOS_VERSION_STR = LIFEFRAME_STR(BIOS_VERSION);
constexpr const char* APP_NAME = "LIFEFRAME";
constexpr const char* APP_VERSION_STR = LIFEFRAME_STR(APP_VERSION);
constexpr const char* GITHUB_REPO = "sergey-sokulsky-dev/LIFEFRAME";
constexpr const char* GITHUB_MANIFEST_URL =
    "https://github.com/sergey-sokulsky-dev/LIFEFRAME/releases/latest/download/manifest.json";
} // namespace AppConfig
