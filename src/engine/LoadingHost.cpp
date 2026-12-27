#include "LoadingHost.h"
#include "CollectionFeatures.h"
#include <filesystem>
#include <cstddef>
#include "CampaignService.h"
#include "Re3ModApi.h"
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
const Re3LoadingService* Service(size_t bytes){const auto* api=Re3GetModApi(1);if(!api)return nullptr;const auto* c=static_cast<const Re3CampaignService*>(api->service("gta2k-campaign",1));if(!c || c->size<RE3_CAMPAIGN_BYTES_THROUGH(loading) || !c->loading)return nullptr;return c->loading->size>=bytes && c->loading->version==1?c->loading:nullptr;}
}
const char* Re3LoadingNextScreen(){if (!CollectionFeatures::PosterLoading()) return nullptr;const auto* s=Service(offsetof(Re3LoadingService,next_screen)+sizeof(Re3LoadingService::next_screen));return s && s->next_screen?s->next_screen(s->user):nullptr;}
bool Re3LoadingSkipMovies(bool native_skip){const auto* s=Service(offsetof(Re3LoadingService,show_intro_movies)+sizeof(Re3LoadingService::show_intro_movies));return s?s->show_intro_movies==0:native_skip;}
std::string Re3LoadingSplash(const char* selected){if (!CollectionFeatures::PosterLoading() && selected && std::filesystem::path(selected).stem() != "news") return selected;const auto* s=Service(offsetof(Re3LoadingService,resolve)+sizeof(Re3LoadingService::resolve));const auto* result=s && s->resolve?s->resolve(s->user,selected):selected;return result?result:"";}
