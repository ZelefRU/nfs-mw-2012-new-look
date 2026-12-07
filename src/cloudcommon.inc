// 2.2.0-dev.260: our clouds' common HLSL (out of sky.inc): put before NewLook.hlsl by the sun pass's compile (newlook.cpp
// ShCompileAll) and by NewLookCC.exe (nlcc.cpp): the shader cache's keys hash this text, keep it in one place
static const char* kCloudCommon = R"HLSL(
// ---- our clouds (sky.inc): shared by the sky draw and the sun pass's cloud shadows
cbuffer SkyCB : register(b11) { float4 SK0, SK1, SK2, SK3, SK4, SK5, SK6, SK7, SK8, SK9, SK10, SK11, SK12, SK13, SK14, SK15, SK16, SK17, SK18; };
// SK18 (2.2.0-dev.346, lightning.inc): x the clouds' flash now, yzw towards it
// SK17 (2.2.0-dev.199): xyz the sky's pole (the axis our sun's path turns round; 0: none: ~38 deg N, +z), w the hour angle
// (the game's clock, 15 deg an hour, 0 at midnight; SkyTurn off: 0)
// SK15 (2.2.0-dev.197): x the Milky Way (SkyMilkyWay), y the northern lights (SkyAurora), z their colours, w their motion
// SK16: x the northern lights from the north's horizon (0) to overhead (1); y (dev.198) the moon's glow, z its 22 deg ring,
// w the night sky turning with the hours (SkyTurn: the stars and the Milky Way round the pole with our sun)
// SK13.x (2.1.0, SkyKeepColour): the bright sky's colour kept through the game's tone mapping (main view only)
// SK12.x (1.89): how much of the sun a thick cloud deck lets through (SkyOvercastSun; 1: as before); w (1.98c): the
// game's own cloud layers (SkyGameLayers; 0 none)
// a thick deck (1.89): full cover (rain clouds: more), 0 under ~75%
float CloudDeck() { return saturate((SK0.y - 0.75) / 0.2) * (0.6 + 0.4 * SK4.z); }
// 1.98x: how much of the sun a thick deck takes, by the cover alone: a full cover (0.95) is a deck with rain clouds or
// without (CloudDeck's rain part let 26 % of the sun through an overcast at full cover: the walls lit as by it, the user);
// the light under it (its colour, its spread, the sun through it) by this, the clouds' own shape by CloudDeck
// 1.98aa: from 0.6 (was 0.75): the sun went from half to none between 0.85 and 0.95, its shadows there and then gone (the user)
float SunDeck() { return saturate((SK0.y - 0.6) / 0.35); }
// SK10 (1.29): our sun (SunPath): towards it (the light's direction); w: by day 1 (0: the game's key light: the moon)
Texture2D<float> tCloudShadow : register(t50);   // the cloud-shadow map (transmittance)
// SK0: game clouds more, cover, cloud brightness, time (s)      SK1: city glow colour, strength
// SK2: stars, wind, cloud size, on      SK3: camera, cloud shadows      SK4: cloud type, cirrus, rain, quality
// SK5: 1 / the sky target's size, the cloud pass is there, frame & 3
// SK6: the shadow map: origin x, z, ground height, texel (m; 0: none)
// SK7: history usable, this frame's pixel of 2x2 (x, y), 1 / the march target's width x 2; SK8.x: its aspect
// SK11.w (2.1.0, SkyCloudHalf): the march over 2 frames: half its pixels a frame (CloudOff), into half its width
Texture2D tCW : register(t47);   // weather: r coverage, g type, b cirrus, a fine
Texture3D tCS : register(t48);   // shape: r Perlin-Worley, gba Worley fbm octaves
Texture3D tCD : register(t49);   // detail: rgb Worley octaves
// SK14 (2.2.0-dev.166): x the clouds' reach (km; SkyCloudDist), y the layer's base (m), z its thickness (m); 0: as before
#define CL0 (SK14.y > 0 ? SK14.y : 1500.0)
#define CL1 (CL0 + (SK14.z > 0 ? SK14.z : 3500.0))
#define CLDIST (SK14.x > 0 ? SK14.x * 1000 : 90000.0)
// how much of the clouds at t (m along the view) is shown: all to 72 % of the reach, none at it (no edge on the horizon)
float CloudReach(float t) { return 1 - smoothstep(CLDIST * 0.72, CLDIST, t); }
static float CLD = 1;   // how much fine detail (1 near .. 0 far: a pixel there covers more than the detail; it would sparkle)
float Remap(float v, float l0, float h0, float l1, float h1) { return l1 + (v - l0) * (h1 - l1) / max(h0 - l0, 1e-4); }
float3 CloudWind() { return float3(SK13.y, 0, SK13.z); }   // (dev.55: carried by our wind's direction (weather.inc), its way so far)
// the weather where we are: coverage, type
float2 CloudWeather(float2 xz, SamplerState s)
{
    float4 w = tCW.SampleLevel(s, (xz + CloudWind().xz * 0.5) / (22000 * SK2.z), 0);
    float cov = saturate(SK0.y * 1.35 - 0.2 + (w.r - 0.5) * 1.1);
    if (SK0.y >= 0.98) cov = 1;
    float type = saturate(SK4.x + (w.g - 0.5) * 0.5);
    return float2(cov, type);
}
// the height profile of a cloud type (0 stratus, 0.5 cumulus, 1 cumulonimbus) at h (0..1 of the layer)
float CloudHeight(float h, float type)
{
    float st = smoothstep(0.0, 0.03, h) * (1 - smoothstep(0.06, 0.14, h));
    float cu = smoothstep(0.0, 0.04, h) * (1 - smoothstep(0.25, 0.55, h));
    float cb = smoothstep(0.0, 0.08, h) * (1 - smoothstep(0.6, 0.95, h));
    return type < 0.5 ? lerp(st, cu, type * 2) : lerp(cu, cb, type * 2 - 1);
}
// density (0..1); cheap: without the detail erosion
float CloudDensity(float3 P, bool cheap, SamplerState s)
{
    float h = (P.y - CL0) / (CL1 - CL0);
    if (h <= 0 || h >= 1) return 0;
    float2 wt = CloudWeather(P.xz, s);
    if (wt.x <= 0.001) return 0;
    float grad = CloudHeight(h / (0.35 + 0.65 * wt.x), wt.y);   // tall where the cover is dense, low little ones where thin
    if (grad <= 0.001) return 0;
    float3 q = (P + CloudWind()) / (2400 * SK2.z);
    float4 n = tCS.SampleLevel(s, q, 0);
    float wf = n.g * 0.625 + n.b * 0.25 + n.a * 0.125;
    float shape = saturate(Remap(n.r, wf - 1, 1, 0, 1)) * grad;
    float c = saturate(Remap(shape, 1 - wt.x, 1, 0, 1)) * wt.x;
    if (cheap || c <= 0 || CLD <= 0.01) return c * 5;
    float3 sw = (n.gba - 0.5) * 140 * (1 - h);   // swirl: the detail pushed about by the shape noise (curl-like)
    float3 dn = tCD.SampleLevel(s, (P + sw + CloudWind() * 1.6) / (330 * SK2.z), 0).rgb;
    float df = dn.r * 0.625 + dn.g * 0.25 + dn.b * 0.125;
    float mod = lerp(df, 1 - df, saturate(h * 8));   // wispy at the bottom, billowy higher up
    return saturate(Remap(c, mod * 0.38 * CLD, 1, 0, 1)) * 5;   // x 5: the density after the cuts is small
}
// how much of the key light our clouds let through at a ground point
float CloudShadowCalc(float3 world, float3 toSun, SamplerState s)
{
    if (SK3.w <= 0 || SK0.y <= 0 || toSun.y < 0.03) return 1;
    float od = 0;
    [unroll] for (int k = 0; k < 4; ++k) {
        float y = lerp(CL0 + 150, CL0 + min(2200, (CL1 - CL0) * 0.63), (k + 0.5) / 4);
        od += CloudDensity(world + toSun * ((y - world.y) / toSun.y), true, s);
    }
    float t = exp(-od * 0.7 * (1 + SK4.z));
    return lerp(1, t, SK3.w);
}
// the sun pass: from the map (where the ray to the light from this point meets the map's ground height)
float CloudShadow(float3 world, float3 toSun, SamplerState s)
{
    if (SK3.w <= 0 || SK0.y <= 0 || toSun.y < 0.03 || SK6.w <= 0) return 1;
    float2 g = world.xz + toSun.xz * ((SK6.z - world.y) / toSun.y);
    float2 uv = (g - SK6.xy) / (SK6.w * 256);
    if (any(uv < 0.01) || any(uv > 0.99)) return 1;
    return tCloudShadow.SampleLevel(s, uv, 0);
}
)HLSL";
