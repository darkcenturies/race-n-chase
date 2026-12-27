#pragma once

namespace CollectionModMenu {
void Install();
#ifdef INTEGRATED_BETA
int ConfigurationPage();
#endif
const char* SkinBitmap(const char* name,bool generic);
const char* StreamFile(const char* model,bool texture);
void SelectSceneAssets(bool begin);
bool AppearanceFileEnabled(const char* path);
void DrawMarks(const char* key, const wchar* label, float x, float y);
void ChangeMark(const char* name, bool enabled);
const char* DependencyHint(const char* name);
bool Scroll(int screen);
bool IsOffRow(int screen, const char* key);
wchar* Text(const char* key);
#ifndef COLLECTION_MENU_VICE
int ListIndex(unsigned row);
int VisibleRows(int screen, int fallback);
int PreviousRow(int screen);
bool DrawList();
void NavigateList(bool& up, bool& down);
wchar* NativeCaption(const char* key, wchar* text, bool rightColumn = false);
#endif
}
