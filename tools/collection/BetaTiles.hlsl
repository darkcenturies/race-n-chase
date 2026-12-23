sampler2D surface : register(s0);
float4 fogColor : register(c0);
float4 lighting : register(c12);
float4 main(float3 st : TEXCOORD0, float4 tint : COLOR0) : COLOR {
    float4 tile=tex2D(surface, st.xy);
    // Fullbright doors sample the original RGB at unit gain. Preserve alpha and fog.
    float3 lit = lighting.w > 0 ? tile.rgb : tile.rgb * (tint.rgb + lighting.rgb);
    return float4(lerp(fogColor.rgb,lit,saturate(st.z)),tile.a*tint.a);
}
