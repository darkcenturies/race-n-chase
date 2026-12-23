// Generate BetaAO.inc using python -m tools.collection.beta_ao --compile-shaders <fxc.exe>.
sampler2D sceneDepth : register(s0);
float4 depthParams : register(c0); // pixel size, near, far
float4 view : register(c1); // half view window, radius, strength

float3 position(float2 uv)
{
    float z = depthParams.z / (1.0 - tex2D(sceneDepth, uv).x * (1.0 - depthParams.z / depthParams.w));
    return float3((2 * uv - 1) * view.xy, 1) * z;
}

float3 tangent(float3 p, float2 uv, float2 delta)
{
    float3 a = position(uv + delta) - p;
    float3 b = p - position(uv - delta);
    return abs(a.z) < abs(b.z) ? a : b;
}

float4 occlusion(float2 uv : TEXCOORD0) : COLOR0
{
    float3 p = position(uv);
    if (p.z > 65) return 1;
    float3 dx = tangent(p, uv, float2(depthParams.x, 0));
    float3 dy = tangent(p, uv, float2(0, depthParams.y));
    float3 n = cross(dy, dx);
    n *= rsqrt(max(dot(n,n), 1e-20));
    float2 radius = 0.5 * view.z / (p.z * view.xy);
    // Opposite tap pairs at several scales. Stable across frames and independent of resolution.
    const float2 disk[12] = {
        float2(.053,.038), float2(-.053,-.038), float2(-.063,.093), float2(.063,-.093),
        float2(.186,-.042), float2(-.186,.042), float2(.043,.281), float2(-.043,-.281),
        float2(.293,.337), float2(-.293,-.337), float2(-.502,.442), float2(.502,-.442)
    };
    // Interleaved directions prevent silhouettes repeating across the receiving plane.
    float phase = frac(52.982 * frac(dot(uv / depthParams.xy, float2(.06711056,.00583715))));
    float s, c;
    sincos(phase * 3.141593, s, c);
    float2x2 rotate = float2x2(c,-s,s,c);
    float sum = 0;
    [unroll] for (int i = 0; i < 12; ++i) {
        float3 v = position(uv + mul(rotate, disk[i]) * radius) - p;
        float len = sqrt(max(dot(v,v), 1e-8));
        sum += saturate((dot(v,n) - .009) / len - .06) * saturate(1 - len / view.z);
    }
    return 1 - min(.52, sum * (view.w / 12)) * saturate((65 - p.z) / 30);
}

sampler2D buffer : register(s1);

float4 resolve(float2 uv : TEXCOORD0) : COLOR0
{
    float z = position(uv).z;
    if (z > 65) return 1;
    // A compact bilateral filter keeps pavement occlusion off the nearby silhouette.
    float total = tex2D(buffer, uv).r, weight = 1;
    [unroll] for (int y = -3; y <= 3; y += 2)
    [unroll] for (int x = -3; x <= 3; x += 2) {
        float2 delta = float2(x,y);
        float2 tap = uv + delta * depthParams.xy;
        float w = saturate(1 - abs(position(tap).z - z) / (.12 + z * .024));
        w *= 1 - dot(delta, delta) * .028;
        total += tex2D(buffer, tap).r * w;
        weight += w;
    }
    return total / weight;
}
