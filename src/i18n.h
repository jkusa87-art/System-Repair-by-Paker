#pragma once
// Interfejs w 14 językach: język systemu, a gdy go nie ma na liście – angielski.
#include <string>
// Tłumaczy polski tekst interfejsu (dokładne dopasowanie albo znany początek, np. „Zapisano: ”).
std::wstring trs(const std::wstring &pl);
const wchar_t *trl(const wchar_t *pl);
