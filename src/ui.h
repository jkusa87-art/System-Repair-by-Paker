#pragma once
// Wygląd programu: kolory (jasny, ciemny, jak w systemie), rysowanie zaokrągleń i ikon oraz standardowe okno ustawień Paker.
#include <windows.h>
#include <string>

struct Look { COLORREF bg, side, panel, line, text, mut, dis, acc, onAcc, ok, info, warn, bad; bool dark; HBRUSH bBg, bPanel; };
extern Look ui;
void uiTheme(HWND window);                 // wczytuje wybór i ustawia pasek tytułu
bool uiSystemThemeChanged();
void uiDark(HWND control, const wchar_t *cls);
void uiHeader(HWND list, HFONT font);      // nagłówek listy w kolorach programu
void uiFill(HDC dc, RECT r, COLORREF c);
void uiRound(HDC dc, RECT r, int radius, COLORREF fill, COLORREF border, COLORREF behind);
void uiCheck(HDC dc, RECT r, bool on, COLORREF c, COLORREF behind, COLORREF mark);
void uiMark(HDC dc, RECT r, int level, COLORREF c, COLORREF behind);
void uiGear(HDC dc, RECT r, COLORREF c, COLORREF behind);
void uiIcon(HDC dc, RECT r, int which, COLORREF c, COLORREF behind);
void uiSettings(HWND owner, int dpi, HFONT font, HFONT bold, UINT changed, const wchar_t *feedback);
HWND uiDialog();                           // otwarte okno ustawień albo NULL
