#pragma once
class CWanted;
bool Re3TrainerIsOpen();
void Re3TrainerClose();
void Re3TrainerShow(int page);
int Re3TrainerWantedCap(const CWanted*,int storyCap);
void Re3TrainerShutdown();
