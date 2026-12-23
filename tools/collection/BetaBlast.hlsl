// Add localized reflected light onto the visible scene before HUD drawing.
// Camera coordinates use right, down and forward. D3D9 INTZ contains device Z.
sampler2D sceneDepth : register(s0);
float4 depthParams : register(c0);
float4 view : register(c1);
float4 emitters[4] : register(c2);

float4 blast(float2 uv : TEXCOORD0) : COLOR0
{
    float raw = tex2D(sceneDepth, uv).x;
    float z = depthParams.z / (1 - raw * (1 - depthParams.z / depthParams.w));
    float3 pos = float3((2 * uv - 1) * view.xy, 1) * z;
    float3 normal = normalize(cross(ddy(pos),ddx(pos)));
    float light = 0;
    [unroll] for (int i=0;i<4;i++) {
        float3 delta=emitters[i].xyz-pos;
        float d2=max(dot(delta,delta),.04);
        float diffuse=saturate(dot(normal,delta)*rsqrt(d2));
        float falloff=saturate(1-d2/196);
        light+=emitters[i].w*diffuse*falloff*falloff;
    }
    return float4(float3(1,.54,.19)*min(light,.82)*(raw<.99999),0);
}
