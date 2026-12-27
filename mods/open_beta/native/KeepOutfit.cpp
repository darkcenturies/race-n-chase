#include "RncPlugin.h"
#include <cstring>

RNC_EXPORT const char* Select(const char* model)
{
    return model && !_stricmp(model, "playerp") ? "player" : model;
}
