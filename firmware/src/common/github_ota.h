#pragma once

#include <Arduino.h>

namespace GithubOta {

struct ReleaseInfo {
    bool ok = false;
    String version;
    String url;
    size_t size = 0;
    String sha256;
    String error;
    // BIOS из того же выпуска; версия пустая, если его в выпуске нет.
    String biosVersion;
    String biosUrl;
    size_t biosSize = 0;
    String biosSha256;
};

// Скачивает manifest.json последнего релиза с GitHub Releases.
bool fetchLatestRelease(ReleaseInfo& out);

// Возвращает true, если remoteVer > localVer (SemVer major.minor.patch).
bool isNewerVersion(const String& remoteVer, const String& localVer);

// Есть ли в выпуске BIOS новее установленного (и не тот, что не прошёл проверку).
bool isNewBios(const ReleaseInfo& rel);

// Скачивает .bin релиза по HTTPS, проверяет заголовок 0xE9, размер и SHA-256,
// записывает строго в раздел ota_0 и активирует его для следующей загрузки.
// asApp = false: так в ota_0 кладётся новый BIOS на проверку.
bool installFromRelease(const ReleaseInfo& rel, String& outError, bool asApp = true);


} // namespace GithubOta
