#pragma once
#include <windows.h>

// Baner z innymi programami Paker: lista i grafiki z naszej strony, bez internetu lista wbudowana.
void adStart(HWND window, UINT changed);                           // pobiera w tle, potem wysyła "changed"
bool adReload();                                                    // wybiera pozycję; false = banera nie ma
void adDraw(const DRAWITEMSTRUCT *d, HFONT font, int dpi, COLORREF back, COLORREF edge, COLORREF text, COLORREF muted, const wchar_t *see);
void adOpen(HWND owner);
