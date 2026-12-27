// Compile as ps_3_0 with the Windows SDK. See the collection README.
sampler2D screen : register(s0);
float4 correction : register(c12); // ambient warmth, fractional hour, overcast weight, daylight factor

float4 grade(float3 v)
{
    float y = dot(v, float3(.25, .65, .10));
    float chroma = max(v.r, max(v.g, v.b)) - min(v.r, min(v.g, v.b));
    float neutral = 1 - smoothstep(.08, .35, chroma);
    float hour = correction.y;
    float day = smoothstep(5.5, 7.5, hour) * (1 - smoothstep(18.9, 20.0, hour));
    float night = 1 - smoothstep(4.5, 6.1, hour) + smoothstep(20.8, 22.4, hour);

    // Lift shaded masonry without painting a blue layer over the whole scene.
    float fade = 1 - y;
    float lift = 1.22 * fade * fade * smoothstep(.035, .23, y);
    lift += .12 * smoothstep(.08, .20, y) * (1 - smoothstep(.23, .36, y));
    float colorWeight = smoothstep(.08, .58, chroma / max(.05, y));
    float3 light = v * (1 + lift * lerp(1, .05, colorWeight));
    float blue = smoothstep(.07, .32, v.b - v.r) * smoothstep(.28, .53, v.b);
    float3 sky = v * float3(.82, .804, .84);
    sky += float3(.235, .107, .145) * smoothstep(.80, .92, v.g);
    light = lerp(light, sky, blue);
    // Keep the existing warm light on colored objects near the horizon.
    float evening = smoothstep(16.1, 18.8, hour);
    float3 late = v * float3(.89, .985, 1.035);
    late += neutral * y * fade * float3(-.09, -.016, .065);
    late += max(0, v.r - v.b) * float3(-.12, -.014, .22);
    // Bring a little cyan back into deep blue without lifting gray walls.
    light.g += blue * max(0, v.b - v.g - .14) * .4;
    // Retain some fill on dark, neutral surfaces as the sky changes.
    late += v * (.43 * (1 - smoothstep(.29, .50, y)) * (1 - colorWeight));
    light = lerp(light, late, evening);
    float overcast = correction.z * neutral * smoothstep(.25, .92, y) * smoothstep(.27, .61, y);
    light += overcast * lerp(float3(-.145, -.008, .053), float3(-.05, .014, .04), evening);

    // Preserve orange skies and the warm side of neutral shadows at twilight.
    float3 dusk = v * float3(.98, .93, .912);
    float shade = (1 - smoothstep(.27, .53, y)) * neutral;
    dusk *= 1 - .22 * shade;
    dusk += y * fade * float3(.046, -.024, .044) * neutral;
    float orange = smoothstep(.08, .32, v.r - v.b) * smoothstep(.28, .58, v.r);
    float3 sunset = v * float3(.97, .92, .91);
    sunset.r -= .146 * smoothstep(.59, .98, v.r);
    dusk = lerp(dusk, sunset, orange);
    float ember = smoothstep(.05, .24, v.r - v.b) * (1 - smoothstep(.49, .73, v.r));
    dusk += float3(.125, .037, .0) * ember;

    // Keep colored lamps distinct. Neutral night surfaces no longer get
    // an additive cyan fill that turns black windows into blue panels.
    float3 dark = v * float3(1.23, 1.29, 1.30);
    float mask = neutral * (1 - smoothstep(.48, .81, y));
    dark += mask * y * (float3(-.045, -.025, .09) +
                        correction.x * float3(-.055, -.02, .19));
    float3 c = lerp(lerp(dusk, light, day), dark, night);

    // Lower the global neutral lift, keeping highlights distinct from asphalt.
    float quiet = 1 - smoothstep(.075, .205, chroma);
    float3 noon = (v - y) * .78 + y + (.036 + .10 * (y - .42)) * smoothstep(.025,.25,y);
    noon += float3(-.007,.0,.013) * smoothstep(.08,.30,y);
    noon += .139 * smoothstep(.47,.67,y) * (1-smoothstep(.72,.93,y));
    float3 sunsetGray = v * float3(.925,.889,1.006);
    float3 early = lerp(noon, late, evening);
    c = lerp(c, lerp(sunsetGray, early, day),
        quiet * (1 - smoothstep(20.8,21.5,hour)) * (1 - night) * smoothstep(.02,.23,y) * (1 - smoothstep(.75,.95,y)) * .90);
    // Broad S curve around the midtones. Ease the amber balance off deep
    // black and bright whites and preserve saturated vehicle and light colors.
    float luma = saturate(dot(c, float3(.25, .65, .10)));
    float mid = 4 * luma * (1 - luma);
    float contrast = (.12 + .19 * night) * (.55 + .45 * neutral);
    c *= 1 + contrast * (luma - .43) * (1 - luma) * 2;
    c += neutral * mid * lerp(float3(.013,.003,-.012), float3(.018,.004,-.012), night);
    // A soft shoulder preserves headroom for headlights and bright storefronts.
    float3 excess = max(0, c - .82);
    return float4(min(c, .82) + .18 * (1 - exp(-excess / .18)), 1);
}

float4 main(float2 uv : TEXCOORD0) : COLOR0
{
    return grade(tex2D(screen, uv).rgb);
}

// The second draw is depth tested at the far plane. Both draws sample the
// same ungraded scene so the first pass cannot feed back into this one.
float4 skyTop : register(c13);    // linear screen gradient endpoints in game RGB
float4 skyBottom : register(c14); // w components hold horizon and 2 / frame height
float4 cloud(float2 uv : TEXCOORD0, float2 pixel : VPOS) : COLOR0
{
    float3 v = tex2D(screen, uv).rgb;
    float height = (skyTop.w - pixel.y) * skyBottom.w;
    float3 bg = lerp(skyBottom.rgb, skyTop.rgb, saturate(height));
    float span = bg.b - bg.r;
    // A masked cloud blends blue sky towards neutral. Use the loss of that
    // blue separation as coverage instead of grading partly mixed texels.
    float cover = saturate(1 - (v.b - v.r) / max(.05, span));
    float weight = smoothstep(.12, .32, span) * smoothstep(.74, .94, bg.b)
        * smoothstep(.01, .09, cover) * smoothstep(.01, .08, v.r - bg.r)
        * smoothstep(.46, .65, v.b) * (1 - smoothstep(.84, .99, v.r));
    weight *= correction.w;
    clip(weight - .001);
    float3 white = float3(.852, .886, .945);
    float3 mixed = lerp(grade(bg).rgb, white, cover);
    return float4(lerp(grade(v).rgb, mixed, weight), 1);
}

// Data-driven variant of the pre-HUD filter. c12 holds interpolated
// contrast, saturation, cool balance and shadow lift, all in unit space.
float4 preset(float2 uv : TEXCOORD0) : COLOR0
{
    float3 v = tex2D(screen, uv).rgb;
    float y = dot(v, float3(.25, .65, .10));
    float chroma = max(v.r, max(v.g, v.b)) - min(v.r, min(v.g, v.b));
    float neutral = 1 - smoothstep(.08, .35, chroma);
    float mid = 4 * y * (1 - y);
    float shade = neutral * mid * (1 - smoothstep(.32, .82, y));
    float3 c = v + (v - y) * (correction.y - 1) * mid;
    c += (correction.x - 1) * (y - .42) * mid;
    c += shade * (correction.w + correction.z * float3(-.50, .09, .40));
    // Protect highly saturated signals, car paint and bright lamp cores.
    return float4(saturate(lerp(v, c, .30 + .70 * neutral)), 1);
}
