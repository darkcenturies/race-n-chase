#pragma once

#ifdef RW_D3D11
#include <array>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>
struct ID3D11DeviceContext;
class CVector;
class CEntity;
class CMatrix;
class C2dEffect;
void Re3PixelD3D11ResetFixtureModels();
void Re3PixelD3D11BeginFixtures();
void Re3PixelD3D11RegisterFixtureLight(int model, unsigned ordinal, const C2dEffect&);
namespace gta2k::pixel {
struct FixtureEmitter;
struct GameplayLightScene;
struct FrameLightScene;
struct WorldProjection;
std::shared_ptr<const FrameLightScene> FreezeFrameLights(bool enabled, const CVector& eye);
void CaptureGameplayLights(std::shared_ptr<GameplayLightScene>&);
void SelectGameplayLights(std::shared_ptr<const GameplayLightScene>);
struct FixturePlacement {
    std::array<float,16> transform{};
    std::shared_ptr<const std::vector<FixtureEmitter>> emitters;
    std::uint64_t identity = 0;
    std::uintptr_t stadiumCorona = 0;
    unsigned seed = 0;
    int model = -1;
    bool street = false;
    CMatrix WorldMatrix() const;
    bool operator==(const FixturePlacement& other) const
    {
        return identity == other.identity && stadiumCorona == other.stadiumCorona && seed == other.seed && model == other.model && street == other.street &&
            emitters == other.emitters && std::memcmp(transform.data(), other.transform.data(), sizeof(transform)) == 0;
    }
};
struct FixtureLayout {
    std::vector<FixturePlacement> instances;
    std::vector<size_t> definitions, definitionForInstance, stadiums;
    void Prepare();
};
}
bool Re3PixelD3D11CaptureFixture(CEntity&, std::uint64_t identity, gta2k::pixel::FixturePlacement&);
void Re3PixelD3D11PublishFixtures(std::shared_ptr<const gta2k::pixel::FixtureLayout>);
void Re3PixelD3D11ResetLocalLights(bool enabled);
void Re3PixelD3D11AddLocalLight(unsigned char, const CVector&, const CVector&, float, float, float, float);
void Re3PixelD3D11PrepareLocalLights(std::shared_ptr<const gta2k::pixel::FrameLightScene>);
void Re3PixelD3D11UploadLocalLights();
void Re3PixelD3D11RecordLocalLights(ID3D11DeviceContext*, const gta2k::pixel::FrameLightScene*,
                                   const gta2k::pixel::WorldProjection&);
#endif
