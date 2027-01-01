#pragma once
// Один список часовых поясов для Live Studio и BIOS.
// cities — города из названия пояса телефона (Asia/Novosibirsk -> Novosibirsk).
#include <string.h>

namespace TimeZones {

struct Zone {
    const char* posix;
    const char* label;
    const char* cities;
    float latitude;  // главный город пояса: по нему считаются закат и восход,
    float longitude; // если место не определилось по интернету
};

constexpr Zone ALL[] = {
    {"PST8PDT,M3.2.0,M11.1.0", "Лос-Анджелес", "Los_Angeles", 34.05f, -118.24f},
    {"MST7MDT,M3.2.0,M11.1.0", "Денвер", "Denver", 39.74f, -104.99f},
    {"MST7", "Ванкувер", "Vancouver", 49.28f, -123.12f},
    {"CST6CDT,M3.2.0,M11.1.0", "Чикаго", "Chicago", 41.88f, -87.63f},
    {"CST6", "Эдмонтон", "Edmonton", 53.55f, -113.49f},
    {"EST5", "Виннипег", "Winnipeg", 49.90f, -97.14f},
    {"EST5EDT,M3.2.0,M11.1.0", "Нью-Йорк, Торонто", "New_York Toronto", 40.71f, -74.01f},
    {"BRT3", "Сан-Паулу, Буэнос-Айрес", "Sao_Paulo Buenos_Aires", -23.55f, -46.63f},
    {"UTC0", "UTC", "UTC", 51.48f, 0.00f},
    {"GMT0BST,M3.5.0/1,M10.5.0", "Лондон, Дублин", "London Dublin", 51.51f, -0.13f},
    {"WET0WEST,M3.5.0/1,M10.5.0", "Лиссабон", "Lisbon", 38.72f, -9.14f},
    {"CET-1CEST,M3.5.0,M10.5.0/3", "Берлин, Париж, Варшава",
     "Berlin Vienna Zurich Warsaw Paris Prague Amsterdam Brussels Rome Madrid Stockholm Oslo Copenhagen Budapest Belgrade", 52.52f, 13.41f},
    {"EET-2", "Калининград", "Kaliningrad", 54.71f, 20.51f},
    {"EET-2EEST,M3.5.0/3,M10.5.0/4", "Киев, Рига, Хельсинки",
     "Kyiv Kiev Riga Vilnius Tallinn Helsinki Athens Bucharest Sofia Chisinau", 50.45f, 30.52f},
    {"MSK-3", "Москва, Минск, Стамбул", "Moscow Minsk Istanbul", 55.76f, 37.62f},
    {"GST-4", "Самара, Тбилиси, Дубай", "Samara Dubai Tbilisi Yerevan Baku", 53.20f, 50.15f},
    {"ALMT-5", "Екатеринбург, Ташкент, Алматы", "Yekaterinburg Tashkent Almaty Aqtobe Dushanbe Ashgabat", 56.84f, 60.61f},
    {"IST-5:30", "Индия", "Kolkata Calcutta", 22.57f, 88.36f},
    {"OMST-6", "Омск, Бишкек", "Omsk Bishkek", 54.99f, 73.37f},
    {"NOVT-7", "Новосибирск, Красноярск, Бангкок", "Novosibirsk Krasnoyarsk Barnaul Tomsk Bangkok Ho_Chi_Minh", 55.03f, 82.92f},
    {"CST-8", "Иркутск, Пекин", "Irkutsk Shanghai Hong_Kong Singapore", 52.29f, 104.28f},
    {"JST-9", "Токио, Якутск", "Tokyo Yakutsk Seoul", 35.68f, 139.69f},
    {"AEST-10AEDT,M10.1.0,M4.1.0/3", "Сидней", "Sydney Melbourne", -33.87f, 151.21f},
    {"VLAT-10", "Владивосток", "Vladivostok", 43.12f, 131.89f},
    {"PETT-12", "Камчатка", "Kamchatka", 53.02f, 158.65f},
};

inline const Zone* byPosix(const char* posix) {
    for (const Zone& z : ALL) {
        if (strcmp(z.posix, posix) == 0) return &z;
    }
    return nullptr;
}

inline bool isKnown(const char* posix) {
    for (const Zone& z : ALL) {
        if (strcmp(z.posix, posix) == 0) return true;
    }
    return false;
}

// Пояс по названию вида "Europe/Berlin". nullptr: такого города в списке нет.
inline const Zone* fromIana(const char* iana) {
    const char* slash = strrchr(iana, '/');
    const char* city = slash ? slash + 1 : iana;
    const size_t len = strlen(city);
    if (len == 0) return nullptr;
    for (const Zone& z : ALL) {
        for (const char* p = z.cities; (p = strstr(p, city)) != nullptr; p += len) {
            const bool starts = p == z.cities || p[-1] == ' ';
            const bool ends = p[len] == '\0' || p[len] == ' ';
            if (starts && ends) return &z;
        }
    }
    return nullptr;
}

} // namespace TimeZones
