#include "RncPlugin.h"
RNC_EXPORT int HornIndex(int current, int manana, int hearse) {
    return current == manana ? hearse : current;
}
