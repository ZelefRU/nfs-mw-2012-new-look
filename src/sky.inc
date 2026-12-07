// ---------------------------------------------------------------- the sky
// The game's sky (NewLook_sky.txt, shader "BaseCloudSampler..4 | BaseCloudColour", drawn first in the lighting run as
// a dome, 1080 vertices): sky = the key light's glow (pow(dot(v, KeyLightDir), SunColour.w) x SunColour) + a height
// gradient (GradientTextureA / B at v4.z, mixed by v4.w) x BaseCloudColour.w; then 4 cloud layers (256x64 strips at
// v2.xy, v2.zw, v3.xy, v3.zw): each over it by saturate((alpha - CloudParamsPS[i]) x CloudParamsPS2.y), coloured
// texture x BaseCloudColour.rgb. At night the game sets the thresholds to 0.455, 1, 1, 1 (3 layers off) and the
// cloud colour to ~0.02: a bare sky.
// v1 (TEXCOORD0) is the dome vertex in the dome's own space (its VS: o1.xyz = POSITION). The dome's world matrix
// (VS gObjectCB cb1[11..14]) is a uniform scale (400) at the camera: normalize(v1) is the view direction. Each frame
// the VS constants cb1[7..14] (viewProjection rows, world rows) are copied on the GPU into a buffer (no CPU wait): the
// cloud pass gets this frame's camera (world row 3) and last frame's viewProjection (to reproject its history).
// Cost: the march runs at an eighth of the size (one quarter-size pixel of each 2x2 a frame, in turn: the viewport is
// shifted by the pixel's place), a resolve pass builds the quarter-size picture from it and the last one
// (reprojected); (a branch per pixel would not help: the GPU runs pixels in groups of 32). The sun pass reads a
// 256^2 cloud-shadow map around the camera made once a frame.
//
// Ours (in its place, the same inputs): the game's sky and layers, the city's glow at the horizon, faint stars, and
// clouds after "The Real-Time Volumetric Cloudscapes of Horizon Zero Dawn" (A. Schneider, SIGGRAPH 2015 / Nubis 2017):
// - a weather map over the world (2D, tiling): coverage, cloud type, cirrus;
// - per type a height profile in the cloud layer (1500..5000 m): stratus low and flat, cumulus flat-bottomed and
//   round, cumulonimbus tall;
// - shape: a Perlin-Worley 3D noise remapped by Worley fbm, cut by the coverage (remap(shape, 1 - cov, 1, 0, 1) x cov),
//   its edges eroded by a finer Worley fbm (wispy at the bottom, billowy at the top);
// - light: Beer's law over 5 samples toward the key light, the "powder" darkening of thick parts, a two-lobe
//   Henyey-Greenstein phase (silver lining toward the sun), the sky above / the ground (the city at night) below;
//   rain clouds absorb more (dark bellies);
// - a thin cirrus layer at 8 km (stretched fibres);
// - the march: big steps through empty air, small ones in cloud (back one step on entry), jittered each frame.
// The same coverage and shape shade the ground in the sun pass (CloudShadow): moving shadows, overcast days.
// Noises are made at start (tiling): weather 512^2 RGBA, shape 64^3 RGBA, detail 32^3 RGBA.

#include "cloudcommon.inc"   // (2.2.0-dev.260: its own file: NewLookCC.exe (nlcc.cpp) compiles with it too)

static const char* kSkyMain = R"HLSL(
#ifdef SKY_SEC   // 1.98l: the game's sky shader with a second cloud layer: its SunColour one further on
cbuffer gObjectCB : register(b1) { float4 BaseCloudColour, CloudParamsPS, CloudParamsPS2, KeyLightDir, SecondaryCloudColour, SunColour; };
#else
cbuffer gObjectCB : register(b1) { float4 BaseCloudColour, CloudParamsPS, CloudParamsPS2, KeyLightDir, SunColour; };
#endif
Texture2D t0 : register(t0); Texture2D t1 : register(t1); Texture2D t2 : register(t2); Texture2D t3 : register(t3);
Texture1D tGA : register(t5); Texture1D tGB : register(t6);
Texture2D tClouds : register(t10);   // the cloud pass (a quarter of the size): rgb light, a transmittance
Buffer<float4> tVP : register(t11);   // this frame: viewProjection rows 0..3, the dome's world rows 4..7 (7: the camera)
Buffer<float4> tVPPrev : register(t12);   // the last frame's
Texture2D tHist : register(t13);      // the cloud pass's last result
Texture2D tMarch : register(t14);     // this frame's march (an eighth of the size)
Texture2D<float> tSceneDepth : register(t15);   // the game's depth (this frame's scene is drawn before the sky)
Texture2D tSkyExpo : register(t120);   // 2.1.0: the game's exposure (its 1x1 tone-mapping texture's w; g_expoTex)
TextureCube tSkyProbe : register(t16);   // 1.98m: our sky all around with our clouds (the sky probe): the game's reflections'
SamplerState sP : register(s9);
SamplerState s0 : register(s0); SamplerState s1 : register(s1); SamplerState s2 : register(s2); SamplerState s3 : register(s3);
SamplerState s5 : register(s5); SamplerState s6 : register(s6); SamplerState sW : register(s7); SamplerState sL : register(s8);
struct PSIn { float4 pos : SV_Position; float4 t0 : TEXCOORD0; float4 t1 : TEXCOORD1; float4 t2 : TEXCOORD2; float4 t3 : TEXCOORD3; };

float Lum(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }
float Hash(float2 p) { p = frac(p * float2(123.34, 456.21)); p += dot(p, p + 45.32); return frac(p.x * p.y); }
float HG(float c, float g) { float g2 = g * g; return (1 - g2) / pow(max(1 + g2 - 2 * g * c, 1e-4), 1.5); }   // x 4 pi

struct SkyIn { float3 d, L, grad, city, sunC, ambTop, ambBot; float day, night, cosT, phase; };
// the sky's sun (its glow, the clouds' light): the game's (KeyLightDir); by day with our sun on, ours (1.30: where it is,
// from the horizon up: the game's own never comes below ~28 deg)
float3 SkyKeyDir()
{
    float3 g = normalize(KeyLightDir.xyz);
    if (SK10.w <= 0) return g;
    return normalize(lerp(g, normalize(SK10.xyz), SK10.w));
}
SkyIn Setup(PSIn i)
{
    SkyIn s;
    s.d = normalize(i.t0.xyz);   // the dome: a sphere around the camera
    s.L = SkyKeyDir();
    s.grad = tGA.Sample(s5, i.t3.z).rgb * i.t3.w + tGB.Sample(s6, i.t3.z).rgb * (1 - i.t3.w);
    s.day = saturate((Lum(SunColour.rgb) - 0.03) / 0.3);   // the key light: the sun by day, the moon at night
    // 1.34: our night (SK9.y: our sun under the horizon, 0..1 by 8 deg): the game's sky (its twilight lasts ~3 h of our
    // clock past its sun) darker and cooler, no sun on the clouds; the city's glow and the stars come
    float on = SK9.y;
    s.grad = lerp(s.grad, Lum(s.grad) * float3(0.55, 0.65, 1.0) * 0.22, on);
    // 1.98s / 1.98t: under a thick deck (overcast, storm) the sky's colour (and the clouds' light from it) the deck's: the
    // game's gradient (its sky VS: by |height| from the horizon (0) up, toward the sun (A) / away (B)) is a clear sky's,
    // a sunset's pink and its bright horizon whatever the cover; its mean over the whole dome instead, grey
    float dkG = SunDeck();
    if (dkG > 0) {
        float3 ga = 0;
        [unroll] for (int gk = 0; gk < 5; ++gk) ga += tGA.SampleLevel(s5, 0.1 + 0.2 * gk, 0).rgb + tGB.SampleLevel(s6, 0.1 + 0.2 * gk, 0).rgb;
        ga *= 0.1;
        ga = lerp(ga, Lum(ga) * float3(0.55, 0.65, 1.0) * 0.22, on);
        s.grad = lerp(s.grad, Lum(ga) * float3(0.92, 0.95, 1.0), dkG * 0.9);
    }
    s.day = min(s.day, 1 - on);
    s.night = 1 - s.day;
    s.city = SK1.rgb * SK1.w * s.night;
    s.cosT = dot(s.d, s.L);
    s.phase = lerp(HG(s.cosT, 0.75), HG(s.cosT, -0.25), 0.35) * 0.55 + 0.25;
    s.sunC = SunColour.rgb * (0.9 * s.day + 0.25 * s.night) * (1 - 0.9 * on);   // the moon: a little (our night: none of the game's twilight sun)
    float rain = SK4.z;
    s.ambTop = s.grad * BaseCloudColour.w * 1.1 * (1 - rain * 0.35) + s.city * 0.3;
    s.ambBot = s.grad * BaseCloudColour.w * 0.5 * (1 - rain * 0.6) + s.city * 1.4;
    return s;
}

// ---- the cloud pass: cirrus + the volumetric clouds, out: light (rgb), transmittance (a)
// 2.1.0 (SkyCloudHalf): which march pixel of each pair along a row is marched this frame (by the pair of rows: a 2x2
// quad moves alike; by the frame: the other one next)
int CloudOff(int y) { return ((y >> 1) + (int)SK5.w) & 1; }
float4 clouds(PSIn i) : SV_Target
{
    // 2.1.0 (SkyCloudHalf, SK11.w): drawn into half the march's width: each texel the left or the right march pixel of
    // its pair (CloudOff), the dome point moved there along its derivatives (a texel is 2 march pixels wide)
    float3 dx0 = ddx(i.t0.xyz);
    float2 mpos = floor(i.pos.xy);
    if (SK11.w > 0.5) {
        int off = CloudOff(int(mpos.y));
        i.t0.xyz += dx0 * ((off - 0.5) * 0.5);
        mpos.x = mpos.x * 2 + off;
    }
    // this frame's quarter-size pixel of the 2x2: a quarter of a march pixel off its centre (the viewport cannot move
    // by a fraction at feature level 10): the dome point moved along its screen derivatives
    float2 sh = SK7.yz * 0.5 - 0.25;
    i.t0.xyz += ddx(i.t0.xyz) * sh.x + ddy(i.t0.xyz) * sh.y;
    // all of this cloud pixel behind the city (the sky has depth 1): nothing to march
    if (SK9.x > 0.5) {
        float2 c = (mpos * 2 + SK7.yz + 0.5) * SK8.zw, e = SK8.zw * 0.45;
        float z = max(max(tSceneDepth.SampleLevel(sP, c + float2(-e.x, -e.y), 0), tSceneDepth.SampleLevel(sP, c + float2(e.x, -e.y), 0)),
                      max(tSceneDepth.SampleLevel(sP, c + float2(-e.x, e.y), 0), tSceneDepth.SampleLevel(sP, c + float2(e.x, e.y), 0)));
        z = max(z, tSceneDepth.SampleLevel(sP, c, 0));
        // 1.98c: and nothing of the sky within 3 quarter-size pixels round it: the sky's upsampling reaches 2 out; a hidden
        // one next to the sky was read there as no cloud (the clear sky behind showed: a bright outline round the city
        // against a storm sky, the user)
        float3 r = float3(SK8.zw * 3, 0);
        [unroll] for (int q = 0; q < 8; ++q) {
            float2 o = float2(q == 0 || q == 3 || q == 5 ? -1 : q == 1 || q == 6 ? 0 : 1, q < 3 ? -1 : q < 5 ? 0 : 1);
            z = max(z, tSceneDepth.SampleLevel(sP, c + o * r.xy, 0));
        }
        if (z < 0.99999) return float4(0, 0, 0, 1.0009765625);   // (1.96o: marked as hidden for the resolve)
    }
    SkyIn s = Setup(i);
    float3 d = s.d, L = s.L, cam = tVP.Load(7).xyz;   // the camera now (the dome's centre)
    float el = d.y;
    float3 col = 0;
    float Tall = 1;
    float jit = frac(Hash((mpos * 2 + SK7.yz) * 0.913 + 7.1) + SK8.y * 0.618034);   // a new start each visit (averaged by the resolve)
    // cirrus: a thin layer at 8 km, fibres along the wind
    if (SK4.y > 0 && el > 0.01) {
        float t = (8000 - cam.y) / el;
        float2 p = cam.xz + d.xz * t + CloudWind().xz * 2;
        float2 u = float2(p.x * 0.8 + p.y * 0.6, -p.x * 0.6 + p.y * 0.8) / (14000 * SK2.z);
        float n = tCW.SampleLevel(sW, u * float2(0.35, 2.2), 0).b * 0.85 + tCW.SampleLevel(sW, u * float2(0.9, 4), 0).a * 0.15;
        float a = saturate((n - 0.62 + SK4.y * 0.35) * 3) * SK4.y * smoothstep(0.01, 0.12, el) * exp(-t / 90000) * 0.75;
        col = (s.sunC * (0.35 + s.phase * 0.5) + s.ambTop * 1.2) * a;
        Tall = 1 - a;
    }
    // the volumetric clouds (in front of the cirrus)
    float fadeF = 0;   // (1.98s: how much of them the march shows here)
    if (SK0.y > 0 && el > 0.003 && cam.y < CL0 && (CL0 - cam.y) / el < CLDIST) {   // (dev.166: none past the reach)
        float t0 = (CL0 - cam.y) / el, t1 = min(min((CL1 - cam.y) / el, t0 + 30000), CLDIST);
        CLD = saturate(1.6 - t0 / 9000);   // full detail to ~5 km, none past ~14 km
        float q = SK4.w;
        float big = lerp(300, 150, q), small = lerp(80, 40, q);
        int maxIt = (int)lerp(72, 160, q);
        float deck = CloudDeck(), sunK = lerp(1, SK12.x, SunDeck());
        float sigma = 0.012 * (1 + SK4.z * 1.2) * (1 + 0.8 * deck * (1 - SK12.x));   // (1.89: a thick deck: denser)
        float t = t0 + big * jit;
        float T = 1;
        float3 vc = 0;
        int empty = 0;
        bool inCloud = false;
        // 2.2.0-dev.446 (the cloud rig, tools/cloudrig.py): where one cloud was seen through another's thin edge the march
        // ran out of steps there (light dots in the far cloud, any quality): on the edge the cheap shape says cloud, the
        // eroded density none, so each entry went a big step back, 7 empty small steps, out, in again: 46 % of the steps
        // empty ones, 20 % going back. Now never back past where it last went out (tOut), and the budget counts what a
        // step costs (bud: a lit one 1, a cheap big one 0.25, an empty one 0.35; at most 4 x maxIt steps)
        float tOut = t0, bud = 0;
        // 1.96f (SkyFast, SK12.y): far off the steps grow (x1 to 8 km, x4 at 32 km: a pixel there spans as much); fewer
        // samples toward the light; out at 2% left (was 1%). 1.96g: 1.96f's (now 2) changed the look (the user's A/B):
        // its big steps through the gaps missed thin clouds (grain, the bright veil by the sun gone) and its light
        // samples without the fine detail darkened them. 1: the gaps as before, inside a cloud the longer steps; 4 light
        // samples by day, 3 at night, all but the last with the detail (as before: all but the 2 furthest)
        int fastL = (int)(SK12.y + 0.5);
        int nl = fastL == 0 ? 5 : s.day > 0.5 ? 4 : fastL == 1 ? 3 : 2;
        int nDet = fastL == 0 ? 3 : fastL == 1 ? nl - 1 : 1;
        float tEnd = fastL ? 0.02 : 0.01;
        [loop] for (int k = 0; k < maxIt * 4 && bud < maxIt && t < t1; ++k) {
            float3 P = cam + d * t;
            float grow = fastL ? clamp(t / 8000, 1, 4) : 1, growE = fastL == 2 ? grow : 1;
            if (!inCloud) {
                if (CloudDensity(P, true, sW) > 0) { inCloud = true; bud += 0.25; t = max(t - big * growE, tOut); empty = 0; continue; }   // back one step
                t += big * growE; bud += 0.25;
                continue;
            }
            float den = CloudDensity(P, false, sW);
            if (den > 0.003) {
                empty = 0; bud += 1;
                // toward the key light: 5 samples, further and further (to 1 km)
                float od = 0, seg = 0;
                [loop] for (int j = 1; j <= nl; ++j) {
                    float f = (float)j / nl, dist = 1000 * f * f;
                    od += CloudDensity(P + L * dist, j > nDet, sW) * (dist - seg);
                    seg = dist;
                }
                od *= sigma;
                // light scattered many times: octaves, each weaker, reaching deeper, less forward (a = b = c = 0.5)
                float ms = 0, aa = 1, bb = 1, cc = 1;
                [unroll] for (int o = 0; o < 3; ++o) {
                    ms += aa * exp(-od * bb) * lerp(lerp(lerp(HG(s.cosT, 0.75 * cc), HG(s.cosT, -0.25 * cc), 0.35) * 0.55 + 0.25, 1, 1 - cc), 1, deck * 0.85);
                    aa *= 0.5; bb *= 0.5; cc *= 0.5;
                }
                float powder = 1 - exp(-den * small * sigma * 2.5);
                float pw = lerp(1, powder, saturate(0.8 - s.cosT * 0.6));    // dark edges of thick parts, not against the sun
                // the sky's light: less inside and under a lot of cloud (one look up)
                // (1.98b: not at night (SK9.y, our night): the sky's light there is the city's faint glow)
                float ambV = 0.8;
                if (SK9.y < 0.8) { float up = CloudDensity(P + float3(0, 280, 0), true, sW); ambV = exp(-up * 280 * sigma * 0.5); }
                float h = saturate((P.y - CL0) / (CL1 - CL0) * 3);
                // (1.89: under a thick deck the sun's light is spread (no bright patch round it) and weaker: SkyOvercastSun)
                // 2.2.0-dev.496: a thin part's sky light as bright as the sky behind it (its ambient was x SK0.z, the cloud
                // brightness: a small thin cloud in shade went 1/4 of the sky behind it: a dark smudge like dirt by day, the
                // user); dense parts as before (by powder: thin 0 .. dense 1). Rig: dark wisps 2.8 -> 1.2 %, sunset ~same
                float3 Li = s.sunC * ms * pw * 2.2 * sunK + lerp(s.ambBot, s.ambTop, h) * (0.6 + 0.4 * ambV) * lerp(clamp(1 / max(SK0.z, 0.01), 1, 4), 1, powder);
                float a = (1 - exp(-sigma * den * small * grow)) * CloudReach(t);   // (dev.166: thinner toward the reach)
                vc += T * a * Li;
                T *= 1 - a;
                if (T < tEnd) break;
            } else if (bud += 0.35, ++empty > 6) { inCloud = false; tOut = t + small * grow; }   // out of it: big steps again
            t += small * grow;
        }
        float fade = exp(-t0 / 60000) * smoothstep(0.003, 0.05, el);
        T = lerp(1, T, fade);
        col = col * T + vc * fade;
        Tall *= T;
        fadeF = fade * CloudReach(t0);   // (dev.166: past the reach a thick deck's grey, below)
    }
    // 1.98s: under a thick deck what the march leaves out (faded past ~60 km and toward the horizon, none under 3 deg
    // and below it) is the deck too, far off: its grey, not the game's sky through it (in a storm the map's edge glowed
    // as at sunset and lit the city, the user)
    float dk = SunDeck();
    if (dk > 0 && SK0.y > 0) {
        float lost = (1 - fadeF) * dk;
        float3 deckC = s.ambBot * 0.65 + s.ambTop * 0.05 + s.sunC * lerp(1, SK12.x, dk) * 0.3;   // (1.98t: as its base seen from below: was brighter)
        col += Tall * lost * deckC;
        Tall *= 1 - lost;
    }
    return float4(col * SK0.z, Tall);
}

)HLSL"   // (2.1.0: three pieces: MSVC's limit on one literal)
R"HLSL(
// ---- the resolve (quarter size): this pixel's turn -> the march; else the last picture where this direction was
// Catmull-Rom from 9 bilinear taps (sharp: resampling the history every frame must not blur it)
float4 SampleCR(Texture2D t, float2 uv)
{
    float2 size;
    t.GetDimensions(size.x, size.y);
    float2 sp = uv * size, t1 = floor(sp - 0.5) + 0.5, f = sp - t1;
    float2 w0 = f * (-0.5 + f * (1 - 0.5 * f)), w1 = 1 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
    float2 w12 = w1 + w2, t12 = (t1 + w2 / w12) / size, t0 = (t1 - 1) / size, t3 = (t1 + 2) / size;
    float4 r = 0;
    r += t.SampleLevel(sL, float2(t0.x, t0.y), 0) * w0.x * w0.y + t.SampleLevel(sL, float2(t12.x, t0.y), 0) * w12.x * w0.y + t.SampleLevel(sL, float2(t3.x, t0.y), 0) * w3.x * w0.y;
    r += t.SampleLevel(sL, float2(t0.x, t12.y), 0) * w0.x * w12.y + t.SampleLevel(sL, float2(t12.x, t12.y), 0) * w12.x * w12.y + t.SampleLevel(sL, float2(t3.x, t12.y), 0) * w3.x * w12.y;
    r += t.SampleLevel(sL, float2(t0.x, t3.y), 0) * w0.x * w3.y + t.SampleLevel(sL, float2(t12.x, t3.y), 0) * w12.x * w3.y + t.SampleLevel(sL, float2(t3.x, t3.y), 0) * w3.x * w3.y;
    // 2.2.0-dev.439: held within the 4 nearest texels (anti-ringing): Catmull-Rom's negative lobes overshoot at a cloud's
    // sharp, grainy edge, and the history is resampled so every frame: the over / undershoot fed back into itself and
    // stayed as islands of dark and light dots on the edges (any quality, any SkyFast; the user)
    int2 ib = int2(floor(sp - 0.5)), im = int2(size) - 1;
    float4 n0 = t.Load(int3(clamp(ib, 0, im), 0)), n1 = t.Load(int3(clamp(ib + int2(1, 0), 0, im), 0));
    float4 n2 = t.Load(int3(clamp(ib + int2(0, 1), 0, im), 0)), n3 = t.Load(int3(clamp(ib + int2(1, 1), 0, im), 0));
    r = clamp(r, min(min(n0, n1), min(n2, n3)), max(max(n0, n1), max(n2, n3)));
    return max(r, 0);
}

// the resolve (quarter size): the last picture where this direction was (sharp), held within what this frame's march
// shows around (no ghosts, no flicker), and this pixel's own new march mixed in on its turn
// 2.1.0 (SkyCloudHalf): half the march a frame (tMarch: half as wide, CloudOff). This frame's marched pixels round
// it (4 x 2) by a tent (2 apart along a row: radius 2) give the picture; the last one where this direction was (as
// below) half of it, held within those pixels' range. Next to the city (a hidden march pixel round it): this frame's
// alone (1.98j: the history smeared the buildings' edges up into the clouds).
float4 resolveHalf(PSIn i)
{
    float2 pm = i.pos.xy * 0.5 - 0.5;   // in march pixels (their centres on whole numbers)
    int2 b0 = int2(floor(pm));
    uint nw, nh;
    tMarch.GetDimensions(nw, nh);
    int2 mx = int2(nw, nh) - 1;
    float4 acc = 0, lo = 9e9, hi = -9e9;
    float ws = 0;
    bool city = false, open = false;
    [unroll] for (int y = 0; y < 2; ++y) [unroll] for (int x = -1; x <= 2; ++x) {
        int2 m = b0 + int2(x, y);
        if ((m.x & 1) != CloudOff(m.y)) continue;
        float4 v = tMarch.Load(int3(clamp(int2(m.x >> 1, m.y), 0, mx), 0));
        float w = saturate(1 - abs(m.x - pm.x) * 0.5) * saturate(1 - abs(m.y - pm.y)) + 1e-4;
        if (v.a > 1.0005) { city = true; continue; }
        open = true;
        acc += v * w; ws += w;
        lo = min(lo, v); hi = max(hi, v);
    }
    if (!open) return float4(0, 0, 0, 1);   // all behind the city
    float4 cur = acc / ws;
    cur.a = min(cur.a, 1); hi.a = min(hi.a, 1);
    if (SK7.x > 0.5 && !city) {
        float3 d = normalize(i.t0.xyz);
        float3 cp = tVPPrev.Load(7).xyz;
        float dc = d.y > 0.003 && cp.y < CL0 ? clamp((CL0 - cp.y) / d.y, 400, min(30000, CLDIST)) : 400;
        float3 P = cp + d * dc;
        float4 c = P.x * tVPPrev.Load(0) + P.y * tVPPrev.Load(1) + P.z * tVPPrev.Load(2) + tVPPrev.Load(3);
        float2 uv = float2(c.x / c.w * 0.5 + 0.5, 0.5 - c.y / c.w * 0.5);
        if (c.w > 0 && all(uv > 0.002) && all(uv < 0.998)) {
            float4 h = SampleCR(tHist, uv);
            float4 pad = (hi - lo) * 0.1 + float4(0.002, 0.002, 0.002, 0.01);
            return lerp(cur, clamp(h, lo - pad, hi + pad), 0.5);
        }
    }
    return cur;
}
float4 resolve(PSIn i) : SV_Target
{
    if (SK11.w > 0.5) return resolveHalf(i);   // (2.1.0)
    int2 ip = int2(i.pos.xy), mp = ip >> 1;
    bool mine = all((ip & 1) == int2(SK7.yz));
    float4 m = tMarch.Load(int3(mp, 0));
    float4 lo = m, hi = m;
    float4 mB = 0;
    float wB = 0;
    [unroll] for (int y = -1; y <= 1; ++y) [unroll] for (int x = -1; x <= 1; ++x) {
        float4 n = tMarch.Load(int3(mp + int2(x, y), 0));
        lo = min(lo, n); hi = max(hi, n);
        float wn = (x == 0 ? 2 : 1) * (y == 0 ? 2 : 1) * (n.a > 1.0005 ? 0 : 1);
        mB += n * wn; wB += wn;
    }
    // 2.2.0-dev.440: an outlier (a march pixel far off its neighbours' mean, not a smooth edge): where one cloud is seen
    // through a gap in another, the big empty steps (jittered) hit a far cloud's thin edge one visit and miss it the
    // next: grain that the 4-frame turn x 0.25 could not average (the user). Such a pixel is eased toward the 3x3 mean
    // and goes into the history at a smaller share; a gradient (the pixel near the mean) as before
    float nz = 0;
    if (wB > 0) {
        mB /= wB;
        float dv = abs(m.a - mB.a) / (min(hi.a, 1) - lo.a + 0.03) + Lum(abs(m.rgb - mB.rgb)) / (Lum(hi.rgb - lo.rgb) + 0.002);
        nz = saturate(dv * 1.5 - 0.35);
        if (m.a <= 1.0005) m = lerp(m, mB, nz * 0.7);
    }
    // 1.96o: all of the march round it behind the city (its mark): no sky drawn anywhere near, nothing to reproject (the
    // history it leaves is clamped to the march's neighbourhood when the sky shows there again, as before)
    if (lo.a > 1.0005) return float4(0, 0, 0, 1);
    hi.a = min(hi.a, 1); m.a = min(m.a, 1);
    float4 cur = mine ? m : tMarch.SampleLevel(sL, (i.pos.xy - SK7.yz + 0.5) * SK7.w * float2(1, SK8.x), 0);
    cur.a = min(cur.a, 1);
    float3 d = normalize(i.t0.xyz);
    if (SK7.x > 0.5) {
        // 1.96i: reprojected at the clouds' base along this direction (was 400 m for all: overhead the clouds are 1.5 km
        // up, their history slid as the camera moved and was thrown away: noise straight above)
        float3 cp = tVPPrev.Load(7).xyz;
        float dc = d.y > 0.003 && cp.y < CL0 ? clamp((CL0 - cp.y) / d.y, 400, min(30000, CLDIST)) : 400;
        float3 P = cp + d * dc;
        float4 c = P.x * tVPPrev.Load(0) + P.y * tVPPrev.Load(1) + P.z * tVPPrev.Load(2) + tVPPrev.Load(3);
        float2 uv = float2(c.x / c.w * 0.5 + 0.5, 0.5 - c.y / c.w * 0.5);
        if (c.w > 0 && all(uv > 0.002) && all(uv < 0.998)) {
            float4 h = SampleCR(tHist, uv);
            float4 pad = (hi - lo) * 0.25 + float4(0.002, 0.002, 0.002, 0.02);
            h = clamp(h, lo - pad, hi + pad);
            return mine ? lerp(h, m, lerp(0.25, 0.1, nz)) : h;   // (1.96i: 0.35: the march's grain overhead showed; dev.440: outliers 0.1)
        }
    }
    return cur;   // nothing to reproject: this frame's
}

// ---- the cloud-shadow map (256^2 around the camera): transmittance of the key light at the map's ground height
float shadowmap(PSIn i) : SV_Target
{
    float3 L = SK10.w > 0 ? normalize(lerp(normalize(KeyLightDir.xyz), SK10.xyz, SK10.w)) : normalize(KeyLightDir.xyz);   // (our sun: its light's direction)
    float2 g = SK6.xy + i.pos.xy * SK6.w;
    return CloudShadowCalc(float3(g.x, SK6.z, g.y), L, sW);
}

)HLSL"   // (1.98k: two pieces: MSVC's limit on one literal)
R"HLSL(
// ---- the sky draw
// 1.98c: the game's sky into the water's sky cube (128^2, cubeSkyReflectionSampler) is a variant writing sqrt(sky / 4)
// (the river decodes x^2 x 4); ours wrote it as it is: squared in the water (too contrasty, too saturated, the user)
#ifdef SKY_SQRT
#define SKY_OUT(c) float4(sqrt(max(c, 0) * 0.25), 1)
#else
#define SKY_OUT(c) float4(c, 1)
#endif
// 2.1.0 (SkyKeepColour, SK13.x): the game's tone mapping is 1 - exp(-c w) per channel: a bright sky's channels all run
// up to 1 (a dawn's peach-pink went white). Here the sky is set so that after it the brightest channel is as before
// and the others keep their share of it (the colour's ratios), blended by SK13.x; the dim sky is as it was.
// 2.2.0-dev.313 (SkyHighlight, SK14.w): a hazy / dawn sky ran to white (its brightest channel past ~0.95 shown) while
// the puddles showed it x their Fresnel (~0.2 .. 0.4: still on the curve's straight part, rich). The brightest
// channel's shown value t = 1 - exp(-m) is eased under a shoulder from 0.6 cap up to cap = 1 - 0.25 SK14.w; the
// colour is scaled as one (its hue kept). Main view only: the probe (the reflections) as it was.
float3 SkyKeepHue(float3 c)
{
    if (SK13.x <= 0 && SK14.w <= 0) return c;
    float w = tSkyExpo.Load(int3(0, 0, 0)).w;
    if (!(w > 1e-4 && w < 1e4)) return c;
    float3 e = max(c * w, 0);
    float m = max(e.r, max(e.g, e.b));
    if (m < 1e-4) return c;
    if (SK14.w > 0) {
        float cap = 1 - 0.25 * saturate(SK14.w), a = cap * 0.6, t = 1 - exp(-m);
        if (t > a) {
            float t2 = a + (cap - a) * (1 - exp(-(t - a) / (cap - a)));
            float m2 = -log(1 - t2);
            e *= m2 / m; m = m2;
        }
    }
    float3 d = lerp(1 - exp(-e), e * ((1 - exp(-m)) / m), saturate(SK13.x));
    return -log(1 - min(d, 0.9999)) / w;
}
// ---- 2.2.0-dev.197: the Milky Way and the northern lights (our own, no texture: value noise from Hash)
float NzH1(float x) { return frac(sin(x * 127.1) * 43758.5453); }
float Nz1(float x) { float i = floor(x), f = frac(x); f = f * f * (3 - 2 * f); return lerp(NzH1(i), NzH1(i + 1), f); }
float NzH3(float3 p) { p = frac(p * 0.1031); p += dot(p, p.yzx + 33.33); return frac((p.x + p.y) * p.z); }
float Nz3(float3 p)
{
    float3 i = floor(p), f = frac(p); f = f * f * (3 - 2 * f);
    float a = lerp(NzH3(i), NzH3(i + float3(1, 0, 0)), f.x), b = lerp(NzH3(i + float3(0, 1, 0)), NzH3(i + float3(1, 1, 0)), f.x);
    float c = lerp(NzH3(i + float3(0, 0, 1)), NzH3(i + float3(1, 0, 1)), f.x), e = lerp(NzH3(i + float3(0, 1, 1)), NzH3(i + 1), f.x);
    return lerp(lerp(a, b, f.y), lerp(c, e, f.y), f.z);
}
float Fbm3(float3 p) { float v = 0, a = 0.5; [unroll] for (int o = 0; o < 4; ++o) { v += a * Nz3(p); p = p * 2.03 + 17.1; a *= 0.5; } return v / 0.9375; }
// the band: fixed in the sky (north +z), its bright core low in the south-west, across the zenith to the north-east;
// out: its glow (rgb) and how much of it is here (a: more of the old stars there)
// 2.2.0-dev.198 / dev.199 (SkyTurn): a direction in the stars' frame: the sky turning round its pole by the game's clock
// (dev.198 took the angle from our sun's place seen round a pole of its own: our sun's path turns round another axis: the
// stars ran, then stood still, the user). dev.199: the pole is our sun's path's axis (SK17.xyz, the CPU's), the angle the
// hour (SK17.w): the stars rise and set with the sun, 15 deg an hour. z out = towards the pole
float3 SkyPole() { return dot(SK17.xyz, SK17.xyz) > 0.5 ? normalize(SK17.xyz) : float3(0, 0.6131, 0.7900); }
void PoleBasis(out float3 b1, out float3 b2, out float3 N)
{
    N = SkyPole();
    b1 = normalize(abs(N.y) < 0.99 ? cross(float3(0, 1, 0), N) : float3(1, 0, 0));
    b2 = cross(N, b1);
}
float3 StarFrame(float3 d)
{
    float3 b1, b2, N; PoleBasis(b1, b2, N);
    float3 q = float3(dot(d, b1), dot(d, b2), dot(d, N));
    float c = cos(SK17.w), sn = sin(SK17.w);
    return float3(q.x * c + q.y * sn, -q.x * sn + q.y * c, q.z);
}
// the same turned back into the world's axes (at midnight: as without the turn)
float3 StarDir(float3 d)
{
    float3 b1, b2, N; PoleBasis(b1, b2, N);
    float3 q = StarFrame(d);
    return q.x * b1 + q.y * b2 + q.z * N;
}
float4 MilkyWay(float3 d)
{
    const float3 C = normalize(float3(-0.30, 0.30, -0.90));   // the galaxy's centre (low, south-south-west)
    const float3 G = normalize(cross(C, normalize(float3(0.55, 0.70, 0.45))));   // the band's plane's normal
    float v = dot(d, G);                       // across the band (sin of the angle off it)
    if (abs(v) > 0.8) return 0;
    float core = exp(-(1 - dot(d, C)) * 2.6);  // brighter and wider towards the centre
    float sig = 0.085 + 0.13 * core;
    float nA = Fbm3(d * 7.0), nB = Fbm3(d * 23.0 + 5.3);
    float vv = v + (nA - 0.5) * 0.05;           // its edges ragged
    float band = exp(-vv * vv / (2 * sig * sig));
    // the dark rift (dust lanes) along it, off its middle, broken up
    float rv = v - 0.012 - (nA - 0.5) * 0.04;
    float rift = exp(-rv * rv / (2 * 0.022 * 0.022)) * smoothstep(0.35, 0.65, Fbm3(d * 11.0 + 2.7)) * (0.5 + 0.5 * core);
    float star = (0.45 + 0.9 * nB) * (0.55 + 0.9 * nA);   // star clouds: mottled
    float g = band * star * (0.25 + 0.75 * core) * (1 - 0.8 * rift) * smoothstep(0.8, 0.5, abs(v));   // (dev.198: no edge: was cut at 0.42, a straight side by the core)
    float3 col = lerp(float3(0.78, 0.84, 1.0), float3(1.0, 0.88, 0.70), core);
    return float4(col * g, band);
}
// the northern lights: curtains (sheets standing up, folded) 95 .. 255 km high, some hundreds of km north (+z); a view's
// hit on each worked out along the ground (a damped fixed point: the sheet's fold depends on where along it); bright
// lower edge, rays up along it drifting, slow pulses; colour by height
float3 AuroraCol(float hf, float x, float T)
{
    int m = (int)(SK15.z + 0.5);
    float3 green = float3(0.12, 1.0, 0.38), red = float3(1.0, 0.12, 0.30), violet = float3(0.62, 0.22, 1.0);
    if (m == 0) return green * (1 - 0.55 * hf) + red * 0.3 * smoothstep(0.5, 1, hf);
    if (m == 2) return red * 0.9 + green * 0.35 * (1 - smoothstep(0, 0.35, hf));
    if (m == 3) { float h = frac(x * 0.0012 + hf * 0.35 + T * 0.01); return saturate(abs(frac(h + float3(0, 2.0 / 3, 1.0 / 3)) * 6 - 3) - 1) * 0.85 + 0.15; }
    float3 c = lerp(violet, green, smoothstep(0.0, 0.10, hf));   // 1: a violet hem, green, red and violet up high
    return lerp(c, (red + violet) * 0.55, smoothstep(0.42, 1.0, hf));
}
float3 Aurora(float3 d, float el)
{
    // (dev.199: its north the way to the sky's pole above the horizon)
    float3 Pu = SkyPole(); Pu = Pu.y < 0 ? -Pu : Pu;
    float2 nh = length(Pu.xz) > 1e-3 ? normalize(Pu.xz) : float2(0, 1);
    d.xz = float2(d.x * nh.y - d.z * nh.x, d.x * nh.x + d.z * nh.y);
    float hl = length(d.xz);
    if (el < 0.005 || hl < 1e-3) return 0;
    float2 dh = d.xz / hl;
    float tn = el / hl;                         // height gained a km along the ground
    float T = SK0.w * SK15.w;
    float3 acc = 0;
    [loop] for (int c = 0; c < 3; ++c) {
        float seed = c * 17.31 + 3.7;
        float Z0 = lerp(650.0, 60.0, SK16.x) * (1 + 0.5 * c) + 40 * c;
        if (dh.y < 0.05) continue;              // only towards the north
        float r = Z0 / dh.y, x = 0;
        [unroll] for (int it = 0; it < 4; ++it) {   // where the view meets the folded sheet
            x = r * dh.x;
            float off = (Nz1(x * 0.0035 + seed + T * 0.006) - 0.5) * 220 + (Nz1(x * 0.011 + seed * 2.1 - T * 0.02) - 0.5) * 70;
            r = lerp(r, max(Z0 + off, 20.0) / dh.y, 0.6);
        }
        x = r * dh.x;
        float h = r * tn;                        // the height there, km
        float hf = (h - 95) / 160;
        hf += (Nz1(x * 0.02 + seed * 3 + T * 0.03) - 0.5) * 0.12;   // (dev.198: the hem not a ruled line)
        if (hf < -0.05 || hf > 1.2) continue;
        float vert = smoothstep(-0.05, 0.06, hf) * exp(-max(hf, 0) * 2.4) * (1 - smoothstep(0.55, 1.2, hf));   // (dev.198: the top faded out: was cut at 1)
        float rays = 0.35 + 0.65 * Nz1(x * 0.09 + seed * 5 + T * 0.12) * (0.5 + Nz1(x * 0.31 - T * 0.35 + seed));
        float len = exp(-x * x / (1600.0 * 1600.0)) * smoothstep(0.05, 0.45, dh.y);   // (dev.198: softer towards east / west)
        float puls = 0.55 + 0.45 * Nz1(T * 0.04 + seed + x * 0.0015);
        float graze = min(1 / max(dh.y, 0.2), 3) * 0.5;   // a sheet seen edge on: more of it in the view
        acc += AuroraCol(saturate(hf), x, T) * vert * rays * len * puls * graze * (1 - 0.25 * c);
    }
    // the faint glow under them, low in the north
    acc += float3(0.10, 0.6, 0.3) * 0.08 * exp(-el * lerp(9.0, 2.0, SK16.x)) * saturate(d.z / hl);
    return acc;
}
float4 main(PSIn i) : SV_Target
{
    SkyIn s = Setup(i);
    float3 d = s.d;
    float el = d.y;
    // 1.98m: no cloud picture of ours here (the game's reflections, SkyViews 1): our sky from the probe, our clouds in it
    // (the car reflected no clouds at all, the user)
    // 1.98c: + our sun's disc (the probe has none; the game's sprite there is left out while our sun is on: skyrefl.inc)
    if (SK12.z > 0.5 && SK5.z < 0.5) {
        float3 p = tSkyProbe.SampleLevel(sW, d, 0).rgb;
        if (SK9.z > 0) {
            float k = lerp(1, SK12.x, SunDeck()), c = dot(d, normalize(SK10.xyz));
            p += lerp(float3(1, 0.96, 0.88), float3(1, 0.42, 0.1), SK9.w) * SK9.z * k * k * (smoothstep(0.99996, 0.99998, c) * 30 + pow(saturate(c), 3000) * 1.5);
        }
        return SKY_OUT(p);
    }
    // the game's sky (its glow in the true direction)
    float sunK = lerp(1, SK12.x, SunDeck());   // (1.89: the sun's glow and disc behind a thick deck: weaker)
    // 1.98k: no cloud picture of ours here (the game's reflections, SkyViews 1): its cloud layers fade with our cover and
    // the sky goes the deck's grey (a storm's sky was reflected in the car with the game's clear-day clouds drifting);
    // 1.98l: the sun's glow and disc and the moon's too (none of our clouds hid them: the sun glinted in the car in a storm)
    float hideG = SK5.z < 0.5 && SK2.w > 0.5 ? saturate((SK0.y - 0.3) / 0.5) : 0;
    sunK *= 1 - hideG;
    float3 sky = pow(saturate(dot(d, s.L)), SunColour.w) * SunColour.rgb * (1 - SK9.y) * sunK + s.grad * BaseCloudColour.w;
    float ov = saturate((SK0.y - 0.55) / 0.45) * saturate(SK0.y * 2);   // heavy cover: the light comes through grey
    sky = lerp(sky, Lum(sky) * float3(0.92, 0.95, 1.0) * (0.9 - SK4.z * 0.35), max(ov * 0.8, SunDeck()));   // (1.98s: a deck: all grey)
    sky += s.city * exp(-max(el, 0) * 7) * 0.6;
    // 1.35: our sun's disc (SK9.z its strength, w warmth; towards SK10) and the moon's (SK11): the game's sprite is not drawn
    // (2.1.0: the disc kept apart: added after SkyKeepHue, white as before)
    float3 disc = 0;
    if (SK9.z > 0) {
        float c = dot(d, normalize(SK10.xyz));
        disc = lerp(float3(1, 0.96, 0.88), float3(1, 0.42, 0.1), SK9.w) * SK9.z * sunK * sunK * (smoothstep(0.9999692, 0.9999813, c) * 30 + pow(saturate(c), 3000) * 1.5);
        if (SK13.x <= 0) { sky += disc; disc = 0; }
    }
    float3 moonGlow = 0;
    if (SK11.w > 0) {
        float c = dot(d, SK11.xyz);
        sky += float3(0.8, 0.86, 1) * SK11.w * (1 - hideG) * (smoothstep(0.9999692, 0.9999813, c) + pow(saturate(c), 4000) * 0.15);
        // 2.2.0-dev.198: its glow (the air round it: a tight bright one and a wide faint one) and the 22 deg ring (ice
        // crystals; reddish inside, bluish out); the glow drawn over our clouds too (lit thin cloud round the moon)
        float ang = sqrt(max(2 * (1 - c), 0));   // radians off the moon
        float k = SK11.w * (1 - hideG * 0.6);
        moonGlow = float3(0.82, 0.88, 1.0) * k * SK16.y * (0.05 * exp(-ang / 0.018) + 0.012 * exp(-ang / 0.11));
        float rg = (ang - 0.384) / 0.014;
        sky += k * SK16.z * (1 - hideG) * 0.006 * (float3(1.0, 0.8, 0.65) * exp(-(rg + 0.6) * (rg + 0.6)) + float3(0.7, 0.85, 1.0) * exp(-(rg - 0.6) * (rg - 0.6)) + 0.4 * exp(-rg * rg / 6) * float3(0.85, 0.9, 1.0));
    }
    // 2.2.0-dev.197: the Milky Way and the northern lights (under a deck: none; our clouds and the game's layers over them)
    float4 mwy = 0;
    float clearN = s.night * (1 - SunDeck()) * smoothstep(0.0, 0.25, el);
    [branch] if (SK15.x > 0 && clearN > 0) {
        mwy = MilkyWay(StarDir(d));   // (dev.198: turning with the night: at midnight where it was)
        sky += mwy.rgb * SK15.x * 0.0035 * clearN;
    }
    [branch] if (SK15.y > 0 && s.night * (1 - SunDeck()) > 0 && el > 0.005)
        sky += Aurora(d, el) * SK15.y * 0.03 * s.night * (1 - SunDeck()) * smoothstep(0.0, 0.06, el);
    // stars: high up, at night
    if (SK2.x > 0 && s.night > 0 && el > 0.05) {
        // (dev.198: in the turning frame (StarFrame); its rows by the angle from the pole's equator, each row's cells as
        // many as fit round it: no crowding at the pole)
        float3 fq = StarFrame(d);
        float lat = asin(clamp(fq.z, -1, 1)) * 300;
        float row = floor(lat);
        float nrow = max(1, floor(6.2831853 * 300 * cos((row + 0.5) / 300)));
        float az = (atan2(fq.y, fq.x) / 6.2831853 + 0.5) * nrow;
        float2 sp = float2(az, lat);
        float2 cell = float2(min(floor(az), nrow - 1), row);
        float h = Hash(cell);
        if (h > 0.996 - 0.005 * saturate(mwy.a * SK15.x)) {   // (dev.197: more of them along the Milky Way)
            float2 c = frac(sp) - 0.5 - (float2(Hash(cell + 3.1), Hash(cell + 7.7)) - 0.5) * 0.6;
            float tw = 0.7 + 0.3 * sin(SK0.w * (2 + h * 9) + h * 50);
            sky += exp(-dot(c, c) * 30) * max(h - 0.996, (h - 0.991) * 0.25) * SK2.x * s.night * tw * smoothstep(0.05, 0.4, el);
        }
    }
    // the game's cloud layers, more of them
    float3 cc = BaseCloudColour.rgb * SK0.z;
    cc = lerp(cc, Lum(cc) * float3(0.55, 0.65, 1.0) * 0.25, SK9.y) + s.city * 0.8;   // (our night: the game's twilight clouds cooled, darker)
    float sharp = CloudParamsPS2.y;
    float4 thr = CloudParamsPS - SK0.x * 0.6;
    float4 c;
    float gK = (1 - hideG) * SK12.w;   // 1.98c: the game's own layers x SkyGameLayers (0: none: its dark streaks spoilt ours, the user)
    c = t0.Sample(s0, i.t1.xy); sky = lerp(sky, c.rgb * cc, saturate((c.a - thr.x) * sharp) * gK);
    c = t1.Sample(s1, i.t1.zw); sky = lerp(sky, c.rgb * cc, saturate((c.a - thr.y) * sharp) * gK);
    c = t2.Sample(s2, i.t2.xy); sky = lerp(sky, c.rgb * cc, saturate((c.a - thr.z) * sharp) * gK);
    c = t3.Sample(s3, i.t2.zw); sky = lerp(sky, c.rgb * cc, saturate((c.a - thr.w) * sharp) * gK);
    sky = lerp(sky, Lum(sky) * float3(0.85, 0.9, 1.0) * (0.75 - SK4.z * 0.35), hideG * 0.7);
    // our clouds, from the cloud pass (a quarter of the size: sharp upsampling)
    float clA = 0.3;   // (2.2.0-dev.346: how clear the view is past our clouds: the flash's glow)
    if (SK5.z > 0.5) {
        float4 cl = SampleCR(tClouds, i.pos.xy * SK5.xy);
        clA = saturate(cl.a);
        sky = sky * saturate(cl.a) + cl.rgb;
        disc *= saturate(cl.a);
        moonGlow *= 0.45 + 0.55 * saturate(cl.a);   // (dev.198: the moon's glow over its clouds, dimmer)
    }
    sky += moonGlow;
    // 2.2.0-dev.346: lightning (lightning.inc, SK18): the clouds lit from inside, most towards the strike, the whole deck
    // a little; clear gaps barely
    [branch] if (SK18.x > 0) {
        float dl = max(length(SK18.yzw), 1e-4), side = saturate(dot(d, SK18.yzw / dl));
        // (dev.347: + the bright spot round the bolt's top: ~4 deg core, ~15 deg halo; dev.348 x dl: in-cloud ones broad)
        sky += float3(0.78, 0.84, 1.0) * SK18.x * (0.25 + 0.75 * side * side * side + dl * (1.5 * pow(side, 24) + 5 * pow(side, 400))) * (0.15 + 0.85 * (1 - clA));
    }
    sky = SkyKeepHue(sky) + disc;   // (2.1.0)
    if (SK13.w > 0) sky *= SK13.w;   // (2.2.0-dev.108: the probe brightened to the seen sky, ReflSkyLift)
    return SKY_OUT(sky);
}
)HLSL";

static const char* CloudCommonSrc() { return kCloudCommon; }

static ID3D11PixelShader *g_skyPS, *g_cloudPS;   // (1.98l: the variant for the game's shader being replaced)
static ID3D11PixelShader *g_skyPSk[3], *g_cloudPSk[2], *g_csPSk[2], *g_resolvePSk[2];   // [1] for its second-layer one; g_skyPSk[2] its sqrt one (1.98c)
static bool g_skyGameSec[8];   // the game's sky shader of g_skyGame has a second cloud layer
static bool g_skyGameSqrt[8];  // 1.98c: it writes sqrt(sky / 4) (the water's sky cube)
// 1.98h: a view's cloud pictures. The game draws its sky in 3 views a frame (the main one and two of other sizes, its
// reflections'): one set of targets for all was made anew at each (~3 a frame: "cloud targets made" in the log) and
// never had a last frame to blend with. Now the main view's set is its own, the others' each theirs (found by size).
struct CloudSet {
    ID3D11Texture2D* tex[2]; ID3D11RenderTargetView* rtv[2]; ID3D11ShaderResourceView* srv[2];   // the picture: by turns this frame's / the last
    ID3D11Texture2D* cmTex; ID3D11RenderTargetView* cmRtv; ID3D11ShaderResourceView* cmSrv;           // the march (an eighth of the size)
    ID3D11Buffer* vpBuf[2]; ID3D11ShaderResourceView* vpSrv[2];   // the sky VS's viewProjection + world, this frame / the last
    UINT vw, vh;      // the view's size
    UINT w, h, cmW, cmH;
    int cur;          // which target is this frame's
    bool hist;        // the other holds a usable result
    unsigned used;    // the frame it was last drawn in
};
static CloudSet g_cls[3];            // [0] the main view's; [1], [2] the game's other views'
static CloudSet* g_cl = &g_cls[0];   // the one being drawn (SkyFill)
static bool g_clOther;               // it is an other view's (SkyFill: the lowest quality, no depth test)
static ID3D11PixelShader* g_skyGamePS;   // the game's sky shader just swapped for ours (SkyViews 0: put back there)
static unsigned g_clMainOk;          // 2.2.0-dev.397: the main view's clouds drawn in this frame (+ 1)
// 2.2.0-dev.397: the main view's clouds' picture drawn this frame (a = transmittance; the sun's rays, AirPass), or none
static ID3D11ShaderResourceView* SkyCloudNow() { return g_clMainOk == g_frame + 1 ? g_cls[0].srv[g_cls[0].cur ^ 1] : 0; }
static bool g_csOk;   // the shadow map was made (this or a recent frame)
static ID3D11PixelShader* g_csPS;          // the cloud-shadow map
static ID3D11PixelShader* g_resolvePS;     // the cloud picture from the march + the last one
static bool g_skyDepthOk;   // the depth is bound for the march
static ID3D11Texture2D* g_csTex;
static ID3D11RenderTargetView* g_csRtv;
static ID3D11ShaderResourceView* g_csSrv;
static float g_csOrigin[3];
static const float kCsTexel = 25;             // m a texel of the shadow map (256: 6.4 km)
// 1.93: our clouds between the camera and the sun, for the game's corona (sunshadow.inc): the shadow map's texel there
// read back (a few frames late, never waiting), smoothed
static float g_csSunHere = 1;
static ID3D11Texture2D* g_csStage[3];
static unsigned g_csStageFrame[3];
static int g_csStageNext;
static void CsSunHere(ID3D11DeviceContext* ctx)
{
    bool on = g_enabled && g_p[P_SKY].v >= 0.5f && g_p[P_SKY + 2].v > 0 && g_p[P_SKY + 8].v > 0 && g_csOk && g_csTex;
    float want = 1;
    if (on) {
        for (int k = 0; k < 3; ++k) {
            if (!g_csStageFrame[k] || g_frame + 1 - g_csStageFrame[k] < 2 || !g_csStage[k]) continue;
            D3D11_MAPPED_SUBRESOURCE m;
            if (ctx->Map(g_csStage[k], 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m) != S_OK) continue;
            float v = HalfToFloat(*(const unsigned short*)m.pData);
            ctx->Unmap(g_csStage[k], 0);
            g_csStageFrame[k] = 0;
            if (v == v) g_csSunHere += ((v < 0 ? 0 : v > 1 ? 1 : v) - g_csSunHere) * 0.15f;
        }
        float ts[3] = { -g_sunSky[0], -g_sunSky[1], -g_sunSky[2] };
        int k = g_csStageNext;
        if (ts[1] > 0.03f && !g_csStageFrame[k]) {
            if (!g_csStage[k]) {
                D3D11_TEXTURE2D_DESC td = {};
                td.Width = td.Height = 1; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R16_FLOAT; td.SampleDesc.Count = 1;
                td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                if (FAILED(NlTex2D(__FILE__, __LINE__, &td, 0, &g_csStage[k]))) g_csStage[k] = 0;
            }
            float up = (g_csOrigin[1] - g_cam[3][1]) / ts[1];
            int tx = (int)floorf((g_cam[3][0] + ts[0] * up - g_csOrigin[0]) / kCsTexel), ty = (int)floorf((g_cam[3][2] + ts[2] * up - g_csOrigin[2]) / kCsTexel);
            if (g_csStage[k] && tx >= 0 && tx < 256 && ty >= 0 && ty < 256) {
                D3D11_BOX b = { (UINT)tx, (UINT)ty, 0, (UINT)tx + 1, (UINT)ty + 1, 1 };
                ctx->CopySubresourceRegion(g_csStage[k], 0, 0, 0, 0, g_csTex, 0, &b);
                g_csStageFrame[k] = g_frame + 1;
                g_csStageNext = (k + 1) % 3;
            }
        }
        return;   // (on: only by the read-backs)
    }
    g_csSunHere += (want - g_csSunHere) * 0.15f;
}
// 1.93: how much of the sun's glow a thick deck lets through (as the sky's CloudDeck x SkyOvercastSun^2)
static float SkyDeckSunK()
{
    bool on = g_enabled && g_p[P_SKY].v >= 0.5f;
    float cover = on ? g_p[P_SKY + 2].v : 0.0f, deck = (cover - 0.6f) / 0.35f, sk = g_p[236].v;
    deck = deck < 0 ? 0 : deck > 1 ? 1 : deck;   // (1.98x: as SunDeck: the cover alone; 1.98aa: from 0.6)
    return 1 + (sk * sk - 1) * deck;
}
static ID3D11Buffer* g_skyCb;
static ID3D11ShaderResourceView *g_skyW, *g_skyS, *g_skyD;
static ID3D11PixelShader* g_skyGame[8];   // the game's sky shaders of this kind
static volatile LONG g_skyGameN;

// at creation: the main sky shader (4 cloud layers, no secondary cloud layer)
static void SkyNoteGame(const void* code, SIZE_T size, ID3D11PixelShader* ps, const char* name)
{
    if (!strstr(name, "BaseCloudSampler4") || !g_reflect) return;
    ID3D11ShaderReflection* r = 0;
    if (FAILED(g_reflect(code, size, __uuidof(ID3D11ShaderReflection), (void**)&r)) || !r) return;
    D3D11_SHADER_INPUT_BIND_DESC bd;
    bool sec = SUCCEEDED(r->GetResourceBindingDescByName("SecondaryCloudSampler", &bd));
    bool ga = SUCCEEDED(r->GetResourceBindingDescByName("GradientTextureA", &bd)) && bd.BindPoint == 5;
    D3D11_SHADER_DESC sd;
    r->GetDesc(&sd);
    r->Release();
    if (!ga || sd.InputParameters != 5) return;
    // 1.98c: a sqrt in its code (the SHDR chunk's opcodes): the water's sky cube's variant
    bool sq = false;
    const unsigned* w = (const unsigned*)code;
    UINT nc = size >= 32 ? w[7] : 0;
    for (UINT c = 0; c < nc && 32 + c * 4 + 4 <= size && !sq; ++c) {
        UINT off = w[8 + c];
        if (off + 16 > size || (memcmp((const char*)code + off, "SHDR", 4) && memcmp((const char*)code + off, "SHEX", 4))) continue;
        const unsigned* t = (const unsigned*)((const char*)code + off + 8);
        UINT len = t[1], i = 2;
        if (off + 8 + len * 4 > size) break;
        while (i < len) {
            unsigned op = t[i] & 0x7ff, l = op == 0x35 ? t[i + 1] : (t[i] >> 24) & 0x7f;
            if (op == 75) { sq = true; break; }   // (D3D10_SB_OPCODE_SQRT)
            if (!l) break;
            i += l;
        }
    }
    // 1.98l: its second-layer one too (the same inputs; SecondaryCloudColour before SunColour): it drew the game's own
    // clouds where ours were not (the car's reflections in a storm: the game's clouds drifting there, the user)
    LONG k = InterlockedIncrement(&g_skyGameN) - 1;
    if (k < 8) { g_skyGameSec[k] = sec; g_skyGameSqrt[k] = sq; g_skyGame[k] = ps; Log("sky: the game's sky shader %p%s%s (replaced by ours)", ps, sec ? ", a second cloud layer" : "", sq ? ", sqrt-encoded (the water's sky cube)" : ""); } else g_skyGameN = 8;
}

// ---- tiling noises
static unsigned SkyH(int x, int y, int z) { unsigned h = (unsigned)(x * 73856093 ^ y * 19349663 ^ z * 83492791); h ^= h >> 13; h *= 0x5bd1e995; h ^= h >> 15; return h; }
static float SkyR(int x, int y, int z, int s) { return (SkyH(x + s * 101, y + s * 37, z + s * 59) & 0xffff) / 65535.0f; }
static int Wrap(int a, int n) { return ((a % n) + n) % n; }
// Perlin gradient noise, period n
static float SkyPerlin(float x, float y, float z, int n)
{
    int ix = (int)floorf(x), iy = (int)floorf(y), iz = (int)floorf(z);
    float fx = x - ix, fy = y - iy, fz = z - iz;
    auto g = [&](int a, int b, int c, float dx, float dy, float dz) {
        unsigned h = SkyH(Wrap(a, n), Wrap(b, n), Wrap(c, n)) % 12;
        static const float G[12][3] = { {1,1,0},{-1,1,0},{1,-1,0},{-1,-1,0},{1,0,1},{-1,0,1},{1,0,-1},{-1,0,-1},{0,1,1},{0,-1,1},{0,1,-1},{0,-1,-1} };
        return G[h][0] * dx + G[h][1] * dy + G[h][2] * dz;
    };
    auto f = [](float t) { return t * t * t * (t * (t * 6 - 15) + 10); };
    float u = f(fx), v = f(fy), w = f(fz);
    float x00 = g(ix, iy, iz, fx, fy, fz) + u * (g(ix + 1, iy, iz, fx - 1, fy, fz) - g(ix, iy, iz, fx, fy, fz));
    float x10 = g(ix, iy + 1, iz, fx, fy - 1, fz) + u * (g(ix + 1, iy + 1, iz, fx - 1, fy - 1, fz) - g(ix, iy + 1, iz, fx, fy - 1, fz));
    float x01 = g(ix, iy, iz + 1, fx, fy, fz - 1) + u * (g(ix + 1, iy, iz + 1, fx - 1, fy, fz - 1) - g(ix, iy, iz + 1, fx, fy, fz - 1));
    float x11 = g(ix, iy + 1, iz + 1, fx, fy - 1, fz - 1) + u * (g(ix + 1, iy + 1, iz + 1, fx - 1, fy - 1, fz - 1) - g(ix, iy + 1, iz + 1, fx, fy - 1, fz - 1));
    float y0 = x00 + v * (x10 - x00), y1 = x01 + v * (x11 - x01);
    return y0 + w * (y1 - y0);   // about -1..1
}
// Worley: 1 - distance to the nearest point (one a cell, n cells, tiling), 0..1
static float SkyWorley(float x, float y, float z, int n, int seed)
{
    int ix = (int)floorf(x), iy = (int)floorf(y), iz = (int)floorf(z);
    float best = 9;
    for (int c = -1; c <= 1; ++c) for (int b = -1; b <= 1; ++b) for (int a = -1; a <= 1; ++a) {
        int X = ix + a, Y = iy + b, Z = iz + c;
        int wx = Wrap(X, n), wy = Wrap(Y, n), wz = Wrap(Z, n);
        float px = X + SkyR(wx, wy, wz, seed), py = Y + SkyR(wx, wy, wz, seed + 1), pz = Z + SkyR(wx, wy, wz, seed + 2);
        float d2 = (px - x) * (px - x) + (py - y) * (py - y) + (pz - z) * (pz - z);
        if (d2 < best) best = d2;
    }
    return 1 - fminf(sqrtf(best), 1.0f);
}
static float Sat(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static ID3D11ShaderResourceView* SkyTex3D(const unsigned char* px, int n)
{
    D3D11_TEXTURE3D_DESC d = {};
    d.Width = d.Height = d.Depth = n; d.MipLevels = 1; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.Usage = D3D11_USAGE_IMMUTABLE; d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA s = { px, (UINT)n * 4, (UINT)(n * n * 4) };
    ID3D11Texture3D* t = 0;
    ID3D11ShaderResourceView* v = 0;
    if (SUCCEEDED(NlTex3D(__FILE__, __LINE__, &d, &s, &t))) { g_dev->CreateShaderResourceView(t, 0, &v); t->Release(); }
    return v;
}
static void SkyNoises()
{
    DWORD t0 = GetTickCount();
    // weather 512^2: r coverage (fbm, 4 cells), g type (2 cells), b cirrus (fbm, 8 cells), a fine (32 cells)
    const int W = 512;
    unsigned char* w = (unsigned char*)malloc(W * W * 4);
    for (int y = 0; y < W; ++y) for (int x = 0; x < W; ++x) {
        float fx = (float)x / W, fy = (float)y / W, r = 0, b = 0, a = 0.5f;
        for (int o = 0; o < 5; ++o) { int n = 4 << o; r += a * SkyPerlin(fx * n, fy * n, 0.5f, n); a *= 0.5f; }
        a = 0.5f;
        for (int o = 0; o < 6; ++o) { int n = 8 << o; b += a * SkyPerlin(fx * n, fy * n, 3.5f, n); a *= 0.5f; }
        float g = SkyPerlin(fx * 2, fy * 2, 7.5f, 2) + 0.5f * SkyPerlin(fx * 4, fy * 4, 7.5f, 4);
        float fine = SkyPerlin(fx * 32, fy * 32, 9.5f, 32) + 0.5f * SkyPerlin(fx * 64, fy * 64, 9.5f, 64);
        unsigned char* p = w + (y * W + x) * 4;
        p[0] = (unsigned char)(Sat(r * 0.9f + 0.5f) * 255); p[1] = (unsigned char)(Sat(g * 0.7f + 0.5f) * 255);
        p[2] = (unsigned char)(Sat(b * 0.9f + 0.5f) * 255); p[3] = (unsigned char)(Sat(fine * 0.7f + 0.5f) * 255);
    }
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = td.Height = W; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R8G8B8A8_UNORM; td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA sd = { w, W * 4 };
    ID3D11Texture2D* t2 = 0;
    if (SUCCEEDED(NlTex2D(__FILE__, __LINE__, &td, &sd, &t2))) { g_dev->CreateShaderResourceView(t2, 0, &g_skyW); t2->Release(); }
    free(w);
    // shape 64^3: r Perlin-Worley (Perlin fbm 4 cells, dilated by Worley fbm), g b a Worley 4 / 8 / 16 cells
    const int S = 64;
    unsigned char* s = (unsigned char*)malloc(S * S * S * 4);
    for (int z = 0; z < S; ++z) for (int y = 0; y < S; ++y) for (int x = 0; x < S; ++x) {
        float fx = (x + 0.5f) / S, fy = (y + 0.5f) / S, fz = (z + 0.5f) / S;
        float p = 0, a = 0.5f;
        for (int o = 0; o < 3; ++o) { int n = 4 << o; p += a * SkyPerlin(fx * n, fy * n, fz * n, n); a *= 0.5f; }
        p = Sat(p * 0.8f + 0.5f);
        float w1 = SkyWorley(fx * 4, fy * 4, fz * 4, 4, 11), w2 = SkyWorley(fx * 8, fy * 8, fz * 8, 8, 21), w3 = SkyWorley(fx * 16, fy * 16, fz * 16, 16, 31);
        float wf = w1 * 0.625f + w2 * 0.25f + w3 * 0.125f;
        float pw = Sat((p - (wf - 1)) / (1 - (wf - 1)));   // remap(perlin, worley - 1, 1, 0, 1)
        pw = Sat((pw - 0.55f) * 3.0f);   // spread over 0..1 (else the coverage cut leaves nearly nothing)
        unsigned char* q = s + ((z * S + y) * S + x) * 4;
        q[0] = (unsigned char)(pw * 255); q[1] = (unsigned char)(w1 * 255); q[2] = (unsigned char)(w2 * 255); q[3] = (unsigned char)(w3 * 255);
    }
    g_skyS = SkyTex3D(s, S);
    free(s);
    // detail 32^3: Worley 2 / 4 / 8 cells
    const int D = 32;
    unsigned char* dd = (unsigned char*)malloc(D * D * D * 4);
    for (int z = 0; z < D; ++z) for (int y = 0; y < D; ++y) for (int x = 0; x < D; ++x) {
        float fx = (x + 0.5f) / D, fy = (y + 0.5f) / D, fz = (z + 0.5f) / D;
        unsigned char* q = dd + ((z * D + y) * D + x) * 4;
        q[0] = (unsigned char)(SkyWorley(fx * 2, fy * 2, fz * 2, 2, 41) * 255);
        q[1] = (unsigned char)(SkyWorley(fx * 4, fy * 4, fz * 4, 4, 51) * 255);
        q[2] = (unsigned char)(SkyWorley(fx * 8, fy * 8, fz * 8, 8, 61) * 255);
        q[3] = 255;
    }
    g_skyD = SkyTex3D(dd, D);
    free(dd);
    Log("sky: cloud noises made in %lu ms", GetTickCount() - t0);
}

static void SkyCompile()
{
    if (!g_compile || !g_dev) return;
    size_t n = strlen(kCloudCommon) + strlen(kSkyMain) + 1;
    char* src = (char*)malloc(n);
    strcpy(src, kCloudCommon);
    strcat(src, kSkyMain);
    static const char* entry[4] = { "main", "clouds", "shadowmap", "resolve" };
    static const D3D_SHADER_MACRO sec[2] = { { "SKY_SEC", "1" }, { 0, 0 } };
    for (int v = 0; v < 2; ++v) {   // (1.98l: [1] for the game's second-layer sky shader)
        ID3D11PixelShader** out[4] = { &g_skyPSk[v], &g_cloudPSk[v], &g_csPSk[v], &g_resolvePSk[v] };
        for (int e = 0; e < 4; ++e) {
            ID3DBlob *code = 0, *err = 0;
            if (SUCCEEDED(g_compile(src, strlen(src), "sky", v ? sec : 0, 0, entry[e], "ps_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err)))
                g_dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), 0, out[e]);
            else Log("sky shader %s%s: %s", entry[e], v ? " (second layer)" : "", err ? (const char*)err->GetBufferPointer() : "failed");
            if (code) code->Release();
            if (err) err->Release();
        }
    }
    {   // 1.98c: main for the game's sqrt-encoded one (the water's sky cube)
        static const D3D_SHADER_MACRO sq[2] = { { "SKY_SQRT", "1" }, { 0, 0 } };
        ID3DBlob *code = 0, *err = 0;
        if (SUCCEEDED(g_compile(src, strlen(src), "sky", sq, 0, "main", "ps_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err)))
            g_dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), 0, &g_skyPSk[2]);
        else Log("sky shader main (sqrt): %s", err ? (const char*)err->GetBufferPointer() : "failed");
        if (code) code->Release();
        if (err) err->Release();
    }
    g_skyPS = g_skyPSk[0]; g_cloudPS = g_cloudPSk[0]; g_csPS = g_csPSk[0]; g_resolvePS = g_resolvePSk[0];
    free(src);
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = 304; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;   // (dev.166: + SK14; dev.197: + SK15, SK16; dev.199: + SK17)
    NlBuf(__FILE__, __LINE__, &bd, 0, &g_skyCb);
    for (int k = 0; k < 6; ++k) {   // (1.98h: each view's set its own)
        CloudSet& cs = g_cls[k / 2];
        D3D11_BUFFER_DESC vb = {};
        vb.ByteWidth = 128; vb.Usage = D3D11_USAGE_DEFAULT; vb.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
        sv.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; sv.ViewDimension = D3D11_SRV_DIMENSION_BUFFER; sv.Buffer.NumElements = 8;
        if (SUCCEEDED(NlBuf(__FILE__, __LINE__, &vb, 0, &cs.vpBuf[k & 1]))) g_dev->CreateShaderResourceView(cs.vpBuf[k & 1], &sv, &cs.vpSrv[k & 1]);
    }
    {
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = td.Height = 256; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R16_FLOAT; td.SampleDesc.Count = 1;
        td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (SUCCEEDED(NlTex2D(__FILE__, __LINE__, &td, 0, &g_csTex))) { g_dev->CreateRenderTargetView(g_csTex, 0, &g_csRtv); g_dev->CreateShaderResourceView(g_csTex, 0, &g_csSrv); }
    }
    SkyNoises();
}
static void SkyEnsure() { static bool tried; if (!tried) { tried = true; SkyCompile(); } }

// the game's sky constants now and then in the log (at the draw: the game binds them after the shader), and the sky's
// vertex shader once (what its TEXCOORD0 is)
static void SkyAfterDraw(ID3D11DeviceContext* ctx)
{
    if (!g_skyDrawLog) return;
    static bool vsDone;
    if (!vsDone) {
        vsDone = true;
        ID3D11VertexShader* vs = 0;
        ctx->VSGetShader(&vs, 0, 0);
        if (vs) { VsDumpCode(vs, "the sky's vertex shader"); vs->Release(); }
    }
    // 1.82b: read back without waiting (a copy now, read at a later sky draw once the GPU has done it): the read that
    // waited for the GPU stalled the frame ~70 ms every 30 s (the hitch finder: "Map / Unmap / Update: the driver 70 ms")
    static ID3D11Buffer* st;
    static UINT stSize;
    static bool pending;
    if (pending) {
        D3D11_MAPPED_SUBRESOURCE m;
        if (ctx->Map(st, 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m) == S_OK) {
            const float* f = (const float*)m.pData;
            Log("sky: game cloud colour %.4f %.4f %.4f %.3f | params %.3f %.3f %.3f %.3f | %.3f %.3f | key light %.2f %.2f %.2f | sun %.4f %.4f %.4f %.1f",
                f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], f[8], f[9], f[12], f[13], f[14], f[16], f[17], f[18], f[19]);
            ctx->Unmap(st, 0);
            pending = false;
            g_skyDrawLog = false;
        }
        return;   // (not ready: tried again at the next sky draw)
    }
    g_skyDrawLog = false;
    ID3D11Buffer* cb = 0;
    ctx->PSGetConstantBuffers(1, 1, &cb);
    if (!cb) return;
    D3D11_BUFFER_DESC bd;
    cb->GetDesc(&bd);
    if (bd.ByteWidth >= 80) {
        if (st && stSize != bd.ByteWidth) { st->Release(); st = 0; }
        if (!st) {
            D3D11_BUFFER_DESC sd = {};
            sd.ByteWidth = bd.ByteWidth; sd.Usage = D3D11_USAGE_STAGING; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            if (FAILED(NlBuf(__FILE__, __LINE__, &sd, 0, &st))) st = 0;
            stSize = bd.ByteWidth;
        }
        if (st) { ctx->CopyResource(st, cb); pending = true; g_skyDrawLog = true; }
    }
    cb->Release();
}

// the constants (the sky draw and the sun pass's cloud shadows; 1.46: probe: for the sky probe's face of that size,
// into dst: its clouds marched there at once (no 2x2 turns, no depth test), no discs)
static bool SkyFill(ID3D11DeviceContext* ctx, UINT w = 0, UINT h = 0, ID3D11Buffer* dst = 0, UINT probe = 0)
{
    if (!g_skyCb) return false;
    bool on = g_enabled && g_p[P_SKY].v >= 0.5f;
    float k[76] = {
        g_p[P_SKY + 1].v, on ? g_p[P_SKY + 2].v : 0.0f, g_p[P_SKY + 3].v, (float)fmod(NowS(), 7200.0),
        1.0f * 0.05f, 0.62f * 0.05f, 0.38f * 0.05f, g_p[P_SKY + 6].v,
        g_p[P_SKY + 7].v, g_p[P_SKY + 5].v, g_p[P_SKY + 4].v, on ? 1.0f : 0.0f,
        g_cam[3][0], g_cam[3][1], g_cam[3][2], on ? g_p[P_SKY + 8].v : 0.0f,
        g_p[P_SKY + 9].v, g_p[P_SKY + 10].v, g_p[P_SKY + 11].v, g_p[P_SKY + 13].v,
        w ? 1.0f / w : 0, h ? 1.0f / h : 0, w ? 1.0f : 0.0f, (float)(g_frame & 3),
        g_csOrigin[0], g_csOrigin[2], g_csOrigin[1], g_csSrv && g_csOk ? kCsTexel : 0.0f,
        g_cl->hist ? 1.0f : 0.0f, (float)(g_frame & 1), (float)((g_frame >> 1) & 1), g_cl->w ? 1.0f / (2 * ((g_cl->w + 1) / 2)) : 0.0f,
        g_cl->w ? (float)(2 * ((g_cl->w + 1) / 2)) / (2 * ((g_cl->h + 1) / 2)) : 1.0f, (float)((g_frame >> 2) & 1023), g_cl->w ? 1.0f / g_cl->w : 0.0f, g_cl->h ? 1.0f / g_cl->h : 0.0f,
        !g_clOther && g_air.depth && g_skyDepthOk ? 1.0f : 0.0f, g_sunActive && g_p[P_SKY_NIGHT].v > 0.5f ? g_nightF : 0.0f,   // (SK9.y: our night)
        g_sunActive && g_sunG < 0.5f ? g_sunDisc[0] : 0.0f, g_sunDisc[1],                                         // (SK9.zw: our sun's disc)
        -g_sunSky[0], -g_sunSky[1], -g_sunSky[2], g_sunActive ? 1 - g_sunG : 0.0f,     // (1.33: the sun, at night under the horizon)
        g_moonDisc[0], g_moonDisc[1], g_moonDisc[2], 0.0f,     // (SK11: the moon's disc: 1.37 none, the game's moon moved to ours)
        g_p[236].v, g_p[256].v, g_probeSrv && g_probeFrame && g_frame + 1 - g_probeFrame < 30 ? 1.0f : 0.0f, g_p[279].v,
        0.0f, 0.0f, 0.0f, 0.0f,     // (SK13: 2.1.0, set below)
        g_p[495].v, g_p[496].v, g_p[497].v, 0.0f,
        g_p[522].v, g_p[519].v, g_p[520].v, g_p[521].v,   // (SK15: dev.197 the Milky Way, the northern lights, their colours, motion)
        g_p[523].v, g_p[524].v, g_p[525].v, g_p[526].v,   // (SK16.yzw: dev.198 the moon's glow, its ring, SkyTurn)
        g_starPole[0], g_starPole[1], g_starPole[2], g_p[526].v > 0.5f ? g_starAng : 0.0f,
        on ? g_lnSky : 0.0f, g_lnDir[0] * g_lnDl, g_lnDir[1] * g_lnDl, g_lnDir[2] * g_lnDl };   // (SK18: 2.2.0-dev.346 lightning)   // (SK17: dev.199 the sky's pole, the hour angle)   // (SK16.yzw: dev.198 the moon's glow, its ring, SkyTurn)                   // (SK16: dev.197 the northern lights: north .. overhead)   // (SK14: dev.166 the clouds' reach (km), base, thickness (m))   // (SK12.w: 1.98c SkyGameLayers)   // (SK12.z: 1.98m: the probe for the reflections)                         // (SK12.x: 1.89: the sun through a thick deck; y: 1.96f the faster march)
    // 2.1.0 (SkyCloudHalf): the main view's march over 2 frames (SK11.w); no 2x2 turn with it (the march at its pixels' centres)
    if (!probe && !g_clOther && g_p[P_SKY_HALF].v > 0.5f) { k[47] = 1; k[29] = k[30] = 0.5f; }
    k[53] = (float)g_cloudOff[0]; k[54] = (float)g_cloudOff[1];   // dev.55: SK13.yz the clouds' way (weather.inc)
    if (!probe && !g_clOther && on && g_expoSrv && !HtRanLately()) k[52] = g_p[P_SKY_HUE].v;   // (2.2.0-dev.391: not with HueTone: the whole frame's, huetone.inc)   // 2.1.0 (SkyKeepColour; t120 bound with it)
    if (!probe && !g_clOther && on && g_expoSrv) k[59] = g_p[615].v;   // 2.2.0-dev.313 (SkyHighlight): SK14.w
    if (!probe) {   // 1.98b: at night the clouds hardly show (dark on a dark sky; the user, 2026-10-26): the march cheaper
        // as it gets dark: the quality down with the night, the faster march (SkyFast) 1 past half of it, 2 past 85 %
        float nf = g_nightF < 0 ? 0.0f : g_nightF > 1 ? 1.0f : g_nightF;
        k[19] *= 1 - nf;
        k[49] = fmaxf(k[49], nf > 0.85f ? 2.0f : nf > 0.5f ? 1.0f : 0.0f);
        if (g_clOther) k[19] = 0;   // 1.98h: the game's other views (its reflections): the lowest quality (as the probe's)
        if (g_clOther) k[38] *= g_csSunHere;   // 1.98c: our sun's disc there: behind our clouds as seen from the camera
        if (g_clOther) k[33] = 0;   // 1.98c: and the march's start the same each frame (no history there: a new one each frame shimmered in the water)
    }
    if (probe) {
        k[72] = 0;                                 // SK18.x: 2.2.0-dev.347: no lightning (the probe blends over frames: it lingered)
        k[20] = k[21] = 1.0f / probe; k[22] = 1;   // SK5: the face's own clouds (t10)
        k[28] = 0; k[29] = k[30] = 0.5f;           // SK7: no 2x2 turn (no shift)
        k[36] = 0; k[38] = 0;                      // SK9: no depth test; no sun disc (its highlight is the sun pass's)
        k[19] = 0;                                 // SK4.w: the clouds' lowest quality (1.52: blurred in reflections anyway)
        k[50] = 0;                                 // SK12.z: not itself
        k[55] = g_probeGain;                       // SK13.w: 2.2.0-dev.108 (ReflSkyLift)
        k[33] = 0;                                 // SK8.y: 1.98c: the march's start the same each time (no history)
    }
    ID3D11Buffer* b = dst ? dst : g_skyCb;
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(b, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return false;
    memcpy(m.pData, k, sizeof(k));
    ctx->Unmap(b, 0);
    return true;
}

// the sun pass: the clouds for their shadows (b11, t47..49)
static void SkyBindForSun(ID3D11DeviceContext* ctx)
{
    SkyEnsure();
    if (!g_skyCb || !g_skyW) return;
    static unsigned filled;
    if (filled != g_frame + 1) { filled = g_frame + 1; SkyFill(ctx); }
    ctx->PSSetConstantBuffers(11, 1, &g_skyCb);
    ID3D11ShaderResourceView* v[3] = { g_skyW, g_skyS, g_skyD };
    ctx->PSSetShaderResources(47, 3, v);
    ctx->PSSetShaderResources(50, 1, &g_csSrv);
}

// ---- 1.46: the sky probe for the reflections: our sky all around (t68). The camera never looks up, so the panorama of
// what was seen (1.39) never had the sky above, and puddles reflected a guess of it. The sky's own draw replayed into a
// 128^2 cube: its VS (position = (v0 x the world's rows 11..13 + row 14) x viewProjection rows 7..10 as .xyww) gets a
// face's rows (no translation: the dome's directions), a face a frame (all six at first or when old); the cloud pass
// marched for the face at once (128^2: ~1/30 of the screen's march), the sky over it eased in (25%: a new jitter each
// time: no grain); mips for rough surfaces. (SK5..9 for it: SkyFill's probe.)
static const UINT kProbe = 64;   // (1.52: was 128: 0.6..1.3 ms a frame)
static ID3D11Texture2D *g_probeTex, *g_probeClTex;
static ID3D11RenderTargetView *g_probeRtv[6], *g_probeClRtv;
static ID3D11ShaderResourceView* g_probeClSrv;
static ID3D11Buffer *g_probeVsCb, *g_probeRows[6], *g_probeSkyCb;
static ID3D11BlendState* g_probeBlend;   // (made last: all made)
static int g_probeFace;
static bool SkyProbeMake()
{
    static bool tried;
    if (tried) return g_probeBlend != 0;
    tried = true;
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = td.Height = kProbe; td.MipLevels = 0; td.ArraySize = 6; td.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; td.SampleDesc.Count = 1;
    td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    td.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE | D3D11_RESOURCE_MISC_GENERATE_MIPS;
    if (FAILED(NlTex2D(__FILE__, __LINE__, &td, 0, &g_probeTex))) { Log("sky probe: no cube"); return false; }
    for (int f = 0; f < 6; ++f) {
        D3D11_RENDER_TARGET_VIEW_DESC rd = {};
        rd.Format = td.Format; rd.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
        rd.Texture2DArray.MipSlice = 0; rd.Texture2DArray.FirstArraySlice = f; rd.Texture2DArray.ArraySize = 1;
        if (FAILED(g_dev->CreateRenderTargetView(g_probeTex, &rd, &g_probeRtv[f]))) { Log("sky probe: no face view"); return false; }
    }
    td.ArraySize = 1; td.MipLevels = 1; td.MiscFlags = 0;
    if (FAILED(NlTex2D(__FILE__, __LINE__, &td, 0, &g_probeClTex)) || FAILED(g_dev->CreateRenderTargetView(g_probeClTex, 0, &g_probeClRtv)) ||
        FAILED(g_dev->CreateShaderResourceView(g_probeClTex, 0, &g_probeClSrv))) { Log("sky probe: no cloud target"); return false; }
    // the faces' rows 7..14 (D3D's cube faces +x -x +y -y +z -z): viewProjection x, y = the face's right and up, z = w = its
    // axis, no translation; the world: its axes, at 0
    static const float kR[6][3] = { { 0, 0, -1 }, { 0, 0, 1 }, { 1, 0, 0 }, { 1, 0, 0 }, { 1, 0, 0 }, { -1, 0, 0 } };
    static const float kU[6][3] = { { 0, 1, 0 }, { 0, 1, 0 }, { 0, 0, -1 }, { 0, 0, 1 }, { 0, 1, 0 }, { 0, 1, 0 } };
    static const float kF[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = 128; bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_SHADER_RESOURCE;   // (a copy source only)
    for (int f = 0; f < 6; ++f) {
        float r[32] = {};
        for (int i = 0; i < 3; ++i) { r[i * 4] = kR[f][i]; r[i * 4 + 1] = kU[f][i]; r[i * 4 + 3] = kF[f][i]; }
        r[16] = r[21] = r[26] = 1;
        D3D11_SUBRESOURCE_DATA s = { r };
        if (FAILED(NlBuf(__FILE__, __LINE__, &bd, &s, &g_probeRows[f]))) { Log("sky probe: no rows"); return false; }
    }
    bd.ByteWidth = 240; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(NlBuf(__FILE__, __LINE__, &bd, 0, &g_probeVsCb))) { Log("sky probe: no VS constants"); return false; }
    bd.ByteWidth = 304; bd.Usage = D3D11_USAGE_DYNAMIC; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;   // (dev.197: as g_skyCb)
    if (FAILED(NlBuf(__FILE__, __LINE__, &bd, 0, &g_probeSkyCb))) { Log("sky probe: no sky constants"); return false; }
    D3D11_SHADER_RESOURCE_VIEW_DESC sd = {};
    sd.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE; sd.TextureCube.MipLevels = (UINT)-1;
    ID3D11ShaderResourceView* srv = 0;
    if (FAILED(g_dev->CreateShaderResourceView(g_probeTex, &sd, &srv))) { Log("sky probe: no cube view"); return false; }
    D3D11_BLEND_DESC bl = {};
    D3D11_RENDER_TARGET_BLEND_DESC& b = bl.RenderTarget[0];
    b.BlendEnable = TRUE; b.SrcBlend = b.SrcBlendAlpha = D3D11_BLEND_BLEND_FACTOR; b.DestBlend = b.DestBlendAlpha = D3D11_BLEND_INV_BLEND_FACTOR;
    b.BlendOp = b.BlendOpAlpha = D3D11_BLEND_OP_ADD; b.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(g_dev->CreateBlendState(&bl, &g_probeBlend))) { srv->Release(); Log("sky probe: no blend"); g_probeBlend = 0; return false; }
    g_probeSrv = srv;
    Log("sky probe: %u^2 cube for the reflections' sky (a face a frame)", kProbe);
    return true;
}
// at the sky draw (its state bound, the cloud pass's inputs too): a face (all six when none / old)
static void SkyProbePass(ID3D11DeviceContext* ctx, const DrawCall& d)
{
    if (g_p[P_SSR].v <= 0 || g_p[P_SSR_SKY].v < 0.5f || !g_cloudPS || !g_skyPS || !SkyProbeMake()) return;
    ID3D11Buffer* vcb = 0;
    ctx->VSGetConstantBuffers(1, 1, &vcb);
    if (!vcb) return;
    D3D11_BUFFER_DESC bd;
    vcb->GetDesc(&bd);
    if (bd.ByteWidth < 240) { vcb->Release(); return; }
    bool all = !g_probeFrame || g_frame + 1 - g_probeFrame > 120;   // none yet / old (our sky or the reflections were off)
    // (1.52: a face every other frame; 1.96o: every 4th: no camera in it, only directions; the clouds drift slowly.
    // 1.98c: SkyProbeSpeed: faster (the game's reflections' sky, the river's: its faces a step behind each other jerked)
    int sp = (int)(g_p[283].v + 0.5f);
    sp = sp < 1 ? 1 : sp > 6 ? 6 : sp;
    static const int every[7] = { 4, 4, 2, 1, 1, 1, 1 }, faces[7] = { 1, 1, 1, 1, 2, 3, 6 };
    static const float bw[7] = { 0.25f, 0.25f, 0.35f, 0.5f, 0.6f, 0.75f, 1.0f };
    if (!all && (g_frame % every[sp])) { vcb->Release(); return; }
    ID3D11RasterizerState* rs = 0;
    ctx->RSGetState(&rs);
    ctx->RSSetState(g_rsNoCull);   // (a face's view may be mirrored)
    D3D11_VIEWPORT pv = { 0, 0, (float)kProbe, (float)kProbe, 0, 1 };
    ctx->RSSetViewports(1, &pv);
    D3D11_BOX whole = { 0, 0, 0, 240, 1, 1 }, rows = { 0, 0, 0, 128, 1, 1 };
    ctx->CopySubresourceRegion(g_probeVsCb, 0, 0, 0, 0, vcb, 0, &whole);   // the game's (its cloud layers' places)
    ctx->VSSetConstantBuffers(1, 1, &g_probeVsCb);
    SkyFill(ctx, 0, 0, g_probeSkyCb, kProbe);
    ctx->PSSetConstantBuffers(11, 1, &g_probeSkyCb);
    float zero[4] = {}, bf[4];
    for (int j = 0; j < 4; ++j) bf[j] = all ? 1.0f : bw[sp];
    ID3D11ShaderResourceView* none = 0;
    int nf = all ? 6 : faces[sp];
    for (int k = 0; k < nf; ++k) {
        int f = all ? k : (g_probeFace + k) % 6;
        ctx->CopySubresourceRegion(g_probeVsCb, 0, 112, 0, 0, g_probeRows[f], 0, &rows);   // rows 7..14: the face's
        ctx->OMSetBlendState(0, 0, 0xffffffff);
        OmSet(ctx, 1, &g_probeClRtv, 0);
        ctx->PSSetShaderResources(10, 1, &none);
        oPSSetShader(ctx, g_cloudPS, 0, 0);
        Replay(ctx, d);
        if (all) ctx->ClearRenderTargetView(g_probeRtv[f], zero);
        OmSet(ctx, 1, &g_probeRtv[f], 0);
        ctx->PSSetShaderResources(10, 1, &g_probeClSrv);
        ctx->OMSetBlendState(g_probeBlend, bf, 0xffffffff);
        oPSSetShader(ctx, g_skyPS, 0, 0);
        Replay(ctx, d);
        ctx->PSSetShaderResources(10, 1, &none);
    }
    if (!all) g_probeFace = (g_probeFace + nf) % 6;
    OmSet(ctx, 0, 0, 0);
    ctx->GenerateMips(g_probeSrv);
    ctx->OMSetBlendState(0, 0, 0xffffffff);
    ctx->VSSetConstantBuffers(1, 1, &vcb);
    ctx->PSSetConstantBuffers(11, 1, &g_skyCb);
    ctx->RSSetState(rs);
    if (rs) rs->Release();
    vcb->Release();
    g_probeFrame = g_frame + 1;
}

static void WetGlossPass(ID3D11DeviceContext* ctx, const DrawCall& d, UINT W, UINT H, ID3D11ShaderResourceView* vp);   // gamewet.inc
// PSSetShader: the game's sky -> ours (returns what to bind)
static ID3D11PixelShader* SkySubstitute(ID3D11DeviceContext* ctx, ID3D11PixelShader* ps)
{
    if (!ps || !Immediate(ctx)) return ps;
    LONG n = g_skyGameN, hi = -1;
    for (LONG i = 0; i < n && hi < 0; ++i) if (g_skyGame[i] == ps) hi = i;
    if (hi < 0) return ps;
    FmMark(ctx, FM_VIEW);   // 1.98h: the frame map: a view of the game's begins (its sky first; our sky off too)
    if (!g_enabled || g_p[P_SKY].v < 0.5f) return ps;
    if ((int)(g_p[260].v + 0.5f) == 5) return ps;   // 1.96n: SkyTest 5: the game's sky shader
    ++g_skySubN;   // (1.98g: counted: the stats' "cpu," line)
    SkyEnsure();
    int sv = g_skyGameSec[hi] ? 1 : 0;   // (1.98l: our variant for its kind)
    if (!g_skyPSk[sv] || !g_skyCb || !g_skyW || !g_skyS || !g_skyD) return ps;
    g_skyPS = g_skyPSk[sv]; g_cloudPS = g_cloudPSk[sv]; g_csPS = g_csPSk[sv]; g_resolvePS = g_resolvePSk[sv];
    if (g_skyGameSqrt[hi] && g_skyPSk[2]) g_skyPS = g_skyPSk[2];   // (1.98c)
    static bool secSeen;
    if (sv && !secSeen) { secSeen = true; Log("sky: the game's second-layer sky shader drawn (ours instead)"); }
    static DWORD lastLog;
    if (GetTickCount() - lastLog > 30000) { lastLog = GetTickCount(); g_skyDrawLog = true; }
    SkyFill(ctx);
    ctx->PSSetConstantBuffers(11, 1, &g_skyCb);
    ID3D11ShaderResourceView* v[3] = { g_skyW, g_skyS, g_skyD };
    ctx->PSSetShaderResources(47, 3, v);
    PsSmp(ctx, 7, 1, &g_sWrap);
    ctx->PSSetShaderResources(16, 1, &g_probeSrv);   // (1.98m: the reflections' sky)
    g_skyPending = g_cloudPS != 0;   // the draw: the cloud pass first (SkyBeforeDraw)
    g_skyGamePS = ps;
    return g_skyPS;
}

// 1.98h: the views of a frame in the log now and then (their sizes; which is the main one)
static void SkyViewNote(UINT w, UINT h, bool mainV, bool noMain)
{
    static unsigned frame;
    static UINT vw[10], vh[10];
    static bool vm[10], nm;
    static int n;
    static DWORD last;
    if (frame != g_frame) {
        if (n && GetTickCount() - last > 30000) {
            last = GetTickCount();
            char b[400], *p = b;
            for (int k = 0; k < n; ++k) p += sprintf(p, "%s%ux%u %s", k ? ", " : "", vw[k], vh[k], vm[k] ? "main" : "other");
            Log("sky: the game's views a frame (its sky draws): %s; the screen %ux%u%s; SkyViews %.0f", b, g_bbW, g_bbH,
                nm ? " (none of its size the frame before: each as the main one)" : "", g_p[P_SKY_VIEWS].v);
        }
        frame = g_frame; n = 0; nm = noMain;
    }
    if (n < 10) { vw[n] = w; vh[n] = h; vm[n] = mainV; ++n; }
}
// an other view's set: the one of its size, else the longest unused
static CloudSet* SkyOtherSet(UINT w, UINT h)
{
    CloudSet* old = &g_cls[1];
    for (int k = 1; k < 3; ++k) {
        if (g_cls[k].vw == w && g_cls[k].vh == h) return &g_cls[k];
        if (g_cls[k].used < old->used) old = &g_cls[k];
    }
    old->vw = w; old->vh = h;
    return old;
}

// before the sky draw (our shader bound): the same draw into the cloud target, a quarter of the size, with the cloud
// pass's shader; then the sky draw reads it
static void SkyBeforeDraw(ID3D11DeviceContext* ctx, const DrawCall& d)
{
    if (!g_skyPending) return;
    g_skyPending = false;
    ID3D11PixelShader* cur = 0;
    ctx->PSGetShader(&cur, 0, 0);
    if (cur) cur->Release();
    if (cur != g_skyPS) return;
    ++g_skyBeforeN;   // (1.98g: counted)
    ID3D11RenderTargetView* rt[8] = {};
    ID3D11DepthStencilView* ds = 0;
    ctx->OMGetRenderTargets(8, rt, &ds);
    UINT W = 0, H = 0;
    if (rt[0]) {
        ID3D11Resource* r = 0; rt[0]->GetResource(&r);
        ID3D11Texture2D* t = 0; if (r) { r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t); r->Release(); }
        if (t) { D3D11_TEXTURE2D_DESC td; t->GetDesc(&td); W = td.Width; H = td.Height; t->Release(); }
    }
    // 1.98h: the main view: the first of the screen's size a frame (1.98i: as MainTarget: g_rtW is the last sun pass's,
    // its reflections' too, so none matched it and each was taken as the main one); the others (its reflections') by SkyViews:
    // 0 the game's own sky, 1 ours without our clouds, 2 ours with them at the lowest quality, no history, no depth test
    // (the depth bound is the main view's), none of the main view's extras (the cloud shadows, the probe, the wet gloss)
    static unsigned mainFrame, seenFrame;
    static bool mainSeen, noMain;
    if (seenFrame != g_frame) {   // (no view of the picture's size last frame: all as the main one, as before 1.98h)
        bool nm = seenFrame + 1 == g_frame && !mainSeen;
        if (nm && !noMain) Log("sky: no view of the screen's size (%ux%u) last frame: each as the main one", g_bbW, g_bbH);
        noMain = nm; seenFrame = g_frame; mainSeen = false;
    }
    // 2.2.0-dev.18: and of the screen's shape (an AMD player's game drew a 4096x4096 view first every frame: it was taken
    // as the main one, the screen as an other view: its clouds at the lowest quality, no history: big blocks)
    bool oddV = g_bbW && g_bbH && W && fabsf((float)W * MainH() - (float)H * MainW()) > 0.02f * (float)H * MainW();
    bool isMain = W && !(g_bbW && W + 8 < MainW()) && !oddV && mainFrame != g_frame + 1;
    if (isMain) { mainFrame = g_frame + 1; mainSeen = true; }
    bool mainV = isMain || noMain;
    SkyViewNote(W, H, mainV, noMain);
    int views = (int)(g_p[P_SKY_VIEWS].v + 0.5f);
    if (views > 1) views = 1;   // (1.98c: 2 out)
    if (!mainV && views < 2) {   // (SkySubstitute's fill: no cloud picture)
        if (views <= 0 && g_skyGamePS) oPSSetShader(ctx, g_skyGamePS, 0, 0);
        for (int k = 0; k < 8; ++k) if (rt[k]) rt[k]->Release();
        if (ds) ds->Release();
        return;
    }
    CloudSet* cs = mainV ? &g_cls[0] : SkyOtherSet(W, H);
    g_cl = cs; g_clOther = !mainV;
    cs->used = g_frame;
    // the cloud picture's size: a quarter, half, 80% or all of the screen's
    static const float kRes[4] = { 0.25f, 0.5f, 0.8f, 1.0f };
    int ri = (int)(g_p[P_SKY + 14].v + 0.5f);
    float sc = kRes[ri < 0 ? 0 : ri > 3 ? 3 : ri];
    if (!mainV && sc > 0.5f) sc = 0.5f;   // 1.98r: the game's other views (SkyViews 2): half at most (whole pixels)
    UINT cw = (UINT)ceilf(W * sc), ch = (UINT)ceilf(H * sc);
    if (W && (cw != cs->w || ch != cs->h || !cs->tex[0])) {
        ID3D11DeviceChild* old[9] = { cs->srv[0], cs->rtv[0], cs->tex[0], cs->srv[1], cs->rtv[1], cs->tex[1], cs->cmSrv, cs->cmRtv, cs->cmTex };
        for (int k = 0; k < 9; ++k) if (old[k]) old[k]->Release();
        cs->srv[0] = cs->srv[1] = 0; cs->rtv[0] = cs->rtv[1] = 0; cs->tex[0] = cs->tex[1] = 0; cs->cmSrv = 0; cs->cmRtv = 0; cs->cmTex = 0;
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = cw; td.Height = ch; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; td.SampleDesc.Count = 1;
        td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        for (int k = 0; k < 2; ++k)
            if (SUCCEEDED(NlTex2D(__FILE__, __LINE__, &td, 0, &cs->tex[k]))) { g_dev->CreateRenderTargetView(cs->tex[k], 0, &cs->rtv[k]); g_dev->CreateShaderResourceView(cs->tex[k], 0, &cs->srv[k]); }
        td.Width = cs->cmW = (cw + 1) / 2; td.Height = cs->cmH = (ch + 1) / 2;
        if (SUCCEEDED(NlTex2D(__FILE__, __LINE__, &td, 0, &cs->cmTex))) { g_dev->CreateRenderTargetView(cs->cmTex, 0, &cs->cmRtv); g_dev->CreateShaderResourceView(cs->cmTex, 0, &cs->cmSrv); }
        cs->w = cw; cs->h = ch;
        cs->hist = false;
        ++g_skyRemakeN;   // (1.98g: counted)
    }
    ID3D11RenderTargetView* curRtv = cs->rtv[cs->cur];
    ID3D11ShaderResourceView* curSrv = cs->srv[cs->cur];
    ID3D11ShaderResourceView* prevSrv = cs->srv[cs->cur ^ 1];
    // this frame's camera / viewProjection, copied on the GPU from the sky VS's constants (cb1[7..14])
    bool vpOk = false;
    {
        ID3D11Buffer* vcb = 0;
        ctx->VSGetConstantBuffers(1, 1, &vcb);
        if (vcb && cs->vpBuf[0] && cs->vpBuf[1]) {
            D3D11_BUFFER_DESC bd;
            vcb->GetDesc(&bd);
            if (bd.ByteWidth >= 240) {
                D3D11_BOX box = { 112, 0, 0, 240, 1, 1 };
                ctx->CopySubresourceRegion(cs->vpBuf[cs->cur], 0, 0, 0, 0, vcb, 0, &box);
                vpOk = true;
            }
        }
        if (vcb) vcb->Release();
    }
    if (!vpOk || !mainV) cs->hist = false;   // (an other view: none: one of them may be a cube's faces by turns)
    bool ok = W && curRtv && curSrv && vpOk && cs->cmRtv && g_resolvePS;
    // the shadow map's place: around the camera, on whole texels (no swimming)
    // 1.96o: the map drawn every other frame, its place moved only with it (readers keep the one it was drawn for: 6.4 km
    // across, the camera a few metres off it at most; the clouds' shadows move slowly)
    static bool csDrawn;
    bool csNow = mainV && (!csDrawn || !(g_frame & (g_nightF > 0.7f ? 3 : 1)));   // (1.98b: at night, the moon's faint ones, every 4th)
    if (csNow) {
        g_csOrigin[0] = floorf(g_cam[3][0] / kCsTexel) * kCsTexel - 128 * kCsTexel;
        g_csOrigin[2] = floorf(g_cam[3][2] / kCsTexel) * kCsTexel - 128 * kCsTexel;
        g_csOrigin[1] = g_cam[3][1];
    }
    if (mainV) {
        g_csOk = ok && g_csRtv && g_csPS;
        if (!g_csOk) csDrawn = false;
        g_skyDepthOk = g_air.depth != 0;
        g_clMainOk = ok ? g_frame + 1 : 0;   // (2.2.0-dev.397: SkyCloudNow)
    }
    SkyFill(ctx, ok ? W : 0, ok ? H : 0);
    ctx->PSSetConstantBuffers(11, 1, &g_skyCb);
    PsSmp(ctx, 8, 1, &g_sText);
    if (ok) {
        UINT nvp = 16;
        D3D11_VIEWPORT vp[16];
        ctx->RSGetViewports(&nvp, vp);
        ID3D11BlendState* bs = 0; float bf[4]; UINT bm;
        ctx->OMGetBlendState(&bs, bf, &bm);
        ID3D11ShaderResourceView* none[4] = {};
        ctx->PSSetShaderResources(10, 4, none);
        ctx->OMSetBlendState(0, 0, 0xffffffff);
        ID3D11ShaderResourceView* in[3] = { cs->vpSrv[cs->cur], cs->vpSrv[cs->cur ^ 1], prevSrv };
        ctx->PSSetShaderResources(11, 3, in);
        // the march: an eighth of the size; its pixel centres on this frame's quarter-size pixel of each 2x2
        OmSet(ctx, 1, &cs->cmRtv, 0);   // (the game's depth unbound: it can be read now)
        ctx->PSSetShaderResources(15, 1, mainV ? &g_air.depth : none);   // the scene's depth: skip what the city hides
        PsSmp(ctx, 9, 1, &g_sPoint);
        bool cHalf = mainV && g_p[P_SKY_HALF].v > 0.5f;   // 2.1.0: half the march's width (SK11.w)
        D3D11_VIEWPORT mv = { 0, 0, cHalf ? (float)((cs->cmW + 1) / 2) : cw * 0.5f, ch * 0.5f, 0, 1 };   // (1.98r: the picture's whole size: 512 x 80 % left its last column empty: a seam)   // half the cloud picture: the 2x2 shift is in the shader
        ctx->RSSetViewports(1, &mv);
        int skyTest = (int)(g_p[260].v + 0.5f);   // 1.96n: SkyTest
        if (mainV) ProfMark(ctx, PR_CLOUDS, 0);   // (1.96f: timed; 1.98h: the main view's)
        oPSSetShader(ctx, g_cloudPS, 0, 0);
        if (skyTest != 1) Replay(ctx, d);
        // the resolve: the quarter-size picture
        OmSet(ctx, 1, &curRtv, 0);
        ctx->PSSetShaderResources(14, 1, &cs->cmSrv);
        D3D11_VIEWPORT cv = { 0, 0, (float)cw, (float)ch, 0, 1 };
        ctx->RSSetViewports(1, &cv);
        oPSSetShader(ctx, g_resolvePS, 0, 0);
        if (skyTest != 1) Replay(ctx, d);
        if (mainV) ProfMark(ctx, PR_CLOUDS, 1);
        ctx->PSSetShaderResources(14, 2, none);
        // the cloud-shadow map
        if (g_csOk && csNow && skyTest != 2) {
            csDrawn = true;
            OmSet(ctx, 1, &g_csRtv, 0);
            D3D11_VIEWPORT sv = { 0, 0, 256, 256, 0, 1 };
            ctx->RSSetViewports(1, &sv);
            ProfMark(ctx, PR_CSHADOW, 0);
            oPSSetShader(ctx, g_csPS, 0, 0);
            Replay(ctx, d);
            ProfMark(ctx, PR_CSHADOW, 1);
        }
        if (mainV) {
            CsSunHere(ctx);   // (1.93: for the game's corona)
            ProfMark(ctx, PR_PROBE, 0);
            if (skyTest != 3) SkyProbePass(ctx, d);   // 1.46: the sky probe for the reflections (a face a frame)
            ProfMark(ctx, PR_PROBE, 1);
            WetGlossPass(ctx, d, W, H, cs->vpSrv[cs->cur]);   // the game's gloss before its lighting (gamewet.inc)
        }
        oPSSetShader(ctx, g_skyPS, 0, 0);
        ctx->PSSetShaderResources(120, 1, mainV ? &g_expoSrv : none);   // 2.1.0: the game's exposure (SkyKeepColour)
        OmSet(ctx, 8, rt, ds);
        ctx->RSSetViewports(nvp, vp);
        ctx->OMSetBlendState(bs, bf, bm);
        if (bs) bs->Release();
        ctx->PSSetShaderResources(13, 1, none);
        ctx->PSSetShaderResources(10, 1, &curSrv);
        cs->hist = cHalf;   // 1.98j: no history (as before 1.98h): with it the clouds shook, the buildings' edges smeared
                            // up into them and their rims grew (the user, 2026-10-26); 2.1.0: SkyCloudHalf's half of it
        cs->cur ^= 1;
        if (mainV) {
            ProfMark(ctx, PR_SKYDRAW, 0);   // (1.96f: the sky draw itself, ended in AfterDraw)
            g_skyDrawTimed = true;
        }
    }
    g_cl = &g_cls[0]; g_clOther = false;   // (SkyFill's others: the main view's)
    for (int k = 0; k < 8; ++k) if (rt[k]) rt[k]->Release();
    if (ds) ds->Release();
}

// weather presets: cover, type, cirrus, rain, cloud shadows
static void SkyApplyWeather(int k)
{
    static const float W[7][5] = {
        { 0, 0, 0, 0, 0 },                 // custom
        { 0.12f, 0.5f, 0.35f, 0, 0.85f },  // clear: a few small cumulus, some cirrus
        { 0.4f, 0.55f, 0.2f, 0, 0.85f },   // fair: cumulus
        { 0.65f, 0.6f, 0.1f, 0.15f, 0.85f },  // cloudy
        { 1.0f, 0.12f, 0, 0.35f, 0.9f },   // overcast: a stratus sheet
        { 0.95f, 0.95f, 0, 1.0f, 1.0f },   // storm: tall dark rain clouds (1.72: denser: 0.85 cover, 0.95 shadows)
        { 0.05f, 0.5f, 0.9f, 0, 0.85f },   // cirrus
    };
    if (k <= 0 || k > 6) return;
    g_p[P_SKY + 2].v = W[k][0]; g_p[P_SKY + 9].v = W[k][1]; g_p[P_SKY + 10].v = W[k][2]; g_p[P_SKY + 11].v = W[k][3]; g_p[P_SKY + 8].v = W[k][4];
}
