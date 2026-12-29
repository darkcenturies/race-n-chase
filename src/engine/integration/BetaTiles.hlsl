// Rebuild with fxc /nologo /T ps_2_0 /Vn tileCode /Fh BetaTiles.inc BetaTiles.hlsl
// Match librw's vs_2_0 world shaders. Native D3D9 rejects a ps_3_0 pairing.
sampler2D surface : register(s0);
float4 fogColor : register(c0);
float4 lighting : register(c12);

float4 main(float3 st : TEXCOORD0, float4 tint : COLOR0) : COLOR
{
    float4 tile = tex2D(surface, st.xy);
    // Entrances use the original texture at full brightness. The tunnel
    // receives added light on top of the original vertex lighting.
    float3 gain = lighting.w > 0 ? float3(1, 1, 1) : tint.rgb + lighting.rgb;
    return float4(lerp(fogColor.rgb, tile.rgb * gain, saturate(st.z)), tile.a * tint.a);
}
