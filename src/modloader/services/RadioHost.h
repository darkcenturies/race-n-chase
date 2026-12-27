#pragma once
class CMenuManager;
bool Re3CampaignRadioDialActive();
bool Re3CampaignSetStation(const char* id,bool enabled);
int Re3CampaignVehicleRadioPreset(int model);
int Re3CampaignValidRadioStation(int station, int fallback);
const char* Re3CampaignCutBroadcast(const char* filename);
const char* Re3CampaignDialAudioFile(const char* filename);
const char* Re3CampaignDialAudioFileForStation(int station);
const unsigned short* Re3CampaignDialName(int station);
bool Re3CampaignRadioAvailable();
int Re3CampaignNextRadioStation(int,int,bool);
int Re3CampaignRadioStream(int);
int Re3CampaignRadioStation(int);
bool Re3CampaignIsRadioStream(int);
const unsigned short* Re3CampaignRadioName();
const char* Re3CampaignRadioFile();
bool Re3CampaignRadioRow(CMenuManager&,float y);
void Re3CampaignRadioRelease();
