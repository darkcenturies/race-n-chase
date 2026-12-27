#pragma once
#include "MissionFlowService.h"
class CRunningScript;
const Re3MissionFlowService* Re3MissionFlowApi();
const Re3MissionFlowHost* Re3MissionFlowNative();
void Re3MissionFlowRead(int file);
void Re3MissionFlowThread(CRunningScript*,unsigned root);
bool Re3MissionFlowSkipLaunch(int mission);
void Re3MissionFlowUpdate();
void Re3MissionFlowAfterFrontend();
bool Re3MissionFlowSelect(int index,bool travel=true);
