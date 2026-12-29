#pragma once
namespace Regions {
// Pass nullptr to restore the initial 8x8 tile set. Names use prefix + 00..63.
bool SelectRadarGrid(const char* prefix, float x, float y);
}
