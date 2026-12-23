// Compiled against the pinned librw d3d/shaders/standardConstants.h.
// Both passes use the ordinary material, lights, fog and MatFX inputs.
#include "standardConstants.h"
#ifdef ENVIRONMENT
float4x4 texMat : register(c41);
float4 colorClamp : register(c45);
float4 envColor : register(c46);
#endif
float4 carPlane : register(c47);
float4 widthPlane : register(c49);
float4 paint : register(c48); // warm paint, scale, reserved, reserved

struct Output {
    float4 position : POSITION;
    float3 uv : TEXCOORD0;
    float4 color : COLOR0;
#ifdef ENVIRONMENT
    float2 envUV : TEXCOORD1;
    float4 reflection : COLOR1;
#endif
};

Output main(float4 position : POSITION, float3 normal : NORMAL,
            float2 uv : TEXCOORD0, float4 prelight : COLOR0)
{
    Output o;
    o.position = mul(combinedMat, position);
    float3 p = mul(worldMat, position).xyz;
    float3 n = mul(normalMat, normal);
    float3 rgb = prelight.rgb + ambientLight.rgb * surfAmbient;
    int i;
    for (i=0; i<numDirLights; i++)
        rgb += DoDirLight(lights[i+firstDirLight], n) * surfDiffuse;
    for (i=0; i<numPointLights; i++)
        rgb += DoPointLight(lights[i+firstPointLight], p, n) * surfDiffuse;
    for (i=0; i<numSpotLights; i++)
        rgb += DoSpotLight(lights[i+firstSpotLight], p, n) * surfDiffuse;

    // In vehicle space the gradient follows the suspension and bank angle.
    float height = dot(float4(p,1), carPlane) * paint.y;
    float nz = dot(n, carPlane.xyz);
    float side = smoothstep(.238, .79, height + .095*nz);
    float facing = saturate(.5 + .5*nz);
    float3 fill = (.17 + .40*facing)*ambientLight.rgb + min(.095, .34*ambientLight.rgb)*smoothstep(.37,.84,height);
    float3 body = (.84*rgb + fill) * lerp(.075,1,side);
    float blue = saturate((matCol.b-matCol.r)*2.3);
    body *= lerp(1, lerp(float3(1.65,.96,.80),float3(1.46,1.06,.90),side),paint.x);
    body += paint.x*(1-side)*float3(.042,.012,.002);
    body *= lerp(1,float3(.86,.95,1.25)*lerp(.30,1.10,side),blue);

    // Keep the crown lit by the scene. The change in facing across the
    // top of the fenders, bonnet and roof gives their edges a softer roll.
    float crown = smoothstep(.78,1.18,height);
    float sky = saturate(nz);
    float span = abs(dot(float4(p,1), widthPlane));
    float edge = smoothstep(.32,.94,span);
    float3 upper = rgb * (.61 + .43*sky) + ambientLight.rgb * (.09*sky);
    upper *= lerp(1, float3(1.42,.97,.81), paint.x);
    float roll = smoothstep(.76,1.06,height) * edge;
    rgb = lerp(body, upper, crown) * (1 - .41*roll);
    rgb.g = lerp(rgb.g,min(rgb.g,.89*rgb.r),paint.x);
    o.uv.xy = uv;
    o.uv.z = clamp((o.position.w-fogEnd)*fogRange, fogDisable, 1);
    o.color = saturate(float4(rgb,prelight.a));
#ifdef ENVIRONMENT
    o.envUV = mul(texMat, float4(n,1)).xy;
    o.reflection = max(o.color,colorClamp)*envColor;
#endif
    o.color *= matCol;
    return o;
}
