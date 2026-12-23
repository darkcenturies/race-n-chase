// The per-car scope begins after occupant rendering and ends after the alpha
// atomic pass. The D3D9 device owns these shaders alongside its default ones.
#include "BetaCarShaders.inc"
static void *bodyShader, *bodyEnvShader;
static float bodyParams[12];
static Texture *primary;
static bool inCar;

void setCarLightPlane(const float *params, Texture *texture)
{
    primary = texture;
    inCar = params != nil && bodyShader && bodyEnvShader;
    if (inCar)
        memcpy(bodyParams, params, sizeof(bodyParams));
}

void *selectCarLighting(void *normal, Material *m, bool env)
{
    if (!inCar || !m || m->color.alpha != 255)
        return normal;
    const char *name = m->texture ? m->texture->name : "";
    if (!_strnicmp(name, "wheel", 5) || !_strnicmp(name, "tyre", 4) ||
        !_strnicmp(name, "tire", 4) || !_strnicmp(name, "rim", 3) ||
        !_strnicmp(name, "glass", 5) || !_strnicmp(name, "light", 5))
        return normal;
    // Untextured primary paint becomes an @ texture on PC. Do not warm
    // chrome, white decals or secondary surfaces on a yellow car.
    float p[12];
    memcpy(p, bodyParams, sizeof(p));
    if (!primary || m->texture != primary)
        p[4] = 0.f;
    if (FAILED(d3ddevice->SetVertexShaderConstantF(47, p, 3)))
        return normal;
    return env ? bodyEnvShader : bodyShader;
}
