#pragma once
class CMenuManager;
void Re3PlayerSetupEnter();
bool Re3PlayerSetupActive();
bool Re3PlayerSetupShowFileDate(const char* key);
int Re3PlayerSetupRows();
float Re3PlayerSetupScrollHeight();
bool Re3PlayerSetupBeforeInput(CMenuManager&,bool& goBack);
void Re3PlayerSetupAfterInput(CMenuManager&,int previous);
bool Re3PlayerSetupDraw(CMenuManager&);
float Re3PlayerSetupZoom();
bool Re3PlayerSetupPreviewRect(float& left,float& top,float& right,float& bottom);
