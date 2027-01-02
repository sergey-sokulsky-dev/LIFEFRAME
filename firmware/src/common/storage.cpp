#include "storage.h"
#include <Preferences.h>

namespace {
constexpr const char* kNamespace = "lifeframe";
constexpr const char* kKeySsid = "wifi_ssid";
constexpr const char* kKeyPass = "wifi_pass";
constexpr const char* kKeyLastDate = "last_date";
} // namespace

namespace Storage {

bool loadWifi(WifiCredentials& out) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, true)) {
        return false;
    }

    out.ssid = prefs.getString(kKeySsid, "");
    out.password = prefs.getString(kKeyPass, "");
    prefs.end();

    return out.ssid.length() > 0;
}

bool saveWifi(const String& ssid, const String& password) {
    if (ssid.length() == 0) {
        return false;
    }

    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) {
        return false;
    }

    prefs.putString(kKeySsid, ssid);
    prefs.putString(kKeyPass, password);
    prefs.end();
    return true;
}

void clearWifi() {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) {
        return;
    }

    prefs.remove(kKeySsid);
    prefs.remove(kKeyPass);
    prefs.end();
}

bool loadLastRenderDate(String& outDate) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, true)) {
        return false;
    }

    outDate = prefs.getString(kKeyLastDate, "");
    prefs.end();
    return outDate.length() > 0;
}

bool saveLastRenderDate(const String& ymd) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) {
        return false;
    }

    prefs.putString(kKeyLastDate, ymd);
    prefs.end();
    return true;
}

void clearLastRenderDate() {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) {
        return;
    }

    prefs.remove(kKeyLastDate);
    prefs.end();
}

void loadLifeConfig(LifeConfig& out) {
    out = LifeConfig{};
    Preferences prefs;
    if (!prefs.begin(kNamespace, true)) {
        return;
    }

    out.birthYear      = prefs.getInt("lf_by", out.birthYear);
    out.birthMonth     = prefs.getInt("lf_bm", out.birthMonth);
    out.birthDay       = prefs.getInt("lf_bd", out.birthDay);
    out.tz             = prefs.getString("lf_tz", out.tz);
    out.tzAuto         = prefs.getBool("lf_tzauto", out.tzAuto);
    out.latitude       = prefs.getFloat("lf_lat", out.latitude);
    out.longitude      = prefs.getFloat("lf_lon", out.longitude);
    out.refreshHour    = prefs.getUChar("lf_hour", out.refreshHour);
    out.updateDays     = prefs.getUChar("lf_updd", out.updateDays);
    prefs.end();

    if (out.birthYear < 1900 || out.birthYear > 2100) out.birthYear = 1996;
    if (out.birthMonth < 1 || out.birthMonth > 12) out.birthMonth = 1;
    {
        static const int kDaysInMonth[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        const bool leap = (out.birthYear % 4 == 0 && out.birthYear % 100 != 0) || (out.birthYear % 400 == 0);
        const int maxDay = kDaysInMonth[out.birthMonth - 1] + ((leap && out.birthMonth == 2) ? 1 : 0);
        if (out.birthDay < 1) out.birthDay = 1;
        if (out.birthDay > maxDay) out.birthDay = maxDay;
    }
    if (out.refreshHour > 23) out.refreshHour = 0;
    if (out.updateDays != 7 && out.updateDays != 30) out.updateDays = 1;
}

bool hasBirthDate() {
    Preferences prefs;
    if (!prefs.begin(kNamespace, true)) {
        return false;
    }
    const bool known = prefs.isKey("lf_by");
    prefs.end();
    return known;
}

bool saveLifeConfig(const LifeConfig& cfg) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) {
        return false;
    }

    prefs.putInt("lf_by", cfg.birthYear);
    prefs.putInt("lf_bm", cfg.birthMonth);
    prefs.putInt("lf_bd", cfg.birthDay);
    prefs.putString("lf_tz", cfg.tz);
    prefs.putBool("lf_tzauto", cfg.tzAuto);
    prefs.putFloat("lf_lat", cfg.latitude);
    prefs.putFloat("lf_lon", cfg.longitude);
    prefs.putUChar("lf_hour", cfg.refreshHour);
    prefs.putUChar("lf_updd", cfg.updateDays);
    prefs.end();
    return true;
}

void saveLocation(const LifeConfig& cfg) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) {
        return;
    }
    prefs.putString("lf_tz", cfg.tz);
    prefs.putBool("lf_tzauto", cfg.tzAuto);
    prefs.putFloat("lf_lat", cfg.latitude);
    prefs.putFloat("lf_lon", cfg.longitude);
    prefs.end();
}

bool loadAdminPass(String& outPass) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, true)) {
        return false;
    }
    outPass = prefs.getString("adm_pass", "");
    prefs.end();
    return outPass.length() >= 4;
}

bool isValidHostname(const String& name) {
    const int len = name.length();
    if (len < 1 || len > 32 || name[0] == '-' || name[len - 1] == '-') {
        return false;
    }
    for (int i = 0; i < len; ++i) {
        const char c = name[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) {
            return false;
        }
    }
    return true;
}

String loadHostname() {
    Preferences prefs;
    String name;
    if (prefs.begin(kNamespace, true)) {
        name = prefs.getString("host", "");
        prefs.end();
    }
    return isValidHostname(name) ? name : String("lifeframe");
}

bool saveHostname(const String& name) {
    Preferences prefs;
    if (!isValidHostname(name) || !prefs.begin(kNamespace, false)) {
        return false;
    }
    const bool ok = prefs.putString("host", name) > 0;
    prefs.end();
    return ok;
}

bool loadAdminHash(String& outHash) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, true)) {
        return false;
    }
    outHash = prefs.getString("adm_ha1", "");
    prefs.end();
    return outHash.length() == 32;
}

bool saveAdminHash(const String& hash) {
    if (hash.length() != 32) {
        return false;
    }
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) {
        return false;
    }
    const bool ok = prefs.putString("adm_ha1", hash) > 0;
    if (ok) prefs.remove("adm_pass");
    prefs.end();
    return ok;
}

void clearAdminPass() {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) {
        return;
    }
    prefs.remove("adm_pass");
    prefs.remove("adm_ha1");
    prefs.end();
}

bool loadApPasscode(String& outPass) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, true)) {
        return false;
    }
    outPass = prefs.getString("ap_pass", "");
    prefs.end();
    return outPass.length() >= 8;
}

bool saveApPasscode(const String& pass) {
    if (pass.length() < 8) {
        return false;
    }
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) {
        return false;
    }
    prefs.putString("ap_pass", pass);
    prefs.end();
    return true;
}

void clearApPasscode() {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) {
        return;
    }
    prefs.remove("ap_pass");
    prefs.end();
}

bool loadInstalledAppVersion(String& outVer) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, true)) {
        return false;
    }
    outVer = prefs.getString("app_ver", "");
    prefs.end();
    return outVer.length() > 0;
}

bool saveInstalledAppVersion(const String& ver) {
    if (ver.length() == 0) {
        return false;
    }
    String existing;
    if (loadInstalledAppVersion(existing) && existing == ver) {
        return true;
    }
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) {
        return false;
    }
    prefs.putString("app_ver", ver);
    prefs.end();
    return true;
}

void clearInstalledAppVersion() {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) {
        return;
    }
    prefs.remove("app_ver");
    prefs.end();
}

void loadUpdateState(UpdateState& out) {
    out = UpdateState{};
    Preferences prefs;
    if (!prefs.begin(kNamespace, true)) {
        return;
    }
    out.pending = prefs.getString("upd_ver", "");
    out.bad = prefs.getString("upd_bad", "");
    out.installed = prefs.getBool("upd_done", false);
    prefs.end();
}

void saveUpdateState(const UpdateState& st) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) {
        return;
    }
    prefs.putString("upd_ver", st.pending);
    prefs.putString("upd_bad", st.bad);
    prefs.putBool("upd_done", st.installed);
    prefs.end();
}

void clearUpdatePending() {
    UpdateState st;
    loadUpdateState(st);
    if (st.pending.length() == 0 && !st.installed) {
        return;
    }
    st.pending = "";
    st.installed = false;
    saveUpdateState(st);
}

String loadUpdateCheckDate() {
    Preferences prefs;
    if (!prefs.begin(kNamespace, true)) {
        return "";
    }
    String day = prefs.getString("upd_day", "");
    prefs.end();
    return day;
}

void saveUpdateCheckDate(const String& ymd) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) {
        return;
    }
    prefs.putString("upd_day", ymd);
    prefs.end();
}

namespace {
String readText(const char* key) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, true)) {
        return "";
    }
    const String value = prefs.getString(key, "");
    prefs.end();
    return value;
}

void writeText(const char* key, const String& value) {
    if (readText(key) == value) {
        return;
    }
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) {
        return;
    }
    prefs.putString(key, value);
    prefs.end();
}
} // namespace

String loadBiosVersion() { return readText("bios_ver"); }
void saveBiosVersion(const String& ver) { writeText("bios_ver", ver); }
uint8_t loadCounter(const char* key) {
    return static_cast<uint8_t>(strtoul(readText(key).c_str(), nullptr, 10));
}
void saveCounter(const char* key, uint8_t value) {
    writeText(key, value ? String(static_cast<unsigned>(value)) : String(""));
}
String loadSecondChance() { return readText("upd_second"); }
void saveSecondChance(const String& ver) { writeText("upd_second", ver); }
String loadBiosRequest() { return readText("bios_req"); }
void saveBiosRequest(const String& ver) { writeText("bios_req", ver); }
String loadBiosBad() { return readText("bios_bad"); }
void saveBiosBad(const String& ver) { writeText("bios_bad", ver); }

// Одна строка «версия|размер|sha256»: записывается целиком или никак.
void loadBiosStage(BiosStage& out) {
    out = BiosStage{};
    const String raw = readText("bios_stage");
    const int a = raw.indexOf('|');
    const int b = raw.indexOf('|', a + 1);
    if (a < 1 || b < 0) return;
    out.version = raw.substring(0, a);
    out.size = static_cast<uint32_t>(strtoul(raw.substring(a + 1, b).c_str(), nullptr, 10));
    out.sha256 = raw.substring(b + 1);
}

void saveBiosStage(const BiosStage& stage) {
    writeText("bios_stage", stage.version + "|" + String(stage.size) + "|" + stage.sha256);
}

bool hasBiosStage() { return readText("bios_stage").length() > 0; }
void clearBiosStage() { writeText("bios_stage", ""); }

uint8_t loadBiosCrashes() {
    Preferences prefs;
    if (!prefs.begin(kNamespace, true)) {
        return 0;
    }
    const uint8_t count = prefs.getUChar("bios_crash", 0);
    prefs.end();
    return count;
}

void saveBiosCrashes(uint8_t count) {
    if (loadBiosCrashes() == count) {
        return;
    }
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) {
        return;
    }
    prefs.putUChar("bios_crash", count);
    prefs.end();
}

void markBiosAutoUpdate() {
    if (biosSupportsAutoUpdate()) {
        return;
    }
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) {
        return;
    }
    prefs.putBool("bios_au", true);
    prefs.end();
}

bool biosSupportsAutoUpdate() {
    Preferences prefs;
    if (!prefs.begin(kNamespace, true)) {
        return false;
    }
    const bool ok = prefs.getBool("bios_au", false);
    prefs.end();
    return ok;
}

} // namespace Storage
