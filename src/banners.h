#pragma once
// Lista banerów z banners.json (wspólna dla programów Paker). Napisy w UTF-8.
#include <string>
#include <vector>

struct Banner {
    std::string id, title, text, url, icon, image; // icon i image: ścieżki na naszej stronie, puste = brak
};

#define PAKER_SITE "https://jkusa87-art.github.io/"

// false = to nie jest lista banerów; true z pustą listą = baner wyłączony
bool parseBanners(const std::string &json, const std::string &platform, const std::string &me, std::vector<Banner> &out, const std::string &lang = "pl");
// nazwa pliku w pamięci podręcznej (bez katalogów)
std::string cacheName(const std::string &path);
