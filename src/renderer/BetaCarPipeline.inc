// The per-car scope begins after occupant rendering and ends after the alpha
// atomic pass. The D3D9 device owns these shaders alongside its default ones.
static bool (*acceptBody)(const char*);
static void *bodyShader, *bodyEnvShader;
static float bodyParams[12];
static Texture *primary;
static bool inCar;

void setCarLightPlane(const float *params, Texture *texture,
                      const void* (*shader)(bool), bool (*accept)(const char*))
{
    acceptBody=accept;
    if (shader) {
        if (!bodyShader) bodyShader=createVertexShader((void*)shader(false));
        if (!bodyEnvShader) bodyEnvShader=createVertexShader((void*)shader(true));
    }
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
    if (!acceptBody || !acceptBody(name)) return normal;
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
