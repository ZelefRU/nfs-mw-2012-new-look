// NewLook: replaces the sun part of the game's deferred sun pass.
// Runs right after the game's own sun pass, with the game's vertex shader, viewport and
// constant buffers still bound. tDest is a copy of what the game's pass produced; we take the
// game's sun light out of it again (recomputed exactly like the game does it) and put it back
// with better shadows, contact shadows and ambient occlusion.

cbuffer GameGlobal : register(b0) { float4 G[64]; }   // the game's gGlobalCB (layout per variant)
cbuffer GameObject : register(b1) { float4 O[8]; }    // the game's gObjectCB

cbuffer LightCB : register(b5)
{
    int4 L0;     // KeyLightColour, KeyLightDirection, ShadowMap_Constants, ShadowMap_Constants2 (float4 index)
    int4 L1;     // ShadowMap_ConstantsArray[4] (-1 = 1-tap variant), ShadowMap_ScaleOffset, WorldToLight0, ViewPosition
    int4 L2;     // deferred_cameraDirection, mask settings (gObjectCB, -1 = none), flags, view mode
    float4 Size; // render target w, h, shadow atlas w, h
    float4 P0;   // contact strength, contact length (m), contact thickness (m), sun size (x real sun)
    float4 P1;   // min blur (texels), max blur (texels), AO strength, AO radius (m)
    float4 P2;   // ambient scale, sun scale, contact bias (m), frame counter
    float4 P3;   // sharp distance (m), shadow darkness, sky tint in shadow, sun warmth
    float4 P4;   // ambient tint (warm > 0 > cool), haze amount, haze height (m), sun glow
    float4 P5;   // light shafts, haze blue, -, half-res result available
    float4 P6;   // bounce light strength, bounce radius (m), previous frame available (camera + lit scene), bounce history available
    float4 P7;   // bounce from all lights (1) or the sun only (0), history weight, lamp light distance limit (m), bounce texture bound
    float4 P8;   // lamp light strength, lamp detection threshold (x average brightness), lamp light radius (m), map lamps by day (0..1)
    float4 P9;   // lamp shadows (0..1), lamp shadow thickness (m), night ambient (0..1), lamp size for shadow maps (m, 0 = no maps)
    float4 P10;  // our soft sun shadows (1) or the game's (0), lamp light texture ready (t35), its width, height
    float4 P11;  // sky occlusion strength, its radius (m), car paint reflections, puddles
    float4 P12;  // reflections (strength), wet ground (0..1), reflection distance (m), reflection history available
    float4 P13;  // reflection target size / frame size (x, y), reflection target size (pixels)
    float4 P14;  // lamp glow in the air, city glow in the night haze, haze brightness, our sun shadows' mask bound (t58, t59)
    float4 P15;  // headlight beams (strength; 0 = none this frame), headlight shadow map there, beam length (m),
                 // 1.98e: the lamp pass at half size, split (the pixel's strongest lamp whole in the sun pass)
    float4 P16;  // modern lighting (1) or the game's (0), dielectric reflectance (x 4%), sky reflections, roughness scale
    float4 P17;  // relief: strength, depth scale, reach (m), -
    float4 P18;  // our sun (SunPath, 1.30): its direction (light -> scene), its light (0 below the horizon .. 1)
    float4 P19;  // its colour; on (1)
    float4 P20;  // the game's key light's share (1 at night: the moon; 0 by day: ours instead); it with our maps (1); the haze's sky light; the reflections' ray length
    float4 P21;  // 1.39: x = our sky's panorama (t67) for the reflections; 1.40: y = wet ground other than roads (x); 1.41: z = the panorama's fading a frame; 1.43: w = rays jittered
    float4 P22;  // 1.43: x = highlights' anti-shimmer, y = wet stones' relief kept, z = bright dots cut (x spread), w = smoothing (0 none, 1 by gloss, 2 always)
    float4 P23;  // 1.43: x = reflections' history (x); 1.44: y = wet ground's reflections' sharpness (its gloss); 1.45: z = the sky's level now
    float4 P24;  // 1.46: x = the reflections' history held to this frame's (x its spread), y = the sky probe there (t68); 1.47: z = the scene before the effects (t70); 1.49: w = the AO's history (t71)
    float4 P25;  // 1.66 (options to compare): x = sky occlusion cosine-weighted, y = AO multi-bounce, z = AO visibility bitmask; w = 1.96g SsrEdges
    float4 P26;  // 1.67: the reflected sky off screen: x = brightness, y = source (0 auto, 1 seen, 2 probe matched, 3 probe raw), z = the probe's colour match, w = the seen sky kept by the sky's level
    float4 P27;  // 1.70: car paint: x = clear coat, y = the colour's highlight soft, z = metallic flakes (the player's car)
    float4 P28;  // 1.74: x = the car's simulated drops there (t73 .. t76), y z w = fine beads blown off: top, sides, front / back
    float4 P29;  // 1.75: x = seconds (real time, wrapped at an hour)
    float4 P30, P31, P32, P33;   // 1.83: rain falling (rainfall.inc): see VS_Rain
    float4 P34;  // 1.98v: y = SkyOvercastLight (the light under a thick deck); 1.98f: x = PerfTest, the pass profile's A / B tests (out before a release): 1 relief without its sky part,
                 // 2 without its sun part, 3 lamps split: no full-size fallback, 4 by distance alone, 5 no strongest lamp
                 // at full size, 6 no bounce fetch in the sun pass
    float4 P35;  // 1.98c: the river (water.inc, t91): x = its target this frame, y = its waves in the reflections, z = strength, w = gloss
    float4 P36;  // 1.98c: x = the game's cube round the player's car (t92) for the reflections' misses on paint, y = how much,
                 // z = the cars' paint mask this frame (t93), w = the player's car's paint told in it (< 0)
    float4 P37;  // 1.98c: the player's car's paint finish: x = kind (0 none, 1 colour, 2 pearl, 3 colour shift, 4 candy, 5 chrome, 6 satin,
                 // 7 matte, 8 matte metallic), y = strength,
                 // z = hue (0: the car's own)
    float4 P38;  // 1.98c: x = the finish colour's brightness, y = its saturation
    float4 P39;  // 2.1.0: x = this draw on the checkerboard (into a target half as wide), y = that target's width (PS_CbFill),
                 // z = the half-res pass's samples over 2 frames (HalfChecker: sky occlusion's directions, bounce's samples),
                 // w = flags: 1 the sun mask's taps over 2 frames (SunMaskHalf), 2 relief's sky part 2 directions (ReliefSky2),
                 // 4 the reflections' early out (SsrEarlyOut); x in PS_SSRApply: its own texel only (SsrApplyOne)
};
int PerfT() { return (int)(P34.x + 0.5); }
int CarT() { return (int)(P34.z + 0.5); }   // 1.98c: CarTest (cars' colours under a deck: 5 the old sun, 6 no sky light change, 7 cars untouched)
// the key light our other passes use: by day ours (its light faded at the horizon), at night the game's (the moon)
float3 SunLd() { return (P19.w > 0.5 && P20.x < 0.5) ? P18.xyz : G[L0.y].xyz; }
float3 SunLc() { return P19.w > 0.5 ? P19.rgb * P18.w + G[L0.x].xyz * P20.x : G[L0.x].xyz; }

// Lamps found in the image (street lights, signs, windows, headlights), kept in world space by the plugin.
// Up to 256 lamps a frame, in a buffer (t33): per lamp [3k] xyz world position, w = (1 if from the lamp map, fades by day)
// + 2 x (the zones that act on it); [3k+1] rgb intensity (radiance x area), w = the zones it is in; [3k+2] x = its
// shadow map slot (-1 none).
// Screen tiles (t31, t32: 256 bits each, one bit per lamp): the lamps whose light reaches the tile (PS_Tiles).
Buffer<float4> tLamps : register(t33);
Texture2D<uint4> tTileA : register(t31);
Texture2D<uint4> tTileB : register(t32);
// 1.96j: the same tiles, only the lamps whose light can reach the tile's surfaces (its pixels' distances): for LampShade;
// the glow in the air keeps the tiles above (it lights the air in front of the surfaces too)
Texture2D<uint4> tTileC : register(t81);
Texture2D<uint4> tTileD : register(t82);
Texture2D<uint4> tTileE : register(t83);   // 1.96k: the lamps whose glow reaches the tile's view rays (LampGlow)
Texture2D<uint4> tTileF : register(t84);
Texture2D<float> tPaintMask : register(t93);   // 1.98c: the cars' paint (water.inc): 1 where the game drew paint
TextureCube<float4> tCarCube : register(t92);   // 1.98c: the game's cube drawn round the player's car (skyrefl.inc)
Texture2D<float4> tWater : register(t91);   // 1.98c: the river (water.inc): its normal (x 0.5 + 0.5), its distance (0: none)
Texture2D<float4> tTileZ : register(t90);   // 1.98f: PS_TileZ's 8 x 8 blocks: nearest, furthest surface (m), sky in (1), -
Texture2D<float2> tGrassM : register(t85);
Texture2D<float4> tGrassMap : register(t86);   // 1.97o: the lawns from above (grass.inc's map A: height x lawn, seen, lawn, -)
Buffer<float4> tGrassMapAt : register(t87);    // its corner x, z, 1 / extent, on (unbound: 0)   // 1.97k: the lawns (grass.inc): x > 0 soft ground, y its depth (unbound: 0)
// 4 entries a lamp: position (w: map flag + 2 x zones acting), colour (w: zones it is in), x = shadow map slot (-1 none,
// -2 a car's light), y = its own light radius (0: the global one), z = 1 for a car's light (no glow in the air);
// d = a spot's direction (lamp -> lit points) and the cosine of its cone (w = 0: all around).
float4 LampP(int k) { return tLamps.Load(4 * k); }
float4 LampC(int k) { return tLamps.Load(4 * k + 1); }
float4 LampX(int k) { return tLamps.Load(4 * k + 2); }
float4 LampD(int k) { return tLamps.Load(4 * k + 3); }
// a lamp's light at a point (direction l: point -> lamp): its own radius window and the spot's cone
float LampWindow(float4 LX, float4 LD, float r2, float3 l)
{
    float R2 = LX.y > 0 ? LX.y * LX.y : P8.z * P8.z;
    float f = saturate(1 - r2 / R2);
    f *= f;
    if (LD.w > 0) { float c = saturate((dot(-l, LD.xyz) - LD.w) / (1 - LD.w)); f *= c * c; }
    return f;
}
// Lamp shadow maps (lampshadow.inc): 5 faces a lamp (+x -x +z -z -y), the game's depth (z = a + b / d), 256 x 256.
Texture2DArray<float> tLampSM : register(t34);
#define kLsTan 1.08
#define kLsNear 0.1
cbuffer LampCB : register(b6)
{
    int4 LampN;           // x = count, y z = screen tiles across / down
    float4 LampTgt[2];    // lamp editor targets: [0] the map lamp Shift+J deletes, [1] the found lamp Shift+K adds (w = 1 if any)
    float4 LampSel;       // selected map lamp: xyz, w = arrow length (0 = none)
    float4 LampUI;        // mouse cursor uv, arrow being dragged (1..3), arrow under the cursor (1..3)
    float4 LampScr;       // x = shown height of a target pixel / its width (the game renders 2x taller)
    float4 LampObj;       // the selected lamp's game object position (w = 1 if it is connected)
    // light zones (tunnels, garages): light from outside a zone does not get in, light from inside does not get out
    float4 ZoneC[16];     // centre, w = turn about the vertical (radians)
    float4 ZoneH[16];     // half sizes, w = soft edge width (m)
    int4 ZoneN;           // x = count, y = the selected one (-1 none)
};

// how much a point is inside a zone: 1 inside, 0 outside, a 1 m soft edge
float ZoneIn(int z, float3 world)
{
    float3 d = world - ZoneC[z].xyz;
    float sn, cs;
    sincos(ZoneC[z].w, sn, cs);
    float3 l = float3(d.x * cs - d.z * sn, d.y, d.x * sn + d.z * cs);
    float3 o = abs(l) - ZoneH[z].xyz;
    return saturate(0.5 - max(o.x, max(o.y, o.z)) / max(ZoneH[z].w, 0.1));
}
#define SharpM P3.x

#define F_SHADOW   1
#define F_SPEC     2
#define F_ADD      4
#define F_CLOUD    8
#define F_CMPGREAT 16
#define F_LAMBERT  32
#define F_ASHIKH   64
#define F_VFX      128
#define F_AIRLATER 256   // the air is drawn later, after the transparents (PS_Air)

Texture2D<float4> tDest    : register(t16);
Texture2D<float4> tDepth   : register(t17);
Texture2D<float4> tNormal  : register(t18);
Texture2D<float4> tDiffuse : register(t19);
Texture2D<float4> tSpec    : register(t20);
Texture2D<float4> tAdd     : register(t21);
Texture2D<float>  tShadow  : register(t22);
Texture2D<float4> tCloud   : register(t23);
Texture2D<float4> tVfx     : register(t24);   // particle (smoke) shadows
Texture2D<float4> tHalf    : register(t25);   // half-res pass: ao, shafts, contact, distance
Texture2D<float4> tGI      : register(t26);   // half-res bounce light, blurred: rgb, distance
Texture2D<float4> tGIRaw   : register(t27);   // half-res bounce light before the blur
Texture2D<float4> tCamPrev : register(t28);   // previous frame's view ray record (4x2): A, B, C, camera position
Texture2D<float4> tRadPrev : register(t29);   // previous frame's lit scene, half res: rgb, distance (mips: average)
Texture2D<float4> tGIHist  : register(t30);   // previous frame's bounce light: rgb, distance
Texture2D<float4> tLampLight : register(t35); // this frame's lamp light (PS_Lamps, at the shown resolution)
Texture2D<float4> tSsr     : register(t36);   // half-res reflections: rgb (x confidence), distance
Texture2D<float2> tSsrAux  : register(t69);   // 1.46: the ray's gloss, its length to what it found (1000: the sky). (1.42 .. 1.45 put
                                              // the gloss on w, x 1e5: past FP16's 65504: no smoothing by depth, no history at all)
TextureCube tSkyProbe      : register(t68);   // 1.46: our sky all around (sky.inc: a cube from the sky's own draw, a face a frame)
Texture2D<float4> tRefl    : register(t37);   // this frame's whole lit scene, half res, with mips (reflection source)
Texture2D<float4> tSsrHist : register(t38);   // the previous frame's smoothed reflections: rgb, distance
Texture2D<float4> tSkyPano : register(t67);   // 1.39: our sky as seen, all around (azimuth across, 90 .. -10 deg up; a = seen)
Texture2D<float4> tSsrHit  : register(t88);   // 1.98: the reduced reflections' hits: uv, the ray's start distance, mip x 64 + conf (w < 0: none sharp)
Texture2D<float4> tSsrDet  : register(t89);   // 1.98: the sharp reflections' detail at full size (added to the upsampled ones; unbound: 0)
Texture2D<float4> tScene   : register(t39);   // this frame's lit scene at full size (sharp reflections; 1.47: before the game's effects)
Texture2D<float4> tEarly   : register(t70);   // 1.47: the scene before the game's effects (glass, halos, sprites), for the snapshot's [1]
Texture2D<float4> tCamCur  : register(t40);   // this frame's camera record (t28 holds the previous one there)

// which surfaces reflect (0..1): glossy ones; dry ones need more gloss; walls only glass-like gloss (windows), so
// bump-mapped facades do not shimmer
// car paint (clear coat): the game's G-buffer gives nearly everything a high gloss (N.w ~0.9: concrete, asphalt too);
// what marks paint (and chrome, glass) is a bright specular colour (roads and walls: near black)
float PaintOf(float4 Sp) { return P11.z * saturate((dot(Sp.rgb, float3(0.2126, 0.7152, 0.0722)) - 0.1) * 5); }
float SsrVis(float gloss, float ny, float wet)
{
    float thr = ny < -0.5 ? 0.85 : abs(ny) < 0.5 ? 0.78 : lerp(0.55, 0.35, saturate(wet * 2));   // ceilings: as walls
    return saturate((gloss - thr) / 0.2);
}

// The lamp light of a pixel from the smaller lamp light texture: its 4 nearest texels, weighted by place (bilinear) and
// by how close their surface's distance is to this pixel's (no light from the background on an object's edge).
Texture2D<float4> tGlow : register(t41);
Texture2D<float4> tLampBest : register(t42);   // the strongest lamp of a pixel: index + 1, its shadow x zone factor   // the lamps' glow in the air (PS_Lamps' second target), added with the air
float3 LampTexAt(Texture2D<float4> tl, float2 uv, float dist);
float3 LampLightAt(float2 uv, float dist) { return LampTexAt(tLampLight, uv, dist); }
float3 GlowAt(float2 uv, float dist) { return LampTexAt(tGlow, uv, dist); }
float3 LampTexAt(Texture2D<float4> tl, float2 uv, float dist)
{
    float2 sz = P10.zw;
    float2 p = uv * sz - 0.5;
    float2 f = frac(p);
    int2 b = (int2)floor(p);
    float3 acc = 0;
    float ws = 0, wb0 = 0;
    float3 nearest = 0;
    float tol = 0.015 * dist + 0.08;
    [unroll] for (int k = 0; k < 4; ++k) {
        int2 o = int2(k & 1, k >> 1);
        float4 t = tl.Load(int3(clamp(b + o, int2(0, 0), (int2)sz - 1), 0));
        float wb = (o.x ? f.x : 1 - f.x) * (o.y ? f.y : 1 - f.y);
        float w = wb * exp2(-abs(t.w - dist) / tol);
        acc += t.rgb * w; ws += w;
        if (wb > wb0) { wb0 = wb; nearest = t.rgb; }
    }
    return ws > 1e-4 ? acc / ws : nearest;   // no texel of this surface around: the nearest one
}

SamplerComparisonState sCmp : register(s10);
SamplerState sPoint : register(s11);
SamplerState sWrap  : register(s12);
SamplerState sLin   : register(s13);

struct PSIn
{
    float4 pos : SV_Position;
    float4 t0  : TEXCOORD0;   // xy = screen uv
    float4 t1  : TEXCOORD1;   // view ray: rel = t1.xyz / (depth - t1.w)
};

struct PSOut
{
    float4 c : SV_Target0;
#ifdef BLEND_OUT
    float4 k : SV_Target1;   // dual-source blending: result = c + dest * k (no copy of the frame needed)
#endif
#ifdef WRITE_DEPTH
    float d : SV_Depth;
#endif
};

static const float2 kPoisson[16] = {
    float2(-0.94201624, -0.39906216), float2(0.94558609, -0.76890725), float2(-0.09418410, -0.92938870),
    float2(0.34495938, 0.29387760),   float2(-0.91588581, 0.45771432),  float2(-0.81544232, -0.87912464),
    float2(-0.38277543, 0.27676845),  float2(0.97484398, 0.75648379),   float2(0.44323325, -0.97511554),
    float2(0.53742981, -0.47373420),  float2(-0.26496911, -0.41893023), float2(0.79197514, 0.19090188),
    float2(-0.24188840, 0.99706507),  float2(-0.81409955, 0.91437590),  float2(0.19984126, 0.78641367),
    float2(0.14383161, -0.14100790)
};

float Ign(float2 p)  // interleaved gradient noise, changes a little every frame
{
    p += P2.w * float2(5.588238, 5.588238);
    return frac(52.9829189 * frac(dot(p, float2(0.06711056, 0.00583715))));
}

// 2.1.0: the checkerboard. A costly pass (the half-res pass, the reflections' rays) drawn into a target half as wide:
// each of its texels is one of the 2 pixels it stands for, the left one or the right one by the pair of rows and the
// frame (CbOff), so each pixel is drawn every other frame; PS_CbFill puts them back at full width (the other ones from
// their neighbours) and the passes' history settles them. CbMove moves the interpolants onto that pixel: the pass's own
// maths (its derivatives, Size) holds in the narrow target's pixels (the move is the same in a 2x2 quad: exact
// derivatives). CbPix: the pixel's place on the full-width target (the noise, the patterns).
int CbOff(int y) { return ((y >> 1) + (int)P2.w) & 1; }
void CbMove(inout PSIn i)
{
    float4 a = ddx(i.t0), b = ddx(i.t1);
    float s = P39.x > 0.5 ? (CbOff(int(i.pos.y)) - 0.5) * 0.5 : 0;
    i.t0 += a * s; i.t1 += b * s; i.pos.x += s;
}
float2 CbPix(PSIn i) { return P39.x > 0.5 ? float2(i.pos.x * 2, i.pos.y) : i.pos.xy; }

float CmpTap(float2 uv, float z)
{
    return tShadow.SampleCmpLevelZero(sCmp, uv, z);
}

bool IsBlocker(float stored, float z)
{
    return (L2.z & F_CMPGREAT) ? (stored > z) : (stored < z);
}

// Where does world-relative direction `dir` (from the camera) land on screen? Solves
// t1 + X*dx + Y*dy = s*dir using the screen derivatives of the (affine) view ray.
bool Project(float3 dir, float4 ray, float4 X, float4 Y, float sgn, out float2 dpix, out float4 rayAt)
{
    float3 c0 = X.xyz, c1 = Y.xyz, c2 = -dir, b = -ray.xyz;
    float3 c12 = cross(c1, c2);
    float det = dot(c0, c12);
    dpix = 0;
    rayAt = ray;
    if (abs(det) < 1e-12) return false;
    float dx = dot(b, c12) / det;
    float dy = dot(c0, cross(b, c2)) / det;
    float s  = dot(c0, cross(c1, b)) / det;
    dpix = float2(dx, dy);
    rayAt = ray + X * dx + Y * dy;
    return s * sgn > 0;   // same side as the pixel's own ray (t1 = (depth - w) * rel)
}

// Scene distance from the camera at a pixel offset; also how far along the ray the sample sits.
float SceneDist(float2 pix, float4 rayAt)
{
    float2 uv = pix / Size.xy;
    if (any(uv < 0) || any(uv > 1)) return -1;
    float z = tDepth.SampleLevel(sPoint, uv, 0).x;
    float d = z - rayAt.w;
    if (abs(d) < 1e-9) return -1;
    return length(rayAt.xyz / d);
}

// 1.65: Project for the points of one ray q = o + d t, set up once: its solve's determinant and numerators are triple
// products, linear in q, so per point they are a + b t each (the same result with a tenth of the arithmetic). The marches
// below also read all their depth samples together (unrolled, no early exit; the first hit still decides): one after
// another, each waiting for the last, the reads' latency was most of their cost (PS_Lamps 6.6 -> 4.9 ms at 1440p).
struct RayProj { float2 pd, px, py; float ns; };
RayProj ProjSetup(float3 o, float3 d, float4 ray, float4 X, float4 Y, float sgn)
{
    RayProj r;
    float3 XY = cross(X.xyz, Y.xyz), RY = cross(ray.xyz, Y.xyz), XR = cross(X.xyz, ray.xyz);
    r.pd = -float2(dot(o, XY), dot(d, XY));
    r.px = float2(dot(o, RY), dot(d, RY));
    r.py = float2(dot(o, XR), dot(d, XR));
    r.ns = -dot(ray.xyz, XY) * sgn;
    return r;
}
// as Project(o + d t, ray, X, Y, sgn, dpix, rayAt)
bool ProjAt(RayProj r, float t, float4 ray, float4 X, float4 Y, out float2 dpix, out float4 rayAt)
{
    float det = r.pd.x + r.pd.y * t, id = 1 / det;
    dpix = float2(r.px.x + r.px.y * t, r.py.x + r.py.y * t) * id;
    rayAt = ray + X * dpix.x + Y * dpix.y;
    return abs(det) >= 1e-12 && r.ns * id > 0;
}

// Sun visibility (1 = lit) at any world point, from the game's cascaded shadow map (one tap).
float SunVisibility(float3 world)
{
    int w = L1.z;
    float3 ls = world.y * G[w + 1].xyz + world.x * G[w].xyz + world.z * G[w + 2].xyz + G[w + 3].xyz;
    float4 so0 = G[L1.y], so1 = G[L1.y + 1], so2 = G[L1.y + 2];
    float2 cA = ls.xy, cB = ls.xy * so0.xy + so1.xy, cC = ls.xy * so0.zw + so2.xy;
    float3 sc;
    if (max(abs(cA.x), abs(cA.y)) < 0.99) sc = float3(cA * float2(0.5, -0.166667) + float2(0.5, 0.166667), ls.z);
    else if (max(abs(cB.x), abs(cB.y)) < 0.99) sc = float3(cB * float2(0.5, -0.166667) + float2(0.5, 0.5), ls.z + so1.z);
    else if (max(abs(cC.x), abs(cC.y)) < 0.99) sc = float3(cC * float2(0.5, -0.166667) + float2(0.5, 0.833333), ls.z + so2.z);
    else return 1;   // outside every cascade: assume sunlit
    return tShadow.SampleCmpLevelZero(sCmp, sc.xy, sc.z);
}

// Optical depth of exponential height fog between the camera and a point (analytic).
float HazeDepth(float3 rel, float dist, float camY, float density, float heightM)
{
    float h0 = camY, dy = rel.y;
    float f0 = exp(-h0 / heightM);
    float k = abs(dy) > 0.01 ? (1 - exp(-dy / heightM)) / (dy / heightM) : 1;
    return density * dist * f0 * k;
}

// Haze, glow around the sun and light shafts on top of a colour seen at `rel` from the camera.
float MarchShafts(float3 rel, float dist, float noise)
{
    float3 V = rel / max(dist, 1e-3);
    float marchLen = min(dist, 250);
    float acc = 0;
    [loop] for (int m = 0; m < 12; ++m) {
        float t = (m + noise) / 12 * marchLen;
        acc += SunVisibility(G[L1.w].xyz + V * t);
    }
    return lerp(1, acc / 12, P5.x);
}

// Haze, glow around the sun and light shafts: the light the air adds; the colour behind is scaled by hazeT.
// camY: the camera height, passed in (read once per shader: d3dcompiler_47 mis-indexed G[L1.w] here)
// camP: the camera (camY its height); 1.91: the glow round the sun dimmed by our clouds between the camera and the sun
float3 AirLight(float3 rel, float dist, float noise, bool shaftsOn, float shaftsIn, float3 camP, out float hazeT, out float shafts)
{
    float camY = camP.y;
    hazeT = 1;
    shafts = 1;
    if (P4.y <= 0) return 0;
    float3 Lc = SunLc(), Ld = SunLd();
    float3 V = rel / max(dist, 1e-3);
    hazeT = exp(-HazeDepth(rel, dist, camY, P4.y * 0.0006, max(P4.z, 5)));
    if (shaftsIn >= 0) shafts = shaftsIn;               // from the half-res pass
    else if (shaftsOn && P5.x > 0) shafts = MarchShafts(rel, dist, noise);
    float3 warm = float3(1 + 0.18 * P3.w, 1 + 0.02 * P3.w, 1 - 0.30 * P3.w);
    warm /= dot(warm, float3(0.2126, 0.7152, 0.0722));
    float lum = dot(Lc, float3(0.2126, 0.7152, 0.0722));
    float cosT = dot(V, -normalize(Ld));
    float g = 0.75, g2 = g * g;
    float mie = (1 - g2) / (4 * 3.14159 * pow(1 + g2 - 2 * g * cosT, 1.5));     // forward scattering around the sun
    // (1.35: with our sun the sky's light by its height, not its own light: low at dawn the haze went black)
    float lumS = P19.w > 0.5 ? max(lum, P20.z) : lum;
    float3 sky = lerp(float3(1, 1, 1), float3(0.55, 0.72, 1.0), P5.y) * lumS * 0.12 * P14.z;   // blue air light
    // 1.98r: under a thick deck (overcast, storm) the air is lit by the grey cloud deck, not the sun's sky: dimmer and
    // neutral (the far buildings glowed as on a clear evening in a storm, the user)
    float dk = SunDeck();   // (1.98x: was CloudDeck)
    sky = lerp(sky, dot(sky, float3(0.2126, 0.7152, 0.0722)) * float3(0.92, 0.96, 1.04), dk) * lerp(1, 0.35 - 0.15 * SK4.z, dk);   // (1.98t: dimmer: it glowed white)
    // at night the air is lit by the city below (warm): far streets fade into a glowing haze, not into black
    float night = 1 - saturate((lumS - 0.5) / 2);
    float3 city = float3(1.0, 0.72, 0.45) * 0.035 * P14.y * night;
    // (1.91: a glow needs the sun's disc seen: behind a cloud (the cloud shadows' map at the camera), squared, and a
    // thick deck (SkyOvercastSun): little of it; the light the clouds spread is in `sky`)
    float cs = CloudShadow(camP, -normalize(Ld), sWrap);
    mie *= cs * cs * lerp(1, SK12.x * SK12.x, SunDeck());
    return (sky + city) * lerp(0.6, 1, shafts) + Lc * warm * mie * P4.w * 0.25 * shafts;
}

// Depth-aware upsampling of a half-res target (w = distance).
float4 HalfFetch(Texture2D<float4> t, float2 pos, float dist)
{
    float2 hp = pos * 0.5 - 0.5;
    int2 b0 = int2(floor(hp));
    float2 f = hp - b0;
    int2 hmax = int2(Size.xy * 0.5) - 1;
    float4 acc = 0;
    float wsum = 0;
    [unroll] for (int k = 0; k < 4; ++k) {
        int2 o2 = int2(k & 1, k >> 1);
        float4 h = t.Load(int3(clamp(b0 + o2, 0, hmax), 0));
        float wb = (o2.x ? f.x : 1 - f.x) * (o2.y ? f.y : 1 - f.y);
        float wd = 1 / (1e-3 + abs(h.w - dist) / (dist * 0.02 + 0.05));
        acc += h * (wb * wd + 1e-5);
        wsum += wb * wd + 1e-5;
    }
    return acc / wsum;
}

// Contact shadow: short march towards the sun in screen space (1 = lit).
float ScreenContact(PSIn i, float3 rel, float3 n, float3 Ld, float dd, float dist, float noise, float4 X, float4 Y)
{
    if (P0.x <= 0) return 1;
    float3 toL = -normalize(Ld);
    float steps = 12;
    float stepLen = P0.y / steps;
    float3 start = rel + n * P2.z;
    float occ = 0;
    RayProj rp = ProjSetup(start, toL, i.t1, X, Y, dd);
    bool alive = true;
    [unroll] for (int s = 1; s <= 12; ++s) {   // (1.65: read together; the first hit is the highest occ)
        float t = (s - 1 + noise) * stepLen + P2.z;
        float2 dp; float4 rayAt;
        alive = alive && ProjAt(rp, t, i.t1, X, Y, dp, rayAt);
        float2 uv = (i.pos.xy + dp) / Size.xy;
        float d = tDepth.SampleLevel(sPoint, uv, 0).x - rayAt.w;
        alive = alive && all(uv >= 0) && all(uv <= 1) && abs(d) >= 1e-9;
        float diffM = length(start + toL * t) - length(rayAt.xyz / d);
        if (alive && diffM > 0.02 && diffM < P0.z) occ = max(occ, 1 - (s - 1) / steps);
    }
    return 1 - P0.x * occ * saturate(1 - dist / 150.0);
}

float HalfContact(PSIn i, float3 rel, float3 n, float3 Ld, float dd, float dist, float noise, float4 X, float4 Y)
{
    float c = 1;
    [branch] if (dot(n, -Ld) > 0) c = ScreenContact(i, rel, n, Ld, dd, dist, noise, X, Y);
    return c;
}

// Ambient occlusion: a few samples in the hemisphere around the normal (1 = open).
// 1.66 (AOBitmask): ambient occlusion as a visibility bitmask (Therrien, Levesque, Gilet 2023). Per slice (a plane
// through the normal) 32 sectors of the half-circle above the surface, spaced so that each holds the same share of
// cosine-weighted sky ((1 - cos a) / 2 per sector): what a sample covers is the angles from its surface's front to
// its back (the front pushed away from the camera by a thickness), so light passes behind thin things (posts, rails,
// branches) instead of a whole horizon closing above them; the occlusion is the share of sectors set. 2 slices x
// 2 sides x 3 steps (12 depth reads, read together).
uint BitCount(uint v)   // (countbits is shader model 5)
{
    v = v - ((v >> 1) & 0x55555555u);
    v = (v & 0x33333333u) + ((v >> 2) & 0x33333333u);
    return (((v + (v >> 4)) & 0x0F0F0F0Fu) * 0x01010101u) >> 24;
}
float ScreenAOBitmask(PSIn i, float3 rel, float3 n, float dd, float dist, float noise, float4 X, float4 Y)
{
    float3 up = abs(n.y) < 0.99 ? float3(0, 1, 0) : float3(1, 0, 0);
    float3 tx = normalize(cross(up, n)), ty = cross(n, tx);
    float R = P1.w, thick = clamp(R * 0.5, 0.3, 0.5);
    float3 o = rel + n * 0.03;
    float occ = 0;
    [unroll] for (int sl = 0; sl < 2; ++sl) {
        float phi = (sl + noise) * 1.5707963;
        float3 t = tx * cos(phi) + ty * sin(phi);          // the slice: angles from +t (0) over n (pi/2) to -t (pi)
        uint bits = 0;
        [unroll] for (int side = 0; side < 2; ++side) {
            float3 dir = side ? -t : t;
            RayProj rp = ProjSetup(o, dir, i.t1, X, Y, dd);
            [unroll] for (int k = 0; k < 3; ++k) {
                float f = (k + frac(noise * 5.31 + sl * 0.37 + side * 0.61)) / 3;
                float r = R * (0.1 + 0.9 * f * f);
                float2 dp; float4 rayAt;
                bool ok = ProjAt(rp, r, i.t1, X, Y, dp, rayAt);
                float2 uv = (i.pos.xy + dp) / Size.xy;
                float z = tDepth.SampleLevel(sPoint, uv, 0).x - rayAt.w;
                ok = ok && all(uv >= 0) && all(uv <= 1) && abs(z) >= 1e-9;
                float3 S = rayAt.xyz / z;                         // the surface seen there (camera-relative)
                float3 B = S + normalize(S) * thick;              // its back
                float3 dS = S - rel, dB = B - rel;
                // in front of the sample point (it is inside something) and near: it occludes
                ok = ok && length(o + dir * r) - length(S) > 0.02 && dot(dS, dS) < 4 * R * R;
                float aS = atan2(max(dot(dS, n), 0), dot(dS, t)), aB = atan2(max(dot(dB, n), 0), dot(dB, t));
                float u0 = (1 - cos(min(aS, aB))) * 0.5, u1 = (1 - cos(max(aS, aB))) * 0.5;
                uint s0 = (uint)clamp(floor(u0 * 32), 0, 32), s1 = (uint)clamp(ceil(u1 * 32), 0, 32);
                uint cnt = s1 > s0 ? s1 - s0 : 0;
                uint m = cnt >= 32 ? 0xFFFFFFFFu : ((1u << cnt) - 1) << s0;
                if (ok) bits |= m;
            }
        }
        occ += BitCount(bits) / 32.0;
    }
    return 1 - P1.z * saturate(occ * 0.5) * saturate(1 - dist / 200.0);
}

float ScreenAO(PSIn i, float3 rel, float3 n, float dd, float dist, float noise, float4 X, float4 Y)
{
    if (P1.z <= 0) return 1;
    if (P25.z > 0.5) return ScreenAOBitmask(i, rel, n, dd, dist, noise, X, Y);
    float3 up = abs(n.y) < 0.99 ? float3(0, 1, 0) : float3(1, 0, 0);
    float3 tx = normalize(cross(up, n)), ty = cross(n, tx);
    float occ = 0;
    [unroll] for (int a = 0; a < 8; ++a) {
        float ang = (a + noise) * 0.785398;
        float rr = P1.w * (0.3 + 0.7 * frac(a * 0.618 + noise));
        float3 dir = normalize(tx * cos(ang) + ty * sin(ang) + n * (0.4 + 0.5 * frac(a * 0.37 + noise)));
        float3 q = rel + n * 0.03 + dir * rr;
        float2 dp; float4 rayAt;
        if (!Project(q, i.t1, X, Y, dd, dp, rayAt)) continue;
        float sd = SceneDist(i.pos.xy + dp, rayAt);
        if (sd < 0) continue;
        float diffM = length(q) - sd;
        if (diffM > 0.03 && diffM < P1.w * 1.5) occ += 1 - saturate(diffM / (P1.w * 1.5));
    }
    return 1 - P1.z * saturate(occ / 8 * 1.6) * saturate(1 - dist / 200.0);
}

float Lum(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }

// ---- modern lighting (1.08, P16.x): GGX specular (Smith height-correlated visibility, Schlick Fresnel), Burley
// diffuse, and the sky reflected by rough surfaces (split sum). The game shades with normalised Blinn-Phong and a
// specular colour that is nearly black on roads, walls and stone: they had no highlight and no sheen at a grazing
// angle at all. Here every dielectric reflects at least 4% (P16.y x 0.04: stone, asphalt, wood, plastic); the game's
// specular colour is kept where it is stronger (paint, metal, glass). Roughness from the game's gloss exponent
// (power = 2^(11 (1 - a))): GGX alpha = sqrt(2 / (power + 2)), the usual Blinn-Phong match, x P16.w.
float PbrAlpha(float power) { return clamp(sqrt(2 / (power + 2)) * P16.w, 0.03, 1); }
// 1.96h: a pixel at a step in depth: a thing's edge, its neighbour across another surface (the 4 neighbours' distances:
// their second difference near the first, a step, not a slope: a far road stays a slope; and a jump past 3% + 5 cm).
// The normal's pixel-to-pixel spread there is the edge, not bumps: the anti-shimmer below made such pixels rough, and a
// rough reflection there is the blurred bright sky: the white 1-pixel rims round bins, signs, cars (the user found it).
float DepthStep(PSIn i, float depth)
{
    float4 X = ddx(i.t1), Y = ddy(i.t1);
    float2 du = ddx(i.t0.xy), dv = ddy(i.t0.xy);
    float dd = depth - i.t1.w;
    if (abs(dd) < 1e-9) return 0;
    float dist = length(i.t1.xyz / dd);
    float4 zs = float4(tDepth.SampleLevel(sPoint, i.t0.xy - du, 0).x, tDepth.SampleLevel(sPoint, i.t0.xy + du, 0).x,
                       tDepth.SampleLevel(sPoint, i.t0.xy - dv, 0).x, tDepth.SampleLevel(sPoint, i.t0.xy + dv, 0).x);
    float4 dn;
    dn.x = length((i.t1.xyz - X.xyz) / max(abs(zs.x - (i.t1.w - X.w)), 1e-9));
    dn.y = length((i.t1.xyz + X.xyz) / max(abs(zs.y - (i.t1.w + X.w)), 1e-9));
    dn.z = length((i.t1.xyz - Y.xyz) / max(abs(zs.z - (i.t1.w - Y.w)), 1e-9));
    dn.w = length((i.t1.xyz + Y.xyz) / max(abs(zs.w - (i.t1.w + Y.w)), 1e-9));
    dn = min(dn, 1e5);
    float tolE = dist * 0.03 + 0.05;
    float2 c1 = abs(dn.xz - dn.yw), c2 = abs(dn.xz + dn.yw - 2 * dist);
    float2 st = saturate((c2 / max(c1, 1e-4) - 0.35) * 4) * saturate(max(abs(dn.xz - dist), abs(dn.yw - dist)) / tolE - 1);
    return max(st.x, st.y);
}
// 1.43: highlights' anti-shimmer (specular anti-aliasing): where the normal turns fast from pixel to pixel (stones' and
// tiles' normal maps, far away) the highlight's lobe widened by that spread: no single bright pixels flickering.
// (1.96h: not at a depth step: edge = DepthStep)
float SpecAA(float power, float3 n, float edge)
{
    if (P22.x <= 0) return power;
    float3 dx = ddx(n), dy = ddy(n);
    float a2 = 2 / (power + 2) + min(P22.x * 0.5 * (dot(dx, dx) + dot(dy, dy)) * (1 - edge), 1);
    return max(2 / a2 - 2, 0.5);
}
float3 PbrF0(float4 Sp) { return max(Sp.rgb, 0.04 * P16.y); }
// D x V x F (multiply by N.L and the light)
float3 PbrSpecK(float3 n, float3 V, float3 l, float3 F0, float alpha)
{
    float3 H = normalize(V + l);
    float ndl = saturate(dot(n, l)), ndv = max(dot(n, V), 1e-3), ndh = saturate(dot(n, H)), vdh = saturate(dot(V, H));
    float a2 = alpha * alpha;
    float dd = ndh * ndh * (a2 - 1) + 1;
    float D = a2 / (3.14159265 * dd * dd);
    float vis = 0.5 / (ndl * sqrt(ndv * ndv * (1 - a2) + a2) + ndv * sqrt(ndl * ndl * (1 - a2) + a2) + 1e-5);
    float f = 1 - vdh, f5 = f * f * f * f * f;
    return D * vis * (F0 + (1 - F0) * f5);
}
// Burley's diffuse factor (x albedo / pi x N.L): rough surfaces a little brighter towards grazing light and view
float PbrDiffK(float3 n, float3 V, float3 l, float alpha)
{
    float ndl = saturate(dot(n, l)), ndv = saturate(dot(n, V));
    float ldh = saturate(dot(l, normalize(V + l)));
    float fd90 = 0.5 + 2 * sqrt(alpha) * ldh * ldh;
    float fl = 1 - ndl, fv = 1 - ndv;
    fl *= fl * fl * fl * fl; fv *= fv * fv * fv * fv;
    return (1 + (fd90 - 1) * fl) * (1 + (fd90 - 1) * fv);
}
// the environment's share reflected (split sum, Karis' analytic fit of its lookup table): F0 x A + B
float3 PbrEnv(float3 F0, float rough, float ndv)
{
    const float4 c0 = float4(-1, -0.0275, -0.572, 0.022), c1 = float4(1, 0.0425, 1.04, -0.04);
    float4 r = rough * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * ndv)) * r.x + r.y;
    float2 AB = float2(-1.04, 1.04) * a004 + r.zw;
    return F0 * AB.x + AB.y;
}
TextureCube tGameIrr : register(t63);   // the game's sky-light cube (its sun pass reads it by the normal; 4 x c^2 = radiance)
#define F_IRR 512


// ---- rain on surfaces. Wet only where rain falls and stays:
// - facing up;
// - open to the sky: nothing above it in the rain map (rain.inc: the city's height from straight above, 25 cm), and
//   not inside a car's cabin (the cars' places: the road under a car stays wet);
// - by material (the albedo): green (grass, leaves) takes almost none, colourful porous ones (soil, brick) less; grey
//   (asphalt, concrete, stone) the most;
// - puddles: patches (value noise over the ground) on the grey ones: mirror-like, fully flat.
cbuffer RainCB : register(b13) { float4 RN0, RN1, RN2; float4 RC[48]; float4 RN3, RN4; float4 RP[3]; float4 RN5; };   // (RN5, 2.1.0: puddles: cos of twice the max slope, of it; low ground)   // map centre x, z, half size, top | range, valid, cars, texel | wetness, dry gloss | cars: place, x, z | 1.47: big matte puddles: amount, size, gloss; 1.48: water
// 1.73: how far a floor point is under the player's car (its footprint + 0.3 m, soft edges; floor height only): the sky
// is not reflected there (the game's own gloss lit the wet road under it with its sky, ours too: a pale glow under the car)
// 1.78: the player's car's matrix of THIS frame (t77: copied on the GPU from its own draw: rows x, y, z axes, place);
// without it the read-back's (RC[0]: a few frames old, carried on at its speed: drops slid along the road)
Buffer<float4> tPlayerMat : register(t77);
bool PlayerPose(out float3 P, out float3 ax, out float3 az)
{
    if (P29.y > 0.5) { ax = normalize(tPlayerMat.Load(0).xyz); az = normalize(tPlayerMat.Load(2).xyz); P = tPlayerMat.Load(3).xyz; return true; }
    P = RC[0].xyz; ax = normalize(RC[1].xyz); az = normalize(RC[2].xyz);
    return RN4.w > 0.5 && RN1.z > 0.5;
}
// a point on the player's car's body (its extent from its place at the floor), by a pose
bool InPlayerBody(float3 w, float3 P, float3 ax, float3 az)
{
    float3 l = w - P;
    float lx = dot(l, ax), lz = dot(l, az);
    return abs(lx) < 1.05 && abs(lz) < 2.45 && l.y > 0.05 && l.y < 1.5;
}
float UnderPlayer(float3 w)
{
    float3 Pp, ax, az;
    if (P33.z < 0.5 || !PlayerPose(Pp, ax, az)) return 0;   // (1.84: UnderCarDark off)
    float3 l = w - Pp;
    // 1.76: a rounded rectangle (corners 0.55 m), soft edges (it was a box: a dark rectangle in the puddles)
    float2 q = abs(float2(dot(l, ax), dot(l, az))) - float2(0.4, 1.7);
    float sd = length(max(q, 0)) + min(max(q.x, q.y), 0) - 0.55;
    return (1 - smoothstep(-0.3, 0.35, sd)) * saturate((0.4 - l.y) / 0.3);
}
Texture2D<float> tRain : register(t51);
float RainOpen(float3 world);
float RainOpenAt(float3 world) { return RainOpen(world); }
float RainOpen(float3 world)
{
    if (RN1.y < 0.5) return 1;
    float2 uv = float2((world.x - RN0.x) / RN0.z * 0.5 + 0.5, 0.5 - (world.z - RN0.y) / RN0.z * 0.5);
    if (any(uv < 0.01) || any(uv > 0.99)) return 1;
    // 1 + 18 samples on three rings (0.9, 2, 3.5 m), turned by a hash of the place (no stair steps from the 0.5 m
    // texels); a soft height test. Under a roof the wetness fades over ~3.5 m from its edge (rain blowing in)
    float2 hp = frac(world.xz * float2(0.1031, 0.1030));
    hp += dot(hp, hp.yx + 33.33);
    float ang = frac((hp.x + hp.y) * hp.x) * 6.2832;
    float m2u = 1 / (2 * RN0.z);   // metres -> uv
    float o = 0, wsum = 0;
    [unroll] for (int k = 0; k < 19; ++k) {
        int ring = k == 0 ? 0 : (k - 1) / 6 + 1;
        float r = ring == 0 ? 0 : ring == 1 ? 0.9 : ring == 2 ? 2.0 : 3.5;
        float a = ang + k * 1.0472 + ring * 0.37;
        float2 off = float2(cos(a), sin(a)) * r * float2(1, -1) * m2u;
        float top = RN0.w - tRain.SampleLevel(sPoint, uv + off, 0) * RN1.x;
        float w = ring == 0 ? 2.5 : ring == 1 ? 1 : ring == 2 ? 0.8 : 0.6;
        o += saturate((world.y - top + 0.6) / 0.5) * w;
        wsum += w;
    }
    float f = o / wsum;
    return f * f * (3 - 2 * f);
}
// ---- the game's gloss, before its lighting (drawn with the sky dome, right after the G-buffer): the game gives nearly
// every surface a high gloss with a blotchy pattern (its lighting reflects the sky in it: "clouds" on dry asphalt,
// under roofs too). Here its G-buffer gloss (the normal target's alpha) is multiplied: dry floors / walls by the dry
// gloss setting, wet floors keep it, car paint / metal (a bright specular colour) keep it. The place from the dome's
// direction and the depth (solved through this frame's viewProjection), the facing from the place's derivatives.
struct DomeIn { float4 pos : SV_Position; float4 t0 : TEXCOORD0; float4 t1 : TEXCOORD1; float4 t2 : TEXCOORD2; float4 t3 : TEXCOORD3; };
Buffer<float4> tDomeVP : register(t52);       // the sky VS's viewProjection rows 0..3, the dome's world rows 4..7 (7: camera)
Texture2D<float> tGDepth : register(t53);     // the game's depth
Texture2D<float4> tGSpec : register(t54);     // the game's specular colour
float InCabin(float3 world);
float RainOpenAt(float3 world);
Texture2D<float4> tGAlb : register(t55);      // the game's albedo
float WetNoise(float2 p);
float BigPuddle(float3 world);
// 2.1.0: the puddles' character by the ground's texture (grass.inc, NewLook_puddles.txt): x 1 as before, lower: the
// water between the stones, duller, 0 none; 0 = nothing written there: 1
Texture2D<float4> tWetMat : register(t121);   // x the puddles, z (dev.14) the dry gloss kept
float PudCharPx(int2 p) { float v = tWetMat.Load(int3(p, 0)).x; return v > 0.002 ? v : 1; }
float DryChar(float2 pix) { float v = tWetMat.SampleLevel(sPoint, pix / Size.xy, 0).z; return v > 0.002 ? v : 1; }
// 2.1.0 dev.20 (autumn, season.inc): the fallen leaves' cover this frame (PS_Season's second target; none bound: 0): no
// puddle's mirror and no dry sheen under them (the reflections went over them: "the leaves on the puddles come out
// transparent", the user)
Texture2D<float> tSnCover : register(t127);
float SnCoverAt(float2 pix) { return tSnCover.SampleLevel(sPoint, pix / Size.xy, 0); }
// 2.1.0 dev.14: puddles only on the flat (RN5.xy: full below the max slope, none from twice it)
float FlatK(float ny) { return smoothstep(RN5.x, RN5.y, ny); }
// 2.1.0 dev.14: the low ground (RN5.z): a point's height against its neighbours', pairs across it (interpolated by their
// distances: a slope's plane gives 0); others than the ground (a car, a kerb's top, a wall) left out. + below them
void BasinAdd(float3 c, float3 a, float3 b, inout float2 acc)
{
    float da = length((a - c).xz), db = length((b - c).xz);
    float ha = a.y - c.y, hb = b.y - c.y;
    if (!(da > 0.05 && db > 0.05 && da < 6 && db < 6 && abs(ha) < 0.5 && abs(hb) < 0.5)) return;
    acc += float2((ha * db + hb * da) / (da + db), 1);
}
float BasinOf(float2 acc) { return acc.y < 1.5 ? 0 : clamp(acc.x / acc.y / 0.12, -1, 1); }   // (12 cm: full; dev.15: was 5: slabs a few cm apart: sharp squares)
// the puddles' raw amount with it: deeper and wider in the low ground (water gathers there, from the flat round it), less
// on the humps; amt: the puddles' amount (none at all: none added)
float LowFill(float p, float b, float amt) { return saturate(p * (1 + b * RN5.z * (b < 0 ? 0.5 : 1)) + max(b, 0) * RN5.z * 0.6 * saturate(amt)); }   // (dev.15: humps half)
// the new gloss = the game's x a + b: wet floors get an even gloss of our own (higher in puddles: the game's blotchy
// gloss pattern, which its lighting fills with the sky, goes), dry ones keep DryGloss of the game's, paint / metal
// keep theirs. The wet amount follows the rain map's gradient and the material (grass takes little).
// 1.97k: a lawn here (its soil and the blades: they soak the rain up: no puddles, no wet sheen): the mask still the
// surface (its depth: the blades write theirs)
float SoftGroundPx(int2 p, float z)
{
    float2 m = tGrassM.Load(int3(p, 0));
    return m.x > 0.002 && abs(z - m.y) <= max(1e-6, abs(z) * 2e-5) ? 1 : 0;
}
float SoftGround(float2 uv, float z)
{
    uint w, h;
    tGrassM.GetDimensions(w, h);
    if (!w) return 0;
    // 1.97p: the depth of that same pixel (the one passed, sampled at uv, could be the next pixel's: on ground seen
    // at a slant its depth differs: the test missed the lawns everywhere)
    int2 p = int2(uv * float2(w, h));
    return SoftGroundPx(p, tDepth.Load(int3(p, 0)).x);
}
// 1.97o: a lawn by its world place: the lawns' map from above (its 3rd level, filtered), the ground's height there (the
// blades over it to 1.3 m): the depth's match on the screen missed them (puddles stayed on the lawns)
float SoftGroundW(float3 world)
{
    float4 at = tGrassMapAt.Load(0);
    if (at.w < 0.5) return 0;
    float2 uv = (world.xz - at.xy) * at.z;
    if (any(uv < 0.02) || any(uv > 0.98)) return 0;
    // 1.98c: its first level (the 3rd, filtered, spread the lawn 1.5-6 m round it: onto the paving, the car, "sticking
    // to the screen's edges", the user); the 2nd where the first saw nothing. Near the ground only: the blades are the
    // screen test's now (their depth in the depth read, grass.inc GrassDepthOut)
    float4 a = 0;
    [unroll] for (int L = 0; L < 2; ++L) {
        uint w, h, lv;
        tGrassMap.GetDimensions(L, w, h, lv);
        float2 t = uv * float2(w, h) - 0.5, f = t - floor(t);
        int2 b = int2(floor(t));
        a = lerp(lerp(tGrassMap.Load(int3(b, L)), tGrassMap.Load(int3(b + int2(1, 0), L)), f.x),
                 lerp(tGrassMap.Load(int3(b + int2(0, 1), L)), tGrassMap.Load(int3(b + int2(1, 1), L)), f.x), f.y);
        if (a.y > 0.05) break;
    }
    if (a.z < 1e-5) return 0;
    float dy = world.y - a.x / a.z;
    return smoothstep(0.6, 0.85, a.z / max(a.y, 1e-5)) * (dy > -0.4 && dy < 0.3 ? 1 : 0);
}
float2 GlossFix(DomeIn i)
{
    int2 p = int2(i.pos.xy);
    float z = tGDepth.Load(int3(p, 0));
    float3 d = normalize(i.t0.xyz);
    float4 R0 = tDomeVP.Load(0), R1 = tDomeVP.Load(1), R2 = tDomeVP.Load(2), R3 = tDomeVP.Load(3);
    float3 cam = tDomeVP.Load(7).xyz;
    float4 A = cam.x * R0 + cam.y * R1 + cam.z * R2 + R3, B = d.x * R0 + d.y * R1 + d.z * R2;
    float t = (A.z - z * A.w) / (z * B.w - B.z);
    float3 P = cam + d * t;
    float3 n = normalize(cross(ddy(P), ddx(P)));
    if (dot(n, d) > 0) n = -n;
    float pxW = length(ddx(P));   // (2.1.0 dev.14: the low ground's radius in pixels; derivatives before any return)
    float3 dX = ddx(i.t0.xyz), dY = ddy(i.t0.xyz);
    if (z >= 0.99999 || !(t > 0)) return float2(1, 0);
    float paint = saturate((dot(tGSpec.Load(int3(p, 0)).rgb, float3(0.2126, 0.7152, 0.0722)) - 0.04) * 25);
    float up = saturate((n.y - 0.7) * 5);
    float3 alb = tGAlb.Load(int3(p, 0)).rgb;
    float mx = max(alb.r, max(alb.g, alb.b)), mn = min(alb.r, min(alb.g, alb.b));
    float green = smoothstep(0.08, 0.25, (alb.g - max(alb.r, alb.b)) / max(alb.g, 1e-3));
    float grey = 1 - saturate((mx - mn) / max(mx, 1e-3) * 2.5 - 0.2);
    float asph = 1 - smoothstep(0.16, 0.3, Lum(alb));
    float mat = 1 - green * 0.95;
    float wet = RN2.x > 0 && up > 0 ? RainOpenAt(P) * (1 - InCabin(P)) * up * mat * saturate(RN2.x) : 0;
    float w = smoothstep(0, 0.8, wet);
    float nz = WetNoise(P.xz / 3.2) * 0.65 + WetNoise(P.xz / 0.9 + 17.3) * 0.35;
    // (1.47: puddles as Wetness's: the small mirrors and the big matte ones, on road-dark floors)
    float thrM = lerp(0.7, 0.42, saturate(RN4.x));   // (1.49: the small ones' size)
    float pm = smoothstep(thrM, thrM + 0.14, nz) * RN2.z, pb = BigPuddle(P);
    // (2.1.0 dev.14: as Wetness: only on the flat, more in the low ground)
    float flat = FlatK(n.y), lg = 0;
    [branch] if (RN5.z > 0 && flat > 0 && up > 0) {
        float r = clamp(2.5 / max(pxW, 1e-4), 4, 96);
        float2 acc = 0;
        const float2 o[4] = { float2(1, 0), float2(0, 1), float2(0.7071, 0.7071), float2(0.7071, -0.7071) };
        float3 Q[2];
        [unroll] for (int k = 0; k < 4; ++k) {
            [unroll] for (int s = 0; s < 2; ++s) {
                float2 off = o[k] * r * (s ? -1 : 1);
                float zq = tGDepth.Load(int3(p + int2(off), 0));
                float3 dq = normalize(i.t0.xyz + dX * off.x + dY * off.y);
                float4 Bq = dq.x * R0 + dq.y * R1 + dq.z * R2;
                float tq = (A.z - zq * A.w) / (zq * Bq.w - Bq.z);
                Q[s] = tq > 0 && zq < 0.99999 ? cam + dq * tq : 1e5;
            }
            BasinAdd(P, Q[0], Q[1], acc);
        }
        lg = BasinOf(acc) * (1 - smoothstep(30, 60, t));
    }
    float puddle = saturate(LowFill(max(pm, pb) * flat, lg, max(RN2.z, RN3.x)) * (1 - smoothstep(0.25, 0.65, Lum(alb))) * (1 - green));
    float rim = smoothstep(thrM - 0.1, thrM + 0.02, nz) * RN2.z * (1 - smoothstep(0.25, 0.65, Lum(alb))) * (1 - green) * flat;   // (dev.17: filled, as Wetness)
    rim *= 1 - saturate(pb * 1.5);   // (dev.16: as Wetness)
    // (2.1.0 dev.12: by the ground's texture too: the gloss kept a halo; dev.13: on a rough one no rim ring (it outshone the
    // dulled puddle): an even soaked patch over the whole puddle instead, x the value squared)
    { float pk = PudCharPx(p); if (pk < 0.999) rim = max(rim, puddle) * pk * pk; puddle *= pk; }
    if (RN2.x > 0 && up > 0) w = max(w, saturate(rim * RN5.w) * mat * up * RainOpenAt(P) * (1 - InCabin(P)));   // (1.72: the puddle's soaked rim)
    float target = lerp(RN2.w, lerp(RN3.z, RN4.y, saturate(pm / max(max(pm, pb), 1e-4)) * (1 - saturate(pb * 1.5))), puddle);   // (dev.16: as Wetness)   // wet asphalt: rough; puddles: their gloss (1.43: WetLightGloss)
    w *= 1 - 0.85 * UnderPlayer(P) * up;   // (1.73: no wet gloss under the player's car)
    float soft = max(SoftGroundPx(p, z), SoftGroundW(P));   // (1.97k: lawns soak it up; 1.97o: by the map too)
    w *= 1 - soft;
    float a = (1 - w) * RN2.y, bb = w * target;
    // 1.97m: and matte there (gloss code 0.9: rough): the game's own wet gloss stayed on them in the rain, and the blades
    // took it from the ground: the grass shone like water
    return lerp(lerp(float2(a, bb), float2(1, 0), paint), float2(0, 0.9), soft);
}
float4 PS_WetGlossMul(DomeIn i) : SV_Target { return float4(0, 0, 0, GlossFix(i).x); }   // blend: dest.a x this
float4 PS_WetGlossAdd(DomeIn i) : SV_Target { return float4(0, 0, 0, GlossFix(i).y); }   // blend: dest.a + this

float InCabin(float3 world)
{
    [loop] for (int k = 0; k < (int)RN1.z; ++k) {
        float3 l = world - RC[k * 3].xyz;
        float lx = dot(l, RC[k * 3 + 1].xyz), lz = dot(l, RC[k * 3 + 2].xyz);   // (RC: after RN0..2)
        if (abs(lx) < 0.75 && lz > -1.3 && lz < 0.8 && l.y > 0.4 && l.y < 1.2) return 1;   // (1.90: from 0.4 m, was 0.25)
    }
    return 0;
}
// 1.50: on a car's body (the cars near the camera, RC: the player's and the traffic's): no relief there (their smooth
// normals over flat facets read as bumps: facets and dark lines round handles and seams)
// 1.90: from 0.3 m over its place (was 0.06: a car's place is at the road or a little under it, its suspension down:
// the road round it (2.9 x 8.7 m) was taken for its body: no wetness, puddles or reflections there, a sharp rectangle)
float OnCar(float3 world)
{
    [loop] for (int k = 0; k < (int)RN1.z; ++k) {
        float3 l = world - RC[k * 3].xyz;
        float lx = dot(l, RC[k * 3 + 1].xyz), lz = dot(l, RC[k * 3 + 2].xyz);
        if (abs(lx) < 1.45 && lz > -4.3 && lz < 4.4 && l.y > 0.3 && l.y < 3.3) return 1;
    }
    return 0;
}
// 1.98c: OnCar for the wet ground: the box's height along the car's own up (a slope or a pitched car: the road ahead
// rose over 0.3 m in it) and the ground in it facing up only from 0.5 m (a dry square in front of the car, the user;
// a car's up-facing parts, its bonnet and roof, are higher)
float OnCarWet(float3 world, float ny)
{
    [loop] for (int k = 0; k < (int)RN1.z; ++k) {
        float3 l = world - RC[k * 3].xyz;
        float3 ax = normalize(RC[k * 3 + 1].xyz), az = normalize(RC[k * 3 + 2].xyz), up = normalize(cross(az, ax));
        if (up.y < 0) up = -up;
        float lx = dot(l, ax), lz = dot(l, az), ly = dot(l, up);
        if (abs(lx) < 1.45 && lz > -4.3 && lz < 4.4 && ly > (ny > 0.85 ? 0.5 : 0.3) && ly < 3.3) return 1;
    }
    return 0;
}
// 1.98c: the car's low band (its place .. 0.3 m: the sills, the bumpers' lower parts), left out of OnCar for the
// road round it: here for what does not face up (the road does): the sills had the world's light, a band of another colour
float OnCarLow(float3 world, float ny)
{
    if (ny > 0.7) return 0;
    [loop] for (int k = 0; k < (int)RN1.z; ++k) {
        float3 l = world - RC[k * 3].xyz;
        float lx = dot(l, RC[k * 3 + 1].xyz), lz = dot(l, RC[k * 3 + 2].xyz);
        if (abs(lx) < 1.25 && lz > -4.3 && lz < 4.4 && l.y > -0.1 && l.y <= 0.3) return saturate((0.7 - ny) * 5);
    }
    return 0;
}
// 1.59: the player's car (RC[0] when RN4.w): a point on it, where it was a frame ago (RP: its place and axes then, w:
// known): the frames' history on its body is found by the car's own motion, not by the point's place in the world (a
// door slides along its own plane: the history held the door's part half a metre back at speed: trails)
bool OnPlayer(float3 world)
{
    if (RN4.w < 0.5 || RP[0].w < 0.5) return false;
    float3 l = world - RC[0].xyz;
    float lx = dot(l, RC[1].xyz), lz = dot(l, RC[2].xyz);
    return abs(lx) < 1.45 && lz > -4.3 && lz < 4.4 && l.y > 0.2 && l.y < 3.3;   // (1.90: from 0.2 m: the road under it not carried with it)
}
float3 PlayerPrev(float3 world)
{
    float3 l = world - RC[0].xyz;
    float lx = dot(l, RC[1].xyz), lz = dot(l, RC[2].xyz);
    return RP[0].xyz + RP[1].xyz * lx + RP[2].xyz * lz + (l - RC[1].xyz * lx - RC[2].xyz * lz);
}
// the world point to look up in the last frame (the player's car: where it was)
// 1.60: not its wheels (they spin: the car's motion puts their history on another spoke: brighter wheels), nor the low
// parts that are not paint (tyres, lights, plastic): no history there (a point far off: the look-up fails)
float3 HistPoint(float3 world, float2 uv)
{
    if (!OnPlayer(world)) return world;
    if (world.y - RC[0].y < 0.8 && ((L2.z & F_SPEC) == 0 || PaintOf(tSpec.SampleLevel(sPoint, uv, 0)) < 0.3)) return world + float3(0, 1e4, 0);
    return PlayerPrev(world);
}
// 1.98c: the cars' paint: where the game drew it (its paint PSs, water.inc's mask), not by a bright specular colour (a
// white 918's is dark: no reflections on its paint; by the car's box they went onto its rims, tyres and driver, the user).
// Without the mask (none drawn this frame): the specular colour as before
// 1.98c: the player's car's box down to the road (its sills: OnPlayer leaves the lowest 0.2 m out for the road)
bool OnPlayerBody(float3 world)
{
    if (RN4.w < 0.5) return false;
    float3 l = world - RC[0].xyz;
    float lx = dot(l, RC[1].xyz), lz = dot(l, RC[2].xyz);
    return abs(lx) < 1.45 && lz > -4.3 && lz < 4.4 && l.y > -0.4 && l.y < 3.3;
}
float3 HueCol(float h) { return saturate(abs(frac(h + float3(0, 2.0 / 3, 1.0 / 3)) * 6 - 3) - 1); }   // (fully saturated, max 1)
// 1.98c: the player's car's paint finish (P37), on its paint (the mask) in PS_SSRApply: the frame x k + add. a: 0 face on,
// 1 at a glancing angle; refl: what our reflections found there; base: the paint's own colour (max 1)
float3 FinishTint(float3 c) { return lerp(Lum(c).xxx, c, P38.y) * P38.x; }   // (its saturation, brightness)
void PaintFinish(float a, float3 refl, float3 base, inout float3 k, inout float3 add, float s)
{
    int kind = (int)(P37.x + 0.5);
    float3 own = base;   // (the finish's colour: in the G-buffer already, water.inc: lit and reflected as the car's own)
    // (1.98c: their colour by the angle is in the G-buffer (water.inc PFinish): the game's smoke and effects drawn
    // over it; here only their tinted reflections)
    if (kind == 2) {          // pearl: a pastel sheen that turns with the angle (pink, gold, green-blue), brightest half way
        float3 pc = lerp(1, FinishTint(HueCol((P37.z > 0.001 ? P37.z : 0.92) + a * 0.45)), 0.45);
        float w = sin(a * 3.14159) * 0.8 + a * 0.2;
        add += refl * pc * s * (0.25 + 0.5 * w);
    } else if (kind == 3) {   // colour shift: its reflections in the colour of the angle
        float3 tc = FinishTint(HueCol((P37.z > 0.001 ? P37.z : 0.55) + a * 0.4));
        add += refl * tc * s * 0.5;
    } else if (kind == 4) {   // candy: its reflections tinted
        add += refl * lerp(1, own, 0.6) * s * 0.6;
    } else if (kind == 5) {   // chrome: a mirror, tinted by the hue if set
        float3 tc = P37.z > 0.001 ? lerp(1, FinishTint(HueCol(P37.z)), 0.55) : P38.x;
        add += refl * tc * s * 0.95;
    }
}
float PaintAt(float2 uv, float4 Sp, float4 t1, float dist)
{
    if (P36.z < 0.5) return PaintOf(Sp);
    float mz = abs(tPaintMask.SampleLevel(sPoint, uv, 0));   // (the paint's depth: there only if it is this pixel's surface; < 0: the player's)
    float dd = mz - t1.w;
    if (mz <= 0 || abs(dd) < 1e-9) return 0;
    return abs(length(t1.xyz / dd) - dist) < dist * 0.01 + 0.03 ? P11.z : 0;
}
float WetHash(float2 p) { p = frac(p * float2(123.34, 456.21)); p += dot(p, p + 45.32); return frac(p.x * p.y); }
float WetNoise(float2 p)
{
    float2 c = floor(p), f = frac(p);
    f = f * f * (3 - 2 * f);
    return lerp(lerp(WetHash(c), WetHash(c + float2(1, 0)), f.x), lerp(WetHash(c + float2(0, 1)), WetHash(c + 1), f.x), f.y);
}
// 1.47: big matte puddles (as the game's own wet patches: wide, a blurred reflection): a wider noise (12 m, 4 m, edges
// 1.2 m), cut by their size (RN3.y), x their amount (RN3.x); their gloss RN3.z
float BigPuddle(float3 world)
{
    if (RN3.x <= 0) return 0;
    float nz = WetNoise(world.xz / 12.0 + 41.7) * 0.65 + WetNoise(world.xz / 4.0 + 5.1) * 0.25 + WetNoise(world.xz / 1.2 + 9.3) * 0.1;
    float thr = lerp(0.72, 0.4, saturate(RN3.y));
    return smoothstep(thr, thr + 0.1, nz) * RN3.x;
}
// the game's exposure (the 1x1 HDRToneMapping texture's w, copied each frame): the debug views divide by it, so they
// look the same by day and by night (the game multiplies the whole image by it before its clip and LUT)
Texture2D<float4> tExpo : register(t56);
float DbgScale() { float w = tExpo.Load(int3(0, 0, 0)).w; return w > 1e-4 && w < 1e4 ? 1 / w : 1; }
// the surface's own normal from the depth (world space, facing the camera): the wetness by slope must not follow
// the normal map (tiles and cobbles tilt it per texel: blotches); (0, 0, 0) where it is not known
float3 GeoN(PSIn i, float depth)
{
    float dd = depth - i.t1.w;
    dd = abs(dd) < 1e-9 ? 1e-9 : dd;
    float3 r = i.t1.xyz / dd;
    float3 g = cross(ddy(r), ddx(r));
    float l = length(g);
    if (!(l > 1e-20) || abs(depth - i.t1.w) < 1e-9) return 0;
    g /= l;
    return dot(g, r) > 0 ? -g : g;
}
// 1.40: how up a surface faces, for the wetness: its own (geometric) normal where known, else the normal map's (leaves'
// normal maps face up: trees got wet)
float3 WetUp(float3 n, float3 gN) { return float3(0, dot(gN, gN) > 0.25 ? gN.y : n.y, 0); }
// 2.1.0 (SsrEarlyOut, P39.w & 4): nothing to reflect here whatever Wetness would say: not a floor (or no wet weather at
// all: Wetness gives 0, covered 0), no dry gloss with a real specular colour, no paint (walls of brick and concrete)
bool SsrNone(float3 n, float3 gN, float glossN, float dryOk, float paint)
{
    if (!((int)P39.w & 4)) return false;
    float up = saturate((WetUp(n, gN).y - 0.7) * 5);
    bool dryW = (P12.y <= 0 && P11.w <= 0 && RN3.x <= 0) || up <= 0;
    return dryW && SsrVis(glossN, n.y, 0) * dryOk <= 0 && paint <= 0;
}
// the wetness 0..1 (WetGround x roads 1, other floors WetOther, grass 0.05) and puddles (Puddles: on asphalt-dark floors,
// 1.40: not scaled by WetGround, and on lighter asphalt too)
// (1.47: pGloss: the puddles' gloss there: the small ones mirrors (0.95), the big ones matte (PuddleBigGloss);
// 1.48: pWater: how much of it is standing water (the small ones 1, the big ones PuddleBigWater; 0: just damp))
float PudChar(float2 pix) { float v = tWetMat.SampleLevel(sPoint, pix / Size.xy, 0).x; return v > 0.002 ? v : 1; }   // (2.1.0, tWetMat: above)
// the low ground for the passes over the screen (the view ray t1 affine: a neighbour's = ray + X dx + Y dy), 1.2 m round
float3 RelAtPx(float4 ray, float4 X, float4 Y, float2 pix, float2 off)
{
    float2 uv = (pix + off) / Size.xy;
    float4 t = ray + X * off.x + Y * off.y;
    float dd = tDepth.SampleLevel(sPoint, saturate(uv), 0).x - t.w;
    return any(uv != saturate(uv)) || abs(dd) < 1e-9 ? 1e5 : t.xyz / dd;
}
float LowGround(float3 rel, float4 ray, float4 X, float4 Y, float2 pix, float dist)
{
    float px = dist * length(X.xyz) / max(length(ray.xyz), 1e-9);   // a pixel's width there, m
    float r = clamp(2.5 / max(px, 1e-4), 4, 96);   // (dev.15: 2.5 m, was 1.2)
    float2 acc = 0;
    const float2 o[4] = { float2(1, 0), float2(0, 1), float2(0.7071, 0.7071), float2(0.7071, -0.7071) };
    [unroll] for (int k = 0; k < 4; ++k) BasinAdd(rel, RelAtPx(ray, X, Y, pix, o[k] * r), RelAtPx(ray, X, Y, pix, -o[k] * r), acc);
    return BasinOf(acc) * (1 - smoothstep(30, 60, dist));
}
float Wetness(float3 rel, float3 n, float4 ray, float4 X, float4 Y, float sgn, float2 pix, float3 alb, float3 world, out float puddle, out float covered, out float pGloss, out float pWater)
{
    puddle = 0; covered = 0; pGloss = 0.95; pWater = 1;
    float up = saturate((n.y - 0.7) * 5);
    if ((P12.y <= 0 && P11.w <= 0 && RN3.x <= 0) || up <= 0) return 0;
    float open = RainOpen(world) * (1 - InCabin(world));
    covered = up * (1 - open);   // a floor under a roof: dry (none of the game's own sheen either)
    float mx = max(alb.r, max(alb.g, alb.b)), mn = min(alb.r, min(alb.g, alb.b));
    float col = (mx - mn) / max(mx, 1e-3);
    float green = smoothstep(0.08, 0.25, (alb.g - max(alb.r, alb.b)) / max(alb.g, 1e-3));
    float grey = 1 - saturate(col * 2.5 - 0.2);
    float asph = 1 - smoothstep(0.16, 0.3, Lum(alb));   // dark asphalt (not paving slabs, tiles, kerbs)
    float mat = (1 - green * 0.95) * lerp(P21.y, 1, asph);
    float wet = saturate(P12.y) * up * open * mat;
    float nz = WetNoise(world.xz / 3.2) * 0.65 + WetNoise(world.xz / 0.9 + 17.3) * 0.35;
    float road = 1 - smoothstep(0.25, 0.65, Lum(alb));   // (1.41: soft, no colourfulness: the texels' detail made grain)
    float thrM = lerp(0.7, 0.42, saturate(RN4.x));   // (1.49: the small ones' size, gloss, water: RN4)
    float pm = smoothstep(thrM, thrM + 0.14, nz) * P11.w, pb = BigPuddle(world);   // P11.w: the small ones
    // (2.1.0 dev.14: only on the flat; more in the low ground, less on humps)
    float flat = FlatK(n.y), lg = 0;
    [branch] if (RN5.z > 0 && flat > 0 && road * (1 - green) * open > 0.01) lg = LowGround(rel, ray, X, Y, pix, length(rel));
    puddle = saturate(LowFill(max(pm, pb) * flat, lg, max(P11.w, RN3.x)) * road * (1 - green) * up * open);
    // 1.72: a puddle's rim: a band of soaked asphalt round it (wet, dark, glossy, not yet a mirror), as real puddles have
    // (2.1.0 dev.17: filled: the soaked ground goes on under the puddle (it was a band round it only: a bright ring, the blurred
    // sky in it, round the puddle's darker mirror, the user); its strength PuddleRim (RN5.w; it was 1.6))
    float rim = smoothstep(thrM - 0.1, thrM + 0.02, nz) * P11.w * road * (1 - green) * up * open * flat;
    rim *= 1 - saturate(pb * 1.5);   // (dev.16: no rim inside a big puddle)
    float pk = PudChar(pix);
    if (pk < 0.999) rim = max(rim, puddle) * pk * pk;   // (dev.13: rough ground: an even soaked patch, no rim ring; GlossFix too)
    wet = max(wet, saturate(rim * RN5.w) * mat);
    // (dev.16: inside a big puddle a small one is part of it: its share (mirror) and its rim go with the big one's
    // amount: no puddle in a puddle with its own ring, the user)
    float share = saturate(pm / max(max(pm, pb), 1e-4)) * (1 - saturate(pb * 1.5));   // the small mirrors' share
    pGloss = lerp(RN3.z, RN4.y, share);
    pWater = lerp(RN3.w, RN4.z, share);
    // 2.1.0: a rough ground (gravel, earth): the water lies between the stones (the lighter texels: a stone's top: above
    // it till the puddle is deep), less of it, duller and less clear; the soaked ground round it stays wet
    [branch] if (pk < 0.999) {
        float rough = 1 - pk;
        float hgt = saturate((Lum(alb) - 0.08) * 3.5);
        float cover = smoothstep(hgt * 0.85 - 0.05, hgt * 0.85 + 0.2, puddle);
        // (dev.11: as much less water as the value says (0.5: half), not only the stones' tops out of it; no soaked rim
        // added: dev.10's read as more puddles, the user)
        puddle *= lerp(1, cover, rough) * pk;
        pGloss *= lerp(1, 0.7, rough);
        pWater *= lerp(1, 0.5, rough);
    }
    // 2.1.0 dev.20 (autumn): a fallen leaf lies on the water: no mirror under it, a wet leaf's sheen only
    float lc = SnCoverAt(pix);
    puddle *= 1 - lc;
    wet *= 1 - 0.5 * lc;
    return wet;
}

// The view ray over the screen is affine: t1 = A + B*u + C*v (u, v = 0..1). Recorded every frame, so a
// world point can be found on the previous frame's screen.
float4 PS_Cam(PSIn i) : SV_Target0
{
    float4 B = ddx(i.t1) * 4, C = ddy(i.t1) * 2;          // drawn into a 4x2 target
    float4 A = i.t1 - B * (i.pos.x / 4) - C * (i.pos.y / 2);
    int x = int(i.pos.x);
    if (i.pos.y > 1) {   // second row: the surface at the screen centre
        float4 t1c = A + 0.5 * B + 0.5 * C;
        float dd = tDepth.SampleLevel(sPoint, float2(0.5, 0.5), 0).x - t1c.w;
        return abs(dd) < 1e-9 ? 0 : float4(t1c.xyz / dd + G[L1.w].xyz, 1);
    }
    return x == 0 ? A : x == 1 ? B : x == 2 ? C : float4(G[L1.w].xyz, 0);
}

// Where was a world point on the previous frame's screen? uv 0..1 and its distance to that camera.
bool Reproject(float3 world, float sgn, out float2 uv, out float d)
{
    float4 A = tCamPrev.Load(int3(0, 0, 0)), B = tCamPrev.Load(int3(1, 0, 0)), C = tCamPrev.Load(int3(2, 0, 0));
    float3 rel = world - tCamPrev.Load(int3(3, 0, 0)).xyz;
    d = length(rel);
    uv = -1;
    float3 c0 = B.xyz, c1 = C.xyz, c2 = -rel, b = -A.xyz;     // A + B*u + C*v = s*rel
    float3 c12 = cross(c1, c2);
    float det = dot(c0, c12);
    if (abs(det) < 1e-12) return false;
    uv = float2(dot(b, c12), dot(c0, cross(b, c2))) / det;
    float s = dot(c0, cross(c1, b)) / det;
    return s * sgn > 0 && all(uv > 0) && all(uv < 1);
}

// One bounce of light: the lit surfaces around a point, found on screen like the AO samples.
// Their light comes from the previous frame's finished image (every light: sun, street lamps, headlights,
// signs) found by reprojection; where that fails, from the sun alone, computed here.
// Returns the light arriving from them (radiance average, before the receiver's albedo).
float3 ScreenGI(PSIn i, float3 rel, float3 n, float dd, float4 X, float4 Y, out float2 src)
{
    src = 0;   // debug: share of samples lit from the previous frame / from the sun alone
    float3 Lc = SunLc(), Ld = SunLd();
    bool prev = P6.z > 0.5 && P7.x > 0.5;
    if (!prev && dot(Lc, float3(1, 1, 1)) <= 0) return 0;
    float3 cam = G[L1.w].xyz;
    // very bright spots (sun glints on paint) would splash: soft limit at 16x the average of the last frame
    float limit = prev ? 16 * Lum(tRadPrev.SampleLevel(sLin, float2(0.5, 0.5), 16).rgb) + 1e-4 : 1;
    float R = P6.y;
    float3 up = abs(n.y) < 0.99 ? float3(0, 1, 0) : float3(1, 0, 0);
    float3 tx = normalize(cross(up, n)), ty = cross(n, tx);
    int2 p4 = int2(i.pos.xy) & 3;
    float j = (p4.x + p4.y * 4 + frac(P2.w * 0.618034)) / 16;   // 4x4 pattern (blur pass), shifted every frame (history)
    float flatSun = (!(L2.z & F_SHADOW) && L0.w >= 0) ? G[L0.w].y * G[L0.w].y : 1;
    float3 acc = 0;
    // 2.1.0 (HalfChecker, P39.z): the even samples one frame, the odd ones the next (the blur's history adds them up)
    int gs = P39.z > 0.5 ? 2 : 1;
    float gn = 8.0 / gs;
    [loop] for (int a = gs == 2 ? ((int)P2.w & 1) : 0; a < 8; a += gs) {
        float u = frac(a * 0.618034 + j);
        float phi = (a + j) * 2.399963;                  // golden angle
        float r = R * (0.1 + 0.9 * frac(a * 0.381966 + j * 0.7));
        float3 dir = (tx * cos(phi) + ty * sin(phi)) * sqrt(u) + n * sqrt(1 - u);   // cosine-weighted
        float3 q = rel + n * 0.05 + dir * r;
        float2 dp; float4 rayAt;
        if (!Project(q, i.t1, X, Y, dd, dp, rayAt)) continue;
        float2 uv = (i.pos.xy + dp) / Size.xy;
        if (any(uv < 0) || any(uv > 1)) continue;
        float sdd = tDepth.SampleLevel(sPoint, uv, 0).x - rayAt.w;
        if (abs(sdd) < 1e-9) continue;
        float3 srel = rayAt.xyz / sdd;                   // the surface seen behind the sample
        float th = length(q) - length(srel);             // > 0: the sample is inside it, the ray hit it
        if (th < 0.02 || th > 2 * R) continue;
        float3 d = srel - rel;
        float dl = length(d);
        if (dl < 0.01 || dl > 2 * R) continue;
        float3 ns = normalize(tNormal.SampleLevel(sPoint, uv, 0).xyz * 2 - 1);
        if (dot(ns, d) >= 0) continue;                   // its back side
        float fall = saturate(2 - dl / R);
        float2 puv; float pd;
        if (prev && Reproject(srel + cam, dd, puv, pd)) {
            float4 r = tRadPrev.SampleLevel(sPoint, puv, 0);
            if (abs(r.w - pd) < pd * 0.03 + 0.15) {      // the same surface was there
                acc += r.rgb / (1 + Lum(r.rgb) / limit) * fall;
                src.x += 1;
                continue;
            }
        }
        float ndlS = saturate(dot(ns, -Ld));
        if (ndlS <= 0) continue;
        float4 Ds = tDiffuse.SampleLevel(sPoint, uv, 0);
        float vis = (L2.z & F_SHADOW) ? SunVisibility(srel + cam + ns * 0.1 - Ld * 0.2) : flatSun;
        float alphaT = saturate(1 - (1 - Ds.w) * 0.8);
        acc += Ds.rgb * Ds.rgb * Lc * (ndlS * vis * alphaT * 0.318310) * fall;
        src.y += 1;
    }
    src /= gn;
    return acc / gn;
}

// Light of the detected lamps at a point (radiance-like: irradiance / pi, before the albedo).
// Light of the detected / mapped lamps at a point, shaded like the game shades its sun: the diffuse model plus
// normalised Blinn-Phong highlights with Fresnel (glossy paint keeps its gloss next to a lamp).
// V = view ray direction as the game uses it, Sp = specular buffer (rgb F0, w Fresnel), power = gloss exponent.
// Screen-space shadow of a lamp: a march from the pixel towards the lamp through the depth buffer (1 = lit).
// Only what is on screen can cast it; a march leaving the screen counts as lit. rel / lampRel: from the camera.
float LampVis(PSIn i, float3 rel, float3 n, float3 lampRel, float dd, float4 X, float4 Y, float noise)
{
    float3 toL = lampRel - rel;
    float L = length(toL);
    toL /= max(L, 1e-4);
    float maxT = L - 0.6;   // not the lamp's own fitting
    if (maxT < 0.2) return 1;
    float3 start = rel + n * 0.05;
    float thick = P9.y + length(rel) * 0.01;
    RayProj rp = ProjSetup(start, toL, i.t1, X, Y, dd);
    float prevT = 0, prevDiff = -1;
    bool alive = true, hit = false;
    // 1.96m: two batches of 6 steps, each unrolled (its 6 depth reads go out together: the march is bound by their
    // latency, see ProjSetup), out between them at a hit or off the screen. 1.96j's [loop] with an exit at every step
    // made each read wait for the last: the lamps' shadows got dearer (bench +2.4 ms), not cheaper.
    [loop] for (int h = 0; h < 2; ++h) {
      [unroll] for (int j = 0; j < 6; ++j) {
        int s = h * 6 + j + 1;
        float f = (s - 1 + noise) / 12;
        float t = 0.08 + f * f * maxT;   // denser near the pixel (contact), sparser towards the lamp
        float2 dp; float4 rayAt;
        alive = alive && ProjAt(rp, t, i.t1, X, Y, dp, rayAt);
        float2 uv = (i.pos.xy + dp) / Size.xy;
        float d = tDepth.SampleLevel(sPoint, uv, 0).x - rayAt.w;
        alive = alive && all(uv >= 0) && all(uv <= 1) && abs(d) >= 1e-9;   // (SceneDist: off the screen, the sky)
        float diffM = length(start + toL * t) - length(rayAt.xyz / d);
        // in front of a surface within its thickness, or stepped from behind it to in front (the window grows with the step)
        hit = hit || (alive && ((diffM > 0.04 + t * 0.01 && diffM < thick) || (prevDiff > 0.04 && diffM <= 0 && prevDiff < thick + 0.5 * (t - prevT))));
        prevT = t; prevDiff = diffM;
      }
      if (hit || !alive) break;
    }
    return hit ? 1 - P9.x : 1;
}

// A point seen from a lamp: its face, uv and slice in the lamp's map, and its depth along the face (the plugin's
// LsAxes table). Above the lamp (no face): false.
bool LsFace(float3 v, float slot, out float3 uvs, out float d)
{
    float3 av = abs(v);
    float3 f, r, u;
    float face;
    uvs = 0; d = 0;
    if (av.y >= av.x && av.y >= av.z) {
        if (v.y > 0) return false;
        face = 4; f = float3(0, -1, 0); r = float3(1, 0, 0); u = float3(0, 0, 1);
    } else if (av.x >= av.z) {
        u = float3(0, 1, 0);
        if (v.x > 0) { face = 0; f = float3(1, 0, 0); r = float3(0, 0, -1); } else { face = 1; f = float3(-1, 0, 0); r = float3(0, 0, 1); }
    } else {
        u = float3(0, 1, 0);
        if (v.z > 0) { face = 2; f = float3(0, 0, 1); r = float3(1, 0, 0); } else { face = 3; f = float3(0, 0, -1); r = float3(-1, 0, 0); }
    }
    d = dot(f, v);
    float2 c = float2(dot(r, v), dot(u, v)) / (d * kLsTan);
    uvs = float3(0.5 + 0.5 * c.x, 0.5 - 0.5 * c.y, slot * 5 + face);
    return true;
}

float LsDepthAt(float3 uvs, float2 off, float a)
{
    float z = tLampSM.SampleLevel(sPoint, float3(saturate(uvs.xy + off), uvs.z), 0);
    return kLsNear * a / max(a - z, 1e-6);
}

// Shadow from a lamp's map (1 = lit). soft: blocker search, then a filter as wide as the lamp's size makes the
// penumbra at that distance (sharp at the foot of a post, soft further away); else 4 taps.
float LampMapVis(float3 world, float3 n, float3 lampPos, float slot, float noise, bool soft)
{
    float3 uvs; float d;
    if (!LsFace(world + n * 0.04 - lampPos, slot, uvs, d)) return 1;
    float a = P8.z / (P8.z - kLsNear);
    float texel = 1.0 / 256;
    float texelW = 2 * kLsTan * d * texel;          // a texel's width at the receiver, m
    float dr = d - (0.03 + d * 0.01 + texelW * 1.5);
    float sn, cs;
    sincos(noise * 6.2832, sn, cs);
    float2x2 rot = float2x2(cs, -sn, sn, cs);
    if (!soft) {
        float lit = 0;
        [unroll] for (int t = 0; t < 2; ++t) lit += LsDepthAt(uvs, mul(rot, kPoisson[t * 8]) * 1.2 * texel, a) >= dr ? 1 : 0;
        return lit / 2;
    }
    float search = clamp(P9.w * 0.5 / texelW + 1.5, 1.5, 10);
    float bs = 0, bn = 0;
    [unroll] for (int b = 0; b < 6; ++b) {
        float od = LsDepthAt(uvs, mul(rot, kPoisson[b * 2 + 1]) * search * texel, a);
        if (od < dr) { bs += od; bn += 1; }
    }
    if (bn == 0) return 1;
    float db = bs / bn;
    float pen = clamp(P9.w * (dr - db) / max(db, 0.1) / texelW, 1, 12);   // penumbra, texels
    float lit = 0;
    [unroll] for (int t = 0; t < 8; ++t) lit += LsDepthAt(uvs, mul(rot, kPoisson[t * 2]) * pen * texel, a) >= dr ? 1 : 0;
    return lit / 8;
}

// The pixel's strongest lamp (LampShade leaves it here): its index, its highlight (before shadow), its shadow and
// zone factor. The lamp pass (lower resolution) leaves that highlight out; the sun pass redraws it at full size.
// 1.98e: its whole light (zone factor in, before shadow), and whether it had the screen shadow ray (the split)
static int gBestK;
static float gBestW, gBestVis, gBestZf;
static float3 gBestSpec, gBestC;
static bool gBestSS;

float3 LampShade(float3 world, float3 n, float3 V, float3 albedo, float3 oneMinus, float4 Sp, float power, bool spec, float2 uv,
                 bool shadows, bool maps, PSIn i, float3 rel, float dd, float4 X, float4 Y, float noise)
{
    float3 sum = 0;
    gBestK = -1; gBestW = 0; gBestVis = 1; gBestZf = 1; gBestSpec = 0; gBestC = 0; gBestSS = false;
    // the 4 strongest lamps of the pixel get soft shadows (map + screen), the rest the map's hard shadow
    // (1.96: in vectors and named variables, not arrays: indexed at run time those live in scratch memory on AMD)
    float3 bc0 = 0, bc1 = 0, bc2 = 0, bc3 = 0, bl0 = 0, bl1 = 0, bl2 = 0, bl3 = 0;
    float4 bw = 0, bs = -1;
    bool pick = shadows || maps;
    float3 camPos = world - rel;
    float range2 = P8.z * P8.z;
    // lamps from the map are switched off by day (key light: about 6 by day in this game)
    float day = saturate((Lum(G[L0.x].xyz) - 0.5) / 2);
    float mapScale = lerp(1, P8.w, day);
    float ndv = saturate(dot(n, V));
    int zn = min(ZoneN.x, 16);
    // 1.96: the zones the point is in (zIn) and those it is at the soft edge of (zSoft) as bits
    uint zIn = 0, zSoft = 0;
    [loop] for (int z = 0; z < zn; ++z) {   // (1.65: the zones there are, not 16)
        float zv = ZoneIn(z, world);
        if (zv >= 1) zIn |= 1u << (uint)z;
        else if (zv > 0) zSoft |= 1u << (uint)z;
    }
    int2 tile = clamp(int2(uv * float2(LampN.yz)), 0, LampN.yz - 1);
    bool cut = P23.w > 0.5;   // 1.96j: LampTileDepth
    uint4 ta = cut ? tTileC.Load(int3(tile, 0)) : tTileA.Load(int3(tile, 0)), tb = cut ? tTileD.Load(int3(tile, 0)) : tTileB.Load(int3(tile, 0));
    [loop] for (int w = 0; w < 8; ++w) {
      uint4 tv = w < 4 ? ta : tb;
      int wc = w & 3;
      uint m = wc == 0 ? tv.x : wc == 1 ? tv.y : wc == 2 ? tv.z : tv.w;
      [loop] while (m != 0) {
        uint b = m & (~m + 1);   // the lowest bit left
        m ^= b;
        int k = w * 32 + (int)(asuint((float)b) >> 23) - 127;
        float4 LP = LampP(k), LC = LampC(k), LX = LampX(k), LD = LampD(k);
        float3 d = LP.xyz - world;
        float r2 = dot(d, d);
        if (r2 > (LX.y > 0 ? LX.y * LX.y : range2)) continue;
        // zones: only the light of the same side of every zone wall (LC.w = the zones the lamp is in)
        uint lm = (uint)LC.w, la = (uint)LP.w >> 1;   // zones it is in, zones that act on it
        if (((zIn ^ lm) & la & ~zSoft) != 0) continue;   // a wall between (the point well inside or outside a zone)
        float zf = 1;
        uint zl = la & zSoft;   // at a zone's soft edge: by how far in
        [loop] while (zl != 0) {
            uint zb = zl & (~zl + 1);
            zl ^= zb;
            int z2 = (int)(asuint((float)zb) >> 23) - 127;
            zf *= 1 - abs(ZoneIn(z2, world) - (float)((lm >> (uint)z2) & 1));
        }
        if (zf < 0.001) continue;
        float3 l = d * rsqrt(max(r2, 1e-6));
        float ndl = saturate(dot(n, l));
        if (ndl <= 0) continue;
        float3 Lc = LC.rgb * (LampWindow(LX, LD, r2, l) / (r2 + 0.25)) * (((uint)LP.w & 1) ? mapScale : 1);   // irradiance at normal incidence
        if (max(Lc.r, max(Lc.g, Lc.b)) < 1e-5) continue;   // off (map lamps by day) or too far: nothing to add
        float3 brdf = albedo * oneMinus * 0.318310, sTerm = 0;
        float pa = PbrAlpha(power);
        if (P16.x > 0.5) brdf *= PbrDiffK(n, V, l, pa);
        if (P16.x > 0.5) { sTerm = PbrSpecK(n, V, l, PbrF0(Sp), pa); brdf += sTerm; }
        else if (spec) {
            float3 H = normalize(V + l);
            float ndh = saturate(dot(n, H));
            float vdh = saturate(dot(V, H));
            float sp = exp2(log2(min(ndh + 0.0001, 1)) * power) * (power + 1) * 0.039789;
            sp /= saturate(max(ndv, ndl) * vdh) + 0.0013;
            float fr = saturate(1 - vdh);
            float f5 = fr * fr * fr * fr * fr;
            sTerm = (Sp.rgb + oneMinus * Sp.w * f5) * sp;
            brdf += sTerm;
        }
        float3 contrib = Lc * brdf * ndl * zf;
        float slot = maps ? LX.x : -1;
        float lw = Lum(contrib);
        if (lw > gBestW) { gBestW = lw; gBestK = k; gBestSpec = Lc * sTerm * ndl; gBestZf = zf; gBestC = contrib; }
        if (pick) {
            float wv = min(min(bw.x, bw.y), min(bw.z, bw.w));
            // the one left out (this lamp, or the weakest of the 4 it replaces) gets the hard map shadow
            float3 oc = contrib, ol = LP.xyz - camPos;
            float os = slot;
            if (lw > wv) {
                int wi = bw.x == wv ? 0 : bw.y == wv ? 1 : bw.z == wv ? 2 : 3;   // (the first weakest)
                float4 sel = float4(wi == 0, wi == 1, wi == 2, wi == 3);
                oc = wi == 0 ? bc0 : wi == 1 ? bc1 : wi == 2 ? bc2 : bc3;
                ol = wi == 0 ? bl0 : wi == 1 ? bl1 : wi == 2 ? bl2 : bl3;
                os = dot(bs, sel);
                float3 nl = LP.xyz - camPos;
                if (wi == 0) { bc0 = contrib; bl0 = nl; }
                else if (wi == 1) { bc1 = contrib; bl1 = nl; }
                else if (wi == 2) { bc2 = contrib; bl2 = nl; }
                else { bc3 = contrib; bl3 = nl; }
                bw = sel > 0 ? lw : bw;
                bs = sel > 0 ? slot : bs;
            }
            if (os >= 0) oc *= LampMapVis(world, n, ol + camPos, os, noise, false);
            sum += oc;
        } else sum += contrib;
      }
    }
    // the 4 strongest: soft shadows (1.96: a loop, not 4 copies of both shadow searches: a smaller shader)
    // 1.96j: a lamp giving under LampShadowMin of the pixel's lamp light gets no screen shadow ray (its shadow could
    // darken the pixel by that share at most: not seen; the 12 depth reads per lamp are the lamps' dearest part)
    float allW = Lum(sum) + bw.x + bw.y + bw.z + bw.w;
    if (pick)
        [loop] for (int q3 = 0; q3 < 4; ++q3) {
            float4 sel = float4(q3 == 0, q3 == 1, q3 == 2, q3 == 3);
            float w3 = dot(bw, sel);
            if (w3 > 0) {
                float3 c3 = q3 == 0 ? bc0 : q3 == 1 ? bc1 : q3 == 2 ? bc2 : bc3;
                float3 l3 = q3 == 0 ? bl0 : q3 == 1 ? bl1 : q3 == 2 ? bl2 : bl3;
                float s3 = dot(bs, sel);
                bool ss3 = shadows && w3 >= allW * P29.w;
                float vis = ss3 ? LampVis(i, rel, n, l3, dd, X, Y, noise) : 1;
                if (s3 >= 0) vis *= LampMapVis(world, n, l3 + camPos, s3, noise, true);
                sum += c3 * vis;
                if (w3 == gBestW) { gBestVis = vis; gBestSS = ss3; }
            }
        }
    return sum;
}

// One lamp's light at a point (LampShade's maths, for the sun pass at full size): irradiance x (diffuse + highlight) x n.l,
// before its shadow and zone factor. diff false: the highlight alone (1.98e: was LampSpecOne).
float3 LampOne(int k, float3 world, float3 n, float3 V, float3 albedo, float3 oneMinus, float4 Sp, float power, bool spec, bool diff)
{
    float4 LP = LampP(k), LC = LampC(k), LX = LampX(k), LD = LampD(k);
    float3 d = LP.xyz - world;
    float r2 = dot(d, d);
    float3 l = d * rsqrt(max(r2, 1e-6));
    float ndl = saturate(dot(n, l));
    if (ndl <= 0) return 0;
    float day = saturate((Lum(G[L0.x].xyz) - 0.5) / 2);
    float3 Lc = LC.rgb * (LampWindow(LX, LD, r2, l) / (r2 + 0.25)) * (((uint)LP.w & 1) ? lerp(1, P8.w, day) : 1);
    float pa = PbrAlpha(power);
    float3 brdf = diff ? albedo * oneMinus * 0.318310 : 0;
    if (P16.x > 0.5) brdf = brdf * PbrDiffK(n, V, l, pa) + PbrSpecK(n, V, l, PbrF0(Sp), pa);
    else if (spec) {
        float ndv = saturate(dot(n, V));
        float3 H = normalize(V + l);
        float ndh = saturate(dot(n, H));
        float vdh = saturate(dot(V, H));
        float sp = exp2(log2(min(ndh + 0.0001, 1)) * power) * (power + 1) * 0.039789;
        sp /= saturate(max(ndv, ndl) * vdh) + 0.0013;
        float fr = saturate(1 - vdh);
        float f5 = fr * fr * fr * fr * fr;
        brdf += (Sp.rgb + oneMinus * Sp.w * f5) * sp;
    }
    return Lc * brdf * ndl;
}

// 1.98e: the lamp light of the half-size split pass (each texel without its strongest lamp) at this pixel: from its 4
// nearest texels, those of this surface (their points on this pixel's plane, a like normal) with the same strongest lamp
// as the best of them. best: that texel's (index + 1, zone factor (< 0: it had the screen shadow ray), its shadow,
// distance); conf: how near to this pixel's plane the nearest of the 4 lies (0: none of them is this surface).
float3 LampRestAt(PSIn i, float3 rel, float3 n, float4 X, float4 Y, float sg, out float4 best, out float conf)
{
    float2 sz = P10.zw;
    float2 p = i.t0.xy * sz - 0.5;
    float2 f = frac(p);
    int2 b = (int2)floor(p);
    float tol = 0.015 * length(rel) + 0.08;
    float4 L[4], B[4];
    float W[4];
    float wm = -1;
    best = 0; conf = 0;
    [unroll] for (int k = 0; k < 4; ++k) {
        int2 o = int2(k & 1, k >> 1);
        int2 t = clamp(b + o, int2(0, 0), (int2)sz - 1);
        L[k] = tLampLight.Load(int3(t, 0));
        B[k] = tLampBest.Load(int3(t, 0));
        float2 tc = (t + 0.5) * Size.xy / sz;   // the texel's centre in this pass's pixels (where the lamp pass's ray went)
        float2 dp = tc - i.pos.xy;
        float3 rt = normalize(i.t1.xyz + X.xyz * dp.x + Y.xyz * dp.y) * (sg * L[k].w);   // its point, from the camera
        float wd = exp2(-abs(dot(rt - rel, n)) / tol);
        float3 nt = normalize(tNormal.SampleLevel(sPoint, (t + 0.5) / sz, 0).xyz * 2 - 1);   // (by uv, as the lamp pass read it)
        float wn = saturate(dot(n, nt));
        wn *= wn; wn *= wn;
        float wb = (o.x ? f.x : 1 - f.x) * (o.y ? f.y : 1 - f.y);
        W[k] = (wb + 0.02) * wd * (wn + 0.05);
        conf = max(conf, wd);
        if (W[k] > wm) { wm = W[k]; best = B[k]; }
    }
    float3 acc = 0;
    float ws = 0;
    [unroll] for (int k2 = 0; k2 < 4; ++k2) {
        float w = abs(B[k2].x - best.x) < 0.5 ? W[k2] : 0;
        acc += L[k2].rgb * w;
        ws += w;
    }
    return ws > 1e-20 ? acc / ws : 0;
}

// Which lamps light which part of the screen: one pixel per screen tile, 256 bits (a lamp each). A lamp's light is a
// sphere (the light radius); it reaches the tile when the sphere is inside all four side planes of the tile's view
// pyramid. This frame's camera (record at t28) and view rays, so nothing lags behind when the camera turns.
struct TileOut { uint4 a : SV_Target0; uint4 b : SV_Target1; uint4 c : SV_Target2; uint4 d : SV_Target3; uint4 e : SV_Target4; uint4 f : SV_Target5; };
// 1.98f: the depth cut's first step, one pixel per 8 x 8 block of the depth buffer (4 x 4 of them a tile): its surfaces'
// nearest and furthest distance and whether it has sky. PS_Tiles read all 1024 pixels of its tile one after another in
// a single thread (3600 threads at 1440p: each read waited for the last); here 64 reads go out together in many pixels.
float4 PS_TileZ(PSIn i) : SV_Target0
{
    float4 Xf = ddx(i.t1) / 8, Yf = ddy(i.t1) / 8;
    uint dw, dh;
    tDepth.GetDimensions(dw, dh);
    int2 pb = int2(i.pos.xy) * 8;
    float4 t00 = i.t1 - Xf * 3.5 - Yf * 3.5;
    float dmin = 1e9, dmax = 0, sky = 0;
    [unroll] for (int py = 0; py < 8; ++py)
        [unroll] for (int px = 0; px < 8; ++px) {
            int2 q = pb + int2(px, py);
            bool ok = q.x < (int)dw && q.y < (int)dh;
            float4 tq = t00 + Xf * px + Yf * py;
            float dq = tDepth.Load(int3(min(q, int2(dw, dh) - 1), 0)).x - tq.w;
            bool surf = ok && abs(dq) >= 1e-9;
            sky = ok && !surf ? 1 : sky;   // the sky: no surface
            float lq = length(tq.xyz / (surf ? dq : 1));
            dmin = surf ? min(dmin, lq) : dmin;
            dmax = surf ? max(dmax, lq) : dmax;
        }
    return float4(dmin, dmax, sky, 0);
}

TileOut PS_Tiles(PSIn i)
{
    float3 X = ddx(i.t1.xyz) * 0.5, Y = ddy(i.t1.xyz) * 0.5;
    // 1.96j: the tile's surfaces' nearest and furthest distance (every pixel of its 32 x 32 in the depth buffer): a lamp
    // whose light sphere lies wholly nearer or further reaches none of them (a wall's tile: not the 100 lamps down the
    // street behind it). Exact: the per-pixel range check in LampShade is the same sphere. 1.98f: from PS_TileZ (t90).
    float dmin = 1e9, dmax = 0;
    bool skyIn = false;
    if (P23.w > 0.5) {
        int2 zb = int2(i.pos.xy) * 4;
        [unroll] for (int q = 0; q < 16; ++q) {
            float4 z = tTileZ.Load(int3(zb + int2(q & 3, q >> 2), 0));
            dmin = min(dmin, z.x); dmax = max(dmax, z.y);
            skyIn = skyIn || z.z > 0.5;
        }
    }
    // forward = t1 x the sign of the ray scale (depth - w): negative in the game (and for the sky, as in PS_Editor)
    float dd = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x - i.t1.w;
    float sg = abs(dd) > 1e-9 ? sign(dd) : -1;
    float3 c = sg * i.t1.xyz;
    float3 r0 = sg * (i.t1.xyz - X - Y), r1 = sg * (i.t1.xyz + X - Y), r2 = sg * (i.t1.xyz + X + Y), r3 = sg * (i.t1.xyz - X + Y);
    float3 p0 = normalize(cross(r0, r1)), p1 = normalize(cross(r1, r2)), p2 = normalize(cross(r2, r3)), p3 = normalize(cross(r3, r0));
    p0 *= sign(dot(p0, c)); p1 *= sign(dot(p1, c)); p2 *= sign(dot(p2, c)); p3 *= sign(dot(p3, c));
    float3 cam = tCamPrev.Load(int3(3, 0, 0)).xyz;
    float R = P8.z;
    uint4 wa = 0, wb = 0, wc4 = 0, wd = 0, we = 0, wf = 0;   // (1.96: no array indexed at run time: scratch memory on AMD)
    bool cut = P23.w > 0.5;
    // 1.96k: the glow (LampGlow) runs along the view ray to the surface (300 m into the sky): a lamp whose light sphere
    // starts more than its radius past the tile's furthest surface adds under T / R^2 there against the pi / h of one
    // in front: not seen (a street's tile behind a wall: not the 100 lamps down it). Car lights have no glow at all.
    float gEnd = skyIn || !cut ? 300 : min(dmax, 300);   // (1.98f: without the cut dmax is 0: the glow's tiles were cut too)
    int cnt = min(LampN.x, 256);
    [loop] for (int w = 0; w * 32 < cnt; ++w) {
        uint word = 0, wordC = 0, wordG = 0;
        int k1 = min(cnt, w * 32 + 32);
        // 1.98f: 8 lamps at a time, their 16 reads first (out together: one at a time, each waited for the last)
        [loop] for (int k0 = w * 32; k0 < k1; k0 += 8) {
            float4 LPk[8], LXk[8];
            [unroll] for (int j = 0; j < 8; ++j) { int kj = min(k0 + j, k1 - 1); LPk[j] = LampP(kj); LXk[j] = LampX(kj); }
            [unroll] for (int j2 = 0; j2 < 8; ++j2) {
                int k = k0 + j2;
                float3 rel = LPk[j2].xyz - cam;
                float2 xk = LXk[j2].yz;
                float rk = xk.x;
                float Rk = rk > 0 ? rk : R;
                if (k < k1 && dot(p0, rel) > -Rk && dot(p1, rel) > -Rk && dot(p2, rel) > -Rk && dot(p3, rel) > -Rk) {
                    word |= 1u << (uint)(k & 31);
                    float dl = length(rel);
                    if (!cut || (dl - Rk < dmax && dl + Rk > dmin)) wordC |= 1u << (uint)(k & 31);
                    if (xk.y <= 0.5 && dl - Rk < gEnd + Rk) wordG |= 1u << (uint)(k & 31);
                }
            }
        }
        int wc = w & 3;
        uint4 sel = uint4(wc == 0, wc == 1, wc == 2, wc == 3);
        uint4 put = word * sel, putC = wordC * sel, putG = wordG * sel;
        if (w < 4) { wa |= put; wc4 |= putC; we |= putG; } else { wb |= put; wd |= putC; wf |= putG; }
    }
    TileOut o;
    o.a = wa;
    o.b = wb;
    o.c = wc4;
    o.d = wd;
    o.e = we;
    o.f = wf;
    return o;
}

// Output of the sun pass as result = dest * K + S: written directly (copy variant, dest read from the
// copy of the frame) or by the blender (BLEND_OUT, dual-source: no copy of the frame at all).
// ---- our sun shadows (sunshadow.inc): four square cascades around the camera, their texel grid fixed in the world:
// 0 in t57 (drawn every frame); 1 = t64 (its still objects, kept) + t65 (moving things and cars, every frame), 2 = t61
// (kept) + t66 (moving), 3 = t62 (kept): in shadow if either says so; the constants (b7) are the ones they were drawn with.
cbuffer SunShadowCB : register(b7)
{
    float4 SM[12];   // cascade k: rows 3k, 3k+1, 3k+2: world (x, y, z, 1) -> x, y (-1..1, y up), depth (0..1, away from the sun)
    float4 SC[4];    // cascade k: half size (m), texel (m), depth per metre, 1 / half size
    float4 SL;       // the sun's direction (light -> scene)
    float4 SR, SU;   // the maps' right and up (world)
    float4 SP;       // penumbra per metre of caster distance (the sun's angle), sharpest edge (m), widest penumbra searched (m), smoothing
    float4 SP2;      // map size (texels), 1 / size, history usable, cascades
    float4 SP3;      // mask size (pixels; half the frame's or the frame's), the frame's size
    float4 SP4;      // PS_SunUp: texels around that differ by more than x: the pixel made at full resolution; (test: mark those);
                     // casters up to z m away are found when the sun has moved since a map was drawn; w: our sun (SunPath) on
    float4 SD[4];    // cascade k: its shadows' move per metre of caster distance since its map was drawn (the sun then -> now),
                     // metres along the map's right, up; w its length (0 for 0: drawn every frame)
};
Texture2D<float> tSunSM : register(t57);
Texture2D<float> tSunC1 : register(t64);
Texture2D<float> tSunC1Cars : register(t65);
Texture2D<float> tSunC2Cars : register(t66);
Texture2D<float> tSunFar2 : register(t61);
Texture2D<float> tSunFar3 : register(t62);
Texture2D<float2> tSunMask : register(t58);   // at the frame's resolution: visibility, cascade (0..3 ours, 4 past them, -1 sky)
Texture2D<float4> tSunRaw : register(t59);    // mask resolution, this frame: visibility, caster distance (m), N.L, cascade
Texture2D<float4> tSunHist : register(t60);   // mask resolution, smoothed: visibility, frames + 64 x (cascade + 1), N.L, distance
SamplerComparisonState sSunCmp : register(s15);

float3 SsCoord(int k, float3 w) { float4 p = float4(w, 1); return float3(dot(SM[k * 3], p), dot(SM[k * 3 + 1], p), dot(SM[k * 3 + 2], p)); }
// a cascade's depth at uv (0..1, kept half a texel inside), and its comparison (1 = lit), bilinear
float SsDepth(int k, float2 uv)
{
    uv = clamp(uv, SP2.y * 0.5, 1 - SP2.y * 0.5);
    if (k == 0) return tSunSM.SampleLevel(sPoint, uv, 0);
    if (k == 1) return min(tSunC1.SampleLevel(sPoint, uv, 0), tSunC1Cars.SampleLevel(sPoint, uv, 0));
    return k == 2 ? min(tSunFar2.SampleLevel(sPoint, uv, 0), tSunC2Cars.SampleLevel(sPoint, uv, 0)) : tSunFar3.SampleLevel(sPoint, uv, 0);
}
float SsCmp(int k, float2 uv, float z)
{
    uv = clamp(uv, SP2.y * 0.5, 1 - SP2.y * 0.5);
    if (k == 0) return tSunSM.SampleCmpLevelZero(sSunCmp, uv, z);
    if (k == 1) return tSunC1.SampleCmpLevelZero(sSunCmp, uv, z) * tSunC1Cars.SampleCmpLevelZero(sSunCmp, uv, z);
    return k == 2 ? tSunFar2.SampleCmpLevelZero(sSunCmp, uv, z) * tSunC2Cars.SampleCmpLevelZero(sSunCmp, uv, z) : tSunFar3.SampleCmpLevelZero(sSunCmp, uv, z);
}
// 16 points spread evenly over a unit disk (golden angle, radius sqrt)
static const float2 kVogel16[16] = {
    float2(0.17678, 0.00000), float2(-0.22577, 0.20683), float2(0.03456, -0.39377), float2(0.28457, 0.37117),
    float2(-0.52222, -0.09237), float2(0.49470, -0.31468), float2(-0.16547, 0.61553), float2(-0.31556, -0.60759),
    float2(0.68464, 0.25003), float2(-0.71226, 0.29401), float2(0.34335, -0.73373), float2(0.25373, 0.80893),
    float2(-0.76475, -0.44319), float2(0.89713, -0.19723), float2(-0.54751, 0.77877), float2(-0.12649, -0.97609) };

// The sun's visibility at a point (1 = lit), this frame: x visibility, y caster distance (m), z N.L, w cascade (-1 sky).
// The cascade that holds the point; the casters searched around the point in the map: their distance from it along the
// sun sets the penumbra as a real sun's does (0.53 deg: 0.93 cm per metre of distance: sharp where a shadow starts,
// soft far from its caster); then the map compared over a disk of that size (bilinear taps). Every tap has its depth on
// the receiver's plane (no stripes on walls seen at an angle, no shadow lifted off the ground); the point is lifted off
// its surface by a texel or two. Rotated per pixel and frame; PS_SunTemporal averages the frames.
// 1.26: a kept map (1-3) was drawn with the sun of then: a caster t m away along the sun now throws its shadow SD[k].xy x t
// m off from where that map has it, so the taps read the map that far off (the shadows follow the sun every frame; a
// map drawn again changes nothing). The caster search is centred halfway along that shift for casters up to SP4.z m and
// wider by half of it (so the casters a newer sun brings in are found); their distance is from the taps within the
// usual search disk around the point if any (the wider disk reaches deeper into a caster: too far), else from all.
// Each tap's distance is from the receiver's plane under it.
// ray: the view ray (t1) at the pixel; gN: the surface's normal from the screen derivatives, nG: the G-buffer's.
// 1.54: the city's sun shadow from the rain map (sunshadow.inc): per texel of that map (its 512 m, 0.5 m texels: the
// city's height from above, whatever was ever drawn, behind the camera too) the height under which a point is in the
// shadow of something 10..250 m towards the sun (nearer casters: our cascades have them)
Texture2D<float> tCity : register(t72);
float PS_CityShadow(PSIn i) : SV_Target0
{
    float2 uv = i.pos.xy / 1024;
    float2 xz = float2(RN0.x + (uv.x - 0.5) * 2 * RN0.z, RN0.y - (uv.y - 0.5) * 2 * RN0.z);
    float3 L = -SL.xyz;   // towards the sun
    float hl = length(L.xz);
    if (L.y <= 0.02 || hl < 1e-3 || RN1.y < 0.5) return -1e4;
    float2 d = L.xz / hl;
    float tanE = L.y / hl, hs = -1e4;
    [loop] for (int k = 0; k < 64; ++k) {
        float s = 10 + k * 1.5 + k * k * 0.035;   // 10 .. ~245 m
        float2 p = xz + d * s;
        float2 u = float2((p.x - RN0.x) / RN0.z * 0.5 + 0.5, 0.5 - (p.y - RN0.y) / RN0.z * 0.5);
        if (any(u < 0) || any(u > 1)) break;
        hs = max(hs, RN0.w - tRain.SampleLevel(sPoint, u, 0) * RN1.x - s * tanE);
    }
    return hs;
}
// how lit a point is by the city's shadow (1: not in it)
float CityLit(float3 world)
{
    if (SD[0].z < 0.5) return 1;
    float2 u = float2((world.x - RN0.x) / RN0.z * 0.5 + 0.5, 0.5 - (world.z - RN0.y) / RN0.z * 0.5);
    if (any(u < 0.01) || any(u > 0.99)) return 1;
    return saturate((world.y + 0.3 - tCity.SampleLevel(sLin, u, 0)) / 1.2);
}
// 1.53 / 1.61: a wider cascade's far caster this one lost (each is drawn from what the game draws for its shadows now: a
// building beyond them missing, a lit wedge in its big shadow, ragged where the cascades meet): a caster over minM metres
// away along the sun there (not this surface's own) -> its shadow, 5 taps where it falls now. x: visibility, y: metres,
// z: the cascade (-1: none)
float3 SsFarCheck(int k, float3 world, float3 n, float lift, float2x2 rot, float minM, float2 grad)
{
    [loop] for (int k2 = k + 1; k2 < (int)SP2.w; ++k2) {
        float3 c2 = SsCoord(k2, world + n * SC[k2].y * lift);
        if (max(abs(c2.x), abs(c2.y)) > 0.95) continue;
        float2 uv2 = c2.xy * float2(0.5, -0.5) + 0.5;
        // 1.62: a low sun: a coarse texel of flat ground spans metres along the sun (its own depth over a texel: the
        // receiver's slope x the texel): that is not a caster (the ground shaded itself: a mess of patches in the morning)
        float slopeM = SC[k2].y * (2 + 1.5 * length(grad));
        float bm = (c2.z - SsDepth(k2, uv2)) / SC[k2].z;          // metres to a caster along the sun
        if (bm < max(max(minM, SC[k2].y * 4), slopeM * 2)) continue;
        float2 sh2 = SD[k2].xy * bm;
        float r2 = SC[k2].y * 1.5, acc2 = 0;
        [unroll] for (int t = 0; t < 5; ++t) {
            float2 o = (t == 0 ? float2(0, 0) : mul(rot, kVogel16[t * 3]) * r2) + sh2;
            float zt = c2.z + (dot(grad, o - sh2) - max(0.5, slopeM)) * SC[k2].z;   // (the receiver's plane under the tap)
            acc2 += SsCmp(k2, uv2 + float2(o.x, -o.y) * (0.5 * SC[k2].w), zt);
        }
        if (acc2 < 4.5) return float3(acc2 / 5, bm, k2);
    }
    return float3(1, 0, -1);
}
// 2.1.0 (SunMaskHalf): par 0 / 1: the even / odd 8 of the 16 taps (the caster search, the penumbra's disk) this frame,
// the other 8 the next (PS_SunTemporal averages them); -1: all 16
float4 SunMaskAt(float4 ray, float depth, float3 gN, float3 nG, float noise, float3 camPos, int par)
{
    int ts = par >= 0 ? 2 : 1, tn = 16 / ts, tb = max(par, 0);
    float dd = depth - ray.w;
    if (abs(dd) < 1e-9) return float4(1, 0, 0, -1);
    float3 rel = ray.xyz / dd;
    if (length(rel) > 3000.0) return float4(1, 0, 0, -1);
    float3 world = rel + camPos;
    float3 n = dot(gN, nG) > 0.5 ? gN : nG;    // the surface's own normal; at edges (no good derivative) the G-buffer's
    float ndl = dot(n, -SL.xyz);
    // the cascade: the finest that holds the point with the search around it; in its outer 15% now and then the next one
    int k = 4;
    float band = 0;
    // 1.63 (test, ShadowOnly): one map alone wherever it reaches, nothing from the others (no blend, no far casters)
    int only = (int)(SD[1].z + 0.5) - 1;
    if (only >= 0) {
        if (only >= (int)SP2.w) return float4(1, 0, ndl, 4);
        float3 co = SsCoord(only, world);
        if (max(abs(co.x), abs(co.y)) > 1 - (SP.z * 0.5 + 3 * SC[only].y) * SC[only].w) return float4(1, 0, ndl, 4);
    }
    [loop] for (int q = 0; q < 4; ++q) {
        if (q >= (int)SP2.w || only >= 0) break;
        float3 c = SsCoord(q, world);
        float e = max(abs(c.x), abs(c.y));
        float lim = 1 - (SP.z * 0.5 + 3 * SC[q].y) * SC[q].w;
        if (e < lim) {
            float b = saturate((e - lim * 0.85) / (lim * 0.15));
            if (frac(noise * 7.31 + 0.37) < b) { band = 1; continue; }   // the next one this frame (the smoothing blends them)
            k = q;
            break;
        }
    }
    if (only >= 0) k = only;
    if (k > 3) {   // past our maps: the game's map (3: still blended with ours)
        float v = ((L2.z & F_SHADOW) && SP4.w < 0.5) ? SunVisibility(world + n * 0.15 - SL.xyz * 0.3) : 1;   // (our sun: the game's map points elsewhere)
        return float4(v, 0, ndl, band > 0 ? 3 : 4);
    }
    if (ndl <= 0) return float4(0, 0, ndl, k);   // facing away from the sun: its own shadow
    float tex = SC[k].y;
    float lift = 1.5 + 2.0 * (1 - ndl);
    // the receiver's plane: metres of depth (along the sun) per metre along the map's right and up
    float2 grad = clamp(float2(dot(n, SR.xyz), dot(n, SU.xyz)) / max(ndl, 0.05), -8, 8);
    float sn, cs;
    sincos(noise * 6.2831853, sn, cs);
    float2x2 rot = float2x2(cs, -sn, sn, cs);
    // 1) the casters around: 16 taps over the widest penumbra searched (in the next cascade when it spans many texels)
    float searchM = max(SP.z * 0.5, tex * 2);
    int ks = (searchM > 24 * tex && k + 1 < (int)SP2.w && only < 0) ? k + 1 : k;
    float3 c0 = SsCoord(ks, world + n * SC[ks].y * lift);
    float2 uvS = c0.xy * float2(0.5, -0.5) + 0.5;
    float biasS = SC[ks].y * 1.5;
    float2 shS = SD[ks].xy * (SP4.z * 0.5);                        // (the sun's move since the map: see above)
    float searchR = searchM + SD[ks].w * SP4.z * 0.5;
    float bSum = 0, bN = 0, lSum = 0, lN = 0;
    [loop] for (int s0 = 0; s0 < tn; ++s0) {
        int s = s0 * ts + tb;
        float2 o = mul(rot, kVogel16[s]) * searchR + shS;          // metres along the map's right, up
        float zp = c0.z + dot(grad, o) * SC[ks].z;                  // the receiver's plane there
        float st = SsDepth(ks, uvS + float2(o.x, -o.y) * (0.5 * SC[ks].w));
        if (st < zp - biasS * SC[ks].z) {
            bSum += zp - st; bN += 1;
            if (dot(o, o) <= searchM * searchM) { lSum += zp - st; lN += 1; }
        }
    }
    if (bN < 0.5 && only >= 0) return float4(1, 0, ndl, k);
    if (bN < 0.5) {                                                // nothing between it and the sun in this cascade:
        // 1.53: but a wider kept one may hold a far caster this one lost (this one is drawn from what the game draws for
        // its shadows now; a building beyond them was missing: a lit square cut out of its big shadow). A caster over
        // 2 m away along the sun there (not this surface's own: no acne) -> its shadow, 5 taps where it falls now
        float3 fc = SsFarCheck(k, world, n, lift, rot, 2.0, grad);
        if (fc.z >= 0) return float4(fc.x, fc.y, ndl, fc.z);
        float cl = CityLit(world);   // (1.54: buildings our maps lost: out of the game's shadow view, behind the camera)
        return float4(cl, cl < 1 ? 30 : 0, ndl, k);
    }
    float blockerM = (lN > 0.5 ? lSum / lN : bSum / bN) / SC[ks].z;   // how far the casters are, along the sun
    float penM = max(blockerM * SP.x, SP.y);                       // the penumbra's full width
    float rf = min(penM * 0.5, searchM);
    int kf = (rf > 24 * tex && k + 1 < (int)SP2.w && only < 0) ? k + 1 : k;
    float2 shF = SD[kf].xy * blockerM;                             // where those casters' shadow is now
    if (bN > tn - 0.5 && length(shF - shS) + rf < searchR * 0.9) return float4(0, blockerM, ndl, k);   // covered all around: full shadow
    // 2) the map compared over the penumbra's disk (in the next cascade when that disk spans many texels)
    float texF = SC[kf].y;
    float3 cf = SsCoord(kf, world + n * texF * lift);
    float2 uvF = cf.xy * float2(0.5, -0.5) + 0.5;
    float r = max(rf, texF * 0.75);
    float acc = 0;
    [loop] for (int t0 = 0; t0 < tn; ++t0) {
        int t = t0 * ts + tb;
        float2 o = mul(rot, kVogel16[t]) * r + shF;
        float zt = cf.z + (dot(grad, o) - texF) * SC[kf].z;
        acc += SsCmp(kf, uvF + float2(o.x, -o.y) * (0.5 * SC[kf].w), zt);
    }
    float v = acc / tn;
    // 1.61: casters here (a post, a tree) and still a far building this cascade lost: the wider ones asked as well
    // (1.53 asked them only where this one had nothing at all around)
    if (v > 0.02 && only < 0) {
        float3 fc = SsFarCheck(k, world, n, lift, rot, max(4.0, blockerM * 2), grad);
        if (fc.z >= 0 && fc.x < v) return float4(fc.x, fc.y, ndl, fc.z);
    }
    return float4(v, blockerM, ndl, k);
}

// 1.25: the mask is made at half the frame's resolution (SP3: the mask's size, the frame's). Its texel p stands for the
// frame's pixel p x 2 (its top left one; at full resolution p itself): that pixel's depth and normal, and the view ray
// there (the ray is affine on screen: moved from the texel's centre along its derivatives).
int SsScale() { return SP3.z > SP3.x * 1.5 ? 2 : 1; }
int2 SsPix(PSIn i, out float4 ray)
{
    int sc = SsScale();
    int2 fp = min(int2(i.pos.xy) * sc, int2(SP3.zw) - 1);
    float o = 0.5 / sc - 0.5;   // that pixel's centre from the texel's, in texels
    ray = i.t1 + (ddx(i.t1) + ddy(i.t1)) * o;
    return fp;
}
float3 GeoNRay(float4 ray, float depth)
{
    float dd = depth - ray.w;
    dd = abs(dd) < 1e-9 ? 1e-9 : dd;
    float3 r = ray.xyz / dd;
    float3 g = cross(ddy(r), ddx(r));
    float l = length(g);
    if (!(l > 1e-20) || abs(depth - ray.w) < 1e-9) return 0;
    g /= l;
    return dot(g, r) > 0 ? -g : g;
}

float4 PS_SunMask(PSIn i) : SV_Target0
{
    float3 camPos = 0;
    [loop] for (int cq = 0; cq < 1 + (int)(P2.w * 0); ++cq) camPos = G[L1.w].xyz;
    float4 ray;
    int2 fp = SsPix(i, ray);
    float2 uv = (fp + 0.5) / SP3.zw;
    float depth = tDepth.SampleLevel(sPoint, uv, 0).x;
    float3 gN = GeoNRay(ray, depth);
    float3 nG = normalize(tNormal.SampleLevel(sPoint, uv, 0).xyz * 2 - 1);
    return SunMaskAt(ray, depth, gN, nG, Ign(i.pos.xy), camPos, ((int)P39.w & 1) ? ((int)P2.w & 1) : -1);
}

// The mask smoothed over frames: the last frame's value found where this point was (its distance must agree), kept
// within this frame's values around the texel (a moving shadow leaves no trail), averaged with this frame's.
// x visibility, y frames + 64 x (cascade + 1) (0: sky), z N.L, w distance. At the mask's resolution.
float4 PS_SunTemporal(PSIn i) : SV_Target0
{
    float3 camPos = 0;
    [loop] for (int cq = 0; cq < 1 + (int)(P2.w * 0); ++cq) camPos = G[L1.w].xyz;
    int2 p = int2(i.pos.xy);
    float4 r = tSunRaw.Load(int3(p, 0));
    float4 ray;
    int2 fp = SsPix(i, ray);
    float depth = tDepth.SampleLevel(sPoint, (fp + 0.5) / SP3.zw, 0).x;
    float dd = depth - ray.w;
    if (abs(dd) < 1e-9 || r.w < 0) return float4(1, 0, 0, 6e4);
    float3 rel = ray.xyz / dd;
    float dist = length(rel);
    float mn = r.x, mx = r.x;
    int2 pmax = int2(SP3.xy) - 1;
    [unroll] for (int k = 0; k < 8; ++k) {
        int2 o = int2(k < 3 ? k - 1 : k == 3 ? -1 : k == 4 ? 1 : k - 6, k < 3 ? -1 : k < 5 ? 0 : 1);
        float v = tSunRaw.Load(int3(clamp(p + o, 0, pmax), 0)).x;
        mn = min(mn, v);
        mx = max(mx, v);
    }
    float v = r.x, frames = 1;
    float2 uv;
    float pd;
    if (SP2.z > 0.5 && Reproject(HistPoint(rel + camPos, (fp + 0.5) / SP3.zw), dd, uv, pd)) {   // (1.59: the player's car by its motion)
        // the texel whose pixel is nearest (a texel's pixel is its top left one at half resolution)
        float4 h = tSunHist.SampleLevel(sPoint, uv + (0.5 - 0.5 / SsScale()) / SP3.xy, 0);
        if (h.y >= 64 && abs(h.w - pd) < pd * 0.02 + 0.08) {
            frames = min(fmod(h.y, 64) + 1, 32);
            v = lerp(clamp(h.x, mn, mx), r.x, max(1 / frames, 1 - SP.w));
        }
    }
    return float4(v, frames + 64 * (r.w + 1), r.z, dist);
}

// 1.25: the mask at the frame's resolution, from the smoothed one at half: each pixel averages the mask texels next to
// it (they stand for the pixels 2p) that lie on its own surface: their point (the view ray at their pixel, their
// distance) within a few cm of this pixel's plane (and 0.4% of the distance), their N.L near this pixel's (a corner
// between a lit and a shaded face is not blended). Made here as at full resolution, with a noise fixed in time (no
// smoothing over frames for it): a pixel none of them shares a surface with (something thinner than two pixels: a post,
// a wire, a fence bar far off), and one between texels that differ a lot (a sharp shadow edge: kept to the pixel).
// x visibility, y cascade (-1 sky).
float IgnStill(float2 p) { return frac(52.9829189 * frac(dot(p, float2(0.06711056, 0.00583715)))); }
float2 PS_SunUp(PSIn i) : SV_Target0
{
    float3 camPos = 0;
    [loop] for (int cq = 0; cq < 1 + (int)(P2.w * 0); ++cq) camPos = G[L1.w].xyz;
    int2 q = int2(i.pos.xy);
    float depth = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x;
    float3 gN = GeoN(i, depth);
    float4 X = ddx(i.t1), Y = ddy(i.t1);
    float dd = depth - i.t1.w;
    if (abs(dd) < 1e-9) return float2(1, -1);
    float3 rel = i.t1.xyz / dd;
    float dist = length(rel);
    if (dist > 3000.0) return float2(1, -1);
    float3 nG = normalize(tNormal.SampleLevel(sPoint, i.t0.xy, 0).xyz * 2 - 1);
    float3 n = dot(gN, nG) > 0.5 ? gN : nG;
    float ndl = dot(n, -SL.xyz);
    int sc = SsScale();
    int2 p0 = q / sc, odd = q - p0 * sc;
    int2 pmax = int2(SP3.xy) - 1;
    float tol = 0.02 + dist * 0.004, sg = dd > 0 ? 1 : -1;
    float acc = 0, wsum = 0, casc = 9, vmin = 1, vmax = 0;
    [unroll] for (int k = 0; k < 4; ++k) {
        int2 o = int2(k & 1, k >> 1);
        if (o.x > odd.x || o.y > odd.y) continue;   // (an even pixel is a texel's own: only the odd ones lie between)
        int2 p = min(p0 + o, pmax);
        float4 h = tSunHist.Load(int3(p, 0));
        if (h.y < 64) continue;                      // sky
        float2 dp = float2(p * sc - q);
        float3 rs = i.t1.xyz + X.xyz * dp.x + Y.xyz * dp.y;
        float3 ps = normalize(rs) * (sg * h.w);      // its point (camera-relative)
        float w = saturate(2 - abs(dot(ps - rel, n)) / tol) * saturate(1 - abs(h.z - ndl) * 3);
        if (w <= 0) continue;
        acc += h.x * w;
        wsum += w;
        casc = min(casc, floor(h.y / 64) - 1);
        vmin = min(vmin, h.x);
        vmax = max(vmax, h.x);
    }
    if (wsum > 0.05 && vmax - vmin < SP4.x) return float2(acc / wsum, casc);
    float4 r = SunMaskAt(i.t1, depth, gN, nG, IgnStill(i.pos.xy), camPos, -1);
    return float2(r.x, r.w + SP4.y * 10);   // (SP4.y: the test harness counts these)
}


// ---- relief (1.11): the small shapes of a surface from its normal map. Seen from the surface's own plane (its
// geometric normal g), a texel's normal tilts by the slope of the little height field the normal map was made from:
// along a direction d the height changes by -n.d / n.g per metre. Walking from the pixel along the surface (on screen:
// the G-buffer normal at each step) and adding those slopes gives the height along the way: towards the sun, a bump
// that rises above the sun's ray shades the pixel (pebbles, the edge of a slab, mortar between bricks); in four
// directions, how much the surroundings rise around it darkens the sky light (cavities). Only near: once a pixel
// covers more than ~1 cm the detail is below it (it fades). P17: strength, depth scale, reach (m), -.
float RelSlope(float3 nq, float3 g, float3 d) { return clamp(-dot(nq, d) / max(dot(nq, g), 0.25), -3, 3); }
bool RelNormal(PSIn i, float3 q, float4 X, float4 Y, float dd, out float3 nq)
{
    nq = 0;
    float2 dp; float4 rayAt;
    if (!Project(q, i.t1, X, Y, dd, dp, rayAt)) return false;
    float2 pix = i.pos.xy + dp;
    float sd = SceneDist(pix, rayAt);
    float lq = length(q);
    if (sd < 0 || abs(sd - lq) > 0.03 + lq * 0.004) return false;   // another surface there (an edge): stop
    nq = normalize(tNormal.SampleLevel(sPoint, pix / Size.xy, 0).xyz * 2 - 1);
    return true;
}
// 1.98g: RelNormal for the point o + d t of a ray set up once (ProjSetup): its depth and its normal read together (the
// normal no longer waits on the depth's test), the steps' reads together too (Relief below): one after another, each
// waiting for the last, they were most of relief's cost (1.98f profile: its sky part 0.85 ms by day, 1.1 at night)
bool RelNormalR(PSIn i, RayProj rp, float3 q, float t, float4 X, float4 Y, out float3 nq)
{
    float2 dp; float4 rayAt;
    bool ok = ProjAt(rp, t, i.t1, X, Y, dp, rayAt);
    float2 uv = (i.pos.xy + dp) / Size.xy;
    float d = tDepth.SampleLevel(sPoint, uv, 0).x - rayAt.w;
    nq = normalize(tNormal.SampleLevel(sPoint, uv, 0).xyz * 2 - 1);
    bool surf = abs(d) >= 1e-9;
    float lq = length(q), sd = length(rayAt.xyz / (surf ? d : 1));
    return ok && all(uv >= 0) && all(uv <= 1) && surf && abs(sd - lq) <= 0.03 + lq * 0.004;   // (as SceneDist, RelNormal)
}
// x: the sun's visibility, y: the sky light's (1 = open). 1.98d: sunOn: the march towards the sun (12 steps) only where
// its result shows (x multiplies the contact shadow, which acts only with the sun lit there: see PS_Sun)
float2 Relief(PSIn i, float3 rel, float3 n, float3 g, float3 toSun, float dd, float4 X, float4 Y, float noise, float str, bool sunOn)
{
    float2 r = 1;
    if (str <= 0) return r;
    float pxM = length(X.xyz / dd);                 // metres per pixel, about
    float fade = saturate(1.6 - pxM / 0.01);        // full below 6 mm a pixel, gone at 16 mm
    if (fade <= 0 || dot(n, g) > 0.9995) return r;  // no detail
    float ds = max(pxM * 1.3, 0.002);
    float reach = P17.z, depth = P17.y;
    // the sun: the height towards it against the ray's rise
    float ng = dot(toSun, g);
    float3 sd = toSun - g * ng;
    float sl = length(sd);
    if (sunOn && PerfT() != 2 && ng > 0.02 && sl > 1e-3) {
        sd /= sl;
        float tanE = ng / sl, h = 0, prev = RelSlope(n, g, sd), occ = 0;
        // (1.98g: 2 batches of 6 steps, each batch's 12 reads together; out between them at an edge or past the reach)
        RayProj rp = ProjSetup(rel, sd, i.t1, X, Y, dd);
        bool alive = true;
        [loop] for (int hb = 0; hb < 2; ++hb) {
            float3 nqs[6];
            bool oks[6];
            [unroll] for (int j = 0; j < 6; ++j) {
                float s = (hb * 6 + j + noise) * ds + ds;
                oks[j] = RelNormalR(i, rp, rel + sd * s, s, X, Y, nqs[j]);
            }
            [unroll] for (int j2 = 0; j2 < 6; ++j2) {
                float s = (hb * 6 + j2 + noise) * ds + ds;
                alive = alive && s <= reach && oks[j2];
                float sl2 = RelSlope(nqs[j2], g, sd);
                float hn = h + 0.5 * (sl2 + prev) * ds * depth;
                occ = alive ? max(occ, (hn - s * tanE) / (0.003 + s * 0.12)) : occ;   // soft: a wide edge (1.12)
                h = alive ? hn : h;
                prev = alive ? sl2 : prev;
            }
            if (!alive) break;
        }
        r.x = 1 - min(saturate(occ) * fade * str, 0.85);   // never black: the sky lights a little shadow too
    }
    if (PerfT() == 1) return r;   // (1.98f: a test)
    // the sky: how far the surroundings rise (4 directions, turned per pixel)
    float3 t = normalize(abs(g.y) < 0.9 ? cross(g, float3(0, 1, 0)) : cross(g, float3(1, 0, 0)));
    float3 b = cross(g, t);
    float sn, cs;
    // 2.1.0 (ReliefSky2, P39.w & 2): 2 opposite directions, turned per pixel and frame over half a circle (was 4 over a
    // quarter): half the reads; the turn changes every frame as before
    int nA = ((int)P39.w & 2) ? 2 : 4;
    sincos(noise * (nA == 2 ? 3.1415927 : 1.5708), sn, cs);
    float occA = 0;
    // (1.98g: a loop of the 4 directions, each one's 5 steps' 10 reads together; was 4 unrolled loops reading one by one)
    [loop] for (int a = 0; a < nA; ++a) {
        float3 d = a == 0 ? t * cs + b * sn : a == 1 ? -t * cs - b * sn : a == 2 ? b * cs - t * sn : -b * cs + t * sn;
        float h = 0, prev = RelSlope(n, g, d), hor = 0;
        RayProj rp = ProjSetup(rel, d, i.t1, X, Y, dd);
        float3 nqs[5];
        bool oks[5];
        [unroll] for (int k = 0; k < 5; ++k) {
            float s = (k + 1) * ds * 1.5;
            oks[k] = RelNormalR(i, rp, rel + d * s, s, X, Y, nqs[k]);
        }
        bool alive = true;
        [unroll] for (int k2 = 0; k2 < 5; ++k2) {
            float s = (k2 + 1) * ds * 1.5;
            alive = alive && s <= reach * 0.5 && oks[k2];
            float sl2 = RelSlope(nqs[k2], g, d);
            float hn = h + 0.5 * (sl2 + prev) * ds * 1.5 * depth;
            hor = alive ? max(hor, hn / s) : hor;
            h = alive ? hn : h;
            prev = alive ? sl2 : prev;
        }
        occA += saturate(hor * 1.5);
    }
    r.y = 1 - min(occA / nA * 0.7 * fade * str, 0.75);
    return r;
}
PSOut Out(PSOut o, float4 dest, float3 K, float3 S)
{
    // 1.98b: no NaN or infinity out (an AMD player: a white star round a car's glint, a green car, with the modern
    // lighting on; NVIDIA hid it). D3D's min / max return the other operand for a NaN: max(x, 0) + min(x, 0) is x, and 0
    // for a NaN; the light capped where the game's bloom would blow one pixel up into a star.
    S = min(max(S, 0), 256) + max(min(S, 0), -256);
    K = min(max(K, 0), 16);
#ifdef BLEND_OUT
    o.c = float4(S, 1);
    o.k = float4(K, 1);
#else
    o.c = float4(dest.rgb * K + S, dest.a);
#endif
    return o;
}

// 1.74: the car's simulated rain drops (carrain.inc)
Texture2D<uint> tDropAtlas : register(t73);
Texture2D<float4> tDropS : register(t74);
Texture2D<float4> tDropV : register(t75);
Texture2D<float> tDropTrail : register(t76);
Texture2D<float> tCarMap : register(t78);   // 1.80: the car's shape (carrain.inc; view 37 checks it)
float2 CrAtlas(int pl, float2 p)   // an unfolding's place (car-local m) -> atlas texel (carrain.inc's DropAtlas)
{
    if (pl == 0) return float2((p.x + 1.2) / 0.004, (p.y + 2.8) / 0.004);
    float2 o = pl == 1 ? float2(600, 0) : pl == 2 ? float2(600, 750) : pl == 3 ? float2(0, 1400) : float2(600, 1500);
    float umin = pl <= 2 ? -2.8 : -1.2;
    return o + float2((p.x - umin) / 0.004, (2.0 - p.y) / 0.004);
}
// 1.75: a bead per cell (some cells empty), alive part of its own cycle (real time): a drop lands, grows for ~10 s,
// stays, goes (taken by a run, dried); 40 .. 90 s a cycle. 1 at its centre .. 0 at its edge; o: from its centre in
// radii. stretch > 1 (vertical surfaces, v up): a teardrop, round and heavy below, drawn out and thinner above.
// 1.81: the car's shape (carrain.inc's map, 1 cm, t78): per face (0 top, 1 right, 2 left, 3 front, 4 back) the depth
// along that face's view at a place on it (1: no body there); a car-local point's place on a face, how far out it is
float2 FaceP(int pl, float3 l) { return pl == 0 ? l.xz : pl <= 2 ? l.zy : l.xy; }
float FaceOut(int pl, float3 l) { return pl == 0 ? l.y : pl == 1 ? l.x : pl == 2 ? -l.x : pl == 3 ? l.z : -l.z; }
float FaceSurf(int pl, float d) { return (pl == 0 ? 2.0 : pl <= 2 ? 1.3 : 3.0) - d * (pl == 0 ? 2.5 : pl <= 2 ? 2.6 : 6.0); }
float CarMapD(int pl, float2 p)
{
    float2 lo = pl == 0 ? float2(-1.2, -2.8) : pl <= 2 ? float2(-2.8, -1.0) : float2(-1.2, -1.0);
    float2 hi = pl == 0 ? float2(1.2, 2.8) : pl <= 2 ? float2(2.8, 2.0) : float2(1.2, 2.0);
    if (any(p < lo) || any(p > hi)) return 1;
    return tCarMap.Load(int3(clamp(int2(CrAtlas(pl, p) * 0.4), int2(0, 0), int2(799, 899)), 0));
}
int FaceOf(float3 nl)   // a car-local normal's face (the one it is nearest; -1: facing down)
{
    float3 a = abs(nl);
    if (nl.y > 0 && a.y >= a.x && a.y >= a.z) return 0;
    if (a.x >= a.z && a.x > a.y) return nl.x > 0 ? 1 : 2;
    if (a.z > a.y) return nl.z > 0 ? 3 : 4;
    return -1;
}
// how deep inside the car's shape (its hull seen from the five sides) a car-local point is (< 0: out); pl: the face
// it is least under (the surface it would cross going out)
float HullIn(float3 l, out int pl)
{
    float m = 9;
    pl = 0;
    [unroll] for (int k = 0; k < 5; ++k) {
        float d = CarMapD(k, FaceP(k, l));
        float u = d >= 0.99999 ? -1 : FaceSurf(k, d) - FaceOut(k, l);
        if (u < m) { m = u; pl = k; }
    }
    return m;
}
// a face's normal (car-local) from its depth over +-2 cm (one-sided where the body ends; carrain.inc's Surface)
float3 FaceNormal(int pl, float2 p)
{
    float3 U = pl <= 2 && pl > 0 ? float3(0, 0, 1) : float3(1, 0, 0);
    float3 V = pl == 0 ? float3(0, 0, 1) : float3(0, 1, 0);
    float3 N = pl == 0 ? float3(0, 1, 0) : pl == 1 ? float3(1, 0, 0) : pl == 2 ? float3(-1, 0, 0) : pl == 3 ? float3(0, 0, 1) : float3(0, 0, -1);
    float rg = pl == 0 ? 2.5 : pl <= 2 ? 2.6 : 6.0;
    float d0 = CarMapD(pl, p), dl = CarMapD(pl, p - float2(0.02, 0)), dr = CarMapD(pl, p + float2(0.02, 0));
    float du = CarMapD(pl, p - float2(0, 0.02)), dn = CarMapD(pl, p + float2(0, 0.02));
    bool hl = dl < 0.99999, hr = dr < 0.99999, hu = du < 0.99999, hn = dn < 0.99999;
    float gx = hl && hr ? (dr - dl) * 0.5 : hr ? dr - d0 : hl ? d0 - dl : 0;
    float gy = hu && hn ? (dn - du) * 0.5 : hn ? dn - d0 : hu ? d0 - du : 0;
    return normalize(N + U * (gx * rg / 0.02) + V * (gy * rg / 0.02));
}
float Bead(float2 uv, float cell, float dens, float salt, float stretch, float time, out float2 o)
{
    float2 c = uv / cell, id = floor(c), f = frac(c) - 0.5;
    float h = frac(sin(dot(id + salt, float2(127.1, 311.7))) * 43758.5453);
    float h2 = frac(h * 17.13 + salt), h3 = frac(h * 31.71), h4 = frac(h * 53.37);
    float ph = frac(time / (40 + 50 * h4) + h2);
    float life = smoothstep(0, 0.2, ph) * (1 - smoothstep(0.9, 0.93, ph));
    float r = (0.13 + 0.3 * h3) * (0.45 + 0.55 * life);
    float2 d = f - (float2(h2, frac(h2 * 7.7)) - 0.5) * max(1 - 2.2 * r * stretch, 0);
    if (stretch > 1.01) {
        float up = saturate(d.y / (r * stretch));
        d.x /= 1 - 0.45 * up;
        d.y = d.y > 0 ? d.y / stretch : d.y;
    }
    o = d / max(r, 1e-4);
    return h < dens && life > 0.02 ? saturate(1 - length(o)) : -1;   // (-1: no bead in this cell now)
}
float3 PanoSky(float3 d, float gloss);
float2 RainRipple(float2 p, float t, float rate);   // 1.83 (below)
bool RfTop(float2 xz, out float top);
PSOut PS_Sun(PSIn i)
{
    PSOut o;
    // the camera position, read here and now: d3dcompiler_47 otherwise re-reads G[L1.w] later with a wrong index register
    float3 camPos = 0;
    [loop] for (int cq = 0; cq < 1 + (int)(P2.w * 0); ++cq) camPos = G[L1.w].xyz;
    float4 X = ddx(i.t1), Y = ddy(i.t1);   // the view ray is affine on screen, so any derivative is exact
#ifdef BLEND_OUT
    float4 dest = 0;
#else
    float4 dest = tDest.SampleLevel(sPoint, i.t0.xy, 0);   // by uv, so captures can render smaller
#endif
    float depth = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x;
    float3 gN = GeoN(i, depth);
#ifdef WRITE_DEPTH
    o.d = depth;
#endif
#ifdef SUN_LEAN
    int mode = 0;   // 2.1.0 (SunLean): the debug views compiled out (fewer registers: 78 -> 69; 46 without the lamps)
#else
    int mode = L2.w;
#endif
    if (mode == 1 && i.t0.x < 0.5) return Out(o, dest, 1, 0);   // split screen: left half untouched

    float dd = depth - i.t1.w;
    if (abs(dd) < 1e-9) return Out(o, dest, 1, P10.y > 0.5 && !(L2.z & F_AIRLATER) ? tGlow.SampleLevel(sPoint, i.t0.xy, 0).rgb : 0);   // the sky: lamp glow only
    float3 rel = i.t1.xyz / dd;
    float3 world = rel + camPos;
    float dist = length(rel);
    float viewDepth = L2.x >= 0 ? dot(G[L2.x].xyz, rel) : dist;
    if (dist > 3000.0) {
        // far scenery (mountains past the map): only the air; the sky itself (no depth) stays as it is
        float3 K = 1, S = 0;
        if (dist < 60000.0 && mode != 1 && !(L2.z & F_AIRLATER)) {
            float hT, sh;
            float3 insc = AirLight(rel, dist, 0.5, false, -1, camPos, hT, sh);
            K = hT;
            S = insc * (1 - hT);
        }
        if (P10.y > 0.5 && !(L2.z & F_AIRLATER)) S += tGlow.SampleLevel(sPoint, i.t0.xy, 0).rgb;
        return Out(o, dest, K, S);
    }

    float4 N = tNormal.SampleLevel(sPoint, i.t0.xy, 0);
    bool useHalf = P5.w > 0.5;
    float noise = Ign(i.pos.xy);
    float halfAo = 1, halfShafts = -1, halfContact = 1;
    float3 bounce = 0;
    if (useHalf) {
        float4 acc = HalfFetch(tHalf, i.pos.xy, dist);
        halfAo = acc.x; halfShafts = acc.y; halfContact = acc.z;
        if (P7.w > 0.5 && PerfT() != 6) bounce = HalfFetch(tGI, i.pos.xy, dist).rgb;
    }
    float4 D = tDiffuse.SampleLevel(sPoint, i.t0.xy, 0);
    float4 Sp = (L2.z & F_SPEC) ? tSpec.SampleLevel(sPoint, i.t0.xy, 0) : 0;
    float addA = (L2.z & F_ADD) ? tAdd.SampleLevel(sPoint, i.t0.xy, 0).w : 0;

    // ---- the game's sun light without shadow (same maths as the game's shader)
    float3 n = normalize(N.xyz * 2 - 1);
    float power = SpecAA(exp2(N.w * -11.0 + 11.0001), n, DepthStep(i, depth));
    float3 albedo = D.rgb * D.rgb;
    float3 oneMinus = 1 - Sp.rgb;
    float3 Ld = G[L0.y].xyz;                                  // KeyLightDirection (light -> scene)
    float3 Lc = G[L0.x].xyz;
    float ndlRaw = dot(n, -Ld);
    float ndl = saturate(ndlRaw);
    float3 V = normalize(i.t1.xyz);
    float ndvSat = saturate(dot(n, V));
    float3 lam = albedo * ndl * oneMinus * 0.318310;
    float a1 = 1 - pow(1 - 0.5 * ndvSat, 5);
    float a2 = 1 - pow(1 - 0.5 * ndlRaw, 5);
    float3 ash = albedo * oneMinus * a1 * a2 * 0.387508 * ndl;
    // the diffuse model: variants with both pick it per material, others have only one
    float flag;
    if ((L2.z & F_LAMBERT) && (L2.z & F_ASHIKH)) flag = addA > 0.992157 ? 1 : 0;
    else flag = (L2.z & F_ASHIKH) ? 1 : 0;
    float3 diff = lam + flag * (ash - lam);
    float3 specT = 0;
    if (L2.z & F_SPEC) {
        float3 H = normalize(V - Ld);
        float ndh = saturate(dot(n, H));
        float vdh = dot(V, H);
        float sp = exp2(log2(min(ndh + 0.0001, 1)) * power) * (power + 1) * 0.039789;
        sp /= saturate(max(ndvSat, ndlRaw) * vdh) + 0.0013;
        float f = saturate(1 - vdh);
        float f5 = f * f * f * f * f;
        float3 Fr = Sp.rgb + oneMinus * Sp.w * f5;
        specT = Fr * sp * ndl;
    }
    float3 U = Lc * (diff + specT);
    // 1.29 / 1.30: our sun (SunPath): the light we add has its direction and colour, times sw (it rises and sets); the
    // game's key light kept x gw (the moon at night; 0 by day: it points elsewhere)
    bool ourSun = P19.w > 0.5;
    float sw = ourSun ? P18.w : 1, gw = ourSun ? P20.x : 0;
    float3 LdN = ourSun ? P18.xyz : Ld, LcN = ourSun ? P19.rgb : Lc;
    float ndlN = ndl;
    float3 UN = U;
    [branch] if (ourSun) {
        float ndlRawN = dot(n, -LdN);
        ndlN = saturate(ndlRawN);
        float3 lamN = albedo * ndlN * oneMinus * 0.318310;
        float a2N = 1 - pow(1 - 0.5 * ndlRawN, 5);
        float3 ashN = albedo * oneMinus * a1 * a2N * 0.387508 * ndlN;
        float3 specN = 0;
        if (L2.z & F_SPEC) {
            float3 H = normalize(V - LdN);
            float ndh = saturate(dot(n, H));
            float vdh = dot(V, H);
            float sp = exp2(log2(min(ndh + 0.0001, 1)) * power) * (power + 1) * 0.039789;
            sp /= saturate(max(ndvSat, ndlRawN) * vdh) + 0.0013;
            float f = saturate(1 - vdh);
            float f5 = f * f * f * f * f;
            specN = (Sp.rgb + oneMinus * Sp.w * f5) * sp * ndlN;
        }
        UN = LcN * (lamN + flag * (ashN - lamN) + specN);
    }

    // common factors: cloud shadows and the game's alpha term
    float F = saturate(1 - (1 - D.w) * 0.8);
    if (L2.z & F_CLOUD) {
        float4 m = O[L2.y];
        F *= tCloud.SampleLevel(sWrap, world.xz * m.z + m.w, 0).y * m.x + m.y;
    }
    float Fc = F * CloudShadow(world, -LdN, sWrap);   // our clouds' shadows (sky.inc): on our sun only
    Fc *= lerp(1, SK12.x, SunDeck());   // (1.98x: SunDeck, was CloudDeck: 26 % of the sun at an overcast's full cover) 1.98n: a thick deck (overcast, storm): the sun through it as the sky's ("the sun
                                          // through a thick cloud deck"): in a storm it lit the street through thin places

    // ---- shadow map: the game's filter and ours
    float blockerM = 0, penM = 0, cascDbg = -1, usedCoarse = 0;
    // our own maps' mask (sunshadow.inc): z = cascade, 0..3 ours (3 also its blend with the game's), 4 = past them
    float2 ssU = P14.w > 0.5 ? tSunMask.Load(int3(i.pos.xy, 0)) : float2(1, -1);   // (1.98e: was P10.z, the lamps' width there)
    // 1.69: cars' bodies (OnCar: their boxes) get their own care: smooth curved paint shows what flat walls hide. The sun
    // shadow there from 5 taps 2 px apart (same cascade): our maps' texels (a mirror's shadow in steps on the door) smoothed
    float carK = 0;
    [branch] if (P34.w > 0.5 || mode == 39) carK = max(OnCar(world), OnCarLow(world, dot(gN, gN) > 0.25 ? gN.y : n.y));   // (1.98c; CarCare)
    [branch] if (carK > 0.5 && P14.w > 0.5) {
        float sm = ssU.x, nm = 1;
        [unroll] for (int q = 0; q < 4; ++q) {
            int2 o = q == 0 ? int2(2, 0) : q == 1 ? int2(-2, 0) : q == 2 ? int2(0, 2) : int2(0, -2);
            float2 t = tSunMask.Load(int3(int2(i.pos.xy) + o, 0));
            if (abs(t.y - ssU.y) < 0.5) { sm += t.x; nm += 1; }
        }
        ssU.x = sm / nm;
    }
    float4 ssM = float4(ssU.x, 0, ssU.y, 0);
    bool ssOurs = ssM.z >= 0 && (ssM.z < 3.5 || SP4.w > 0.5);   // (our sun: past our maps no shadow, not the game's map)
    if (ssOurs) {
        cascDbg = ssM.z;
        if (mode == 16 || mode == 17) {   // (the views of the caster distance and the penumbra: this frame's mask texel)
            float4 ssR = tSunRaw.Load(int3(int2(i.pos.xy) * int2(SP3.xy) / int2(SP3.zw), 0));
            blockerM = ssR.y; penM = blockerM > 0 ? max(blockerM * SP.x, SP.y) : 0;
        }
    }
    // without a shadow map the game uses a constant shadow term
    float gOrig = 1;
    if (!(L2.z & F_SHADOW) && L0.w >= 0) gOrig = G[L0.w].y * G[L0.w].y;
    float gNew = gOrig;
    if (L2.z & F_SHADOW) {
        int w = L1.z;
        float3 ls = world.y * G[w + 1].xyz + world.x * G[w].xyz + world.z * G[w + 2].xyz + G[w + 3].xyz;
        float4 so0 = G[L1.y], so1 = G[L1.y + 1], so2 = G[L1.y + 2];
        float2 cA = ls.xy, cB = ls.xy * so0.xy + so1.xy, cC = ls.xy * so0.zw + so2.xy;
        float3 sc;
        float casc;
        float scaleXY;
        if (max(abs(cA.x), abs(cA.y)) < 0.99) { sc = float3(cA * float2(0.5, -0.166667) + float2(0.5, 0.166667), ls.z); casc = 0; scaleXY = 1; }
        else if (max(abs(cB.x), abs(cB.y)) < 0.99) { sc = float3(cB * float2(0.5, -0.166667) + float2(0.5, 0.5), ls.z + so1.z); casc = 1; scaleXY = so0.x; }
        else { bool inC = max(abs(cC.x), abs(cC.y)) < 0.99; sc = float3(cC * float2(0.5, -0.166667) + float2(0.5, 0.833333), inC ? ls.z + so2.z : 0); casc = 2; scaleXY = so0.z; }

        // the game's own taps
        float r;
        if (L1.x >= 0) {
            float rad = saturate(1 - 0.025 * viewDepth);
            float2 off = G[L1.x].zw * rad;
            r = 0.2 * (CmpTap(sc.xy - off, sc.z) + CmpTap(sc.xy + off, sc.z) +
                       CmpTap(float2(sc.x + off.x, sc.y - off.y), sc.z) +
                       CmpTap(float2(sc.x - off.x, sc.y + off.y), sc.z) + CmpTap(sc.xy, sc.z));
        } else {
            r = CmpTap(sc.xy, sc.z);
        }
        float vfx = (L2.z & F_VFX) ? tVfx.SampleLevel(sLin, sc.xy, 0).x : 1;
        if (L2.z & F_VFX) r = saturate(vfx * r);
        float fade = saturate(-viewDepth * G[L0.w].w + G[L0.z].w);
        fade *= fade;
        float k = G[L0.w].y;
        float x = fade * (r - k) + k;
        gOrig = x * x;

      if (ssOurs) gNew = saturate(ssM.x);   // our maps: the sun disk's visible share (not squared like the game's)
      else if (P10.x > 0.5) {
        // ours: penumbra grows with the distance to the blocker (sun of P0.w x the real size)
        float2 texel = 1.0 / Size.zw;
        float yLo = casc / 3.0 + texel.y, yHi = (casc + 1) / 3.0 - texel.y;
        float mx = length(float3(G[w].x, G[w + 1].x, G[w + 2].x));       // light-space x per metre
        float mz = length(float3(G[w].z, G[w + 1].z, G[w + 2].z));       // light-space z per metre
        float texPerM = mx * scaleXY * 0.5 * Size.z;
        float sn, cs;
        sincos(noise * 6.2831853, sn, cs);
        float2x2 rot = float2x2(cs, -sn, sn, cs);
        // everything in metres: P1.x / P1.y = min / max softness in cm; sun size P0.w x the real sun
        float minSoftM = P1.x * 0.01, maxSoftM = P1.y * 0.01;
        float searchTex = clamp(maxSoftM * texPerM, 2, 32);
        // Distance to the caster: searched in this cascade (fine detail, keeps small objects sharp).
        // In the nearest cascade tall casters do not fit the depth range and get clamped to its
        // near plane ("pancaked"); only for those samples the wider cascade tells the real distance.
        float bSum = 0, bCnt = 0, flat = 0;
        [unroll] for (int b = 0; b < 8; ++b) {
            float2 uv = sc.xy + mul(rot, kPoisson[b * 2]) * searchTex * texel;
            uv.y = clamp(uv.y, yLo, yHi);
            float st = tShadow.SampleLevel(sPoint, uv, 0);
            if (IsBlocker(st, sc.z)) {
                bool pancaked = (L2.z & F_CMPGREAT) ? st > 0.9995 : st < 0.0005;
                if (pancaked) flat += 1; else { bSum += st; bCnt += 1; }
            }
        }
        float3 bc = sc;
        if (flat > 0 && casc < 0.5 && max(abs(cB.x), abs(cB.y)) < 0.99) {
            bc = float3(cB * float2(0.5, -0.166667) + float2(0.5, 0.5), ls.z + so1.z);
            float bTexPerM = mx * so0.x * 0.5 * Size.z;
            float bSearch = clamp(searchTex / texPerM * bTexPerM, 1, 32);   // same radius in metres
            float bBias = 0.15 * mz;                                          // must not find the receiver
            float cSum = 0, cCnt = 0;
            [unroll] for (int c = 0; c < 8; ++c) {
                float2 uv = bc.xy + mul(rot, kPoisson[c * 2 + 1]) * bSearch * texel;
                uv.y = clamp(uv.y, 1.0 / 3.0 + texel.y, 2.0 / 3.0 - texel.y);
                float st = tShadow.SampleLevel(sPoint, uv, 0);
                if (IsBlocker(st, (L2.z & F_CMPGREAT) ? bc.z + bBias : bc.z - bBias)) { cSum += st; cCnt += 1; }
            }
            if (cCnt > 0) { bSum = cSum; bCnt = cCnt; usedCoarse = 1; }
            else bc = sc;
        }
        // The distance to the caster also from the widest cascade, where every caster fits (a far crane is cut off
        // the near cascades): the larger of the two, so the softness does not depend on which cascade the receiver
        // falls in (no seams along long shadows, no sharpening when the camera comes closer).
        float coarseM = 0;
        if (max(abs(cC.x), abs(cC.y)) < 0.99) {
            float3 cc = float3(cC * float2(0.5, -0.166667) + float2(0.5, 0.833333), ls.z + so2.z);
            float cTexPerM = mx * so0.z * 0.5 * Size.z;
            float cSearch = clamp(maxSoftM * 2 * cTexPerM, 1.5, 16);
            float cBias = (0.3 + 1.5 / max(cTexPerM, 1e-3)) * mz;       // past the receiver's own texels
            float cSum = 0, cCnt = 0;
            [unroll] for (int c = 0; c < 8; ++c) {
                float2 uv = cc.xy + mul(rot, kPoisson[c * 2 + 1]) * cSearch * texel;
                uv.y = clamp(uv.y, 2.0 / 3.0 + texel.y, 1.0 - texel.y);
                float st = tShadow.SampleLevel(sPoint, uv, 0);
                if (IsBlocker(st, (L2.z & F_CMPGREAT) ? cc.z + cBias : cc.z - cBias)) { cSum += st; cCnt += 1; }
            }
            if (cCnt > 0) coarseM = abs(cc.z - cSum / cCnt) / max(mz, 1e-6);
        }
        float rn = 1;
        if (bCnt > 0 || coarseM > 0) {
            blockerM = max(bCnt > 0 ? abs(bc.z - bSum / bCnt) / max(mz, 1e-6) : 0, coarseM);
            // sharp until the caster is P2.z metres away, then the penumbra grows like a real sun's (0.53 deg) x P0.w
            penM = clamp(minSoftM + max(blockerM - SharpM, 0) * 0.00925 * P0.w, minSoftM, maxSoftM);
            float blur = clamp(penM * texPerM, 0.5, 32);
            float acc = 0;
            [unroll] for (int t = 0; t < 16; ++t) {
                float2 uv = sc.xy + mul(rot, kPoisson[t]) * blur * texel;
                uv.y = clamp(uv.y, yLo, yHi);
                acc += CmpTap(uv, sc.z);
            }
            rn = acc / 16;
        }
        if (L2.z & F_VFX) rn = saturate(vfx * rn);
        cascDbg = casc;
        float xn = fade * (rn - k) + k;
        gNew = xn * xn;
      } else gNew = gOrig;   // the game's own shadow
    } else if (ssOurs) gNew = saturate(ssM.x) * gOrig;   // a variant without the game's map: ours times its constant

    // (no ?: here: HLSL evaluates both sides of it, so the full-resolution march would run anyway)
    float contact = halfContact, ao = halfAo;
    // the surface's small shapes (1.12: stronger on walls, none on paint / metal, none where the plane is not known: at an
    // object's outline the depth's slope is not the surface's - it drew false shadows along edges)
    float relStr = P17.x * lerp(1, P17.w, saturate(1.4 - abs(gN.y) * 2)) * (1 - saturate((Lum(Sp.rgb) - 0.06) * 20)) *
                   saturate((dot(gN, n) - 0.75) * 8);
    if (relStr > 0 && length(X.xyz / dd) < 0.016) relStr *= 1 - OnCar(world);   // (1.50: none on cars; 1.52: only where Relief works: near)
    // (1.98d: its sun part not where the sun is blocked, behind the surface or down (our sun's sw: the moon's light is the
    // game's, without contact): there contact x relief.x changes nothing, sunNew and shadowAmt have gNew or ndlN or sw)
    float2 relief = Relief(i, rel, n, gN, -LdN, dd, X, Y, noise, relStr, ndlN > 0 && gNew > 0.004 && sw > 0.002);
    [branch] if (!useHalf) {
        if (ndlN > 0 && gNew > 0.01) contact = ScreenContact(i, rel, n, LdN, dd, dist, noise, X, Y);
        ao = ScreenAO(i, rel, n, dd, dist, noise, X, Y);
    }

    float3 sunOrig = U * gOrig * F;
    contact *= relief.x;
    ao *= relief.y;
    // 1.69: on cars the screen-space AO and contact shadows a third as strong: the depth of curved panels, thin mirrors and
    // trims made blotches in steps (half resolution); the game's own car shading keeps their shape
    ao = lerp(ao, 1 - (1 - ao) * 0.3, carK);
    contact = lerp(contact, 1 - (1 - contact) * 0.3, carK);
    // 1.98c: none on the lawns: the blades' depth is in the depth read now, thin and dense: the screen AO, the contact
    // shadows (in the sun: rays to it hit the next blades) and the relief speckled them with dark pixels ("ripple", the
    // user; a fifth as strong still did, in the sun). The sun's shadows (the maps) stay
    {
        float lawnS = SoftGround(i.t0.xy, depth);
        ao = lerp(ao, 1, lawnS);
        contact = lerp(contact, 1, lawnS);
    }
    // the sun, modern (P16.x) or the game's model
    float pAlpha = PbrAlpha(power);
    float3 pF0 = PbrF0(Sp);
    float3 Un = UN;
    if (P16.x > 0.5) Un = LcN * (albedo * (1 - pF0) * 0.318310 * ndlN * PbrDiffK(n, V, -LdN, pAlpha) + PbrSpecK(n, V, -LdN, pF0, pAlpha) * ndlN);
    float3 sunNew = Un * gNew * contact * Fc * P2.y;
    if (ourSun) sunNew = sunNew * sw + (P20.y > 0.5 ? U * gNew * Fc * P2.y : sunOrig) * gw;   // (the moon: with our maps, or its own shadow)
    float3 ambient = dest.rgb - sunOrig;
    // 1.98v: overcast light. Under a thick deck the sky's light is the deck's: grey, from above, the same all around. The
    // game's sky light is its clear sky's by the time of day (its sun pass: 4 x cube(n)^2 x AO x (1 - F0) x albedo): at a
    // sunset brighter and warmer on the walls facing the sun (1.98t only greyed it: the walls still lit as by the sun in
    // a storm, the user). That part taken out exactly and the deck's put in; the rest (lamps, windows) kept. The deck's:
    // the CIE overcast sky (L = Lz (1 + 2 cos t) / 3) over ground of albedo 0.15: a wall gets 0.47 of a roof's, a
    // ceiling 0.16 (eO(y) = 0.47 + 0.42 y + 0.11 y^2); a roof's = the game's cube's mean over the dome (its energy, its
    // time of day) x 1.6 (the sun's light spread by the deck), less in rain, x SkyOvercastLight (P34.y)
    float dkA = SunDeck();
    float3 ovUp = 0;   // (the deck's light on a roof, in the cube's units (c^2); for the sky reflection below too)
    float3 fA = 1;     // (1.98c: the sky light's factor under the deck: in K below)
    [branch] if (dkA > 0 && (L2.z & F_IRR)) {
        float3 cg = tGameIrr.SampleLevel(sLin, n, 0).rgb;
        float3 m = 0;
        [unroll] for (int ax = 0; ax < 6; ++ax) {
            float3 c = tGameIrr.SampleLevel(sLin, float3(ax == 0 ? 1 : ax == 1 ? -1 : 0, ax == 2 ? 1 : ax == 3 ? -1 : 0, ax == 4 ? 1 : ax == 5 ? -1 : 0), 0).rgb;
            m += c * c;
        }
        ovUp = Lum(m / 6) * 1.6 * (1 - 0.3 * SK4.z) * P34.y * float3(0.93, 0.97, 1.03);
        // 1.98c: by a ratio, not by taking an estimate out. The pixel's sky light x (the deck's / the clear sky's), both
        // from the cube in its direction (the albedo, AO, F0 cancel). 1.98v..aa took cube^2 x kD out and put the
        // deck's in: right where the pixel's sky light was that cube's, below 0 where it was not (the cars: their own
        // cube, ours since 1.98n, already dark under a deck: a red car teal, a white one black, the user) and needing
        // exceptions (OnCar) that missed. A ratio can only darken or brighten: no colour inverted, no exceptions. It
        // goes in K (dest x K by the blend), so the game's own sky light is what is scaled, whatever its source
        float3 rA = ovUp * (0.47 + 0.42 * n.y + 0.11 * n.y * n.y) / max(cg * cg, 1e-4);
        // (1.98c: its colour held to +-10%: per channel it made the warm in a pixel (the game's sun left over, its bounce)
        // pink on the world, the user; and by its brightness no more than x 1.25: the deck darkens)
        float lA = Lum(ovUp * (0.47 + 0.42 * n.y + 0.11 * n.y * n.y)) / max(Lum(cg * cg), 1e-4);
        float3 cA = clamp(rA / max(lA, 1e-4), 0.9, 1.1);
        cA /= max(Lum(cA), 1e-4);
        cA = lerp(cA, 1, saturate(carK));   // (on cars by brightness only: their sky light is our probe's, grey already: peach)
        fA = lerp(1, clamp(lA, 0.2, 1.25) * cA, dkA * (CarT() == 6 ? 0 : 1));
    }
    // Natural shadows: where the sun is blocked, the fill light is darker and bluer (sky light only).
    float shadowAmt = (1 - saturate(gNew * contact)) * saturate(ndlN * 6) + (1 - saturate(ndlN * 6));
    shadowAmt = saturate(shadowAmt) * saturate(dot(LcN, float3(0.3, 0.6, 0.1)) * 4) * sw;   // no effect at night
    shadowAmt *= saturate(Fc / max(F, 1e-4));   // 1.98t: nor where our clouds take the sun (the sun's shadows drawn in the fill in a storm)
    float3 fill = lerp(1.0, P3.y, shadowAmt) * lerp(1.0, float3(0.86, 0.96, 1.16), P3.z * shadowAmt * (1 - 0.6 * carK));   // (1.69: less blue on paint)
    // light colour: warmer / cooler sun, and a tint of the fill light (luminance kept)
    float3 warm = float3(1 + 0.18 * P3.w, 1 + 0.02 * P3.w, 1 - 0.30 * P3.w);
    warm /= dot(warm, float3(0.2126, 0.7152, 0.0722));
    float3 amb = float3(1 + 0.12 * P4.x, 1, 1 - 0.18 * P4.x);
    amb /= dot(amb, float3(0.2126, 0.7152, 0.0722));
    // bounce light from the sunlit surfaces around (diffuse only, like the game's sun term)
    // bounce light and lamp light (strengths applied in the half-res pass)
    float3 gi = albedo * oneMinus * bounce;

    // result = ambient * K + add, then the air on top: result * hazeT + inscatter * (1 - hazeT)
    // 1.66 (AOMultiBounce): light bounced around inside the occluded spot comes back to it: bright surfaces lose less of
    // their ambient (Jimenez et al. 2016: a cubic in ao per albedo channel, fitted to ground truth)
    float3 aoK = ao;
    if (P25.y > 0.5) {
        float3 ka = 2.0404 * albedo - 0.3324, kb = -4.7951 * albedo + 0.6417, kc = 2.7552 * albedo + 0.6903;
        aoK = max(ao, ((ao * ka + kb) * ao + kc) * ao);
    }
    float3 K = P2.x * aoK * fill * amb * fA;
    // at night the baked light and the sky light are dimmed (the lamps light the scene instead)
    K *= lerp(P9.z, 1, saturate((Lum(G[L0.x].xyz) - 0.5) / 2));
    // lamps at full resolution with highlights (the game's own V and gloss)
    float3 lamps = 0;
#if !defined(SUN_LEAN) || SUN_LEAN < 2   // 2.1.0: SUN_LEAN 2: no lamp pass this frame (P8.x = 0): no lamp code
    bool lampAll = P10.y < 0.5;   // every lamp here (no lamp pass this frame; 1.98e: or no texel of the split's on this surface)
    if (P10.y > 0.5) {   // made by PS_Lamps at the shown resolution (or half); the glow here only without the late air
        // 1.98e: at half size split (P15.w): the pixel's strongest lamp whole here, its light and its shadow (sharp: the
        // near lamp's shadow, its light on small shapes and edges), the rest from the half-size texels of this surface
        bool split = P15.w > 0.5;
        float4 bb = 0;
        float conf = 1;
        if (split && PerfT() == 4) {   // (1.98f test: by distance alone, the nearest texel's strongest lamp)
            lamps = LampLightAt(i.t0.xy, dist);
            bb = tLampBest.Load(int3(min(int2(i.t0.xy * P10.zw), int2(P10.zw) - 1), 0));
        }
        else if (split) lamps = LampRestAt(i, rel, n, X, Y, sign(dd), bb, conf);
        else {
            lamps = LampLightAt(i.t0.xy, dist);
            // the strongest lamp's highlight, at full size
            if (L2.z & F_SPEC) bb = tLampBest.Load(int3(min(int2(i.t0.xy * P10.zw), int2(P10.zw) - 1), 0));
        }
        lampAll = conf < 0.05 && PerfT() != 3;
        if (bb.x > 0.5 && !lampAll && !(split && PerfT() == 5)) {
            int bk = (int)(bb.x - 0.5);
            float vis = 1;
            if (split) {
                if (bb.y < 0) vis = LampVis(i, rel, n, LampP(bk).xyz - camPos, dd, X, Y, noise);
                float slot = LampX(bk).x;
                if (P9.w > 0 && slot >= 0) vis *= LampMapVis(world, n, LampP(bk).xyz, slot, noise, true);
            }
            lamps += LampOne(bk, world, n, V, albedo, oneMinus, Sp, power, (L2.z & F_SPEC) != 0, split) * abs(bb.y) * vis * P8.x;
        }
    }
    [branch] if (lampAll && P8.x > 0 && LampN.x > 0 && dist < P7.z) lamps = LampShade(world, n, V, albedo, oneMinus, Sp, power, (L2.z & F_SPEC) != 0, i.t0.xy,
                                                                            P9.x > 0 && dist < 120, P9.w > 0, i, rel, dd, X, Y, noise) * P8.x;
    if (P10.y > 0.5 && !(L2.z & F_AIRLATER)) lamps += GlowAt(i.t0.xy, dist);
#endif
    // the sky reflected (modern lighting): the game's sky-light cube in the mirror direction, weighted by the split-sum
    // share for this roughness; shadowed by the occlusion (screen AO, sky occlusion, the texture's own). Not on paint /
    // metal / glass (screen reflections and the car's own reflections do those).
    float3 envS = 0;
    if (P16.x > 0.5 && P16.z > 0 && (L2.z & F_IRR)) {
        float3 R = reflect(-V, n);
        float3 c = tGameIrr.SampleLevel(sLin, R, 0).rgb;
        // (1.98v: under a thick deck the deck's sky (see ovUp): L = roof's x 9/7 x (1 + 2 cos t) / 3, the ground 0.15)
        float3 cc = lerp(c * c, ovUp * (R.y >= 0 ? 0.4286 * (1 + 2 * R.y) : 0.15), dkA);
        float metal = saturate((Lum(Sp.rgb) - 0.06) * 20);
        envS = 4 * cc * D.w * PbrEnv(pF0, sqrt(pAlpha), ndvSat) * ao * P2.x * P16.z * (1 - metal);
        envS *= 1 - 0.9 * UnderPlayer(world) * saturate((n.y - 0.6) * 4);   // (1.73: no sky under the player's car)
        envS *= lerp(P9.z, 1, saturate((Lum(G[L0.x].xyz) - 0.5) / 2));   // at night as dim as the rest of the sky light
    }
    float3 add = sunNew * warm + gi + lamps + envS;
    float hazeT = 1, shafts = 1;
    float3 insc = 0;
    if (!(L2.z & F_AIRLATER)) insc = AirLight(rel, dist, noise, (L2.z & F_SHADOW) != 0, halfShafts, camPos, hazeT, shafts);

    bool dbg = true;
    float3 dv = 0;
    if (mode == 2) dv = contact.xxx;
    else if (mode == 3) dv = ao.xxx;
    else if (mode == 4) dv = (gNew * contact).xxx;
    else if (mode == 5) dv = gOrig.xxx;
    else if (mode == 7) dv = sunOrig * 4;                                  // the game's sun light (x4)
    else if (mode == 8) dv = lerp(dest.rgb, float3(1, 0, 1), 0.5);       // where this pass runs
    else if (mode == 9) dv = ambient;              // test harness only
    else if (mode == 10) dv = (L2.z & F_ADD) ? pow(tAdd.SampleLevel(sPoint, i.t0.xy, 0).rgb, 2) : 0;  // additive buffer
    else if (mode == 11) dv = D.w.xxx;            // diffuse alpha
    else if (mode == 12) dv = ndl.xxx;            // N.L to the sun
    else if (mode == 13) dv = dest.rgb;           // the game's image before us
    else if (mode == 14) dv = albedo;             // albedo
    else if (mode == 15) dv = F.xxx;              // cloud x alpha factor
    else if (mode == 16) dv = usedCoarse > 0 ? float3(saturate(blockerM / 10), 0.1, 0.1) : saturate(blockerM / 10).xxx;  // white = 10 m, red = from the wider cascade
    else if (mode == 17) dv = saturate(penM / (ssOurs ? 0.5 : max(P1.y * 0.01, 0.01))).xxx;  // penumbra width (ours: white = 50 cm)
    else if (mode == 19) dv = (1 - hazeT).xxx;          // haze amount
    else if (mode == 20) dv = shafts.xxx;               // light shafts: air that sees the sun
    else if (mode == 21) dv = gi * 4;                   // bounce light (x4)
    else if (mode == 23) dv = lamps * 4;                // lamp light alone (x4)
    else if (mode == 22) dv = bounce;                    // bounce source: green = previous frame, red = sun only
    else if (mode == 18) dv = cascDbg < 0 ? 0 : cascDbg < 0.5 ? float3(1, 0.3, 0.3) : cascDbg < 1.5 ? float3(0.3, 1, 0.3) : cascDbg < 2.5 ? float3(0.3, 0.3, 1) : float3(1, 0.9, 0.2);
    else if (mode == 33) dv = P14.w > 0.5 ? tSunRaw.Load(int3(int2(i.pos.xy) * int2(SP3.xy) / int2(SP3.zw), 0)).xxx : 0;   // our shadow, this frame alone
    else if (mode == 34) dv = envS * 4;                                  // the sky reflected (modern lighting), x4
    else if (mode == 35) dv = sqrt(pAlpha).xxx;                          // roughness (white = rough)
    else if (mode == 36) dv = relief.y * float3(1, relief.x, relief.x);  // relief: grey = cavities, red = small sun shadows
    else if (mode == 39) {   // 1.98c: the cars found: red = OnCar; top-left squares: the boxes' count (16 = all lit), blue = near the nearest box
        float nb = 1e9;
        [loop] for (int k = 0; k < (int)RN1.z; ++k) nb = min(nb, length(world - RC[k * 3].xyz));
        dv = float3(0.25 + 0.75 * saturate(carK), 0.25, 0.25 + 0.75 * saturate(1 - nb / 6));
        if (i.pos.y < 40 && i.pos.x > 820 && i.pos.x < 820 + 16 * 40) dv = (i.pos.x - 820) / 40 < RN1.z ? float3(0, 1, 0) : float3(0.1, 0, 0);
    }
    else if (mode == 40) dv = float3(Lum(sunOrig), Lum(sunNew * warm), 0) * 4;                    // the sun: the game's, ours
    else if (mode == 41) {                                                                         // the cars' ratio
        float3 cq = (L2.z & F_IRR) ? tGameIrr.SampleLevel(sLin, n, 0).rgb : 0;
        float lq = (L2.z & F_IRR) ? Lum(4 * cq * cq * D.w * oneMinus * albedo) : Lum(sunOrig) * 0.5;
        dv = (0.5 * clamp((lq + Lum(sunNew * warm)) / max(lq + Lum(sunOrig), 1e-4), 0, 2)).xxx;
    }
    else if (mode == 6) dv = (min(ambient.r, min(ambient.g, ambient.b)) < -0.02) ? float3(1, 0, 0) : max(ambient, 0);
    else if (mode == 25) dv = N.w.xxx;                                   // gloss in the game's G-buffer
    else if (mode == 26) dv = (L2.z & F_SPEC) ? tSpec.SampleLevel(sPoint, i.t0.xy, 0).rgb : 0;   // specular colour
    else if (mode == 27) {                                               // rain: blue = wet, white = puddles, red = dry under a roof
        float pd, cv, pg, pw;
        float w = Wetness(rel, WetUp(n, gN), i.t1, X, Y, dd, i.pos.xy, tDiffuse.SampleLevel(sLin, i.t0.xy, 0).rgb, world, pd, cv, pg, pw);
        { float sg = 1 - SoftGround(i.t0.xy, tDepth.SampleLevel(sPoint, i.t0.xy, 0).x); w *= sg; pd *= sg; }
        float upF = saturate((WetUp(n, gN).y - 0.7) * 5);
        dv = lerp(dest.rgb * 0.3, float3(0.15, 0.35, 1), saturate(w)) + pd * 0.6;
        if (upF > 0.5 && w <= 0 && P12.y > 0 && tDiffuse.SampleLevel(sLin, i.t0.xy, 0).g <= max(tDiffuse.SampleLevel(sLin, i.t0.xy, 0).r, tDiffuse.SampleLevel(sLin, i.t0.xy, 0).b)) dv = float3(0.8, 0.15, 0.1);
    }
    else dbg = false;
    if (dbg) return Out(o, dest, 0, mode == 8 || mode == 13 ? dv : dv * DbgScale());   // (8, 13: the game's own image)
    // 1.74 (CarRainDrops): rain on the player's car (the wet-ground amount, out in the open). The drops that form, grow,
    // hold and run are simulated (carrain.inc: t73 the atlas of the car's five unfoldings, t74 / t75 the drops, t76 their
    // drying trails); here a pixel finds the nearest drop round it (2 x 2 atlas texels) and takes its exact shape: a dome,
    // a runlet thinning behind a moving one. Between them fine static beads (procedural, fixed on the body), wiped where a
    // drop ran, blown off the top / front at speed. A drop mirrors the sky round its edge (Fresnel), the sun as a
    // pin-point, and shows the paint darker through its middle; a trail leaves the paint wetter.
    float3 dropDbg = 0;   // (view 37)
    // 1.80 (CarRainDrops): rain on the player's car. The drops are simulated (carrain.inc: on the car's own shape, baked
    // from its draws; rain lands as small drops, they gather the fine droplets round them and merge when they touch, the
    // big ones break loose and run down the slopes, sweeping up what they meet, leaving a wet track). Here a pixel takes
    // the nearest drop of the atlas round it (2 x 2 texels) and shades it as a water cap (contact angle ~80 deg): its
    // mirror (Fresnel: the sky on its upper side, the ground below; the overcast sky's own soft highlight), the sun's
    // glint, a lens (the light it takes in gathers on its far side), its rim dark (the steep water bends the light away),
    // its shadow on the paint (its footprint moved away from the sun) with the focused spot inside. A drop smaller than
    // the pixel is spread over the pixels round it, fainter, as its average (neither flickering nor gone far away). The
    // drops stay when the rain stops (they dry slowly) and under a roof. 1.81: on the body's outer surface only, and on
    // the glass (the cabin seen through it: where the view ray leaves the car's baked shape).
    float3 Ppl, ax, az;
    bool poseOk = PlayerPose(Ppl, ax, az);
    [branch] if (P27.w > 0 && (P28.x > 0.5 || P12.y > 0) && poseOk && InPlayerBody(world, Ppl, ax, az)) {
        float rk = P27.w * saturate(P12.y) * RainOpenAt(world);   // (the fine droplets' sheen: rain now, out in the open)
        {
            float3 ay = normalize(cross(az, ax));
            if (ay.y < 0) ay = -ay;
            float3 lw = world - Ppl;   // (1.78: this frame's pose: the drops ride with the car)
            float3 lp = float3(dot(lw, ax), dot(lw, ay), dot(lw, az));
            float3 toC = normalize(-rel);
            // 1.81: the surface the drops sit on (with the car's shape baked): this pixel's own where it is the body's
            // outer surface (the shape meets it within 4 cm); where the pixel is the cabin seen through the glass (under
            // the shape's surface: the glass is not in the game's G-buffer; 1.80 put the drops in the cabin), the glass:
            // where the view ray goes out of the shape (bisected between the cabin point, inside it, and the car's box);
            // none where the pixel stands out of the shape (the wheels)
            float3 nS = n;
            float pxs = length(X.xyz / dd) / max(abs(dot(n, toC)), 0.25);
            int pl = FaceOf(float3(dot(n, ax), dot(n, ay), dot(n, az)));
            bool glass = false, onCar = pl >= 0;
            float3 lS = lp;
            [branch] if (P29.z > 0.5 && pl >= 0) {
                float off = FaceSurf(pl, CarMapD(pl, FaceP(pl, lp))) - FaceOut(pl, lp);   // > 0: under the shape's surface
                if (off > 0.04) {
                    float3 rl = float3(dot(rel, ax), dot(rel, ay), dot(rel, az));
                    float len = length(rl);
                    float3 rd = -rl / max(len, 1e-4);   // from the pixel towards the camera (car-local)
                    float3 bx = ((rd > 0 ? float3(1.25, 1.95, 2.85) : float3(-1.25, -0.2, -2.85)) - lp) / rd;   // (out of the car's box)
                    bx = abs(rd) < 1e-5 ? 1e9 : bx;
                    float t0 = 0, t1 = min(min(min(bx.x, bx.y), bx.z), len);
                    int hp = pl;
                    if (HullIn(lp + rd * t1, hp) < 0) {
                        [unroll] for (int it = 0; it < 8; ++it) { float tm = (t0 + t1) * 0.5; if (HullIn(lp + rd * tm, hp) > 0) t0 = tm; else t1 = tm; }
                        HullIn(lp + rd * t0, hp);   // (the face it crosses there)
                        lS = lp + rd * t1;
                        pl = hp;
                        float3 ng = FaceNormal(pl, FaceP(pl, lS));
                        nS = normalize(ax * ng.x + ay * ng.y + az * ng.z);
                        pxs = length(X.xyz / dd) * saturate(1 - t1 / max(len, 1e-3)) / max(abs(dot(nS, toC)), 0.25);
                        glass = true;
                    } else onCar = false;
                } else if (off < -0.04) onCar = false;
            }
            float2 pp = FaceP(max(pl, 0), lS);
            float3 Uw = pl == 1 || pl == 2 ? az : ax, Vw = pl == 0 ? az : ay;
            float far = smoothstep(0.003, 0.009, pxs);
            // the light along the surface: the sun where it shines (shadow, caustic, lens), else the sky above
            float cosT = saturate(dot(nS, -LdN));
            float sunK = saturate(gNew * Fc * cosT * 3);
            float3 ltgR = -LdN - nS * dot(-LdN, nS);
            float2 l2 = float2(dot(ltgR, Uw), dot(ltgR, Vw));
            float sOff = min(0.8 * length(l2) / max(cosT, 0.2), 2.5);
            float2 sdir = l2 / max(length(l2), 1e-4);
            float3 upT = ay - nS * dot(ay, nS);
            float3 Lt = normalize(lerp(upT, ltgR, sunK) + 1e-5);
            float trail = 0, bestD = 9, bestR = 1, bestF = 1, shSun = 0, causS = 0, rimL = 0;
            bool bestMove = false;
            float2 bestO = 0;
            [branch] if (onCar && P28.x > 0.5) {
                float2 tc = CrAtlas(pl, pp);
                trail = tDropTrail.SampleLevel(sLin, tc / float2(2000, 2250), 0);
                int2 b0 = int2(floor(tc - 0.5));
                [unroll] for (int k = 0; k < 4; ++k) {
                    uint id = tDropAtlas.Load(int3(clamp(b0 + int2(k & 1, k >> 1), int2(0, 0), int2(1999, 2249)), 0));
                    if (id == 0) continue;
                    uint idx = id - 1;
                    int3 sq = int3(idx % 128, idx / 128, 0);
                    float4 S = tDropS.Load(sq), Vd = tDropV.Load(sq);
                    if (S.z <= 0 || abs(S.w - pl) > 0.5) continue;
                    float fade = saturate((S.w - pl) * 40);   // (1.81c: its age: in over 0.25 s)
                    float sp = length(Vd.xy);
                    float2 tl = sp > 1e-3 ? -Vd.xy / sp * min(sp * 0.1, 0.025) : 0;   // (carrain.inc's runlet)
                    float t = saturate(dot(pp - S.xy, tl) / max(dot(tl, tl), 1e-12));
                    float rr = S.z * (1 - 0.4 * t);
                    float2 o = (pp - S.xy - tl * t) / rr;               // from its axis, in radii
                    float d = length(o);
                    float fwk = pxs / rr, Rk = sqrt(1 + 0.25 * fwk * fwk);   // the pixel in its radii; how far it spreads
                    if (d / Rk < bestD) { bestD = d / Rk; bestO = o; bestR = rr; bestMove = sp > 1e-3; bestF = fade; }
                    float res = glass ? 0 : saturate(1.6 - fwk) * fade;   // (its shadow, focused spot, rim line: resolved, on paint)
                    float lenS = length(o + sdir * sOff);
                    shSun = max(shSun, (1 - smoothstep(0.8, 1.05, lenS)) * smoothstep(0.9, 1.1, d) * res);
                    causS = max(causS, (1 - smoothstep(0.08, 0.32, lenS)) * (d > 0.95 ? 1.0 : 0.6) * res);
                    rimL = max(rimL, smoothstep(0.85, 1.0, d) * (1 - smoothstep(1.0, 1.25, d)) * res);
                }
            }
            // the track a run leaves: tiny droplets (only there)
            float2 oR = 0;
            float dR = onCar && trail > 0.08 ? Bead(pp, 0.005, saturate(trail * 1.3) * 0.55, 5.1, 1.0, P29.x, oR) : -1;
            float fw = pxs / bestR, Rs = sqrt(1 + 0.25 * fw * fw);
            float cov = 0, x = 0, s = saturate(1.6 - fw);
            float2 dir2 = 0;
            if (bestD < 1) { cov = saturate((1 - bestD) * Rs / (0.5 * fw + 0.08)) / (Rs * Rs) * bestF; x = min(bestD * Rs, 0.999); dir2 = bestO / max(length(bestO), 1e-4); }
            else if (dR > 0) { cov = smoothstep(0, 0.15, dR) * (1 - far); x = 1 - dR; dir2 = oR / max(length(oR), 1e-4); s = saturate(1.6 - pxs / 0.0012); }
            cov = saturate(cov * P33.w);   // (1.88: CarDropsVisible: a far drop's share of its pixel x this)
            dropDbg = float3(bestD < 1 ? (bestMove ? 0.1 : 1.0) : 0, bestD < 1 && bestMove ? 1.0 : 0, dR > 0 ? 0.8 : 0) * saturate(cov * 4) + float3(0.9, 0.8, 0) * trail * 0.5;
            // (view 37) 1.80: the car's baked shape: green where the drops sit on this surface, blue on the glass in front
            // of it, red: none (out of the shape: a wheel)
            if (mode == 37 && P29.z > 0.5) dropDbg += !onCar ? float3(0.4, 0, 0) : glass ? float3(0, 0.1, 0.45) : float3(0, 0.3, 0);
            // far away (a pixel over ~4 mm of paint): the fine droplets' average (a little darker, the sky's sheen)
            if (onCar) {
                float ndv0 = saturate(dot(nS, toC));
                float avgCov = 0.15 * rk * far;
                add += PanoSky(reflect(-toC, nS), 0.8) * (0.05 + 0.3 * pow(1 - ndv0, 3)) * avgCov;
                K *= 1 - 0.2 * avgCov;
            }
            K *= 1 - 0.3 * rimL;                                     // where its rim meets the paint
            add -= sunNew * saturate(shSun - causS) * 0.7;           // the sun in its shadow
            add += sunNew * causS * 1.4;                             // focused: brighter than the direct sun
            K *= 1 - 0.08 * saturate(trail) * (glass ? 0 : 1);      // its track, wet
            if (cov > 0.001) {
                // the cap at this point (the pixel smaller than the drop): tilted by asin(x sin 80 deg) at x radii
                float st = x * 0.985, tilt = min(st / sqrt(1 - st * st), 5.0);
                float3 tw = Uw * dir2.x + Vw * dir2.y;
                float3 nd = normalize(nS + tw * tilt);
                float ndv = saturate(dot(nd, toC));
                float fr = 0.02 + 0.98 * pow(1 - ndv, 5);
                float3 rv = reflect(-toC, nd);
                float3 env = lerp(max(ambient, 0) * 0.25, PanoSky(rv, 0.97), saturate(rv.y * 4 + 0.5));
                float3 hv = normalize(toC - LdN);
                float ndh = saturate(dot(nd, hv)), dg = ndh * ndh * (0.0016 - 1) + 1;
                float fs = 0.02 + 0.98 * pow(1 - saturate(dot(hv, toC)), 5);
                float sunLit = gNew * Fc * P2.y;
                float3 sunS = LcN * min(0.0016 / (3.14159 * dg * dg) * fs / (4 * max(ndv, 0.1)), 40) * saturate(dot(nd, -LdN)) * sunLit;
                // the overcast sky's own highlight (its bright part above): a soft spot on the drop's upper side
                float3 hz = normalize(toC + float3(0, 1, 0));
                float nz = saturate(dot(nd, hz)), dz = nz * nz * (0.06 - 1) + 1;
                float3 skyS = PanoSky(float3(0, 1, 0), 0.6) * min(0.06 / (3.14159 * dz * dz), 5) * fr * 0.6;
                float edge = smoothstep(0.55, 0.95, x);
                // the lens: the light it takes in gathers on its side away from the light, mid-radius
                float toL = dot(normalize(tw + 1e-5), Lt);
                float lensB = saturate(-toL) * saturate(x * (1.2 - x) * 3);
                float3 eAdd = env * fr + sunS + skyS + (sunNew * 0.9 + max(ambient, 0) * 0.35 * (1 - sunK)) * lensB - sunNew * 0.5 * edge;
                float eK = 1 - (0.08 + 0.62 * edge + 0.15 * saturate(toL) * (1 - edge)) * (1 - fr);
                // its average (the pixel bigger than it): ~10% of the sky mirrored (more at a grazing view), the sun's
                // glint spread over it (a mirror ball's: a quarter of its Fresnel), the paint through it darker
                float fA = 0.02 + 0.98 * pow(1 - saturate(dot(hv, toC)), 5);
                float3 aAdd = PanoSky(reflect(-toC, nS), 0.6) * (0.08 + 0.2 * pow(1 - saturate(dot(nS, toC)), 3)) +
                              PanoSky(float3(0, 1, 0), 0.6) * 0.03 + LcN * fA * 0.25 * sunLit * step(0.17, dot(hv, nS));
                add += lerp(aAdd, eAdd, s) * cov;
                K *= 1 - cov * (1 - lerp(0.75, eK, s));
            }
        }
    }
    if (mode == 37) return Out(o, dest, 0, dest.rgb * 0.12 + dropDbg);   // 1.76: the car's rain drops (debug)
    // 1.98c: on cars our sun by a ratio, not by taking the game's out: their paint is not lit by the sun as sunOrig says
    // (view 7: a silver car bright where the frame had far less). While the sun shines ours went in for it and the error
    // cancelled; under a deck ours is ~0 and sunOrig x K was taken out of a pixel that never held it: below 0 per
    // channel, the hue inverted (a red car teal, a white one black, the user). Now the pixel x (sky + ours) / (sky +
    // the game's) by brightness (the sky light: the game's cube as its sun pass has it); it can only darken or brighten.
    float carM = saturate(carK) * (CarT() == 5 ? 1 : 0);   // (1.98c: off: the cars' colours odd with it, the user; CarTest 5 shows it)
    if (CarT() == 7 && carK > 0.5) return Out(o, dest, 1, 0);   // (1.98c test: the cars as the game left them)
    float3 sunAdd = sunNew * warm;
    [branch] if (carM > 0) {
        float3 cgc = (L2.z & F_IRR) ? tGameIrr.SampleLevel(sLin, n, 0).rgb : 0;
        float lo = Lum(sunOrig), ln = Lum(sunAdd);
        float la = (L2.z & F_IRR) ? Lum(4 * cgc * cgc * D.w * oneMinus * albedo) : lo * 0.5;
        float mult = clamp((la + ln) / max(la + lo, 1e-4), 0, 1.5);
        float3 addC = add - sunAdd;   // (the rest: bounce, lamps, the sky reflected)
#ifdef BLEND_OUT
        return Out(o, dest, lerp(K, K * mult, carM) * hazeT,
                   lerp(add - sunOrig * K, addC, carM) * hazeT + insc * (1 - hazeT));
#else
        o.c = float4((lerp(max(ambient, 0) * K + add, max(dest.rgb, 0) * K * mult + addC, carM)) * hazeT + insc * (1 - hazeT), dest.a);
        return o;
#endif
    }
#ifdef BLEND_OUT
    // dest * K * hazeT + ... = (ambient + sunOrig) * K * hazeT + ...
    return Out(o, dest, K * hazeT, (add - sunOrig * K) * hazeT + insc * (1 - hazeT));
#else
    o.c = float4((max(ambient, 0) * K + add) * hazeT + insc * (1 - hazeT), dest.a);
    return o;
#endif
}

// Sky light with occlusion: how much of the sky a point sees. 4 directions along the surface (rotated per pixel), 6
// steps each out to P11.y metres (denser near the point): the highest surface seen above the tangent plane in each
// direction (its sine) is the horizon; what is above it is sky. Far samples count less (they may be in front of the
// point rather than over it). 1 = open sky, 0 = closed in.
float SkyVis(PSIn i, float3 rel, float3 n, float dd, float dist, float noise, float4 X, float4 Y)
{
    if (P11.x <= 0 || dist > 400) return 1;
    float R = P11.y * (1 + dist * 0.01);                     // a little wider far away (fewer pixels per metre)
    float3 up = abs(n.y) < 0.99 ? float3(0, 1, 0) : float3(1, 0, 0);
    float3 tx = normalize(cross(up, n)), ty = cross(n, tx);
    float3 start = rel + n * 0.05;
    float vis = 0;
    // 2.1.0 (HalfChecker, P39.z): 2 opposite directions a frame, the other 2 the next (PS_ABlur's history adds them up)
    int nd = P39.z > 0.5 ? 2 : 4, par = (int)P2.w & 1;
    [unroll] for (int k = 0; k < 4; ++k) [branch] if (k < nd) {
        int a = nd == 2 ? k * 2 + par : k;
        float ang = (a + noise) * 1.5707963;
        float3 dir = tx * cos(ang) + ty * sin(ang);
        float hs = 0;                                          // the highest horizon so far (sine)
        RayProj rp = ProjSetup(start, dir, i.t1, X, Y, dd);
        bool alive = true;
        [unroll] for (int s = 0; s < 6; ++s) {   // (1.65: read together)
            float f = (s + frac(noise * 7.13 + a * 0.37)) / 6;
            float2 dp; float4 rayAt;
            alive = alive && ProjAt(rp, R * f * f + 0.1, i.t1, X, Y, dp, rayAt);
            float2 uv = (i.pos.xy + dp) / Size.xy;
            alive = alive && all(uv >= 0) && all(uv <= 1);
            float z = tDepth.SampleLevel(sPoint, uv, 0).x - rayAt.w;
            float3 v = rayAt.xyz / z - rel;                     // the surface seen there, from the point
            float lv = length(v);
            float sh = dot(v, n) / max(lv, 1e-4);
            float fall = saturate(1 - lv * lv / (R * R * 1.5));
            if (alive && abs(z) >= 1e-9) hs = max(hs, sh * fall);   // (the sky there: nothing)
        }
        // 1.66 (SkyOcclusionCosine): the sky's share above a horizon of sine h, weighted by cos (as light falls on the
        // surface: GTAO's integral) is 1 - h^2; the plain angle share 1 - h darkened low horizons as much as high walls
        vis += P25.x > 0.5 ? 1 - hs * hs : 1 - hs;
    }
    vis /= nd;
    vis = vis * vis * (3 - 2 * vis);                            // a little more contrast: open stays open
    return lerp(1, vis, saturate(P11.x));
}

// The half-res AO / shafts / contact target smoothed: the occlusion over 5x5 (1-4-6-4-1, depth-aware; 1.49: was a 4x4
// box half a pixel off), the rest as it is. 1.49: then over frames: the last result where this surface was (reprojected,
// its distance alike), held within this frame's neighbourhood (mean +- 1.5 spread), 85%: the noise of its 8 samples,
// turned anew each frame, settles (it shimmered)
Texture2D<float4> tAoHist : register(t71);
float4 PS_ABlur(PSIn i) : SV_Target0
{
    int2 p = int2(i.pos.xy);
    int2 hmax = int2(Size.xy) - 1;
    float4 c = tHalf.Load(int3(p, 0));
    float acc = 0, ws = 0, m1 = 0, m2 = 0, nn = 0;
    [unroll] for (int y = -2; y <= 2; ++y)
        [unroll] for (int x = -2; x <= 2; ++x) {
            float4 h = tHalf.Load(int3(clamp(p + int2(x, y), 0, hmax), 0));
            float same = saturate(1 - abs(h.w - c.w) / (c.w * 0.03 + 0.1));
            float g = (abs(x) == 2 ? 1 : abs(x) == 1 ? 4 : 6) * (abs(y) == 2 ? 1 : abs(y) == 1 ? 4 : 6);
            acc += h.x * (same * g + 1e-4);
            ws += same * g + 1e-4;
            if (same > 0.5 && abs(x) <= 1 && abs(y) <= 1) { m1 += h.x; m2 += h.x * h.x; nn += 1; }
        }
    float r = acc / ws;
    if (P24.w > 0.5 && c.w < 5e4) {
        float dd = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x - i.t1.w;
        float2 puv; float pd;
        if (abs(dd) > 1e-9 && Reproject(HistPoint(i.t1.xyz / dd + G[L1.w].xyz, i.t0.xy), dd, puv, pd)) {   // (1.59)
            float hw = tAoHist.Load(int3(clamp(int2(puv * Size.xy), 0, hmax), 0)).w;
            if (abs(hw - pd) < pd * 0.02 + 0.1) {
                float mu = nn > 0 ? m1 / nn : r, sg = nn > 0 ? sqrt(max(m2 / nn - mu * mu, 0)) : 0;
                float h = tAoHist.SampleLevel(sLin, puv, 0).x;
                h = h == h ? h : r;
                r = lerp(r, clamp(h, min(r, mu) - 1.5 * sg - 0.03, max(r, mu) + 1.5 * sg + 0.03), 0.85);
            }
        }
    }
    return float4(r, c.yzw);
}

// ---- half resolution: AO, light shafts, contact shadows and bounce light (the expensive screen-space parts)
struct HalfOut { float4 a : SV_Target0; float4 gi : SV_Target1; };

HalfOut PS_Half(PSIn i)
{
    HalfOut o;
    float4 X = ddx(i.t1), Y = ddy(i.t1);
    o.a = float4(1, 1, 1, 6e4);
    o.gi = float4(0, 0, 0, 6e4);
    float depth = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x;
    float dd = depth - i.t1.w;
    if (abs(dd) < 1e-9) return o;
    float3 rel = i.t1.xyz / dd;
    float dist = length(rel);
    if (dist > 3000.0) return o;
    float3 n = normalize(tNormal.SampleLevel(sPoint, i.t0.xy, 0).xyz * 2 - 1);
    float3 Ld = SunLd();
    float noise = Ign(i.pos.xy);
    o.a = float4(ScreenAO(i, rel, n, dd, dist, noise, X, Y) * SkyVis(i, rel, n, dd, dist, noise, X, Y),
                 ((L2.z & F_SHADOW) && P5.x > 0 && P4.y > 0) ? MarchShafts(rel, dist, noise) : 1,
                 HalfContact(i, rel, n, Ld, dd, dist, noise, X, Y), dist);
    float3 b = 0;
    float2 src = 0;
    if (P6.x > 0 && dist < 400) b = ScreenGI(i, rel, n, dd, X, Y, src) * P6.x;

    if (L2.w == 22) b = float3(src.y, src.x, 0);
    o.gi = float4(b, dist);
    return o;
}

// 2.1.0: the reflections' rays put back at full width (w = the distance in the first). This frame's pixels as drawn;
// the others from their left / right neighbours (both drawn this frame): both where they are this pixel's surface (its
// distance alike), else the nearer in distance; marked (the ray's length -1 - it): PS_SSRBlur takes the history there
// first. A sharp hit between two of the same surface: their places' middle (on a flat mirror they move smoothly).
Texture2D<float4> tCbA : register(t94);
Texture2D<float4> tCbB : register(t95);
Texture2D<float4> tCbC : register(t96);
struct CbFillOut { float4 a : SV_Target0; float4 b : SV_Target1; float4 c : SV_Target2; };
CbFillOut PS_CbFill(PSIn i)
{
    CbFillOut o;
    int2 p = int2(i.pos.xy);
    int cw = (int)P39.y;
    if ((p.x & 1) == CbOff(p.y)) {
        int3 q = int3(min(p.x >> 1, cw - 1), p.y, 0);
        o.a = tCbA.Load(q); o.b = tCbB.Load(q); o.c = tCbC.Load(q);
        return o;
    }
    float dd = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x - i.t1.w;
    float dist = abs(dd) < 1e-9 ? 6e4 : min(length(i.t1.xyz / dd), 6e4);
    int3 qa = int3(clamp((p.x - 1) >> 1, 0, cw - 1), p.y, 0), qb = int3(clamp((p.x + 1) >> 1, 0, cw - 1), p.y, 0);
    float4 a0 = tCbA.Load(qa), a1 = tCbA.Load(qb);
    float tol = dist * 0.03 + 0.1;
    bool s0 = abs(a0.w - dist) < tol, s1 = abs(a1.w - dist) < tol;
    bool pick1 = abs(a1.w - dist) < abs(a0.w - dist);
    int3 q = pick1 ? qb : qa;
    o.a = s0 && s1 ? (a0 + a1) * 0.5 : (pick1 ? a1 : a0);
    o.b = tCbB.Load(q); o.c = tCbC.Load(q);
    o.b.y = -1 - max(o.b.y, 0);
    if (s0 && s1) {
        float4 c0 = tCbC.Load(qa), c1 = tCbC.Load(qb);
        if (c0.w >= 0 && c1.w >= 0) o.c.xy = (c0.xy + c1.xy) * 0.5;
    }
    return o;
}

// 4x4 depth-aware average of the bounce light (covers the whole 4x4 sample pattern), then blended with
// the previous frames' result where the same surface was visible (reprojected).
float4 PS_GIBlur(PSIn i) : SV_Target0
{
    int2 p = int2(i.pos.xy);
    int2 hmax = int2(Size.xy) - 1;
    float dc = tGIRaw.Load(int3(p, 0)).w;
    float3 acc = 0, mn = 1e9, mx = 0;
    float ws = 0;
    [unroll] for (int y = -2; y < 2; ++y)
        [unroll] for (int x = -2; x < 2; ++x) {
            float4 h = tGIRaw.Load(int3(clamp(p + int2(x, y), 0, hmax), 0));
            float w = saturate(1 - abs(h.w - dc) / (dc * 0.03 + 0.1)) + 1e-4;
            acc += h.rgb * w;
            ws += w;
            if (w > 0.5 || (x == 0 && y == 0)) { mn = min(mn, h.rgb); mx = max(mx, h.rgb); }   // this surface's samples
        }
    float3 c = acc / ws;
    if (P6.w > 0.5 && dc < 5e4) {
        float dd = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x - i.t1.w;
        float2 puv; float pd;
        if (abs(dd) > 1e-9 && Reproject(HistPoint(i.t1.xyz / dd + G[L1.w].xyz, i.t0.xy), dd, puv, pd)) {   // (1.59)
            float4 h = tGIHist.SampleLevel(sPoint, puv, 0);
            // 1.65: the history held within this frame's samples of the surface (min .. max of the 4x4: the whole pattern,
            // so its noise passes): bounce light that changed (a car drove off, a lamp went out) no longer lingers
            if (abs(h.w - pd) < pd * 0.03 + 0.15) c = lerp(c, clamp(h.rgb, mn, mx), P7.y);
        }
    }
    return float4(c, dc);
}

// The finished lit scene at half resolution (before the haze), the light source of the next frame's bounce.
// Our own bounce / lamp light is taken out again, so it does not feed itself frame after frame.
struct SnapOut { float4 a : SV_Target0; float4 full : SV_Target1; };   // [1]: everything, the reflections' source
SnapOut PS_Snap(PSIn i)
{
    SnapOut so;
    float dd = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x - i.t1.w;
    float dist = abs(dd) < 1e-9 ? 6e4 : min(length(i.t1.xyz / dd), 6e4);
    float3 c = tDest.SampleLevel(sLin, i.t0.xy, 0).rgb;
    float3 cf = P24.z > 0.5 ? tEarly.SampleLevel(sLin, i.t0.xy, 0).rgb : c;   // (1.47: the reflections' source: no headlight halos)
    so.full = float4(cf == cf ? clamp(cf, 0, 6e4) : 0, dist);
    if (P7.w > 0.5 && dist < 400) {
        float4 D = tDiffuse.SampleLevel(sLin, i.t0.xy, 0);
        float3 sp = (L2.z & F_SPEC) ? tSpec.SampleLevel(sLin, i.t0.xy, 0).rgb : 0;
        c -= D.rgb * D.rgb * (1 - sp) * tGI.Load(int3(int2(i.pos.xy), 0)).rgb;
    }
    bool split = P10.y > 0.5 && P15.w > 0.5;   // 1.98e: the lamp pass split: its strongest lamps are not in t35
    if (P10.y > 0.5) c -= tLampLight.SampleLevel(sLin, i.t0.xy, 0).rgb;   // this frame's lamp light, made once
    if ((P10.y < 0.5 || split) && P8.x > 0 && LampN.x > 0 && dist < P7.z && abs(dd) > 1e-9) {
        float4 D = tDiffuse.SampleLevel(sLin, i.t0.xy, 0);
        float3 sp = (L2.z & F_SPEC) ? tSpec.SampleLevel(sLin, i.t0.xy, 0).rgb : 0;
        float3 n = normalize(tNormal.SampleLevel(sPoint, i.t0.xy, 0).xyz * 2 - 1);
        float3 world = i.t1.xyz / dd + tCamPrev.Load(int3(3, 0, 0)).xyz;   // this frame's camera record
        if (!split) c -= LampShade(world, n, 0, D.rgb * D.rgb, 1 - sp, 0, 1, false, i.t0.xy, false, P9.w > 0, i, world - tCamPrev.Load(int3(3, 0, 0)).xyz, dd, 0, 0, 0.5) * P8.x;
        else {
            uint bw, bh;
            tLampBest.GetDimensions(bw, bh);
            float4 bb = tLampBest.Load(int3(min(int2(i.t0.xy * float2(bw, bh)), int2(bw, bh) - 1), 0));
            if (bb.x > 0.5) c -= LampOne((int)(bb.x - 0.5), world, n, 0, D.rgb * D.rgb, 1 - sp, 0, 1, false, true) * abs(bb.y) * bb.z * P8.x;
        }
    }
    c = c == c ? clamp(c, 0, 6e4) : 0;
    so.a = float4(c, dist);
    return so;
}

// ---- reflections (screen space), half resolution: the reflected ray marched through the depth buffer (24 steps,
// denser near the point, then 4 halvings); a hit takes the scene there, a ray into the sky takes the sky. Glossy
// surfaces only; wet ground (facing up) gets glossier. Rough surfaces read a blurred level of the scene.
// 1.39: the panorama of our sky as seen: each texel's direction found on this frame's screen (camera record t28):
// where the screen shows sky there (depth: none), its colour (the half-size snapshot) eased in; else kept
float2 PanoUv(float3 d) { return float2(atan2(d.x, d.z) / 6.2831853 + 0.5, saturate((90 - degrees(asin(clamp(d.y, -1, 1)))) / 100)); }
// 1.41: kept premultiplied (rgb x a): what is not seen again fades (a: ~8 s half), the guess below takes its place
// 1.67 (ReflSkyLevel): the seen panorama stored divided by the sky's level now and read times it (it follows the time
// of day), or as seen
float PanoLevel() { return P26.w > 0.5 ? P23.z : 1; }
float4 PS_SkyPano(PSIn i) : SV_Target0
{
    float2 uv = i.pos.xy / float2(1024, 256);
    float az = (uv.x - 0.5) * 6.2831853, el = radians(90 - uv.y * 100);
    float3 d = float3(cos(el) * sin(az), sin(el), cos(el) * cos(az));
    float4 old = tSkyPano.Load(int3(int2(i.pos.xy), 0)) * P21.z;
    float4 A = tCamPrev.Load(int3(0, 0, 0)), B = tCamPrev.Load(int3(1, 0, 0)), C = tCamPrev.Load(int3(2, 0, 0));
    float3 c12 = cross(C.xyz, -d);
    float det = dot(B.xyz, c12);
    if (abs(det) < 1e-12) return old;
    float s = dot(B.xyz, cross(C.xyz, -A.xyz)) / det;
    float2 su = float2(dot(-A.xyz, c12), dot(B.xyz, cross(-A.xyz, -d))) / det;
    if (s >= 0 || any(su < 0.003) || any(su > 0.997)) return old;
    // the sky there? (1.39c: by the distance it gives: the ray rebuilt from the record is not bit-exact, so the passes'
    // own test, depth - w == 0 within 1e-9, never held here)
    float4 t1 = A + B * su.x + C * su.y;
    float z = tDepth.SampleLevel(sPoint, su, 0).x - t1.w;
    // the sky anywhere; what is around (1.40: buildings, not the bright sky behind them) beyond 25 m and over 2 deg up
    // (1.41: under that it took the far road and its puddles: lighter puddles in the puddles, moving with the camera)
    float far = abs(z) > 1e-12 ? length(t1.xyz / z) : 1e9;
    if (far < 15000 && (far < 25 || d.y < 0.035)) return old;
    float3 c = tRefl.SampleLevel(sLin, su, 0).rgb;
    c = c == c ? c : 0;
    return lerp(old, float4(c / max(PanoLevel(), 1e-3), 1), 0.35);   // (1.45: kept divided by the sky's level: it follows the time of day)
}
// 1.41: the sky guessed where the panorama has nothing of late: the haze's sky light (as AirLight: the sun's by its
// height, the city's glow at night), brighter at the horizon: it follows the time of day where the sky is not seen
float3 SkyGuess(float3 d)
{
    float lum = Lum(SunLc()), lumS = P19.w > 0.5 ? max(lum, P20.z) : lum;
    float3 sky = lerp(float3(1, 1, 1), float3(0.55, 0.72, 1.0), P5.y) * lumS * 0.12 * P14.z;
    float night = 1 - saturate((lumS - 0.5) / 2);
    float3 city = float3(1.0, 0.72, 0.45) * 0.035 * P14.y * night;
    return (sky + city) * lerp(1.15, 0.6, saturate(d.y));
}
// the sky for a reflected ray (d: world); rough surfaces: a blurred level. Where nothing was seen of late: 1.46 the sky
// probe (our sky all around, this second: the sky above the camera never looks at), else the seen ones' mean / a guess
float3 PanoSky(float3 d, float gloss)
{
    d.y = max(d.y, 0.02);
    d = normalize(d);
    float2 uv = PanoUv(d);
    float4 c = tSkyPano.SampleLevel(sLin, uv, (1 - gloss) * 6);
    float L = PanoLevel();
    int src = (int)(P26.y + 0.5);   // 1.67 (ReflSkySource): 0 auto, 1 the seen sky only, 2 the probe only (matched), 3 as drawn
    float4 seen = tSkyPano.SampleLevel(sLin, float2(0.5, 0.4), 9);
    float3 fill;
    if (P24.y > 0.5 && src != 1) {
        fill = tSkyProbe.SampleLevel(sLin, d, (1 - gloss) * 6).rgb;   // (1.52: 64^2: 7 levels)
        // 1.62 / 1.67: as the sky the screen shows (the probe is the sky's own draw, before our dusk / night darkening and
        // the haze): per colour channel, the seen panorama's mean over the probe's near the horizon; a black probe (night):
        // the seen sky's mean. ReflSkyMatch: how much.
        float3 pm = (tSkyProbe.SampleLevel(sLin, float3(1, 0.15, 0), 6).rgb + tSkyProbe.SampleLevel(sLin, float3(-1, 0.15, 0), 6).rgb
                   + tSkyProbe.SampleLevel(sLin, float3(0, 0.15, 1), 6).rgb + tSkyProbe.SampleLevel(sLin, float3(0, 0.15, -1), 6).rgb) * 0.25;
        // (1.67b: from 0.5 % of the panorama seen: at dawn / dusk little of it is (it was 5 %: the probe then went in as
        // drawn: bright orange clouds over a dark sky, the wet ground lit by them); never brighter than the seen sky)
        // (1.94: by how much of the panorama was seen of late (~6 s half): nothing seen, the probe as it is, not an old match)
        if (src != 3 && seen.a > 0.005) {
            float3 sAvg = seen.rgb / seen.a * L;
            // (1.98c: the channels' ratios held within 0.7 .. 1.4 of the brightness's: per channel alone a grey seen sky
            // over a probe of another hue tinted the reflections red / cyan under a deck, the user)
            float rL = Lum(sAvg) / max(Lum(pm), 1e-5);
            float3 ratio = clamp(sAvg / max(pm, 1e-5), rL * 0.7, rL * 1.4);
            float3 matched = Lum(pm) > 1e-4 ? fill * clamp(ratio, 0.02, 1.0) : sAvg;
            fill = lerp(fill, matched, saturate(P26.z) * saturate(seen.a * 20));
        }
    }
    else {
        float4 f = tSkyPano.SampleLevel(sLin, float2(uv.x, 0.4), 7);
        float3 guess = SkyGuess(d) * 0.5;   // (never seen: 1.41's guess was far brighter than the game's dark dawn sky: white)
        fill = f.a > 1e-3 ? lerp(guess, f.rgb / f.a * L, saturate(f.a * 4)) : guess;
    }
    // (1.94: the seen sky's own detail only while fresh (seen within ~3 s), else the probe: our sky of now all round)
    float3 r = src >= 2 ? fill : (c.a > 1e-3 ? lerp(fill, c.rgb / c.a * L, saturate((c.a - 0.25) * 2)) : fill);
    // 1.98c: under a thick deck the reflected sky grey, as the sky itself (sky.inc: a deck all grey): the cars took a red /
    // cyan sky in their paint over cover 0.6 (the user)
    r = lerp(r, max(Lum(r), 0) * float3(0.92, 0.95, 1.0), SunDeck());
    return r * P26.x;
}

// 1.70: the cars as boxes for the reflections (their bodies: 1.9 x 4.6 x 1.2 m over the road): a floor's ray that
// leaves the screen or reaches the sky but passes through one sees that car's dark side / underside, not the sky (a car
// seen from above had no image in the puddle around it: its underside is never on the screen). Distance along the ray,
// or 1e9.
float RayCars(float3 o, float3 d, out float w)
{
    // 1.72: the player's car only (traffic looked fine and its box stood out), and as its underside: a flat rectangle
    // 0.35 m over the floor the ray starts from (the car's own place may be its body's middle), not a box (a box mirrored
    // in a puddle showed as a dark cube). 1.76: its corners rounded (0.5 m), its edge soft: w = how much it covers
    w = 0;
    float3 Pp, ax, az;
    if (!PlayerPose(Pp, ax, az) || d.y <= 1e-3) return 1e9;
    float t = 0.35 / d.y;
    float3 l = o + d * t - Pp;
    float2 q = abs(float2(dot(l, ax), dot(l, az))) - float2(0.4, 1.7);
    float sd = length(max(q, 0)) + min(max(q.x, q.y), 0) - 0.5;
    w = 1 - smoothstep(-0.25, 0.3, sd);
    return w > 0 ? t : 1e9;
}

float4 SsrRay(PSIn i, inout float gl, inout float th, inout float4 hi)
{
    float depth = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x;
    float3 gN = GeoN(i, depth);   // (derivatives: before any return)
    // 1.45: how fast the normal map turns from pixel to pixel (derivatives: here): bumpy wet stones scatter a sharp
    // reflection into shimmering dots; there it gets that much rougher (anti-shimmer), flat floors and puddles stay sharp
    float3 nRaw = normalize(tNormal.SampleLevel(sPoint, i.t0.xy, 0).xyz * 2 - 1);
    float nVar = (dot(ddx(nRaw), ddx(nRaw)) + dot(ddy(nRaw), ddy(nRaw))) * (1 - DepthStep(i, depth));   // (1.96h: not an edge's)
    float dd = depth - i.t1.w;
    if (abs(dd) < 1e-9) return float4(0, 0, 0, 6e4);
    float3 rel = i.t1.xyz / dd;
    float dist = length(rel);
    // 1.98c: the river (water.inc): standing water at its own distance (the G-buffer holds its bed)
    float4 Wm = P35.x > 0.5 ? tWater.SampleLevel(sPoint, i.t0.xy, 0) : 0;
    // 2.1.0: only where the frame's surface lies at the water or behind it (its bed): a railing, a post, a car in front
    // of the river is not water (the water target is the river drawn again without them: they turned see-through)
    bool water = Wm.w > 0.01 && dist > Wm.w * 0.97 - 0.2;
    if (water) { dd *= dist / Wm.w; rel = i.t1.xyz / dd; dist = Wm.w; gN = float3(0, 1, 0); }
    if (dist > P12.z) return float4(0, 0, 0, dist);
    float4 N = tNormal.SampleLevel(sPoint, i.t0.xy, 0);
    float3 n = normalize(N.xyz * 2 - 1);
    float4 X = ddx(i.t1), Y = ddy(i.t1);
    float paint = (L2.z & F_SPEC) && !water ? PaintAt(i.t0.xy, tSpec.SampleLevel(sPoint, i.t0.xy, 0), i.t1, dist) : 0;   // (1.98c: PaintAt)
    float dryOk = (L2.z & F_SPEC) ? saturate((Lum(tSpec.SampleLevel(sPoint, i.t0.xy, 0).rgb) - 0.08) * 15) : 0;   // (1.42: stricter: stones shone dry)
    dryOk *= DryChar(i.pos.xy) * (1 - SnCoverAt(i.pos.xy));   // (2.1.0 dev.14: by the ground's texture: NewLook_puddles.txt's 3rd value; dev.20: none under fallen leaves)
    if (!water && SsrNone(n, gN, N.w, dryOk, paint)) return float4(0, 0, 0, dist);   // (2.1.0: before the wetness)
    float puddle, covered, pGloss, pWater;
    float3 alb = tDiffuse.SampleLevel(sLin, i.t0.xy, 0).rgb;
    float wet = Wetness(rel, WetUp(n, gN), i.t1, X, Y, dd, i.pos.xy, alb, rel + tCamPrev.Load(int3(3, 0, 0)).xyz, puddle, covered, pGloss, pWater);
    // 1.70: nothing on a car is wet road (a tyre's top under its arch shone with the sky like a puddle); its paint has its own
    { float onCarW = OnCarWet(rel + tCamPrev.Load(int3(3, 0, 0)).xyz, n.y); wet *= 1 - onCarW; puddle *= 1 - onCarW; }   // (1.98c: OnCarWet)
    { float pm = saturate(paint * 4); wet *= 1 - pm; puddle *= 1 - pm; }   // (2.1.0: never on a car's paint: its mask is per pixel)
    // (1.97k: lawns soak it up; 1.97o: found by the screen's mask or by the map from above)
    // (1.98c: the map's on up-facing ground only: its filtered texels (0.4 m) spread onto the cars' sills and the kerbs'
    // sides, "sticking"; the blades are the screen's test's since their depth is in the depth read)
    float lawnP = SoftGround(i.t0.xy, depth), lawnW = SoftGroundW(rel + tCamPrev.Load(int3(3, 0, 0)).xyz) * saturate((n.y - 0.8) * 10);
    { float sg = 1 - max(lawnP, lawnW); wet *= sg; puddle *= sg; }
    float wet01 = saturate(max(wet, puddle)), wetVis = smoothstep(0, 0.8, wet01);   // (1.40: as wet as WetGround says; puddles on their own)
    if (water) { wet = 1; puddle = 1; pWater = 1; pGloss = P35.w; covered = 0; wet01 = 1; wetVis = 1; lawnP = 0; lawnW = 0; }   // (1.98c)
    // wet asphalt is rough (it reflects a blurred sky: no cloud shapes in it); puddles are mirrors
    float glossDry = lerp(N.w, min(N.w, 0.45), covered);
    float gloss = lerp(glossDry, lerp(P23.y, pGloss, puddle), wet01);   // (1.44: WetSharp, was 0.62; 1.47: the puddles' own)
    gloss = lerp(gloss, 0.93, saturate(paint));   // a clear coat: sharp reflections
    // a dry floor's own gloss path goes as the floor gets wet (else both add up: puddle-shaped sky patches)
    float dryVis = SsrVis(glossDry, n.y, 0) * dryOk * (1 - wetVis);
    if (wetVis <= 0 && dryVis <= 0 && paint <= 0) return float4(0, 0, 0, dist);
    // water fills the bumps: a wet floor reflects as nearly flat, a puddle as flat (the asphalt's normal map would
    // scatter the sky into blotches)
    float flatK = wetVis * lerp(1 - P22.y, 1.0, saturate(puddle * pWater * 3));   // (1.48: standing water only: damp keeps the bumps)
    n = normalize(lerp(n, float3(0, 1, 0), flatK));
    if (water) n = normalize(lerp(float3(0, 1, 0), Wm.xyz * 2 - 1, P35.y));   // (1.98c: the river's waves)
    // 1.83: rain on standing water (in the open): its rings
    if (P33.y > 0.01 && P31.w > 0 && puddle * pWater > 0.02) {
        float3 wp = rel + tCamPrev.Load(int3(3, 0, 0)).xyz;
        float top;
        if (!RfTop(wp.xz, top) || wp.y > top - 0.3) {
            float2 rs = RainRipple(wp.xz, P29.x, P33.y) * P31.w * saturate(puddle * pWater * 2);
            n = normalize(n + float3(rs.x, 0, rs.y));
        }
    }
    { float rough = 1 - gloss; gloss = 1 - sqrt(rough * rough + min(P22.x * 0.5 * nVar * (1 - flatK) * (1 - flatK), 0.8)); }
    float3 V = rel / dist;
    float3 Rv = reflect(V, n);
    float jit = P21.w > 0.5 ? Ign(CbPix(i)) : 0.5;   // (1.43: SsrJitter)
    float maxT = (P20.w > 0 ? P20.w : 40) + dist;   // (1.39: SsrRay: up walls and towers; it was 40 m past the point)
    float3 start = rel + n * (0.03 + dist * 0.003);
    float prevT = 0, tHit = maxT, tHide = 1e9;   // (1.52: tHide: where it first went behind something, unseen thickness)
    bool hit = false, lastSky = false;
    float2 uvr = -1;
    // (1.65: 7 groups of 4 steps, each group's depth read together, then looked at in order; the first hit refined)
    RayProj rp = ProjSetup(start, Rv, i.t1, X, Y, dd);
    bool done = false;
    float ha = 0, hb = 0;
    // 1.96i: the first few decimetres looked at on their own: at a contact line (a wall's or a bin's foot, under a
    // curb) the main march's first step (0.1 .. 1 m with the jitter) went over a 15 cm curb into the sky: a bright line
    // along every foot, flickering with the jitter
    [unroll] for (int q = 0; q < 3; ++q) if (!done) {
        float t = 0.08 * exp2(q) * (0.75 + 0.5 * jit);
        float2 dq; float4 rq;
        bool okq = ProjAt(rp, t, i.t1, X, Y, dq, rq);
        float2 uq = (i.pos.xy + dq) / Size.xy;
        if (okq && all(uq >= 0) && all(uq <= 1)) {
            float zq = tDepth.SampleLevel(sPoint, uq, 0).x - rq.w;
            if (abs(zq) >= 1e-9) {
                float dfq = length(start + Rv * t) - length(rq.xyz / zq);
                if (dfq > 0 && dfq < 0.08 + t * 0.6) { hit = true; ha = q ? t * 0.5 : 0; hb = t; uvr = uq; done = true; }
            }
        }
    }
    [loop] for (int g = 0; g < 7; ++g) {
        [unroll] for (int k = 0; k < 4; ++k) {
            float f = (g * 4 + k + jit) / 28.0 + 0.5 / 28.0;
            float t = maxT * f * f;
            float2 dp; float4 rayAt;
            bool ok = ProjAt(rp, t, i.t1, X, Y, dp, rayAt);
            float2 uv = (i.pos.xy + dp) / Size.xy;
            ok = ok && all(uv >= 0) && all(uv <= 1);
            float z = tDepth.SampleLevel(sPoint, uv, 0).x - rayAt.w;
            float diff = length(start + Rv * t) - length(rayAt.xyz / z);
            if (!done) {
                if (!ok) done = true;
                else {
                    uvr = uv;
                    if (abs(z) < 1e-9) { lastSky = true; prevT = t; }
                    else {
                        lastSky = false;
                        if (diff > 0 && diff < 0.3 + t * 0.08 + (t - prevT) * 1.2) { hit = true; ha = prevT; hb = t; done = true; }   // (1.40: + the step: long rays stepped through facades)
                        else { if (diff > 0) tHide = min(tHide, t); prevT = t; }
                    }
                }
            }
        }
        if (done) break;
    }
    if (hit) {
        float a = ha, b = hb;
        [unroll] for (int r = 0; r < 4; ++r) {
            float m = (a + b) * 0.5;
            float2 dpm; float4 ra;
            ProjAt(rp, m, i.t1, X, Y, dpm, ra);
            float2 uvm = (i.pos.xy + dpm) / Size.xy;
            float zm = tDepth.SampleLevel(sPoint, uvm, 0).x - ra.w;
            float dm = abs(zm) < 1e-9 ? -1 : length(start + Rv * m) - length(ra.xyz / zm);
            if (dm > 0) { b = m; uvr = uvm; } else a = m;
        }
        tHit = b;
    }
    // 2.1.0 dev.15 (SsrNoGraze, P39.w & 8): a floor's ray that meets a floor further on at a grazing angle (a rise, the
    // road over a crest): the road mirrored in itself (the user); faded to the sky from 16 degrees down to 2
    float graze = 1;
    if (hit && ((int)P39.w & 8) && gN.y > 0.6) {
        float3 nh = normalize(tNormal.SampleLevel(sPoint, uvr, 0).xyz * 2 - 1);
        if (nh.y > 0.7) graze = saturate((-dot(nh, Rv) - 0.035) / 0.24);
        if (graze <= 0) hit = false;
    }
    // 1.39: off the screen or into the sky: our sky as seen (the panorama), not nothing / the screen's edge
    bool pano = P21.x > 0.5;
    float3 sky = pano ? PanoSky(Rv, gloss) : 0;
    // 1.98c: car paint: a ray off the screen meets the city round the car (the game's cube there), not the open sky
    // (clouds in the paint by a wall, the user)
    if (P36.x > 0.5 && paint > 0.01) sky = lerp(sky, tCarCube.SampleLevel(sLin, Rv, (1 - gloss) * 6).rgb, P36.y * saturate(paint * 2));
    // 1.52: a ray that went behind something within its first metres and found nothing is under it (a car's body over
    // the road, its underside not on the screen): dark there, not the sky (white halos under cars)
    // 1.59: only from floors (a car's lights, glass, body: their rays pass behind the car's own nearer parts, then leave
    // the screen: they went black)
    float3 wpos = rel + tCamPrev.Load(int3(3, 0, 0)).xyz;
    sky *= lerp(1, saturate(tHide / 5 - 0.2), saturate((gN.y - 0.6) * 4));   // (1.62: under cars again: the road there lay in their box)
    float wCar = 0, tCar = 1e9;   // (1.70: the player's car's underside on the way: dark; 1.76: soft, rounded)
    if (gN.y > 0.6 && OnCar(wpos) < 0.5) tCar = RayCars(wpos + n * 0.03, Rv, wCar);
    if (!hit && tCar < 25) sky *= lerp(1, 0.08, wCar);
    sky *= 1 - 0.9 * UnderPlayer(wpos) * saturate((gN.y - 0.6) * 4);   // (1.73)
    gl = gloss; th = hit ? tHit : 1000;
    hi = float4(-1, -1, dist, -1);   // (1.98: no sharp hit; its distance for the full-size pass's same-surface test)   // (1.46: on their own target, for the smoothing and the history)
    if (!hit && (!lastSky || pano)) return float4(sky, dist);
    float2 e = min(uvr, 1 - uvr);
    float conf = saturate(min(e.x, e.y) * 12) * graze;          // fade out near the screen edges (to the sky); dev.15: graze
    // 1.60: not inside its own lamp housing (a tail light's LEDs: white / black dots). 1.96i: not on floors: there a near
    // hit is a contact line (a wall's foot, a curb, a bin's base) and fading it to the sky drew a bright line along it
    conf *= lerp(saturate(tHit / 0.3 - 0.2), 1, saturate((gN.y - 0.6) * 4));
    float mip = (1 - gloss) * 7 * saturate(tHit / 10 + 0.25);
    // sharp ones from the full-size frame, blurred ones from the half-size copy's levels
    float3 col = mip < 1 ? lerp(tScene.SampleLevel(sLin, uvr, 0).rgb, tRefl.SampleLevel(sLin, uvr, 0).rgb, mip)
                         : tRefl.SampleLevel(sLin, uvr, mip - 1).rgb;
    // 1.98: a sharp hit (not past a car's underside): its place for PS_SSRSharp
    if (mip < 1 && !(tCar < tHit && wCar > 0.01)) hi = float4(uvr, dist, floor(mip * 64) + saturate(conf) * 0.99);
    return float4(lerp(sky, col, conf) * (tCar < tHit ? lerp(1, 0.08, wCar) : 1), dist);   // (1.70b: a far bright hit past the car's underside: the car)
}
// 1.46: + the gloss and the ray's length, on a second target
struct SsrRayOut { float4 c : SV_Target0; float2 a : SV_Target1; float4 h : SV_Target2; };
SsrRayOut PS_SSR(PSIn i)
{
    SsrRayOut o;
    CbMove(i);   // (2.1.0)
    float gl = 0, th = 1000;
    float4 hi = float4(-1, -1, 0, -1);
    o.c = SsrRay(i, gl, th, hi);
    o.h = hi;   // (1.98: the third target: bound only when the full-size detail is on)
    o.c.rgb = o.c.rgb == o.c.rgb ? min(o.c.rgb, 6e4) : 0;   // (1.51: the sharp source is not clamped: lamps' LEDs past FP16 -> inf -> NaN dots)
    o.a = float2(gl, th);
    return o;
}

// The reflections smoothed (3x3, 1-2-1, only from the same surface: similar distance; mirrors (gloss over 0.7) not
// averaged, only freed of lone bright pixels: fireflies), half resolution; then over frames.
// 1.46: over frames as a game's temporal anti-aliasing, for the reflections alone: the rays are jittered anew each frame
// and the last frames' result, found where this reflection was a frame ago, takes ~90%: steady and still sharp (not a
// blur of neighbours). Where it was: a mirror's picture moves with the reflected point (its mirror image: the view ray
// carried on past the surface by the ray's length), a rough one with the surface, a car moving with the camera with the
// camera; the old value used only from the same surface (its point on this one's plane) and held within this frame's
// neighbourhood (clipped toward its mean, within its spread x SsrClip: no ghosts, no trails).
// (1.42 .. 1.45: the gloss rode on w, x 1e5: past FP16's 65504: there was no history at all and no depth-aware weights)
float3 Med3(float3 a, float3 b, float3 c) { return max(min(a, b), min(max(a, b), c)); }
float3 HistCR(float2 uv)   // Catmull-Rom from 5 bilinear taps (the corners left out): resampled each frame, not blurred
{
    float2 sp = uv * Size.xy, t1 = floor(sp - 0.5) + 0.5, f = sp - t1;
    float2 w0 = f * (-0.5 + f * (1 - 0.5 * f)), w1 = 1 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
    float2 w12 = w1 + w2, t12 = (t1 + w2 / w12) / Size.xy, t0 = (t1 - 1) / Size.xy, t3 = (t1 + 2) / Size.xy;
    float3 r = tSsrHist.SampleLevel(sLin, float2(t12.x, t0.y), 0).rgb * (w12.x * w0.y)
             + tSsrHist.SampleLevel(sLin, float2(t0.x, t12.y), 0).rgb * (w0.x * w12.y)
             + tSsrHist.SampleLevel(sLin, t12, 0).rgb * (w12.x * w12.y)
             + tSsrHist.SampleLevel(sLin, float2(t3.x, t12.y), 0).rgb * (w3.x * w12.y)
             + tSsrHist.SampleLevel(sLin, float2(t12.x, t3.y), 0).rgb * (w12.x * w3.y);
    return max(r / (w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y), 0);
}
// toward the mean until inside the box mean +- ext
float3 ClipTo(float3 h, float3 mu, float3 ext)
{
    float3 d = h - mu, u = abs(d) / max(ext, 1e-5);
    float m = max(u.x, max(u.y, u.z));
    return m > 1 ? mu + d / m : h;
}
// the last frame's texel at uv: of this surface? Its point (its distance along the last frame's camera ray) on this
// surface's plane (pn; none: near the point); camSpace: both in their camera's space (a car moving with the camera)
bool HistFits(float2 uv, float sgn, float3 p, float3 pn, float tol, bool camSpace)
{
    if (any(uv <= 0) || any(uv >= 1)) return false;
    float hw = tSsrHist.Load(int3(clamp(int2(uv * Size.xy), 0, int2(Size.xy) - 1), 0)).w;
    if (hw > 5e4) return false;
    float4 A = tCamPrev.Load(int3(0, 0, 0)), B = tCamPrev.Load(int3(1, 0, 0)), C = tCamPrev.Load(int3(2, 0, 0));
    float3 q = normalize((A + B * uv.x + C * uv.y).xyz) * (sgn > 0 ? hw : -hw);
    if (!camSpace) q += tCamPrev.Load(int3(3, 0, 0)).xyz;
    return dot(pn, pn) > 0.25 ? abs(dot(q - p, pn)) < tol : length(q - p) < tol * 4;
}
float4 PS_SSRBlur(PSIn i) : SV_Target0
{
    float depth = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x;
    float3 gN = GeoN(i, depth);   // (derivatives: before any branch)
    int2 p = int2(i.pos.xy);
    int2 hmax = int2(Size.xy) - 1;
    float4 c = tSsr.Load(int3(p, 0));
    float2 ax = tSsrAux.Load(int3(p, 0));   // gloss, the ray's length
    bool filled = ax.y < 0;                 // 2.1.0: not drawn this frame (SsrChecker): the history first
    ax.y = filled ? -1 - ax.y : ax.y;
    // (1.44: 3x3 around it, 1-2-1 weights, for the rough only: the 4x4 box, half a pixel off, made blocks)
    float cd = c.w, sharp = P22.w < 0.5 ? 1 : P22.w > 1.5 ? 0 : saturate((ax.x - 0.7) * 5);   // (1.43: SsrSmooth)
    float4 hs[9];
    float wt[9];
    float3 m1 = 0, m2 = 0;
    float nn = 0;
    [unroll] for (int y = -1; y <= 1; ++y)
        [unroll] for (int x = -1; x <= 1; ++x) {
            int k = (y + 1) * 3 + x + 1;
            hs[k] = tSsr.Load(int3(clamp(p + int2(x, y), 0, hmax), 0));
            float same = saturate(1 - abs(hs[k].w - cd) / (cd * 0.02 + 0.05));
            wt[k] = (same + 1e-4) * (x == 0 ? 2 : 1) * (y == 0 ? 2 : 1);
            if (same > 0.5) { m1 += hs[k].rgb; m2 += hs[k].rgb * hs[k].rgb; nn += 1; }
        }
    float3 mu = nn > 0 ? m1 / nn : c.rgb, sg = nn > 0 ? sqrt(max(m2 / nn - mu * mu, 0)) : 0;
    float3 hi = P22.z > 0 ? mu + P22.z * sg + 0.02 * mu : 1e9;   // (1.43: SsrClamp)
    float3 acc = 0;
    float ws = 0;
    [unroll] for (int k = 0; k < 9; ++k) { acc += min(hs[k].rgb, hi) * wt[k]; ws += wt[k]; }
    float3 blur = acc / ws, own = min(c.rgb, hi);
    // 1.60: a lone bright texel (a LED caught by one jittered ray) held to its neighbours' brightest x 2
    { float3 nb = 0; [unroll] for (int q = 0; q < 9; ++q) if (q != 4) nb = max(nb, hs[q].rgb); own = min(own, nb * 2 + 0.02); }
    // 1.70 (in place of 1.69's floor): a texel far from the median of its 3x3 (dark or bright: a ray that hit a wrong spot:
    // black dots on paint, lamp glass, puddles) takes that median (median of the rows' medians: edges kept)
    {
        float3 r0 = Med3(hs[0].rgb, hs[1].rgb, hs[2].rgb), r1 = Med3(hs[3].rgb, hs[4].rgb, hs[5].rgb), r2 = Med3(hs[6].rgb, hs[7].rgb, hs[8].rgb);
        float3 md = Med3(r0, r1, r2);
        float lo = Lum(own), lm = Lum(md);
        if (lo < lm * 0.5 || lo > lm * 2 + 0.05) own = md;
    }
    float3 r = lerp(blur, own, sharp);
    float dd = depth - i.t1.w;
    if (P12.w > 0.5 && cd < 5e4 && abs(dd) > 1e-9) {
        float3 rel = i.t1.xyz / dd, world = rel + tCamCur.Load(int3(3, 0, 0)).xyz;
        // 1.57: car paint: its plane from the G-buffer's smooth normal and a wider tolerance (the depth's normal is a flat
        // facet of the body: the history held on some facets and not on the next: a mosaic of squares), no mirror image
        bool pnt = (L2.z & F_SPEC) && PaintOf(tSpec.SampleLevel(sPoint, i.t0.xy, 0)) > 0.3;
        float3 pn = pnt ? normalize(tNormal.SampleLevel(sPoint, i.t0.xy, 0).xyz * 2 - 1) : gN;
        float tol = (0.05 + cd * 0.008) * (pnt ? 3 : 1);
        float2 uvS, uvV; float pdS, pdV;
        // 1.59: on the player's car its point where the car was (else the door's history from half a metre back at
        // speed: trails); no mirror-image candidate there
        bool player = OnPlayer(world);
        float3 wp = player ? HistPoint(world, i.t0.xy) : world;   // (1.60: not on its wheels / low non-paint parts)
        bool okS = Reproject(wp, dd, uvS, pdS) && HistFits(uvS, dd, wp, pn, tol, false);
        bool okV = !pnt && !player && Reproject(world + rel / max(cd, 1e-4) * ax.y, dd, uvV, pdV) && HistFits(uvV, dd, world, pn, tol, false);
        bool useV = okV && (ax.x > 0.45 || !okS);
        float2 uvH = useV ? uvV : uvS;
        bool ok = useV || okS;
        if (!ok && !player) { uvH = i.pos.xy / Size.xy; ok = HistFits(uvH, dd, rel, pn, tol, true); }
        if (ok) {
            float3 hc = HistCR(uvH);
            // 1.59: a moving car's paint: the world it mirrors runs over it: less of the last frames and held closer
            // to this frame's (no streaks of the old picture)
            float run = player ? saturate(length(world - wp) / 0.25) : 0;
            float3 h = ClipTo(hc == hc ? hc : mu, mu, sg * P24.x * (1 - 0.5 * run) + 0.01 * mu + 0.001);
            r = lerp(r, h, filled ? 1.0 : min(0.9 * P23.x, 0.97) * (1 - 0.45 * run));   // (1.43: SsrHistory; 2.1.0: filled: all of it)
        } else r = lerp(blur, own, sharp * 0.5);   // just uncovered: nothing to settle on: softer for these few frames
    }
    return float4(r == r ? min(r, 6e4) : 0, c.w);
}

// 1.98: the sharp reflections' detail at full size. Below 100 % the reflections were a small picture stretched: what a
// puddle or the paint mirrors went soft. The reduced target keeps where each ray hit (its place on the screen); here a
// pixel blends the places of its 4 nearest hits of the same surface (on a flat floor they move smoothly from pixel to
// pixel) and reads the frame there at full size. It returns that read less the 4 hits' own reads (the detail the reduced
// target could not hold), added to the upsampled reflections in PS_SSRApply. None where the hits lie far apart (an edge
// in the mirrored picture) or a neighbour of this surface has no sharp hit (the sky, a blurred one).
float3 SsrSharpCol(float2 uv, float mip)
{
    float3 c = tScene.SampleLevel(sLin, uv, 0).rgb;
    return mip > 0.01 ? lerp(c, tRefl.SampleLevel(sLin, uv, 0).rgb, mip) : c;
}
float4 PS_SSRSharp(PSIn i) : SV_Target0
{
    float depth = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x;
    float dd = depth - i.t1.w;
    if (abs(dd) < 1e-9) return 0;
    float dist = length(i.t1.xyz / dd);
    if (dist > P12.z) return 0;
    float2 hp = i.pos.xy * P13.xy - 0.5;
    int2 b0 = int2(floor(hp));
    float2 fq = hp - b0;
    int2 hmax = int2(P13.zw) - 1;
    float2 uvS = 0, uvMin = 9, uvMax = -9;
    float ws = 0, conf = 0, mipS = 0;
    float3 lowC = 0, lowMax = 0;
    bool none = false;
    [unroll] for (int k = 0; k < 4; ++k) {
        int2 o = int2(k & 1, k >> 1);
        float4 h = tSsrHit.Load(int3(clamp(b0 + o, 0, hmax), 0));
        float w = (o.x ? fq.x : 1 - fq.x) * (o.y ? fq.y : 1 - fq.y) * saturate(1 - abs(h.z - dist) / (dist * 0.02 + 0.05));
        if (w > 0.02 && h.w < 0) none = true;
        else if (w > 0.02) {
            float m = floor(h.w) / 64;
            float3 c = SsrSharpCol(h.xy, m);
            uvS += h.xy * w; ws += w; conf += frac(h.w) / 0.99 * w; mipS += m * w; lowC += c * w; lowMax = max(lowMax, c);
            uvMin = min(uvMin, h.xy); uvMax = max(uvMax, h.xy);
        }
    }
    if (none || ws < 0.1) return 0;
    uvS /= ws; conf /= ws; mipS /= ws; lowC /= ws;
    float2 spread = (uvMax - uvMin) * P13.zw;   // in the reduced target's texels
    float ok = saturate(3 - max(spread.x, spread.y) * 0.5);   // all to 4 texels apart, none past 6
    if (ok <= 0) return 0;
    float3 full = min(SsrSharpCol(uvS, mipS), lowMax * 3 + 0.1);   // (no new bright dots: a LED the 4 hits all missed)
    float3 d = (full - lowC) * saturate(conf) * ok;
    return float4(d == d ? d : 0, 0);
}

// The reflections onto the frame (dual-source blend: result = c + dest * k): the game's Fresnel (its spec colour and
// factor), a water film's on wet ground, which also gets darker (wet materials absorb more).
struct SsrOut { float4 c : SV_Target0; float4 k : SV_Target1; };
SsrOut SsrApplyAt(PSIn i)
{
    SsrOut o;
    int dbgV = L2.w;
    bool dbg = dbgV >= 28 && dbgV <= 32;   // the reflection debug views: only what they show
    o.c = 0; o.k = dbg ? 0 : 1;
    if (dbgV == 1 && i.t0.x < 0.5) return o;   // (1.99) split screen: left half untouched
    float depth = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x;
    float3 gN = GeoN(i, depth);   // (derivatives: before any return)
    float dd = depth - i.t1.w;
    if (abs(dd) < 1e-9) return o;
    float3 rel = i.t1.xyz / dd;
    float dist = length(rel);
    float4 Wm = P35.x > 0.5 ? tWater.SampleLevel(sPoint, i.t0.xy, 0) : 0;   // 1.98c: the river (as PS_SSR)
    // 2.1.0: only where the frame's surface lies at the water or behind it (its bed): a railing, a post, a car in front
    // of the river is not water (the water target is the river drawn again without them: they turned see-through)
    bool water = Wm.w > 0.01 && dist > Wm.w * 0.97 - 0.2;
    if (water) { dd *= dist / Wm.w; rel = i.t1.xyz / dd; dist = Wm.w; gN = float3(0, 1, 0); }
    if (dist > P12.z) return o;
    float4 N = tNormal.SampleLevel(sPoint, i.t0.xy, 0);
    float3 n = normalize(N.xyz * 2 - 1);
    float4 Sp = (L2.z & F_SPEC) ? tSpec.SampleLevel(sPoint, i.t0.xy, 0) : 0;
    float4 X = ddx(i.t1), Y = ddy(i.t1);
    // 2.1.0 (SsrEarlyOut): nothing reflects here: as at the end (c 0, k 1: not wet), the wetness not worked out
    float paint = water ? 0 : PaintAt(i.t0.xy, Sp, i.t1, dist);   // (1.98c: as PS_SSR)
    if (!dbg && !water && SsrNone(n, gN, N.w, saturate((Lum(Sp.rgb) - 0.08) * 15), paint)) return o;
    float puddle, covered, pGloss, pWater;
    float3 alb = tDiffuse.SampleLevel(sLin, i.t0.xy, 0).rgb;
    float wet = Wetness(rel, WetUp(n, gN), i.t1, X, Y, dd, i.pos.xy, alb, rel + tCamPrev.Load(int3(3, 0, 0)).xyz, puddle, covered, pGloss, pWater);
    // 1.70: nothing on a car is wet road (a tyre's top under its arch shone with the sky like a puddle); its paint has its own
    { float onCarW = OnCarWet(rel + tCamPrev.Load(int3(3, 0, 0)).xyz, n.y); wet *= 1 - onCarW; puddle *= 1 - onCarW; }   // (1.98c: OnCarWet)
    { float pm = saturate(paint * 4); wet *= 1 - pm; puddle *= 1 - pm; }   // (2.1.0: never on a car's paint: its mask is per pixel)
    // (1.97k: lawns soak it up; 1.97o: found by the screen's mask or by the map from above)
    // (1.98c: the map's on up-facing ground only: its filtered texels (0.4 m) spread onto the cars' sills and the kerbs'
    // sides, "sticking"; the blades are the screen's test's since their depth is in the depth read)
    float lawnP = SoftGround(i.t0.xy, depth), lawnW = SoftGroundW(rel + tCamPrev.Load(int3(3, 0, 0)).xyz) * saturate((n.y - 0.8) * 10);
    { float sg = 1 - max(lawnP, lawnW); wet *= sg; puddle *= sg; }
    float wet01 = saturate(max(wet, puddle)), wetVis = smoothstep(0, 0.8, wet01);   // (1.40: as wet as WetGround says; puddles on their own)
    if (water) { wet = 1; puddle = 1; pWater = 1; pGloss = P35.w; covered = 0; wet01 = 1; wetVis = 1; lawnP = 0; lawnW = 0; }   // (1.98c)
    // wet asphalt is rough (it reflects a blurred sky: no cloud shapes in it); puddles are mirrors
    float glossDry = lerp(N.w, min(N.w, 0.45), covered);
    float gloss = lerp(glossDry, lerp(P23.y, pGloss, puddle), wet01);   // (1.44: WetSharp, was 0.62; 1.47: the puddles' own)
    n = normalize(lerp(n, float3(0, 1, 0), wetVis * lerp(1 - P22.y, 1.0, saturate(puddle * pWater * 3))));   // as PS_SSR
    if (water) n = normalize(lerp(float3(0, 1, 0), Wm.xyz * 2 - 1, P35.y));   // (1.98c)
    // 1.83: rain on standing water (in the open): its rings
    if (P33.y > 0.01 && P31.w > 0 && puddle * pWater > 0.02) {
        float3 wp = rel + tCamPrev.Load(int3(3, 0, 0)).xyz;
        float top;
        if (!RfTop(wp.xz, top) || wp.y > top - 0.3) {
            float2 rs = RainRipple(wp.xz, P29.x, P33.y) * P31.w * saturate(puddle * pWater * 2);
            n = normalize(n + float3(rs.x, 0, rs.y));
        }
    }
    float3 V = rel / dist;
    float ndv = saturate(dot(n, -V));
    // 1.96g: the 1-pixel white rims (a sign's frame, a bin, a car's vent edges): a pixel on the edge of a thing in front
    // of what lies behind it sees its surface edge-on, its normal unsure, and the grazing Fresnel made it a bright line
    // (no AA to soften it). Such a pixel: off its neighbours' plane (the distances' second difference near the first:
    // a step, not a slope; a wet road far off is a slope) with one neighbour well behind. It reflects as face on.
    float edge = 0;
    if (P25.w > 0.5 && !water) {
        float2 du = ddx(i.t0.xy), dv = ddy(i.t0.xy);
        float4 zs = float4(tDepth.SampleLevel(sPoint, i.t0.xy - du, 0).x, tDepth.SampleLevel(sPoint, i.t0.xy + du, 0).x,
                           tDepth.SampleLevel(sPoint, i.t0.xy - dv, 0).x, tDepth.SampleLevel(sPoint, i.t0.xy + dv, 0).x);
        float4 tw = float4(i.t1.w - X.w, i.t1.w + X.w, i.t1.w - Y.w, i.t1.w + Y.w);
        float4 dn;
        dn.x = length((i.t1.xyz - X.xyz) / max(abs(zs.x - tw.x), 1e-9));
        dn.y = length((i.t1.xyz + X.xyz) / max(abs(zs.y - tw.y), 1e-9));
        dn.z = length((i.t1.xyz - Y.xyz) / max(abs(zs.z - tw.z), 1e-9));
        dn.w = length((i.t1.xyz + Y.xyz) / max(abs(zs.w - tw.w), 1e-9));
        dn = min(dn, 1e5);
        float tolE = dist * 0.03 + 0.05;
        float2 c1 = abs(dn.xz - dn.yw), c2 = abs(dn.xz + dn.yw - 2 * dist);
        float2 step2 = saturate((c2 / max(c1, 1e-4) - 0.35) * 4);                     // a step (1), a slope (0)
        float2 behind = saturate((max(dn.xz, dn.yw) - dist) / tolE - 1);              // a neighbour well behind
        edge = max(step2.x * behind.x, step2.y * behind.y);
    }
    float f5 = pow(1 - ndv, 5) * (1 - edge);
    float3 F = Sp.rgb + (1 - Sp.rgb) * Sp.w * f5;
    // (1.42: at a glancing angle up to its gloss, not 1: rough wet asphalt glared; 1.47: puddles water's, 1, blurred or not:
    // the big matte ones reflect as much, only softer)
    F = lerp(F, 0.02 + lerp(max(gloss, 0.02) - 0.02, 0.98, puddle * pWater) * f5, wet01);   // (1.48: standing water's only)
    // car paint: a clear coat over the paint (Fresnel from 4%: faint face on, strong at a glancing angle; paint: above)
    float f5p = pow(1 - max(ndv, 0.12), 5) * (1 - edge);   // 1.60: the silhouette's last pixels (the normal there grazes): no white rim
    // 1.98c: CarPaintReflections over 1: a mirror-like coat for shots (face on up to 30%, not a real coat's 4%: it only
    // grew 1.5x at a glancing angle, the setting seemed to do nothing, the user)
    float coat = lerp(0.04, 0.3, saturate(P11.z - 1));
    F = lerp(F, (coat + (1 - coat) * f5p) * min(paint, 1.5), saturate(paint));
    gloss = lerp(gloss, 0.93, saturate(paint));
    // the reflections' target may be half, the screen's or full size: its 4 nearest texels, depth-aware
    float2 hp = i.pos.xy * P13.xy - 0.5;
    int2 b0 = int2(floor(hp));
    float2 fq = hp - b0;
    int2 hmax = int2(P13.zw) - 1;
    float4 r = 0;
    float rw = 0, best = 1e9;
    // 2.1.0 (SsrApplyOne, P39.x): the reflections at the frame's size: this pixel's own texel (the window below, at
    // fq 0, took 27% from texels right and below: a soft blur, half a pixel off)
    [branch] if (P39.x > 0.5) {
        r = tSsr.Load(int3(min(int2(i.pos.xy), hmax), 0));
        best = abs(r.w - dist) / (dist * 0.02 + 0.05);
        rw = 1;
    } else {
    // 1.71: a 4x4 window (the 4 nearest by place, the ring around them a little), each by how well its distance fits this
    // pixel's (sharp: another surface counts for almost nothing): on a thin thing (a pole, a window frame) none of the 4
    // nearest may be its own: they took the background's reflection (a 1-pixel outline); the ring may have its own
    [unroll] for (int k = 0; k < 16; ++k) {
        int2 o2 = int2(k & 3, k >> 2) - 1;
        float4 h = tSsr.Load(int3(clamp(b0 + o2, 0, hmax), 0));
        bool inner = all(o2 >= 0) && all(o2 <= 1);
        float wb = inner ? (o2.x ? fq.x : 1 - fq.x) * (o2.y ? fq.y : 1 - fq.y) + 0.05 : 0.02;
        float df = abs(h.w - dist) / (dist * 0.02 + 0.05);
        float wd = exp2(-df * 3);
        best = min(best, df);
        r += h * (wb * wd + 1e-7);
        rw += wb * wd + 1e-7;
    }
    }
    r /= rw;
    r.rgb = max(r.rgb + tSsrDet.Load(int3(i.pos.xy, 0)).rgb, 0);   // 1.98: the sharp ones' detail at full size (PS_SSRSharp)
    float match = saturate(2 - best);   // 1.60: none of its texels is this surface (an edge: a white outline round cars)
    // the game gives nearly everything a high gloss: dry surfaces reflect only with a real specular colour
    // (paint, metal, glass), not concrete or brick (no clouds in a dry wall)
    float dryOk = saturate((Lum(Sp.rgb) - 0.08) * 15) * DryChar(i.pos.xy) * (1 - SnCoverAt(i.pos.xy));   // (as PS_SSR; dev.14: x the texture's; dev.20: the leaves')
    // wet floors: as wet as they are (the rain map's gradient, no gloss threshold); dry: by gloss and a real specular
    float dryVis = SsrVis(glossDry, n.y, 0) * dryOk * (1 - wetVis);   // as PS_SSR
    // 1.62: a car's parts that are not paint: bumpy ones (a lamp's reflector, grilles) reflect nothing sharp (each pixel's
    // ray went elsewhere: white / black dots), coloured ones (lamp glass) tint what they reflect
    if (paint < 0.3 && OnCar(rel + tCamPrev.Load(int3(3, 0, 0)).xyz)) {
        float3 nR = normalize(N.xyz * 2 - 1);
        float nV = dot(ddx(nR), ddx(nR)) + dot(ddy(nR), ddy(nR));
        dryVis *= saturate(1 - nV * 25);
        float mx = max(alb.r, max(alb.g, alb.b)), mn = min(alb.r, min(alb.g, alb.b));
        float sat = mx > 0.02 ? (mx - mn) / mx : 0;
        F *= lerp(1, alb / max(mx, 1e-3), saturate(sat * 2 - 0.4));
    }
    float vis = max(max(wetVis, dryVis), saturate(paint)) * saturate(1 - dist / P12.z * 1.2 + 0.2) * match;
    vis *= 1 - max(lawnP, lawnW);   // 1.97p: the lawns and the blades reflect nothing (the half-size reflections of a puddle
                                    // next to them spilt onto the blades: the puddle showed through the grass)
    o.c = float4(r.rgb * F * vis * P12.x, 0);
    o.k = float4((1 - 0.35 * max(wet, puddle * (1 - pWater)) - 0.1 * puddle).xxx, 1);   // wet surfaces are darker (puddles a little more; 1.48: damp patches as wet ground)
    // 1.98c: the player's car's paint finish (its paint only: the mask)
    bool mine = P36.w > 0.5 ? tPaintMask.SampleLevel(sPoint, i.t0.xy, 0) < 0 : OnPlayerBody(rel + tCamPrev.Load(int3(3, 0, 0)).xyz);
    [branch] if (P37.x > 0.5 && paint > 0.01 && mine) {
        int fk = (int)(P37.x + 0.5);   // (the matte ones: our reflections mostly off it)
        if (fk >= 6) o.c.rgb *= 1 - (fk == 6 ? 0.5 : fk == 7 ? 0.9 : 0.75) * P37.y * saturate(paint / max(P11.z, 1e-3));
        float m = saturate(paint / max(P11.z, 1e-3)) * match;
        float mx = max(alb.r, max(alb.g, alb.b));
        float3 base = mx > 0.02 ? alb / mx : 1;
        float3 k = o.k.rgb, add = 0;
        PaintFinish(saturate(1 - ndv), r.rgb * P12.x, base, k, add, P37.y * m);
        o.k.rgb = k;
        o.c.rgb += add;
    }
    // 1.98c: the river: ours instead of that share of the game's own (its car-cube reflection twitched)
    if (water) { o.c.rgb *= P35.z; o.k = float4(saturate(1 - F * vis * P12.x * P35.z), 1); }
    if (dbg) {
        o.k = 0;
        if (dbgV == 28) o.c = float4(r.rgb * F * vis * P12.x * 2, 0);                              // what is added (x2)
        else if (dbgV == 29) o.c = float4(float3(wetVis, dryVis, saturate(paint)) * vis, 0);   // by source
        else if (dbgV == 30) o.c = float4(r.rgb, 0);                                              // what the ray found
        else if (dbgV == 31) o.c = float4(wet01.xxx * 0.8 + float3(0, 0, 1) * puddle + float3(lawnW, lawnP, 0) * 0.6, 0);   // (1.97o: lawns: green by the screen, red by the map, yellow both)         // wetness, puddles
        else o.c = float4(n * 0.5 + 0.5, 0);                                                      // the normal used
        o.c.rgb *= DbgScale();
    }
    return o;
}
SsrOut PS_SSRApply(PSIn i) { return SsrApplyAt(i); }

// The lamps' light scattered by the air towards the camera along a view ray (0..T, homogeneous air): per lamp the
// closed form of the integral of 1 / d^2 along the ray, (atan((T - tc) / h) - atan(-tc / h)) / h, h = the lamp's
// distance to the ray, tc = where along the ray it is nearest. A soft halo around every lamp, also against the sky.
float3 LampGlow(float3 Vd, float T, float2 uv, float3 camPos)
{
    float3 sum = 0;
    float day = saturate((Lum(G[L0.x].xyz) - 0.5) / 2);
    float mapScale = lerp(1, P8.w, day);
    int2 tile = clamp(int2(uv * float2(LampN.yz)), 0, LampN.yz - 1);
    bool cut = P23.w > 0.5;   // 1.96k: the glow set (no car lights, none far behind the tile's surfaces)
    uint4 ta = cut ? tTileE.Load(int3(tile, 0)) : tTileA.Load(int3(tile, 0)), tb = cut ? tTileF.Load(int3(tile, 0)) : tTileB.Load(int3(tile, 0));
    [loop] for (int w = 0; w < 8; ++w) {
      uint4 tv = w < 4 ? ta : tb;   // (1.96: picked by selects, not an array: scratch memory on AMD)
      int wc = w & 3;
      uint m = wc == 0 ? tv.x : wc == 1 ? tv.y : wc == 2 ? tv.z : tv.w;
      [loop] while (m != 0) {
        uint b = m & (~m + 1);
        m ^= b;
        int k = w * 32 + (int)(asuint((float)b) >> 23) - 127;
        float4 LP = LampP(k), LC = LampC(k);
        if (!cut && LampX(k).z > 0.5) continue;   // a car's light: no glow in the air (1.96k: left out by PS_Tiles)
        float3 Lr = LP.xyz - camPos;
        float tc = dot(Lr, Vd);
        float h = sqrt(max(dot(Lr, Lr) - tc * tc, 0.09));
        float I = (atan((T - tc) / h) - atan(-tc / h)) / h;
        float f = saturate(1 - h * h / (P8.z * P8.z));   // within the lamp's light radius (as its light on surfaces)
        sum += LC.rgb * I * f * f * (((uint)LP.w & 1) ? mapScale : 1);
      }
    }
    return sum * P14.x * 0.00025;
}

// ---- the player's headlights (the game's projected spot light, its constants copied: headlight.inc)
cbuffer HeadlightCB : register(b8)
{
    float4 HlAtt;    // attenuation: 1 / (x d^2 + y d + z)
    float4 HlCol;    // colour
    float4 HlPos;    // position, camera-relative
    float4 HlM[4];   // projection rows: clip = P.x M0 + P.y M1 + P.z M2 + M3
};
Texture2D<float4> tHlTex : register(t43);       // the beam pattern
Texture2D<float> tHlShadow : register(t44);     // the headlights' shadow map
SamplerComparisonState sHlCmp : register(s14);

// The beams in the air along a view ray (camera-relative direction Vd, 0..T m): 20 jittered samples inside the
// spot's frustum, each lit by the pattern, the game's attenuation and its shadow map (a car ahead cuts the beam).
float3 HeadlightBeam(float3 Vd, float T, float noise)
{
    // 1.65: the ray clipped to the spot's frustum first (in clip space every bound is linear along the ray): the samples
    // all fall inside the beam (less noise for the same count) and a ray that misses it costs nothing
    float4 c1 = Vd.x * HlM[0] + Vd.y * HlM[1] + Vd.z * HlM[2], c0 = HlM[3];   // clip(t) = c0 + c1 t
    float ta = 0, tb = T;
    float a[7] = { c0.w, c0.w - c0.x, c0.w + c0.x, c0.w - c0.y, c0.w + c0.y, c0.w - c0.z, c0.w + c0.z };
    float b[7] = { c1.w, c1.w - c1.x, c1.w + c1.x, c1.w - c1.y, c1.w + c1.y, c1.w - c1.z, c1.w + c1.z };
    [unroll] for (int k = 0; k < 7; ++k) {   // a + b t > 0
        if (abs(b[k]) < 1e-9) { if (a[k] <= 0) tb = -1; }
        else if (b[k] > 0) ta = max(ta, -a[k] / b[k]);
        else tb = min(tb, -a[k] / b[k]);
    }
    if (tb <= ta) return 0;
    float3 sum = 0;
    [loop] for (int s = 0; s < 20; ++s) {
        float t = ta + (s + noise) / 20 * (tb - ta);
        float3 P = Vd * t;
        float4 c = c0 + c1 * t;
        if (c.w <= 0 || any(abs(c.xyz) >= c.w)) continue;
        float3 q = c.xyz / c.w;
        float2 uv = q.xy * 0.5 + 0.5;
        float3 pat = tHlTex.SampleLevel(sLin, uv, 0).rgb;
        float sh = P15.y > 0.5 ? tHlShadow.SampleCmpLevelZero(sHlCmp, float2(uv.x, 1 - uv.y), q.z) : 1;
        float3 d = HlPos.xyz - P;
        float d2 = dot(d, d);
        float att = saturate(1 / (HlAtt.x * d2 + HlAtt.y * sqrt(d2 + 0.001) + HlAtt.z));
        att /= 1 + d2 / (P15.z * P15.z);   // in the air the beam spreads and fades with distance (the game's is almost flat)
        sum += pat * sh * att;
    }
    return sum * HlCol.rgb * ((tb - ta) / 20) * P15.x * 0.0005;
}

// ---- the lamps' final buffer (lamp-fix pass: one texel per lamp entry, into the buffer t33 is read from): the CPU's
// entries as they are, except the traffic cars' lights (x.w = 1 + which light): put on their car as drawn THIS frame
// (the matrix nearest to where the CPU expects the car, within 4 m), dark if that car is not drawn.
Buffer<float4> tLampsRaw : register(t45);
Buffer<float4> tCarMats : register(t46);   // per car draw: rows x, y, z axes, position
float4 PS_LampFix(PSIn i) : SV_Target0
{
    uint t = (uint)i.pos.x, k = t >> 2, c = t & 3;
    float4 raw = tLampsRaw.Load(t);
    float4 X = tLampsRaw.Load(k * 4 + 2);
    if (X.w < 0.5) return raw;
    float4 want = tLampsRaw.Load(k * 4 + 3);   // xyz: where the car should be, w: its heading
    int n = LampN.w, bi = -1;
    float best = 3.5 * 3.5;
    [loop] for (int j = 0; j < n; ++j) {
        float3 T = tCarMats.Load(j * 4 + 3).xyz - want.xyz;
        float d = dot(T, T);
        float3 z = tCarMats.Load(j * 4 + 2).xyz;
        if (d < best && dot(normalize(z.xz), float2(sin(want.w), cos(want.w))) > 0.4) { best = d; bi = j; }
    }
    // not drawn this frame (out of view): where the CPU expects it, upright on its heading
    float sh, ch;
    sincos(want.w, sh, ch);
    float3 ax = float3(ch, 0, -sh), ay = float3(0, 1, 0), az = float3(sh, 0, ch), T = want.xyz;
    if (bi >= 0) { ax = tCarMats.Load(bi * 4).xyz; ay = tCarMats.Load(bi * 4 + 1).xyz; az = tCarMats.Load(bi * 4 + 2).xyz; T = tCarMats.Load(bi * 4 + 3).xyz; }
    int li = (int)X.w - 1;
    bool head = li < 2;
    float3 lo = tLampsRaw.Load(k * 4).xyz;   // the light on the car (local), from its bounds
    if (c == 0) return float4(T + ax * lo.x + ay * lo.y + az * lo.z, raw.w);
    if (c == 3) return float4(normalize(az * (head ? 1 : -1) - ay * (head ? 0.12 : 0.05)), X.z - 1);   // the cone from the upload
    return raw;
}

// Lamp light alone, at the shown resolution (the game may render wider: SSAA): the sun pass and the snapshot read it.
// The camera from this frame's record (t28): G[L1.w] read by a dynamic index is what d3dcompiler_47 gets wrong.
struct LampsOut { float4 l : SV_Target0; float4 g : SV_Target1; float4 b : SV_Target2; };   // light / glow / strongest lamp
LampsOut PS_Lamps(PSIn i)
{
    LampsOut lo;
    lo.l = 0; lo.g = 0; lo.b = 0;
    float depth = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x;
    float dd = depth - i.t1.w;
    if (P8.x <= 0 || LampN.x <= 0) return lo;
    bool sky = abs(dd) < 1e-9;
    float3 camPos = tCamPrev.Load(int3(3, 0, 0)).xyz;
    // the glow in the air along the view ray (to the surface, or 300 m into the sky)
    float sg = sky ? -1 : sign(dd);   // forward = t1 x the sign of the ray scale (as PS_Tiles)
    float3 Vd = normalize(i.t1.xyz) * sg;
    float dist = sky ? 6e4 : length(i.t1.xyz / dd);
    float3 glow = P14.x > 0 ? LampGlow(Vd, min(dist, 300), i.t0.xy, camPos) * P8.x : 0;
    if (P15.x > 0) glow += HeadlightBeam(Vd, min(dist, 70), Ign(i.pos.xy));
    glow = glow == glow ? glow : 0;
    lo.g = float4(glow, dist);
    lo.l = float4(0, 0, 0, dist);
    if (sky || dist >= P7.z) return lo;
    float3 rel = i.t1.xyz / dd;
    float4 X = ddx(i.t1), Y = ddy(i.t1);
    float3 world = rel + camPos;
    float4 N = tNormal.SampleLevel(sPoint, i.t0.xy, 0);
    float4 D = tDiffuse.SampleLevel(sPoint, i.t0.xy, 0);
    bool spec = (L2.z & F_SPEC) != 0;
    float4 Sp = spec ? tSpec.SampleLevel(sPoint, i.t0.xy, 0) : 0;
    float3 n = normalize(N.xyz * 2 - 1);
    float power = SpecAA(exp2(N.w * -11.0 + 11.0001), n, DepthStep(i, depth));
    float3 V = normalize(i.t1.xyz);
    float3 c = LampShade(world, n, V, D.rgb * D.rgb, 1 - Sp.rgb, Sp, power, spec, i.t0.xy, P9.x > 0 && dist < 120, P9.w > 0,
                         i, rel, dd, X, Y, Ign(i.pos.xy));
    // the strongest lamp's highlight is drawn by the sun pass at full size (sharp on glossy paint); 1.98e: at half size
    // split (P15.w) all of its light, with its shadow (the sun pass casts its screen ray if this one did: y < 0)
    if (gBestK >= 0 && P15.w > 0.5) {
        c -= gBestC * gBestVis;
        lo.b = float4(gBestK + 1, gBestSS ? -gBestZf : gBestZf, gBestVis, dist);
    }
    else if (gBestK >= 0 && spec) {
        c -= gBestSpec * gBestZf * gBestVis;
        lo.b = float4(gBestK + 1, gBestVis * gBestZf, 0, dist);
    }
    c *= P8.x;
    lo.l = float4(c == c ? c : 0, dist);
    return lo;
}

// Lamp finder: one pixel per 32x32 tile of the snapshot (t29, this frame's): the bright, self-lit spots
// (far above the frame's average) become one light at their centre, intensity = radiance x their area.
// This frame's camera record is at t28.
struct EmitOut { float4 p : SV_Target0; float4 c : SV_Target1; };
EmitOut PS_Emit(PSIn i)
{
    EmitOut o;
    o.p = 0;
    o.c = 0;
    uint w, h;
    tRadPrev.GetDimensions(w, h);
    float4 A = tCamPrev.Load(int3(0, 0, 0)), B = tCamPrev.Load(int3(1, 0, 0)), C = tCamPrev.Load(int3(2, 0, 0));
    float3 cam = tCamPrev.Load(int3(3, 0, 0)).xyz;
    float avg = Lum(tRadPrev.SampleLevel(sLin, float2(0.5, 0.5), 16).rgb);
    float thr = max(avg * P8.y, 1e-5);
    float4 mid = A + 0.5 * B + 0.5 * C;
    float pixAng = length(B.xyz) / (w * length(mid.xyz));       // angle of one snapshot pixel
    int2 base = int2(i.pos.xy) * 32;
    float3 ps = 0, I = 0;
    float ws = 0, mx = 0, ny = 0, nn = 0;
    [loop] for (int y = 0; y < 16; ++y)
        [loop] for (int x = 0; x < 16; ++x) {
            int2 q = base + int2(x, y) * 2;
            if (q.x >= (int)w || q.y >= (int)h) continue;
            float4 c = tRadPrev.Load(int3(q, 0));
            float l = Lum(c.rgb);
            if (l <= thr || c.w > 300) continue;
            float2 uv = (q + 0.5) / float2(w, h);
            float4 t1 = A + B * uv.x + C * uv.y;
            float dd = tDepth.SampleLevel(sPoint, uv, 0).x - t1.w;
            if (abs(dd) < 1e-9) continue;
            float3 rel = t1.xyz / dd;
            float d = length(rel);
            float3 e = c.rgb * (1 - thr / l) * (d * d * pixAng * pixAng * 4);   // 2x2 pixels per sample
            float le = Lum(e);
            I += e;
            ps += (rel + cam) * le;
            ws += le;
            ny += tNormal.SampleLevel(sPoint, uv, 0).y * 2 - 1;   // up-facing: a glint on the road, not a lamp face
            nn += 1;
            mx = max(mx, l);
        }
    if (ws > 0) {
        o.p = float4(ps / ws, 2 + ny / max(nn, 1));   // w: 2 + the bright pixels' mean normal y (valid if > 0.5)
        o.c = float4(I, mx / thr);
    }
    return o;
}

// ---- lamp editor (view 24): drawn after the snapshot, so the lamp finder never sees it.
// Lamps as dots (green = map, yellow = found), rings around the targets of Shift+J / Shift+K, the
// selected lamp's three arrows (x red, y green, z blue), the mouse cursor and the screen centre.
// Blended: result = dest * alpha + rgb (the rest of the picture dimmed).
float SegDist(float2 p, float2 a, float2 b)
{
    float2 ab = b - a;
    float t = saturate(dot(p - a, ab) / max(dot(ab, ab), 1e-6));
    return length(p - a - ab * t);
}

// screen offset (in shown pixels, x units) of a point relative to the camera, from this pixel
bool ScreenOffset(PSIn i, float4 X, float4 Y, float sgn, float3 lr, out float2 dp)
{
    float4 ra;
    bool ok = Project(lr, i.t1, X, Y, sgn, dp, ra);
    dp.y *= LampScr.x;
    return ok;
}

float4 PS_Editor(PSIn i) : SV_Target0
{
    float4 X = ddx(i.t1), Y = ddy(i.t1);
    float dd = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x - i.t1.w;
    bool surf = abs(dd) > 1e-9;
    float sgn = surf ? sign(dd) : -1;
    float dist = surf ? length(i.t1.xyz / dd) : 1e9;
    // The camera position comes from this frame's camera record (t28), not from G[L1.w]: d3dcompiler_47
    // read that index here before loading it (the loop below then used camera = 0, all dots off to the side).
    float3 cam = tCamPrev.Load(int3(3, 0, 0)).xyz;
    float px = Size.x / 2560;                                  // sizes below in pixels of a 2560 wide picture
    float3 col = 0;
    bool hit = false;
    float2 dp;
    int cnt = min(LampN.x, 256);
    [loop] for (int k = 0; k < cnt; ++k) {
        float4 LP = LampP(k), LC = LampC(k);
        float3 lr = LP.xyz - cam;
        float t = length(lr);
        if (!ScreenOffset(i, X, Y, sgn, lr, dp)) continue;
        float rd = clamp(400 / t, 4, 12) * px, e = length(dp);
        float shade = t > dist + 0.5 ? 0.35 : 1;          // behind a surface: dimmer
        float3 lc = LC.rgb / max(max(LC.r, LC.g), max(LC.b, 1e-6));   // its own colour
        bool map = ((uint)LP.w & 1) != 0;
        if (e < rd && (map || e > rd * 0.5)) { col = (map ? lc * 0.9 : float3(0.9, 0.7, 0.1)) * shade; hit = true; }   // map: filled, found: a ring
        else if (ZoneN.y >= 0 && (((uint)LP.w >> (1 + ZoneN.y)) & 1) && e < rd + 3 * px) { col = float3(1, 1, 1); hit = true; }   // cut by the selected zone
        else if (e < rd + 1.5 * px) { col = 0; hit = true; }   // dark edge, readable on bright ground
    }
    [unroll] for (int g = 0; g < 2; ++g) {
        if (LampTgt[g].w < 0.5) continue;
        float3 lr = LampTgt[g].xyz - cam;
        if (!ScreenOffset(i, X, Y, sgn, lr, dp)) continue;
        float r = clamp(400 / length(lr), 4, 12) * px, e = length(dp);
        if (e > r * 1.5 && e < r * 2.1) { col = g == 0 ? float3(1, 0.1, 0.1) : float3(0.9, 0.9, 0.9); hit = true; }
    }
    if (LampSel.w > 0) {
        float3 sr = LampSel.xyz - cam;
        float2 p0;
        if (ScreenOffset(i, X, Y, sgn, sr, p0)) {
            [unroll] for (int a = 0; a < 3; ++a) {
                float3 e = a == 0 ? float3(1, 0, 0) : a == 1 ? float3(0, 1, 0) : float3(0, 0, 1);
                if (!ScreenOffset(i, X, Y, sgn, sr + e * LampSel.w, dp)) continue;
                bool on = LampUI.z == a + 1 || (LampUI.z == 0 && LampUI.w == a + 1);
                float w = (on ? 2.5 : 1.5) * px;
                if (SegDist(0, p0, dp) < w || length(dp) < w * 2.5) {
                    col = (a == 0 ? float3(0.8, 0.1, 0.1) : a == 1 ? float3(0.1, 0.7, 0.1) : float3(0.15, 0.3, 0.9)) * (on ? 1.4 : 1);
                    hit = true;
                }
            }
            if (length(p0) < 4 * px) { col = float3(0.9, 0.9, 0.9); hit = true; }
            // the game object it is tied to: a cyan line from the lamp to it
            float2 po;
            if (LampObj.w > 0.5 && ScreenOffset(i, X, Y, sgn, LampObj.xyz - cam, po) && SegDist(0, p0, po) < 1.2 * px) {
                col = float3(0.1, 0.8, 0.9); hit = true;
            }
        }
    }
    // the picked / connected game object: a cyan square at its position and a cyan post 5 m up from it
    {
        float2 po, pt;
        if (LampObj.w > 0.5 && ScreenOffset(i, X, Y, sgn, LampObj.xyz - cam, po) &&
            ScreenOffset(i, X, Y, sgn, LampObj.xyz + float3(0, 5, 0) - cam, pt)) {
            float2 q = abs(po);
            if ((max(q.x, q.y) < 7 * px && max(q.x, q.y) > 4.5 * px) || SegDist(0, po, pt) < 1.5 * px) {
                col = LampObj.w < 1.5 ? float3(0.1, 0.9, 1.0) : LampObj.w < 2.5 ? float3(1.0, 0.45, 0.05) : float3(0.5, 0.5, 0.5);
                hit = true;
            }
        }
    }
    // light zones: their edges (the selected one brighter) and a square at the centre
    {
        int zn = min(ZoneN.x, 16);
        [loop] for (int z = 0; z < zn; ++z) {
            float sn, cs;
            sincos(ZoneC[z].w, sn, cs);
            float3 ax = float3(cs, 0, -sn) * ZoneH[z].x, ay = float3(0, ZoneH[z].y, 0), az = float3(sn, 0, cs) * ZoneH[z].z;
            float3 c0 = ZoneC[z].xyz - cam;
            float2 q[8];
            bool ok = true;
            [unroll] for (int k = 0; k < 8; ++k) {
                float3 v = c0 + ax * ((k & 1) ? 1 : -1) + ay * ((k & 2) ? 1 : -1) + az * ((k & 4) ? 1 : -1);
                ok = ScreenOffset(i, X, Y, sgn, v, q[k]) && ok;
            }
            float2 pc;
            bool sel = z == ZoneN.y;
            if (ScreenOffset(i, X, Y, sgn, c0, pc)) {
                float2 m = abs(pc);
                if (max(m.x, m.y) < 6 * px && max(m.x, m.y) > 3.5 * px) { col = sel ? float3(1, 0.85, 0.1) : float3(0.3, 0.5, 1); hit = true; }
            }
            if (!ok) continue;
            float e = 1e9;
            [unroll] for (int a = 0; a < 8; ++a) {
                if (!(a & 1)) e = min(e, SegDist(0, q[a], q[a | 1]));
                if (!(a & 2)) e = min(e, SegDist(0, q[a], q[a | 2]));
                if (!(a & 4)) e = min(e, SegDist(0, q[a], q[a | 4]));
            }
            if (e < (sel ? 1.6 : 1.0) * px) { col = sel ? float3(1, 0.85, 0.1) : float3(0.25, 0.45, 0.9); hit = true; }
            if (!sel) continue;
            // the selected zone's handles: squares on its sides (stretch) and a ring around it (turn)
            int act = LampUI.z > 0 ? (int)LampUI.z : (int)LampUI.w;
            float3 axs[3] = { ax, ay, az };
            [unroll] for (int c = 4; c <= 9; ++c) {
                float3 fv = c0 + axs[(c - 4) / 2] * (((c - 4) & 1) ? 1 : -1);
                float2 fq;
                if (!ScreenOffset(i, X, Y, sgn, fv, fq)) continue;
                float2 m = abs(fq);
                if (max(m.x, m.y) < (act == c ? 7 : 5) * px) { col = act == c ? float3(1, 1, 1) : float3(0.9, 0.6, 0.1); hit = true; }
            }
            float R = length(c0) * 0.12 * 1.5 + 0.075;
            float2 pr;
            bool okp = false;
            [loop] for (int k2 = 0; k2 <= 48; ++k2) {
                float a2 = k2 * 6.2831853 / 48;
                float2 qq;
                bool okq = ScreenOffset(i, X, Y, sgn, c0 + float3(sin(a2), 0, cos(a2)) * R, qq);
                if (okq && okp && SegDist(0, pr, qq) < (act == 10 ? 2.2 : 1.3) * px) { col = act == 10 ? float3(1, 1, 1) : float3(0.8, 0.3, 0.9); hit = true; }
                okp = okq; pr = qq;
            }
        }
    }
    // the pointer: the screen centre, or where the mouse has dragged it while an arrow is held
    float2 c = abs(i.pos.xy - LampUI.xy * Size.xy) * float2(1, LampScr.x);
    if (!hit && ((c.x < 1 * px && c.y < 12 * px) || (c.y < 1 * px && c.x < 12 * px))) { col = float3(1, 0.15, 0.1); hit = true; }
    return hit ? float4(col, 0) : float4(0, 0, 0, 0.7);
}

// ---- the air, drawn after the transparents (car glass, particles), right before post-processing.
// Replays the sun pass's own vertex shader and draw, so the view ray is the same.
// Blended: result = dest * alpha + rgb (no copy of the frame).
float4 AirAt(PSIn i)
{
    if (L2.w == 1 && i.t0.x < 0.5) return float4(0, 0, 0, 1);   // split screen: left half untouched
    float depth = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x;
    float dd = depth - i.t1.w;
    float3 skyGlow = P10.y > 0.5 ? tGlow.SampleLevel(sPoint, i.t0.xy, 0).rgb : 0;
    if (abs(dd) < 1e-9) return float4(skyGlow, 1);
    float3 rel = i.t1.xyz / dd;
    float dist = length(rel);
    if (dist > 60000.0) return float4(skyGlow, 1);              // the sky
    float shIn = -1;
    bool near = dist <= 3000.0;
    if (near && P5.w > 0.5) shIn = HalfFetch(tHalf, i.pos.xy, dist).y;
    float hT, sh;
    float3 camPos = 0;
    [loop] for (int cq = 0; cq < 1 + (int)(P2.w * 0); ++cq) camPos = G[L1.w].xyz;
    float3 insc = AirLight(rel, dist, Ign(i.pos.xy), near && (L2.z & F_SHADOW), near ? shIn : -1, camPos, hT, sh);
    if (L2.w == 19) return float4((1 - hT).xxx * DbgScale(), 0);
    if (L2.w == 20) return float4(sh.xxx * DbgScale(), 0);
    float3 glow = P10.y > 0.5 ? GlowAt(i.t0.xy, dist) : 0;
    return float4(insc * (1 - hT) + glow, hT);
}
float4 PS_Air(PSIn i) : SV_Target0 { return AirAt(i); }
// 2.1.0 (AirMerge): the reflections onto the frame and the air over them in one pass (one read and write of the frame,
// one depth read less): the reflections dest' = c + dest k, the air dest'' = rgb + dest' a: = (rgb + c a) + dest (k a)
SsrOut PS_SSRAir(PSIn i)
{
    SsrOut r = SsrApplyAt(i);
    float4 a = AirAt(i);
    SsrOut o;
    o.c = float4(a.rgb + r.c.rgb * a.a, 0);
    o.k = float4(r.k.rgb * a.a, 1);
    return o;
}

// ---- on-screen text (drawn in Present)
cbuffer OverlayCB : register(b13) { float4 Rect; }  // NDC left, top, width, height
Texture2D<float4> tText : register(t0);
SamplerState sText : register(s0);

struct VSOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };

VSOut VS_Overlay(uint id : SV_VertexID)
{
    VSOut o;
    float2 c = float2(id & 1, id >> 1);
    o.pos = float4(Rect.x + c.x * Rect.z, Rect.y - c.y * Rect.w, 0, 1);
    o.uv = c;
    return o;
}

// ---- the look: colour grading of the finished picture (grade.inc), drawn over it with the copy at t0 (with mips)
cbuffer GradeCB : register(b12)
{
    float4 Gr0;   // exposure (EV), contrast, saturation, vibrance
    float4 Gr1;   // shadows, highlights, temperature (warm +), tint (magenta +)
    float4 Gr2;   // clarity (local contrast), dehaze, sharpen, vignette
    float4 Gr3;   // split toning, mip of the local average, texel size
    float4 Gr4;   // x = split screen (left half untouched), y = frame (grain), z = bloom, w = grain
    float4 Gr5;   // film curve, red saturation, highlight desaturation, -
    float4 Gr6;   // dev.27: the nitro look (DroneCam): x = blue, y = colour gone, z = more contrast, w = darker edges
    float4 Gr7;   // dev.32: x = a hit's white flash (DroneCam)
};

float3 ToLin(float3 c) { return pow(max(c, 0), 2.2); }
float3 ToDisp(float3 c) { return pow(saturate(c), 1 / 2.2); }

// 1.68 (AntiAliasing): FXAA 3.11 (Lottes, NVIDIA), quality preset with 8 search steps, on the game's finished picture
// (display-encoded, as FXAA wants): the edge's direction from the 3x3 lumas, its ends searched along it, the pixel moved
// across it by how far it is from the nearer end; plus a sub-pixel blend (Gr5.w - 1: AASoftness) for detail inside
// textures. One pass, ~0.3 ms at 1440p against the game's own (twice the pixels rendered).
float FxLuma(float3 c) { return dot(c, float3(0.299, 0.587, 0.114)); }
float FxL(float2 uv) { return FxLuma(tText.SampleLevel(sText, uv, 0).rgb); }
float3 Fxaa(float2 uv, float2 rcpF, float subpix)
{
    float3 rgbM = tText.SampleLevel(sText, uv, 0).rgb;
    float lM = FxLuma(rgbM);
    float lN = FxL(uv + float2(0, -rcpF.y)), lS = FxL(uv + float2(0, rcpF.y)), lW = FxL(uv + float2(-rcpF.x, 0)), lE = FxL(uv + float2(rcpF.x, 0));
    float mx = max(max(lN, lS), max(lW, max(lE, lM))), mn = min(min(lN, lS), min(lW, min(lE, lM)));
    float range = mx - mn;
    if (range < max(0.0312, mx * 0.125)) return rgbM;
    float lNW = FxL(uv - rcpF), lSE = FxL(uv + rcpF), lNE = FxL(uv + float2(rcpF.x, -rcpF.y)), lSW = FxL(uv + float2(-rcpF.x, rcpF.y));
    float lNS = lN + lS, lWE = lW + lE;
    float subpixNSWE = lNS + lWE;
    float edgeHorz1 = -2 * lM + lNS, edgeVert1 = -2 * lM + lWE;
    float lNESE = lNE + lSE, lNWNE = lNW + lNE;
    float edgeHorz2 = -2 * lE + lNESE, edgeVert2 = -2 * lN + lNWNE;
    float lNWSW = lNW + lSW, lSWSE = lSW + lSE;
    float edgeHorz4 = abs(edgeHorz1) * 2 + abs(edgeHorz2), edgeVert4 = abs(edgeVert1) * 2 + abs(edgeVert2);
    float edgeHorz3 = -2 * lW + lNWSW, edgeVert3 = -2 * lS + lSWSE;
    float edgeHorz = abs(edgeHorz3) + edgeHorz4, edgeVert = abs(edgeVert3) + edgeVert4;
    float subpixNWSWNESE = lNWSW + lNESE;
    float lengthSign = rcpF.x;
    bool horzSpan = edgeHorz >= edgeVert;
    float subpixA = subpixNSWE * 2 + subpixNWSWNESE;
    if (!horzSpan) { lN = lW; lS = lE; }
    else lengthSign = rcpF.y;
    float subpixB = subpixA / 12 - lM;
    float gradientN = lN - lM, gradientS = lS - lM;
    float lNN = lN + lM, lSS = lS + lM;
    bool pairN = abs(gradientN) >= abs(gradientS);
    float gradient = max(abs(gradientN), abs(gradientS));
    if (pairN) lengthSign = -lengthSign;
    float subpixC = saturate(abs(subpixB) / range);
    float2 posB = uv;
    float2 offNP = horzSpan ? float2(rcpF.x, 0) : float2(0, rcpF.y);
    if (!horzSpan) posB.x += lengthSign * 0.5; else posB.y += lengthSign * 0.5;
    float2 posN = posB - offNP, posP = posB + offNP;
    float subpixD = -2 * subpixC + 3, subpixE = subpixC * subpixC;
    if (!pairN) lNN = lSS;
    float gradientScaled = gradient * 0.25;
    float lMM = lM - lNN * 0.5;
    float subpixF = subpixD * subpixE;
    bool lMLTZero = lMM < 0;
    float lEndN = FxL(posN) - lNN * 0.5, lEndP = FxL(posP) - lNN * 0.5;
    bool doneN = abs(lEndN) >= gradientScaled, doneP = abs(lEndP) >= gradientScaled;
    static const float kStep[7] = { 1.5, 2.0, 2.0, 2.0, 2.0, 4.0, 8.0 };
    [loop] for (int k = 0; k < 7 && !(doneN && doneP); ++k) {
        if (!doneN) { posN -= offNP * kStep[k]; lEndN = FxL(posN) - lNN * 0.5; doneN = abs(lEndN) >= gradientScaled; }
        if (!doneP) { posP += offNP * kStep[k]; lEndP = FxL(posP) - lNN * 0.5; doneP = abs(lEndP) >= gradientScaled; }
    }
    float dstN = horzSpan ? uv.x - posN.x : uv.y - posN.y, dstP = horzSpan ? posP.x - uv.x : posP.y - uv.y;
    bool goodSpanN = (lEndN < 0) != lMLTZero, goodSpanP = (lEndP < 0) != lMLTZero;
    bool directionN = dstN < dstP;
    float dst = min(dstN, dstP);
    bool goodSpan = directionN ? goodSpanN : goodSpanP;
    float pixelOffset = dst * (-1 / (dstP + dstN)) + 0.5;
    float subpixH = subpixF * subpixF * subpix;
    float off = max(goodSpan ? pixelOffset : 0, subpixH);
    float2 posM = uv;
    if (!horzSpan) posM.x += off * lengthSign; else posM.y += off * lengthSign;
    return tText.SampleLevel(sText, posM, 0).rgb;
}

float4 PS_Grade(VSOut i) : SV_Target
{
    float2 uv = i.uv;
    float4 src = tText.SampleLevel(sText, uv, 0);
    if (Gr4.x > 0.5 && uv.x < 0.5) return src;
    float3 c = Gr5.w > 0.5 ? Fxaa(uv, Gr3.zw, Gr5.w - 1) : src.rgb;   // 1.68: our anti-aliasing first
    // sharpening: AMD FidelityFX CAS (contrast adaptive, 3x3): strong where the neighbourhood is flat, little on hard
    // edges (no halos)
    if (Gr2.z > 0) {
        float2 t = Gr3.zw;
        float3 a = tText.SampleLevel(sText, uv + float2(-t.x, -t.y), 0).rgb, b = tText.SampleLevel(sText, uv + float2(0, -t.y), 0).rgb;
        float3 cc = tText.SampleLevel(sText, uv + float2(t.x, -t.y), 0).rgb, d = tText.SampleLevel(sText, uv + float2(-t.x, 0), 0).rgb;
        float3 f = tText.SampleLevel(sText, uv + float2(t.x, 0), 0).rgb, g = tText.SampleLevel(sText, uv + float2(-t.x, t.y), 0).rgb;
        float3 h = tText.SampleLevel(sText, uv + float2(0, t.y), 0).rgb, k = tText.SampleLevel(sText, uv + float2(t.x, t.y), 0).rgb;
        float3 mn = min(min(min(d, c), min(f, b)), h), mx = max(max(max(d, c), max(f, b)), h);
        mn += min(mn, min(min(a, cc), min(g, k)));
        mx += max(mx, max(max(a, cc), max(g, k)));
        float3 amp = sqrt(saturate(min(mn, 2 - mx) / max(mx, 1e-4)));
        float3 w = amp * (-1 / lerp(8.0, 4.5, saturate(Gr2.z)));
        c = saturate((c + (b + d + f + h) * w) / (1 + 4 * w));
    }
    float3 lin = ToLin(c);
    float3 loc = ToLin(tText.SampleLevel(sText, uv, Gr3.y).rgb);          // the local average (a blurred level)
    float3 all = ToLin(tText.SampleLevel(sText, float2(0.5, 0.5), 16).rgb); // the whole picture's average (the last level)
    // haze removal: take out part of the even veil (a share of the picture's average, less in its dark parts)
    // (never more than 60% of a pixel: dark places keep their detail instead of going black)
    float3 veil = all * 0.3 * Gr2.y;
    lin = max(lin - veil, lin * 0.4) / max(1 - veil, 0.2);
    loc = max(loc - veil, loc * 0.4) / max(1 - veil, 0.2);
    // exposure
    float ex = exp2(Gr0.x);
    lin *= ex; loc *= ex;
    float L = max(Lum(lin), 1e-5);
    float l = log2(L), la = log2(max(Lum(loc), 1e-5));
    // local contrast (clarity), in stops, limited
    float l2 = l + Gr2.x * clamp(l - la, -1.5, 1.5);
    // contrast around middle grey
    l2 = -2.47 + (l2 + 2.47) * Gr0.y;
    float L2 = exp2(l2);
    // shadows / highlights, weighted by where the pixel sits on the display scale
    float d = pow(saturate(L2), 1 / 2.2);
    float ws = 1 - smoothstep(0.0, 0.45, d), wh = smoothstep(0.55, 1.0, d);
    L2 *= exp2(Gr1.x * ws + Gr1.y * wh);
    // soft shoulder: no hard clip into white
    float knee = 0.8;
    if (L2 > knee) L2 = knee + (1 - knee) * (1 - exp(-(L2 - knee) / (1 - knee)));
    // film curve: the game's picture taken back towards scene light, then a photographic curve (soft toe, long
    // shoulder): bright parts roll off gently instead of flattening into one colour
    if (Gr5.x > 0) {
        float Ls = L2 / max(1 - min(L2, 0.97) * 0.85, 0.05);
        float W2 = 6.0 * 6.0;
        float Lf = Ls * (1 + Ls / W2) / (1 + Ls);
        Lf = pow(Lf, 0.93) * 1.04;                       // a lifted toe, mid grey kept about
        L2 = lerp(L2, Lf, Gr5.x);
    }
    lin *= L2 / L;
    // white balance (luminance kept)
    float3 wb = float3(1 + 0.12 * Gr1.z, 1 - 0.06 * Gr1.w, 1 - 0.12 * Gr1.z) * float3(1 + 0.03 * Gr1.w, 1, 1 + 0.03 * Gr1.w);
    lin *= wb / Lum(wb);
    // saturation and vibrance (vibrance lifts the dull colours more than the vivid ones)
    float Ln = Lum(lin);
    float mxc = max(lin.r, max(lin.g, lin.b)), mnc = min(lin.r, min(lin.g, lin.b));
    float sat = (mxc - mnc) / max(mxc, 1e-5);
    lin = Ln + (lin - Ln) * max(Gr0.z * (1 + Gr0.w * (1 - sat)), 0);
    lin = max(lin, 0);
    // reds (and red-oranges) on their own: real paint and lights are less neon than the game's
    {
        float red = saturate((lin.r - max(lin.g, lin.b)) / max(lin.r, 1e-5)) * saturate(1 - (lin.g - lin.b) / max(lin.r, 1e-5) * 1.5);
        float Lr = Lum(lin);
        float k = lerp(1, Gr5.y, red);
        lin = (Lr + (lin - Lr) * k) * lerp(1, 0.55 + 0.45 * Gr5.y, red);   // calmer and deeper (crimson, not pink)
        Lr = Lum(lin);
        // highlights go towards white as they near it (film), not into a saturated colour
        float dl = pow(saturate(Lr), 1 / 2.2);
        lin = lerp(lin, Lr, smoothstep(0.6, 1.0, dl) * Gr5.z);
    }
    // split toning: cool shadows, warm highlights (luminance kept)
    if (Gr3.x > 0) {
        float dl = pow(saturate(Lum(lin)), 1 / 2.2);
        float3 tone = lerp(float3(0.90, 0.98, 1.12), float3(1.08, 1.0, 0.88), smoothstep(0.15, 0.75, dl));
        lin *= lerp(1, tone / Lum(tone), Gr3.x);
    }
    // dev.27: the nitro look: the colour drains away and the picture turns cold blue (more in the shadows and the middle
    // tones than in the highlights, luminance kept)
    if (Gr6.x + Gr6.y + Gr6.z > 0) {
        float Lq = Lum(lin);
        lin = lerp(lin, Lq, Gr6.y);
        // dev.28: more contrast around middle grey (in stops: the dark parts darker, the bright ones a little brighter,
        // the brightest held under white by the soft cap)
        float Lc = max(Lq, 1e-5);
        float Ln2 = 0.18 * exp2(log2(Lc / 0.18) * (1 + 0.8 * Gr6.z));
        Ln2 = Ln2 > 0.8 ? 0.8 + 0.2 * (1 - exp(-(Ln2 - 0.8) / 0.2)) : Ln2;
        lin *= Ln2 / Lc;
        Lq = Ln2;
        float dl = pow(saturate(Lq), 1 / 2.2);
        float3 cold = float3(0.72, 0.92, 1.38);
        lin *= lerp(1, cold / Lum(cold), Gr6.x * (1 - 0.5 * smoothstep(0.6, 1.0, dl)));
    }
    // bloom: a soft glow (the copy's blurred levels, wide to wider): the bright parts glow, and the whole picture
    // diffuses a little towards it, like a mist filter on a camera
    if (Gr4.z > 0) {
        float3 g = 0, gb = 0;
        float wsum = 0;
        [unroll] for (int b = 0; b < 4; ++b) {
            float3 m = ToLin(tText.SampleLevel(sText, uv, Gr3.y - 3 + b).rgb) * ex;
            float w = 1 + b;
            g += m * w; wsum += w;
            gb += m * smoothstep(0.08, 0.5, Lum(m)) * w;
        }
        g /= wsum; gb /= wsum;
        lin = lerp(lin, g, Gr4.z * 0.12) + gb * Gr4.z * 0.8;
    }
    // film grain, strongest in the middle tones
    if (Gr4.w > 0) {
        float2 q = i.pos.xy + Gr4.y * float2(37.0, 17.0);
        float nz = frac(52.9829189 * frac(dot(q, float2(0.06711056, 0.00583715)))) - 0.5;
        float dl = pow(saturate(Lum(lin)), 1 / 2.2);
        lin *= 1 + nz * Gr4.w * 0.4 * (1 - abs(dl * 2 - 1) * 0.6);
    }
    // vignette
    float2 v = (uv - 0.5) * float2(1.0, 0.75);
    lin *= 1 - Gr2.w * smoothstep(0.1, 0.55, dot(v, v) * 2.0);
    // dev.28: the nitro look's darker edges (a tighter, deeper vignette, the middle left alone)
    if (Gr6.w > 0) lin *= 1 - Gr6.w * 0.85 * smoothstep(0.04, 0.6, dot(v, v) * 2.2);
    // dev.32: a hit's flash: the picture washed towards white (most in the middle), quickly gone
    if (Gr7.x > 0) lin = lerp(lin, max(lin, 1.0) * 1.05, Gr7.x * 0.85 * (1 - 0.4 * saturate(dot(v, v) * 2.0)));
    // 1.65: the 8-bit picture dithered: triangular noise of +-1 step (two uniform ones added) before it is rounded, so
    // smooth gradients (the sky, haze, a lamp's falloff after the curves) show no bands; below what the eye sees
    float tp = IgnStill(i.pos.xy) + IgnStill(i.pos.xy + float2(37.17, 11.83)) - 1;
    return float4(ToDisp(lin) + tp / 255.0, src.a);
}

float4 PS_Overlay(VSOut i) : SV_Target
{
    float4 t = tText.Sample(sText, i.uv);
    return float4(t.rgb, t.a);
}

// 1.81: the rain drops on the player's car's glass. The game draws its glass after its lighting (PS_Sun saw the cabin
// through it: the drops there lay under the glass drawn over them), so each of its glass draws is drawn once more with
// this (carrain.inc), blended over (dest x (1 - a) + c): at a glass pixel the drop there (PS_Sun's atlas lookup; the
// glass's own normal from its triangle), shaded as a water cap on glass: the sky mirrored by its Fresnel (the ground
// below the horizon), the sky's soft highlight, the sun's glint; what is behind it darker through it, its rim dark.
Texture2D<float4> tCamNow : register(t79);   // this frame's view ray record (PS_Cam: A, B, C, the camera)
float4 PS_CarGlass(float4 pos : SV_Position) : SV_Target0
{
    if (P27.w <= 0 || P28.x < 0.5) discard;
    float2 uv = pos.xy / Size.xy;
    float4 t1 = tCamNow.Load(int3(0, 0, 0)) + tCamNow.Load(int3(1, 0, 0)) * uv.x + tCamNow.Load(int3(2, 0, 0)) * uv.y;
    float dd = pos.z - t1.w;
    dd = abs(dd) < 1e-9 ? 1e-9 : dd;
    float3 rel = t1.xyz / dd, world = tCamNow.Load(int3(3, 0, 0)).xyz + rel;
    float3 wx = ddx(world), wy = ddy(world);
    float3 n = normalize(cross(wy, wx) + 1e-12);
    float3 toC = normalize(-rel);
    if (dot(n, toC) < 0) n = -n;
    float pxs = max(length(wx), length(wy));
    float3 Ppl, ax, az;
    if (!PlayerPose(Ppl, ax, az) || !InPlayerBody(world, Ppl, ax, az)) discard;
    float3 ay = normalize(cross(az, ax));
    if (ay.y < 0) ay = -ay;
    float3 lw = world - Ppl, lp = float3(dot(lw, ax), dot(lw, ay), dot(lw, az));
    int pl = FaceOf(float3(dot(n, ax), dot(n, ay), dot(n, az)));
    if (pl < 0) discard;
    float2 pp = FaceP(pl, lp);
    float2 tc = CrAtlas(pl, pp);
    int2 b0 = int2(floor(tc - 0.5));
    float bestD = 9, bestR = 1, bestF = 1;
    float2 bestO = 0;
    [unroll] for (int k = 0; k < 4; ++k) {
        uint id = tDropAtlas.Load(int3(clamp(b0 + int2(k & 1, k >> 1), int2(0, 0), int2(1999, 2249)), 0));
        if (id == 0) continue;
        uint idx = id - 1;
        int3 sq = int3(idx % 128, idx / 128, 0);
        float4 S = tDropS.Load(sq), Vd = tDropV.Load(sq);
        if (S.z <= 0 || abs(S.w - pl) > 0.5) continue;
        float sp = length(Vd.xy);
        float2 tl = sp > 1e-3 ? -Vd.xy / sp * min(sp * 0.1, 0.025) : 0;   // (carrain.inc's runlet)
        float t = saturate(dot(pp - S.xy, tl) / max(dot(tl, tl), 1e-12));
        float rr = S.z * (1 - 0.4 * t);
        float2 o = (pp - S.xy - tl * t) / rr;
        float fwk = pxs / rr, Rk = sqrt(1 + 0.25 * fwk * fwk);
        if (length(o) / Rk < bestD) { bestD = length(o) / Rk; bestO = o; bestR = rr; bestF = saturate((S.w - pl) * 40); }
    }
    if (bestD >= 1) discard;
    float fw = pxs / bestR, Rs = sqrt(1 + 0.25 * fw * fw);
    float cov = saturate(saturate((1 - bestD) * Rs / (0.5 * fw + 0.08)) / (Rs * Rs) * bestF * P33.w), x = min(bestD * Rs, 0.999), s = saturate(1.6 - fw);
    float2 dir2 = bestO / max(length(bestO), 1e-4);
    float3 Uw = pl == 1 || pl == 2 ? az : ax, Vw = pl == 0 ? az : ay;
    float st = x * 0.985, tilt = min(st / sqrt(1 - st * st), 5.0);
    float3 nd = normalize(n + (Uw * dir2.x + Vw * dir2.y) * tilt);
    float ndv = saturate(dot(nd, toC));
    float fr = 0.02 + 0.98 * pow(1 - ndv, 5);
    float3 rv = reflect(-toC, nd);
    float3 env = lerp(PanoSky(float3(rv.x, 0.02, rv.z), 0.5) * 0.15, PanoSky(rv, 0.97), saturate(rv.y * 4 + 0.5));
    float3 Ld = SunLd(), Lc = SunLc();
    float3 hv = normalize(toC - Ld);
    float ndh = saturate(dot(nd, hv)), dg = ndh * ndh * (0.0016 - 1) + 1;
    float fs = 0.02 + 0.98 * pow(1 - saturate(dot(hv, toC)), 5);
    float3 sunS = Lc * min(0.0016 / (3.14159 * dg * dg) * fs / (4 * max(ndv, 0.1)), 40) * saturate(dot(nd, -Ld)) * P2.y;
    float3 hz = normalize(toC + float3(0, 1, 0));
    float nz = saturate(dot(nd, hz)), dz = nz * nz * (0.06 - 1) + 1;
    float3 skyS = PanoSky(float3(0, 1, 0), 0.6) * min(0.06 / (3.14159 * dz * dz), 5) * fr * 0.6;
    float edge = smoothstep(0.55, 0.95, x);
    float3 eC = env * fr + sunS + skyS;
    float eA = (0.12 + 0.6 * edge) * (1 - fr);
    // its average (the pixel bigger than it): ~10% of the sky mirrored, the sun's glint spread over it, darker through it
    float fA = 0.02 + 0.98 * pow(1 - saturate(dot(hv, toC)), 5);
    float3 aC = PanoSky(reflect(-toC, n), 0.6) * (0.08 + 0.2 * pow(1 - saturate(dot(n, toC)), 3)) + Lc * fA * 0.25 * P2.y * step(0.17, dot(hv, n));
    return float4(lerp(aC, eC, s) * cov, cov * lerp(0.25, eA, s));
}

// ---------------------------------------------------------------- 1.83: rain falling (rainfall.inc)
// Streaks round the camera: two lattices of drops (near: 14 x 10 x 14 m, far: 48 x 24 x 48 m), each fixed in the
// world, falling at its own speed (5.5 .. 9 m/s), drifting with the wind, wrapped round the camera. A streak is the
// drop's path over the eye's ~1/60 s as the camera sees it (its fall and drift less the camera's own motion: slanted
// when driving), a drop's width or a pixel's (then fainter: the same light spread over the pixel). Sheltered drops (the
// rain map: something above) are left out; a streak behind the scene is hidden (softly). Its light: the sky it bends
// to the eye and the light round it (the scene of the last frame, blurred: lamps, headlights, signs make it glint).
// Splashes where drops land: a disk of 25 m round the camera, on the rain map's top surface (the open ground), a crown
// for ~0.14 s each. P30: rain x streaks, their length x, drop size x, splashes x; P31: the wind (m/s), ripples x;
// P32: the camera's velocity (m/s); P33: -, rain now (ripples).
Texture2D<float4> tRainBg : register(t80);   // the scene, last frame (mips): the light round a drop
struct RainV { float4 pos : SV_Position; float4 a : TEXCOORD0; float4 b : TEXCOORD1; float4 c : TEXCOORD2; };   // (1.88b: c: the headlights' light)
uint RfHash(uint x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
float RfRnd(uint i, uint s) { return (RfHash(i * 0x9E3779B9U ^ RfHash(s * 0x85EBCA6BU + 0x165667B1U)) >> 8) / 16777216.0; }
// a world point on this frame's screen (the view ray record: A + B u + C v = s rel): clip space with w = its depth
float4 RfClip(float3 world, out float dist)
{
    float4 A = tCamNow.Load(int3(0, 0, 0)), B = tCamNow.Load(int3(1, 0, 0)), C = tCamNow.Load(int3(2, 0, 0));
    float3 rel = world - tCamNow.Load(int3(3, 0, 0)).xyz;
    dist = length(rel);
    float3 c12 = cross(C.xyz, -rel), b = -A.xyz;
    float det = dot(B.xyz, c12);
    if (abs(det) < 1e-12) return float4(0, 0, -1, 1);
    float2 uv = float2(dot(b, c12), dot(B.xyz, cross(b, -rel))) / det;
    // (1.86: the game's record holds its rays pointing back (rel = t1 / (depth - t1.w), that negative: worldedit.inc builds
    // it so, the flare reads it so); 1.83 .. 1.85 took them as forward: what was in front counted as behind the eye (left
    // out), what was behind drawn mirrored through it: splashes in the sky, the lens's drops going up, the rain in front
    // missing. Its forward from the record's own w: the test harness's runs forward, t1.w < 0)
    float4 t1c = A + 0.5 * B + 0.5 * C;
    float w = dot(rel, (t1c.w > 0.5 ? -1 : 1) * normalize(t1c.xyz));
    return float4((uv.x * 2 - 1) * w, (1 - uv.y * 2) * w, 0.5 * w, w);
}
// the rain map's top surface (the highest thing seen from above) at a place; false: not in the map
bool RfTop(float2 xz, out float top)
{
    top = -1e4;
    if (RN1.y < 0.5) return false;
    float2 uv = float2((xz.x - RN0.x) / RN0.z * 0.5 + 0.5, 0.5 - (xz.y - RN0.y) / RN0.z * 0.5);
    if (any(uv < 0.01) || any(uv > 0.99)) return false;
    top = RN0.w - tRain.SampleLevel(sPoint, uv, 0) * RN1.x;
    return true;
}
// a pixel's angle (radians), from the view ray record
float RfPixAngle()
{
    float4 A = tCamNow.Load(int3(0, 0, 0)), B = tCamNow.Load(int3(1, 0, 0)), C = tCamNow.Load(int3(2, 0, 0));
    return length(C.xyz) / max(length((A + 0.5 * B + 0.5 * C).xyz), 1e-6) / Size.y;
}
// the scene's distance at a pixel (for hiding what is behind it)
float RfSceneDistUv(float2 uv);
float RfSceneDist(float2 pix) { return RfSceneDistUv(pix / Size.xy); }
float RfSceneDistUv(float2 uv)
{
    float4 t1 = tCamNow.Load(int3(0, 0, 0)) + tCamNow.Load(int3(1, 0, 0)) * uv.x + tCamNow.Load(int3(2, 0, 0)) * uv.y;
    float dd = tDepth.SampleLevel(sPoint, uv, 0).x - t1.w;
    return abs(dd) < 1e-9 ? 1e6 : length(t1.xyz / dd);
}

RainV VS_Rain(uint vid : SV_VertexID, uint inst : SV_InstanceID)
{
    RainV o;
    o.pos = float4(0, 0, -1, 1); o.a = 0; o.b = 0; o.c = 0;
    float R = P30.x;
    if (RfRnd(inst, 4) >= R) return o;   // (as many fall as the rain's strength)
    uint far = inst & 1;
    float3 box = far ? float3(48, 24, 48) : float3(14, 10, 14);
    float3 cam = tCamNow.Load(int3(3, 0, 0)).xyz;
    float t = P29.x;
    float vf = lerp(5.5, 9.0, RfRnd(inst, 5)) * P32.w;   // its fall (small .. big drops; 1.84: x RainSpeed)
    float3 vel = float3(P31.x, -vf, P31.z) * (0.85 + 0.3 * RfRnd(inst, 6));
    float3 p0 = float3(RfRnd(inst, 1), RfRnd(inst, 2), RfRnd(inst, 3)) * box + vel * t;
    float3 lo = cam - box * float3(0.5, 0.4, 0.5);
    float3 p = lo + (p0 - lo) - box * floor((p0 - lo) / box);   // wrapped into the box round the camera
    float top;
    if (RfTop(p.xz, top) && p.y < top - 0.3) return o;          // sheltered: a roof, a bridge, a tree above it
    float3 vrel = vel - P32.xyz * 0.5;                             // as the camera sees it go (its own motion halved: at speed
    float3 tail = -vrel * (0.0167 * P30.y);                         // the full one made a star field)
    float tl = length(tail);
    if (tl > 1.2) tail *= 1.2 / tl;
    float d0, d1;
    float4 c0 = RfClip(p, d0), c1 = RfClip(p + tail, d1);
    if (c0.w < 0.35 || c1.w < 0.35) return o;
    // width: the drop's (~1.5 mm) or a pixel's at that distance (then fainter)
    float pa = RfPixAngle();
    float wd = 0.0015 * P30.z, wp = max(wd, d0 * pa * 2.0);   // (2 px at least: 1 px ones came out dotted)
    float2 n0 = c0.xy / c0.w, n1 = c1.xy / c1.w;
    float2 sp = (n1 - n0) * Size.xy * 0.5;                         // the streak on screen, in pixels
    float sl = length(sp);
    float2 dir = sl > 1e-3 ? sp / sl : float2(0, -1), perp = float2(-dir.y, dir.x);
    float hw = wp / (d0 * pa) * 0.5;                               // half its width, in pixels
    bool head = (vid & 1) == 0;
    float side = (vid & 2) ? 1 : -1;
    float4 c = head ? c0 : c1;
    float2 offPix = perp * side * hw + dir * (head ? -hw : hw);
    o.pos = c + float4(offPix / (Size.xy * 0.5) * c.w, 0, 0);
    float near = smoothstep(0.35, 1.2, d0);                        // (right at the eye: none)
    float alpha = (far ? 0.9 : 1.8) * (wd / wp) * near * saturate(1.5 / max(sl / max(hw * 2, 1), 1) + 0.3) * P33.x;   // (1.88: x RainBright)
    o.a = float4(head ? 0 : 1, side, alpha, head ? d0 : d1);
    // 1.88b: the game's own headlights (its projected spot: HeadlightCB b8, its pattern t43; captured by headlight.inc
    // only when the game draws them): the light at the drop, the pattern x the game's attenuation x its colour, spread
    // with distance as in the air (1.88's own two cones were too bright, white, lit with the lights off too)
    float3 beam = 0;
    if (P31.y > 0) {
        float3 hP = p - cam;
        float4 hc = hP.x * HlM[0] + hP.y * HlM[1] + hP.z * HlM[2] + HlM[3];
        if (hc.w > 0 && all(abs(hc.xyz) < hc.w)) {
            float2 huv = hc.xy / hc.w * 0.5 + 0.5;
            float3 hd = HlPos.xyz - hP;
            float d2 = dot(hd, hd);
            float att = saturate(1 / (HlAtt.x * d2 + HlAtt.y * sqrt(d2 + 0.001) + HlAtt.z)) / (1 + d2 / 400);
            beam = tHlTex.SampleLevel(sLin, huv, 0).rgb * att * HlCol.rgb * P31.y;
        }
    }
    o.c = float4(beam, 0);
    o.b = float4(far, RfRnd(inst, 7), 0, 0);
    return o;
}
float4 PS_Rain(RainV i) : SV_Target0
{
    float across = 1 - abs(i.a.y);
    float along = saturate(min(i.a.x, 1 - i.a.x) * 6 + 0.15);
    float a = i.a.z * across * along * 1.6;
    a *= saturate((RfSceneDist(i.pos.xy) - i.a.w) / 0.4);           // behind the scene: hidden
    if (a < 0.002) discard;
    float2 uv = i.pos.xy / Size.xy;
    float3 bg = tRainBg.SampleLevel(sLin, uv, 3).rgb;
    float3 sky = PanoSky(float3(0, 1, 0), 0.4);
    float3 c = (sky * 0.5 + bg * 1.2) * (0.7 + 0.6 * i.b.y);
    c += i.c.rgb * (0.2 + 0.6 * i.b.y);   // (1.88b: the headlights' light it scatters to the eye; some drops glint more)
    return float4(c * a * 0.8, a * 0.15);   // blended: dest x (1 - a) + c: it brightens (the light it bends), hides little
}

RainV VS_Splash(uint vid : SV_VertexID, uint inst : SV_InstanceID)
{
    RainV o;
    o.pos = float4(0, 0, -1, 1); o.a = 0; o.b = 0; o.c = 0;
    float R = P33.y * P30.w;
    if (RfRnd(inst, 11) >= R) return o;
    float per = lerp(0.35, 0.75, RfRnd(inst, 12));
    float ph = P29.x / per + RfRnd(inst, 13);
    float cyc = floor(ph), age = frac(ph) * per;
    if (age > 0.14) return o;
    uint seed = inst * 7919U + (uint)cyc * 104729U;
    float3 cam = tCamNow.Load(int3(3, 0, 0)).xyz;
    float ang = RfRnd(seed, 1) * 6.2832, rad = 0.6 + 24.4 * RfRnd(seed, 2) * RfRnd(seed, 2);   // (more near)
    float3 p = cam + float3(cos(ang) * rad, 0, sin(ang) * rad);
    float top;
    if (!RfTop(p.xz, top)) return o;
    p.y = top;
    if (top > cam.y + 2.0) return o;   // (1.84: a roof above the eye: not seen from here)
    // 1.85: its height from the surface seen there: down the column from 0.3 m over the rain map's top to 0.75 m under
    // it, where the view ray goes from passing over the surface (the scene farther than the point) to under it (nearer):
    // the height there, interpolated, then checked (the map's top stood ~0.3-0.5 m over the ground: 1.83's splashes
    // hung in the air, 1.84's were checked and dropped)
    float prevF = 0, prevY = 0, yHit = 0, d = 1;
    bool havePrev = false, found = false;
    [unroll] for (int s = 0; s < 8; ++s) {
        float y = top + 0.3 - s * 0.15, dq;
        float4 cq = RfClip(float3(p.x, y, p.z), dq);
        float2 qu = float2(cq.x / max(cq.w, 1e-4) * 0.5 + 0.5, 0.5 - cq.y / max(cq.w, 1e-4) * 0.5);
        if (cq.w < 0.5 || any(qu < 0) || any(qu > 1)) { havePrev = false; continue; }
        float fv = RfSceneDistUv(qu) - dq;
        if (!found && havePrev && prevF > 0 && fv <= 0) { yHit = lerp(prevY, y, prevF / (prevF - fv)); found = true; }
        prevF = fv; prevY = y; havePrev = true;
    }
    if (!found) return o;
    p.y = yHit;
    float4 cp = RfClip(p, d);
    if (cp.w < 0.5) return o;
    {
        float2 su = float2(cp.x / cp.w * 0.5 + 0.5, 0.5 - cp.y / cp.w * 0.5);
        if (any(su < 0) || any(su > 1) || abs(RfSceneDistUv(su) - d) > 0.15 + 0.03 * d) return o;   // (an edge in front: not here)
    }
    float k = age / 0.14;
    float size = (0.04 + 0.06 * RfRnd(seed, 3)) * (0.5 + 0.5 * sqrt(k));   // (1.85: a little bigger)
    float pa = RfPixAngle();
    float pix = size / (d * pa);                                    // its size on screen, pixels
    if (pix < 0.7) return o;
    float2 corner = float2((vid & 1) ? 1 : -1, (vid & 2) ? 1 : 0);  // across -1..1, up 0..1
    o.pos = cp + float4(float2(corner.x, corner.y * 1.4) * pix / (Size.xy * 0.5) * cp.w, 0, 0);
    o.a = float4(corner.x, corner.y * 1.4, saturate(pix / 3), d);
    o.b = float4(k, RfRnd(seed, 4) * 6.2832, 0, 0);
    return o;
}
float4 PS_Splash(RainV i) : SV_Target0
{
    // droplets thrown up and out (6, each its own angle, speed, size: on an arc, fading), a ring spreading at its foot
    float2 q = i.a.xy;   // across -1..1, up 0..1.4 (in its size)
    float k = i.b.x, a = 0;
    [unroll] for (int j = 0; j < 6; ++j) {
        float h1 = frac(sin(i.b.y * 7.13 + j * 12.9898) * 43758.5453), h2 = frac(h1 * 37.7), h3 = frac(h1 * 91.3);
        float2 c = float2(cos(i.b.y + j * 1.047 + h1) * (0.35 + 0.6 * h2) * k, (0.5 + 0.9 * h3) * 4 * k * (1 - k) * 0.8);
        float r = 0.06 + 0.05 * h2;
        a += exp(-dot(q - c, q - c) / (r * r)) * (1 - k * 0.7);
    }
    float ring = exp(-pow((abs(q.x) - k * 0.9) / 0.07, 2)) * exp(-pow(q.y / 0.05, 2)) * (1 - k);
    a = saturate(a + ring * 0.6) * i.a.z;
    a *= saturate((RfSceneDist(i.pos.xy) - i.a.w + 0.25) / 0.3);   // behind the scene: hidden
    if (a < 0.003) discard;
    float2 uv = i.pos.xy / Size.xy;
    float3 bg = tRainBg.SampleLevel(sLin, uv, 2).rgb;
    float3 sky = PanoSky(float3(0, 1, 0), 0.4);
    return float4((sky * 0.5 + bg * 0.8) * a, a * 0.2);
}

// 1.83: rain on standing water: rings from the drops landing (cells of 14 cm, a drop each at its own time, 0.6 .. 1.2 s a
// cycle; fewer cells in lighter rain), the ring's slope (a ridge running out at 25 cm/s, fading); 3 x 3 cells round the
// point. Returns the surface's slope (x, z)
float2 RainRipple(float2 p, float t, float rate)
{
    float2 s = 0;
    float2 id = floor(p / 0.14);
    [unroll] for (int k = 0; k < 9; ++k) {
        float2 cid = id + float2(k % 3, k / 3) - 1;
        uint ci = (uint)((int)cid.x * 73856093) ^ (uint)((int)cid.y * 19349663);
        float h = RfRnd(ci, 21), h2 = RfRnd(ci, 22), h3 = RfRnd(ci, 23);
        float per = 0.6 + 0.6 * h2;
        float age = frac(t / per + h3) * per;
        float2 ctr = (cid + 0.15 + 0.7 * float2(h2, RfRnd(ci, 24))) * 0.14;
        float2 dv = p - ctr;
        float r = length(dv);
        float x = (r - age * 0.25) / 0.012;
        float amp = step(h, rate) * exp(-age * 3.5) * 0.35;
        s += dv / max(r, 1e-4) * (-2 * x * exp(-x * x)) * amp;
    }
    return s;
}

// ---------------------------------------------------------------- 1.84: rain on the camera's lens (rainfall.inc: LensTick)
// The drops are simulated on the CPU (a few hundred: they land by the rain's flux into the lens, slide down by gravity
// once big enough, lag behind the camera's acceleration, are blown out to the edges by the air at speed, merge, dry),
// sent as LD[] (b10): per drop its head (uv), radius (screen heights), the aspect; its trail (screen heights), its
// strength. Each is a small lens: the scene through it bent (inverted, smaller; blurred: out of focus), its rim dark, a
// highlight of the sky above; a running one draws a thinning trail.
cbuffer LensCB : register(b10) { float4 LD[800]; };
RainV VS_Lens(uint vid : SV_VertexID, uint inst : SV_InstanceID)
{
    RainV o;
    o.c = 0;
    float4 d0 = LD[inst * 2], d1 = LD[inst * 2 + 1];
    float asp = d0.w, r = d0.z;
    float2 hs = float2(d0.x * asp, d0.y), ts = hs + d1.xy;
    float2 mn = min(hs, ts) - r * 1.4, mx = max(hs, ts) + r * 1.4;
    float2 c = float2((vid & 1) ? mx.x : mn.x, (vid & 2) ? mx.y : mn.y);
    o.pos = float4(c.x / asp * 2 - 1, 1 - c.y * 2, 0, 1);
    o.a = float4(c, r, d1.z);
    o.b = float4(hs, ts);
    return o;
}
float4 PS_Lens(RainV i) : SV_Target0
{
    // (1.86: a running drop as on glass: its round head, a thin trail behind it thinning to nothing; 1.84 drew one tapered
    // capsule: its soft edges made two "ears" at the head)
    float2 p = i.a.xy, a = i.b.xy, b = i.b.zw;
    float r = i.a.z;
    float2 o = (p - a) / r;
    float dh = length(o);
    float2 ab = b - a;
    float t = saturate(dot(p - a, ab) / max(dot(ab, ab), 1e-9));
    float wt = r * 0.32 * (1 - t);                       // the trail's half width
    float dt = length(p - a - ab * t) / max(wt, 1e-5);
    float covH = saturate((1 - dh) / 0.2);
    float covT = dot(ab, ab) > r * r * 0.04 && t > 0.05 ? saturate((1 - dt) / 0.35) * 0.55 * (1 - t * 0.5) : 0;
    float cov = max(covH, covT);
    if (cov <= 0.001) discard;
    float2 oo = covH >= covT ? o : (p - a - ab * t) / max(wt, 1e-5) * 0.6;   // (the trail: a shallow film)
    float d = min(length(oo), 0.999);
    float z = sqrt(1 - d * d);
    float2 uv = i.pos.xy / Size.xy;
    float2 bend = -oo * (covH >= covT ? r : wt) * 1.8 * float2(Size.y / Size.x, 1);
    float3 seen = tRainBg.SampleLevel(sLin, saturate(uv + bend), 1.5).rgb;
    float rim = smoothstep(0.78, 1.0, d);
    float3 sky = PanoSky(float3(0, 1, 0), 0.5);
    float hl = pow(saturate(dot(normalize(float3(oo.x, oo.y, z + 1e-3)), normalize(float3(-0.4, -0.6, 0.7)))), 40);
    float glow = saturate(oo.y * 1.4) * (1 - rim) * 0.12;
    float3 c = seen * (1.04 + glow - 0.45 * rim) + sky * hl * 0.8;
    float k = cov * i.a.w;
    return float4(c * k, k);
}

// ---------------------------------------------------------------- 2.1.0: the season (season.inc): autumn
// Before the game's sun draw, over its quad: the albedo (o1: sqrt of the colour, alpha the game's AO) from its copy,
// changed: the leaves turned, the lawns dried, fallen leaves on the floors. Written whole (alpha as it was).
// dev.20: + the fallen leaves' cover (a second target: the wet passes leave the water's mirror out under them,
// Wetness, the dry sheen too) and their gloss (a third: the normal buffer's alpha, blended toward matte: a leaf's sheen,
// not the puddle's mirror under it); the fallen leaves gathered under and round the trees (the trees' map, season.inc:
// where their leaves were seen, from above), few away from them (SN1.z); the leaves in the air (VS_Leaf, the air pass)
// dev.21: the normal buffer's normal too under them (the asphalt's stones showed through the leaves: lit by its normal
// map, the relief's small shadows from it); the leaves' mask by its depth (a surface drawn over a tree later kept the
// tree's colour: "the trees show through the textures"); where the player's car went the leaves are swept up (the
// swept map, t118: they fly up from there, VS_Leaf) and come back slowly; the second target's y: the density before
// that (season.inc puts it on the trees' map: the leaves thrown up and the whirls only where leaves lie)
cbuffer SeasonCB : register(b4) { float4 SN0, SN1, SN2, SN3, SN4, SN5; float4 SK[80]; float4 SDr[25]; float4 SN6, SN7; };
// SN0: on, leaves turned, still green, lawns dried | SN1: fallen leaves, on roads, away from trees, the camera's row in G |
// SN2: target w, h, leaves falling, thrown up by the car | SN3: the trees' map: corner x, z, 1 / extent, on |
// SN4: the clock (s), the car's records, whirls, the falling leaves' slots | SN5: the swept map: corner x, z, 1 / extent,
// on | SK: the player's car's records, 2 each: its place (the floor), speed (m/s); its velocity x, z, age (s), serial
// (0: none) | SDr (dev.22): the leaves' drift (season.inc's SeasonDrift): 48 places 0.5 s apart (2 a row, relative to the
// newest), the last row: its velocity now (x z), the newest one's time (SN4.x's clock), w: the fallen leaves under the
// trees (dev.22b, AutumnUnderTrees) | SN6 (dev.22c): x the debug view (AutumnDebug), y (dev.22g) the fallen leaves' range (m), z (dev.23) winter (1), w
// snow on the ground | SN7 (dev.23): snow on roads, on the trees, snowfall
Texture2D<float4> tSnAlb : register(t122);
Texture2D<float> tSnDepth : register(t123);
Texture2D<float4> tSnSpec : register(t124);
Texture2D<float> tSnLeaf : register(t125);    // the trees' leaves: their depth (0: none)
Texture2D<float2> tSnGrass : register(t126);  // the lawns (grass.inc: x the share, y its depth)
Texture2D<float4> tSnCan : register(t119);    // the trees' map: x their leaves seen there (its mips: the share round), y x their top (+ 1000); z the fallen leaves' density seen there, w the ground's height (+ 1000; 0: not seen)
Texture2D<float2> tSnSwept : register(t118);  // the swept map: x when the car last went there (SN4.x's clock; 0 never), y how much lay there when it came
static const uint kSnKickPer = 96, kSnWhirls = 6, kSnWhirlN = 64;
static const float kSnRegrow = 120;           // (s: the swept leaves all back)
// the trees' colours (linear albedo): yellow, orange, red, brown by h (0..1)
float3 SnTreeCol(float h)
{
    float3 y = float3(0.78, 0.55, 0.07), o = float3(0.80, 0.30, 0.04), r = float3(0.52, 0.08, 0.035), b = float3(0.34, 0.19, 0.06);
    return h < 0.4 ? lerp(y, o, h / 0.4) : h < 0.75 ? lerp(o, r, (h - 0.4) / 0.35) : lerp(r, b, (h - 0.75) / 0.25);
}
// the fallen ones: browner, duller (a few days down)
float3 SnFallenCol(float h, float v)
{
    float3 c = h < 0.3 ? lerp(float3(0.55, 0.38, 0.08), float3(0.58, 0.24, 0.05), h / 0.3) :
               h < 0.65 ? lerp(float3(0.58, 0.24, 0.05), float3(0.40, 0.12, 0.05), (h - 0.3) / 0.35) :
                          lerp(float3(0.30, 0.18, 0.08), float3(0.20, 0.13, 0.07), (h - 0.65) / 0.35);
    return c * (0.75 + 0.4 * v);
}
// one layer of leaves in a grid of cells (q: in cells): a cell holds a leaf by its hash (< density), placed, turned,
// sized by more of it; its shape: pointed at both ends, a darker midrib. cov: how much of the pixel it covers (fw: the
// pixel's width in cells, for the edge); tl (dev.21): its normal's tilt (in the layer's cells' axes): cupped, the edges
// up, a little tilted as it lies
// dev.58m: the cells' hash an integer one (WetHash on whole cells: frac(c x 123.34) steps 0.34 a cell, nearly the same
// every third: the leaves in rows and a check, the user)
float4 SnCellHash(float2 c)
{
    int2 ci = (int2)c;
    uint h = RfHash((uint)ci.x * 0x8DA6B343U ^ RfHash((uint)ci.y * 0xD8163841U + 0x9E3779B9U));
    uint h2 = RfHash(h ^ 0x68E31DA4U), h3 = RfHash(h2 ^ 0xB5297A4DU);
    return float4(h >> 8, h2 >> 8, h3 >> 8, RfHash(h3 ^ 0x1B56C4E9U) >> 8) / 16777216.0;
}
float3 SnLeafLayer(float2 q, float D, float fw, out float cov, out float2 tl)
{
    float2 c = floor(q), f = frac(q) - 0.5;
    float4 hc = SnCellHash(c);
    float h0 = hc.x, h1 = hc.y, h2 = hc.z, h3 = hc.w;
    cov = 0; tl = 0;
    if (h0 >= D) return 0;
    float a = h1 * 6.2832;
    float2 ax = float2(cos(a), sin(a)), pr = float2(-ax.y, ax.x);
    float2 l = f - (frac(float2(h2, h3) * 7.13 + h1) - 0.5) * 0.45;   // (dev.58m: more off its cell's middle, apart from its size)
    l = float2(dot(l, ax), dot(l, pr));
    float len = 0.26 + 0.18 * h2;
    float u = l.x / len;
    float w = len * (0.36 + 0.14 * h3) * pow(saturate(1 - u * u), 0.75);
    float e = max(abs(l.y) - w, abs(u) - 1);
    cov = saturate(0.5 - e / max(fw, 1e-4));
    tl = -pr * clamp(l.y / max(w, 1e-3), -1, 1) * 0.45 + (float2(h2, h3) - 0.5) * 0.4;
    float3 col = SnFallenCol(frac(h1 * 3.7 + h2), h3);
    col *= 1 - 0.25 * saturate(1 - abs(l.y) / max(fw * 1.5, 0.012)) * step(abs(u), 0.9);   // the midrib
    col *= 0.85 + 0.15 * saturate(1 - abs(u));                                               // curled ends a little darker
    return col;
}
// dev.20: the trees' map at a place, at a mip (L: 2^L x 0.5 m texels): x the share of it under the trees' leaves, y
// their top there
float2 SnCanopy(float2 xz, float L)
{
    if (SN3.w < 0.5) return float2(0, -1e4);
    float2 uv = (xz - SN3.xy) * SN3.z;
    if (any(uv <= 0.01) || any(uv >= 0.99)) return float2(0, -1e4);
    float4 m = tSnCan.SampleLevel(sLin, uv, L);
    return float2(m.x, m.x > 1e-3 ? m.y / m.x - 1000 : -1e4);
}
// dev.21: the ground as last seen there (the trees' map's z, w: season.inc's ground splat): x the fallen leaves'
// density (before the car swept them), y the ground's height, z 1 if seen
float3 SnGround(float2 xz)
{
    if (SN3.w < 0.5) return 0;
    float2 uv = (xz - SN3.xy) * SN3.z;
    if (any(uv <= 0) || any(uv >= 1)) return 0;
    float4 m = tSnCan.Load(int3(uv * 512, 0));
    return m.w > 1 ? float3(m.z, m.w - 1000, 1) : 0;
}
// how near the trees a floor point is: 0 away .. 1 under one (~2 m round mostly, ~8 m a little); dev.22d: readier (a
// thin crown's share in its map is small: "no red under the trees", the user's debug view)
float SnNearTrees(float2 xz)
{
    return saturate(SnCanopy(xz, 2).x * 5) * 0.75 + saturate(SnCanopy(xz, 4).x * 6) * 0.25;
}
// the fallen leaves' density at a floor point (the share of cells holding one): drifts by the wind, many under the
// trees, few away from them (SN1.z of the drifts); dev.22b (the user: "few leaves right under the trees, a setting to
// make them many there"): under the trees x SDr[24].w (up to a carpet: the density is capped at 1)
// dev.22d (the user: "the trees' leaves always, everywhere in their radius, whatever the surface: a heap round the
// tree; apart from them fewer"): two parts, the larger kept: the trees' heap (any surface) and the scattered ones away
// from them (cut on roads: road, SN1.y)
float SnFallenD(float2 xz, float near, float road)
{
    float drift = WetNoise(xz / 9.0 + 21.3) * 0.6 + WetNoise(xz / 2.5 + 4.4) * 0.4;
    float clump = smoothstep(0.2, 0.75, drift);
    float away = SN1.z * clump * lerp(1, SN1.y, road);
    float heap = near * (0.5 + clump) * SDr[24].w;
    return SN1.x * max(away, heap);
}
// dev.21: the swept map: x when the car last went over a place (0: never), y the share lying there when it came
float2 SnSwept(float2 xz)
{
    if (SN5.w < 0.5) return float2(0, 1);
    float2 uv = (xz - SN5.xy) * SN5.z;
    if (any(uv <= 0) || any(uv >= 1)) return float2(0, 1);
    return tSnSwept.Load(int3(uv * 512, 0));
}
float SnBackAt(int2 q)
{
    if (any(q < 0) || any(q >= 512)) return 1;
    float x = tSnSwept.Load(int3(q, 0)).x;
    return x <= 0 ? 1 : saturate((SN4.x - x) / kSnRegrow);
}
// the share of the fallen leaves back where the car swept them (1: never swept), its texels blended (soft edges)
float SnBack(float2 xz)
{
    if (SN5.w < 0.5) return 1;
    float2 t = (xz - SN5.xy) * SN5.z * 512 - 0.5, f = frac(t);
    int2 b = (int2)floor(t);
    return lerp(lerp(SnBackAt(b), SnBackAt(b + int2(1, 0)), f.x), lerp(SnBackAt(b + int2(0, 1)), SnBackAt(b + int2(1, 1)), f.x), f.y);
}
// dev.23c: the snow's noise (the user: the drifts "very low quality, the pattern too visible and pixelated": WetNoise is
// a value noise with a float hash that breaks up at the city's coordinates, its slope taken by differences): a gradient
// noise on an integer hash, its slope exact (x: the value ~-0.7..0.7, yz: d/dx, d/dy)
float2 SnGrad(int2 c)
{
    uint h = (uint)c.x * 73856093U ^ (uint)c.y * 19349663U;
    h ^= h >> 13; h *= 0x5bd1e995U; h ^= h >> 15;
    float a = (h & 0xFFFFU) * (6.2832 / 65536.0);
    return float2(cos(a), sin(a));
}
float3 SnGNoise(float2 p)
{
    float2 fl = floor(p), f = p - fl;
    int2 i = (int2)fl;
    float2 u = f * f * f * (f * (f * 6 - 15) + 10), du = 30 * f * f * (f * (f - 2) + 1);
    float2 ga = SnGrad(i), gb = SnGrad(i + int2(1, 0)), gc = SnGrad(i + int2(0, 1)), gd = SnGrad(i + int2(1, 1));
    float va = dot(ga, f), vb = dot(gb, f - float2(1, 0)), vc = dot(gc, f - float2(0, 1)), vd = dot(gd, f - 1);
    float k = va - vb - vc + vd;
    float v = va + u.x * (vb - va) + u.y * (vc - va) + u.x * u.y * k;
    float2 d = ga + u.x * (gb - ga) + u.y * (gc - ga) + u.x * u.y * (ga - gb - gc + gd) + du * (u.yx * k + float2(vb, vc) - va);
    return float3(v, d);
}
// the drifts' height (x, ~-1..1) and its slope per metre (yz): 4 octaves (2.9, 1.25, 0.53, 0.23 m), each turned, the
// first two stretched along the wind (dir: the drift's way); an octave fades out when under ~6 pixels (fp: m a pixel)
float3 SnDriftH(float2 xz, float2 dir, float fp)
{
    float2 pr = float2(-dir.y, dir.x);
    float2 q = float2(dot(xz, dir), dot(xz, pr));   // (along, across the wind)
    float3 r = 0;
    const float sc[4] = { 0.35, 0.8, 1.9, 4.3 }, am[4] = { 1.0, 0.45, 0.2, 0.08 };
    [unroll] for (int k = 0; k < 4; ++k) {
        float ca = cos(k * 1.7), sa = sin(k * 1.7);
        float2 st = k < 2 ? float2(0.45, 1) : float2(1, 1);   // (stretched along the wind)
        float2 qq = float2(ca * q.x - sa * q.y, sa * q.x + ca * q.y) * st * sc[k] + k * 17.3;
        float3 n = SnGNoise(qq);
        float fade = saturate((1 / (sc[k] * max(fp, 1e-4)) - 6) / 6);
        // d/dq = R^T (d/dqq x st x sc)
        float2 dqq = n.yz * st * sc[k];
        float2 dq = float2(ca * dqq.x + sa * dqq.y, -sa * dqq.x + ca * dqq.y);
        r += float3(n.x, dq) * am[k] * fade;
    }
    float2 dxz = r.y * dir + r.z * pr;   // (back to x, z)
    return float3(r.x, dxz);
}
struct SnOut { float4 alb : SV_Target0; float2 cov : SV_Target1; float4 gl : SV_Target2; };
SnOut PS_Season(PSIn i)
{
    SnOut o;
    int2 p = int2(i.pos.xy);
    float4 A = tSnAlb.Load(int3(p, 0));
    o.alb = A; o.cov = 0; o.gl = 0;
    float z = tSnDepth.Load(int3(p, 0));
    float dd = z - i.t1.w;
    dd = abs(dd) < 1e-9 ? 1e-9 : dd;
    float3 rel = i.t1.xyz / dd;
    float3 gx = ddx(rel), gy = ddy(rel);   // (derivatives before any branch)
    float3 gn = cross(gy, gx);
    gn *= rsqrt(max(dot(gn, gn), 1e-20));
    if (dot(gn, rel) > 0) gn = -gn;
    float fp = max(length(gx), length(gy));   // a pixel's size there, m
    if (SN0.x < 0.5 || abs(z - i.t1.w) < 1e-9 || z >= 0.99999) return o;
    float3 world = rel + G[(int)SN1.w].xyz;
    float dist = length(rel);
    float3 alb = A.rgb * A.rgb;
    float s = Lum(A.rgb);
    float paint = saturate((Lum(tSnSpec.Load(int3(p, 0)).rgb) - 0.04) * 25);
    float car = max(paint, OnCar(world));
    // dev.58l: the cars' paint mask too (water.inc, t93: the game's paint draws; the traffic's paint is dull, under the
    // bright-specular bound, and its box could be missing: "leaves lying on the cars that are not mine", the user)
    { float mz = abs(tPaintMask.Load(int3(p, 0))); float dm = mz - i.t1.w;
      if (mz > 0 && abs(dm) > 1e-9 && abs(length(i.t1.xyz / dm) - length(i.t1.xyz / dd)) < length(i.t1.xyz / dd) * 0.01 + 0.03) car = 1; }
    float green = saturate((alb.g - max(alb.r, alb.b)) / max(alb.g, 1e-4) * 3);
    // the trees' leaves (dev.21: the leaves' depth is this pixel's: nothing drawn over them since)
    float lz = tSnLeaf.Load(int3(p, 0));
    float leaf = lz > 0 && abs(z - lz) <= max(1e-6, abs(z) * 2e-5) ? 1 : 0;
    float pave = lz < 0 && abs(z + lz) <= max(1e-6, abs(z) * 2e-5) ? 1 : 0;   // (dev.23e: the paving, by its textures)
    if (leaf > 0.5 && SN0.y > 0) {
        float nT = WetNoise(world.xz / 6.0 + 3.1);
        float nL = WetNoise(world.xz / 0.9 + world.y * 0.71 + 11.7);
        float turned = smoothstep(SN0.z * 0.85 - 0.05, SN0.z * 0.85 + 0.12, nT * 0.75 + nL * 0.25);
        float3 tc = SnTreeCol(frac(nT * 2.3 + nL * 0.35));
        float3 rc = min(tc * (Lum(alb) / Lum(tc)) * 1.5, tc * 1.1);
        alb = lerp(alb, rc, turned * green * saturate(SN0.y));
        // dev.22e: the debug view: is this leaf on the trees' map where it is? green yes, magenta no (the map's test)
        if (SN6.x > 0.5) alb = SnCanopy(world.xz, 0).x > 0.01 ? float3(0, 0.5, 0) : float3(0.6, 0, 0.6);
    }
    // the lawns: straw, brown, some green left in patches, blade to blade (dev.20: by the lawns' mask alone, the ground
    // and our blades: the game's lawns are grey-green, their green mostly the light's: the green test let them, and the
    // blades with them, through nearly as they were, "the grass did not change colour", the user)
    float2 gm = tSnGrass.Load(int3(p, 0));
    float lawn = abs(z - gm.y) <= max(1e-6, abs(z) * 2e-5) ? gm.x : 0;
    float lawnK = saturate((lawn - 0.02) * 3);
    if (lawnK > 0 && SN0.w > 0 && leaf < 0.5) {
        float n = WetNoise(world.xz / 4.0 + 7.7) * 0.7 + WetNoise(world.xz / 1.1 + 2.3) * 0.3;
        float bl = WetNoise(world.xz / 0.09 + 5.1) - 0.5;
        float3 straw = lerp(float3(0.42, 0.34, 0.14), float3(0.26, 0.18, 0.08), saturate(n * 1.4 - 0.2 + bl * 0.5));
        float3 dry = min(straw * (Lum(alb) / Lum(straw)) * 1.3, straw * 1.2);
        alb = lerp(alb, dry, lawnK * saturate(SN0.w * (0.55 + 0.75 * n) + bl * 0.35));
    }
    // fallen leaves on the floors (dev.20: under the trees and round them, a third layer there: nearly a carpet)
    float up = saturate((gn.y - 0.85) * 8);
    // dev.22: none on a river's or a pond's bed (the user: "leaves lying on the water"): the water as last frame saw it
    // here (water.inc's target, season.inc binds it; none: 0), this point at its distance or behind it
    float4 Wm = tWater.Load(int3(p, 0));
    bool underW = Wm.w > 0.01 && dist > Wm.w * 0.97 - 0.2;
    // dev.21: the road by its grey (little colour) and its darkness (the light asphalt was above the old bound: the
    // leaves lay on it as on a lawn, "on the roads near the trees too", the user); the trees' many there much less
    // (dev.23: before the leaves: the snow's too)
    float mx = max(alb.r, max(alb.g, alb.b)), sat = (mx - min(alb.r, min(alb.g, alb.b))) / max(mx, 1e-3);
    float road = (1 - smoothstep(0.40, 0.52, s)) * (1 - smoothstep(0.15, 0.32, sat)) * (1 - lawnK) * saturate(1 - green * 2) * (1 - pave);
    if (SN1.x > 0 && up > 0 && leaf < 0.5 && car < 0.5 && dist < SN6.y && !underW) {   // (dev.22g: the range a setting, was 150 m)
        // (dev.22d: the trees' heap on any surface, SnFallenD)
        float near = SnNearTrees(world.xz);
        float D0 = SnFallenD(world.xz, near, road) * (1 + 0.6 * lawn) * up * (1 - car);
        D0 = saturate(D0 * 0.8) * saturate((SN6.y - dist) / (SN6.y * 0.2));   // (thinning out over the range's last fifth)
        float D = D0 * SnBack(world.xz);   // (swept up by the car: back slowly)
        const float cell = 0.16;
        float fw = fp / cell;
        float detail = 1 - smoothstep(0.12 * SN7.w, 0.4 * SN7.w, fw);   // far: a leaf under a few pixels: their average (dev.23e: how far, SN7.w)
        float3 col = alb;
        float cv = 0;
        float2 tl = 0;
        [branch] if (detail > 0 && D > 0) {
            float c0, c1, c2 = 0;
            float2 t0, t1, t2 = 0;
            float3 l2 = 0;
            [branch] if (D > 0.45) {
                float2 q2 = float2(dot(world.xz, float2(0.6, -0.8)), dot(world.xz, float2(0.8, 0.6))) / (cell * 0.87) + 0.71;
                l2 = SnLeafLayer(q2, (D - 0.45) * 1.6, fw / 0.87, c2, t2);
                t2 = float2(0.6 * t2.x + 0.8 * t2.y, -0.8 * t2.x + 0.6 * t2.y);   // (back to the world's axes)
            }
            float2 q1 = float2(dot(world.xz, float2(0.8, 0.6)), dot(world.xz, float2(-0.6, 0.8))) / (cell * 1.17) + 0.37;
            float3 l1 = SnLeafLayer(q1, D * 0.8, fw / 1.17, c1, t1);
            t1 = float2(0.8 * t1.x - 0.6 * t1.y, 0.6 * t1.x + 0.8 * t1.y);
            float3 l0 = SnLeafLayer(world.xz / cell, D, fw, c0, t0);
            col = lerp(lerp(lerp(col, l2, c2), l1, c1), l0, c0);
            tl = lerp(lerp(lerp(0, t2, c2), t1, c1), t0, c0);
            cv = 1 - (1 - c0) * (1 - c1) * (1 - c2);
            tl /= max(cv, 1e-3);
        }
        float ka = saturate(D * 0.55);
        float3 avg = lerp(alb, float3(0.40, 0.22, 0.07), ka);
        alb = lerp(avg, col, detail);
        float cover = lerp(ka, cv, detail);
        o.cov = float2(cover, (D0 * 254 + 1) / 255);   // (y: the density before the sweep, 1/255 up: seen)
        // the normal buffer (blended, season.inc: x cover + its own x (1 - cover)): the leaves' own normal, the gloss code
        // toward a leaf's (the blend factor)
        float3 nl = normalize(gn + float3(tl.x, 0, tl.y) * detail);
        o.gl = float4(nl * 0.5 + 0.5, 1) * cover;
        // dev.22c: the debug view: red how near the trees (their map), green the density; dev.22e: blue the ground seen
        // on the map here (the leaves thrown up need it)
        if (SN6.x > 0.5) alb = float3(near, D0, SnGround(world.xz).z) * 0.6;
    }
    // dev.23: winter. The trees' leaves dead and brown, snow on what of them faces up; snow on the floors and slopes
    // (drifts, less on roads: SN7.x; less under the crowns; none under a roof or a bridge: the rain map; none on cars or
    // under water), packed and grey where the player's car went (the swept map: back over 120 s); its normal smooth and up
    if (SN6.z > 0.5 && !underW && car < 0.5) {
        float open = RainOpen(world);
        float nsn = WetNoise(world.xz / 3.0 + 13.1) * 0.6 + WetNoise(world.xz / 0.7 + 3.3) * 0.4;
        if (leaf > 0.5) {
            float3 dead = float3(0.17, 0.11, 0.06) * (0.7 + 0.6 * nsn);
            alb = lerp(alb, min(dead, alb * 1.5 + 0.02), 0.85);
            float sT = SN7.y * open * saturate(gn.y * 1.6 + 0.3) * smoothstep(0.25, 0.6, nsn * 0.7 + gn.y * 0.4);
            alb = lerp(alb, float3(0.78, 0.80, 0.84), saturate(sT));
        } else {
            // dev.23b (the user: "rough squares instead of neat edges", the paving's dark bricks bare, "can it be real
            // drifts"):
            // the edges (the rain map's 0.5 m texels under a roof, the road's) broken by a fine noise; drifts: a height
            // of noise (~2 m and ~0.5 m), deeper where more lies, its slope tilting the normal (lit mounds), a little
            // brighter on their tops
            // (dev.23e: the road this pixel's own: the taps round it copied the markings and the car ±off px, "all tripled";
            // the paving by its textures instead, pave)
            float rs = road;
            const float2 wd = float2(0.8, 0.6);   // (dev.23d: fixed: the drift's way turns, the drifts crawled with it)
            float3 dh = SnDriftH(world.xz, wd, fp);
            float nf = SnGNoise(world.xz / 0.35 + 7.9).x * saturate((0.35 / max(fp, 1e-4) - 6) / 6) + 0.5;   // (fine, faded far)
            float openN = saturate((open - 0.5) * 2.5 + (nf - 0.5) * 1.2 + 0.5);
            float upS = saturate((gn.y - 0.55) * 4);
            float S = SN6.w * lerp(1, SN7.x, rs) * (1 + 0.4 * lawnK) * upS * openN * (1 - 0.45 * SnNearTrees(world.xz));
            float nsn2 = saturate(SnGNoise(world.xz / 3.0 + 13.1).x * 0.8 + 0.5);   // (dev.23c: smooth, not WetNoise)
            S = saturate(S * (0.55 + 0.9 * nsn2 + 0.35 * dh.x) + (nf - 0.5) * 0.2);
            S = smoothstep(0.05, 0.6, S);
            float back = SnBack(world.xz);   // (the car's ruts)
            float3 snowC = float3(0.82, 0.84, 0.88) * (0.95 + 0.05 * nsn2);
            float3 slush = float3(0.38, 0.38, 0.40);
            snowC = lerp(snowC, slush, saturate((1 - back) * 0.75 + rs * 0.25));
            S *= lerp(0.5, 1, back);
            // drifts (dev.23c): SnDriftH's height x deep (~0.25 m at most), its exact slope tilting the normal; hollows a
            // little darker, crests a little brighter
            float deep = S * S * (1 - rs * 0.7) * back;
            float2 grad = dh.yz * 0.25 * deep;
            snowC *= 1 + 0.06 * dh.x * deep;
            alb = lerp(alb, snowC, S);
            o.cov.x = max(o.cov.x, S);
            float3 nU = normalize(normalize(gn + float3(0, 1.5, 0)) - float3(grad.x, 0, grad.y));
            o.gl = o.gl * (1 - S) + float4(nU * 0.5 + 0.5, 1) * S;
        }
    }
    o.alb = float4(sqrt(saturate(alb)), A.a);
    return o;
}

// dev.20: the leaves in the air (season.inc's SeasonAirDraw, after the rain in the air pass; blended dest x (1 - a) + c).
// dev.21 (the user: "they just go back and forth too often, no feeling of a real wind"; "they fly out from under the car
// even where there are none"): the wind a field (SnWind): gusts that pass with it, swirls ~10 m across: leaves near each
// other drift together; a falling leaf's way summed over it (6 steps). Three kinds:
// - falling from the trees: SN4.w slots in a 70 m box round the camera (fixed in the world, wrapped), each now and then
//   a leaf leaving a tree (more of them in a gust), falling at 0.7 .. 1.5 m/s, carried by the wind; some swing a little
//   as they fall (once in 1.3 .. 2.2 s, uneven), some tumble, the rest glide; gone on the ground;
// - picked up by the player's car: its records (SK, one each 0.1 s), 48 places a record in the strip it went over: the
//   leaf lying there (the same cell of the ground's first two layers, its colour, size and turn), if one lay there (the
//   density last seen there x the share the swept map says lay there when the car came); drawn along in its wake, up,
//   out to the sides, slowed by the air, then falling with the wind; gone when back on the ground;
// - whirls: kSnWhirls slots in an 80 m box, now and then a whirl where leaves lie: its leaves caught one after another,
//   carried round and up (to ~2.5 m), the whirl going with the wind, then let go: flung out, settling.
// dev.22 (the user: "they don't fly, they rush about; just let them fly smoothly one way, now and then turning
// smoothly"): the wind field and its 6 steps gone (the steps moved with the leaf's age: its way redone each frame); all
// carried by one drift (SnDrift: the CPU's, the game's wind's way turning slowly), each leaf at its own share of it; no
// swinging; turning slower
// Lit as a leaf: the sky from above, the sun through it (either side), less under a crown or a roof (the rain map's top)
struct LeafV { float4 pos : SV_Position; float4 a : TEXCOORD0; float4 b : TEXCOORD1; float4 c : TEXCOORD2; float3 w : TEXCOORD3; };
// a: along, across (-1..1), cover, distance | b: its colour (albedo) | c: its normal | w: its place
// dev.22: the drift (m, x z) at a time (SN4.x's clock), relative to the newest step: the way the air carried a leaf
// between two times is SnDrift(t1) - SnDrift(t0); the same for every leaf and every frame (the CPU sums it once)
float2 SnDriftS(uint j) { float4 v = SDr[j >> 1]; return (j & 1) ? v.zw : v.xy; }
float2 SnDrift(float ta)
{
    float tK = SDr[24].z;
    if (ta >= tK) return SDr[24].xy * (ta - tK);
    float j = clamp((ta - tK) / 0.5 + 47, 0, 47);
    uint i = min((uint)j, 46U);
    return lerp(SnDriftS(i), SnDriftS(i + 1), j - i);
}
float2 SnDriftV(float ta) { return (SnDrift(ta + 0.25) - SnDrift(ta - 0.25)) * 2; }
// a leaf of the ground's layer L (0, 1) in the cell at a place: its middle, its direction (x z), half length, width
// share, colour; false: none in that cell at this density
bool SnGroundLeaf(uint L, float2 xz, float D, out float2 mid, out float2 dir, out float hl, out float wr, out float3 col)
{
    const float cell = 0.16;
    float sc = L ? cell * 1.17 : cell;
    float2 q = L ? float2(dot(xz, float2(0.8, 0.6)), dot(xz, float2(-0.6, 0.8))) / sc + 0.37 : xz / sc;
    float2 c = floor(q);
    float h0 = WetHash(c), h1 = WetHash(c + 17.31), h2 = WetHash(c + 41.07), h3 = WetHash(c + 5.73);
    float2 m = (c + 0.5 + (float2(h2, h3) - 0.5) * 0.35 - (L ? 0.37 : 0)) * sc;
    float a = h1 * 6.2832;
    float2 d = float2(cos(a), sin(a));
    mid = L ? float2(0.8 * m.x - 0.6 * m.y, 0.6 * m.x + 0.8 * m.y) : m;
    dir = L ? float2(0.8 * d.x - 0.6 * d.y, 0.6 * d.x + 0.8 * d.y) : d;
    hl = (0.30 + 0.14 * h2) * sc;
    wr = (0.36 + 0.14 * h3) / 0.52;
    col = SnFallenCol(frac(h1 * 3.7 + h2), h3);
    return h0 < (L ? D * 0.8 : D);
}
LeafV VS_Leaf(uint vid : SV_VertexID, uint inst : SV_InstanceID)
{
    LeafV r;
    r.pos = float4(0, 0, -1, 1); r.a = 0; r.b = 0; r.c = 0; r.w = 0;
    float3 cam = tCamNow.Load(int3(3, 0, 0)).xyz;
    float t = SN4.x;
    float3 p, col;
    float age, a = 1, hl = lerp(0.035, 0.055, RfRnd(inst, 40)), wr = 1, yaw0 = -1;
    uint seed, kind;
    uint nK = (uint)SN4.y * kSnKickPer;
    if (inst < (uint)SN4.w) {
        kind = 0;
        if (SN6.z > 0.5) {
            // dev.23: snowflakes, in a 36 m box round the camera, from 10 m above it, falling 0.6 .. 1.3 m/s, carried by
            // the drift, swaying a little and slowly; gone on the ground
            if (RfRnd(inst, 21) >= SN7.z / 3) return r;
            float vs = lerp(0.6, 1.3, RfRnd(inst, 22));
            float Ts = 16 / vs;
            float phs = t / Ts + RfRnd(inst, 23), us = frac(phs);
            seed = inst * 7919U + (uint)floor(phs) * 104729U;
            float2 los = cam.xz - 18;
            float2 q0 = float2(RfRnd(seed, 1), RfRnd(seed, 2)) * 36;
            q0 = los + (q0 - los) - 36 * floor((q0 - los) / 36);
            age = us * Ts;
            float2 xs = q0 + (SnDrift(t) - SnDrift(t - age)) * lerp(0.8, 1.2, RfRnd(seed, 3))
                      + float2(sin(age * 0.9 + RfRnd(seed, 4) * 6.2832), cos(age * 0.7 + RfRnd(seed, 5) * 6.2832)) * 0.2;
            p = float3(xs.x, cam.y + 10 - vs * age, xs.y);
            a = saturate(us * 20) * saturate((1 - us) * 20);
            float3 gs = SnGround(p.xz);
            if (gs.z > 0.5) { a *= saturate((p.y - gs.y) / 0.05); p.y = max(p.y, gs.y); }
            float3 V0 = normalize(p - cam), Rt = normalize(cross(float3(0, 1, 0), V0) + float3(1e-4, 0, 0)), Up = cross(V0, Rt);
            float hs = lerp(0.006, 0.013, RfRnd(seed, 6)), ds;
            float4 cs = RfClip(p, ds);
            if (cs.w < 0.3 || a <= 0.01) return r;
            float scs = max(1, 1.5 / max(hs / (ds * RfPixAngle()), 1e-3));
            float2 cq = float2((vid & 1) ? 1 : -1, (vid & 2) ? 1 : -1);
            float dws;
            r.pos = RfClip(p + (Rt * cq.x + Up * cq.y) * hs * scs, dws);
            r.a = float4(cq, a / (scs * scs), ds);
            r.b = float4(0.9, 0.92, 0.95, 1);   // (w: a snowflake)
            r.c = float4(-V0, 0);
            r.w = p;
            return r;
        }
        if (RfRnd(inst, 21) >= SN2.z * 0.25) return r;   // (dev.23: twice the slots: a quarter)
        float vf = lerp(0.7, 1.5, RfRnd(inst, 22));
        float T = 14 / vf;
        float ph = t / T + RfRnd(inst, 23), u = frac(ph);
        seed = inst * 7919U + (uint)floor(ph) * 104729U;
        float2 lo = cam.xz - 35;
        float2 p0 = float2(RfRnd(seed, 1), RfRnd(seed, 2)) * 70;
        p0 = lo + (p0 - lo) - 70 * floor((p0 - lo) / 70);   // (wrapped into the box round the camera)
        float2 cn = SnCanopy(p0, 1);
        age = u * T;
        // more leaves let go now and then (they come in groups: a slow noise over the place and the time they let go);
        // dev.22d: only from the trees (the user: "the leaves just appear in the air, none from the trees": 3% of them
        // were let go anywhere), from anywhere in the crown down to ~half way to the ground (inside it hidden by its
        // leaves: they come out of it)
        if (cn.x <= 1e-3) return r;
        float gu = saturate(WetNoise(p0 / 35 + float2((t - age) * 0.11, 3.7)) * 1.3 - 0.15);
        if (RfRnd(seed, 3) >= saturate(cn.x * 6) * (0.35 + 1.3 * gu)) return r;
        float3 g0 = SnGround(p0);
        float gy0 = g0.z > 0.5 ? g0.y : cn.y - 6;
        float top = cn.y - 0.2 - max(cn.y - gy0 - 0.5, 0) * 0.55 * RfRnd(seed, 4);
        // carried by the drift since it let go (its own share of it)
        float2 x = p0 + (SnDrift(t) - SnDrift(t - age)) * lerp(0.75, 1.15, RfRnd(seed, 5));
        p = float3(x.x, top - vf * age, x.y);
        a = saturate(u * 30) * saturate((1 - u) * 30);
        float3 gd = SnGround(p.xz);   // (on the ground: gone)
        if (gd.z > 0.5) { a *= saturate((p.y - gd.y) / 0.15); p.y = max(p.y, gd.y + 0.01); }
        col = SnTreeCol(RfRnd(seed, 11)) * (0.75 + 0.35 * RfRnd(seed, 12));
    } else if (inst < (uint)SN4.w + nK) {
        kind = 1;
        uint k = inst - (uint)SN4.w, rc = k / kSnKickPer, j = k % kSnKickPer;
        if (SN2.w <= 0) return r;
        float4 A = SK[rc * 2], B = SK[rc * 2 + 1];
        if (B.w < 0.5 || A.w < 2.5) return r;
        seed = (uint)B.w * 128U + j;
        age = B.z;
        float tr = t - age;
        float2 fd = B.xy / max(A.w, 0.1), sd = float2(-fd.y, fd.x);
        float side = RfRnd(seed, 1) * 2 - 1;
        float hw = 1.15 + A.w * 0.012;   // (the car's half width, the air beside it: as the swept map's)
        float2 s0 = A.xz - B.xy * 0.1 * RfRnd(seed, 2) + sd * side * hw;
        // the leaf lying there (the ground's first two layers: the same cell, the same leaf), if one lay there when the
        // car came: the density last seen x the share the swept map says
        float3 gd = SnGround(s0);
        float2 sw = SnSwept(s0);
        if (gd.z < 0.5 || sw.x < tr - 0.3) return r;
        float2 mid, dir;
        if (!SnGroundLeaf(j & 1, s0, gd.x * sw.y * saturate(SN2.w), mid, dir, hl, wr, col)) return r;
        yaw0 = atan2(dir.y, dir.x);
        float kk = saturate((A.w - 2.5) / 20);   // (how hard)
        float3 v0 = float3(B.x, 0, B.y) * lerp(0.25, 0.75, RfRnd(seed, 4))                       // drawn along in its wake
                  + float3(sd.x, 0, sd.y) * side * lerp(0.4, 2.2, RfRnd(seed, 5)) * kk          // out to the sides
                  + float3(0, lerp(1.2, 4.0, RfRnd(seed, 6)) * (0.35 + 0.65 * kk), 0);          // up
        float2 w = SnDriftV(tr);
        float3 vt = float3(w.x, -lerp(0.7, 1.3, RfRnd(seed, 7)), w.y);   // (at last: falling, carried)
        float tau = lerp(0.35, 0.8, RfRnd(seed, 8));
        float gy = A.y + 0.02;
        p = float3(mid.x, gy, mid.y) + float3(0, vt.y, 0) * age + (v0 - vt) * tau * (1 - exp(-age / tau));
        p.xz += SnDrift(t) - SnDrift(tr);
        a = saturate(1 - (gy - p.y) / 0.25) * saturate((3.9 - age) * 3);   // (back down: gone)
        p.y = max(p.y, gy);
    } else {
        kind = 2;
        uint k = inst - (uint)SN4.w - nK, wi = k / kSnWhirlN, j = k % kSnWhirlN;
        if (wi >= kSnWhirls || SN4.z <= 0) return r;
        float P = lerp(10, 17, RfRnd(wi, 31));
        float ph = t / P + RfRnd(wi, 32), tau = frac(ph) * P;
        uint ws = wi * 7919U + (uint)floor(ph) * 104729U + 77U;
        if (RfRnd(ws, 1) >= 0.4 * SN4.z) return r;   // (not this time)
        float L = lerp(4.5, 8, RfRnd(ws, 2));
        float2 lo = cam.xz - 40;
        float2 c0 = float2(RfRnd(ws, 3), RfRnd(ws, 4)) * 80;
        c0 = lo + (c0 - lo) - 80 * floor((c0 - lo) / 80);
        float3 gd = SnGround(c0);
        if (gd.z < 0.5 || gd.x < 0.12) return r;   // (where leaves lie)
        seed = ws * 131U + j;
        if (RfRnd(seed, 20) >= saturate(gd.x * 1.6)) return r;
        float2 cc = c0 + (SnDrift(t) - SnDrift(t - tau)) * 0.5 + float2(sin(tau * 0.7 + wi), cos(tau * 0.55 + wi * 2.1)) * 0.5;
        float st = RfRnd(seed, 1) * 1.8;   // (caught)
        float r0 = lerp(0.4, 2.2, sqrt(RfRnd(seed, 2)));
        float th0 = RfRnd(seed, 3) * 6.2832, H = lerp(0.3, 2.6, RfRnd(seed, 4) * RfRnd(seed, 4)) * lerp(0.7, 1.2, RfRnd(ws, 5));
        float om = lerp(2.2, 4.5, RfRnd(seed, 5)) * (RfRnd(ws, 6) < 0.5 ? 1 : -1);
        float cin = smoothstep(st, st + 1.2, tau);
        float off = smoothstep(L - 1.5 + RfRnd(seed, 6), L + 1.0 + RfRnd(seed, 7) * 1.5, tau);   // (let go)
        float lift = cin * (1 - off);
        float hgt = H * lift * (0.8 + 0.2 * sin(tau * 1.7 + th0));
        float rr = r0 * lerp(1, 0.55, cin) + hgt * 0.35 + off * lerp(0.5, 2.0, RfRnd(seed, 8));
        float th = th0 + om * (max(tau - st, 0) - 0.5 * max(tau - L + 1, 0));
        p = float3(cc.x + rr * cos(th), gd.y + 0.02 + hgt, cc.y + rr * sin(th));
        a = saturate(lift * 3);
        age = tau;
        hl = lerp(0.045, 0.065, RfRnd(seed, 9));
        col = SnFallenCol(RfRnd(seed, 11), RfRnd(seed, 12));
    }
    // its turning: round the up axis (slowly), round its length: swinging, tumbling over (some), or a slow rock
    float yaw = (yaw0 > -0.5 ? yaw0 : RfRnd(seed, 13) * 6.2832) + lerp(-0.8, 0.8, RfRnd(seed, 14)) * age * (kind == 1 ? 2.5 : kind == 0 ? 0.5 : 1);
    float rk = RfRnd(seed, 15);
    float roll = rk < (kind == 0 ? 0.2 : 0.55) ? (kind == 0 ? lerp(1.5, 3.5, RfRnd(seed, 16)) : lerp(2.5, 6.0, RfRnd(seed, 16))) * age * (kind == 1 ? saturate(age * 3) : 1)
                                                : (kind == 0 ? 0.35 : 0.5) * sin((kind == 0 ? lerp(0.8, 1.6, RfRnd(seed, 17)) : lerp(1.0, 2.2, RfRnd(seed, 17))) * age + RfRnd(seed, 18) * 6.2832);
    float3 U = float3(cos(yaw), 0, sin(yaw)), V = float3(-U.z, 0, U.x) * cos(roll) + float3(0, sin(roll), 0);
    float d;
    float4 cc4 = RfClip(p, d);
    if (cc4.w < 0.3 || a <= 0.01) return r;
    r.b.w = 0;
    // no smaller than ~1.5 pixels (then fainter: its colour spread over them)
    float sc = max(1, 1.5 / max(hl / (d * RfPixAngle()), 1e-3));
    float2 c = float2((vid & 1) ? 1 : -1, (vid & 2) ? 1 : -1);
    float dw;
    r.pos = RfClip(p + (U * c.x * hl + V * c.y * hl * 0.55 * wr) * sc, dw);
    r.a = float4(c, a / (sc * sc), d);
    r.b = float4(col, 0);
    r.c = float4(cross(U, V), 0);
    r.w = p;
    return r;
}
// dev.22e: the sun's shadow at a leaf in the air (the user: "the moving leaves are not shaded: too bright in the
// shadows"): our cascades (season.inc binds them; none: lit), one tap, the first that holds it
float LeafSunVis(float3 w)
{
    [loop] for (int q = 0; q < 4; ++q) {
        if (q >= (int)SP2.w) break;
        float3 c = SsCoord(q, w);
        if (max(abs(c.x), abs(c.y)) < 0.97) return SsCmp(q, c.xy * float2(0.5, -0.5) + 0.5, c.z - SC[q].z * 0.15);
    }
    return 1;
}
float4 PS_Leaf(LeafV i) : SV_Target0
{
    float2 q = i.a.xy;
    if (i.b.w > 0.5) {   // dev.23: a snowflake: a soft round dot, lit by the sky and the sun (its shadow)
        float cs = saturate((1 - dot(q, q)) * 2) * i.a.z * saturate((RfSceneDist(i.pos.xy) - i.a.w) / 0.1);
        if (cs < 0.01) discard;
        float3 Lds = SunLd(), Lcs = SunLc();
        float tops;
        float shs = (RfTop(i.w.xz, tops) ? (i.w.y < tops - 0.4 ? 0.35 : 1.0) : 0.7) * LeafSunVis(i.w);
        float3 Ls = PanoSky(float3(0, 1, 0), 0.2) * P2.x + Lcs * P2.y * 0.5 * shs * 0.318310;
        return float4(i.b.rgb * Ls * cs, cs);
    }
    float e = abs(q.y) - 0.95 * pow(saturate(1 - q.x * q.x), 0.7);   // its outline: pointed at both ends
    float cov = saturate(0.5 - e / max(fwidth(q.y) * 1.5, 1e-3)) * i.a.z;
    cov *= saturate((RfSceneDist(i.pos.xy) - i.a.w) / 0.15);         // behind the scene: hidden
    if (cov < 0.01) discard;
    float3 n = normalize(i.c.xyz + 1e-6);
    float3 Ld = SunLd(), Lc = SunLc();
    float top;
    float sh = (RfTop(i.w.xz, top) ? (i.w.y < top - 0.4 ? 0.35 : 1.0) : 0.7) * LeafSunVis(i.w);
    float3 amb = PanoSky(float3(0, 1, 0), 0.2) * 0.8 + PanoSky(float3(-Ld.x, 0.2, -Ld.z), 0.2) * 0.2;
    float3 L = amb * P2.x + Lc * P2.y * (0.3 + 0.7 * abs(dot(n, -Ld))) * sh * 0.318310;
    float3 c = i.b.rgb * L * (1 - 0.18 * saturate(1 - abs(q.y) / 0.1));   // (a darker midrib)
    return float4(c * cov, cov);
}

// ---------------------------------------------------------------- dev.37: tail-light trails (trail.inc)
// dev.39: the light's own shape drawn out: each light a ribbon flat across (its width) and one upright (its height),
// in the world (the car's axes at that moment), so it is a wide, thin band as a slit-like tail light leaves it. Per
// point (TrP, 4 each, newest first): the left light (w: strength, faded by age), the right, half its width across,
// half its height up. An instance: one segment of one ribbon; seen edge-on it is kept a pixel or two wide (fainter).
// Added to the scene: red, a hotter core; hidden behind what stands in front.
cbuffer TrailCB : register(b9) { float4 TrH; float4 TrP[1024]; }   // TrH: points, lights a side (1, 2), brightness, a pair's gap (m)
struct TrailV { float4 pos : SV_Position; float4 a : TEXCOORD0; };
TrailV VS_Trail(uint vid : SV_VertexID, uint inst : SV_InstanceID)
{
    TrailV o;
    o.pos = float4(0, 0, -1, 1); o.a = 0;
    int n = (int)TrH.x;
    // dev.48 (debug, scripts\NewLook_debug.ini [Debug] Trail=1): lights a side + 10; the streaks solid magenta, not
    // hidden, not faded; one more instance: a green square at the top middle of the screen (does our draw reach it?)
    bool dbg = TrH.y > 5.5;
    float per = dbg ? TrH.y - 10 : TrH.y;
    if (dbg && inst == 8 * 255) {
        float2 cq = float2((vid & 2) ? 0.08 : -0.08, (vid & 1) ? 0.62 : 0.78);
        o.pos = float4(cq, 0.5, 1);
        o.a = float4(9, 1, 0, 1);
        return o;
    }
    int rib = inst / 255;                 // (light 0..3: left, left 2nd, right, right 2nd) x 2 + upright
    int i = (int)inst - rib * 255;
    if (i >= n - 1) return o;
    int li = rib >> 1, up = rib & 1, lr = li >> 1, sub = li & 1;
    bool pair = per > 1.5;
    if (sub == 1 && !pair) return o;
    bool head = (vid & 1) == 0;
    int j = head ? i : i + 1;
    int jo = head ? i + 1 : i;
    float4 q = TrP[j * 4 + lr], qo = TrP[jo * 4 + lr];
    float3 e = up ? TrP[j * 4 + 3].xyz : TrP[j * 4 + 2].xyz, eo = up ? TrP[jo * 4 + 3].xyz : TrP[jo * 4 + 2].xyz;
    if (q.w < 0.002 && qo.w < 0.002) return o;
    if (pair) {   // (dev.41: two lights a side: each half the gap off the pair's middle, across the car)
        float g = (sub ? 0.5 : -0.5) * TrH.w;
        float3 ax = TrP[j * 4 + 2].xyz, axo = TrP[jo * 4 + 2].xyz;
        q.xyz += normalize(ax + 1e-6) * g; qo.xyz += normalize(axo + 1e-6) * g;
    }
    float s = (vid & 2) ? 1 : -1;
    float d, dm, dp, dd0;
    // dev.40: a segment through the camera's near plane cut there (it was dropped whole: streaks cut off before the eye)
    const float kNear = 0.35;
    float w = RfClip(q.xyz, d).w, wo = RfClip(qo.xyz, dd0).w;
    if (w < kNear && wo < kNear) return o;
    if (w < kNear) { float t = (kNear - w) / (wo - w); q = lerp(q, qo, t); e = lerp(e, eo, t); }
    float4 c = RfClip(q.xyz, d), cm = RfClip(q.xyz - e, dm), cp = RfClip(q.xyz + e, dp);
    if (c.w < 0.05 || cm.w < 0.05 || cp.w < 0.05) return o;
    // its half span on screen (pixels); edge-on: a pixel across the streak's own direction instead, fainter
    float2 hs = (cp.xy / cp.w - cm.xy / cm.w) * Size.xy * 0.25;
    float hl = length(hs);
    float k = 1;
    if (hl < 1.0) {
        float dd;
        float4 co = RfClip(qo.xyz, dd);
        float2 sp = (co.xy / max(co.w, 1e-4) - c.xy / c.w) * Size.xy;
        float2 dir = length(sp) > 1e-3 ? normalize(sp) : float2(1, 0);
        k = saturate(hl);
        hs = float2(-dir.y, dir.x);
    }
    if (dbg && length(hs) < 4) { hs = normalize(hs + 1e-6) * 4; k = 1; }
    o.pos = c + float4(hs * s / (Size.xy * 0.5) * c.w, 0, 0);
    o.a = float4(s, q.w * k, dbg ? -1 : d, up ? 0.6 : 1.0);
    return o;
}
float4 PS_Trail(TrailV i) : SV_Target0
{
    if (i.a.x > 5) return float4(0, 40, 0, 0);    // (dev.48 debug: the green square)
    if (i.a.z < 0) return float4(40, 0, 40, 0);   // (dev.48 debug: the streaks, solid magenta)
    float x = abs(i.a.x);
    float a = i.a.y * i.a.w * (1 - smoothstep(0.55, 1.0, x));       // the light's edges: soft
    a *= saturate((RfSceneDist(i.pos.xy) - i.a.z + 0.5) / 0.4);   // behind the scene: hidden (the car's own body: not)
    if (a < 0.001) discard;
    float core = (1 - smoothstep(0.0, 0.5, x)) * saturate(i.a.y * 1.5);
    float3 col = lerp(float3(1.0, 0.035, 0.012), float3(1.0, 0.3, 0.18), core);
    return float4(col * a * TrH.z * 0.6, 0);
}

// ---------------------------------------------------------------- dev.54: tyre smoke (smoke.inc)
// A puff: a quad facing the eye (its radius each way); its density a noise of its own (seed, age), a ball's light from our
// sun, the sky and the scene round it; soft against the scene behind it and near the eye.
cbuffer SmokeCB : register(b10) { float4 SmH; float4 SmP[2000]; }   // SmH: puffs, brightness, height / width; a puff: (place, radius), (alpha, seed, age / life, -)
struct SmokeV { float4 pos : SV_Position; float4 a : TEXCOORD0; float4 b : TEXCOORD1; float3 r : TEXCOORD2; float3 u : TEXCOORD3; float3 e : TEXCOORD4; float3 w : TEXCOORD5; float k : TEXCOORD6; };
SmokeV VS_Smoke(uint vid : SV_VertexID, uint inst : SV_InstanceID)
{
    SmokeV o;
    o.pos = float4(0, 0, -1, 1); o.a = 0; o.b = 0; o.r = 0; o.u = 0; o.e = 0; o.w = 0; o.k = 1;
    if (inst >= (uint)SmH.x) return o;
    float4 P = SmP[inst * 2], Q = SmP[inst * 2 + 1];
    float3 B = tCamNow.Load(int3(1, 0, 0)).xyz, C = tCamNow.Load(int3(2, 0, 0)).xyz;
    float3 cam = tCamNow.Load(int3(3, 0, 0)).xyz;
    float3 R = normalize(B + 1e-9), U = -normalize(C + 1e-9) * SmH.z;   // (dev.55: flatter than wide: it lies along the ground)
    float2 cq = float2((vid & 2) ? 1 : -1, (vid & 1) ? 1 : -1);
    float d0, d;
    if (RfClip(P.xyz, d0).w < 0.3) return o;   // (at or behind the eye: left out)
    float4 c = RfClip(P.xyz + (R * cq.x + U * cq.y) * P.w, d);
    if (c.w < 0.05) return o;
    float ang = Q.y * 6.2832 + Q.z * 0.8;   // (its noise turned: puffs unlike)
    float2 nq = float2(cq.x * cos(ang) - cq.y * sin(ang), cq.x * sin(ang) + cq.y * cos(ang));
    o.pos = c;
    o.a = float4(cq, nq);
    o.b = float4(Q.x, Q.y, Q.z, P.w);
    o.r = R * max(d0, 0.01);   // (its length: the eye's distance to the puff's middle)
    o.u = U;
    o.e = normalize(cam - P.xyz);
    o.w = P.xyz + (R * cq.x + U * cq.y) * P.w;   // (dev.56: the point in the world)
    o.k = Q.w;   // (dev.57: full-size pixels to one of the target's: 2 at half size)
    return o;
}
float SmHash(float3 p) { p = frac(p * 0.3183099 + 0.1); p *= 17.0; return frac(p.x * p.y * p.z * (p.x + p.y + p.z)); }
float SmNoise(float3 x)
{
    float3 i = floor(x), f = frac(x);
    f = f * f * (3 - 2 * f);
    return lerp(lerp(lerp(SmHash(i), SmHash(i + float3(1, 0, 0)), f.x), lerp(SmHash(i + float3(0, 1, 0)), SmHash(i + float3(1, 1, 0)), f.x), f.y),
                lerp(lerp(SmHash(i + float3(0, 0, 1)), SmHash(i + float3(1, 0, 1)), f.x), lerp(SmHash(i + float3(0, 1, 1)), SmHash(i + float3(1, 1, 1)), f.x), f.y), f.z);
}
float4 PS_Smoke(SmokeV i) : SV_Target0
{
    float2 q = i.a.xy;
    float r2 = dot(q, q);
    if (r2 >= 1) discard;
    // (dev.56: its density mostly from one noise in the world, slowly drifting: puffs side by side show the same swirls,
    // one cloud, not balls (the user); a little of the puff's own; a soft fall-off, no rim)
    float3 wp = i.w * 0.55 + float3(SmH.w * 0.05, -SmH.w * 0.18, SmH.w * 0.07);
    float nw = SmNoise(wp) * 0.5 + SmNoise(wp * 2.07 + 3.3) * 0.3 + SmNoise(wp * 4.3 + 7.1) * 0.2;
    float3 np = float3(i.a.zw * 1.3 + i.b.y * 37.0, i.b.z * 1.2 + i.b.y * 11.0);
    float n = nw * 0.75 + SmNoise(np) * 0.25;
    float shape = 1 - r2;
    float dens = saturate(shape * shape * (0.2 + 1.8 * (n - 0.3)));
    float a = dens * i.b.x;
    float dist = length(i.r), rad = i.b.w;
    float z = sqrt(shape);
    // soft against the scene behind (its depth at the puff's front surface here), and near the eye
    a *= saturate((RfSceneDist(i.pos.xy * i.k) - (dist - rad * 0.4 * z)) / max(rad * 0.5, 0.05));
    a *= saturate((dist - 0.5) / 1.5);
    if (a < 0.002) discard;
    float3 R = i.r / max(dist, 1e-4);
    float3 nrm = normalize(R * q.x + i.u * q.y + i.e * z);
    // (dev.56: lit as the leaves in the air are (the same scale as the scene: it was far too bright by day, the user):
    // the sky by P2.x, our sun by P2.y / pi, in the shade of our sun's maps and under roofs and crowns; a little
    // brighter looking toward the sun (forward scatter); no light of the scene behind any more)
    float3 Ld = SunLd(), Lc = SunLc();
    float top;
    bool under = RfTop(i.w.xz, top) && i.w.y < top - 0.4;
    float sh = (under ? 0.35 : 1.0) * LeafSunVis(i.w);
    float wrap = saturate(dot(nrm, -Ld) * 0.5 + 0.5);
    float fwd = pow(saturate(dot(i.e, Ld)), 6) * 0.6;
    float3 amb = PanoSky(float3(0, 1, 0), 0.2) * P2.x * (0.75 + 0.25 * nrm.y) * (under ? 0.4 : 1.0);   // (dev.57: under a bridge or a roof: less sky)
    float3 sunL = Lc * P2.y * 0.318310 * sh * (wrap * 0.8 + fwd);
    float thick = lerp(0.55, 1.0, saturate(1.0 - dens * 1.3));   // (dense inside: darker)
    // (dev.57: a share of the light round it (the scene, blurred): the lamps at night (it was hard to see, the user))
    float3 bg = tRainBg.SampleLevel(sLin, i.pos.xy * i.k / Size.xy, 5).rgb;
    float3 col = 2.0 * SmH.y * (0.5 * (amb + sunL) + 0.3 * bg) * thick;
    return float4(col * a, a);
}

// dev.57: the smoke's half-size target over the scene (premultiplied): one triangle over the screen
float4 VS_SmokeUp(uint vid : SV_VertexID) : SV_Position
{
    float2 c = float2((vid << 1) & 2, vid & 2);
    return float4(c * float2(2, -2) + float2(-1, 1), 0, 1);
}
float4 PS_SmokeUp(float4 pos : SV_Position) : SV_Target0
{
    float4 s = tRainBg.SampleLevel(sLin, pos.xy / Size.xy, 0);
    if (s.a < 0.002) discard;
    return s;
}

// ---------------------------------------------------------------- dev.58: the nitro plate (plate.inc)
// dev.58i (the user): a thin neon tube by the car's side in one colour (the game's nitro cyan, hue / saturation set),
// a faint tight glow, no dot at its top; burning, its top burns like the game's own bar's front: a white-hot flare with
// a flat streak across, flickering, the last bit of the tube below it burning brighter, sparks rising off it and going
// out (a square of its own round the front). PlH: shown 0..1, amount 0..1, state (0, 1 burning, 2 punch), time; PlC:
// its foot, height; PlA: out from the car, width; PlB: up, brightness; PlD: -, hue turn (0..1), saturation, -.
cbuffer PlateCB : register(b11) { float4 PlH; float4 PlC; float4 PlA; float4 PlB; float4 PlD; }
static const float kPlSeg = 48;
float3 PlCurve(float s) { return PlC.xyz + PlB.xyz * (s * PlC.w) + PlA.xyz * (0.06 * PlC.w * sin(3.14159 * s) - 0.02 * PlC.w * s); }
struct PlateV { float4 pos : SV_Position; float4 a : TEXCOORD0; };
PlateV VS_Plate(uint vid : SV_VertexID, uint inst : SV_InstanceID)
{
    PlateV o;
    o.pos = float4(0, 0, -1, 1); o.a = 0;
    float3 cam = tCamNow.Load(int3(3, 0, 0)).xyz;
    float2 cq = float2((vid & 2) ? 1 : 0, (vid & 1) ? 1 : -1);
    float3 side = normalize(cross(PlCurve(1) - PlCurve(0), cam - PlCurve(0.5)) + 1e-9);   // (one for the whole tube)
    float3 w;
    if (inst < (uint)kPlSeg) {
        float s = (inst + cq.x) / kPlSeg * 1.04 - 0.02;
        w = PlCurve(s) + side * cq.y * PlA.w * 1.0;   // (twice its width: a tight glow)
        o.a = float4(s, cq.y, 0, 0);
    } else {   // round the front: a square facing the eye
        float3 B = tCamNow.Load(int3(1, 0, 0)).xyz, C = tCamNow.Load(int3(2, 0, 0)).xyz;
        float3 R = -normalize(B + 1e-9), U = -normalize(C + 1e-9);
        float2 c2 = float2(cq.x * 2 - 1, cq.y);
        w = PlCurve(saturate(PlH.y)) + (R * c2.x + U * c2.y) * 0.22 * max(PlC.w / 0.5, 0.4);
        o.a = float4(c2, 1, 0);
    }
    float dd;
    float4 c = RfClip(w, dd);
    if (c.w < 0.05) return o;
    o.pos = c;
    return o;
}
float PlHash(float n) { return frac(sin(n * 12.9898) * 43758.5453); }
// the colour: the game's nitro cyan turned round the hue, its saturation set (PlD.yz)
float3 PlTint()
{
    float3 c = float3(0.12, 0.85, 1.0);
    float an = PlD.y * 6.28318, ca = cos(an), sa = sin(an);
    float Y = dot(c, float3(0.299, 0.587, 0.114)), I = dot(c, float3(0.596, -0.274, -0.322)), Q = dot(c, float3(0.211, -0.523, 0.312));
    float I2 = (I * ca - Q * sa) * PlD.z, Q2 = (I * sa + Q * ca) * PlD.z;
    return max(float3(Y + 0.956 * I2 + 0.621 * Q2, Y - 0.272 * I2 - 0.647 * Q2, Y - 1.106 * I2 + 1.703 * Q2), 0);
}
float4 PS_Plate(PlateV i) : SV_Target0
{
    float vis = PlH.x, t = PlH.w, lv = saturate(PlH.y);
    bool burn = PlH.z > 0.5;
    float on = lv > 0.002 ? 1 : 0;
    float3 tint = PlTint(), white = float3(1, 1, 1);
    float3 col = 0; float a = 0;
    if (i.a.z > 0.5) {   // the front, burning: the flare, the streak across, rising sparks
        if (!burn || on < 0.5) discard;
        float2 p = i.a.xy;   // (-1..1; the front in the middle)
        float r = length(p);
        float fl = 0.8 + 0.2 * sin(t * 47) * sin(t * 31 + 1.3);
        col += lerp(tint, white, 0.7) * exp(-r * 14) * 0.9 * fl * saturate(1 - r);   // (dev.58j: smaller, weaker: too strong even at 0.2 brightness)          // (the hot heart)
        col += tint * exp(-r * 6) * 0.12 * fl * saturate(1 - r);                          // (its glow)
        col += lerp(tint, white, 0.5) * exp(-abs(p.y) * 80) * exp(-abs(p.x) * 4) * 0.4 * fl;   // (the flat streak across)
        // sparks (as dev.58e/g's): cells rising off the front, swaying out, flickering, going out
        float up = p.y * 14;                              // (in tube widths of a sort)
        if (up > -0.5) {
            // (dev.58k: 3 x faster, and each column at its own speed: they rose as one slow wave, the user)
            float gx = p.x * 7 + sin(up * 0.5 + t * 15) * 0.4;
            float csp = 33.0 * (0.65 + 0.7 * PlHash(floor(gx) * 7.77 + 1.1));
            float2 g = float2(gx, up * 0.45 - t * csp + PlHash(floor(gx) * 3.3) * 10);
            float2 gi = floor(g), gf = frac(g);
            float hh = PlHash(gi.x * 17.3 + gi.y * 3.7);
            float2 cp = float2(0.25 + 0.5 * PlHash(gi.x + gi.y * 9.1), 0.25 + 0.5 * hh);
            float sp = hh > 0.55 ? saturate(1 - length((gf - cp) * float2(1, 0.55)) * 4.5) : 0;
            float fade = saturate(1 - up / 13) * saturate(up * 2 + 1) * saturate(1 - abs(p.x) * 1.2);
            sp *= fade * (0.5 + 0.5 * sin(t * 75 + hh * 50));
            col += lerp(tint, white, 0.5 + 0.5 * saturate(1 - up / 5)) * sp * 2.0;
        }
        col *= vis * PlB.w;
        if (max(col.r, max(col.g, col.b)) < 0.002) discard;
        return float4(col, 0);   // (light only)
    }
    float s = i.a.x, xs = i.a.y * 2.0;                  // (across: its wall at +-1, the quad to +-2)
    float L = PlC.w / max(PlA.w, 1e-3);
    float yl = s * L, top = lv * L;
    float cy = clamp(yl, 0.5, max(top - 0.5, 0.5));
    float d = length(float2(xs, (yl - cy) * 2));        // (round ends)
    float aa = 0.18;
    float tube = saturate((1 - d) / aa + 0.5) * on * smoothstep(0.0, 0.15, s);
    // one colour, a little paler along its middle (the neon's line)
    float3 body = lerp(tint, lerp(tint, white, 0.55), exp(-xs * xs * 6));
    // burning: the last bit below the front burns brighter, flickering by a noise
    float below = top - yl;
    float hotB = burn ? exp(-max(below, 0) * 0.25) * (0.75 + 0.5 * SmNoise(float3(xs * 2, yl * 0.5 - t * 9, t * 3))) : 0;
    body = lerp(body, white, saturate(hotB * 0.7)) * (1 + hotB * 0.8) * (burn ? 1.1 : 1.0);
    col += body * tube;
    a = max(a, tube * 0.9);
    col += tint * exp(-max(d - 1, 0) * 5) * (d > 1 ? 1 : 0) * on * 0.15 * smoothstep(0.0, 0.15, s);   // (a faint tight glow)
    a = saturate(a) * vis;
    col *= vis * PlB.w;
    if (a < 0.002 && max(col.r, max(col.g, col.b)) < 0.002) discard;
    return float4(col, a);
}
// ---------------------------------------------------------------- dev.58l: the traffic's paths (trafficviz.inc)
// Lines in the world, a few pixels wide whatever the distance: each segment 3 float4 in tTvSeg (its ends, their
// alpha in w; its colour, its width in pixels at 1080 lines). Dimmed behind the scene, not hidden (a debug view).
Buffer<float4> tTvSeg : register(t97);
struct TvV { float4 pos : SV_Position; float4 a : TEXCOORD0; float4 b : TEXCOORD1; };
TvV VS_TrPath(uint vid : SV_VertexID, uint inst : SV_InstanceID)
{
    TvV o;
    o.pos = float4(0, 0, -1, 1); o.a = 0; o.b = 0;
    float4 A = tTvSeg.Load(inst * 3 + 1), B = tTvSeg.Load(inst * 3 + 2), C = tTvSeg.Load(inst * 3 + 3);   // (dev.58o: after the header)
    float d0, d1;
    float4 c0 = RfClip(A.xyz, d0), c1 = RfClip(B.xyz, d1);
    if (c0.w < 0.05 && c1.w < 0.05) return o;
    if (c0.w < 0.05) { float k = (0.05 - c0.w) / (c1.w - c0.w); c0 = lerp(c0, c1, k); d0 = lerp(d0, d1, k); }   // (cut at the eye)
    if (c1.w < 0.05) { float k = (0.05 - c1.w) / (c0.w - c1.w); c1 = lerp(c1, c0, k); d1 = lerp(d1, d0, k); }
    float2 h = tTvSeg.Load(0).xy * 0.5;   // (dev.58o: the back buffer's size)
    float2 s0 = c0.xy / c0.w * h, s1 = c1.xy / c1.w * h;
    float2 dir = s1 - s0;
    dir = dot(dir, dir) > 1e-6 ? normalize(dir) : float2(1, 0);
    float2 perp = float2(-dir.y, dir.x);
    bool end = (vid & 2) != 0;
    float side = (vid & 1) ? 1 : -1;
    float hw = C.w * h.y / 540 * 0.5 + 0.5;
    float4 c = end ? c1 : c0;
    float2 off = perp * side * hw + dir * (end ? hw : -hw);
    o.pos = c + float4(off / h * c.w, 0, 0);
    o.a = float4(C.rgb, side);
    o.b = float4(end ? d1 : d0, end ? B.w : A.w, 0, 0);
    return o;
}
float4 PS_TrPath(TvV i) : SV_Target0
{
    float a = i.b.y * saturate((1 - abs(i.a.w)) * 2.5);
    a *= RfSceneDistUv(i.pos.xy / tTvSeg.Load(0).xy) > i.b.x - 0.4 ? 1 : 0.35;   // (behind the scene: dim)
    if (a < 0.002) discard;
    return float4(i.a.rgb * a, a);   // (dev.58o: on the back buffer: as they are)
}
