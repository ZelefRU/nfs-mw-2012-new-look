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
    float4 P38;  // 1.98c: x = the finish colour's brightness, y = its saturation; 2.2.0-dev.43: z w = the lamps' cone / halo in the air (P5.z its size)
    float4 P39;  // 2.1.0: x = this draw on the checkerboard (into a target half as wide), y = that target's width (PS_CbFill),
                 // z = the half-res pass's samples over 2 frames (HalfChecker: sky occlusion's directions, bounce's samples),
                 // w = flags: 1 the sun mask's taps over 2 frames (SunMaskHalf), 2 relief's sky part 2 directions (ReliefSky2),
                 // 4 the reflections' early out (SsrEarlyOut); x in PS_SSRApply: its own texel only (SsrApplyOne)
    float4 P40;  // 2.2.0-dev.76: x = Thermal (its palette, 0 off); 2.2.0-dev.91: y = the car's film (wet all over, 0..1), z = CarMist, w = CarGlassFog
    float4 P41;  // 2.2.0-dev.95 (dev.96: after P40, as in the C++ struct; dev.95 had it before: Thermal on): x = CarOvercast; y (dev.97) the paint mask (t93) there (cars keep their sky light under a deck)
    float4 P42;  // 2.2.0-dev.196: the far scenery (past 3000 m) under a thick deck: x its light (FarDeckSky), y the deck's fog on it (FarDeckFog), z that fog's brightness (FarDeckFogLight); dev.294: w PaintDeckSides (P37.w: PaintPeelSize, dev.295)
    float4 P43;  // 2.2.0-dev.213: x = the map lamps' day factor (0 night .. 1 day: LampOnBy / LampOnSun), y = MatteSheen, z = x set (else the game's key light)
    float4 P44;  // 2.2.0-dev.226: the car paint (its mask): x CarVolume, y CarGlint, z CarCoatSky
    float4 P45;  // 2.2.0-dev.229: x CarShadowSoft; dev.254: y TyrePBR, z TyreDryGloss, w TyreWet
    float4 P46;  // 2.2.0-dev.261: x TyreBlack; dev.283: y CarRivulets; dev.292: z PaintModel, w PaintPeel
    float4 P47;  // 2.2.0-dev.297: x PaintFlakeSparse, y PaintGlow; (dev.346: z the clouds' flash); 2.2.0-dev.393: w WetStreaks
    float4 P48;  // 2.2.0-dev.307: x CarDropsSunGlint, y CarDropsWheelGlint, z the wheels' droplets gathered (0..1, CPU); dev.308: w CarDropsSparkle
    float4 P49;  // 2.2.0-dev.346: lightning (lightning.inc): x the flash's light now, yzw towards it
    float4 P50;  // 2.2.0-dev.395: x WetStreakRelief; dev.397: y SunRays (0: none this frame), z PS_Rays: our clouds' picture bound, w the shafts marched in our maps x the clouds' shadow
    float4 P51;  // 2.2.0-dev.398: x ShaftsContrast; dev.399: y ShaftsAir; dev.404: z WetDebug (bits); dev.407: w WetDarken
    float4 P52;  // 2.2.0-dev.497: x CarGroundAO (0 with the AO section off); dev.507: y WetSheen; zw free
};
int PerfT() { return (int)(P34.x + 0.5); }
uint PopC(uint v) { v = v - ((v >> 1) & 0x55555555u); v = (v & 0x33333333u) + ((v >> 2) & 0x33333333u); return (((v + (v >> 4)) & 0x0F0F0F0Fu) * 0x01010101u) >> 24; }   // (2.2.0-dev.275: bits set; countbits is SM5)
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
Texture2D<float> tCarMask : register(t120);   // 2.2.0-dev.68: every car's pixels (their depth; 0 none): the lamps' car shadows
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
// 2.2.0-dev.13: 5 entries a lamp: a = a lamp with a shape (a sign): half its width, half its height (0 0: a point), the
// rectangle facing d.xyz (its direction, also without a cone)
float4 LampP(int k) { return tLamps.Load(5 * k); }
float4 LampC(int k) { return tLamps.Load(5 * k + 1); }
float4 LampX(int k) { return tLamps.Load(5 * k + 2); }
float4 LampD(int k) { return tLamps.Load(5 * k + 3); }
float4 LampA(int k) { return tLamps.Load(5 * k + 4); }
// where a lamp's light comes from for a point: its place, or for a rectangle the point of it nearest (a sign lights the
// wall and the street under it evenly along its length, not as one bright dot)
float3 LampNearA(float4 A, float3 LP, float4 LD, float3 world);
float3 LampNear(int k, float3 LP, float4 LD, float3 world) { return LampNearA(LampA(k), LP, LD, world); }
float3 LampNearA(float4 A, float3 LP, float4 LD, float3 world)
{
    if (A.x + A.y <= 0) return LP;
    float3 dir = normalize(LD.xyz + float3(0, 1e-5, 0));
    float3 U = length(dir.xz) > 1e-6 ? normalize(float3(dir.z, 0, -dir.x)) : float3(1, 0, 0);   // (2.2.0-dev.21: cross(up, dir); the tilt is kept off +-90 by the CPU: the turn stays in dir)
    float3 V = cross(dir, U);
    float3 q = world - LP;
    return LP + U * clamp(dot(q, U), -A.x, A.x) + V * clamp(dot(q, V), -A.y, A.y);
}
// a lamp's light at a point (direction l: point -> lamp): its own radius window and the spot's cone
// 2.2.0-dev.413: a spot's light outside its cone (MapLamp spill, 0..1): in LC.w's fraction x 0.5 (the zone mask is whole)
float LampSpill(float4 LC) { return frac(LC.w) * 2; }
float LampWindow(float4 LX, float4 LD, float r2, float3 l, float sp)
{
    float R2 = LX.y > 0 ? LX.y * LX.y : P8.z * P8.z;
    float f = saturate(1 - r2 / R2);
    f *= f;
    if (LD.w > 0) { float c = saturate((dot(-l, LD.xyz) - LD.w) / (1 - LD.w)); f *= lerp(sp, 1, c * c); }   // (dev.413: sp of it outside the cone)
    return f;
}
// Lamp shadow maps (lampshadow.inc): 5 faces a lamp (+x -x +z -z -y), the game's depth (z = a + b / d), 256 x 256.
Texture2DArray<float> tLampSM : register(t34);
Texture2DArray<float> tLampSM2 : register(t100);  // 2.2.0-dev.75: the faces' second layers (uvs.z + 1000 in LsDepthAt)
Texture2D<uint4> tLsHist : register(t102);   // 2.2.0-dev.80: last frame's static lamps' map shadows: x 4 slot ids (8 bits), y their visibility (8 bits), z its distance (float)
Texture2D<float4> tCamOld : register(t103);  // 2.2.0-dev.80: last frame's camera record (for tLsHist)
Texture2DArray<float> tLampSMC : register(t99);   // 2.2.0-dev.69: faces loaded from the disk (distance / the maps' far, 16 bits): slot * 6 + face
#define kLsTan 1.08
// (2.2.0-dev.65: kLsNear (LampMisc.z, dev.64) is now every slot's own: LsNearQ, LsNearOf)
cbuffer LampCB : register(b6)
{
    int4 LampN;           // x = count, y z = screen tiles across / down
    float4 LampTgt[2];    // lamp editor targets: [0] the map lamp Shift+J deletes, [1] the found lamp Shift+K adds (w = 1 if any)
    float4 LampSel;       // selected map lamp: xyz, w = arrow length (0 = none)
    float4 LampUI;        // mouse cursor uv, arrow being dragged (1..3), arrow under the cursor (1..3)
    float4 LampScr;       // x = shown height of a target pixel / its width (the game renders 2x taller); 2.2.0-dev.52: y = the shadow maps' far (m), z = the editor's dots' reach (m), w = the screen shadows' reach (m)
    float4 LampObj;       // the selected lamp's game object position (w = 1 if it is connected)
    // light zones (tunnels, garages): light from outside a zone does not get in, light from inside does not get out
    float4 ZoneC[16];     // centre, w = turn about the vertical (radians)
    float4 ZoneH[16];     // half sizes, w = soft edge width (m)
    int4 ZoneN;           // x = count, y = the selected one (-1 none)
    float4 SelD;          // 2.2.0-dev.15: the selected lamp's aim (xyz), its cone's cosine (w; 0: none)
    float4 SelA;          // its shape's half width, half height, the cone's drawn length (m), w 1: a spot or a shape
    float4 LampMisc;      // (dev.67: w = LampCarShadows; dev.68: z = LampScreenDetail)   2.2.0-dev.62: x = the screen shadow ray of a lamp with a shadow map (m; 0 none); dev.63: y = the soft shadows' widest penumbra (texels); dev.64: z = the maps' near plane (m)
    float4 LsNearQ[16];   // (2.2.0-dev.71: 64 slots; dev.70: 72)   // 2.2.0-dev.65: every shadow map slot's near plane (its lamp's own fitting, else LampShadowFitting), m
    float4 LampMisc2;     // 2.2.0-dev.70: x = LampCutoff; dev.73: y = LampScreenMode
    float4 LampMisc3;     // 2.2.0-dev.80: the static lamps' shadow history: x on, y refreshed every N frames, z the frame; dev.140: w the dead dots' count
    float4 LampDead[32];  // 2.2.0-dev.140: the knocked-down lamps' editor dots: xyz, w its colour (r + 256 g + 65536 b, 0..255)
    float4 LampMisc4;     // 2.2.0-dev.194: x = LampSoftShare (a lamp's least share of the pixel's lamp light for a soft shadow), y = LampSoftDist (m); dev.257: z = LampCarFull; dev.274: w = LampTileCone
    // 2.2.0-dev.267 (LampBaked, bake.inc): the baked light's table (t116): its corner (xyz, world) and cell (w, m); the
    // centre and radius it holds; x the mode (0 none, 1 on, 2 on + where), y the table's mask, z the hash's shift, w how
    // many live spheres (BakeK: a baked lamp out or changed since: no bake within its radius)
    float4 BakeO;
    float4 BakeC;
    float4 BakeM;
    float4 BakeK[16];
    float4 BakeI[64];     // 2.2.0-dev.268: every lamp slot's index in the bake's file (-1: none; read for a baked one, bit 19)
    float4 LampMisc5;     // 2.2.0-dev.274: x = LampBestHalf (0 off, 1 the strongest lamp's shadow from half size but on glossy surfaces, 2 everywhere); 2.2.0-dev.425: y = LampMapWait; 2.2.0-dev.431: z = LampCutoffSoft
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
Texture2D<float4> tSsrS0 : register(t114);   // 2.2.0-dev.127: PS_SSR's wetness for the apply (the share, at 100 %)
Texture2D<float4> tSsrS1 : register(t115);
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
Texture2D<float4> tLampFull : register(t111);  // 2.2.0-dev.125: the lamps' light at full size (PS_LampFull), for PS_Sun's SUN_LEAN 1
Texture2D<float4> tLampBest : register(t42);   // the strongest lamp of a pixel: index + 1, its shadow x zone factor   // the lamps' glow in the air (PS_Lamps' second target), added with the air
float3 LampTexAt(Texture2D<float4> tl, float2 uv, float dist); float3 LampTexAtS(Texture2D<float4> tl, float2 uv, float dist, float2 sz);
float3 LampLightAt(float2 uv, float dist) { return LampTexAt(tLampLight, uv, dist); }
float3 LampTexAt(Texture2D<float4> tl, float2 uv, float dist) { return LampTexAtS(tl, uv, dist, P10.zw); }
float3 LampTexAtS(Texture2D<float4> tl, float2 uv, float dist, float2 sz)
{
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
// 2.2.0-dev.22: the glow has its own size (half the lamp light's: PS_LampGlow)
// 2.2.0-dev.121: its own weights. The glow along a view ray changes slowly with the ray's length: weighted by the ratio
// of the distances (log), wide, and never a hard switch to "the nearest texel": LampTexAtS's tolerance (1.5 % of the
// distance) found no texel of a thin edge (a tree, a post against the haze) at a quarter size and took the nearest
// one's glow: 4 x 4 blocks along every edge, the user
float3 GlowAtT(Texture2D<float4> tGlow, float2 uv, float dist);
float3 GlowAt(float2 uv, float dist) { return GlowAtT(tGlow, uv, dist); }
float3 GlowAtT(Texture2D<float4> tGlow, float2 uv, float dist)
{
    uint w, h;
    tGlow.GetDimensions(w, h);
    float2 sz = float2(w, h);
    float2 p = uv * sz - 0.5;
    float2 f = frac(p);
    int2 b = (int2)floor(p);
    float ld = log2(max(dist, 0.1));
    float4 T[4];
    float L[4], dm = 1e9;
    [unroll] for (int k = 0; k < 4; ++k) {
        T[k] = tGlow.Load(int3(clamp(b + int2(k & 1, k >> 1), int2(0, 0), (int2)sz - 1), 0));
        L[k] = abs(log2(max(T[k].w, 0.1)) - ld);
        dm = min(dm, L[k]);
    }
    float3 acc = 0;
    float ws = 0;
    [unroll] for (int k2 = 0; k2 < 4; ++k2) {
        int2 o = int2(k2 & 1, k2 >> 1);
        float wb = (o.x ? f.x : 1 - f.x) * (o.y ? f.y : 1 - f.y) + 0.02;
        float w2 = wb * exp2(-(L[k2] - dm) * 6) * exp2(-L[k2] * 2);   // (relative to the best match: some weight always)
        acc += T[k2].rgb * w2; ws += w2;
    }
    return acc / max(ws, 1e-30);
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

// 2.2.0-dev.12: PS_Half on the player's car: its blurs keep no history there (PS_ABlur, PS_GIBlur), so its samples are
// all taken each frame and in a still pattern (the frame-to-frame changes flickered)
static float sCar = 0;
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
// 2.2.0-dev.397 (P50.w): the shafts were nearly never seen: they read the game's map only, and SkipGameShadows (on by
// default) leaves it empty inside our cascades; the clouds counted only at the camera. Now (our maps bound, PS_Half):
// 16 steps to 600 m, denser near the camera, each lit by our cascades (one tap; past them the game's map) x our
// clouds' shadow there, weighted by the haze's density at its height.
float ShaftVisOurs(float3 w, float3 toSun);   // (below, after our maps' constants)
float MarchShafts(float3 rel, float dist, float noise)
{
    float3 V = rel / max(dist, 1e-3);
    [branch] if (P50.w > 0.5) {
        float3 toSun = -normalize(SunLd());
        float len = min(dist, 600), Hh = max(P4.z, 5);
        float acc2 = 0, ws2 = 0;
        [loop] for (int s = 0; s < 16; ++s) {
            float u = (s + noise) / 16, t = u * u * len;
            float wt = (u + 0.03) * exp(-clamp(V.y * t, -3 * Hh, 3 * Hh) / Hh);
            acc2 += ShaftVisOurs(G[L1.w].xyz + V * t, toSun) * wt;
            ws2 += wt;
        }
        return lerp(1, acc2 / ws2, P5.x);
    }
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
    float cs = shaftsIn >= 0 && P50.w > 0.5 ? 1 : CloudShadow(camP, -normalize(Ld), sWrap);   // (2.2.0-dev.397: in the shafts already)
    mie *= cs * cs * lerp(1, SK12.x * SK12.x, SunDeck());
    // 2.2.0-dev.398 (ShaftsContrast, P51.x): the user saw no shafts in the haze: the shadowed air kept 60 % of its light,
    // the shafts' share was the glow round the sun alone. Now the shadowed air down to 15 % and the sun's own light in
    // the air (a wide forward lobe, seen away from the sun too) in the lit part only: the buildings' shadows stand in it
    float shK = saturate(P51.x);
    float gw = 0.45, gw2 = gw * gw;
    float wide = (1 - gw2) / (4 * 3.14159 * pow(1 + gw2 - 2 * gw * cosT, 1.5));
    float3 r = (sky + city) * lerp(lerp(lerp(0.6, 0.15, shK), 1, dk), 1, shafts) +
               Lc * warm * (mie * P4.w * 0.25 + wide * 0.35 * P51.x * (1 - dk)) * shafts;
    // 2.2.0-dev.348: lightning: the rain and the haze lit by the flash (P47.z the clouds' flash, P49.yzw towards it, its
    // length how much from one spot); the storm's haze over the dome and the far scenery hid the clouds' glow (the user)
    [branch] if (P47.z > 0) {
        float dl = max(length(P49.yzw), 1e-4), fs = saturate(dot(V, P49.yzw / dl));
        r += float3(0.78, 0.84, 1.0) * P47.z * (0.3 + 0.7 * fs * fs * fs + 1.2 * dl * pow(fs, 16));
    }
    return r;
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
// 2.2.0-dev.213 (dev.214: its highlights from the sun, the moon and the lamps too: at grazing angles the Fresnel term
// goes to 1 whatever F0: the trees still shone at night, the user): a surface the game gave no specular colour (leaves, the tree sprites, grass, earth) keeps only MatteSheen
// of the 4 % floor and of the sky's reflection: with GGX they turned grey and glassy at night (the user; Blinn-Phong: dark)
// (2.2.0-dev.229: never on a car (gCarPix, PS_Sun): the white 918's paint has a G-buffer specular that dark: from dev.213
// the cars lost their GGX highlights, "the PBR gone from the player's car", the user)
static float gCarPix = 0;
float PbrMatteK(float4 Sp) { return max(gCarPix, lerp(P43.y, 1, saturate(dot(Sp.rgb, float3(0.2126, 0.7152, 0.0722)) * 40))); }
float3 PbrF0(float4 Sp) { return max(Sp.rgb, 0.04 * max(P16.y * PbrMatteK(Sp), gCarPix)); }   // (dev.232: a car's floor the full 4 %: its G-buffer specular is darker than that)
// 2.2.0-dev.213: the map lamps' day factor: ours by our sun's height (LampOnSun), else the game's key light as before
float LampDayF() { return P43.z > 0.5 ? P43.x : saturate((Lum(G[L0.x].xyz) - 0.5) / 2); }
// a map lamp that fades by day: bit 0 (from the map), not bit 23 (always on: tunnels; its group's or its own)
bool LampFades(float w) { uint u = (uint)w; return (u & 1) != 0 && ((u >> 23) & 1) == 0; }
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
cbuffer RainCB : register(b13) { float4 RN0, RN1, RN2; float4 RC[48]; float4 RN3, RN4; float4 RP[3]; float4 RN5; float4 RN6; };   // (RN6, 2.2.0-dev.215: WetSlope: cos of it, cos of it + 7 deg)   // (RN5, 2.1.0: puddles: cos of twice the max slope, of it; low ground)   // map centre x, z, half size, top | range, valid, cars, texel | wetness, dry gloss | cars: place, x, z | 1.47: big matte puddles: amount, size, gloss; 1.48: water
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
// 2.2.0-dev.497 (CarGroundAO, P52.x): the ground under and round the cars (RC: the player's and the nearest traffic's)
// loses the sky as a box there would take it: the body (0.2 .. 0.8 m over the ground, 1.9 x 4.4 m) and its four wheels,
// each face turned to the point counted by its share of the cosine-weighted sky (Lambert's polygon form factor: no
// noise, no history). Heights from the point itself (the car's place may be its floor or its middle). Was: the screen
// AO and the sky occlusion took the road under a car as hidden (dev.111: a nearer thing in front) and gave it the open
// sky's mean: no shade under the cars at all, they hung over the road (the user)
float FfEdge(float3 a, float3 b, float3 n)
{
    float3 c = cross(a, b);
    float l = length(c);
    return l > 1e-6 ? acos(clamp(dot(a, b), -1, 1)) * dot(c, n) / l : 0;
}
float FfQuad(float3 a, float3 b, float3 c, float3 d, float3 n)
{
    a = normalize(a); b = normalize(b); c = normalize(c); d = normalize(d);
    return abs(FfEdge(a, b, n) + FfEdge(b, c, n) + FfEdge(c, d, n) + FfEdge(d, a, n)) * 0.15915494;
}
// a box (lo .. hi, the point at 0, under its bottom): its underside and the sides turned to the point (convex: no overlap)
float FfBox(float3 lo, float3 hi, float3 n)
{
    float f = FfQuad(lo, float3(hi.x, lo.y, lo.z), float3(hi.x, lo.y, hi.z), float3(lo.x, lo.y, hi.z), n);
    float sx = lo.x > 0 ? lo.x : hi.x < 0 ? hi.x : 0;
    if (sx != 0) f += FfQuad(float3(sx, lo.y, lo.z), float3(sx, hi.y, lo.z), float3(sx, hi.y, hi.z), float3(sx, lo.y, hi.z), n);
    float sz = lo.z > 0 ? lo.z : hi.z < 0 ? hi.z : 0;
    if (sz != 0) f += FfQuad(float3(lo.x, lo.y, sz), float3(hi.x, lo.y, sz), float3(hi.x, hi.y, sz), float3(lo.x, hi.y, sz), n);
    return saturate(f);
}
float CarGroundOcc(float3 world, float3 n)
{
    float keep = 1;
    [loop] for (int k = 0; k < (int)RN1.z; ++k) {
        float3 l = world - RC[k * 3].xyz;
        if (dot(l, l) > 40) continue;
        float3 ax = normalize(RC[k * 3 + 1].xyz), az = normalize(RC[k * 3 + 2].xyz), up = normalize(cross(az, ax));
        if (up.y < 0) up = -up;
        float3 p = float3(dot(l, ax), dot(l, up), dot(l, az));
        if (abs(p.x) > 3.5 || abs(p.z) > 5.2 || p.y < -0.9 || p.y > 0.3) continue;
        float3 nl = float3(dot(n, ax), dot(n, up), dot(n, az));
        float o = FfBox(float3(-0.95 - p.x, 0.2, -2.2 - p.z), float3(0.95 - p.x, 0.8, 2.2 - p.z), nl);
        float ow = 0;
        [unroll] for (int w = 0; w < 4; ++w) {
            float2 d = float2((w & 1) ? 0.8 : -0.8, (w & 2) ? 1.35 : -1.35) - p.xz;
            [branch] if (dot(d, d) < 1.5) ow += FfBox(float3(d.x - 0.12, 0.03, d.y - 0.33), float3(d.x + 0.12, 0.62, d.y + 0.33), nl);
        }
        keep *= (1 - o) * (1 - saturate(ow));
    }
    return 1 - keep;
}
Texture2D<float> tRain : register(t51);
float RainOpen(float3 world);
float RainOpenAt(float3 world) { return RainOpen(world); }
// 2.2.0-dev.215 (WetSlope): wet ground and puddles only up to this slope (full), none 7 deg steeper: the hills' sides took
// the sky as mirror patches (the user). RN6 unset (0 0): no limit
float WetSlopeK(float ny) { return RN6.x > RN6.y ? saturate((ny - RN6.y) / (RN6.x - RN6.y)) : 1; }
// 2.2.0-dev.215: the surface's normal for RainOpen (set by the caller; up: as before): the ring samples (up to 3.5 m off)
// on a slope met the hill's own ground higher up the slope and counted it as a roof: dry patches on the hills and the
// road beside them (view 27 red with no roof, the user)
static float3 gRainUpN = float3(0, 1, 0);
// 2.2.0-dev.281: one point of the rain map tested as the bilinear filter would (its 4 texels each tested, the results
// blended: no 0.5 m squares on the wet / dry edge, the user); open 1, a roof over it 0
float WetNoise(float2 p);
float RainOpenPt(float2 uv, float y, float4 rs)
{
    float2 t = uv * rs.xy - 0.5, f = frac(t);   // (4 loads: some of these shaders are ps_4_0, no Gather)
    int2 b = clamp(int2(floor(t)), 0, int2(rs.xy) - 2);
    float4 g = float4(tRain.Load(int3(b, 0)), tRain.Load(int3(b + int2(1, 0), 0)), tRain.Load(int3(b + int2(0, 1), 0)), tRain.Load(int3(b + 1, 0)));
    float4 op = saturate((y - (RN0.w - g * RN1.x) + 0.6) / 0.5);
    return lerp(lerp(op.x, op.y, f.x), lerp(op.z, op.w, f.x), f.y);
}
float RainOpen(float3 world)
{
    if (RN1.y < 0.5) return 1;
    float2 uv = float2((world.x - RN0.x) / RN0.z * 0.5 + 0.5, 0.5 - (world.z - RN0.y) / RN0.z * 0.5);
    if (any(uv < 0.01) || any(uv > 0.99)) return 1;
    uint rw, rh;
    tRain.GetDimensions(rw, rh);
    float4 rs = float4(rw, rh, 1.0 / rw, 1.0 / rh);
    // 2.2.0-dev.281: the point's own cover (c: it and 4 points 0.35 m round it, each filtered: a soft edge ~0.7 m wide)
    // and the rain blown in under a roof's edge (o: three rings, 0.9, 2, 3.5 m, as dev.215); open = the larger of the
    // two. dev.215 took one mean of all: an open point beside a wall or under a thin wire / cable / sign arm (it filled
    // a 0.5 m texel) got the high ground round it as a roof: dry slivers along the walls and dry bands across the road
    // (view 27 red, the user). The rings turned by a smooth noise of the place (was a hash per point: grain)
    float ang = WetNoise(world.xz / 2.1 + 7.3) * 6.2832;
    float m2u = 1 / (2 * RN0.z);   // metres -> uv
    float c = 0, cs = 0, o = 0, wsum = 0;
    [unroll] for (int k = 0; k < 23; ++k) {
        bool inner = k < 5;
        int ring = inner ? 0 : (k - 5) / 6 + 1;
        float r = k == 0 ? 0 : inner ? 0.35 : ring == 1 ? 0.9 : ring == 2 ? 2.0 : 3.5;
        float a = ang + (inner ? k * 1.5708 : (k - 5) * 1.0472 + ring * 0.37);   // (the inner 4 every 90 deg; the rings every 60, each turned 0.37)
        float2 ow = float2(cos(a), sin(a)) * r;
        // (dev.215: the ground's own rise toward the sample (its plane), and a little for its bend and the cascade's coarser mesh)
        float rise = max(-dot(gRainUpN.xz, ow) / max(gRainUpN.y, 0.3), 0) + 0.15 * r;
        float v = RainOpenPt(uv + ow * float2(1, -1) * m2u, world.y + rise, rs);
        if (inner) { float w = k == 0 ? 2 : 1; c += v * w; cs += w; }
        else { float w = ring == 1 ? 1 : ring == 2 ? 0.8 : 0.6; o += v * w; wsum += w; }
    }
    float f = max(c / cs, o / wsum);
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
// 2.2.0-dev.277: the low ground sampled on the ground's level round the point in fixed world directions (12 pairs: every
// 15 deg, 2.5 m and 1.25 m in turn), each projected onto the screen and its depth read there. dev.14-15 took 4 pairs
// along the screen's axes, a radius in pixels from the pixel's width: on ground seen at a slant the screen's up-down
// reached far further than its sideways (it changed with the camera); a thing up to 0.5 m high (a car's sills, a bag)
// in a pair made its silhouette a puddle, shifted 4 ways (copies round it, the user); at a kerb's step the 4 pairs
// crossed it at 4 distances: layers of rectangles. Now a sample counts by weight: its height 8-25 cm fading (a kerb
// half, a wall or a car none), and where the screen shows something else than the ground there (a thing in front:
// its place off the one asked by over 35-60 % of the radius) none; a pair by both. Few pairs left: it fades
float LgW(float3 c, float3 q, float3 e, float rad)
{
    if (q.x > 1e4) return 0;
    float h = abs(q.y - c.y);
    return (1 - smoothstep(0.08, 0.25, h)) * (1 - smoothstep(0.35 * rad, 0.6 * rad, length(q.xz - e.xz)));
}
void LgPair(float3 c, float3 a, float3 b, float3 ea, float3 eb, float rad, inout float2 acc)
{
    float da = length((a - c).xz), db = length((b - c).xz);
    float w = da > 0.05 && db > 0.05 ? LgW(c, a, ea, rad) * LgW(c, b, eb, rad) : 0;
    if (w > 0) acc += float2(((a.y - c.y) * db + (b.y - c.y) * da) / (da + db), 1) * w;
}
float LgOf(float2 acc) { return acc.y < 1e-3 ? 0 : clamp(acc.x / acc.y / 0.12, -1, 1) * saturate(acc.y / 3); }
// (2.2.0-dev.278: the set turned (0-60 deg) and its radii scaled (0.8-1.2) by a smooth noise of the place (1.7 / 2.3 m):
// 12 directions still crossed a kerb's straight edge at 12 fixed distances: straight bands along it (the user); now
// those distances wander: the bands' edges curved, as a puddle's)
float2 LgJit(float3 world) { return float2(WetNoise(world.xz / 1.7 + 41.7) * 1.0472, 0.8 + 0.4 * WetNoise(world.xz / 2.3 - 13.1)); }
// 2.2.0-dev.279: the low ground from the ground's map (ground.inc: its heights from above, kept over the frames; the
// mean of the ground within 2.5 m, 0.5 m texels, its place in the last column): the pixel's own height against that
// mean. 1: the map is there (lg: 0 where nothing of it is known yet), 0: none (the screen's way below)
Texture2D<float4> tGroundB : register(t44);   // (t44: the headlights' shadow in their own pass)
float LowGroundMap(float3 world, float dist, out float lg)
{
    lg = 0;
    uint w, h;
    tGroundB.GetDimensions(w, h);
    if (w < 3 || h < 2 || w != h + 1) return 0;
    float4 at = tGroundB.Load(int3(w - 1, 0, 0));
    if (at.w < 0.5 || at.z <= 0) return 0;
    float2 t = (world.xz - at.xy) * at.z * (w - 1) - 0.5;
    int2 b = int2(floor(t));
    float2 f = t - b;
    if (any(b < 0) || b.x + 1 >= (int)w - 1 || b.y + 1 >= (int)h) return 1;
    float4 A = tGroundB.Load(int3(b, 0)), B = tGroundB.Load(int3(b + int2(1, 0), 0));
    float4 C = tGroundB.Load(int3(b + int2(0, 1), 0)), D = tGroundB.Load(int3(b + 1, 0));
    float4 bw = float4((1 - f.x) * (1 - f.y), f.x * (1 - f.y), (1 - f.x) * f.y, f.x * f.y);
    float4 kw = bw * float4(A.w, B.w, C.w, D.w);
    float ks = dot(kw, 1);
    if (ks < 1e-4) return 1;
    float M = dot(kw, float4(A.x, B.x, C.x, D.x)) / ks;
    float conf = dot(bw, float4(A.y, B.y, C.y, D.y));
    float dh = M - world.y;
    // (8 cm under the mean round it: full (a disc's mean: about half a ring's, dev.15's 12 cm); little of it known yet:
    // less; a surface not the map's (a car's roof, a deck over the road seen): none)
    lg = clamp(dh / 0.08, -1, 1) * saturate(conf * 2.5 - 0.25) * saturate(ks * 2) * (1 - smoothstep(0.3, 0.5, abs(dh))) * (1 - smoothstep(30, 60, dist));
    return 1;
}
float3 LgDir(int k, float2 j) { float2 d; sincos(k * 0.2617994 + j.x, d.y, d.x); return float3(d.x, 0, d.y) * ((k & 1) ? 1.25 : 2.5) * j.y; }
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
// 2.2.0-dev.501 (the user: wetness by the material): a floor's material by its albedo as the G-buffer keeps it (sqrt of
// the colour): brick and stone (coloured: a red, an ochre) soak the water up: darker when wet, less shine; concrete and
// kerbs (light grey) a step less dark; asphalt (dark grey) least. Saturation does not change with how dark it is.
float WetStone(float3 a)
{
    float mx = max(a.r, max(a.g, a.b)), mn = min(a.r, min(a.g, a.b));
    float green = smoothstep(0.08, 0.25, (a.g - max(a.r, a.b)) / max(a.g, 1e-3));
    return smoothstep(0.16, 0.3, (mx - mn) / max(mx, 1e-3)) * (1 - green);
}
float WetConcrete(float3 a) { return (1 - WetStone(a)) * smoothstep(0.4, 0.52, Lum(a)); }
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
    // 2.2.0-dev.403: a leaf facing up (its depth's normal) got wet too: its gloss raised before the game's light: dark
    // dots in the foliage through the haze (the user: gone with the wet roads off). A floor's distance bends little
    // from pixel to pixel (a far road too: a few %), a leaf's jumps: no wetness there
    float bendK = 1;
    {
        float dq4[4];
        [unroll] for (int k = 0; k < 4; ++k) {
            int2 o = k == 0 ? int2(-1, 0) : k == 1 ? int2(1, 0) : k == 2 ? int2(0, -1) : int2(0, 1);
            float zq = tGDepth.Load(int3(p + o, 0));
            float3 dq = normalize(i.t0.xyz + dX * o.x + dY * o.y);
            float4 Bq = dq.x * R0 + dq.y * R1 + dq.z * R2;
            float tq = (A.z - zq * A.w) / (zq * Bq.w - Bq.z);
            dq4[k] = zq >= 0.99999 || !(tq > 0) ? 1e5 : tq;
        }
        float b = max(abs(dq4[0] + dq4[1] - 2 * t), abs(dq4[2] + dq4[3] - 2 * t)) / max(t, 0.1);
        bendK = 1 - saturate((b - 0.08) * 6);
    }
    float up = saturate((n.y - 0.7) * 5) * WetSlopeK(n.y) * bendK;   // (dev.215: x WetSlope; dev.403: x bendK)
    float3 alb = tGAlb.Load(int3(p, 0)).rgb;
    float mx = max(alb.r, max(alb.g, alb.b)), mn = min(alb.r, min(alb.g, alb.b));
    float green = smoothstep(0.08, 0.25, (alb.g - max(alb.r, alb.b)) / max(alb.g, 1e-3));
    float grey = 1 - saturate((mx - mn) / max(mx, 1e-3) * 2.5 - 0.2);
    float asph = 1 - smoothstep(0.16, 0.3, Lum(alb));
    float mat = 1 - green * 0.95;
    float stn = WetStone(alb);   // (2.2.0-dev.501)
    gRainUpN = n;   // (dev.215)
    float wet = RN2.x > 0 && up > 0 ? RainOpenAt(P) * (1 - InCabin(P)) * up * mat * saturate(RN2.x) : 0;
    float w = smoothstep(0, 0.8, wet);
    float nz = WetNoise(P.xz / 3.2) * 0.65 + WetNoise(P.xz / 0.9 + 17.3) * 0.35;
    // (1.47: puddles as Wetness's: the small mirrors and the big matte ones, on road-dark floors)
    float thrM = lerp(0.7, 0.42, saturate(RN4.x));   // (1.49: the small ones' size)
    float pm = smoothstep(thrM, thrM + 0.14, nz) * RN2.z, pb = BigPuddle(P);
    // (2.1.0 dev.14: as Wetness: only on the flat, more in the low ground)
    float flat = FlatK(n.y), lg = 0;
    float lgm;
    [branch] if (RN5.z > 0 && flat > 0 && up > 0 && LowGroundMap(P, t, lgm) > 0.5) lg = lgm;   // (2.2.0-dev.279: the ground's map)
    else [branch] if (RN5.z > 0 && flat > 0 && up > 0) {
        // (2.2.0-dev.277: the samples in world directions, LgDir: each place projected (the dome's view-projection) and
        // the depth there read along the ray to it)
        uint gw, gh;
        tGDepth.GetDimensions(gw, gh);
        float2 acc = 0, lj = LgJit(P);
        float3 Q[2];
        [loop] for (int k = 0; k < 12; ++k) {
            float3 e = LgDir(k, lj);
            [unroll] for (int s = 0; s < 2; ++s) {
                float3 E = P + (s ? -e : e);
                float4 cq = E.x * R0 + E.y * R1 + E.z * R2 + R3;
                Q[s] = 1e5;
                float2 pq = float2(cq.x / cq.w * 0.5 + 0.5, 0.5 - cq.y / cq.w * 0.5) * float2(gw, gh);
                if (cq.w > 1e-4 && all(pq >= 0) && all(pq < float2(gw, gh))) {
                    float zq = tGDepth.Load(int3(int2(pq), 0));
                    float3 dq = normalize(E - cam);
                    float4 Bq = dq.x * R0 + dq.y * R1 + dq.z * R2;
                    float tq = (A.z - zq * A.w) / (zq * Bq.w - Bq.z);
                    Q[s] = tq > 0 && zq < 0.99999 ? cam + dq * tq : 1e5;
                }
            }
            LgPair(P, Q[0], Q[1], P + e, P - e, length(e), acc);
        }
        lg = LgOf(acc) * (1 - smoothstep(30, 60, t));
    }
    float puddle = saturate(LowFill(max(pm, pb) * flat, lg, max(RN2.z, RN3.x)) * (1 - smoothstep(0.25, 0.65, Lum(alb))) * (1 - green));
    puddle *= 1 - 0.6 * stn;   // (2.2.0-dev.501: brick and stone soak it up: fewer mirrors)
    float rim = smoothstep(thrM - 0.1, thrM + 0.02, nz) * RN2.z * (1 - smoothstep(0.25, 0.65, Lum(alb))) * (1 - green) * flat;   // (dev.17: filled, as Wetness)
    rim *= 1 - saturate(pb * 1.5);   // (dev.16: as Wetness)
    // (2.1.0 dev.12: by the ground's texture too: the gloss kept a halo; dev.13: on a rough one no rim ring (it outshone the
    // dulled puddle): an even soaked patch over the whole puddle instead, x the value squared)
    { float pk = PudCharPx(p); if (pk < 0.999) rim = max(rim, puddle) * pk * pk; puddle *= pk; }
    if (RN2.x > 0 && up > 0) w = max(w, saturate(rim * RN5.w) * mat * up * RainOpenAt(P) * (1 - InCabin(P)));   // (1.72: the puddle's soaked rim)
    float target = lerp(RN2.w, lerp(RN3.z, RN4.y, saturate(pm / max(max(pm, pb), 1e-4)) * (1 - saturate(pb * 1.5))), puddle);   // (dev.16: as Wetness)   // wet asphalt: rough; puddles: their gloss (1.43: WetLightGloss)
    target *= lerp(1, 0.7, stn);   // (2.2.0-dev.501: wet brick and stone shine less than asphalt)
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
// 2.2.0-dev.501 (gamewet.inc WetAlbPass, the user: brick dry and bright on a wet day, near black in the rain): a wet
// floor's albedo darker by its material, before the game's light (lit, shadowed and fogged as any surface; the old
// WetDarken darkened the finished pixel, its haze too). One wetness for the scene (RN2.x, the ground's): if the
// asphalt is wet the brick is too. Fully wet: brick / stone x (1 - WA0.y), concrete x (1 - WA0.z), asphalt x (1 - WA0.w)
cbuffer WetAlbCB : register(b4) { float4 WA0, WA1; };   // WA0: x the view's index in G, y z w the darkening; WA1.x wetness
Texture2D<float4> tWaAlb : register(t122);   // the albedo's copy (sqrt of the colour, a the game's AO)
Texture2D<float> tWaDepth : register(t123);
Texture2D<float4> tWaSpec : register(t124);
float4 PS_WetAlb(PSIn i) : SV_Target
{
    int2 p = int2(i.pos.xy);
    float4 A = tWaAlb.Load(int3(p, 0));
    float z = tWaDepth.Load(int3(p, 0));
    float4 tX = ddx(i.t1), tY = ddy(i.t1);
    float dd = z - i.t1.w;
    dd = abs(dd) < 1e-9 ? 1e-9 : dd;
    float3 rel = i.t1.xyz / dd;
    float3 gn = cross(ddy(rel), ddx(rel));
    gn *= rsqrt(max(dot(gn, gn), 1e-20));
    if (dot(gn, rel) > 0) gn = -gn;
    if (WA1.x <= 0 || z >= 0.99999 || abs(z - i.t1.w) < 1e-9) return A;
    // a leaf facing up is no floor: a floor's distance bends little from pixel to pixel (as GlossFix, dev.403)
    float t = length(rel), dq4[4];
    [unroll] for (int k = 0; k < 4; ++k) {
        int2 o = k == 0 ? int2(-1, 0) : k == 1 ? int2(1, 0) : k == 2 ? int2(0, -1) : int2(0, 1);
        float zq = tWaDepth.Load(int3(p + o, 0));
        float4 tq = i.t1 + tX * o.x + tY * o.y;
        float dq = zq - tq.w;
        dq4[k] = zq >= 0.99999 || abs(dq) < 1e-9 ? 1e5 : length(tq.xyz / dq);
    }
    float bend = max(abs(dq4[0] + dq4[1] - 2 * t), abs(dq4[2] + dq4[3] - 2 * t)) / max(t, 0.1);
    float up = saturate((gn.y - 0.7) * 5) * WetSlopeK(gn.y) * (1 - saturate((bend - 0.08) * 6));
    if (up <= 0) return A;
    float3 world = rel + G[(int)WA0.x].xyz;
    float3 a = A.rgb;
    float green = smoothstep(0.08, 0.25, (a.g - max(a.r, a.b)) / max(a.g, 1e-3));
    float paint = saturate((Lum(tWaSpec.Load(int3(p, 0)).rgb) - 0.04) * 25);
    float wet = saturate(WA1.x) * up * RainOpen(world) * (1 - InCabin(world)) * (1 - green) * (1 - paint) * (1 - 0.85 * UnderPlayer(world) * up);
    float w = smoothstep(0, 0.8, wet);
    float stn = WetStone(a), cnc = (1 - stn) * smoothstep(0.4, 0.52, Lum(a));
    float dark = stn * WA0.y + cnc * WA0.z + (1 - stn - cnc) * WA0.w;
    return float4(a * sqrt(saturate(1 - dark * w)), A.a);
}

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
// 2.2.0-dev.225: the game's normals are 8 bits: on a car's smooth paint (gloss 0.93 in the reflections) the steps showed
// as hard-edged patches (Shift+U: N.L in terraces on the bonnet). Averaged with its neighbours on the paint that face
// nearly the same way (rings of 6 at 3, 8, 18 px x P43.w, symmetric: a smooth curve's own turn cancels; a panel's edge,
// another part, not paint: left out)
float3 NSmooth(float2 uv, float3 n, float paint)
{
    if (paint <= 0 || P43.w <= 0) return n;
    float2 sz; tNormal.GetDimensions(sz.x, sz.y);
    float3 acc = n; float wsum = 1;
    [unroll] for (int r = 0; r < 3; ++r) {
        float rad = (r == 0 ? 3.0 : r == 1 ? 8.0 : 18.0) * P43.w;
        [unroll] for (int k = 0; k < 6; ++k) {
            float a = (k + r * 0.5) * 1.0471976;
            float2 u = uv + float2(cos(a), sin(a)) * rad / sz;
            float3 m = normalize(tNormal.SampleLevel(sPoint, u, 0).xyz * 2 - 1);
            float onP = abs(tPaintMask.SampleLevel(sPoint, u, 0)) > 0 ? 1 : 0;
            float wk = saturate((dot(m, n) - 0.975) * 60) * onP;
            acc += m * wk; wsum += wk;
        }
    }
    return normalize(lerp(n, acc / wsum, saturate(paint * 4)));
}
// 2.2.0-dev.292 (PaintModel, P46.z; the user: paint as in newer games (Unbound): its texture, uneven light): the player's
// car's paint as two layers. The clear coat (n 1.5): a sharp sun glint (GGX a = lerp(0.12, 0.02, PaintClearCoat), widened
// by the normal's turn across the pixel) on a normal waved by orange peel (PaintPeel, P46.w: ~2.5 mm waves); its mirror
// image: PS_SSRApply at the coat's full Fresnel, the paint under it x (1 - F), the game's own reflection taken out of the
// G-buffer (water.inc: it was in twice, ours over the game's: the sides lit). Under the coat the colour and its metallic
// flakes: a broad lobe tinted by the colour (PaintSoft: how metallic) and its sparkle (PaintFlakes): ~60 um flakes, each
// a tilted mirror; per pixel (a cell of its footprint in the car's own space: they ride with it) how many catch the sun:
// a Poisson count of the expected (the half vector in buckets of the sun's widened disc); the lobe x count / expected
// (on average the lobe; close up a few bright flakes, at the highlight's edges grainy)
uint PHash(uint x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
// (2.2.0-dev.295: and only where the mask is this pixel's own surface: a board in front of the car had its flakes and its
// darkening through it, the user)
bool PaintNewHere(float2 uv, float4 t1, float dist)
{
    if (!(P46.z > 0.5 && P37.x < 5.5)) return false;
    float pm = tPaintMask.SampleLevel(sPoint, uv, 0);
    if (pm >= 0) return false;
    float dd = -pm - t1.w;
    return abs(dd) > 1e-9 && abs(length(t1.xyz / dd) - dist) < dist * 0.01 + 0.03;
}
// 2.2.0-dev.295 (PaintPeelSize, P37.w, mm): the peel's waves seen while a pixel is under half their size
float PeelFade(float pxs) { return saturate(2 - pxs / (max(P37.w, 0.5) * 0.0005)); }
float3 PaintLocal(float3 world, out float3 ax, out float3 ay, out float3 az)
{
    float3 P;
    PlayerPose(P, ax, az);
    ay = normalize(cross(az, ax));
    if (ay.y < 0) ay = -ay;
    float3 l = world - P;
    return float3(dot(l, ax), dot(l, ay), dot(l, az));
}
float3 PeelN(float3 n, float3 lp, float3 ax, float3 ay, float3 az, float amt)
{
    if (amt <= 0) return n;
    const float3 d0 = float3(0.82, 0.31, 0.48), d1 = float3(-0.27, 0.91, 0.31), d2 = float3(0.36, -0.42, 0.83), d3 = float3(-0.71, -0.22, 0.67);
    float k = 6.2832 / (max(P37.w, 0.5) * 0.001);   // (2.2.0-dev.295: PaintPeelSize, mm; dev.294 6 mm: too coarse, the user)   // (2.2.0-dev.294: 6 mm (x 1.37, 0.73, 1.91: 4.4, 8.2, 3.1 mm), was 2.5: faded out at 2-3 mm a pixel, unseen, the user)
    float3 g = d0 * cos(dot(lp, d0) * k) + d1 * cos(dot(lp, d1) * k * 1.37 + 1.3) * 0.8 + d2 * cos(dot(lp, d2) * k * 0.73 + 2.1) * 0.9 +
               d3 * cos(dot(lp, d3) * k * 1.91 + 0.4) * 0.5;
    g = g.x * ax + g.y * ay + g.z * az;
    g -= n * dot(g, n);
    return normalize(n + g * 0.008 * amt);   // (2.2.0-dev.294: 0.008, was 0.0035)
}
float FlakeCount(float3 lp, float c, uint hb, float lam)
{
    int3 ci = int3(floor(lp / c));
    uint h = PHash((uint)ci.x * 73856093u ^ (uint)ci.y * 19349663u ^ (uint)ci.z * 83492791u ^ hb * 2654435761u ^ asuint(c));
    float u = (h >> 8) / 16777216.0;
    if (lam > 20) {
        float u2 = (PHash(h) >> 8) / 16777216.0;
        return max(lam + sqrt(lam) * sqrt(-2 * log(max(u, 1e-7))) * cos(6.2832 * u2), 0);
    }
    float p = exp(-lam), cdf = p, k = 0;
    [loop] for (int j = 0; j < 32 && u > cdf; ++j) { k += 1; p *= lam / k; cdf += p; }
    return k;
}
float FlakeSparkle(float3 lp, float pxs, float3 hL, float dens)
{
    float L = log2(max(pxs, 2e-5) / 1e-4);
    float l0 = floor(L), t = L - l0;
    float c0 = 1e-4 * exp2(l0), c1 = c0 * 2;
    const float th = 0.03;
    uint hb = (uint)(int)floor(atan2(hL.z, hL.x) / th) * 7919u ^ (uint)(int)floor(asin(clamp(hL.y, -1, 1)) / th) * 104729u;
    float lam0 = dens * c0 * c0, lam1 = dens * c1 * c1;
    float s0 = FlakeCount(lp, c0, hb, lam0) / max(lam0, 1e-6), s1 = FlakeCount(lp, c1, hb, lam1) / max(lam1, 1e-6);
    // (2.2.0-dev.297: dense (PaintFlakeSparse 0): the count / expected squared over its mean (1 + 1/lam): the same light on
    // average, the sparks stand further out of the sheen between them)
    if (P47.x < 0.5) { s0 = s0 * s0 / (1 + 1 / max(lam0, 1e-3)); s1 = s1 * s1 / (1 + 1 / max(lam1, 1e-3)); }
    return min(lerp(s0, s1, t), 80);
}
// 2.2.0-dev.294: the new paint for this pixel (set once: PS_Sun, LampFullMain) and its lobes for any light (the sun, each
// lamp: the user: under a street lamp a flat matte film, no flakes: the lamps took the game's broad highlight)
static float gPN = 0, gPAc = 0.05, gPPxs = 0.001;
static float3 gPSbx = 0;   // (2.2.0-dev.509: the paint's sky soft box, for view 54)
static float3 gPLp = 0, gPAx = float3(1, 0, 0), gPAy = float3(0, 1, 0), gPAz = float3(0, 0, 1), gPNp = float3(0, 1, 0);
void PaintNewSet(float2 uv, float4 t1, float dist, float3 world, float3 n, float nFw, float pxs)
{
    gPN = PaintNewHere(uv, t1, dist) ? 1 : 0;
    if (gPN < 0.5) return;
    gPLp = PaintLocal(world, gPAx, gPAy, gPAz);
    gPPxs = pxs;
    gPNp = PeelN(n, gPLp, gPAx, gPAy, gPAz, P46.w * PeelFade(pxs));
    float a0 = lerp(0.12, 0.02, P27.x);
    gPAc = sqrt(a0 * a0 + 0.5 * nFw * nFw);
}
// (per unit irradiance (n.l in it): the coat's glint on the peeled normal, the flakes' lobe in the colour x their sparkle)
float3 PaintNewLobes(float3 n, float3 V, float3 l, float3 albedo)
{
    float3 r = PbrSpecK(gPNp, V, l, 0.04, gPAc) * P44.y;
    float mxA = max(albedo.r, max(albedo.g, albedo.b));
    float3 tint = mxA > 1e-3 ? albedo / mxA : 1;
    float3 Hv = normalize(V + l);
    float ndh = saturate(dot(n, Hv)), af = 0.3, af2 = af * af, ddf = ndh * ndh * (af2 - 1) + 1;
    float dens = 2.8e8 * af2 / (3.14159 * ddf * ddf) * ndh * 3.14159 * 0.03 * 0.03;   // (glinting flakes a m^2)
    // (2.2.0-dev.296, the user: in the bright sun no sparks, they should show whatever the light: ~3 glinting flakes a
    // pixel in the highlight's core: an even sheen, over white once exposed. Fewer, brighter: PaintFlakes up, sparser:
    // at 0.6 1/12 of them at 12x (the same light on average), most pixels of the core darker, a few far over it)
    if (P47.x > 0.5) dens *= exp2(-6 * P27.z);   // (2.2.0-dev.297: PaintFlakeSparse: dev.296's, by choice)
    float spk = P27.z > 0 && P27.y > 0 ? FlakeSparkle(gPLp, gPPxs, float3(dot(Hv, gPAx), dot(Hv, gPAy), dot(Hv, gPAz)), dens) : 1;
    // 2.2.0-dev.498 (the user: the car looked "in sand": sparks over the whole body): the sparks only round the
    // highlight (the half vector within ~10 deg of the normal: a GGX a 0.15 lobe's share of its peak), capped at 24 x (was
    // 80), and at a pixel over 1.5 mm (a car a few metres off) down to 0.35 of their swing: the mean light kept
    { float a2 = 0.0225, dq = ndh * ndh * (a2 - 1) + 1, nearH = sqrt(saturate(a2 * a2 / max(dq * dq, 1e-8)));
      float farK = lerp(1, 0.35, saturate((gPPxs - 0.0015) / 0.006));
      spk = 1 + (min(spk, 24) - 1) * nearH * farK; }
    // (2.2.0-dev.299, the user: the colour (finish) and PaintModel seemed to change nothing, sparks with any colour; the
    // capture: a black finish lit beige: the flakes' F0 by the colour's hue only (albedo / its max, at least 0.5): any
    // colour, black too, a bright metal sheen over it. Now also x its brightness: dark paint, dark flakes, a few sparks)
    tint *= lerp(0.08, 1, saturate(mxA * 3));
    return r + PbrSpecK(n, V, l, tint * lerp(0.5, 0.9, saturate(mxA * 2)), af) * P27.y * 0.92 * (lerp(1, P47.y, P27.z) + P27.z * spk);   // (2.2.0-dev.297 (PaintGlow): the even sheen between the sparks x P47.y; was lerp(1, spk, z): the user: a glow, the sparks lost in it)
}
// 2.2.0-dev.226: this pixel is car paint (the mask: its surface, not a thing in front), whatever CarPaintReflections
float PaintHere(float2 uv, float4 t1, float dist)
{
    if (P36.z < 0.5 && P41.y < 0.5) return 0;
    float mz = abs(tPaintMask.SampleLevel(sPoint, uv, 0)), dd = mz - t1.w;
    if (mz <= 0 || abs(dd) < 1e-9) return 0;
    return abs(length(t1.xyz / dd) - dist) < dist * 0.01 + 0.03 ? 1 : 0;
}
// 2.2.0-dev.300 (the user's shot: a traffic car's outline through a concrete pole at night, and in the puddle's
// reflection of it): the car mask (t120) keeps a car drawn before what later covered it (the pole). CarMaskAt: the mask
// only where its depth is this uv's surface (as CarHere / PaintNewHere), by the view ray here (MaskViewSet at a pass's
// top: t1 is affine in uv); a pass without it: the mask alone, as before
static float gMOn = 0;
static float4 gMT0 = 0, gMTu = 0, gMTv = 0;
void MaskViewSet(PSIn i)
{
    float du = ddx(i.t0.x), dv = ddy(i.t0.y);
    if (abs(du) < 1e-12 || abs(dv) < 1e-12) return;
    gMTu = ddx(i.t1) / du; gMTv = ddy(i.t1) / dv;
    gMT0 = i.t1 - gMTu * i.t0.x - gMTv * i.t0.y;
    gMOn = 1;
}
float CarMaskAt(float2 uv)
{
    float m = tCarMask.SampleLevel(sPoint, uv, 0);
    if (m == 0) return 0;
    if (gMOn < 0.5) return 1;
    float4 t1 = gMT0 + gMTu * uv.x + gMTv * uv.y;
    float dz = tDepth.SampleLevel(sPoint, uv, 0).x - t1.w, dm = abs(m) - t1.w;
    if (abs(dz) < 1e-9 || abs(dm) < 1e-9) return 0;
    float dS = length(t1.xyz / dz);
    return abs(length(t1.xyz / dm) - dS) < dS * 0.01 + 0.03 ? 1 : 0;
}

// 2.2.0-dev.229: any car's pixel (tCarMask: their depth), this surface's
float CarHere(float2 uv, float4 t1, float dist)
{
    float mz = abs(tCarMask.SampleLevel(sPoint, uv, 0)), dd = mz - t1.w;
    if (mz <= 0 || abs(dd) < 1e-9) return 0;
    return abs(length(t1.xyz / dd) - dist) < dist * 0.01 + 0.03 ? 1 : 0;
}
// 2.2.0-dev.254 (TyrePBR): a tyre here: the car mask's wheel parts (negative: tyres, rims, calipers), this surface, and
// rubber: dark (alb linear) and not metal (the rims, calipers)
float TyreHere(float2 uv, float4 t1, float dist, float3 alb, float4 Sp)
{
    if (P45.y <= 0) return 0;
    float m = tCarMask.SampleLevel(sPoint, uv, 0);
    if (m >= 0) return 0;
    float dd = -m - t1.w;
    if (abs(dd) < 1e-9 || abs(length(t1.xyz / dd) - dist) >= dist * 0.01 + 0.03) return 0;
    float dark = 1 - smoothstep(0.04, 0.10, dot(alb, float3(0.2126, 0.7152, 0.0722)));
    float metal = saturate((dot(Sp.rgb, float3(0.2126, 0.7152, 0.0722)) - 0.08) * 12);
    return dark * (1 - metal);
}
// how wet the tyres are now: the rain's wetness (WetGround's, RN2.x) where the sky is open, x TyreWet
float TyreWetNow(float3 world) { float k = 1 - P45.w; return k > 0 && RN2.x > 0 ? saturate(RN2.x) * saturate(0.35 + 0.65 * RainOpenAt(world)) * k : 0; }   // (2.2.0-dev.259: the slider turned round, the user: 1 = the game's dry-ish look, 0 = the wettest)
float TyreGloss(float tw) { return lerp(P45.z, max(P45.z, 0.84), tw); }   // (dev.255: wet 0.78, was 0.86; dev.256: 0.72; dev.257: 0.84: the wet look is its sharp glints, not a grey sheen)
// 2.2.0-dev.261 (TyreBlack, P46.x, the user): the rubber's brightness: > 0 blacker (x 1 - 0.9 b), < 0 lighter (x 1 + 2 |b|)
float TyreAlbK() { return P46.x >= 0 ? 1 - 0.9 * P46.x : 1 - 2 * P46.x; }
float TyreF0(float tw) { return 0.045 * P45.y * (1 + 0.8 * tw); }
// 2.2.0-dev.257: the tyre's material for the lamps (their highlight: PbrF0(Sp) = Sp.rgb here, PbrAlpha(power)): at night
// the tyres never looked wet, the user (the lamps had the game's)
void TyreMat(float tyreK, float tw, inout float4 Sp, inout float power)
{
    if (tyreK <= 0) return;
    power = lerp(power, exp2(TyreGloss(tw) * -11.0 + 11.0001), tyreK);
    Sp.rgb = lerp(Sp.rgb, TyreF0(tw), tyreK);
}
float3 TyreAlb(float2 uv) { float3 c = tDiffuse.SampleLevel(sLin, uv, 0).rgb; return c * c; }
float PaintAt(float2 uv, float4 Sp, float4 t1, float dist)
{
    if (P36.z < 0.5) return PaintOf(Sp);
    float pm = tPaintMask.SampleLevel(sPoint, uv, 0), mz = abs(pm);   // (the paint's depth: there only if it is this pixel's surface; < 0: the player's)
    float dd = mz - t1.w;
    if (mz <= 0 || abs(dd) < 1e-9) return 0;
    return abs(length(t1.xyz / dd) - dist) < dist * 0.01 + 0.03 ? (P46.z > 0.5 && P37.x < 5.5 && pm < 0 ? 1.0 : P11.z) : 0;   // (2.2.0-dev.292: the new paint: 1)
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
// 2.2.0-dev.403: wet only where the distance bends little from pixel to pixel (a floor; a far road a few %): not on
// leaves facing up (dark dots in the foliage through the haze, the user)
float WetBendK(float4 ray, float4 X, float4 Y, float2 pix, float dist)
{
    float dl = length(RelAtPx(ray, X, Y, pix, float2(-1, 0))), dr = length(RelAtPx(ray, X, Y, pix, float2(1, 0)));
    float du = length(RelAtPx(ray, X, Y, pix, float2(0, -1))), dn = length(RelAtPx(ray, X, Y, pix, float2(0, 1)));
    float b = max(abs(dl + dr - 2 * dist), abs(du + dn - 2 * dist)) / max(dist, 0.1);
    return 1 - saturate((b - 0.08) * 6);
}
float LowGround(float3 rel, float4 ray, float4 X, float4 Y, float2 pix, float dist, float3 world)
{
    float lgm;
    if (LowGroundMap(world, dist, lgm) > 0.5) return lgm;   // (2.2.0-dev.279: the ground's map; the screen's way only without it)
    // 2.2.0-dev.277: the samples in world directions (LgDir), each place's pixel offset from the view ray's affine form
    // (ray + X ox + Y oy along it: Cramer's rule), the depth read there (was 4 pairs along the screen, dev.15)
    float3 xy = cross(X.xyz, Y.xyz), yr = cross(Y.xyz, ray.xyz), rx = cross(ray.xyz, X.xyz);
    float2 acc = 0, lj = LgJit(world);
    float3 Q[2];
    [loop] for (int k = 0; k < 12; ++k) {
        float3 e = LgDir(k, lj);
        [unroll] for (int s = 0; s < 2; ++s) {
            float3 E = rel + (s ? -e : e);
            float dz = dot(E, xy);
            Q[s] = dot(E, rel) > 0 && abs(dz) > 1e-20 ? RelAtPx(ray, X, Y, pix, float2(dot(E, yr), dot(E, rx)) / dz) : 1e5;
        }
        LgPair(rel, Q[0], Q[1], rel + e, rel - e, length(e), acc);
    }
    return LgOf(acc) * (1 - smoothstep(30, 60, dist));
}
float Wetness(float3 rel, float3 n, float4 ray, float4 X, float4 Y, float sgn, float2 pix, float3 alb, float3 world, out float puddle, out float covered, out float pGloss, out float pWater)
{
    puddle = 0; covered = 0; pGloss = 0.95; pWater = 1;
    float up = saturate((n.y - 0.7) * 5) * WetSlopeK(n.y);   // (dev.215: x WetSlope)
    if ((P12.y <= 0 && P11.w <= 0 && RN3.x <= 0) || up <= 0) return 0;
    gRainUpN = n;   // (dev.215)
    float open = RainOpen(world) * (1 - InCabin(world));
    covered = up * (1 - open);   // a floor under a roof: dry (none of the game's own sheen either)
    float mx = max(alb.r, max(alb.g, alb.b)), mn = min(alb.r, min(alb.g, alb.b));
    float col = (mx - mn) / max(mx, 1e-3);
    float green = smoothstep(0.08, 0.25, (alb.g - max(alb.r, alb.b)) / max(alb.g, 1e-3));
    float grey = 1 - saturate(col * 2.5 - 0.2);
    float asph = 1 - smoothstep(0.16, 0.3, Lum(alb));   // dark asphalt (not paving slabs, tiles, kerbs)
    float mat = (1 - green * 0.95) * lerp(P21.y, 1, asph);
    float stn = WetStone(alb);   // (2.2.0-dev.501: brick and stone shine less, fewer mirrors on them)
    mat *= lerp(1, 0.65, stn);
    float wet = saturate(P12.y) * up * open * mat;
    float nz = WetNoise(world.xz / 3.2) * 0.65 + WetNoise(world.xz / 0.9 + 17.3) * 0.35;
    float road = 1 - smoothstep(0.25, 0.65, Lum(alb));   // (1.41: soft, no colourfulness: the texels' detail made grain)
    float thrM = lerp(0.7, 0.42, saturate(RN4.x));   // (1.49: the small ones' size, gloss, water: RN4)
    float pm = smoothstep(thrM, thrM + 0.14, nz) * P11.w, pb = BigPuddle(world);   // P11.w: the small ones
    // (2.1.0 dev.14: only on the flat; more in the low ground, less on humps)
    float flat = FlatK(n.y), lg = 0;
    [branch] if (RN5.z > 0 && flat > 0 && road * (1 - green) * open > 0.01) lg = LowGround(rel, ray, X, Y, pix, length(rel), world);
    puddle = saturate(LowFill(max(pm, pb) * flat, lg, max(P11.w, RN3.x)) * road * (1 - green) * up * open);
    puddle *= 1 - 0.6 * stn;   // (2.2.0-dev.501)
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
    float j = (p4.x + p4.y * 4 + frac(P2.w * 0.618034) * (1 - sCar)) / 16;   // 4x4 pattern (blur pass), shifted every frame (history)
    float flatSun = (!(L2.z & F_SHADOW) && L0.w >= 0) ? G[L0.w].y * G[L0.w].y : 1;
    float3 acc = 0;
    // 2.1.0 (HalfChecker, P39.z): the even samples one frame, the odd ones the next (the blur's history adds them up)
    int gs = P39.z > 0.5 && sCar < 0.5 ? 2 : 1;
    // 2.2.0 (BounceRays, P39.w & 16 / 32): 16 or 24 rays (were 8: noisy with the bounce strong)
    int fl = (int)(P39.w + 0.5), nr = (fl & 32) ? 24 : (fl & 16) ? 16 : 8;
    float gn = (float)nr / gs;
    [loop] for (int a = gs == 2 ? ((int)P2.w & 1) : 0; a < nr; a += gs) {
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
// 2.2.0-dev.67/68: the screen ray's length for a lamp with a shadow map: the whole way with LampScreenDetail or
// LampCarShadows (LampScrMix sorts its hits), else LampScreenWithMap (as before: its hits as they are)
bool LampScrMixOn() { return LampMisc.z > 0 || LampMisc.w > 0.5; }
float LampScrLen(bool hasMap) { return !hasMap ? 1e4 : LampScrMixOn() ? 1e4 : 0; }   // (2.2.0-dev.70: LampScreenWithMap gone)
float LampDetailD() { return max(LampMisc.x, 5); }   // 2.2.0-dev.70: LampDetailDist
// 2.2.0-dev.194: a lamp's soft map shadow (blocker search + filter: 12 reads) only within LampSoftDist and for a lamp giving
// at least LampSoftShare of the pixel's lamp light; else the map's hard one (2 filtered reads)
bool LampSoftOk(float3 rel, float w, float tot)
{
    float sd = min(LampDetailD(), max(LampMisc4.y, 1));
    return dot(rel, rel) < sd * sd && w >= tot * LampMisc4.x;
}
// 2.2.0-dev.68: a map lamp's screen shadow (sv) with its map's (mv): a car's always (the maps have no cars); any other
// only where the map is in shadow too (its shade x LampScreenDetail: the screen's sharp detail inside the map's soft
// shadow; none where the map is lit: the screen's false blocks by thin posts, its shadows in the air, its lamp's own)
float LampScrMix(float sv, float mv, float car)
{
    if (!LampScrMixOn()) return sv * mv;
    float w = max(car * (LampMisc.w > 0.5 ? 1 : 0), saturate((1 - mv) * LampMisc.z));
    return mv * lerp(1, sv, w);
}
float LampVis(PSIn i, float3 rel, float3 n, float3 lampRel, float dd, float4 X, float4 Y, float noise, float maxLen, out float carHit, int nb);
float LampMapVis(float3 world, float3 n, float3 lampPos, float slot, float noise, bool soft);
static bool gHard4 = true;   // 2.2.0-dev.83: the hard map shadow with 4 taps (else 2)
static bool gHistOn;         // 2.2.0-dev.83: PS_LampsH (the static lamps' history) running
// 2.2.0-dev.74: view 43: the strongest lamp's shadow at full size: x map, y penumbra (the detail's ray run), z screen ray, w face state (-1 none)
static float4 gLsDbg = float4(1, 0, 1, -2);
static float gLsSt = -1;
// 2.2.0-dev.69: a lamp's shadow (screen ray and map) at the pixel, the screen ray only where it can change anything: in
// the map's soft shade (LampScreenDetail, the whole way), else a short one (8 m, 6 steps) for the cars only; in the
// map's full shadow none (dev.68 traced the whole way for every map lamp: the lamps' pass +1.5 ms)
// 2.2.0-dev.271: the screen ray's part of LampShadowAtC (mv: the map's shadow there), apart for PS_LampsB2
float LampShadowRay(PSIn i, float3 rel, float3 n, float3 lampRel, float dd, float4 X, float4 Y, float noise, bool ss, bool hasMap, float mv)
{
    float car = 0;
    if (hasMap && LampMisc2.y > 1.5) {   // 2.2.0-dev.73: LampScreenMode 2: the old way, the whole screen ray x the map
        float svo = ss && mv > 0.001 ? LampVis(i, rel, n, lampRel, dd, X, Y, noise, 1e4, car, 2) : 1;
        return svo * mv;
    }
    if (hasMap && LampScrMixOn()) {
        float dD = LampDetailD() * 2;
        if (!ss || mv <= 0.001 || dot(rel, rel) > dD * dD) return mv;   // (2.2.0-dev.70: the screen rays within 2 x LampDetailDist)
        bool pen = mv < 0.999 && LampMisc.z > 0;
        if (!pen && LampMisc.w < 0.5) return mv;
        float sv = LampVis(i, rel, n, lampRel, dd, X, Y, noise, pen ? 1e4 : 8, car, pen ? 2 : 1);
        gLsDbg.y = pen ? 1 : 0.3; gLsDbg.z = sv;
        return LampScrMix(sv, mv, car);
    }
    float sv = ss ? LampVis(i, rel, n, lampRel, dd, X, Y, noise, LampScrLen(hasMap), car, 2) : 1;
    gLsDbg.z = sv;
    return sv * mv;
}
float LampShadowAtC(PSIn i, float3 rel, float3 n, float3 lampRel, float dd, float4 X, float4 Y, float noise, bool ss, float slot, float3 world, bool soft, float mvIn, out float mvOut)
{
    bool hasMap = slot >= 0 && P9.w > 0;
    gLsSt = -1;
    float mv = hasMap ? (mvIn >= 0 ? mvIn : LampMapVis(world, n, lampRel + (world - rel), slot, noise, soft)) : 1;   // (2.2.0-dev.80: mvIn from the history)
    mvOut = mv;
    gLsDbg = float4(mv, 0, 1, hasMap ? gLsSt : -2);
    return LampShadowRay(i, rel, n, lampRel, dd, X, Y, noise, ss, hasMap, mv);
}

float LampShadowAt(PSIn i, float3 rel, float3 n, float3 lampRel, float dd, float4 X, float4 Y, float noise, bool ss, float slot, float3 world, bool soft)
{
    float mo;
    return LampShadowAtC(i, rel, n, lampRel, dd, X, Y, noise, ss, slot, world, soft, -1, mo);
}

float LampVis(PSIn i, float3 rel, float3 n, float3 lampRel, float dd, float4 X, float4 Y, float noise, float maxLen, out float carHit, int nb)
{
    carHit = 0;
    bool wantCar = LampMisc.w > 0.5;   // (2.2.0-dev.68: which hits are cars; dev.69: nb = batches of 6 steps, 1: a short car ray)
    float3 toL = lampRel - rel;
    float L = length(toL);
    toL /= max(L, 1e-4);
    // not the lamp's own fitting (2.2.0-dev.60: 0.6 m + 6 % of the way: the head and its post shadowed its own light);
    // maxLen: a lamp with a shadow map has it for the far shadows: the screen ray only for the contact ones (in the
    // air shadows, from what the screen cannot know the thickness of, came from the long ray)
    float maxT = min(L - (0.6 + 0.06 * L), maxLen);
    if (maxT < 0.2) return 1;
    float3 start = rel + n * 0.05;
    float thick = P9.y + length(rel) * 0.01;
    RayProj rp = ProjSetup(start, toL, i.t1, X, Y, dd);
    float prevT = 0, prevDiff = -1;
    bool alive = true, hit = false;
    // 1.96m: two batches of 6 steps, each unrolled (its 6 depth reads go out together: the march is bound by their
    // latency, see ProjSetup), out between them at a hit or off the screen. 1.96j's [loop] with an exit at every step
    // made each read wait for the last: the lamps' shadows got dearer (bench +2.4 ms), not cheaper.
    [loop] for (int h = 0; h < nb; ++h) {
      [unroll] for (int j = 0; j < 6; ++j) {
        int s = h * 6 + j + 1;
        float f = (s - 1 + noise) / (nb * 6);
        float t = 0.08 + f * f * maxT;   // denser near the pixel (contact), sparser towards the lamp
        float2 dp; float4 rayAt;
        alive = alive && ProjAt(rp, t, i.t1, X, Y, dp, rayAt);
        float2 uv = (i.pos.xy + dp) / Size.xy;
        float d = tDepth.SampleLevel(sPoint, uv, 0).x - rayAt.w;
        alive = alive && all(uv >= 0) && all(uv <= 1) && abs(d) >= 1e-9;   // (SceneDist: off the screen, the sky)
        float diffM = length(start + toL * t) - length(rayAt.xyz / d);
        // in front of a surface within its thickness, or stepped from behind it to in front (the window grows with the step)
        bool h1 = alive && ((diffM > 0.04 + t * 0.01 && diffM < thick) || (prevDiff > 0.04 && diffM <= 0 && prevDiff < thick + 0.5 * (t - prevT)));
        if (wantCar && h1 && carHit == 0) carHit = CarMaskAt(uv);   // (2.2.0-dev.68; dev.300: its own surface)
        hit = hit || h1;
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
        if (v.y > 0) { face = 5; f = float3(0, 1, 0); r = float3(1, 0, 0); u = float3(0, 0, -1); }   // (2.2.0-dev.59: up)
        else { face = 4; f = float3(0, -1, 0); r = float3(1, 0, 0); u = float3(0, 0, 1); }
    } else if (av.x >= av.z) {
        u = float3(0, 1, 0);
        if (v.x > 0) { face = 0; f = float3(1, 0, 0); r = float3(0, 0, -1); } else { face = 1; f = float3(-1, 0, 0); r = float3(0, 0, 1); }
    } else {
        u = float3(0, 1, 0);
        if (v.z > 0) { face = 2; f = float3(0, 0, 1); r = float3(1, 0, 0); } else { face = 3; f = float3(0, 0, -1); r = float3(-1, 0, 0); }
    }
    d = dot(f, v);
    float2 c = float2(dot(r, v), dot(u, v)) / (d * kLsTan);
    uvs = float3(0.5 + 0.5 * c.x, 0.5 - 0.5 * c.y, slot * 6 + face);
    return true;
}

float LsNearOf(float slot) { uint s = (uint)slot; return max(LsNearQ[s >> 2][s & 3], 0.05); }

// 2.2.0-dev.86: the test (the map's depth there >= dr: lit) for the 2 x 2 texels round the point, filtered, in one
// fetch (hardware comparison, s9): a live face holds the depth buffer's z (distance = nr a / (a - z), rising with z:
// z >= a - nr a / dr), a face from the disk distance / the maps' far
SamplerComparisonState sLsCmp : register(s9);
float LsDepthAt(float3 uvs, float2 off, float a, float nr);
float LsCmpAt(float3 uvs, float2 off, float a, float nr, float dr)
{
#ifndef LS_CMP
    // (feature level 10.0: no comparison on texture arrays: two point tests half a texel apart)
    float2 h = float2(0.5, 0.5) / 256;
    return ((LsDepthAt(uvs, off + h, a, nr) >= dr ? 1 : 0) + (LsDepthAt(uvs, off - h, a, nr) >= dr ? 1 : 0)) * 0.5;
#endif
    float2 uv = saturate(uvs.xy + off);
    if (nr < 0) return tLampSMC.SampleCmpLevelZero(sLsCmp, float3(uv, uvs.z), dr / max(LampScr.y, 1));
    float zr = a - nr * a / max(dr, 1e-4);
    return uvs.z >= 999.5 ? tLampSM2.SampleCmpLevelZero(sLsCmp, float3(uv, uvs.z - 1000), zr) : tLampSM.SampleCmpLevelZero(sLsCmp, float3(uv, uvs.z), zr);
}
float LsDepthAt(float3 uvs, float2 off, float a, float nr)
{
    if (nr < 0) return tLampSMC.SampleLevel(sPoint, float3(saturate(uvs.xy + off), uvs.z), 0) * max(LampScr.y, 1);   // (2.2.0-dev.69: a face from the disk)
    float z = uvs.z >= 999.5 ? tLampSM2.SampleLevel(sPoint, float3(saturate(uvs.xy + off), uvs.z - 1000), 0) : tLampSM.SampleLevel(sPoint, float3(saturate(uvs.xy + off), uvs.z), 0);   // (2.2.0-dev.75)
    return nr * a / max(a - z, 1e-6);
}

// 2.2.0-dev.66: the glow's test: cut only by what lies well between the lamp and the point (the ground over a lamp under
// it), never by the lamp's own globe or head: dev.61/62 tested points right at the globe's shell (the view ray ends on
// it), lit or not by a hair, so of two lamps on a post one glowed, then the other, then both, turning round them
float LampMapVisGlow(float3 world, float3 lampPos, float slot)
{
    float3 uvs; float d;
    float sl = floor(slot);
    uint fm = (uint)round((slot - sl) * 4096);   // (2.2.0-dev.70: 2 bits a face: 0 none, 1 / 2 layer 0 / 1, 3 from the disk)
    if (!LsFace(world - lampPos, sl, uvs, d)) return 1;
    uint face = (uint)round(uvs.z - sl * 6);
    uint st = (fm >> (2 * face)) & 3;
    if (st == 0) return 1;
    bool cached = st == 3;
    uvs.z = sl * 6 + face + (st == 2 ? 1000 : 0);   // (2.2.0-dev.75: layer 1 in tLampSM2)
    float lsF = max(LampScr.y, 1);
    float nr = LsNearOf(sl);
    float a = lsF / (lsF - nr);
    float dr = d * 0.7 - 0.3;   // a blocker nearer than this to the lamp
    if (dr <= nr + 0.05) return 1;
    if (cached) nr = -1;
    float2 tx = float2(1.0 / 256, 0);
    return (LsCmpAt(uvs, tx, a, nr, dr) + LsCmpAt(uvs, -tx, a, nr, dr)) * 0.5;   // (2.2.0-dev.86: 2 filtered fetches, were 3 point reads; dev.69: 3, were 5)
}

// Shadow from a lamp's map (1 = lit). soft: blocker search, then a filter as wide as the lamp's size makes the
// penumbra at that distance (sharp at the foot of a post, soft further away); else 4 taps.
float LampMapVis(float3 world, float3 n, float3 lampPos, float slot, float noise, bool soft)
{
    float3 uvs; float d;
    // 2.2.0-dev.19/20: slot + (its finished faces' mask | their front layers' << 5) / 1024: a face not finished yet
    // casts nothing (it held another lamp's map, or half of its own); two layers a face, the front one read
    float sl = floor(slot);
    uint fm = (uint)round((slot - sl) * 4096);   // (2.2.0-dev.70: 2 bits a face: 0 none, 1 / 2 layer 0 / 1, 3 from the disk)
    if (!LsFace(world + n * 0.04 - lampPos, sl, uvs, d)) return 1;
    uint face = (uint)round(uvs.z - sl * 6);
    uint st = (fm >> (2 * face)) & 3;
    gLsSt = st;
    // 2.2.0-dev.425 (LampMapWait, LampMisc5.y): a face not drawn yet gives no light (was: all of it, through decks and
    // walls for the few frames its map took: the user, a street lamp over a road deck lit the tunnel under it a moment)
    if (st == 0) return LampMisc5.y > 0.5 ? 0 : 1;
    bool cached = st == 3;
    uvs.z = sl * 6 + face + (st == 2 ? 1000 : 0);   // (2.2.0-dev.75: layer 1 in tLampSM2)
    float lsF = max(LampScr.y, 1);   // (2.2.0-dev.52: the maps' own far, not the Lamps' radius)
    float nr = LsNearOf(sl);   // (2.2.0-dev.65: the slot's own)
    float a = lsF / (lsF - nr);
    if (cached) nr = -1;   // (LsDepthAt: from tLampSMC)
    float texel = 1.0 / 256;
    float texelW = 2 * kLsTan * d * texel;          // a texel's width at the receiver, m
    float dr = d - (0.03 + d * 0.01 + texelW * 1.5);
    float sn, cs;
    sincos(noise * 6.2832, sn, cs);
    float2x2 rot = float2x2(cs, -sn, sn, cs);
    if (!soft) {
        // 2.2.0-dev.83: 2 taps (as up to dev.79: dev.80's 4 everywhere cost ~1 ms at night), 4 for a lamp giving over a
        // quarter of the strongest's light here (gHard4)
        // 2.2.0-dev.86: filtered fetches (each 2 x 2 texels): 2 for a lamp that matters here, else 1 (were 4 / 2 point reads)
        if (gHard4) return (LsCmpAt(uvs, mul(rot, kPoisson[0]) * 1.2 * texel, a, nr, dr) + LsCmpAt(uvs, mul(rot, kPoisson[8]) * 1.2 * texel, a, nr, dr)) * 0.5;
        return LsCmpAt(uvs, mul(rot, kPoisson[0]) * 0.6 * texel, a, nr, dr);
    }
    float pmax = clamp(LampMisc.y, 1, 12);   // (2.2.0-dev.63: LampShadowBlur; was 12)
    float search = clamp(P9.w * 0.5 / texelW + 1.5, 1.5, pmax + 1.5);
    float bs = 0, bn = 0;
    [unroll] for (int b = 0; b < 6; ++b) {
        float od = LsDepthAt(uvs, mul(rot, kPoisson[b * 2 + 1]) * search * texel, a, nr);
        if (od < dr) { bs += od; bn += 1; }
    }
    if (bn == 0) return 1;
    float db = bs / bn;
    float pen = clamp(P9.w * (dr - db) / max(db, 0.1) / texelW, 1, pmax);   // penumbra, texels
    // 2.2.0-dev.86: filtered fetches (each 2 x 2 texels, bilinear): 6 (were 12 point reads: dev.63), 2 for a penumbra
    // under 2 texels (near the blocker's foot: the edge sharp anyway)
    float lit = 0;
    if (pen < 2) {
        lit = LsCmpAt(uvs, mul(rot, kPoisson[1]) * pen * texel, a, nr, dr) + LsCmpAt(uvs, mul(rot, kPoisson[6]) * pen * texel, a, nr, dr);
        return lit * 0.5;
    }
    [unroll] for (int t = 0; t < 6; ++t) lit += LsCmpAt(uvs, mul(rot, kPoisson[t * 2]) * pen * texel, a, nr, dr);
    return lit / 6;
}

// The pixel's strongest lamp (LampShade leaves it here): its index, its highlight (before shadow), its shadow and
// zone factor. The lamp pass (lower resolution) leaves that highlight out; the sun pass redraws it at full size.
// 1.98e: its whole light (zone factor in, before shadow), and whether it had the screen shadow ray (the split)
static int gBestK;
static float gBestW, gBestVis, gBestZf;
static float3 gBestSpec, gBestC;
static bool gBestSS;

// 2.2.0-dev.80: the static lamps' map shadows kept from frame to frame (a group's "static shadows"): PS_Lamps finds the
// pixel's point in last frame's history (tLsHist, by last frame's camera; the same surface: its distance within 2 %),
// and a static lamp's soft map shadow is taken from there; every pixel works it out again once in LampMisc3.y frames
// (a 2 x 2 pattern) and always without a history. Only the map's part: the screen ray (cars, the detail) every frame.
static uint4 gHist;
static bool gHistOk, gRefresh;
static uint2 gHistOut;
static uint gHistN;
float HistGet(uint id)
{
    [unroll] for (int q = 0; q < 4; ++q)
        if (((gHist.x >> (8 * q)) & 255) == id) return ((gHist.y >> (8 * q)) & 255) / 255.0;
    return -1;
}
void HistPut(uint id, float v)
{
    if (gHistN >= 4) return;
    gHistOut.x |= id << (8 * gHistN);
    gHistOut.y |= (uint)round(saturate(v) * 255) << (8 * gHistN);
    ++gHistN;
}
bool ReprojectOld(float3 world, float sgn, out float2 uv, out float d)
{
    float4 A = tCamOld.Load(int3(0, 0, 0)), B = tCamOld.Load(int3(1, 0, 0)), C = tCamOld.Load(int3(2, 0, 0));
    float3 rel = world - tCamOld.Load(int3(3, 0, 0)).xyz;
    d = length(rel);
    uv = -1;
    float3 c0 = B.xyz, c1 = C.xyz, c2 = -rel, b = -A.xyz;
    float3 c12 = cross(c1, c2);
    float det = dot(c0, c12);
    if (abs(det) < 1e-12) return false;
    uv = float2(dot(b, c12), dot(c0, cross(b, c2))) / det;
    float s = dot(c0, cross(c1, b)) / det;
    return s * sgn > 0 && all(uv > 0) && all(uv < 1);
}

// 2.2.0-dev.267/268 (LampBaked, bake.inc): the map lamps' shadows baked by NewLookBake.exe (version 3, "baked shadows"):
// a hash table of the cells (0.5 m) round the camera, apart by the side their normal faces (+y -y +x -x +z -z: 1..6, a
// board's two faces). Key: the cell counted from BakeO's corner, x | z << 10 | y << 20 | side << 29; Fibonacci hash
// (>> BakeM.z), linear probing; two uint4 a cell: [0] y z: its strongest lamps that light it (up to 4; file index, 16
// bits each), w: their shadow over the cell (2 bits each: 1 lit, 2 an edge: the live one) | its normal (oct) << 8 | the
// always-on lamps' share of the rest << 24; [1] x y: the rest's irradiance (3 halves) | its main direction (oct) << 16
// (in y), z: how much of the rest comes from there (8 bits) | its source << 8 | how many lamps listed << 16.
// A pixel with cells of its surface round it works out the listed lamps' light itself (exactly: its normal, highlights)
// for their share of those cells, the shadow from the bake; the rest's light from the cells; the other baked lamps left
// out (their light is in the rest, or they are dark here). The cars, round them, no cells: every lamp live (BakeModeAt)
Buffer<uint4> tBake : register(t116);
static float3 gBkE = 0, gBkD = float3(0, 1, 0);
static float gBkK = 0, gBkAf = 0;
// the lamps the cells round the pixel list (up to 8): file index (-1 none) and their share of those cells (< 0: an edge
// in one of them: their shadow live)
static float4 gBkI0 = -1, gBkI1 = -1, gBkW0 = 0, gBkW1 = 0;
static bool gBkEdge = false;
// 2.2.0-dev.269: the bake's pre-pass (PS_BakePre, at the lamp pass's size) did BakeModeAt for every pixel: the lamp shaders
// read its results, so the gather's code is not in them (its registers held the whole lamp loop: +0.5 ms). tBkU0 / tBkU1:
// the listed lamps (up to 8): the pixel's mode 1 << 31 | file index << 15 | an edge << 14 | its share (14 bits; 0 none;
// mode 2: all of it); tBkRest: the rest's light (before P8.x, the debug tint in it), w the mode (0 every lamp live).
// (Their registers are the split's t107 .. t109: those are bound only for PS_LampsB)
Texture2D<uint4> tBkU0 : register(t107);
Texture2D<uint4> tBkU1 : register(t108);
Texture2D<float4> tBkRest : register(t109);
// a baked lamp (its file index fi) in the pre-pass's list at p: its share (< 0 an edge; 0 not listed); drop: the pixel is
// in mode 1 (an unlisted baked lamp is in the rest there)
float BakeListed(int3 p, float fi, out bool drop)
{
    uint4 u0 = tBkU0.Load(p), u1 = tBkU1.Load(p);
    drop = (u0.x >> 31) != 0;
    if (fi < 0) return 0;
    uint id = (uint)fi;
    uint4 s0 = ((u0 >> 15) & 65535) == id && (u0 & 16383) != 0 ? u0 : 0;
    uint4 s1 = ((u1 >> 15) & 65535) == id && (u1 & 16383) != 0 ? u1 : 0;
    uint e = s0.x | s0.y | s0.z | s0.w | s1.x | s1.y | s1.z | s1.w;
    uint sv = e & 16383;
    return sv == 0 ? 0 : (((e >> 14) & 1) != 0 ? -1.0 : 1.0) * (sv / 16383.0);
}
float3 BakeOct(uint u)
{
    float2 o = (float2(u & 255, (u >> 8) & 255) - 128) / 127.0;
    float3 v = float3(o.x, 1 - abs(o.x) - abs(o.y), o.y);
    if (v.y < 0) v.xz = float2((1 - abs(o.y)) * (o.x >= 0 ? 1 : -1), (1 - abs(o.x)) * (o.y >= 0 ? 1 : -1));
    return normalize(v);
}
float3 BakeHalf3(uint a, uint b)   // (three halves; ps_4 has no f16tof32: by their bits, no denormals)
{
    uint3 h = uint3(a & 65535, a >> 16, b & 65535);
    float3 v = asfloat(((h & 0x7fff) << 13) + 0x38000000);
    return (h & 0x7c00) != 0 ? v : 0;
}
uint BakeSideOf(float3 n, float3 a)   // (as NewLookBake.exe's Bucket)
{
    if (a.y >= a.x && a.y >= a.z) return n.y >= 0 ? 1 : 2;
    if (a.x >= a.z) return n.x >= 0 ? 3 : 4;
    return n.z >= 0 ? 5 : 6;
}
int BakeFind(int3 c, uint side)   // (its place in the table, -1: none)
{
    uint key = (uint)c.x | ((uint)c.z << 10) | ((uint)c.y << 20) | (side << 29);
    uint h = (key * 2654435761u) >> (uint)BakeM.z, mask = (uint)BakeM.y;
    [loop] for (uint s = 0; s < 32; ++s) {
        uint ix = (h + s) & mask;
        uint k = tBake.Load((int)(ix * 2)).x;
        if (k == key) return (int)ix;
        if (k == 0) break;
    }
    return -1;
}
// the cells round a point, of its surface (their normal near n; the side n faces, else its next one: a normal map's
// tilt): the lamps they list (gBkI, gBkW) and the rest's light turned to n (gBkE: irradiance; gBkD, gBkK: its main
// direction and share; gBkAf: the always-on lamps' share). False: none here
bool BakeGather(float3 world, float3 n)
{
    gBkI0 = -1; gBkI1 = -1; gBkW0 = 0; gBkW1 = 0; gBkE = 0; gBkK = 0; gBkAf = 0; gBkD = n;
    float3 rc = world - BakeC.xyz;
    if (dot(rc.xz, rc.xz) > BakeC.w * BakeC.w) return false;   // (beyond the table)
    float3 p = (world - BakeO.xyz) / BakeO.w - 0.5;
    float3 bf = floor(p);
    float3 f = p - bf;
    int3 b = (int3)bf;
    if (any(b < 0) || b.x > 1022 || b.z > 1022 || b.y > 510) return false;
    float3 an = abs(n);
    uint s1 = BakeSideOf(n, an);
    float3 m1 = s1 <= 2 ? float3(0, 1, 0) : s1 <= 4 ? float3(1, 0, 0) : float3(0, 0, 1);
    uint s2 = BakeSideOf(n, an - m1 * 4);
    float ws = 0, kw = 0, al = 0, aon = 0;
    float3 E = 0, Dv = 0;
    int cnt = 0;
    [loop] for (int c = 0; c < 8; ++c) {
        int3 o = int3(c & 1, (c >> 1) & 1, c >> 2);
        float3 wv = lerp(1 - f, f, (float3)o);
        float wt = wv.x * wv.y * wv.z;
        if (wt <= 0) continue;
        int ix = BakeFind(b + o, s1);
        if (ix < 0) ix = BakeFind(b + o, s2);
        if (ix < 0) continue;
        uint4 e0 = tBake.Load(ix * 2), e1 = tBake.Load(ix * 2 + 1);
        float3 N = BakeOct(e0.w >> 8);
        float w = wt * saturate(dot(n, N) * 1.5 - 0.5);   // (this surface: within ~70 degrees)
        if (w <= 0) continue;
        ws += w;
        // the lamps it lists: their share (an edge in any: negative)
        uint nl = min((e1.z >> 16) & 7, 4);
        [loop] for (uint j = 0; j < nl; ++j) {
            uint id2 = j < 2 ? e0.y : e0.z;
            float id = (float)(((j & 1) != 0 ? id2 >> 16 : id2) & 65535);
            bool ed = ((e0.w >> (2 * j)) & 3) == 2;
            float4 q0 = gBkI0 == id, q1 = gBkI1 == id;
            if (!any(q0) && !any(q1)) {
                if (cnt >= 8) continue;   // (over 8 round one pixel: rare; that one's light here lost)
                q0 = float4(cnt == 0, cnt == 1, cnt == 2, cnt == 3); q1 = float4(cnt == 4, cnt == 5, cnt == 6, cnt == 7);
                gBkI0 = q0 > 0 ? id : gBkI0; gBkI1 = q1 > 0 ? id : gBkI1;
                ++cnt;
            }
            float4 a0 = abs(gBkW0) + q0 * w, a1 = abs(gBkW1) + q1 * w;
            gBkW0 = (gBkW0 < 0 || (q0 > 0 && ed)) ? -a0 : a0;
            gBkW1 = (gBkW1 < 0 || (q1 > 0 && ed)) ? -a1 : a1;
        }
        // the rest's light, turned to this pixel's normal (a normal map): its share from D by n.D, the rest by n.N
        float3 Ec = BakeHalf3(e1.x, e1.y);
        float3 D = BakeOct(e1.y >> 16);
        float k = (e1.z & 255) / 255.0;
        float rN = k * saturate(dot(N, D)) + (1 - k);
        float rn = k * saturate(dot(n, D)) + (1 - k) * saturate(dot(n, N));
        Ec *= min(rn / max(rN, 0.05), 2);
        float le = Lum(Ec);
        E += Ec * w;
        Dv += D * (k * le + 1e-5) * w;
        kw += k * w;
        al += le * w;
        aon += le * w * (e0.w >> 24) / 255.0;
    }
    if (ws < 0.1) { gBkI0 = -1; gBkI1 = -1; gBkW0 = 0; gBkW1 = 0; return false; }
    gBkW0 /= ws; gBkW1 /= ws;
    gBkE = E / ws; gBkK = kw / ws; gBkAf = al > 1e-9 ? aon / al : 0;
    float dl = length(Dv);
    gBkD = dl > 1e-12 ? Dv / dl : n;
    return true;
}
// a baked lamp (its slot) at the pixel: its share of the cells round it that list it (0: none: its light is in their
// rest, or it is dark there); negative: an edge in one of them (its shadow live)
float BakeShare(int k)
{
    float4 bi = BakeI[(uint)k >> 2];
    uint c = (uint)k & 3;
    float fi = c == 0 ? bi.x : c == 1 ? bi.y : c == 2 ? bi.z : bi.w;
    if (fi < 0) return 0;
    return dot((float4)(gBkI0 == fi), gBkW0) + dot((float4)(gBkI1 == fi), gBkW1);
}
// the ground round a car stays live while the cars cast the lamps' shadows (LampCarShadows): within 6 m of one of the 16
// nearest (RC); the bake has no cars in it
bool BakeNearCar(float3 world)
{
    if (LampMisc.w < 0.5) return false;
    [loop] for (int k = 0; k < (int)RN1.z; ++k) { float3 d = world - RC[k * 3].xyz; if (dot(d.xz, d.xz) < 36 && abs(d.y) < 4) return true; }
    return false;
}
// the bake at a pixel (BakeGather done): 0 none (every lamp live: a car or round one, no cells); 1 the bake; 2 the listed
// lamps only (a light zone, a live sphere: a baked lamp out or changed since: no rest, every other lamp live)
int BakeModeAt(float3 world, float3 n, float2 uv, bool zone)
{
    if (BakeM.x < 0.5) return 0;
    if (CarMaskAt(uv) > 0.5 || BakeNearCar(world)) return 0;   // (2.2.0-dev.300: the mask where it is this surface)
    if (!BakeGather(world, n)) return 0;
    bool part = zone;
    int nk = (int)BakeM.w;
    [loop] for (int q = 0; q < nk; ++q) { float3 dk = world - BakeK[q].xyz; if (dot(dk, dk) < BakeK[q].w * BakeK[q].w) part = true; }
    return part ? 2 : 1;
}
// the rest's look at a pixel (as one lamp's in LampShadeX: diffuse; the highlight from its main direction for its share),
// before the lamps' day scale and P8.x
// 2.2.0-dev.294: a lamp's highlight (PBR): the new paint's own lobes there
float3 LampSpecK(float3 n, float3 V, float3 l, float4 Sp, float pa, float3 albedo)
{
    return gPN > 0.5 ? PaintNewLobes(n, V, l, albedo) : PbrSpecK(n, V, l, PbrF0(Sp), pa) * PbrMatteK(Sp);
}
float3 BakeShade(float3 n, float3 V, float3 albedo, float3 oneMinus, float4 Sp, float power, bool spec, float ndv)
{
    float3 l = gBkD;
    float ndl = saturate(dot(n, l));
    float pa = PbrAlpha(power);
    float3 c = gBkE * albedo * oneMinus * 0.318310;
    if (P16.x > 0.5) c *= PbrDiffK(n, V, l, pa);
    if (ndl > 0 && gBkK > 0.01 && PerfT() != 10) {
        float3 sTerm = 0;
        if (P16.x > 0.5) sTerm = LampSpecK(n, V, l, Sp, pa, albedo);
        else if (spec) {
            float3 H = normalize(V + l);
            float ndh = saturate(dot(n, H));
            float vdh = saturate(dot(V, H));
            float sp = exp2(log2(min(ndh + 0.0001, 1)) * power) * (power + 1) * 0.039789;
            sp /= saturate(max(ndv, ndl) * vdh) + 0.0013;
            float fr = saturate(1 - vdh);
            float f5 = fr * fr * fr * fr * fr;
            sTerm = (Sp.rgb + oneMinus * Sp.w * f5) * sp;
        }
        // (E = its irradiance at n; its share from l as one lamp: Lc x n.l = k E; n.l under 0.1 eased out)
        c += gBkE * gBkK * sTerm * saturate(ndl * 10);
    }
    return c;
}

float3 LampShadeX(float3 world, float3 n, float3 V, float3 albedo, float3 oneMinus, float4 Sp, float power, bool spec, float2 uv,
                 bool shadows, bool maps, PSIn i, float3 rel, float dd, float4 X, float4 Y, float noise, int mode, int bake);
float3 LampShade(float3 world, float3 n, float3 V, float3 albedo, float3 oneMinus, float4 Sp, float power, bool spec, float2 uv,
                 bool shadows, bool maps, PSIn i, float3 rel, float dd, float4 X, float4 Y, float noise)
{
    return LampShadeX(world, n, V, albedo, oneMinus, Sp, power, spec, uv, shadows, maps, i, rel, dd, X, Y, noise, 0, 0);
}
// 2.2.0-dev.123: mode 2 (the split, PS_LampsA): the 4 strongest are not shadowed here: their index (+ 512 if the screen
// ray is due; negative: the pixel's strongest) and light are left in these for PS_LampsB, and kept out of the sum
static float4 gDefIds = 0;
static float3 gDefC0 = 0, gDefC1 = 0, gDefC2 = 0, gDefC3 = 0;
// 2.2.0-dev.122: lite (a literal true: compiled out): the 4 strongest get the map's hard shadow, no soft search, no
// screen ray: a smaller shader (fewer registers: more pixels at once) - PS_LampsLite, PerfTest 12
// 2.2.0-dev.268: bake (a literal: the bake's variants PS_LampsBk, PS_LampsABk; the others carry none of its work).
// dev.269: 1 the pre-pass's results (PS_BakePre), 2 the gather here as in dev.268 (PS_LampsBk0, PS_LampsABk0: test 23)
float3 LampShadeX(float3 world, float3 n, float3 V, float3 albedo, float3 oneMinus, float4 Sp, float power, bool spec, float2 uv,
                 bool shadows, bool maps, PSIn i, float3 rel, float dd, float4 X, float4 Y, float noise, int mode, int bake)
{
    bool lite = mode == 1;
    gDefIds = 0; gDefC0 = 0; gDefC1 = 0; gDefC2 = 0; gDefC3 = 0;
    float3 sum = 0;
    gBestK = -1; gBestW = 0; gBestVis = 1; gBestZf = 1; gBestSpec = 0; gBestC = 0; gBestSS = false;
    // the 4 strongest lamps of the pixel get soft shadows (map + screen), the rest the map's hard shadow
    // (1.96: in vectors and named variables, not arrays: indexed at run time those live in scratch memory on AMD)
    // (2.2.0-dev.270: their places (were bl0 .. bl3: 12 floats through the loop) read again by index: LampP(k) - camPos,
    // exact; PS_LampsA 61 -> 57 temps)
    float3 bc0 = 0, bc1 = 0, bc2 = 0, bc3 = 0;
    float4 bw = 0, bs = -1, bst = 0;   // (2.2.0-dev.80: bst: static)
    float4 bk = 0;   // (2.2.0-dev.123: their indices)
    bool pick = shadows || maps;
    float3 camPos = world - rel;
    float range2 = P8.z * P8.z;
    // lamps from the map are switched off by day (key light: about 6 by day in this game)
    float day = LampDayF();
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
    // 2.2.0-dev.267/268 (LampBaked): the cells here: the rest's light (the always-on lamps' share by day too); the lamps
    // they list below, with the bake's shadow; the other baked lamps left out (1). A zone or a live sphere: no rest (2)
    int bkm = 0;
    if (bake == 2) bkm = BakeModeAt(world, n, uv, (zIn | zSoft) != 0);   // (an if: ?: works out both sides)
    gBkEdge = false;
    float3 bkC = 0;
    if (bkm == 1) bkC = BakeShade(n, V, albedo, oneMinus, Sp, power, spec, ndv) * lerp(mapScale, 1, gBkAf);
    // dev.269: the pre-pass's rest (and debug tint) the sum's start (Lum is linear: allW as before)
    int3 bkp = int3(i.pos.xy, 0);
    if (bake == 1) sum = tBkRest.Load(bkp).rgb;
    int2 tile = clamp(int2(uv * float2(LampN.yz)), 0, LampN.yz - 1);
    bool cut = P23.w > 0.5;   // 1.96j: LampTileDepth
    uint4 ta = cut ? tTileC.Load(int3(tile, 0)) : tTileA.Load(int3(tile, 0)), tb = cut ? tTileD.Load(int3(tile, 0)) : tTileB.Load(int3(tile, 0));
    // (2.2.0-dev.275 had PerfTest 25 / 26 / 27 here: at most 8 / 2 / 0 lamps in range a pixel; at full res (5.5 ms) the
    // loop cost 0.93 ms in all, lamps past 8 only 0.08: the count is not the cost; taken out in dev.276 (A's 1 register))
    [loop] for (int w = 0; w < 8; ++w) {
      uint4 tv = w < 4 ? ta : tb;
      int wc = w & 3;
      uint m = wc == 0 ? tv.x : wc == 1 ? tv.y : wc == 2 ? tv.z : tv.w;
      [loop] while (m != 0) {
        uint b = m & (~m + 1);   // the lowest bit left
        m ^= b;
        int k = w * 32 + (int)(asuint((float)b) >> 23) - 127;
        // (2.2.0-dev.120: its place, radius and shape first; its colour and aim read only when the point is in its range)
        float4 LP = LampP(k), LX = LampX(k), LA4 = LampA(k);
        // 2.2.0-dev.268: a baked lamp the cells here list: for its share of them (the others' rest has it); lit in them:
        // no shadow to work out (not one of the 4 strongest's soft ones); an edge: the live one. Not listed: in the rest
        float bkS = 1;
        bool bkLit = false;
        if (bake != 0 && (((uint)LP.w >> 19) & 1) != 0) {
            float sh = 0;
            bool drop = false;
            if (bake == 1) {   // (dev.269: the address + (k >> 30), always 0: else fxc reads them once before the loop and holds 8 registers through it)
                float4 bi = BakeI[(uint)k >> 2];
                uint bc = (uint)k & 3;
                sh = BakeListed(int3(bkp.x + (k >> 30), bkp.y, 0), bc == 0 ? bi.x : bc == 1 ? bi.y : bc == 2 ? bi.z : bi.w, drop);
            }
            else if (bkm != 0) { sh = BakeShare(k); drop = bkm == 1; }
            if (sh == 0) { if (drop) continue; }
            else { bkLit = sh > 0; gBkEdge = gBkEdge || !bkLit; bkS = bake == 1 || bkm == 1 ? abs(sh) : 1; }
        }
        bool shaped = LA4.x + LA4.y > 0;
        float4 LD = shaped ? LampD(k) : 0;
        float3 LPn = shaped ? LampNearA(LA4, LP.xyz, LD, world) : LP.xyz;   // (2.2.0-dev.13: a sign's nearest point)
        float3 d = LPn - world;
        float r2 = dot(d, d);
        if (r2 > (LX.y > 0 ? LX.y * LX.y : range2)) continue;
        float4 LC = LampC(k);
        if (!shaped) LD = LampD(k);
        // zones: only the light of the same side of every zone wall (LC.w = the zones the lamp is in)
        uint lm = (uint)LC.w, la = (uint)LP.w >> 1;   // zones it is in, zones that act on it
        if (((zIn ^ lm) & la & ~zSoft) != 0) continue;   // a wall between (the point well inside or outside a zone)
        float zf = bkS;   // (2.2.0-dev.268: a baked one's share)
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
        float3 Lc = LC.rgb * (LampWindow(LX, LD, r2, l, LampSpill(LC)) / (r2 + 0.25)) * (LampFades(LP.w) ? mapScale : 1);   // irradiance at normal incidence
        if (max(Lc.r, max(Lc.g, Lc.b)) < 1e-5) continue;   // off (map lamps by day) or too far: nothing to add
        if (LampMisc2.x > 0) {   // 2.2.0-dev.70: LampCutoff: a dim tail left out (faded in over 2x: no edge), no BRDF, no shadow
            float cf = saturate((Lum(Lc) / LampMisc2.x - 1) / max(LampMisc5.z, 1));   // (2.2.0-dev.431: LampCutoffSoft: faded in from cut-off x (1 + it), smooth)
            if (cf <= 0) continue;
            Lc *= cf * cf * (3 - 2 * cf);
        }
        float3 brdf = albedo * oneMinus * 0.318310, sTerm = 0;
        float pa = PbrAlpha(power);
        if (P16.x > 0.5) brdf *= PbrDiffK(n, V, l, pa);
        if (PerfT() == 10) {}   // (2.2.0-dev.87: a test: no specular)
        else if (P16.x > 0.5) { sTerm = LampSpecK(n, V, l, Sp, pa, albedo); brdf += sTerm; }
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
        // 2.2.0-dev.269: a baked lamp lit in the cells keeps its place among the 4 strongest as live (-2: no shadow worked
        // out); dev.268 took it out of them, and a weaker lamp got the soft shadow in its place
        float bsl = bake == 1 && bkLit ? -2 : slot;
        float lw = Lum(contrib);
        if (lw > gBestW) { gBestW = lw; gBestK = k; gBestSpec = Lc * sTerm * ndl; gBestZf = zf; gBestC = contrib; gBestVis = 1; gBestSS = false; }   // (2.2.0-dev.88: its shadow from here on: below)
        if (pick && !(bake == 2 && bkLit)) {
            float wv = min(min(bw.x, bw.y), min(bw.z, bw.w));
            // the one left out (this lamp, or the weakest of the 4 it replaces) gets the hard map shadow
            float3 oc = contrib, ol = LPn - camPos;
            float os = bsl;
            if (lw > wv && ((((uint)LP.w >> 21) & 1) == 0 || slot < 0)) {   // (2.2.0-dev.79: a simplified lamp (LampFullCount): the map's hard shadow; dev.84: one with no map yet still one of the 4 here (its screen ray), else its light went through walls)
                int wi = bw.x == wv ? 0 : bw.y == wv ? 1 : bw.z == wv ? 2 : 3;   // (the first weakest)
                float4 sel = float4(wi == 0, wi == 1, wi == 2, wi == 3);
                oc = wi == 0 ? bc0 : wi == 1 ? bc1 : wi == 2 ? bc2 : bc3;
                ol = LampP((int)dot(bk, sel)).xyz - camPos;   // (2.2.0-dev.270)
                os = dot(bs, sel);
                if (wi == 0) bc0 = contrib;
                else if (wi == 1) bc1 = contrib;
                else if (wi == 2) bc2 = contrib;
                else bc3 = contrib;
                bw = sel > 0 ? lw : bw;
                bs = sel > 0 ? bsl : bs;
                bk = sel > 0 ? (float)k : bk;
                bst = sel > 0 ? (float)(((uint)LP.w >> 22) & 1) : bst;
            }
            // 2.2.0-dev.88: the strongest lamp here may take this hard shadow (a simplified one is never one of the 4 soft
            // ones): its shadow kept (gBestVis), as the split takes the strongest's light out of the sum with it; it was 1,
            // so its whole light came off a sum that had it shadowed: below zero, black blots (puddles: its highlight)
            // 2.2.0-dev.392 (the user: a tunnel's lamps lit a car on the grass above it, now and then): a lamp over 1 m below
            // the pixel always gets it (its ceiling, the ground between: weak ones under 3 % of a near street lamp went
            // through unshadowed, and many of them added up); one with no map there gives nothing when that weak
            bool below = ol.y < rel.y - 1;
            if (os < 0 && below && Lum(oc) <= gBestW * 0.03 && Lum(oc) < gBestW) oc = 0;
            if (os >= 0 && (Lum(oc) > gBestW * 0.03 || below) && PerfT() != 9) {
                gHard4 = Lum(oc) > gBestW * 0.25;
                float hv = LampMapVis(world, n, ol + camPos, os, noise, false);
                if (Lum(oc) == gBestW) { gBestVis = hv; gBestSS = false; }
                oc *= hv;
                gHard4 = true;
            }   // (2.2.0-dev.70: not for a lamp giving under 3 % of the strongest)
            sum += oc;
        } else sum += contrib;
      }
    }
    // the 4 strongest: soft shadows (1.96: a loop, not 4 copies of both shadow searches: a smaller shader)
    // 1.96j: a lamp giving under LampShadowMin of the pixel's lamp light gets no screen shadow ray (its shadow could
    // darken the pixel by that share at most: not seen; the 12 depth reads per lamp are the lamps' dearest part)
    float allW = Lum(sum) + bw.x + bw.y + bw.z + bw.w + Lum(bkC);   // (dev.267: + the baked light: a weak live lamp's share of it all)
    if (pick)
        [loop] for (int q3 = 0; q3 < 4; ++q3) {
            float4 sel = float4(q3 == 0, q3 == 1, q3 == 2, q3 == 3);
            float w3 = dot(bw, sel);
            if (w3 > 0) {
                float3 c3 = q3 == 0 ? bc0 : q3 == 1 ? bc1 : q3 == 2 ? bc2 : bc3;
                float3 l3 = LampP((int)dot(bk, sel)).xyz - camPos;   // (2.2.0-dev.270)
                float s3 = dot(bs, sel);
                if (bake == 1 && s3 < -1.5) {   // (2.2.0-dev.269: a baked lamp lit there: no shadow)
                    sum += c3;
                    if (w3 == gBestW) { gBestVis = 1; gBestSS = false; }
                    continue;
                }
                bool ss3 = shadows && w3 >= allW * P29.w;
                if (mode == 2) {   // (2.2.0-dev.123: left for PS_LampsB)
                    float idv = dot(bk, sel) + 1 + (ss3 ? 512 : 0);
                    bool isB = w3 == gBestW;
                    gDefIds += sel * (isB ? -idv : idv);
                    gDefC0 = q3 == 0 ? c3 : gDefC0; gDefC1 = q3 == 1 ? c3 : gDefC1;
                    gDefC2 = q3 == 2 ? c3 : gDefC2; gDefC3 = q3 == 3 ? c3 : gDefC3;
                    if (isB) gBestSS = ss3;
                    continue;
                }
                bool st3 = gHistOn && s3 >= 0 && dot(bst, sel) > 0.5;   // (2.2.0-dev.80: a static lamp: its map shadow kept)
                uint id3 = (uint)floor(max(s3, 0)) + 1;
                float mvIn = st3 && gHistOk && !gRefresh ? HistGet(id3) : -1, mvOut;
                // 2.2.0-dev.116 (LampSoftShadows, LampMisc2.w): soft (blocker search + filter) only for the N strongest of
                // the 4 (a kept static shadow is soft anyway); the others the map's hard one (and the screen ray as before)
                float rank3 = dot(float4(bw > w3), 1);
                bool soft3 = (LampSoftOk(rel, w3, allW) && rank3 < LampMisc2.w) || mvIn >= 0;   // (dev.194: LampSoftOk)
                gHard4 = true;
                float vis = lite || PerfT() == 7 ? (s3 >= 0 ? LampMapVis(world, n, l3 + camPos, s3, noise, false) : 1)   // (2.2.0-dev.87: tests)
                          : LampShadowAtC(i, rel, n, l3, dd, X, Y, noise, ss3 && PerfT() != 8, s3, world, soft3, mvIn, mvOut);
                if (lite || PerfT() == 7) mvOut = vis;
                if (st3 && (soft3 || dot(rel, rel) >= LampDetailD() * LampDetailD())) HistPut(id3, mvOut);   // (dev.116: a hard one not kept as the soft)   // (2.2.0-dev.22: the soft search within 30 m only; dev.69: LampShadowAt)
                sum += c3 * vis;
                if (w3 == gBestW) { gBestVis = vis; gBestSS = ss3; }
            }
        }
    sum += bkC;   // (2.2.0-dev.267)
    // (LampBaked 2: where: green the bake, its shadows all from it; yellow: a lamp's edge (its shadow live); blue: a zone or
    // a live sphere (the listed lamps only); red live; added: the split takes its strongest off this)
    if (bake == 2 && BakeM.x > 1.5) sum += bkm == 0 ? float3(0.04, 0, 0) : bkm == 2 ? float3(0, 0.012, 0.04) : gBkEdge ? float3(0.03, 0.03, 0) : float3(0, 0.04, 0.01);
    return sum;
}

// One lamp's light at a point (LampShade's maths, for the sun pass at full size): irradiance x (diffuse + highlight) x n.l,
// before its shadow and zone factor. diff false: the highlight alone (1.98e: was LampSpecOne).
float3 LampOne(int k, float3 world, float3 n, float3 V, float3 albedo, float3 oneMinus, float4 Sp, float power, bool spec, bool diff)
{
    float4 LP = LampP(k), LC = LampC(k), LX = LampX(k), LD = LampD(k);
    float3 d = LampNear(k, LP.xyz, LD, world) - world;
    float r2 = dot(d, d);
    float3 l = d * rsqrt(max(r2, 1e-6));
    float ndl = saturate(dot(n, l));
    if (ndl <= 0) return 0;
    float day = LampDayF();
    float3 Lc = LC.rgb * (LampWindow(LX, LD, r2, l, LampSpill(LC)) / (r2 + 0.25)) * (LampFades(LP.w) ? lerp(1, P8.w, day) : 1);
    if (LampMisc2.x > 0) {   // 2.2.0-dev.432: LampCutoff here too, as in the lamp pass (the strongest lamp at full size had none:
        // its light ran out to the tiles' edge, a sharp circle; the user: the cut-off's fade softened the inside only)
        float cf = saturate((Lum(Lc) / LampMisc2.x - 1) / max(LampMisc5.z, 1));
        if (cf <= 0) return 0;
        Lc *= cf * cf * (3 - 2 * cf);
    }
    float pa = PbrAlpha(power);
    float3 brdf = diff ? albedo * oneMinus * 0.318310 : 0;
    if (P16.x > 0.5) brdf = brdf * PbrDiffK(n, V, l, pa) + LampSpecK(n, V, l, Sp, pa, albedo);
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
// 2.2.0-dev.116 (LampShadowReuse, LampMisc2.z): the 4 texels round the pixel all of its strongest lamp, all of this
// surface, and their shadow of it the same (all lit or all in shadow): the sun pass takes it as it is, not its soft
// search again at full size (only the penumbra's edges are worked out again: the lamps' dearest part in the sun pass)
static bool gRestEven;
// 2.2.0-dev.274 (LampBestHalf): the strongest's shadow (B.z) averaged over the texels of its lamp (weights as the
// light's), and whether every one of them worked it out whole (soft + its ray: B.x + 0.25, PS_LampsB)
static float gRestVis = 1;
static bool gRestHalf = false;
float3 LampRestAt(PSIn i, float3 rel, float3 n, float4 X, float4 Y, float sg, out float4 best, out float conf)
{
    float2 sz = P10.zw;
    float2 p = i.t0.xy * sz - 0.5;
    float2 f = frac(p);
    int2 b = (int2)floor(p);
    float tol = 0.015 * length(rel) + 0.08;
    float4 L[4], B[4];
    float W[4], Cf[4];
    float wm = -1;
    best = 0; conf = 0;
    // (2.2.0-dev.256: halos round the cars at half size, the user: a car's texels lit the road beside it and the road's the
    // car's edges (dotted). By the car mask (t120): a texel of the other kind counts for nothing; none of this kind: whole)
    bool meCar = CarMaskAt(i.t0.xy) > 0.5;   // (2.2.0-dev.300: by its depth: a pole in front of a car was the car's kind)
    [unroll] for (int k = 0; k < 4; ++k) {
        int2 o = int2(k & 1, k >> 1);
        int2 t = clamp(b + o, int2(0, 0), (int2)sz - 1);
        L[k] = tLampLight.Load(int3(t, 0));
        float kindK = (CarMaskAt((t + 0.5) / sz) > 0.5) == meCar ? 1 : 0;
        B[k] = tLampBest.Load(int3(t, 0));
        float2 tc = (t + 0.5) * Size.xy / sz;   // the texel's centre in this pass's pixels (where the lamp pass's ray went)
        float2 dp = tc - i.pos.xy;
        float3 rt = normalize(i.t1.xyz + X.xyz * dp.x + Y.xyz * dp.y) * (sg * L[k].w);   // its point, from the camera
        float wd = exp2(-abs(dot(rt - rel, n)) / tol);
        float3 nt = normalize(tNormal.SampleLevel(sPoint, (t + 0.5) / sz, 0).xyz * 2 - 1);   // (by uv, as the lamp pass read it)
        float wn = saturate(dot(n, nt));
        wn *= wn; wn *= wn;
        float wb = (o.x ? f.x : 1 - f.x) * (o.y ? f.y : 1 - f.y);
        W[k] = (wb + 0.02) * wd * (wn + 0.05) * kindK;
        // (2.2.0-dev.115: by the normal too: a thin bright edge (a kerb's top, a ledge) had texels on its plane's line but
        // facing elsewhere: their light, in half-size blocks that came and went, the user; such a pixel is worked out whole)
        Cf[k] = wd * saturate(wn * 3) * kindK;
        conf = max(conf, Cf[k]);
        if (W[k] > wm) { wm = W[k]; best = B[k]; }
    }
    float3 acc = 0;
    float ws = 0;
    float vlo = 2, vhi = -1;
    int nEven = 0;
    float vacc = 0;
    bool hAll = true;
    [unroll] for (int k2 = 0; k2 < 4; ++k2) {
        bool same = abs(B[k2].x - best.x) < 0.5;
        float w = same ? W[k2] : 0;
        acc += L[k2].rgb * w;
        ws += w;
        vacc += B[k2].z * w;
        if (w > 0 && frac(B[k2].x) < 0.1) hAll = false;
        if (same && Cf[k2] > 0.5) { vlo = min(vlo, B[k2].z); vhi = max(vhi, B[k2].z); ++nEven; }
    }
    gRestEven = LampMisc2.z > 0.5 && nEven == 4 && vhi - vlo < 0.03;   // (2.2.0-dev.120: out of the menu, held 0)
    gRestVis = ws > 1e-20 ? vacc / ws : 1;
    gRestHalf = hAll && ws > 1e-20;
    return ws > 1e-20 ? acc / ws : 0;
}

// Which lamps light which part of the screen: one pixel per screen tile, 256 bits (a lamp each). A lamp's light is a
// sphere (the light radius); it reaches the tile when the sphere is inside all four side planes of the tile's view
// pyramid. This frame's camera (record at t28) and view rays, so nothing lags behind when the camera turns.
struct TileOut { uint4 a : SV_Target0; uint4 b : SV_Target1; uint4 c : SV_Target2; uint4 d : SV_Target3; uint4 e : SV_Target4; uint4 f : SV_Target5; };
// 1.98f: the depth cut's first step, one pixel per 8 x 8 block of the depth buffer (4 x 4 of them a tile): its surfaces'
// nearest and furthest distance and whether it has sky. PS_Tiles read all 1024 pixels of its tile one after another in
// a single thread (3600 threads at 1440p: each read waited for the last); here 64 reads go out together in many pixels.
// 2.2.0-dev.120: + which depth bins hold a surface: 32 bins on a log scale 0.5 .. 1000 m (each ~27 % deeper than the
// last), as a mask: z = sky + 2 x its high 16 bits, w = its low 16 (floats: exact). PS_Tiles keeps a lamp for a tile's
// surfaces only when its light sphere's depth span meets an occupied bin: a tile with a post in front and the street's
// end behind had every lamp down the street between them (the per-pixel loop then read and dropped each one)
uint LampBin(float d) { return (uint)clamp(log2(max(d, 0.5) * 2) * (32.0 / 10.966), 0, 31); }   // (log2(2000) = 10.966)
float4 PS_TileZ(PSIn i) : SV_Target0
{
    float4 Xf = ddx(i.t1) / 8, Yf = ddy(i.t1) / 8;
    uint dw, dh;
    tDepth.GetDimensions(dw, dh);
    int2 pb = int2(i.pos.xy) * 8;
    float4 t00 = i.t1 - Xf * 3.5 - Yf * 3.5;
    float dmin = 1e9, dmax = 0, sky = 0;
    uint occ = 0;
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
            occ |= surf ? 1u << LampBin(lq) : 0u;
        }
    return float4(dmin, dmax, sky + 2 * (float)(occ >> 16), (float)(occ & 0xFFFF));
}

TileOut PS_Tiles(PSIn i)
{
    float3 X = ddx(i.t1.xyz) * 0.5, Y = ddy(i.t1.xyz) * 0.5;
    // 1.96j: the tile's surfaces' nearest and furthest distance (every pixel of its 32 x 32 in the depth buffer): a lamp
    // whose light sphere lies wholly nearer or further reaches none of them (a wall's tile: not the 100 lamps down the
    // street behind it). Exact: the per-pixel range check in LampShade is the same sphere. 1.98f: from PS_TileZ (t90).
    float dmin = 1e9, dmax = 0;
    bool skyIn = false;
    uint occ = 0;   // (2.2.0-dev.120: the occupied depth bins, PS_TileZ)
    if (P23.w > 0.5) {
        int2 zb = int2(i.pos.xy) * 4;
        [unroll] for (int q = 0; q < 16; ++q) {
            float4 z = tTileZ.Load(int3(zb + int2(q & 3, q >> 2), 0));
            dmin = min(dmin, z.x); dmax = max(dmax, z.y);
            uint zs = (uint)z.z;
            skyIn = skyIn || (zs & 1) != 0;
            occ |= ((zs >> 1) << 16) | (uint)z.w;
        }
    }
    bool bins = PerfT() == 11;   // (2.2.0-dev.122: a test now: they saved nothing in the bench)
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
    // 2.2.0-dev.274 (LampTileCone, LampMisc4.w): the sphere round the tile's surfaces (its 4 corner rays and the centre's
    // between the nearest and the furthest surface), for the spots' cones below (only with the depth cut: the C / D set)
    bool coneCut = cut && LampMisc4.w > 0.5 && dmax >= dmin;
    float3 sC = 0;
    float sR = 0;
    if (coneCut) {
        float3 n0 = normalize(r0), n1 = normalize(r1), n2 = normalize(r2), n3 = normalize(r3);
        sC = normalize(c) * (0.5 * (dmin + dmax));
        float rr = max(max(length(n0 * dmin - sC), length(n0 * dmax - sC)), max(length(n1 * dmin - sC), length(n1 * dmax - sC)));
        rr = max(rr, max(max(length(n2 * dmin - sC), length(n2 * dmax - sC)), max(length(n3 * dmin - sC), length(n3 * dmax - sC))));
        sR = rr * 1.01 + 0.05;
    }
    [loop] for (int w = 0; w * 32 < cnt; ++w) {
        uint word = 0, wordC = 0, wordG = 0;
        int k1 = min(cnt, w * 32 + 32);
        // 1.98f: 8 lamps at a time, their 16 reads first (out together: one at a time, each waited for the last)
        [loop] for (int k0 = w * 32; k0 < k1; k0 += 8) {
            float4 LPk[8], LXk[8], LCk[8], LDk[8], LAk[8];
            [unroll] for (int j = 0; j < 8; ++j) {
                int kj = min(k0 + j, k1 - 1);
                LPk[j] = LampP(kj); LXk[j] = LampX(kj); LCk[j] = LampC(kj);
                LDk[j] = coneCut ? LampD(kj) : 0; LAk[j] = coneCut ? LampA(kj) : 0;   // (2.2.0-dev.274)
            }
            [unroll] for (int j2 = 0; j2 < 8; ++j2) {
                int k = k0 + j2;
                float3 rel = LPk[j2].xyz - cam;
                float2 xk = LXk[j2].yz;
                float rk = xk.x;
                float Rk = rk > 0 ? rk : R;
                // 2.2.0-dev.79: where its light falls under LampCutoff (LampShade drops it there: irradiance <= its
                // brightest channel / (r^2 + 0.25), x the map lamps' day scale): the surfaces' sets only that far (a dim
                // lamp, 0.04 a window's, lit 7 m and was worked out over the Lamps' whole radius); the glow's as before
                float mc = max(LCk[j2].r, max(LCk[j2].g, LCk[j2].b)) * max(1, P8.w);
                float Rs = LampMisc2.x > 0 ? min(Rk, sqrt(max(mc / LampMisc2.x - 0.25, 1e-4))) : Rk;
                float dl = length(rel);
                // 2.2.0-dev.274 (LampTileCone): a spot lights nothing past its cone (LampWindow: dot(-l, d) > w, d as it
                // is: the cosine w / |d| about d / |d|); a sign's light comes from its rectangle's nearest point, so its
                // cone's tip is set back along the axis by its half diagonal / tan: every point's cone lies inside. The
                // test (a cone against a sphere): the sphere's centre off the axis further than its radius beyond the
                // cone's side, or wholly behind the tip, or past the reach: none of the tile's surfaces lit. Exact as
                // a cut (conservative); the lamp's dot and glow keep their own sets (A / B, E / F)
                bool inCone = true;
                float dlen = length(LDk[j2].xyz);
                float ca = dlen > 1e-6 ? LDk[j2].w / dlen : 0;
                if (coneCut && ca > 0.02 && ca < 0.9999 && frac(LCk[j2].w) == 0) {   // (dev.413: not a spot with light outside its cone)
                    float sa = sqrt(1 - ca * ca);
                    float3 ax = LDk[j2].xyz / dlen;
                    float hd = length(LAk[j2].xy);
                    float hb = hd * ca / sa;
                    float3 tv = sC - (rel - ax * hb);
                    float v1 = dot(tv, ax);
                    float dc = ca * sqrt(max(dot(tv, tv) - v1 * v1, 0)) - v1 * sa;
                    inCone = !(dc > sR || v1 < -sR || v1 > sR + Rs + hb + hd);
                }
                if (k < k1 && dot(p0, rel) > -Rs && dot(p1, rel) > -Rs && dot(p2, rel) > -Rs && dot(p3, rel) > -Rs) {
                    word |= 1u << (uint)(k & 31);
                    uint b0 = LampBin(dl - Rs), b1 = LampBin(dl + Rs);
                    uint span = (b1 >= 31 ? 0xFFFFFFFFu : (2u << b1) - 1) & ~((1u << b0) - 1);
                    if (!cut || (dl - Rs < dmax && dl + Rs > dmin && (!bins || (occ & span) != 0) && inCone)) wordC |= 1u << (uint)(k & 31);
                }
                // (2.2.0-dev.126: by the glow's own radius: LampGlow lights the air out to the Lamps' radius (or the lamp's
                // glow radius, never more), not the lamp's light radius: a lamp with a smaller light radius had its glow
                // cut off at the tiles that radius reached: a box round it, the user)
                float Rg = max(Rk, R);
                if (k < k1 && xk.y <= 0.5 && dl - Rg < gEnd + Rg && dot(p0, rel) > -Rg && dot(p1, rel) > -Rg && dot(p2, rel) > -Rg && dot(p3, rel) > -Rg)
                    wordG |= 1u << (uint)(k & 31);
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

// 2.2.0-dev.526 (LampTilesCS 788; feature level 11 only, else PS_TileZ + PS_Tiles as before): both in one compute pass.
// One group of 16 x 16 threads a 32 x 32 tile. Each thread takes 2 x 2 pixels into its 8 x 8 block's nearest / furthest
// distance, depth bins and sky (groupshared atomics); the blocks go to t90's texture as PS_TileZ wrote them (the CPU's
// hidden lamps read it). Then each thread tests one lamp (256 at most) with PS_Tiles' tests unchanged (PS_Tiles ran all
// 256 one after another in one pixel), its bit ORed into the tile's 24 words: the same 6 tile textures (t31 / t32,
// t81 .. t84) for the lamp passes, the glow and the editor. The view ray as the camera record has it (t28: A + B u + C v)
RWTexture2D<uint4> uTileA : register(u0);
RWTexture2D<uint4> uTileB : register(u1);
RWTexture2D<uint4> uTileC : register(u2);
RWTexture2D<uint4> uTileD : register(u3);
RWTexture2D<uint4> uTileE : register(u4);
RWTexture2D<uint4> uTileF : register(u5);
RWTexture2D<float4> uTileZ : register(u6);
groupshared uint gsBMin[16], gsBMax[16], gsBOcc[16], gsBSky[16];
groupshared uint gsTW[24];   // the tile's words: 0 .. 7 the lamps' (A, B), 8 .. 15 the surfaces' (C, D), 16 .. 23 the glow's (E, F)
[numthreads(16, 16, 1)]
void CS_Tiles(uint3 gid : SV_GroupID, uint3 tid : SV_GroupThreadID, uint ti : SV_GroupIndex)
{
    float4 A = tCamPrev.Load(int3(0, 0, 0)), B = tCamPrev.Load(int3(1, 0, 0)), C = tCamPrev.Load(int3(2, 0, 0));
    float2 tn = float2(LampN.yz);
    bool cut = P23.w > 0.5;
    uint dw, dh;
    tDepth.GetDimensions(dw, dh);
    if (ti < 16) { gsBMin[ti] = asuint(1e9); gsBMax[ti] = 0; gsBOcc[ti] = 0; gsBSky[ti] = 0; }
    if (ti < 24) gsTW[ti] = 0;
    GroupMemoryBarrierWithGroupSync();
    uint bi = (tid.y >> 2) * 4 + (tid.x >> 2);   // the thread's 8 x 8 block in the tile
    if (cut) {
        float bmin = 1e9, bmax = 0;
        uint bocc = 0, bsky = 0;
        [unroll] for (int q = 0; q < 4; ++q) {
            int2 p = int2(gid.xy) * 32 + int2(tid.xy) * 2 + int2(q & 1, q >> 1);
            bool ok = p.x < (int)dw && p.y < (int)dh;
            float2 uq = (float2(p) + 0.5) / (tn * 32);   // (as PS_TileZ's rays: its target is 4 x the tiles)
            float4 tq = A + B * uq.x + C * uq.y;
            float dq = tDepth.Load(int3(min(p, int2(dw, dh) - 1), 0)).x - tq.w;
            bool surf = ok && abs(dq) >= 1e-9;
            bsky = ok && !surf ? 1u : bsky;
            float lq = length(tq.xyz / (surf ? dq : 1));
            bmin = surf ? min(bmin, lq) : bmin;
            bmax = surf ? max(bmax, lq) : bmax;
            bocc |= surf ? 1u << LampBin(lq) : 0u;
        }
        InterlockedMin(gsBMin[bi], asuint(bmin));   // (positive floats: their bits order as the values)
        InterlockedMax(gsBMax[bi], asuint(bmax));
        InterlockedOr(gsBOcc[bi], bocc);
        InterlockedOr(gsBSky[bi], bsky);
    }
    GroupMemoryBarrierWithGroupSync();
    if (cut && (tid.x & 3) == 0 && (tid.y & 3) == 0)
        uTileZ[gid.xy * 4 + (tid.xy >> 2)] = float4(asfloat(gsBMin[bi]), asfloat(gsBMax[bi]), (float)gsBSky[bi] + 2 * (float)(gsBOcc[bi] >> 16), (float)(gsBOcc[bi] & 0xFFFF));
    float dmin = 1e9, dmax = 0;
    bool skyIn = false;
    uint occ = 0;
    if (cut)
        [unroll] for (int b = 0; b < 16; ++b) {
            dmin = min(dmin, asfloat(gsBMin[b])); dmax = max(dmax, asfloat(gsBMax[b]));
            skyIn = skyIn || gsBSky[b] != 0;
            occ |= gsBOcc[b];
        }
    bool bins = PerfT() == 11;
    // the tile's centre ray and its corner rays (PS_Tiles: i.t1 and ddx / ddy of it over the tiles, halved)
    float2 uc = (float2(gid.xy) + 0.5) / tn;
    float4 t1 = A + B * uc.x + C * uc.y;
    float3 X = B.xyz / tn.x * 0.5, Y = C.xyz / tn.y * 0.5;
    float dd = tDepth.Load(int3(min(int2(uc * float2(dw, dh)), int2(dw, dh) - 1), 0)).x - t1.w;
    float sg = abs(dd) > 1e-9 ? sign(dd) : -1;
    float3 c = sg * t1.xyz;
    float3 r0 = sg * (t1.xyz - X - Y), r1 = sg * (t1.xyz + X - Y), r2 = sg * (t1.xyz + X + Y), r3 = sg * (t1.xyz - X + Y);
    float3 p0 = normalize(cross(r0, r1)), p1 = normalize(cross(r1, r2)), p2 = normalize(cross(r2, r3)), p3 = normalize(cross(r3, r0));
    p0 *= sign(dot(p0, c)); p1 *= sign(dot(p1, c)); p2 *= sign(dot(p2, c)); p3 *= sign(dot(p3, c));
    float3 cam = tCamPrev.Load(int3(3, 0, 0)).xyz;
    float R = P8.z;
    float gEnd = skyIn || !cut ? 300 : min(dmax, 300);
    int cnt = min(LampN.x, 256);
    bool coneCut = cut && LampMisc4.w > 0.5 && dmax >= dmin;
    float3 sC = 0;
    float sR = 0;
    if (coneCut) {
        float3 n0 = normalize(r0), n1 = normalize(r1), n2 = normalize(r2), n3 = normalize(r3);
        sC = normalize(c) * (0.5 * (dmin + dmax));
        float rr = max(max(length(n0 * dmin - sC), length(n0 * dmax - sC)), max(length(n1 * dmin - sC), length(n1 * dmax - sC)));
        rr = max(rr, max(max(length(n2 * dmin - sC), length(n2 * dmax - sC)), max(length(n3 * dmin - sC), length(n3 * dmax - sC))));
        sR = rr * 1.01 + 0.05;
    }
    int k = (int)ti;
    if (k < cnt) {   // (PS_Tiles' tests for lamp k, as they are)
        float4 LPk = LampP(k), LXk = LampX(k), LCk = LampC(k);
        float4 LDk = coneCut ? LampD(k) : 0, LAk = coneCut ? LampA(k) : 0;
        float3 rel = LPk.xyz - cam;
        float2 xk = LXk.yz;
        float rk = xk.x;
        float Rk = rk > 0 ? rk : R;
        float mc = max(LCk.r, max(LCk.g, LCk.b)) * max(1, P8.w);
        float Rs = LampMisc2.x > 0 ? min(Rk, sqrt(max(mc / LampMisc2.x - 0.25, 1e-4))) : Rk;
        float dl = length(rel);
        bool inCone = true;
        float dlen = length(LDk.xyz);
        float ca = dlen > 1e-6 ? LDk.w / dlen : 0;
        if (coneCut && ca > 0.02 && ca < 0.9999 && frac(LCk.w) == 0) {
            float sa = sqrt(1 - ca * ca);
            float3 ax = LDk.xyz / dlen;
            float hd = length(LAk.xy);
            float hb = hd * ca / sa;
            float3 tv = sC - (rel - ax * hb);
            float v1 = dot(tv, ax);
            float dc = ca * sqrt(max(dot(tv, tv) - v1 * v1, 0)) - v1 * sa;
            inCone = !(dc > sR || v1 < -sR || v1 > sR + Rs + hb + hd);
        }
        uint w = (uint)k >> 5, bit = 1u << ((uint)k & 31);
        if (dot(p0, rel) > -Rs && dot(p1, rel) > -Rs && dot(p2, rel) > -Rs && dot(p3, rel) > -Rs) {
            InterlockedOr(gsTW[w], bit);
            uint b0 = LampBin(dl - Rs), b1 = LampBin(dl + Rs);
            uint span = (b1 >= 31 ? 0xFFFFFFFFu : (2u << b1) - 1) & ~((1u << b0) - 1);
            if (!cut || (dl - Rs < dmax && dl + Rs > dmin && (!bins || (occ & span) != 0) && inCone)) InterlockedOr(gsTW[8 + w], bit);
        }
        float Rg = max(Rk, R);
        if (xk.y <= 0.5 && dl - Rg < gEnd + Rg && dot(p0, rel) > -Rg && dot(p1, rel) > -Rg && dot(p2, rel) > -Rg && dot(p3, rel) > -Rg)
            InterlockedOr(gsTW[16 + w], bit);
    }
    GroupMemoryBarrierWithGroupSync();
    if (ti == 0) {
        int2 o = int2(gid.xy);
        uTileA[o] = uint4(gsTW[0], gsTW[1], gsTW[2], gsTW[3]);
        uTileB[o] = uint4(gsTW[4], gsTW[5], gsTW[6], gsTW[7]);
        uTileC[o] = uint4(gsTW[8], gsTW[9], gsTW[10], gsTW[11]);
        uTileD[o] = uint4(gsTW[12], gsTW[13], gsTW[14], gsTW[15]);
        uTileE[o] = uint4(gsTW[16], gsTW[17], gsTW[18], gsTW[19]);
        uTileF[o] = uint4(gsTW[20], gsTW[21], gsTW[22], gsTW[23]);
    }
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
    float4 SX;       // 2.2.0-dev.322: x: our maps hold every still caster (kept 0 + the caster list): the far check only for casters outside the finer map; dev.326: yz the camera's spot in map 0, w the chosen square's half (0: all of it)
    float4 SX2;      // 2.2.0-dev.328: x: ShadowCarSunSize (the sun's size for the shadows on the car; 0: the sharpest); dev.329: y: ShadowCarSmooth (half-size texels)
    float4 CR[3];    // 2.2.0-dev.331: the car's own map: its rows (x, y, depth), as SM
    float4 CS;       // its on (x), texel (m), depth per metre, 1 / half
};
Texture2D<float> tSunSM : register(t57);
Texture2D<float> tSunC1 : register(t64);
Texture2D<float> tSunC1Cars : register(t65);
Texture2D<float> tSunC2Cars : register(t66);
Texture2D<float> tSunFar2 : register(t61);
Texture2D<float> tSunFar3 : register(t62);
Texture2D<float> tSunCar : register(t48);   // 2.2.0-dev.331: the car's own map (CR, CS)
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
// 2.2.0-dev.397: the sun at a point in the air (the shafts, MarchShafts): our cascades, the finest that holds it (one
// tap); past them the game's map (SkipGameShadows leaves it empty only inside ours; not with our sun: it points
// elsewhere); x our clouds' shadow there
float ShaftVisOurs(float3 w, float3 toSun)
{
    float v = 1;
    bool found = false;
    [loop] for (int q = 0; q < 4; ++q) {
        if (q >= (int)SP2.w) break;
        float3 c = SsCoord(q, w);
        if (max(abs(c.x), abs(c.y)) < 0.97) { v = SsCmp(q, c.xy * float2(0.5, -0.5) + 0.5, c.z - SC[q].z * 0.3); found = true; break; }
    }
    if (!found && (L2.z & F_SHADOW) && SP4.w < 0.5) v = SunVisibility(w);
    return v * CloudShadow(w, toSun, sWrap);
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
        // 2.2.0-dev.324: is that caster in map k already (map k holds something at its depth within 1.5 of k2's texels
        // of its spot)? Then map k's own answer stands: k2's coarse staircase of it past its real edge was the saw teeth
        // (dev.322 left out every caster inside map k: kept 1-3 lack some buildings, their shadows came by cascades)
        {
            float3 cc = SsCoord(k, world - SL.xyz * bm);
            bool inK = max(abs(cc.x), abs(cc.y)) < 0.97;
            if (inK && k == 0 && SX.x > 0.5) continue;   // (dev.325: map 0 is kept and full (dev.322/323): as dev.323)
            if (inK) {
                float2 uvc = cc.xy * float2(0.5, -0.5) + 0.5;
                // (dev.325: wider: the triangles came back; a coarse texel's depth is far off on steep parts; a missing
                // building leaves the ground there, metres further along the sun)
                float rr = SC[k2].y * 2.0, tolZ = (max(2.0, SC[k2].y * 10) + bm * 0.05) * SC[k].z;
                bool have = false;
                [unroll] for (int t = 0; t < 5; ++t) {
                    float2 o = t == 0 ? float2(0, 0) : mul(rot, kVogel16[t * 3]) * rr;
                    if (SsDepth(k, uvc + float2(o.x, -o.y) * (0.5 * SC[k].w)) < cc.z + tolZ) have = true;
                }
                if (have) continue;
            }
        }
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
// 2.2.0-dev.320 (ShadowNoiseInWorld, SD[2].z): the taps' rotation and the cascade band's dither from the map texel the
// point lies in (+ the frame's step), not from the screen pixel: the user saw the shadows' soft edges move a little as the
// camera moved (a screen-fixed noise pattern sliding over the world, the smoothing's history half lost while moving)
float WNoise(float2 cxy)
{
    float2 t = floor((cxy * 0.5 + 0.5) * SP2.x);
    return frac(52.9829189 * frac(dot(t, float2(0.06711056, 0.00583715))) + P2.w * 0.618034);
}
// 2.1.0 (SunMaskHalf): par 0 / 1: the even / odd 8 of the 16 taps (the caster search, the penumbra's disk) this frame,
// the other 8 the next (PS_SunTemporal averages them); -1: all 16
float4 SunMaskAt0(float4 ray, float depth, float3 gN, float3 nG, float noise, float3 camPos, int par, float car = 0)
{
    // 2.2.0-dev.327 (the user: the shadows on the car grainy; the car must be the best thing on screen): on the car all 16
    // taps every frame, and the penumbra of the real sun (Sun size for shadows widens it only off the car)
    int ts = (par >= 0 && car <= 0) ? 2 : 1, tn = 16 / ts, tb = ts > 1 ? max(par, 0) : 0;
    float dd = depth - ray.w;
    if (abs(dd) < 1e-9) return float4(1, 0, 0, -1);
    float3 rel = ray.xyz / dd;
    if (length(rel) > 3000.0) return float4(1, 0, 0, -1);
    float3 world = rel + camPos;
    float3 n = dot(gN, nG) > 0.5 ? gN : nG;    // the surface's own normal; at edges (no good derivative) the G-buffer's
    // 2.2.0-dev.228: on a car's paint the G-buffer's normal (smooth, as the paint is shaded): its flat triangles (the
    // derivatives') turned away from a low sun one by one: the body in a net of shadowed triangles (the user's debug views)
    if (car > 0) n = nG;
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
        // 2.2.0-dev.326 (the user: the near cascade's edge jumps): map 0 is kept (dev.322), moved in ~8 m steps; where it
        // is chosen: a square SX.w of it around the camera now (SX.yz), moving every frame, always inside it
        if (q == 0 && SX.w > 0) e = max(abs(c.x - SX.y), abs(c.y - SX.z)) / SX.w;
        float lim = 1 - (SP.z * 0.5 + 3 * SC[q].y) * SC[q].w;
        if (e < lim) {
            float b = saturate((e - lim * 0.85) / (lim * 0.15));
            if (frac((SD[2].z > 0.5 ? WNoise(c.xy) : noise) * 7.31 + 0.37) < b) { band = 1; continue; }   // (dev.320: in the world)   // the next one this frame (the smoothing blends them)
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
    if (car > 0) lift += 0.06 / tex;   // (dev.228: + 6 cm off the paint: the map holds its flat triangles, not this curve)
    // 2.2.0-dev.251 (the user: dots / ripple on the cars at sunrise and sunset): a low sun along the paint: the map's flat
    // triangles and this smooth curve part by centimetres times 1 / ndl: lifted, biased, its plane flatter there
    float graze = car * saturate((0.45 - ndl) / 0.4);
    lift += graze * 0.10 / tex;
    // the receiver's plane: metres of depth (along the sun) per metre along the map's right and up
    float2 grad = clamp(float2(dot(n, SR.xyz), dot(n, SU.xyz)) / max(ndl, 0.05), -8, 8);
    grad *= 1 - graze * 0.5;   // (dev.251)
    if (SD[2].z > 0.5) noise = WNoise(SsCoord(k, world).xy);   // (dev.320)
    float sn, cs;
    sincos(noise * 6.2831853, sn, cs);
    float2x2 rot = float2x2(cs, -sn, sn, cs);
    // 1) the casters around: 16 taps over the widest penumbra searched (in the next cascade when it spans many texels)
    // 2.2.0-dev.330 (the user: the wing's shadow on the deck blotchy; only the global Sun size for shadows changed it):
    // the search is as wide as the widest penumbra (x the sun size): its 16 taps over metres missed the thin wing most
    // of the time (lit) and hit it now and then (shadow). On the car: scaled to the car's own sun size (0: 2 texels)
    float searchM = max(SP.z * 0.5 * (car > 0 ? 0.00925 * SX2.x / max(SP.x, 1e-6) : 1), tex * 2);
    int ks = (searchM > 24 * tex && k + 1 < (int)SP2.w && only < 0 && car <= 0) ? k + 1 : k;   // (dev.325: not on the car: a big sun size searched it in the coarse map: its shadow pixelated)
    float3 c0 = SsCoord(ks, world + n * SC[ks].y * lift);
    float2 uvS = c0.xy * float2(0.5, -0.5) + 0.5;
    float biasS = SC[ks].y * 1.5 + car * 0.05 + graze * 0.08;   // (dev.228; dev.251: + the low sun's)
    // 2.2.0-dev.323: map 0 is kept since dev.322 (SD[0] no longer 0): its 2 cm texels shifted by 100 m x the sun's move
    // put the search on the car's own curved surface (blocky acne on the car): 20 m reach there, none on the car
    float reachS = ks == 0 ? (car > 0 ? 0 : min(SP4.z * 0.5, 20)) : SP4.z * 0.5;
    float2 shS = SD[ks].xy * reachS;                               // (the sun's move since the map: see above)
    float searchR = searchM + SD[ks].w * reachS;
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
    float penM = max(blockerM * (car > 0 ? 0.00925 * SX2.x : SP.x), SP.y);   // (dev.327: the real sun's on the car; dev.328: ShadowCarSunSize)                       // the penumbra's full width
    float rf = min(penM * 0.5, searchM);
    int kf = (rf > 24 * tex && k + 1 < (int)SP2.w && only < 0) ? k + 1 : k;
    float2 shF = SD[kf].xy * blockerM;                             // where those casters' shadow is now
    if (bN > tn - 0.5 && ks == k && length(shF - shS) + rf < searchR * 0.9) return float4(0, blockerM, ndl, k);   // (dev.325: only when searched in this map: a coarse one's full cover is blocky)   // covered all around: full shadow
    // 2) the map compared over the penumbra's disk (in the next cascade when that disk spans many texels)
    float texF = SC[kf].y;
    float3 cf = SsCoord(kf, world + n * texF * lift);
    float2 uvF = cf.xy * float2(0.5, -0.5) + 0.5;
    float r = max(rf, texF * (SD[3].z > 0 ? SD[3].z : 0.75));   // (dev.321 ShadowEdgeMinTexels: the staircase of the map's texels, drawn out into teeth on a surface the sun grazes, smoothed)
    float acc = 0;
    [loop] for (int t0 = 0; t0 < tn; ++t0) {
        int t = t0 * ts + tb;
        float2 o = mul(rot, kVogel16[t]) * r + shF;
        float zt = cf.z + (dot(grad, o) - texF - graze * 0.06) * SC[kf].z;   // (dev.251: - the low sun's bias on paint)
        acc += SsCmp(kf, uvF + float2(o.x, -o.y) * (0.5 * SC[kf].w), zt);
    }
    float v = acc / tn;
    // 1.61: casters here (a post, a tree) and still a far building this cascade lost: the wider ones asked as well
    // (1.53 asked them only where this one had nothing at all around)
    if (v > 0.02 && only < 0) {
        float3 fc = SsFarCheck(k, world, n, lift, rot, 4.0, grad);   // (dev.324: was max(4, 2 x blockerM): a building behind a nearer one, missing here, left a lit cut; the check above keeps the near one's own)
        if (fc.z >= 0 && fc.x < v) return float4(fc.x, fc.y, ndl, fc.z);
    }
    return float4(v, blockerM, ndl, k);
}

// 2.2.0-dev.331: the player's car's own map (sunshadow.inc CsFrame): 3.5 mm texels along the sun round the car: its
// shadow on anything (itself, the ground). PCSS as SunMaskAt's: casters searched over the penumbra of 6 m at the car's sun
// size (ShadowCarSunSize), then the map compared over that penumbra. 1: not in it, or nothing of the car between
float CarMapVis(float3 world, float3 n, float ndl, float2x2 rot, int ts, int tn, int tb)
{
    if (CS.x < 0.5 || ndl <= 0) return 1;
    float tex = CS.y, zpm = CS.z;
    float4 q = float4(world + n * tex * (2.0 + 3.0 * (1 - ndl)), 1);
    float3 c = float3(dot(CR[0], q), dot(CR[1], q), dot(CR[2], q));
    if (max(abs(c.x), abs(c.y)) > 0.98) return 1;
    float2 uv = c.xy * float2(0.5, -0.5) + 0.5;
    float2 grad = clamp(float2(dot(n, SR.xyz), dot(n, SU.xyz)) / max(ndl, 0.05), -8, 8);
    float sunK = 0.00925 * SX2.x;
    float rs = max(sunK * 6 * 0.5, tex * 3), bSum = 0, bN = 0;
    [loop] for (int s0 = 0; s0 < tn; ++s0) {
        float2 o = mul(rot, kVogel16[s0 * ts + tb]) * rs;
        float zp = c.z + dot(grad, o) * zpm;
        float st = tSunCar.SampleLevel(sPoint, uv + float2(o.x, -o.y) * (0.5 * CS.w), 0);
        if (st < zp - tex * 1.5 * zpm) { bSum += zp - st; bN += 1; }
    }
    if (bN < 0.5) return 1;
    float blockerM = bSum / bN / zpm;
    float r = max(blockerM * sunK * 0.5, tex * 1.0), acc = 0;
    [loop] for (int t0 = 0; t0 < tn; ++t0) {
        float2 o = mul(rot, kVogel16[t0 * ts + tb]) * r;
        float zt = c.z + (dot(grad, o) - tex) * zpm;
        acc += tSunCar.SampleCmpLevelZero(sSunCmp, uv + float2(o.x, -o.y) * (0.5 * CS.w), zt);
    }
    return acc / tn;
}
float4 SunMaskAt(float4 ray, float depth, float3 gN, float3 nG, float noise, float3 camPos, int par, float car = 0)
{
    float4 r = SunMaskAt0(ray, depth, gN, nG, noise, camPos, par, car);
    if (CS.x < 0.5 || r.x <= 0) return r;
    float dd = depth - ray.w;
    if (abs(dd) < 1e-9) return r;
    float3 world = ray.xyz / dd + camPos;
    float3 n = (dot(gN, nG) > 0.5 && car <= 0) ? gN : nG;
    float ndl = dot(n, -SL.xyz);
    if (SD[2].z > 0.5) noise = WNoise(float2(dot(CR[0], float4(world, 1)), dot(CR[1], float4(world, 1))));   // (fixed in the world, as dev.320)
    float sn, cs;
    sincos(noise * 6.2831853, sn, cs);
    float2x2 rot = float2x2(cs, -sn, sn, cs);
    int ts = (par >= 0 && car <= 0) ? 2 : 1;
    float v = CarMapVis(world, n, ndl, rot, ts, 16 / ts, ts > 1 ? max(par, 0) : 0);
    r.x = min(r.x, v);
    return r;
}
// 1.25: the mask is made at half the frame's resolution (SP3: the mask's size, the frame's). Its texel p stands for the
// frame's pixel p x 2 (its top left one; at full resolution p itself): that pixel's depth and normal, and the view ray
// there (the ray is affine on screen: moved from the texel's centre along its derivatives).
int SsScale() { return SP3.z > SP3.x * 3 ? 4 : SP3.z > SP3.x * 1.5 ? 2 : 1; }   // (2.2.0-dev.191: 4 at night, MoonMaskQuarter)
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
    float pmz = abs(tPaintMask.SampleLevel(sPoint, uv, 0)), pdz = depth - ray.w, pdm = pmz - ray.w;
    float car = pmz > 0 && abs(pdz) > 1e-9 && abs(pdm) > 1e-9 && abs(length(ray.xyz / pdm) - length(ray.xyz / pdz)) < length(ray.xyz / pdz) * 0.01 + 0.03 ? 1 : 0;   // (2.2.0-dev.228: the paint (bound for this pass); dev.300: only where it is this surface)
    return SunMaskAt(ray, depth, gN, nG, Ign(i.pos.xy), camPos, ((int)P39.w & 1) ? ((int)P2.w & 1) : -1, car);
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
        // 2.2.0-dev.321 (the user: the shadows move a little with the camera; gone with ShadowSmoothing 0): the history was
        // read from the nearest texel (up to half a texel off every frame, the same way while moving: the shadow dragged
        // along). Now its 4 texels around, bilinear, each only if its distance agrees; and fewer frames kept while it moves
        float2 pt = (uv + (0.5 - 0.5 / SsScale()) / SP3.xy) * SP3.xy - 0.5;
        int2 b0 = int2(floor(pt));
        float2 fr = pt - b0;
        float hx = 0, hf = 0, hw = 0;
        [unroll] for (int q = 0; q < 4; ++q) {
            int2 o = int2(q & 1, q >> 1);
            float4 h = tSunHist.Load(int3(clamp(b0 + o, 0, pmax), 0));
            float w = (o.x ? fr.x : 1 - fr.x) * (o.y ? fr.y : 1 - fr.y);
            if (h.y < 64 || abs(h.w - pd) >= pd * 0.02 + 0.08) w = 0;
            hx += h.x * w; hf += fmod(h.y, 64) * w; hw += w;
        }
        if (hw > 0.05) {
            hx /= hw; hf /= hw;
            float moved = length(pt - float2(p));                     // texels of the mask this point moved since
            frames = min(hf + 1, lerp(32, 4, saturate(moved * 0.5)));
            v = lerp(clamp(hx, mn, mx), r.x, max(1 / frames, 1 - SP.w));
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
    // 2.2.0-dev.312 (the user: blocks and dot grids in the car's sun shadow at sunrise / sunset): on the paint (as PS_SunMask)
    // the smooth G-buffer normal: the facet normal failed the N.L test against the mask's (smooth) one at a low sun, and the
    // fallback below ran without the car's care (facet normal, no lift / bias: whole facets lit or shaded, a static noise
    // rotation: dots)
    float pmz = abs(tPaintMask.SampleLevel(sPoint, i.t0.xy, 0)), pdm = pmz - i.t1.w;
    float car = pmz > 0 && abs(pdm) > 1e-9 && abs(length(i.t1.xyz / pdm) - dist) < dist * 0.01 + 0.03 ? 1 : 0;
    if (car > 0) n = nG;
    float ndl = dot(n, -SL.xyz);
    int sc = SsScale();
    int2 p0 = q / sc, odd = q - p0 * sc;
    int2 pmax = int2(SP3.xy) - 1;
    float tol = 0.02 + dist * 0.004, sg = dd > 0 ? 1 : -1;
    // 2.2.0-dev.329 (the user: the shadows on the car grainy even with dev.327/328: leaves' fine pattern the taps cannot
    // average): on the car (paint or car mask) the mask blurred over its neighbours on the car's surface (Gaussian over
    // ShadowCarSmooth half-size texels; the same surface by its plane and its N.L)
    int cr = (int)(SX2.y + 0.5);
    if (cr > 0 && max(car, CarHere(i.t0.xy, i.t1, dist)) > 0) {
        float a2 = 0, w2 = 0, cs2 = 9, sig2 = 2 * (cr * sc * 0.6) * (cr * sc * 0.6);
        [loop] for (int by = -cr; by <= cr + 1; ++by) {
            [loop] for (int bx = -cr; bx <= cr + 1; ++bx) {
                int2 p = clamp(p0 + int2(bx, by), int2(0, 0), pmax);
                float4 h = tSunHist.Load(int3(p, 0));
                if (h.y < 64) continue;
                float2 dp = float2(p * sc - q);
                float3 rs = i.t1.xyz + X.xyz * dp.x + Y.xyz * dp.y;
                float3 ps = normalize(rs) * (sg * h.w);
                float w = exp(-dot(dp, dp) / sig2) * saturate(2 - abs(dot(ps - rel, n)) / (tol * 2)) * saturate(1 - abs(h.z - ndl) * 2);
                if (w <= 0) continue;
                a2 += h.x * w; w2 += w;
                cs2 = min(cs2, floor(h.y / 64) - 1);
            }
        }
        if (w2 > 0.05) return float2(a2 / w2, cs2);
    }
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
    if (wsum > 0.05 && (vmax - vmin < SP4.x || car > 0)) return float2(acc / wsum, casc);   // (dev.312: on the paint the smoothed texels even at an edge)
    float4 r = SunMaskAt(i.t1, depth, gN, nG, IgnStill(i.pos.xy), camPos, -1, car);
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
Texture2D<uint2> tDropAtlas : register(t73);
Texture2D<float4> tDropS : register(t74);
Texture2D<float4> tDropV : register(t75);
Texture2D<float2> tDropTrail : register(t76);   // (2.2.0-dev.91: x a fresh run's track, y its old track: CarRainTrack)
Texture2D<float> tDropDens : register(t104);   // 2.2.0-dev.95: the drops' share of the paint per 16 mm (carrain.inc): far away
Texture2D<float4> tRivMap : register(t103);    // 2.2.0-dev.283: the rivulets (carrain.inc g_crChan: a path's nearest point, its way, half width)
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
// 2.2.0-dev.305b (the user: saw-tooth squares along the skirt in view 37): the shape map read 2 x 2 (bilinear over the
// texels holding body) for the surface test; the 1 cm texels' steps were the teeth
float CarMapDS(int pl, float2 p)
{
    float2 lo = pl == 0 ? float2(-1.2, -2.8) : pl <= 2 ? float2(-2.8, -1.0) : float2(-1.2, -1.0);
    float2 hi = pl == 0 ? float2(1.2, 2.8) : pl <= 2 ? float2(2.8, 2.0) : float2(1.2, 2.0);
    if (any(p < lo) || any(p > hi)) return 1;
    float2 f = CrAtlas(pl, p) * 0.4 - 0.5, fl = floor(f), w = f - fl;
    int2 b = int2(fl);
    float sum = 0, ws = 0;
    [unroll] for (int k = 0; k < 4; ++k) {
        int2 o = int2(k & 1, k >> 1);
        float d = tCarMap.Load(int3(clamp(b + o, int2(0, 0), int2(799, 899)), 0));
        float wk = (o.x ? w.x : 1 - w.x) * (o.y ? w.y : 1 - w.y);
        if (d < 0.99999) { sum += d * wk; ws += wk; }
    }
    return ws > 0.2 ? sum / ws : 1;
}
// 2.2.0-dev.305b: how far the surface test may miss on a surface leaning away from the face (1 cm texels x its slope)
float CarMapTol(int pl, float3 nl)
{
    float3 N = pl == 0 ? float3(0, 1, 0) : pl == 1 ? float3(1, 0, 0) : pl == 2 ? float3(-1, 0, 0) : pl == 3 ? float3(0, 0, 1) : float3(0, 0, -1);
    float c = max(dot(nl, N), 0.1);
    return 0.04 + 0.008 * min(sqrt(max(1 - c * c, 0)) / c, 8);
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
// 2.2.0-dev.92: the beads at a point of the player's car (shared by PS_Sun and the reflections' apply): a fresh run's
// track (tiny droplets), its old one (a sparse chain it left), the mist (the film's fine beads, two sizes, seen up close;
// blown off the top and the front at speed); oR: from the bead's centre, sR: how resolved, wR: its weight
float CarMistAmt(int pl, float trail, float oldT)
{
    float b = pl == 0 ? P28.y : pl <= 2 ? P28.z : P28.w;
    return P40.y * P40.z * (1 - b) * (1 - saturate(oldT * 1.6)) * (1 - saturate(trail * 2));
}
// 2.2.0-dev.93: a bead layer's place, off its grid (they stood in rows, like a repeated texture, the user): each layer
// turned its own way, its lattice bent by a slow wave (the cells' spacing uneven)
// 2.2.0-dev.93: a drop smaller than the pixel: its share of the pixel (it was its true area, 1 / Rs^2: at the usual
// camera distance the drops all but vanished, the user; a real one glints well above its size): 1 / Rs^1.2
float DropSpread(float Rs) { return pow(Rs, 1.2); }
// 2.2.0-dev.102 (CarDropsFar, P41.z): far away a drop drawn bigger (up to x it, from a pixel of 1.2 mm to 6 mm of paint):
// at the chase camera they were sub-pixel, averaged away
float DropGrow(float pxs) { return 1 + (max(P41.z, 1) - 1) * smoothstep(0.0012, 0.006, pxs); }
// 2.2.0-dev.104 (CarDropsFarMax, P41.w): a drop grown far away, at most to that radius (a bigger one stays as it is);
// dev.105: the radius in the screen's pixels (as mm it hid them again far away: they keep a size on the screen)
float DropFarR(float r, float pxs) { float cap = (P41.w > 0 ? P41.w : 1.0) * pxs; return r * min(DropGrow(pxs), max(1, cap / r)); }
float2 BeadWarp(float2 p, float cell, float salt)
{
    float a = salt * 2.39996, ca = cos(a), sa = sin(a);
    float2 q = float2(ca * p.x - sa * p.y, sa * p.x + ca * p.y) / cell;
    q += 0.45 * float2(sin(q.y * 0.71 + salt + sin(q.x * 0.37)), sin(q.x * 0.63 - salt + sin(q.y * 0.43)));
    q += 0.25 * float2(sin(q.y * 1.93 + salt * 3.1), sin(q.x * 2.17 - salt * 1.7));
    return q * cell;
}
float2 DropMetric(float2 o);   // (2.2.0-dev.305b: below)
float CarBeadAt(float2 pp, float pxs, float trail, float oldT, float mist, out float2 oR, out float sR, out float wR)
{
    oR = 0; sR = saturate(1.6 - pxs / 0.0012); wR = 1 - smoothstep(0.003, 0.009, pxs);
    float dR = trail > 0.08 ? Bead(BeadWarp(pp, 0.005, 5.1), 0.005, saturate(trail * 1.3) * 0.55, 5.1, 1.0, P29.x, oR) : -1;
    float nearC = 1 - smoothstep(0.0012, 0.004, pxs), nearF = 1 - smoothstep(0.0006, 0.002, pxs);
    if (dR < 0 && oldT > 0.12) { dR = Bead(BeadWarp(pp, 0.003, 9.3), 0.003, saturate(oldT * 1.3) * 0.3, 9.3, 1.0, P29.x, oR); sR = saturate(1.6 - pxs / 0.0008); wR = nearC; }
    if (dR < 0 && mist > 0.01 && nearC > 0) { dR = Bead(BeadWarp(pp, 0.0024, 11.7), 0.0024, saturate(mist) * 0.6, 11.7, 1.0, P29.x, oR); sR = saturate(1.6 - pxs / 0.0008); wR = nearC * saturate(mist * 2); }
    if (dR < 0 && mist > 0.01 && nearF > 0) { dR = Bead(BeadWarp(pp, 0.0011, 13.9), 0.0011, saturate(mist) * 0.75, 13.9, 1.0, P29.x, oR); sR = saturate(1.6 - pxs / 0.0004); wR = nearF * saturate(mist * 2); }
    if (dR > 0) { oR = DropMetric(oR); dR = 1 - length(oR); }   // (2.2.0-dev.305b: round on the surface)
    return dR;
}
// 2.2.0-dev.302 (the user: drops stretched on slopes): a face's unfolding is a projection; where the surface leans away
// from it (up to ~55 deg) a circle there is an ellipse on the paint, long down the slope. DropMetricSet (the surface's
// car-local normal) before the drop look-ups; DropMetric: a plane offset -> its length on the surface (o + g (g.o) (1/c - 1))
static float3 gDropM = float3(0, 0, 0);
void DropMetricSet(int pl, float3 nl)
{
    float3 U = pl == 1 || pl == 2 ? float3(0, 0, 1) : float3(1, 0, 0);
    float3 V = pl == 0 ? float3(0, 0, 1) : float3(0, 1, 0);
    float3 N = pl == 0 ? float3(0, 1, 0) : pl == 1 ? float3(1, 0, 0) : pl == 2 ? float3(-1, 0, 0) : pl == 3 ? float3(0, 0, 1) : float3(0, 0, -1);
    float c = max(dot(nl, N), 0.35);
    float2 g = float2(dot(nl, U), dot(nl, V));
    float gl = length(g);
    gDropM = gl > 1e-3 ? float3(g / gl, 1 / c - 1) : float3(0, 0, 0);
}
float2 DropMetric(float2 o) { return o + gDropM.xy * dot(o, gDropM.xy) * gDropM.z; }
// 2.2.0-dev.302 (the user: on the rims the drops ran inward): the wheels (the car mask's negative part, this surface)
float WheelHere(float2 uv, float4 t1, float dist)
{
    float m = tCarMask.SampleLevel(sPoint, uv, 0);
    if (m >= 0) return 0;
    float dd = -m - t1.w;
    if (abs(dd) < 1e-9) return 0;
    return abs(length(t1.xyz / dd) - dist) < dist * 0.01 + 0.03 ? 1 : 0;
}
// 2.2.0-dev.302: the wheels take no simulated drops (they turn; the body's unfoldings put the arch's drops on them, run
// along the view ray). Standing, fine static droplets fixed on them (procedural: the beads'): the rims round clear ones,
// the tyres a few small ones on the sidewalls, none on the tread; going, flung off (still: 1 standing .. 0 rolling)
float WheelBeadAt(int pl, float3 lp, float pxs, float metal, float wet, float still, out float2 oR, out float sR, out float wR)
{
    oR = 0; sR = saturate(1.6 - pxs / 0.0012); wR = (1 - smoothstep(0.003, 0.009, pxs)) * still;
    if (pl < 0 || still <= 0.01 || wet <= 0.01) return -1;
    if (metal < 0.5 && pl != 1 && pl != 2) return -1;   // (a tyre: its sidewalls only)
    // (2.2.0-dev.305b, the user: still too few, hard to see: two layers, 6 and 3.5 mm on the rims (5 / 3 on the tyres), round on the surface)
    float2 q = FaceP(pl, lp);
    float cA = metal >= 0.5 ? 0.006 : 0.005, cB = metal >= 0.5 ? 0.0035 : 0.003;
    float dR = Bead(BeadWarp(q, cA, 7.7), cA, (metal >= 0.5 ? 0.95 : 0.45) * wet, 7.7, 1.0, P29.x, oR);
    if (dR <= 0) dR = Bead(BeadWarp(q, cB, 3.3), cB, (metal >= 0.5 ? 0.8 : 0.3) * wet, 3.3, 1.0, P29.x, oR);
    if (dR > 0) { oR = DropMetric(oR); dR = 1 - length(oR); }
    return dR;
}
// 2.2.0-dev.283 (CarRivulets, P46.y; the user's photo of a windscreen in the rain): the rivulet at a point of face pl: the
// water a running drop left on its path, narrowing as it dries (carrain.inc's channel map). The 2 x 2 texels round the
// point each give a path's nearest point and way; the point's distance across the nearest, in its half widths. Shaded as
// a drop's cross-section: a water ridge, its two steep sides catching the light (the bright lines), dark where the water
// bends the light away (its outline). Its coverage of the pixel; x 0 its middle .. 1 its edge, dir2 across it outwards
// (face units), s how resolved (as CarDropAt). Far away drawn wider, as the drops (DropFarR)
float RivuletAt(int pl, float2 pp, float pxs, out float x, out float2 dir2, out float s, out float hwO)
{
    x = 0; dir2 = 0; s = 0; hwO = 1;
    if (P46.y <= 0) return 0;
    float2 tc = CrAtlas(pl, pp);
    int2 b0 = int2(floor(tc - 0.5));
    float best = 9, bestHw = 1;
    float2 bestN = 0;
    [unroll] for (int k = 0; k < 4; ++k) {
        int2 t = clamp(b0 + int2(k & 1, k >> 1), int2(0, 0), int2(1999, 2249));
        float4 c = tRivMap.Load(int3(t, 0));
        if (c.a < 0.01) continue;
        float2 tcen = float2(t) + 0.5, cp = tcen + (c.xy - 0.5) * 5;   // (texels)
        float an = c.z * 3.14159265;
        float2 tg = float2(cos(an), sin(an)), dv = tc - cp;
        // 2.2.0-dev.287 (the user: straight sticks, a stick through a running drop, fir trees): each texel's line ran 2.5
        // texels (1 cm) both ways from its nearest point: a spur past every kink, a stick ahead of the drop. Now a piece of
        // +-0.8 texel (the 2 x 2 texels' pieces join), and where the texel's centre lies past the path's end (its nearest
        // point off to the side along the way: the running drop's head, a run's start) only on the path's side: a round end
        float ce = dot(tcen - cp, tg);
        float al = clamp(dot(dv, tg), ce < -0.15 ? 0 : -0.8, ce > 0.15 ? 0 : 0.8);
        float2 nr = dv - tg * al;
        float hw = max(c.a * 0.004, 0.0003);   // (2.2.0-dev.306: at least 0.3 mm, was 0.2) (2.2.0-dev.287: its own width: drawn wider far away (DropFarR) they were white sticks)
        {   // 2.2.0-dev.305 (the user's reference: beads along a run's trail): the line swells into a bead now and then, 6 mm apart
            float sAl = dot(tc, tg) * 0.004 / 0.006, bi = floor(sAl);
            float hb = frac(sin(bi * 12.9898 + 4.1) * 43758.5453);
            float bump = hb < 0.5 ? 1 - smoothstep(0.0, 0.22, abs(frac(sAl) - 0.5 - (hb - 0.25) * 0.8)) : 0;
            hw *= 0.85 + 0.9 * bump;   // (2.2.0-dev.306: 0.85 between, was 0.65: the small drops' paths were lost)
        }
        float fwk = pxs / hw, Rk = sqrt(1 + 0.25 * fwk * fwk);
        float d = length(DropMetric(float2(nr.x, pl == 0 ? nr.y : -nr.y))) * 0.004 / hw / Rk;   // (2.2.0-dev.302: on the surface)
        if (d < best) { best = d; bestHw = hw; bestN = nr; }
    }
    if (best >= 1) return 0;
    hwO = bestHw;   // (2.2.0-dev.284: its half width: the glint's size in the pixel)
    float fw = pxs / bestHw, Rs = sqrt(1 + 0.25 * fw * fw);
    x = min(best * Rs, 0.999);
    float2 nf = float2(bestN.x, pl == 0 ? bestN.y : -bestN.y);   // (the atlas' v runs down on the sides)
    dir2 = nf / max(length(nf), 1e-6);
    s = saturate(1.6 - fw);
    return saturate(saturate((1 - best) * Rs / (0.5 * fw + 0.08)) / pow(Rs, 0.6) * P46.y);   // (a line: its share of a pixel ~ its width)
}
// the drop or bead at a point of face pl: its coverage of the pixel; x where in it (0 centre .. 1 rim), dir2 the way
// out from its centre (face units), s how resolved (PS_SSRApply: the drops over the paint's reflection and finish)
float CarDropAt(int pl, float2 pp, float pxs, bool occl, out float x, out float2 dir2, out float s)   // (2.2.0-dev.302: occl: under another part in this face's view (the deck under the wing): beads only)
{
    x = 0; dir2 = 0; s = 0;
    float2 tc = CrAtlas(pl, pp);
    float2 trl = tDropTrail.SampleLevel(sLin, tc / float2(2000, 2250), 0);
    if (occl) trl = 0;
    int2 b0 = int2(floor(tc - 0.5));
    float bestD = 9, bestR = 1, bestF = 1;
    float2 bestO = 0;
    [unroll] for (int k = 0; k < 8; ++k) {   // (2.2.0-dev.284: the atlas' nearest two per texel)
        if (occl) break;
        uint2 id2 = tDropAtlas.Load(int3(clamp(b0 + int2(k & 1, (k >> 1) & 1), int2(0, 0), int2(1999, 2249)), 0));
        uint id = k < 4 ? id2.x : id2.y;
        if (id == 0) continue;
        uint idx = id - 1;
        int3 sq = int3(idx % 128, idx / 128, 0);
        float4 S = tDropS.Load(sq), Vd = tDropV.Load(sq);
        if (S.z <= 0 || abs(S.w - pl) > 0.5) continue;
        float sp = length(Vd.xy);
        float2 tl = Vd.zw - S.xy; tl = dot(tl, tl) > 0.0009 ? 0 : tl;   // (2.2.0-dev.306: to the tail's end, a rope dragged behind it)
        float t = saturate(dot(pp - S.xy, tl) / max(dot(tl, tl), 1e-12));
        float rr = DropFarR(S.z, pxs) * lerp(1, 0.3, saturate(t * length(tl) / max(S.z, 1e-4) / 2.4));   // (2.2.0-dev.305: a round head, a thin trail behind it from ~1 r)
        float2 o = DropMetric((pp - S.xy - tl * t) / rr);   // (2.2.0-dev.302: round on the surface)
        float fwk = pxs / rr, Rk = sqrt(1 + 0.25 * fwk * fwk);
        if (length(o) / Rk < bestD) { bestD = length(o) / Rk; bestO = o; bestR = rr; bestF = saturate((S.w - pl) * 40); }
    }
    if (bestD < 1) {
        float fw = pxs / bestR, Rs = sqrt(1 + 0.25 * fw * fw);
        x = min(bestD * Rs, 0.999); dir2 = bestO / max(length(bestO), 1e-4); s = saturate(1.6 - fw);
        return saturate(saturate((1 - bestD) * Rs / (0.5 * fw + 0.08)) / DropSpread(Rs) * bestF * P33.w);
    }
    {   // 2.2.0-dev.283: a rivulet (its water's slope at the edge ~50 deg: x scaled for the caller's 80 deg cap)
        float xr, sRv, hwR;
        float2 dRv;
        float cRv = occl ? 0 : RivuletAt(pl, pp, pxs, xr, dRv, sRv, hwR);
        if (cRv > 0.001) { x = xr * 0.6 / 0.985; dir2 = dRv; s = sRv; return saturate(cRv * P33.w); }
    }
    float2 oR; float wR;
    float dR = CarBeadAt(pp, pxs, trl.x, trl.y, CarMistAmt(pl, trl.x, trl.y), oR, s, wR);
    float dn = pxs > 0.003 && !occl ? saturate(tDropDens.SampleLevel(sLin, tc / float2(2000, 2250), 0) * P33.w * DropGrow(pxs) * DropGrow(pxs)) * smoothstep(0.003, 0.01, pxs) : 0;   // (dev.95: far)
    if (dR <= 0 || dn > 0.5) { x = 0.5; s = 0; dir2 = 0; return dn; }
    x = 1 - dR; dir2 = oR / max(length(oR), 1e-4);
    return saturate(smoothstep(0, 0.15, dR) * wR * P33.w);
}

float3 PanoSky(float3 d, float gloss);
float2 RainRipple(float2 p, float t, float rate);   // 1.83 (below)
bool RfTop(float2 xz, out float top);
// 2.2.0-dev.76 (Thermal): what a thermal camera would see, 0 (cold) .. 1 (hot), as light here (PS_Grade turns it into the
// palette, its gain set by the picture's own average: a thermal camera's automatic gain). The air's temperature, the sun's
// heat in what it lit (dark things more), the ground keeping the day's heat at night, plants cooler, metal and glass
// mirroring the cold sky; the cars warm, their engine bay, wheels (tyres, brakes) and exhaust hot (the cars' boxes: RC,
// the car mask t120 for the rest); the air between fades it all to its own over hundreds of metres
float ThermalCar(float3 world, float carPix)
{
    float best = carPix != 0 ? 0.56 : 0;   // (dev.254: the wheels negative)
    [loop] for (int k = 0; k < (int)RN1.z; ++k) {
        float3 l = world - RC[k * 3].xyz;
        float3 ax = normalize(RC[k * 3 + 1].xyz), az = normalize(RC[k * 3 + 2].xyz), up = normalize(cross(az, ax));
        if (up.y < 0) up = -up;
        float lx = dot(l, ax), lz = dot(l, az), ly = dot(l, up);
        if (abs(lx) > 1.2 || lz < -2.8 || lz > 2.8 || ly < -0.2 || ly > 1.9) continue;
        float h = 0.56;
        h += 0.30 * smoothstep(0.9, 2.0, lz) * (1 - smoothstep(0.9, 1.4, ly));                // the engine bay (the bonnet, the grille)
        float wz = min(abs(lz - 1.35), abs(lz + 1.4));
        h += 0.34 * (1 - smoothstep(0.35, 0.6, wz)) * smoothstep(0.45, 0.7, abs(lx)) * (1 - smoothstep(0.65, 0.9, ly));   // tyres, brakes
        h += 0.45 * smoothstep(-1.9, -2.3, lz) * (1 - smoothstep(0.35, 0.7, ly));              // the exhaust
        h -= 0.14 * smoothstep(1.0, 1.25, ly) * (1 - smoothstep(0.9, 2.0, lz));                // the cabin's glass and roof: cooler
        if (carPix != 0 || ly > 0.15) best = max(best, h);
    }
    return best;
}
float3 ThermalOut(float h) { return h.xxx * DbgScale(); }
float ThermalSky(float3 V) { return lerp(0.22, 0.05, saturate(V.y * 2.5)); }   // the sky: cold, less so near the horizon

// 2.2.0-dev.125: the lamps' light on a surface at full size (was in PS_Sun): float4(light, the strongest lamp's index + 1).
// part 0: all (PS_Sun with the debug views); 1: PS_LampFull, all but the pixels needing every lamp (discarded); 2:
// PS_LampFullAll, those alone (LampShade: no texel of the split's on this surface, or no lamp pass). Apart, each is a
// smaller shader; PS_Sun (SUN_LEAN 1) reads their target
// 2.2.0-dev.192: PS_LampFull marks the pixels left to PS_LampFullAll (t47, full size, 1) instead of discarding them:
// PS_LampFullAll reads that mark first and leaves at once where it is 0 (before: it worked out the split's light again on
// every pixel, only to find most were not its own: the user's profile, 1.78 ms at 5120 x 1440 for both)
Texture2D<float> tLampFb : register(t47);
static bool gLampFb = false;
float4 LampSurfAt(PSIn i, float3 rel, float3 world, float3 camPos, float dist, float dd, float3 n, float3 V, float3 albedo,
                  float3 oneMinus, float4 Sp, float power, float4 X, float4 Y, float noise, int part)
{
    float3 lamps = 0;
    float bk1 = 0;
    bool lampAll = P10.y < 0.5;   // every lamp here (no lamp pass this frame; 1.98e: or no texel of the split's on this surface)
    bool split = P15.w > 0.5;
    float4 bb = 0;
    if (P10.y > 0.5) {   // made by PS_Lamps at the shown resolution (or half)
        // 1.98e: at half size split (P15.w): the pixel's strongest lamp whole here, its light and its shadow (sharp: the
        // near lamp's shadow, its light on small shapes and edges), the rest from the half-size texels of this surface
        float conf = 1;
        gRestEven = false;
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
        // 2.2.0-dev.257 (LampCarFull, LampMisc4.z, the user: the cars at full size, the rest half): a car's pixel worked out
        // whole (every lamp, its own shadows) as where no texel is of its surface
        if (split && LampMisc4.z > 0.5 && CarMaskAt(i.t0.xy) > 0.5) lampAll = true;
    }
    bool fb = lampAll && P8.x > 0 && LampN.x > 0 && dist < P7.z;
    if (part == 1 && fb) { gLampFb = true; return 0; }   // (dev.192: marked, not discarded)
    if (part == 2 && !fb) discard;
    if (part != 2 && P10.y > 0.5 && bb.x > 0.5 && !lampAll && !(split && PerfT() == 5)) {
        int bk = (int)(bb.x - 0.5);
        bk1 = bk + 1;
        float vis = 1;
        if (split) {
            float slot = LampX(bk).x;
            // (2.2.0-dev.70: beyond LampDetailDist the lamp pass's own shadow of it (bb.z), not worked out again at full size)
            // (2.2.0-dev.274, LampBestHalf: within LampDetailDist on a surface not glossy (or everywhere, 2) the
            // texels' own whole shadow of it, averaged (gRestVis), when all of them have it: no search at full size)
            bool hb = LampMisc5.x > 0.5 && gRestHalf && (LampMisc5.x > 1.5 || power <= 256);
            if (hb) vis = gRestVis;
            else
            vis = dist < LampDetailD() && !gRestEven ? LampShadowAt(i, rel, n, LampP(bk).xyz - camPos, dd, X, Y, noise, bb.y < 0, slot, world, dist < max(LampMisc4.y, 1)) : bb.z;   // (dev.194: soft within LampSoftDist)   // (2.2.0-dev.22: the soft search within 30 m only; dev.69: LampShadowAt)
        }
        lamps += LampOne(bk, world, n, V, albedo, oneMinus, Sp, power, (L2.z & F_SPEC) != 0, split) * abs(bb.y) * vis * P8.x;
    }
    [branch] if (part != 1 && fb) lamps = LampShade(world, n, V, albedo, oneMinus, Sp, power, (L2.z & F_SPEC) != 0, i.t0.xy,
                                                   P9.x > 0 && dist < max(LampScr.w, 120), P9.w > 0, i, rel, dd, X, Y, noise) * P8.x;
    return float4(lamps, bk1);
}
float4 LampFullMain(PSIn i, int part)
{
    MaskViewSet(i);   // (2.2.0-dev.300)
    float3 camPos = 0;   // (as PS_Sun reads it)
    [loop] for (int cq = 0; cq < 1 + (int)(P2.w * 0); ++cq) camPos = G[L1.w].xyz;
    float4 X = ddx(i.t1), Y = ddy(i.t1);
    float depth = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x;
    float dd = depth - i.t1.w;
    if (abs(dd) < 1e-9) { if (part == 2) discard; return 0; }
    float3 rel = i.t1.xyz / dd;
    float dist = length(rel);
    if (dist > 3000.0) { if (part == 2) discard; return 0; }
    float4 N = tNormal.SampleLevel(sPoint, i.t0.xy, 0);
    float4 D = tDiffuse.SampleLevel(sPoint, i.t0.xy, 0);
    float4 Sp = (L2.z & F_SPEC) ? tSpec.SampleLevel(sPoint, i.t0.xy, 0) : 0;
    float3 n = normalize(N.xyz * 2 - 1);
    float power = SpecAA(exp2(N.w * -11.0 + 11.0001), n, DepthStep(i, depth));
    float tyreK = P16.x > 0.5 ? TyreHere(i.t0.xy, i.t1, dist, D.rgb * D.rgb, Sp) : 0;   // (2.2.0-dev.257: the tyres' own, as PS_Sun)
    float tw = tyreK > 0 ? TyreWetNow(rel + camPos) : 0;
    float3 albT = D.rgb * D.rgb * (1 - 0.5 * tw * tyreK) * lerp(1, TyreAlbK(), tyreK);   // (dev.261: TyreBlack)
    TyreMat(tyreK, tw, Sp, power);
    PaintNewSet(i.t0.xy, i.t1, dist, rel + camPos, n, length(ddx(n)) + length(ddy(n)), length(X.xyz / dd) / max(saturate(dot(n, normalize(i.t1.xyz))), 0.2));   // (2.2.0-dev.294)
    return LampSurfAt(i, rel, rel + camPos, camPos, dist, dd, n, normalize(i.t1.xyz), albT, 1 - Sp.rgb, Sp, power, X, Y, Ign(i.pos.xy), part);
}
struct LampFullOut { float4 c : SV_Target0; float f : SV_Target1; };
LampFullOut PS_LampFull(PSIn i) { gLampFb = false; LampFullOut o; o.c = LampFullMain(i, 1); o.f = gLampFb ? 1 : 0; return o; }
float4 PS_LampFullAll(PSIn i) : SV_Target0
{
    if (tLampFb.Load(int3(int2(i.pos.xy), 0)) < 0.5) discard;   // (dev.192: not its pixel: PS_LampFull did it)
    return LampFullMain(i, 2);
}

// 2.2.0-dev.349: the sky lit by lightning (P47.z, P49.yzw: towards it, its length dl: how much from one spot): the whole
// deck a little, a halo ~20 deg round the strike, a bright spot round the bolt's top (to the ground ones)
float3 FlashAirSky(float3 d)
{
    float dl = max(length(P49.yzw), 1e-4), side = saturate(dot(d, P49.yzw / dl));
    float lowK = 0.6 + 0.4 * saturate(d.y * 4 + 0.3);   // (a little less right at the horizon: through more rain)
    return float3(0.78, 0.84, 1.0) * P47.z * lowK * (0.3 + 0.9 * side * side * side + dl * (1.5 * pow(side, 24) + 4 * pow(side, 300)));
}
// 2.2.0-dev.346: lightning (lightning.inc, P49: x the flash now, yzw towards it). Open to the sky: the rain map at one
// point 0.6 m off the surface (none under roofs, bridges, in tunnels; 1 where the map is not)
float FlashOpen(float3 world, float3 n)
{
    if (RN1.y < 0.5) return 1;
    float3 p = world + n * 0.6 + float3(0, 0.3, 0);
    float2 uv = float2((p.x - RN0.x) / RN0.z * 0.5 + 0.5, 0.5 - (p.z - RN0.y) / RN0.z * 0.5);
    if (any(uv < 0.01) || any(uv > 0.99)) return 1;
    uint rw, rh;
    tRain.GetDimensions(rw, rh);
    return RainOpenPt(uv, p.y, float4(rw, rh, 1.0 / rw, 1.0 / rh));
}
// its light: a broad source (a lit cloud) towards P49.yzw, the upper dome glowing with it; a broad gleam on glossy
// (wet) surfaces
// 2.2.0-dev.348: its shadows: the rain map's heights marched towards it (as PS_CityShadow towards the sun), ~130 m;
// soft, wider the farther the caster (the user: the whole world lit white the same)
float FlashShadow(float3 world, float3 n, float3 L)
{
    float hl = length(L.xz);
    if (RN1.y < 0.5 || hl < 1e-3) return 1;
    float2 d = L.xz / hl;
    float tanE = L.y / hl, vis = 1;
    float3 p0 = world + n * 0.4;
    [loop] for (int k = 1; k <= 20; ++k) {
        float s = k * 1.5 + k * k * 0.25;   // 1.75 .. 130 m
        float2 p = p0.xz + d * s;
        float2 u = float2((p.x - RN0.x) / RN0.z * 0.5 + 0.5, 0.5 - (p.y - RN0.y) / RN0.z * 0.5);
        if (any(u < 0.005) || any(u > 0.995)) break;
        float top = RN0.w - tRain.SampleLevel(sLin, u, 0) * RN1.x;   // (dev.349: filtered, a wide penumbra: coarse, the user)
        vis = min(vis, saturate((p0.y + s * tanE - top) / (1.5 + s * 0.2) + 0.5));
        if (vis <= 0) break;
    }
    return vis;
}
float3 FlashLight(float3 world, float3 n, float3 toC, float3 albedo, float3 f0, float power, float ao)
{
    // (dev.348: P49.yzw's length dl: how much comes from one spot (to the ground 0.9, in the cloud 0.3); that part
    // shadowed, the rest from the lit deck above)
    float dl = max(length(P49.yzw), 1e-4);
    float3 L = P49.yzw / dl;
    float sh = FlashShadow(world, n, L);
    float dir = saturate(dot(n, L) * 0.7 + 0.3) * sh;
    float wrap = lerp(saturate(n.y * 0.5 + 0.5), dir * 1.15, 0.65 * dl);   // (dev.349: 0.8: shadows too black)
    float3 h = normalize(L + toC);
    float pw = min(power, 300.0);
    float3 F = f0 + (1 - f0) * pow(1 - saturate(dot(h, toC)), 5);
    float spec = min((pw + 8) / 25.13 * pow(saturate(dot(n, h)), pw), 20) * saturate(dot(n, L)) * lerp(0.3, sh, dl);
    return float3(0.82, 0.88, 1.0) * P49.x * FlashOpen(world, n) * ao * (albedo * (1 - f0) * wrap + F * spec);
}
PSOut PS_Sun(PSIn i)
{
    PSOut o;
    MaskViewSet(i);   // (2.2.0-dev.300: CarMaskAt)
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
    if (abs(dd) < 1e-9 && P40.x > 0.5) return Out(o, dest, 0, ThermalOut(ThermalSky(normalize(i.t1.xyz))));   // (2.2.0-dev.76)
    if (abs(dd) < 1e-9) return Out(o, dest, 1, P10.y > 0.5 && !(L2.z & F_AIRLATER) ? tGlow.SampleLevel(sPoint, i.t0.xy, 0).rgb : 0);   // the sky: lamp glow only
    float3 rel = i.t1.xyz / dd;
    float3 world = rel + camPos;
    float dist = length(rel);
    float viewDepth = L2.x >= 0 ? dot(G[L2.x].xyz, rel) : dist;
    if (dist > 3000.0 && P40.x > 0.5) return Out(o, dest, 0, ThermalOut(lerp(0.3, ThermalSky(normalize(rel)), 0.6)));   // (2.2.0-dev.76)
    if (dist > 3000.0) {
        // far scenery (mountains past the map): only the air; the sky itself (no depth) stays as it is
        float3 K = 1, S = 0;
        if (dist < 60000.0 && mode != 1 && !(L2.z & F_AIRLATER)) {
            float hT, sh;
            float3 insc = AirLight(rel, dist, 0.5, false, -1, camPos, hT, sh);
            K = hT;
            S = insc * (1 - hT);
        }
        // 2.2.0-dev.196: under a thick deck as the city: the game lit it as on a clear day (its sun, its clear sky's light)
        // while ours took the sun and the clear sky out of everything nearer (the user: the mountain bright in a storm, the
        // AIR section off: no haze on it). Its light x FarDeckSky and the deck's grey fog over it (the deck's light on a
        // roof, as ovUp below: the game's cube's mean x 1.6, less in rain, x SkyOvercastLight)
        float dkF = SunDeck();
        [branch] if (dkF > 0 && (L2.z & F_IRR)) {
            float3 m = 0;
            [unroll] for (int ax = 0; ax < 6; ++ax) {
                float3 c = tGameIrr.SampleLevel(sLin, float3(ax == 0 ? 1 : ax == 1 ? -1 : 0, ax == 2 ? 1 : ax == 3 ? -1 : 0, ax == 4 ? 1 : ax == 5 ? -1 : 0), 0).rgb;
                m += c * c;
            }
            float3 fogC = 4 * Lum(m / 6) * 1.6 * (1 - 0.3 * SK4.z) * P34.y * float3(0.93, 0.97, 1.03) * 0.75 * P42.z;
            float f = saturate(P42.y * dkF);
            K *= lerp(1, P42.x, dkF) * (1 - f);
            S = S * (1 - f) + fogC * f;
            // 2.2.0-dev.350: the deck's fog is the storm's cloud: lit by lightning (the dome comes here as far scenery: the
            // fog hid sky.inc's glow, dev.346-349: the sky never lit, the user)
            [branch] if (P47.z > 0) S += FlashAirSky(normalize(rel)) * f;
        }
        if (P10.y > 0.5 && !(L2.z & F_AIRLATER)) S += tGlow.SampleLevel(sPoint, i.t0.xy, 0).rgb;
        [branch] if (P49.x > 0) { float4 Df = tDiffuse.SampleLevel(sPoint, i.t0.xy, 0); S += Df.rgb * Df.rgb * float3(0.82, 0.88, 1.0) * P49.x * 0.5 * K; }   // 2.2.0-dev.347: lightning on the far scenery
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
    float paintHere = PaintHere(i.t0.xy, i.t1, dist);   // (2.2.0-dev.226: the mask itself: dev.225 asked PaintAt, 0 with CarPaintReflections 0)
    if (P43.w > 0) n = NSmooth(i.t0.xy, n, paintHere);   // (2.2.0-dev.225)
    float nFw = length(ddx(n)) + length(ddy(n));   // (2.2.0-dev.292: the normal's turn across the pixel: the coat's glint)
    gCarPix = max(paintHere, CarHere(i.t0.xy, i.t1, dist));   // (2.2.0-dev.229: PbrMatteK not on cars)
    float power = SpecAA(exp2(N.w * -11.0 + 11.0001), n, DepthStep(i, depth));
    float3 albedo = D.rgb * D.rgb;
    float tyreK = TyreHere(i.t0.xy, i.t1, dist, albedo, Sp);   // (2.2.0-dev.254; dev.255: here: the shadow's smoothing below too)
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
    [branch] if (carK > 0.5 && P14.w > 0.5 && !((paintHere > 0 || tyreK > 0) && P45.x > 0)) {
        float sm = ssU.x, nm = 1;
        [unroll] for (int q = 0; q < 4; ++q) {
            int2 o = q == 0 ? int2(2, 0) : q == 1 ? int2(-2, 0) : q == 2 ? int2(0, 2) : int2(0, -2);
            float2 t = tSunMask.Load(int3(int2(i.pos.xy) + o, 0));
            if (abs(t.y - ssU.y) < 0.5) { sm += t.x; nm += 1; }
        }
        ssU.x = sm / nm;
    }
    // 2.2.0-dev.229 (CarShadowSoft, P45.x): on the paint the mask averaged over the paint around: 3 rings of 6 (2, 4.5,
    // 8 px x it), the same map, paint only (the road's shadow not pulled onto the body): no dots / ripple (its 16 taps'
    // noise, its half size: the user)
    // (2.2.0-dev.255: the tyres too, over the wheels' own pixels (the car mask negative): glossy rubber showed the map's
    // texels as squares, the user)
    [branch] if ((paintHere > 0 || tyreK > 0) && P45.x > 0 && P14.w > 0.5) {
        float sm = ssU.x, nm = 1;
        bool onTyre = paintHere <= 0;
        float2 msz = 1 / Size.xy;
        [unroll] for (int r = 0; r < 3; ++r) {
            float rad = (r == 0 ? 2.0 : r == 1 ? 4.5 : 8.0) * P45.x;
            [unroll] for (int q = 0; q < 6; ++q) {
                float a = (q + r * 0.5 + 0.25) * 1.0471976;
                int2 o = int2(round(float2(cos(a), sin(a)) * rad));
                int2 pp = int2(i.pos.xy) + o;
                float2 t = tSunMask.Load(int3(pp, 0));
                float onP = onTyre ? (tCarMask.Load(int3(pp, 0)) < 0 ? 1 : 0) : (abs(tPaintMask.Load(int3(pp, 0))) > 0 ? 1 : 0);
                float w = abs(t.y - ssU.y) < 0.5 ? onP * (r == 2 ? 0.6 : 1) : 0;
                sm += t.x * w; nm += w;
            }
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
                   saturate((dot(gN, n) - 0.75) * 8) * (1 - paintHere);   // (2.2.0-dev.298: never on paint: a dark finish's specular is low)
    if (relStr > 0 && length(X.xyz / dd) < 0.016) relStr *= 1 - max(OnCar(world), gCarPix);   // (dev.232: + the car mask: OnCar's box starts 0.3 m up: a band on the sills, tyres, rims, the user)   // (1.50: none on cars; 1.52: only where Relief works: near)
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
    // 2.2.0-dev.227 (CarAO, P44.w): on the paint (the mask, CarCare or not) the screen AO and contact shadows that strong:
    // their half-size depth showed the body's triangles and corners as dark facets (the user)
    ao = lerp(ao, 1 - (1 - ao) * P44.w, max(paintHere, gCarPix));   // (dev.230: every car pixel: the tyres, sills, rims near the road (dots), the user)
    contact = lerp(contact, 1 - (1 - contact) * P44.w, max(paintHere, gCarPix));
    // 2.2.0-dev.497 (CarGroundAO): the ground round the cars, the share of the sky their box takes (CarGroundOcc); not on
    // the cars themselves (the masks), on what faces up. Into ao: the sky light, the game's ambient and its reflected sky
    float cgOcc = 0;
    [branch] if (P52.x > 0 && RN1.z > 0.5 && dist < 150 && n.y > 0.4)
        cgOcc = CarGroundOcc(world, n) * saturate((n.y - 0.4) * 3) * (1 - max(max(paintHere, gCarPix), tyreK)) * P52.x;
    ao *= 1 - cgOcc;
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
    // 2.2.0-dev.254 (TyrePBR, the user: the tyres looked flat; wet in the rain): rubber's own: its roughness (TyreDryGloss,
    // the tread's normal map kept), F0 4.5 % x TyrePBR; wet (TyreWet x the rain): darker, glossier (a water film)
    float tw = 0;
    [branch] if (tyreK > 0 && P16.x > 0.5) {
        tw = TyreWetNow(world);
        pAlpha = lerp(pAlpha, PbrAlpha(exp2(TyreGloss(tw) * -11.0 + 11.0001)), tyreK);
        pF0 = lerp(pF0, TyreF0(tw), tyreK);   // (dev.256: + 80 % wet, was 50)
        albedo *= 1 - 0.5 * tw * tyreK;   // (dev.256: 0.35, was 0.45; dev.257: 0.5)
        albedo *= lerp(1, TyreAlbK(), tyreK);   // (dev.261)
    }
    float3 Un = UN;
    // 2.2.0-dev.298 (the user: with a colour finish the sparks gone): the new paint's sun highlight is its own lobes (the
    // paint block below); this broad one by the specular target was on it too: the glow (by the game's red metallic F0;
    // with a finish by the new colour's, brighter: the sparks lost in it). Its diffuse under the coat's 4 %
    float pNewS = PaintNewHere(i.t0.xy, i.t1, dist) ? 1 : 0;
    if (P16.x > 0.5) Un = LcN * (albedo * (1 - lerp(pF0, 0.04, pNewS)) * 0.318310 * ndlN * PbrDiffK(n, V, -LdN, pAlpha) + PbrSpecK(n, V, -LdN, pF0, pAlpha) * PbrMatteK(Sp) * ndlN * (1 - pNewS));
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
    float dbgLA = 1;   // (2.2.0-dev.112: its ratio before the clamp, for the capture)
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
        // (2.2.0-dev.112: down to 0.04, was 0.2: where the game's clear sky in the normal's direction was over 5x the deck's
        // (a wall's flat facets turned toward the bright side of its evening sky) the facet kept that much: sharp-edged
        // lighter patches on walls under a rainy sky, 3x the facet beside it, the user)
        dbgLA = lA;
        fA = lerp(1, clamp(lA, 0.04, 1.25) * cA, dkA * (CarT() == 6 ? 0 : 1));
        // 2.2.0-dev.95 (CarOvercast): not on the cars (by their boxes, without CarCare too): their sky light is our probe's,
        // already the deck's: the ratio darkened them twice (a white car grey under an overcast sky, the user)
        // (2.2.0-dev.97: by the cars' paint mask, this pixel's own (dev.95's box left the sills out, the lowest 0.3 m: a band
        // of another colour; and took in a car parked beside it by halves, the user); without the mask the boxes + the sills)
        [branch] if (P41.x > 0) {
            float onP;
            if (P41.y > 0.5) {
                float mz = abs(tPaintMask.SampleLevel(sPoint, i.t0.xy, 0)), ddm = mz - i.t1.w;
                onP = mz > 0 && abs(ddm) > 1e-9 && abs(length(i.t1.xyz / ddm) - dist) < dist * 0.01 + 0.03 ? 1 : 0;
            } else onP = max(carK, max(OnCar(world), OnCarLow(world, n.y)));
            fA = lerp(fA, 1, saturate(onP) * P41.x);
        }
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
    K *= lerp(1, TyreAlbK(), P16.x > 0.5 ? tyreK : 0);   // (2.2.0-dev.261: the game's sky light on a tyre too: its albedo's in it)
    // at night the baked light and the sky light are dimmed (the lamps light the scene instead)
    K *= lerp(P9.z, 1, saturate((Lum(G[L0.x].xyz) - 0.5) / 2));
    PaintNewSet(i.t0.xy, i.t1, dist, world, n, nFw, length(X.xyz / dd) / max(ndvSat, 0.2));   // (2.2.0-dev.294: the new paint, for the lamps and the sun)
    // lamps at full resolution with highlights (the game's own V and gloss)
    float3 lamps = 0;
    float3 dropLampP = 0;   // 2.2.0-dev.93: the pixel's strongest lamp (its place), for the rain drops' glint
    float3 lampsSurf = 0;   // 2.2.0-dev.94: the lamps' light on this surface (without their glow in the air)
    bool dropLampOn = false;
#if !defined(SUN_LEAN) || SUN_LEAN < 2   // 2.1.0: SUN_LEAN 2: no lamp pass this frame (P8.x = 0): no lamp code
    {
#if defined(SUN_LEAN) && SUN_LEAN == 1
        // 2.2.0-dev.125: SUN_LEAN 1: the lamps' light at full size made by PS_LampFull / PS_LampFullAll before this pass
        // (t111: light, the strongest lamp's index + 1): the lamp code out of this shader (81 -> ~48 registers)
        float4 lf = tLampFull.Load(int3(i.pos.xy, 0));
#else
        float4 SpT = Sp; float powT = power;
        TyreMat(P16.x > 0.5 ? tyreK : 0, tw, SpT, powT);   // (2.2.0-dev.257)
        float4 lf = LampSurfAt(i, rel, world, camPos, dist, dd, n, V, albedo, oneMinus, SpT, powT, X, Y, noise, 0);
#endif
        lamps = lf.rgb == lf.rgb ? lf.rgb : 0;
        lamps *= 1 - 0.8 * cgOcc;   // (2.2.0-dev.497: the street lamps' light from above, the car's box over it)
        dropLampOn = lf.w > 0.5;
        dropLampP = dropLampOn ? LampP((int)(lf.w - 0.5)).xyz : 0;
    }
    lampsSurf = lamps;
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
        envS *= PbrMatteK(Sp);   // (2.2.0-dev.213: not on what the game made matte)
        // (2.2.0-dev.233: on cars: not on the paint (its clear coat's sky: CarCoatSky), elsewhere mostly by brightness: with
        // dev.229 the cars took it in full: the cube's blue sky at the grazing curves (wheel arches), petrol blue, the user)
        envS = lerp(envS, Lum(envS), 0.7 * gCarPix) * (1 - paintHere);
        // (2.2.0-dev.255: a tyre glowed with the sky, the user: it sits in its arch, the sky above it hidden; grey, a third;
        // wet (a water film) more of it)
        // (dev.257: wet at 1 grey, the user: the sky cube is blurred, its reflection an even sheen. By the facing: the parts
        // turned up take the sky, the rest little: the shape, not a veil)
        envS = lerp(envS, Lum(envS) * lerp(0.3, 0.4, tw) * 1.6 * smoothstep(-0.1, 0.6, R.y), tyreK);
    }
    // 2.2.0-dev.226: the car paint made to look its shape (the user: more volume, alive). Volume: the sky light by the
    // panel's facing (the roof full, the sides less, the sills facing the road little). The clear coat: its own sharp
    // sun glint (GGX, F0 4 %, a = 0.06) and a softer sheen round it; the sky in it by Fresnel (its horizon line along the
    // curves), only while our screen reflections leave the paint alone (CarPaintReflections 0)
    float3 add = sunNew * warm + gi + lamps + envS;
    [branch] if (paintHere > 0 && P16.x > 0.5) {
        float up = saturate(n.y * 0.5 + 0.5);
        float kVol = lerp(1, 0.42 + 0.66 * up * up * (3 - 2 * up), saturate(P44.x * 0.6));
        // 2.2.0-dev.294 (PaintDeckSides, P42.w; the user: the sides still lit under an overcast sky, a little less with the
        // volume up): under a thick deck all the light from above: a side ~0.43 of the roof's, the sills facing the road 0.12
        float kDeck = lerp(1, 0.12 + 0.88 * up * sqrt(up), saturate(dkA) * P42.w);
        // (2.2.0-dev.498, the user: at dusk the sills and the bumper's bottom pure black: the volume (0.42) x the deck (0.12)
        // left 5 %: the two no lower than the volume's own, at most 0.4)
        // (2.2.0-dev.508, the user against DLSS 5: the car lit evenly, the door and bumper bottoms should go dark, the
        // niches denser: the floor down to 0.25 under a full deck; the paint's occlusion once more, half, under the deck)
        K *= max(kVol * kDeck, min(kVol, lerp(0.4, 0.25, saturate(dkA))));
        K *= lerp(1, ao, 0.5 * saturate(dkA));
        float3 coatL = LcN * gNew * contact * Fc * P2.y * ndlN;
        bool pNew = gPN > 0.5;
        [branch] if (pNew) {   // 2.2.0-dev.292: the coat and the flakes (dev.294: PaintNewLobes, as for the lamps)
            [branch] if (dot(coatL, 1) > 1e-5) add += PaintNewLobes(n, V, -LdN, albedo) * coatL * warm;
        } else
        add += (PbrSpecK(n, V, -LdN, 0.04, 0.06) + 0.35 * PbrSpecK(n, V, -LdN, 0.04, 0.22)) * coatL * warm * P44.y;
        // 2.2.0-dev.505: the new paint under the deck mirrors the dome as a big soft box (the sky's gradient on the bonnet
        // and roof). 2.2.0-dev.508 (the user: it bleached the colour, red went pink; DLSS keeps the base deep with a clear
        // glint over it): colourless (the dome's luminance), the coat's Fresnel only (4 % face on, was at least 6 % x 2),
        // below the horizon the dark wet ground (3 %: the lower half of the sides dark), x ao^2. CarCoatSky (558) x 2: 0.5 = 1
        [branch] if (pNew && P44.z > 0 && dkA > 0.01) {
            float3 Rb = reflect(-V, gPNp);
            // (2.2.0-dev.509, the user: at 0.5 a pink-milky veil over the whole side, against DLSS's dark ground and buildings
            // with narrow light bands: a side faces the horizon, and the soft box took the horizon as open dome (0.43 of the
            // zenith). In a city the horizon is buildings: the sky only from R.y 0.08, full at 0.5 (the roof, the bonnet, the
            // shoulder's bend); below it 3 %)
            float domeL = Lum(ovUp) * lerp(0.03, 0.4286 * (1 + 2 * max(Rb.y, 0)), smoothstep(0.25, 0.7, Rb.y));   // (2.2.0-dev.510: from 0.25, was 0.08: view 54 green on the doors; the sides take the SSR's city)
            float frB = 0.04 + 0.96 * pow(1 - max(ndvSat, 0.1), 5);
            gPSbx = 4 * domeL * frB * ao * ao * P2.x * P44.z * 2 * saturate(dkA) * lerp(P9.z, 1, saturate((Lum(G[L0.x].xyz) - 0.5) / 2));
            add += gPSbx;
        }
        [branch] if (P44.z > 0 && P11.z <= 0 && !pNew && (L2.z & F_IRR)) {
            float3 R = reflect(-V, n);
            float3 c = tGameIrr.SampleLevel(sLin, R, 0).rgb;
            float3 cc = lerp(c * c, ovUp * lerp(0.15, 0.4286 * (1 + 2 * max(R.y, 0)), smoothstep(-0.15, 0.1, R.y)), dkA);
            cc *= lerp(0.35, 1, smoothstep(-0.2, 0.15, R.y));   // (below the horizon the road: darker; dev.234: a soft horizon, it was a sharp line on the curves, the user)
            // (2.2.0-dev.227: petrol-blue streaks on grey paint, the user: the game's cube's blue sky x Fresnel near 1 where
            // the 8-bit normals graze the view (flickering in streaks). Its colour mostly the brightness, the Fresnel from N.V
            // no lower than 0.3)
            cc = lerp(cc, Lum(cc), 0.85);   // (dev.233: 0.85)
            float3 coatE = 4 * cc * PbrEnv(0.04, 0.08, max(ndvSat, 0.3)) * ao * P2.x * P44.z;
            add += coatE * lerp(P9.z, 1, saturate((Lum(G[L0.x].xyz) - 0.5) / 2));
        }
    }
    float hazeT = 1, shafts = 1;
    float3 insc = 0;
    if (!(L2.z & F_AIRLATER)) insc = AirLight(rel, dist, noise, (L2.z & F_SHADOW) != 0, halfShafts, camPos, hazeT, shafts);

    [branch] if (P40.x > 0.5) {   // 2.2.0-dev.76: Thermal
        float dayK = ourSun ? P18.w : saturate(Lum(Lc) * 0.5);
        float aL = Lum(albedo);
        float sunI = saturate(Lum(sunNew) / max(Lum(LcN) * max(aL, 0.02) * 0.3183 * max(P2.y, 1e-3), 1e-5));
        float metal = saturate((Lum(Sp.rgb) - 0.06) * 20);
        float veg = saturate((albedo.g - max(albedo.r, albedo.b)) * 10) * saturate(aL * 20);
        float h = 0.36 + 0.06 * dayK;                                       // the air
        h += 0.30 * sunI * (1 - 0.6 * saturate(aL * 2));                    // the sun's heat (dark things more)
        h += saturate(n.y) * (1 - saturate(aL * 2)) * (0.05 + 0.08 * dayK);  // the ground keeps the day's heat
        h -= 0.10 * veg;
        h = lerp(h, 0.14 + 0.25 * h, metal * 0.75);                          // metal, glass: the cold sky mirrored
        h = max(h, ThermalCar(world, tCarMask.Load(int3(i.pos.xy, 0))));
        h = lerp(h, 0.3, 1 - exp(-dist / 700));                              // the air between
        return Out(o, dest, 0, ThermalOut(h));
    }
    bool dbg = true;
    float3 dv = 0;
    if (mode == 2) dv = contact.xxx;
    else if (mode == 54) dv = gPN > 0.5 ? float3(Lum(dest.rgb * K), Lum(gPSbx) * 4, Lum(add - gPSbx)) : dest.rgb * 0.15;   // 2.2.0-dev.509: the new paint's parts: red = its colour (the frame x K), green = the sky soft box x4, blue = the rest added (sun, lamps, coat lobes)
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
    else if (mode == 23 || mode == 48) dv = lamps * 4;  // lamp light alone (x4); 2.2.0-dev.271: 48 with the screen rays' tint
    else if (mode == 49) {   // 2.2.0-dev.275: lamps per screen tile (the depth-cut set, C / D: LampShade's loop): blue 1, green 3, yellow 15, red 63+
        int2 tl = clamp(int2(i.t0.xy * float2(LampN.yz)), 0, max(LampN.yz - 1, 0));
        uint4 ta = tTileC.Load(int3(tl, 0)), tb = tTileD.Load(int3(tl, 0));
        uint cn = PopC(ta.x) + PopC(ta.y) + PopC(ta.z) + PopC(ta.w) + PopC(tb.x) + PopC(tb.y) + PopC(tb.z) + PopC(tb.w);
        float t = saturate(log2(cn + 1.0) / 6);
        float3 rp = t < 0.334 ? lerp(float3(0, 0.05, 0.6), float3(0, 0.65, 0.2), t * 3) : t < 0.667 ? lerp(float3(0, 0.65, 0.2), float3(0.9, 0.8, 0), t * 3 - 1) : lerp(float3(0.9, 0.8, 0), float3(1, 0, 0), t * 3 - 2);
        float2 tf = frac(i.t0.xy * float2(LampN.yz));
        float edge = any(tf < 0.04) ? 0.5 : 1;
        dv = cn == 0 ? saturate(lamps * 4) * 0.3 : (rp * 0.55 + saturate(lamps * 4) * 0.45) * edge;
    }
    else if (mode == 43) {   // 2.2.0-dev.74: the strongest lamp's shadow (full-size split pass; dark grey: not worked out here)
        float4 g = gLsDbg;
        float hit = 1 - g.z;
        if (g.w < -1.5 && g.y == 0 && g.z == 1 && g.x == 1) dv = 0.08;   // nothing done here
        else if (g.w < -1.5) dv = float3(0.35 + 0.5 * hit, 0.05, 0.4);     // a lamp with no map: purple (red where its screen ray hit)
        else {
            float m = g.x * 0.45;
            dv = float3(m + 0.55 * hit, m + 0.45 * (g.y > 0.5 ? 1 : 0) + 0.1 * (g.y > 0.2 && g.y < 0.5 ? 1 : 0), m + (g.w > 2.5 ? 0.45 : g.w < 0.5 ? 0.25 : 0));
        }
    }
    else if (mode == 22) dv = bounce;                    // bounce source: green = previous frame, red = sun only
    else if (mode == 18) dv = cascDbg < 0 ? 0 : cascDbg < 0.5 ? float3(1, 0.3, 0.3) : cascDbg < 1.5 ? float3(0.3, 1, 0.3) : cascDbg < 2.5 ? float3(0.3, 0.3, 1) : float3(1, 0.9, 0.2);
    else if (mode == 33) dv = P14.w > 0.5 ? tSunRaw.Load(int3(int2(i.pos.xy) * int2(SP3.xy) / int2(SP3.zw), 0)).xxx : 0;   // our shadow, this frame alone
    else if (mode == 50) {   // 2.2.0-dev.328: the sun shadow on the car: green = the paint found (the car's own shadow care), yellow = a car
        // without the paint found (none of it), grey = not a car; brightness = this frame's shadow
        float v = P14.w > 0.5 ? tSunRaw.Load(int3(int2(i.pos.xy) * int2(SP3.xy) / int2(SP3.zw), 0)).x : 1;
        float pmz = abs(tPaintMask.SampleLevel(sPoint, i.t0.xy, 0)), pdm = pmz - i.t1.w;
        float pc = pmz > 0 && abs(pdm) > 1e-9 && abs(length(i.t1.xyz / pdm) - dist) < dist * 0.01 + 0.03 ? 1 : 0;
        float b = 0.25 + 0.75 * v;
        dv = pc > 0 ? float3(0.1, b, 0.1) : gCarPix > 0 ? float3(b, b, 0.1) : b * 0.4;
    }
    else if (mode == 34) dv = envS * 4;                                  // the sky reflected (modern lighting), x4
    else if (mode == 44) dv = float3(saturate(dbgLA * 0.5), Lum(fA) * 0.5, dkA);   // 2.2.0-dev.112: the deck's ratio (x0.5), its factor used (x0.5), the deck
    else if (mode == 45) dv = K * 0.5;                                   // 2.2.0-dev.112: the sky light's factor in all (x0.5)
    else if (mode == 35) dv = sqrt(pAlpha) * lerp(float3(0.35, 0.6, 1), 1, PbrMatteK(Sp) > 0.99 ? 1 : 0);   // roughness (white = rough); 2.2.0-dev.214: blue = made matte (MatteSheen)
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
        { float bk = WetBendK(i.t1, X, Y, i.pos.xy, dist); w *= bk; pd *= bk; }   // (2.2.0-dev.403)
        { float sg = 1 - SoftGround(i.t0.xy, tDepth.SampleLevel(sPoint, i.t0.xy, 0).x); w *= sg; pd *= sg; }
        float upF = saturate((WetUp(n, gN).y - 0.7) * 5);
        dv = lerp(dest.rgb * 0.3, float3(0.15, 0.35, 1), saturate(w)) + pd * 0.6;
        // (dev.215: red only under a cover (the rain map); dim yellow: dry for another reason (its colour, WetGround off ground, too steep); it
        // painted all of these red: "red where there is no roof", the user)
        if (upF > 0.5 && cv > 0.5 && P12.y > 0) dv = float3(0.8, 0.15, 0.1);
        else if (upF > 0.5 && w <= 0.02 && P12.y > 0) dv = float3(0.35, 0.3, 0.08);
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
    float3 dropK0 = K;     // 2.2.0-dev.94: (K before the drops: what they darken, the sun's and the lamps' light too)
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
            // 2.2.0-dev.302: the wheels apart (WheelBeadAt); the paint under another part in its face's view (the deck under
            // the wing, seen from above): its own surface, beads only (it took the view ray's way out: the wing's drops,
            // stretched along the ray: the user's blue streaks)
            bool wheel = WheelHere(i.t0.xy, i.t1, dist) > 0.5, occl = false;
            if (!wheel && pl < 0 && lp.y < 0.75 && paintHere < 0.5) wheel = true;   // (2.2.0-dev.305: a wheel's parts facing down, behind the spokes)
            if (wheel) {
                onCar = false;
                float3 nl0 = float3(dot(n, ax), dot(n, ay), dot(n, az));
                if (pl < 0) pl = abs(nl0.x) > abs(nl0.z) ? (nl0.x > 0 ? 1 : 2) : (nl0.z > 0 ? 3 : 4);   // (2.2.0-dev.305: its face by the sides)
            }
            float3 lS = lp;
            [branch] if (P29.z > 0.5 && pl >= 0 && !wheel) {
                float mapD = CarMapDS(pl, FaceP(pl, lp));   // (2.2.0-dev.305b: smooth; its tolerance by the slope)
                float off = mapD >= 0.99999 ? -1 : FaceSurf(pl, mapD) - FaceOut(pl, lp);   // > 0: under the shape's surface
                float tol = CarMapTol(pl, float3(dot(n, ax), dot(n, ay), dot(n, az)));
                if (off > tol && paintHere > 0.5) occl = true;
                else if (off > tol && lp.y < 0.75) { wheel = true; onCar = false; }   // (2.2.0-dev.303: low, not paint, inside the shape: a rim the wheel mask missed, an intake: no glass this low)
                else if (off > tol) {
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
                } else if (off < -tol) { onCar = false; wheel = lp.y < 0.75 && paintHere < 0.5; }   // (2.2.0-dev.303: low and out of the shape: a rim's face)
            }
            float2 pp = FaceP(max(pl, 0), lS);
            float3 Uw = pl == 1 || pl == 2 ? az : ax, Vw = pl == 0 ? az : ay;
            DropMetricSet(max(pl, 0), float3(dot(nS, ax), dot(nS, ay), dot(nS, az)));   // (2.2.0-dev.302)
            float far = smoothstep(0.003, 0.009, pxs);
            // the light along the surface: the sun where it shines (shadow, caustic, lens), else the sky above
            float cosT = saturate(dot(nS, -LdN));
            float sunK = saturate(gNew * Fc * cosT * 3);
            float3 ltgR = -LdN - nS * dot(-LdN, nS);
            float2 l2 = float2(dot(ltgR, Uw), dot(ltgR, Vw));
            float sOff = min(0.8 * length(l2) / max(cosT, 0.2), 2.5);
            float2 sdir = l2 / max(length(l2), 1e-4);
            // 2.2.0-dev.94: the same for the strongest lamp (at night the drops cast no shadow)
            float3 Llw = dropLampOn ? normalize(dropLampP - world) : float3(0, 1, 0);
            float cosL = saturate(dot(nS, Llw));
            float3 ltgL = Llw - nS * dot(Llw, nS);
            float2 l2L = float2(dot(ltgL, Uw), dot(ltgL, Vw));
            float sOffL = min(0.8 * length(l2L) / max(cosL, 0.2), 2.5);
            float2 sdirL = l2L / max(length(l2L), 1e-4);
            float shL = 0, causL = 0;
            float3 upT = ay - nS * dot(ay, nS);
            float3 Lt = normalize(lerp(upT, ltgR, sunK) + 1e-5);
            float trail = 0, oldT = 0, bestD = 9, bestR = 1, bestF = 1, shSun = 0, causS = 0, rimL = 0;
            bool bestMove = false;
            float2 bestO = 0, bestC = 0;
            [branch] if (onCar && !occl && P28.x > 0.5) {
                float2 tc = CrAtlas(pl, pp);
                float2 trl = tDropTrail.SampleLevel(sLin, tc / float2(2000, 2250), 0);
                trail = trl.x; oldT = trl.y;
                int2 b0 = int2(floor(tc - 0.5));
                [unroll] for (int k = 0; k < 8; ++k) {   // (2.2.0-dev.284: the atlas' nearest two per texel)
                    uint2 id2 = tDropAtlas.Load(int3(clamp(b0 + int2(k & 1, (k >> 1) & 1), int2(0, 0), int2(1999, 2249)), 0));
                    uint id = k < 4 ? id2.x : id2.y;
                    if (id == 0) continue;
                    uint idx = id - 1;
                    int3 sq = int3(idx % 128, idx / 128, 0);
                    float4 S = tDropS.Load(sq), Vd = tDropV.Load(sq);
                    if (S.z <= 0 || abs(S.w - pl) > 0.5) continue;
                    float fade = saturate((S.w - pl) * 40);   // (1.81c: its age: in over 0.25 s)
                    float sp = length(Vd.xy);
                    float2 tl = Vd.zw - S.xy; tl = dot(tl, tl) > 0.0009 ? 0 : tl;   // (2.2.0-dev.306: to the tail's end, a rope dragged behind it)   // (carrain.inc's runlet)
                    float t = saturate(dot(pp - S.xy, tl) / max(dot(tl, tl), 1e-12));
                    float rr = DropFarR(S.z, pxs) * lerp(1, 0.3, saturate(t * length(tl) / max(S.z, 1e-4) / 2.4));   // (dev.102: bigger far away; dev.104: at most CarDropsFarMax; 2.2.0-dev.305: a round head (the user's reference), a thin trail from ~1 r behind it: it was a stretched blob; dev.305b: a straight taper over 2.4 r, a teardrop (a pinch made tadpoles))
                    float2 o = DropMetric((pp - S.xy - tl * t) / rr);   // from its axis, in radii (2.2.0-dev.302: on the surface)
                    float d = length(o);
                    float fwk = pxs / rr, Rk = sqrt(1 + 0.25 * fwk * fwk);   // the pixel in its radii; how far it spreads
                    if (d / Rk < bestD) { bestD = d / Rk; bestO = o; bestR = rr; bestMove = sp > 1e-3; bestF = fade; bestC = S.xy; }
                    float res = glass ? 0 : saturate(1.6 - fwk) * fade;   // (its shadow, focused spot, rim line: resolved, on paint)
                    float lenS = length(o + sdir * sOff);
                    shSun = max(shSun, (1 - smoothstep(0.8, 1.05, lenS)) * smoothstep(0.9, 1.1, d) * res);
                    causS = max(causS, (1 - smoothstep(0.08, 0.32, lenS)) * (d > 0.95 ? 1.0 : 0.6) * res);
                    rimL = max(rimL, smoothstep(0.85, 1.0, d) * (1 - smoothstep(1.0, 1.25, d)) * res);
                    float lenL = length(o + sdirL * sOffL);   // (dev.94: the lamp's)
                    shL = max(shL, (1 - smoothstep(0.8, 1.05, lenL)) * smoothstep(0.9, 1.1, d) * res);
                    causL = max(causL, (1 - smoothstep(0.08, 0.32, lenL)) * (d > 0.95 ? 1.0 : 0.6) * res);
                }
            }
            // the track a run leaves: tiny droplets (only there)
            // (2.2.0-dev.91/92 the wet car: + its old track's sparse beads, the mist (CarMist): CarBeadAt; a damp film far away)
            float2 oR = 0;
            float sR = 0, wR = 0;
            float mist = onCar ? CarMistAmt(pl, trail, oldT) : 0;
            float nearC = 1 - smoothstep(0.0012, 0.004, pxs);
            float dR = onCar ? CarBeadAt(pp, pxs, trail, oldT, mist, oR, sR, wR) : -1;
            [branch] if (wheel && pl >= 0) {   // (2.2.0-dev.302: the wheels: static droplets, standing only)
                float still = saturate(P48.z * 20);   // (2.2.0-dev.307: gathered on the CPU, flung off on the move: was this frame's speed)
                float metal = saturate((dot(Sp.rgb, float3(0.2126, 0.7152, 0.0722)) - 0.08) * 12);
                dR = WheelBeadAt(pl, lp, pxs, metal, saturate(RN2.x * 2) * saturate(P27.w / 0.7) * P48.z, still, oR, sR, wR);   // (2.2.0-dev.305b: x2)
            }
            float fw = pxs / bestR, Rs = sqrt(1 + 0.25 * fw * fw);
            float cov = 0, x = 0, s = saturate(1.6 - fw);
            float2 dir2 = 0;
            // 2.2.0-dev.283 (CarRivulets): a rivulet where no drop is (before the beads); caK: the water's slope at its edge
            // (a drop's cap ~80 deg, a rivulet's ridge ~50)
            float caK = 0.985, xRv = 0, sRv = 0, hwRv = 1;
            float2 dRv = 0;
            float cRv = onCar && !occl && P28.x > 0.5 && bestD >= 1 ? RivuletAt(pl, pp, pxs, xRv, dRv, sRv, hwRv) : 0;
            if (bestD < 1) { cov = saturate((1 - bestD) * Rs / (0.5 * fw + 0.08)) / DropSpread(Rs) * bestF; x = min(bestD * Rs, 0.999); dir2 = bestO / max(length(bestO), 1e-4); }
            else if (cRv > 0.001) { cov = cRv; x = xRv; dir2 = dRv; s = sRv; caK = 0.6; }   // (2.2.0-dev.287: 0.6 (~37 deg), was 0.78: a thin film)
            else if (dR > 0) { cov = smoothstep(0, 0.15, dR) * wR; x = 1 - dR; dir2 = oR / max(length(oR), 1e-4); s = sR; }   // (dev.91: its weight and how well it is seen, by kind)
            float rivK = bestD >= 1 && cRv > 0.001 ? 1 : 0;   // (2.2.0-dev.287: a rivulet: its average a film's)
            cov = saturate(cov * P33.w);   // (1.88: CarDropsVisible: a far drop's share of its pixel x this)
            float fwG = bestD < 1 ? fw : cRv > 0.001 ? pxs / hwRv : 1.6 - s;   // (2.2.0-dev.284: the pixel in the water's radii: the glint)
            // 2.2.0-dev.95: far away (a pixel over 3 .. 10 mm) the drops' share of the paint round it (the atlas' nearest
            // drop alone missed most of them: they were gone beyond a few metres, the user)
            [branch] if (onCar && !occl && P28.x > 0.5 && pxs > 0.003) {
                float dn = saturate(tDropDens.SampleLevel(sLin, CrAtlas(pl, pp) / float2(2000, 2250), 0) * P33.w * DropGrow(pxs) * DropGrow(pxs)) * smoothstep(0.003, 0.01, pxs);
                if (dn > cov) { cov = dn; s = 0; x = 0.5; fwG = 99; rivK = 0; }
            }
            dropDbg = float3(bestD < 1 ? (bestMove ? 0.1 : 1.0) : 0, bestD < 1 && bestMove ? 1.0 : 0, dR > 0 ? 0.8 : 0) * saturate(cov * 4) + float3(0.9, 0.8, 0) * trail * 0.5;
            // (view 37) 1.80: the car's baked shape: green where the drops sit on this surface, blue on the glass in front
            // of it, red: none (out of the shape: a wheel)
            if (mode == 37 && P29.z > 0.5) dropDbg += wheel ? float3(0.3, 0, 0.3) : !onCar ? float3(0.4, 0, 0) : glass ? float3(0, 0.1, 0.45) : occl ? float3(0.3, 0.22, 0) : float3(0, 0.3, 0);   // (2.2.0-dev.302: wheels violet, paint under another part (beads only) brown)
            // far away (a pixel over ~4 mm of paint): the fine droplets' average (a little darker, the sky's sheen)
            if (onCar) {
                float ndv0 = saturate(dot(nS, toC));
                float avgCov = max(0.15 * rk * far, 0.35 * mist * (1 - nearC));   // (dev.91: + the mist where its beads are not seen one by one; dev.92: stronger)
                add += PanoSky(reflect(-toC, nS), 0.8) * (0.05 + 0.3 * pow(1 - ndv0, 3)) * avgCov;
                K *= 1 - 0.2 * avgCov;
                // 2.2.0-dev.91: the damp film all over (also where the mist was wiped): the paint a little darker and deeper,
                // a soft sheen of the sky at a grazing view
                float film = glass ? 0 : P40.y * saturate(P40.z);
                K *= (1 - 0.1 * film) * (1 - 0.04 * saturate(oldT) * (glass ? 0 : 1));   // (dev.92: stronger; an old track a little darker)
                add += PanoSky(reflect(-toC, nS), 0.7) * pow(1 - ndv0, 4) * 0.06 * film;
            }
            K *= 1 - 0.3 * rimL;                                     // where its rim meets the paint
            add -= sunNew * saturate(shSun - causS) * 0.7;           // the sun in its shadow
            add += sunNew * causS * 1.4;                             // focused: brighter than the direct sun
            add -= lampsSurf * saturate(shL - causL) * 0.7;          // (dev.94: the lamp's: its shadow, its focused spot)
            add += lampsSurf * causL * 1.4;
            K *= 1 - 0.08 * saturate(trail) * (glass ? 0 : 1);      // its track, wet
            if (cov > 0.001) {
                // the cap at this point (the pixel smaller than the drop): tilted by asin(x sin 80 deg) at x radii
                float st = x * caK, tilt = min(st / sqrt(1 - st * st), 5.0);   // (2.2.0-dev.283: caK, a rivulet's ~50 deg)
                float3 tw = Uw * dir2.x + Vw * dir2.y;
                tw -= nS * dot(tw, nS); tw /= max(length(tw), 1e-5);   // (2.2.0-dev.302: along the surface, not the face's plane)
                float3 nd = normalize(nS + tw * tilt);
                float ndv = saturate(dot(nd, toC));
                float fr = 0.02 + 0.98 * pow(1 - ndv, 5);
                float3 rv = reflect(-toC, nd);
                float3 env = lerp(max(ambient, 0) * 0.25, PanoSky(rv, 0.97), saturate(rv.y * 4 + 0.5));
                float3 hv = normalize(toC - LdN);
                // 2.2.0-dev.284 (the user: in the sun the drops were unseen): the sun's glint a pin-point (a ~ 0.03), widened to
                // the normal's turn across the pixel (dth) at its own brightness: a sparkle a pixel wide, not lost between the
                // pixels (it was ~0.1 px: point-sampled, mostly missed) nor dimmed to the average (a photo's: it clips white)
                float dth = caK * fwG / sqrt(max(1 - st * st, 0.05));
                float aS = 0.0008 + 0.25 * dth * dth, aL = 0.0025 + 0.25 * dth * dth;
                float ndh = saturate(dot(nd, hv)), dg = ndh * ndh * (aS - 1) + 1;
                float fs = 0.02 + 0.98 * pow(1 - saturate(dot(hv, toC)), 5);
                float sunLit = gNew * Fc * P2.y * (wheel ? P48.y : P48.x) * (!wheel && bestD >= 1 && cRv <= 0.001 && dR > 0 ? P48.w : 1);   // (2.2.0-dev.308: CarDropsSparkle, was 0.12)   // (2.2.0-dev.307b: the film's fine beads (CarMist, 1-5 mm, one per few mm) a glint x0.12: each at full strength made a sparkling grid in the sun)   // (2.2.0-dev.307: CarDropsSunGlint / CarDropsWheelGlint, the user: too bright, a sparkling grid)
                float3 sunS = LcN * min(aS * aS / 0.0008 / (3.14159 * dg * dg) * fs / (4 * max(ndv, 0.1)), 16) * saturate(dot(nd, -LdN)) * sunLit;   // (2.2.0-dev.287: at most 16, was 40: the bloom made every drop glow)
                // 2.2.0-dev.93: the lamps' light on it (at night the drops were unseen: only the sky and the sun lit them):
                // the light reaching the paint here (the lamps' share of it over the paint's colour), a pin-point glint
                // towards the strongest lamp (else from above), and the lens' bright spot
                float3 Llp = dropLampOn ? normalize(dropLampP - world) : float3(0, 1, 0);
                float3 hl = normalize(toC + Llp);
                float ndl2 = saturate(dot(nd, hl)), dl2 = ndl2 * ndl2 * (aL - 1) + 1;
                float fl2 = 0.02 + 0.98 * pow(1 - saturate(dot(hl, toC)), 5);
                float3 lampIn = min(lampsSurf / max(Lum(albedo), 0.15), 8);
                float3 lampS = lampIn * min(aL * aL / 0.0025 / (3.14159 * dl2 * dl2) * fl2 / (4 * max(ndv, 0.1)), 30) * saturate(dot(nd, Llp));
                // the overcast sky's own highlight (its bright part above): a soft spot on the drop's upper side
                float3 hz = normalize(toC + float3(0, 1, 0));
                float nz = saturate(dot(nd, hz)), dz = nz * nz * (0.06 - 1) + 1;
                float3 skyS = PanoSky(float3(0, 1, 0), 0.6) * min(0.06 / (3.14159 * dz * dz), 5) * fr * (wheel ? 1.0 : 0.4);
                if (wheel) { float dz2 = nz * nz * (0.012 - 1) + 1; skyS += PanoSky(float3(0, 1, 0), 0.6) * min(0.012 / (3.14159 * dz2 * dz2), 25) * max(fr, 0.05) * 0.8; }   // (2.2.0-dev.306: the wheels' droplets a small bright sky glint, the user: grey, too clear)   // (2.2.0-dev.288: 0.4, was 0.6; dev.305b: the wheels' 1.0)
                float edge = smoothstep(0.55, 0.95, x);
                // the lens: the light it takes in gathers on its side away from the light, mid-radius
                float toL = dot(normalize(tw + 1e-5), Lt);
                float lensB = saturate(-toL) * saturate(x * (1.2 - x) * 3);
                float3 eAdd = env * fr + sunS + skyS + lampS + (sunNew * 0.9 + max(ambient, 0) * 0.15 * (1 - sunK) + lampIn * 0.3) * lensB - sunNew * 0.5 * edge;   // (dev.93: + the lamps)
                float eK = 1 - ((wheel ? 0.2 : 0.08) + (wheel ? 0.35 : 0.62) * edge + 0.15 * saturate(toL) * (1 - edge)) * (1 - fr);   // (2.2.0-dev.306: the wheels' body a little darker: contrast on the metal)   // (2.2.0-dev.305b: the wheels' rim lighter: on the tyre a dark ring read as a bump)
                // its average (the pixel bigger than it): ~10% of the sky mirrored (more at a grazing view), the sun's
                // glint spread over it (a mirror ball's: a quarter of its Fresnel), the paint through it darker
                float fA = 0.02 + 0.98 * pow(1 - saturate(dot(hv, toC)), 5);
                // 2.2.0-dev.287 (the user: the drops and the paths glow): the sun's glint on a drop under a pixel on one drop in 8
                // (by its place; a running one twinkles), the rest at a quarter of its Fresnel (a mirror ball's average) x 4;
                // a rivulet: a thin film (its sky a quarter, its glint in the resolved part only)
                float spk = rivK > 0.5 ? 0 : WetHash(floor(bestC / 0.0004) + pl * 17.3) < 0.125 ? 1 : 0.04;
                // (2.2.0-dev.288, the user: still too bright; unseen in a strong reflection: its sky 0.06 at any angle (the paint's
                // reflection rises at a grazing view, a drop's average does not: its cap's normals spread): darker specks there)
                float3 aAdd = (PanoSky(reflect(-toC, nS), 0.6) * 0.06 +
                              PanoSky(float3(0, 1, 0), 0.6) * 0.03) * (1 - 0.75 * rivK) +   // (dev.94: 0.12, 0.06: were 0.08, 0.03; dev.287: 0.1, 0.05; dev.288: 0.06, 0.03)
                              // (2.2.0-dev.284: the sun's glint back (a comment had taken it since dev.94): a sparkle, the
                              // glint's own brightness x how big the drop is in the pixel, where its cap holds the half way)
                              LcN * min(1 / (3.14159 * 0.0008) * fA / 4, 8) * spk * pow(saturate(1.5 / max(fwG, 0.01)), 2) * sunLit * (wheel ? 1 : P48.w) *   // (2.2.0-dev.308: CarDropsSparkle: drops under a pixel)
                                 
                                  step(sqrt(1 - caK * caK), dot(hv, nS)) * saturate(dot(nS, -LdN) * 3 + 0.5) +
                              lampIn * fl2 * 0.5 * step(0.17, dot(hl, nS));   // (dev.93: the lamps' glint spread over it)
                add += lerp(aAdd, eAdd, s) * cov;
                K *= 1 - cov * (1 - lerp(lerp(0.6, 0.88, rivK), eK, s));   // (dev.94: 0.6 under the pixel: was 0.75, the drops unseen from the camera; dev.287: a rivulet's film 0.88)
            }
        }
        // 2.2.0-dev.94: what the drops darkened (their bodies, rims, the film) darkens the sun's and the lamps' light on
        // the paint too (K is the sky / game light's alone: at night, lamp-lit, the drops looked clear)
        add -= (sunNew * warm + lampsSurf) * (1 - saturate(K / max(dropK0, 1e-5)));
    }
    if (mode == 37) return Out(o, dest, 0, dest.rgb * 0.12 + dropDbg);   // 1.76: the car's rain drops (debug)
    // 1.98c: on cars our sun by a ratio, not by taking the game's out: their paint is not lit by the sun as sunOrig says
    // (view 7: a silver car bright where the frame had far less). While the sun shines ours went in for it and the error
    // cancelled; under a deck ours is ~0 and sunOrig x K was taken out of a pixel that never held it: below 0 per
    // channel, the hue inverted (a red car teal, a white one black, the user). Now the pixel x (sky + ours) / (sky +
    // the game's) by brightness (the sky light: the game's cube as its sun pass has it); it can only darken or brighten.
    [branch] if (P49.x > 0) add += FlashLight(world, n, normalize(-rel), albedo, (L2.z & F_SPEC) ? Sp.rgb : 0.04, power, ao);   // 2.2.0-dev.346: lightning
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
    int nd = P39.z > 0.5 && sCar < 0.5 ? 2 : 4, par = (int)P2.w & 1;
    // 2.2.0-dev.111: a sample hidden by a thing well in front of it (a sign, a post, a car near the camera: the surface
    // there unseen) counted as open sky: behind a beacon's sign a lit wedge on the planks, its edges meeting at the sign
    // (the user, "long-standing"); such a direction now takes the seen directions' mean for its hidden share
    float vD[4], hD[4], sumK = 0, wK = 0;
    [unroll] for (int k0 = 0; k0 < 4; ++k0) { vD[k0] = 1; hD[k0] = 0; }
    [unroll] for (int k = 0; k < 4; ++k) [branch] if (k < nd) {
        int a = nd == 2 ? k * 2 + par : k;
        float ang = (a + noise) * 1.5707963;
        float3 dir = tx * cos(ang) + ty * sin(ang);
        float hs = 0, hid = 0;                                 // the highest horizon so far (sine); hidden samples
        RayProj rp = ProjSetup(start, dir, i.t1, X, Y, dd);
        bool alive = true;
        [unroll] for (int s = 0; s < 6; ++s) {   // (1.65: read together)
            float f = (s + frac(noise * 7.13 + a * 0.37)) / 6;
            float2 dp; float4 rayAt;
            float tS = R * f * f + 0.1;
            alive = alive && ProjAt(rp, tS, i.t1, X, Y, dp, rayAt);
            float2 uv = (i.pos.xy + dp) / Size.xy;
            alive = alive && all(uv >= 0) && all(uv <= 1);
            float z = tDepth.SampleLevel(sPoint, uv, 0).x - rayAt.w;
            float3 v = rayAt.xyz / z - rel;                     // the surface seen there, from the point
            float lv = length(v);
            float sh = dot(v, n) / max(lv, 1e-4);
            float fall = saturate(1 - lv * lv / (R * R * 1.5));
            float dS = length(rayAt.xyz / z), dP = length(start + dir * tS);   // (dev.111: seen there; the sample itself)
            bool fg = alive && abs(z) >= 1e-9 && dP - dS > 1 + 0.1 * dP && sh * fall < 0.15;
            if (fg) hid += 1.0 / 6;
            else if (alive && abs(z) >= 1e-9) hs = max(hs, sh * fall);   // (the sky there: nothing)
        }
        // 1.66 (SkyOcclusionCosine): the sky's share above a horizon of sine h, weighted by cos (as light falls on the
        // surface: GTAO's integral) is 1 - h^2; the plain angle share 1 - h darkened low horizons as much as high walls
        vD[k] = P25.x > 0.5 ? 1 - hs * hs : 1 - hs;
        hD[k] = hid;
        sumK += vD[k] * (1 - hid); wK += 1 - hid;
    }
    float mK = wK > 0.05 ? sumK / wK : 1;
    [unroll] for (int k2 = 0; k2 < 4; ++k2) if (k2 < nd) vis += lerp(vD[k2], mK, hD[k2]);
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
    // 2.2.0-dev.11: the player's car: as its bounce light (PS_GIBlur): no history (on its low body there was none, the
    // grain stayed; carried with the car it smears), a wide average of this frame (12 x 12, one surface: distance, normal)
    if (c.w < 5e4) {
        float ddc = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x - i.t1.w;
        if (abs(ddc) > 1e-9 && OnPlayer(i.t1.xyz / ddc + G[L1.w].xyz)) {
            int2 fmax = hmax * 2 + 1;
            float3 nc = normalize(tNormal.Load(int3(min(p * 2, fmax), 0)).xyz * 2 - 1);
            float a2 = 0, w2 = 0;
            [loop] for (int yy = -6; yy < 6; ++yy)
                [loop] for (int xx = -6; xx < 6; ++xx) {
                    int2 q = clamp(p + int2(xx, yy), 0, hmax);
                    float4 h = tHalf.Load(int3(q, 0));
                    float3 nh = normalize(tNormal.Load(int3(min(q * 2, fmax), 0)).xyz * 2 - 1);
                    float wn = saturate(dot(nc, nh)); wn *= wn; wn *= wn;
                    float w = saturate(1 - abs(h.w - c.w) / (c.w * 0.05 + 0.15)) * wn + 1e-5;
                    a2 += h.x * w; w2 += w;
                }
            return float4(a2 / w2, c.yzw);
        }
    }
    float acc = 0, ws = 0, m1 = 0, m2 = 0, nn = 0;
    float accY = 0, yLo = 1, yHi = 0;   // 2.2.0-dev.397: the shafts (y) smoothed too: 16 steps at half size were grain
    [unroll] for (int y = -2; y <= 2; ++y)
        [unroll] for (int x = -2; x <= 2; ++x) {
            float4 h = tHalf.Load(int3(clamp(p + int2(x, y), 0, hmax), 0));
            float same = saturate(1 - abs(h.w - c.w) / (c.w * 0.03 + 0.1));
            float g = (abs(x) == 2 ? 1 : abs(x) == 1 ? 4 : 6) * (abs(y) == 2 ? 1 : abs(y) == 1 ? 4 : 6);
            acc += h.x * (same * g + 1e-4);
            accY += h.y * (same * g + 1e-4);
            ws += same * g + 1e-4;
            if (same > 0.5 && abs(x) <= 1 && abs(y) <= 1) { m1 += h.x; m2 += h.x * h.x; nn += 1; yLo = min(yLo, h.y); yHi = max(yHi, h.y); }
        }
    float r = acc / ws, sy = accY / ws;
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
                float hy = tAoHist.SampleLevel(sLin, puv, 0).y;
                if (hy == hy) sy = lerp(sy, clamp(hy, min(yLo, sy) - 0.04, max(yHi, sy) + 0.04), 0.7);
            }
        }
    }
    return float4(r, sy, c.zw);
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
    sCar = OnPlayer(rel + G[L1.w].xyz) ? 1 : 0;
    float noise = sCar > 0.5 ? IgnStill(i.pos.xy) : Ign(i.pos.xy);
    o.a = float4(ScreenAO(i, rel, n, dd, dist, noise, X, Y) * SkyVis(i, rel, n, dd, dist, noise, X, Y),
                 (((L2.z & F_SHADOW) || P50.w > 0.5) && P5.x > 0 && P4.y > 0) ? MarchShafts(rel, dist, noise) : 1,   // (dev.397: + our maps)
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
    // 2.2.0: the full-size G-buffer's normal too (one surface: a car's panel did not take its neighbour's light: patches)
    int2 fmax = hmax * 2 + 1;
    float3 nc = normalize(tNormal.Load(int3(min(p * 2, fmax), 0)).xyz * 2 - 1);
    // 2.2.0-dev.10: the player's car: no history (carried with the car by a few-frames-old matrix it smeared into mush
    // while driving), a wide average of this frame instead (16 x 16 texels: the 4x4 pattern 16 times over),
    // one surface by the distance and the normal
    if (dc < 5e4) {
        float ddc = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x - i.t1.w;
        if (abs(ddc) > 1e-9 && OnPlayer(i.t1.xyz / ddc + G[L1.w].xyz)) {
            float3 a2 = 0; float w2 = 0;
            [loop] for (int yy = -8; yy < 8; yy += 2)
                [loop] for (int xx = -8; xx < 8; xx += 2) {
                    [unroll] for (int s = 0; s < 4; ++s) {   // (each 2x2 cell: all four: the pattern stays whole)
                        int2 q = clamp(p + int2(xx + (s & 1), yy + (s >> 1)), 0, hmax);
                        float4 h = tGIRaw.Load(int3(q, 0));
                        float3 nh = normalize(tNormal.Load(int3(min(q * 2, fmax), 0)).xyz * 2 - 1);
                        float wn = saturate(dot(nc, nh)); wn *= wn; wn *= wn;
                        float w = saturate(1 - abs(h.w - dc) / (dc * 0.05 + 0.15)) * wn + 1e-5;
                        a2 += h.rgb * w; w2 += w;
                    }
                }
            return float4(a2 / w2, dc);
        }
    }
    [unroll] for (int y = -2; y < 2; ++y)
        [unroll] for (int x = -2; x < 2; ++x) {
            int2 q = clamp(p + int2(x, y), 0, hmax);
            float4 h = tGIRaw.Load(int3(q, 0));
            float3 nh = normalize(tNormal.Load(int3(min(q * 2, fmax), 0)).xyz * 2 - 1);
            float wn = saturate(dot(nc, nh));
            wn *= wn; wn *= wn;
            float w = saturate(1 - abs(h.w - dc) / (dc * 0.03 + 0.1)) * wn + 1e-4;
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
// 2.2.0-dev.347: lightning's glow in the reflected sky (P47.z: the clouds' flash now, P49.yzw towards it), as sky.inc's
float3 FlashSky(float3 d)
{
    if (P47.z <= 0) return 0;
    float dl = max(length(P49.yzw), 1e-4), side = saturate(dot(d, P49.yzw / dl));
    return float3(0.78, 0.84, 1.0) * P47.z * (0.25 + 0.75 * side * side * side + 1.5 * dl * pow(side, 24)) * 0.75;
}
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
    return r * P26.x + FlashSky(d);   // (2.2.0-dev.347: lightning, at once: the panorama is not written while it flashes)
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

// 2.2.0-dev.127: what a ray pixel did (views 46, 47) and what the apply takes from it (the share)
static float gSsrStage, gSsrSteps;   // 0 sky, 1 far, 2 nothing to reflect (SsrNone), 3 dry / no reflection, 4 ray: no hit, 5 hit
// the share (s0, s1 of PS_SSR): wet, puddle, standing water, covered | the wet gloss, lawn (screen), lawn (map), 1 = made
float3 SsrHeat(float t) { return t < 0.5 ? lerp(float3(0, 0.2, 1), float3(0, 1, 0), t * 2) : lerp(float3(0, 1, 0), float3(1, 0, 0), t * 2 - 1); }
float4 SsrRay(PSIn i, inout float gl, inout float th, inout float4 hi, out float4 s0, out float4 s1)
{
    gSsrStage = 0; gSsrSteps = 0; s0 = 0; s1 = 0;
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
    if (Wm.w > 0.002 && Wm.w < 0.01) return float4(0, 0, 0, 6e4);   // (2.2.0-dev.251: a late cut-out in front (a fence): nothing here)
    gSsrStage = 1;
    if (dist > P12.z) return float4(0, 0, 0, dist);
    gSsrStage = 2;
    float4 N = tNormal.SampleLevel(sPoint, i.t0.xy, 0);
    float3 n = normalize(N.xyz * 2 - 1);
    float4 X = ddx(i.t1), Y = ddy(i.t1);
    float paint = (L2.z & F_SPEC) && !water ? PaintAt(i.t0.xy, tSpec.SampleLevel(sPoint, i.t0.xy, 0), i.t1, dist) : 0;   // (1.98c: PaintAt)
    n = NSmooth(i.t0.xy, n, max(paint, PaintHere(i.t0.xy, i.t1, dist)));   // (2.2.0-dev.225; dev.228: the mask itself)
    [branch] if (paint > 0.01 && P46.w > 0 && PaintNewHere(i.t0.xy, i.t1, dist)) {   // 2.2.0-dev.294: orange peel in the coat's reflection too
        float3 aX, aY, aZ;
        float3 lp = PaintLocal(rel + tCamPrev.Load(int3(3, 0, 0)).xyz, aX, aY, aZ);
        float pxs = length(X.xyz / dd) / max(saturate(dot(n, normalize(i.t1.xyz))), 0.2);
        // (2.2.0-dev.296: none at a grazing view: tilted, the ray went under the surface, hit the car itself: black
        // patches with stepped edges along the door's top and the sills, the user)
        n = PeelN(n, lp, aX, aY, aZ, P46.w * PeelFade(pxs) * saturate((dot(n, normalize(i.t1.xyz)) - 0.2) * 4));
    }
    if (PaintHere(i.t0.xy, i.t1, dist) > 0) gN = n;   // (2.2.0-dev.228: not its flat triangles' (the derivatives'))
    float dryOk = (L2.z & F_SPEC) ? saturate((Lum(tSpec.SampleLevel(sPoint, i.t0.xy, 0).rgb) - 0.08) * 15) : 0;   // (1.42: stricter: stones shone dry)
    dryOk *= DryChar(i.pos.xy) * (1 - SnCoverAt(i.pos.xy));   // (2.1.0 dev.14: by the ground's texture: NewLook_puddles.txt's 3rd value; dev.20: none under fallen leaves)
    float tyreK = 0;   // (2.2.0-dev.254; dev.256: the tyres' wetness in PS_Sun only: here it made them white and flat, the user)
    float tyreW = tyreK > 0 ? TyreWetNow(rel + tCamPrev.Load(int3(3, 0, 0)).xyz) : 0;
    if (!water && !(tyreK * tyreW > 0.01) && SsrNone(n, gN, N.w, dryOk, paint)) return float4(0, 0, 0, dist);   // (2.1.0: before the wetness; dev.254: not a wet tyre)
    gSsrStage = 3;
    float puddle, covered, pGloss, pWater;
    float3 alb = tDiffuse.SampleLevel(sLin, i.t0.xy, 0).rgb;
    float wet = Wetness(rel, WetUp(n, gN), i.t1, X, Y, dd, i.pos.xy, alb, rel + tCamPrev.Load(int3(3, 0, 0)).xyz, puddle, covered, pGloss, pWater);
    { float bk = WetBendK(i.t1, X, Y, i.pos.xy, dist); wet *= bk; puddle *= bk; }   // (2.2.0-dev.403: not on leaves)
    // 1.70: nothing on a car is wet road (a tyre's top under its arch shone with the sky like a puddle); its paint has its own
    { float onCarW = max(OnCarWet(rel + tCamPrev.Load(int3(3, 0, 0)).xyz, n.y), CarHere(i.t0.xy, i.t1, dist)); wet *= 1 - onCarW; puddle *= 1 - onCarW; }   // (1.98c: OnCarWet; 2.2.0-dev.252: + the car mask: the tyres' lower half under the box got the wet ground, the user)
    { float pm = saturate(paint * 4); wet *= 1 - pm; puddle *= 1 - pm; }   // (2.1.0: never on a car's paint: its mask is per pixel)
    wet = lerp(wet, tyreW * 0.6, tyreK); puddle *= 1 - tyreK;   // (2.2.0-dev.254: a wet tyre: its film, no puddle; dev.255: x 0.6: it glowed)
    // (1.97k: lawns soak it up; 1.97o: found by the screen's mask or by the map from above)
    // (1.98c: the map's on up-facing ground only: its filtered texels (0.4 m) spread onto the cars' sills and the kerbs'
    // sides, "sticking"; the blades are the screen's test's since their depth is in the depth read)
    float lawnP = SoftGround(i.t0.xy, depth), lawnW = SoftGroundW(rel + tCamPrev.Load(int3(3, 0, 0)).xyz) * saturate((n.y - 0.8) * 10);
    { float sg = 1 - max(lawnP, lawnW); wet *= sg; puddle *= sg; }
    // 2.2.0-dev.127 (the share): the wetness as the apply needs it (it worked it all out again, per pixel at full size)
    s0 = saturate(float4(wet, puddle, pWater, covered)); s1 = float4(saturate(float3(lerp(P23.y, pGloss, puddle), lawnP, lawnW)), 1);   // (the outputs written here: not held through the march)
    float wet01 = saturate(max(wet, puddle)), wetVis = smoothstep(0, 0.8, wet01);   // (1.40: as wet as WetGround says; puddles on their own)
    if (water) { wet = 1; puddle = 1; pWater = 1; pGloss = P35.w; covered = 0; wet01 = 1; wetVis = 1; lawnP = 0; lawnW = 0; }   // (1.98c)
    // wet asphalt is rough (it reflects a blurred sky: no cloud shapes in it); puddles are mirrors
    float glossDry = lerp(N.w, min(N.w, 0.45), covered);
    float gloss = lerp(glossDry, lerp(P23.y, pGloss, puddle), wet01);   // (1.44: WetSharp, was 0.62; 1.47: the puddles' own)
    gloss = lerp(gloss, 0.93, saturate(paint));   // a clear coat: sharp reflections
    if (paint > 0.01 && PaintNewHere(i.t0.xy, i.t1, dist)) gloss = 0.985;   // (2.2.0-dev.510: the new paint: mip 0 of the frame, sharp; at 0.93 half the hit came from the blurred half-size copy, the user: blurred and dull against DLSS)
    gloss = lerp(gloss, TyreGloss(tyreW), tyreK);   // (2.2.0-dev.254: a tyre's)
    // a dry floor's own gloss path goes as the floor gets wet (else both add up: puddle-shaped sky patches)
    float dryVis = SsrVis(glossDry, n.y, 0) * dryOk * (1 - wetVis);
    if (wetVis <= 0 && dryVis <= 0 && paint <= 0) return float4(0, 0, 0, dist);
    gSsrStage = 4;
    // water fills the bumps: a wet floor reflects as nearly flat, a puddle as flat (the asphalt's normal map would
    // scatter the sky into blotches)
    float flatK = wetVis * lerp(1 - P22.y, 1.0, saturate(puddle * pWater * 3)) * (1 - tyreK);   // (1.48: standing water only: damp keeps the bumps; dev.254: a tyre keeps its tread)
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
    gSsrSteps = 28;   // (2.2.0-dev.127: view 47: where the march stopped)
    // 2.2.0-dev.130 (bench tests): PerfTest 18 no march at all (what the setup, the wetness, costs alone: every ray off
    // the screen), 19 the march's first 4 groups only (16 steps, the far third left out)
    int pt = PerfT();
    int nG = pt == 18 ? 0 : pt == 19 ? 4 : 7;
    if (pt == 18) done = true;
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
                if (dfq > 0 && dfq < 0.08 + t * 0.6) { hit = true; ha = q ? t * 0.5 : 0; hb = t; uvr = uq; done = true; gSsrSteps = 0; }
            }
        }
    }
    [loop] for (int g = 0; g < nG; ++g) {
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
                if (!ok) { done = true; gSsrSteps = g * 4 + k; }
                else {
                    uvr = uv;
                    if (abs(z) < 1e-9) { lastSky = true; prevT = t; }
                    else {
                        lastSky = false;
                        if (diff > 0 && diff < 0.3 + t * 0.08 + (t - prevT) * 1.2) { hit = true; ha = prevT; hb = t; done = true; gSsrSteps = g * 4 + k + 1; }   // (1.40: + the step: long rays stepped through facades)
                        else { if (diff > 0) tHide = min(tHide, t); prevT = t; }
                    }
                }
            }
        }
        if (done) break;
    }
    if (hit) {
        gSsrStage = 5;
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
    // 2.2.0-dev.498: a paint ray going down that leaves the screen meets the road round the car, never black (the cube's
    // ground darkened under the deck: the sills mirrored black at their grazing Fresnel): at least the horizon's sky x 0.15
    if (paint > 0.01 && Rv.y < 0) sky = max(sky, PanoSky(float3(Rv.x, 0.02, Rv.z), 0.5) * 0.07 * saturate(paint * 2));   // (2.2.0-dev.508: 0.07, was 0.15: the wet ground dark in the sides' lower half)
    // 1.52: a ray that went behind something within its first metres and found nothing is under it (a car's body over
    // the road, its underside not on the screen): dark there, not the sky (white halos under cars)
    // 1.59: only from floors (a car's lights, glass, body: their rays pass behind the car's own nearer parts, then leave
    // the screen: they went black)
    float3 wpos = rel + tCamPrev.Load(int3(3, 0, 0)).xyz;
    // 2.2.0-dev.316: the reflected sky hazed as the seen one: the dome comes to the air pass as far scenery (AIR off: a
    // clear sunset; on, haze 3.3: white), the probe / the panorama are before the air: the puddles kept a clear pink sky
    // (the user). Far (30 km): up, the haze height bounds it; at the horizon, full. From the puddle (its height)
    // (dev.317: only rays going up, faded in over the first 2 deg: a car's side reflects rays going down, 30 km down
    // was all haze: the body lit white from below, the user)
    [branch] if (P4.y > 0 && Rv.y > 0) {
        float hT3, sh3;
        float3 insc3 = AirLight(Rv * 30000, 30000, 0.5, false, -1, wpos, hT3, sh3);
        float hw3 = saturate(Rv.y * 30);
        sky = lerp(sky, sky * hT3 + insc3 * (1 - hT3), hw3);
    }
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
    // 2.2.0-dev.314: the haze along the reflected way (the puddle -> the hit, tHit m): the source is the frame before the
    // air, and PS_Air hazes only the camera -> puddle part: in a haze the far things in puddles stayed clear (the user)
    [branch] if (P4.y > 0) {
        float hT2, sh2;
        float3 insc2 = AirLight(Rv * tHit, tHit, 0.5, false, -1, wpos, hT2, sh2);
        col = col * hT2 + insc2 * (1 - hT2);
    }
    // 1.98: a sharp hit (not past a car's underside): its place for PS_SSRSharp
    if (mip < 1 && !(tCar < tHit && wCar > 0.01)) hi = float4(uvr, dist, floor(mip * 64) + saturate(conf) * 0.99);
    return float4(lerp(sky, col, conf) * (tCar < tHit ? lerp(1, 0.08, wCar) : 1), dist);   // (1.70b: a far bright hit past the car's underside: the car)
}
// 1.46: + the gloss and the ray's length, on a second target
struct SsrRayOut { float4 c : SV_Target0; float2 a : SV_Target1; float4 h : SV_Target2; float4 s0 : SV_Target3; float4 s1 : SV_Target4; };
SsrRayOut SsrMain(PSIn i, bool dv)
{
    SsrRayOut o;
    CbMove(i);   // (2.1.0)
    float gl = 0, th = 1000;
    float4 hi = float4(-1, -1, 0, -1);
    o.c = SsrRay(i, gl, th, hi, o.s0, o.s1);
    o.h = hi;   // (1.98: the third target: bound only when the full-size detail is on)
    o.c.rgb = o.c.rgb == o.c.rgb ? min(o.c.rgb, 6e4) : 0;   // (1.51: the sharp source is not clamped: lamps' LEDs past FP16 -> inf -> NaN dots)
    o.a = float2(gl, th);
    // 2.2.0-dev.127: view 46: what each ray pixel did: black sky, grey too far, dark blue nothing to reflect (skipped
    // early), teal worked out but dry (no reflection), green ray to the sky / off the screen, yellow a hit; view 47: the
    // march's steps (blue few .. red all 28; a hit bright, no hit dim; black: no ray)
    if (dv && L2.w == 46) {   // (PS_SSRDbg only: in PS_SSR the views' bookkeeping took 2 registers)
        float st = gSsrStage;
        o.c.rgb = st < 0.5 ? 0 : st < 1.5 ? 0.15 : st < 2.5 ? float3(0, 0, 0.6) : st < 3.5 ? float3(0, 0.45, 0.5) : st < 4.5 ? float3(0, 0.8, 0) : float3(1, 0.85, 0);
    }
    else if (dv && L2.w == 47) o.c.rgb = gSsrStage < 3.5 ? 0 : SsrHeat(saturate(gSsrSteps / 28)) * (gSsrStage > 4.5 ? 1 : 0.4);
    return o;
}
SsrRayOut PS_SSR(PSIn i) { return SsrMain(i, false); }
SsrRayOut PS_SSRDbg(PSIn i) { return SsrMain(i, true); }   // (2.2.0-dev.127: views 46, 47)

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
    if (L2.w == 46 || L2.w == 47) return c;   // (2.2.0-dev.127: the ray views as they are, not smoothed)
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
// 2.2.0-dev.404 (WetDebug, P51.z): the wet road's parts off one by one, and what SsrApplyAt did here (views 51-53)
// 1 GlossFix (C++) | 2 wet darkening | 4 wet reflection | 8 streaks | 16 PS_SSR's shared wetness | 32 rain map (C++)
// | 64 ground map (C++) | 128 bad numbers (NaN / Inf) out | 256 SsrApplyAt off | 512 wetness 0 here (the full path runs)
// | 1024 (dev.405) the darkening's lone-pixel cut off | 2048 (dev.406) the darkening not faded by the haze
bool WdBit(int b) { return ((int)(P51.z + 0.5) & b) != 0; }
static float4 gWd = 0;   // x foliage cut, y upHere cut, z shared from PS_SSR, w the full path ran
static float gWdWet = 0, gWdCoh = 1;
bool BadF(float x) { return (asuint(x) & 0x7f800000) == 0x7f800000; }
bool Bad3(float3 v) { return BadF(v.x) || BadF(v.y) || BadF(v.z); }
SsrOut WetDbgEnd(SsrOut r, float4 a, bool merged);   // (below AirAt)
SsrOut SsrApplyAt(PSIn i)
{
    SsrOut o;
    int dbgV = L2.w;
    gWd = 0; gWdWet = 0; gWdCoh = 1;
    bool dbg = (dbgV >= 28 && dbgV <= 32) || dbgV == 46 || dbgV == 47;   // the reflection debug views: only what they show
    o.c = 0; o.k = dbg ? 0 : 1;
    if (dbgV == 1 && i.t0.x < 0.5) return o;   // (1.99) split screen: left half untouched
    float depth = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x;
    float3 gN = GeoN(i, depth);   // (derivatives: before any return)
    if (WdBit(256)) return o;   // (2.2.0-dev.404: WetDebug)
    float dd = depth - i.t1.w;
    if (abs(dd) < 1e-9) return o;
    float3 rel = i.t1.xyz / dd;
    float dist = length(rel);
    float4 Wm = P35.x > 0.5 ? tWater.SampleLevel(sPoint, i.t0.xy, 0) : 0;   // 1.98c: the river (as PS_SSR)
    // 2.1.0: only where the frame's surface lies at the water or behind it (its bed): a railing, a post, a car in front
    // of the river is not water (the water target is the river drawn again without them: they turned see-through)
    bool water = Wm.w > 0.01 && dist > Wm.w * 0.97 - 0.2;
    if (water) { dd *= dist / Wm.w; rel = i.t1.xyz / dd; dist = Wm.w; gN = float3(0, 1, 0); }
    if (Wm.w > 0.002 && Wm.w < 0.01) return o;   // (2.2.0-dev.251: a late cut-out in front (a fence): left alone)
    if (dist > P12.z) return o;
    float4 N = tNormal.SampleLevel(sPoint, i.t0.xy, 0);
    float3 n = normalize(N.xyz * 2 - 1);
    float4 Sp = (L2.z & F_SPEC) ? tSpec.SampleLevel(sPoint, i.t0.xy, 0) : 0;
    float4 X = ddx(i.t1), Y = ddy(i.t1);
    // 2.1.0 (SsrEarlyOut): nothing reflects here: as at the end (c 0, k 1: not wet), the wetness not worked out
    float paint = water ? 0 : PaintAt(i.t0.xy, Sp, i.t1, dist);   // (1.98c: as PS_SSR)
    n = NSmooth(i.t0.xy, n, max(paint, PaintHere(i.t0.xy, i.t1, dist)));   // (2.2.0-dev.225; dev.228: the mask itself)
    if (PaintHere(i.t0.xy, i.t1, dist) > 0) gN = n;   // (2.2.0-dev.228: not its flat triangles' (the derivatives'))
    float tyreK = 0;   // (2.2.0-dev.254; dev.256: as PS_SSR)
    float tyreW = tyreK > 0 ? TyreWetNow(rel + tCamPrev.Load(int3(3, 0, 0)).xyz) : 0;
    if (!dbg && !water && !(tyreK * tyreW > 0.01) && SsrNone(n, gN, N.w, saturate((Lum(Sp.rgb) - 0.08) * 15), paint)) return o;
    float puddle, covered, pGloss, pWater, wet, lawnP, lawnW, gW;
    float3 alb = tDiffuse.SampleLevel(sLin, i.t0.xy, 0).rgb;
    // 2.2.0-dev.127 (the share, P39.w & 64): at 100 % PS_SSR's texel is this pixel: its wetness taken as it worked it
    // out (Wetness, the cars, the paint, the lawns: ~880 instructions a pixel again here); where it stopped before
    // (nothing to reflect by its stricter test) worked out here as before; PerfTest 15 (bench) and view 31: not taken
    float4 s0 = 0, s1 = 0;
    if (((int)P39.w & 64) && P39.x > 0.5 && dbgV != 31 && !WdBit(16)) {   // (dev.404: WetDebug 16)
        int2 sp = min(int2(i.pos.xy), int2(P13.zw) - 1);
        s0 = tSsrS0.Load(int3(sp, 0)); s1 = tSsrS1.Load(int3(sp, 0));
    }
    [branch] if (s1.w > 0.5) {
        wet = s0.x; puddle = s0.y; pWater = s0.z; covered = s0.w; gW = s1.x; lawnP = s1.y; lawnW = s1.z; pGloss = 0;
    } else {
    wet = Wetness(rel, WetUp(n, gN), i.t1, X, Y, dd, i.pos.xy, alb, rel + tCamPrev.Load(int3(3, 0, 0)).xyz, puddle, covered, pGloss, pWater);
    // 1.70: nothing on a car is wet road (a tyre's top under its arch shone with the sky like a puddle); its paint has its own
    { float onCarW = max(OnCarWet(rel + tCamPrev.Load(int3(3, 0, 0)).xyz, n.y), CarHere(i.t0.xy, i.t1, dist)); wet *= 1 - onCarW; puddle *= 1 - onCarW; }   // (1.98c: OnCarWet; 2.2.0-dev.252: + the car mask: the tyres' lower half under the box got the wet ground, the user)
    { float pm = saturate(paint * 4); wet *= 1 - pm; puddle *= 1 - pm; }   // (2.1.0: never on a car's paint: its mask is per pixel)
    wet = lerp(wet, tyreW * 0.6, tyreK); puddle *= 1 - tyreK;   // (2.2.0-dev.254: as PS_SSR; dev.255: x 0.6)
    // (1.97k: lawns soak it up; 1.97o: found by the screen's mask or by the map from above)
    // (1.98c: the map's on up-facing ground only: its filtered texels (0.4 m) spread onto the cars' sills and the kerbs'
    // sides, "sticking"; the blades are the screen's test's since their depth is in the depth read)
    lawnP = SoftGround(i.t0.xy, depth); lawnW = SoftGroundW(rel + tCamPrev.Load(int3(3, 0, 0)).xyz) * saturate((n.y - 0.8) * 10);
    { float sg = 1 - max(lawnP, lawnW); wet *= sg; puddle *= sg; }
    gW = lerp(P23.y, pGloss, puddle);
    }
    // 2.2.0-dev.402: the wetness shared from PS_SSR (its size: half as wide) spilt a wet floor's texel onto the leaves,
    // railings and ledges beside it: dark dots and 2-pixel dashes through the haze (the user: gone with the
    // reflections off). Wet only where this pixel itself faces up: its depth's normal and the G-buffer's (far off the
    // depth's is noise: a wall's pixel could face up)
    gWd.z = s1.w > 0.5 ? 1 : 0; gWd.w = 1;
    if (!water) {
        float upHere = saturate((min(WetUp(n, gN).y, n.y + 0.25) - 0.65) * 5);
        upHere = lerp(upHere, 1, tyreK);
        gWd.y = saturate(max(wet, puddle)) * (1 - upHere);
        wet *= upHere; puddle *= upHere;
    }
    if (WdBit(512) && !water) { wet = 0; puddle = 0; }   // (2.2.0-dev.404: WetDebug)
    float wet01 = saturate(max(wet, puddle)), wetVis = smoothstep(0, 0.8, wet01);   // (1.40: as wet as WetGround says; puddles on their own)
    if (water) { wet = 1; puddle = 1; pWater = 1; pGloss = P35.w; gW = P35.w; covered = 0; wet01 = 1; wetVis = 1; lawnP = 0; lawnW = 0; }   // (1.98c)
    // wet asphalt is rough (it reflects a blurred sky: no cloud shapes in it); puddles are mirrors
    float glossDry = lerp(N.w, min(N.w, 0.45), covered);
    float gloss = lerp(glossDry, gW, wet01);   // (1.44: WetSharp, was 0.62; 1.47: the puddles' own)
    gloss = lerp(gloss, TyreGloss(tyreW), tyreK);   // (2.2.0-dev.254)
    n = normalize(lerp(n, float3(0, 1, 0), wetVis * lerp(1 - P22.y, 1.0, saturate(puddle * pWater * 3)) * (1 - tyreK)));   // as PS_SSR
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
    float fol = 0;   // (2.2.0-dev.401: foliage: below)
    if (!water) {   // (dev.401: always: the foliage's test; the rims' by P25.w as before)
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
        edge = P25.w > 0.5 ? max(step2.x * behind.x, step2.y * behind.y) : 0;
        // 2.2.0-dev.401: a leaf facing up counts as a wet floor: a reflection and the wet darkening on single leaf
        // pixels: dark dots in the foliage and along railings (the user; Shift+U: the wetness speckled over the trees).
        // A floor's distance bends little from pixel to pixel (a far road too: a few %); a leaf's jumps
        float2 bend = c2 / max(dist, 0.1);
        fol = saturate((max(bend.x, bend.y) - 0.08) * 6);
    }
    float f5 = pow(1 - ndv, 5) * (1 - edge);
    float3 F = Sp.rgb + (1 - Sp.rgb) * Sp.w * f5;
    // (1.42: at a glancing angle up to its gloss, not 1: rough wet asphalt glared; 1.47: puddles water's, 1, blurred or not:
    // the big matte ones reflect as much, only softer)
    // 2.2.0-dev.507 (WetSheen, P52.y): the water film on soaked asphalt is water: its Fresnel climbs to ~1 at a glancing
    // angle however rough the ground (the roughness only blurs it). Capped at the gloss (1.42) a rough wet road (WetSharp
    // 0.4) reflected at most 0.4 x Reflections of the sky even far off: under clouds a dark grey road with no bright
    // band of sky (the user, shots 43-46; the sky the misses take is fine: the log, probe x 1.0-2.2). 0: as before
    F = lerp(F, 0.02 + lerp(max(gloss, 0.02) - 0.02, 0.98, max(puddle * pWater, saturate(P52.y))) * f5, wet01);   // (1.48: standing water's only)
    // car paint: a clear coat over the paint (Fresnel from 4%: faint face on, strong at a glancing angle; paint: above)
    float f5p = pow(1 - max(ndv, 0.12), 5) * (1 - edge);   // 1.60: the silhouette's last pixels (the normal there grazes): no white rim
    // 1.98c: CarPaintReflections over 1: a mirror-like coat for shots (face on up to 30%, not a real coat's 4%: it only
    // grew 1.5x at a glancing angle, the setting seemed to do nothing, the user)
    float coat = lerp(0.04, 0.3, saturate(P11.z - 1));
    F = lerp(F, (coat + (1 - coat) * f5p) * min(paint, 1.5), saturate(paint));
    gloss = lerp(gloss, 0.93, saturate(paint));
    if (paint > 0.01 && PaintNewHere(i.t0.xy, i.t1, dist)) gloss = 0.985;   // (2.2.0-dev.510: as PS_SSR)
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
    // 2.2.0-dev.393 (WetStreaks, P47.w): on wet ground a light's reflection is drawn out into a vertical streak towards
    // the camera (the water film's ripples and the asphalt's grain spread its mirror image along the view, most at a
    // grazing angle): the reflection gathered along the screen's vertical, from 0.4 L above to L below, weighted to the
    // core; L by the wet roughness, the grazing and the wetness. Puddles (mirrors), paint, the river: none. A tap on a
    // car (the car mask) or on another surface (its distance off by 2.8 x) is left out.
    // 2.2.0-dev.395 (WetStreakRelief, P50.x): on tiles and cobbles the streak flattened the relief (the user: "kills the
    // volume"): each pixel's own reflection (its bevel, joint, bump) was averaged away and the sharp detail faded. Now
    // the streak is shorter where the G-buffer normal turns fast (relief), and the pixel's reflection against its
    // near neighbours along the streak (+-2 px) multiplies it; the sharp detail stays.
    float stretchPx = 0;
    float3 nG = normalize(N.xyz * 2 - 1);
    float nVr = dot(ddx(nG), ddx(nG)) + dot(ddy(nG), ddy(nG));
    [branch] if (P47.w > 0 && !water && paint < 0.05 && n.y > 0.7 && wetVis > 0.05 && (dbgV < 46 || dbgV > 50) && !WdBit(8)) {
        float rough = smoothstep(0.03, 0.4, 1 - gloss);
        float gz = sqrt(saturate(0.1 / max(ndv, 0.025)));
        stretchPx = P47.w * Size.y * 0.15 * rough * gz * wetVis * lerp(1, 0.35, saturate(nVr * 40) * P50.x);
        [branch] if (stretchPx > 2) {
            float2 sc = P13.xy / P13.zw;   // a screen pixel -> the target's uv
            float3 acc = r.rgb;
            float wsum = 1;
            [unroll] for (int sk = 1; sk <= 12; ++sk) {
                float t = sk <= 8 ? sk / 8.0 : -(sk - 8) / 10.0;   // 8 below (to 1 L), 4 above (to 0.4 L)
                float2 p = i.pos.xy + float2(0, t * stretchPx);
                float4 hs = tSsr.SampleLevel(sLin, p * sc, 0);
                float ok = (p.y >= 0 && p.y < Size.y && abs(log2(max(hs.w, 1e-3) / dist)) < 1.5) ? 1 : 0;
                ok *= tCarMask.SampleLevel(sPoint, p / Size.xy, 0) == 0 ? 1 : 0;
                float w = exp2(-abs(t) * 2.5) * ok;
                acc += hs.rgb * w;
                wsum += w;
            }
            float3 S = acc / wsum;
            float4 a1 = tSsr.SampleLevel(sLin, (i.pos.xy + float2(0, 2)) * sc, 0), a2 = tSsr.SampleLevel(sLin, (i.pos.xy - float2(0, 2)) * sc, 0);
            float Lm = Lum(r.rgb + a1.rgb + a2.rgb) / 3, Lr = Lum(r.rgb);
            float ratio = clamp((Lr + 1e-4) / (Lm + 1e-4), 0.25, 3);
            r.rgb = lerp(S, S * ratio, saturate(P50.x));
        }
    }
    r.rgb = max(r.rgb + tSsrDet.Load(int3(i.pos.xy, 0)).rgb * lerp(saturate(1 - stretchPx / 24), 1, saturate(P50.x)), 0);   // 1.98: the sharp ones' detail at full size (PS_SSRSharp) (dev.393: not under a streak)
    // 2.2.0-dev.87: the lamps' glow in the air along the reflected way (about the glow on the way to this point: the haze
    // under a lamp is lit on both sides of the ground's mirror); without it a puddle in a lamp's halo was a black hole
    if (P10.y > 0.5 && (dbgV < 46 || dbgV > 50)) r.rgb += GlowAt(i.t0.xy, dist);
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
    float rK = paint > 0.01 && PaintNewHere(i.t0.xy, i.t1, dist) ? max(P12.x, 1) : P12.x;   // (2.2.0-dev.510: the new paint's coat at its full Fresnel, not x Reflections)
    o.c = float4(r.rgb * F * vis * rK, 0);
    // 2.2.0-dev.405: the wet darkening only where the wetness holds together: the user (WetDebug 2: the dots gone) and
    // view 52: lone wet pixels in the foliage (leaves facing up: wet by every test) darkened: dark dots through the
    // haze. PS_SSR's wetness (the share, at 100 %) of the 4 neighbours: their least, over this pixel's, scales it; a
    // road's stays, a lone leaf's goes. Never below half (a bad wetness over 1 can't make a black pixel). WetDebug 1024: off
    float wD = saturate(max(wet, puddle * (1 - pWater))), pD = saturate(puddle);
    gWdCoh = 1;
    [branch] if (((int)P39.w & 64) && P39.x > 0.5 && !water && tyreK <= 0 && !WdBit(1024) && max(wD, pD) > 0.001) {
        int2 sp = int2(i.pos.xy), smax = int2(P13.zw) - 1;
        float mn = 1;
        [unroll] for (int q = 0; q < 4; ++q) {
            int2 qo = q == 0 ? int2(-1, 0) : q == 1 ? int2(1, 0) : q == 2 ? int2(0, -1) : int2(0, 1);
            int2 qp = clamp(sp + qo, 0, smax);
            float4 a0 = tSsrS0.Load(int3(qp, 0)), a1 = tSsrS1.Load(int3(qp, 0));
            mn = min(mn, a1.w > 0.5 ? saturate(max(a0.x, a0.y)) : 0);
        }
        gWdCoh = saturate(mn / max(saturate(max(wet, puddle)), 1e-3));
        wD *= gWdCoh; pD *= gWdCoh;
    }
    // 2.2.0-dev.407 (WetDarken, P51.w, 0 by default): the darkening stood out through the haze (the game's fog in the
    // pixel darkened too); the user: right with it off (WetDebug 2)
    o.k = float4(max(1 - (0.35 * wD + 0.1 * pD) * P51.w, 0.5).xxx, 1);   // wet surfaces are darker (puddles a little more; 1.48: damp patches as wet ground)
    fol *= paint < 0.05 ? 1 : 0;   // (2.2.0-dev.401: foliage: no reflection, no wet darkening; paint left alone)
    gWd.x = fol * saturate(max(wet, puddle) * 3);
    o.c.rgb *= 1 - fol;
    o.k.rgb = lerp(o.k.rgb, 1, fol);
    gWdWet = wetVis;
    if (WdBit(2) && !water) o.k.rgb = 1;                     // (2.2.0-dev.404: WetDebug)
    if (WdBit(4) && !water) o.c.rgb *= 1 - wetVis * (1 - saturate(paint));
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
    if (paint > 0.01 && PaintNewHere(i.t0.xy, i.t1, dist)) o.k.rgb *= 1 - saturate(F * vis);   // (2.2.0-dev.292: what the coat reflects does not reach the colour)
    // 2.2.0-dev.92: the rain's drops on the player's car's paint over its reflection and finish (they were under them:
    // the coat's reflection and the finish went over the drops PS_Sun shaded); a drop mirrors what is round it (what
    // the paint's reflection found here: the lamps at night, lit signs), brightest at its steep rim
    [branch] if (P27.w > 0 && P28.x > 0.5 && paint > 0.01 && !water) {
        float3 Ppl, ax, az, wpt = rel + tCamPrev.Load(int3(3, 0, 0)).xyz;
        if (PlayerPose(Ppl, ax, az) && InPlayerBody(wpt, Ppl, ax, az)) {
            float3 ay = normalize(cross(az, ax));
            if (ay.y < 0) ay = -ay;
            float3 lw = wpt - Ppl, lpc = float3(dot(lw, ax), dot(lw, ay), dot(lw, az));
            int pl = FaceOf(float3(dot(n, ax), dot(n, ay), dot(n, az)));
            if (pl >= 0) {
                float3 toC = normalize(-rel);
                float pxs = length(X.xyz / dd) / max(abs(dot(n, toC)), 0.25);
                float x, s;
                float2 dir2;
                float mapD = P29.z > 0.5 ? CarMapDS(pl, FaceP(pl, lpc)) : 1;
                bool occl = mapD < 0.99999 && FaceSurf(pl, mapD) - FaceOut(pl, lpc) > CarMapTol(pl, float3(dot(n, ax), dot(n, ay), dot(n, az)));   // (2.2.0-dev.302: as PS_Sun; dev.305b: smooth)
                DropMetricSet(pl, float3(dot(n, ax), dot(n, ay), dot(n, az)));
                float dc = CarDropAt(pl, FaceP(pl, lpc), pxs, occl, x, dir2, s);
                [branch] if (dc > 0.001) {
                    float3 Uw = pl == 1 || pl == 2 ? az : ax, Vw = pl == 0 ? az : ay;
                    float st = x * 0.985, tilt = min(st / sqrt(1 - st * st), 5.0);
                    float3 twD = Uw * dir2.x + Vw * dir2.y;
                    twD -= n * dot(twD, n); twD /= max(length(twD), 1e-5);
                    float3 nd = normalize(n + twD * tilt);
                    float frD = 0.02 + 0.98 * pow(1 - saturate(dot(nd, toC)), 5);
                    // 2.2.0-dev.288 (the user: in a strong reflection, at a grazing view the drops were gone): it mirrored the
                    // paint's own reflection (brighter at its rim): the same picture. Now its own normal's way: the sky above,
                    // dark below (the ground, the car), the paint's reflection only at its flat top; under a pixel a cap's
                    // average (~7 % of the sky round it, at any angle): darker specks in a bright reflection
                    float3 rvD = reflect(-toC, nd);
                    float3 envD = lerp(PanoSky(float3(rvD.x, 0.02, rvD.z), 0.5) * 0.12, PanoSky(rvD, 0.9), saturate(rvD.y * 4 + 0.5));
                    float top = 1 - smoothstep(0.15, 0.5, x);
                    float3 resD = lerp(envD, r.rgb * P12.x, top) * frD;
                    float3 avgD = (PanoSky(float3(0, 1, 0), 0.6) * 0.04 + r.rgb * P12.x * 0.03);
                    o.c.rgb = o.c.rgb * (1 - dc) + lerp(avgD, resD, s) * dc;
                    o.k.rgb = lerp(o.k.rgb, 1, dc * 0.7);
                }
            }
        }
    }
    // 1.98c: the river: ours instead of that share of the game's own (its car-cube reflection twitched)
    if (water) { o.c.rgb *= P35.z; o.k = float4(saturate(1 - F * vis * P12.x * P35.z), 1); }
    if (dbg) {
        o.k = 0;
        if (dbgV == 28) o.c = float4(r.rgb * F * vis * P12.x * 2, 0);                              // what is added (x2)
        else if (dbgV == 29) o.c = float4(float3(wetVis, dryVis, saturate(paint)) * vis, 0);   // by source
        else if (dbgV == 30) o.c = float4(r.rgb, 0);                                              // what the ray found
        else if (dbgV >= 46) o.c = float4(r.rgb, 0);                                            // (2.2.0-dev.127: the rays' views)
        else if (dbgV == 31) o.c = float4(wet01.xxx * 0.8 + float3(0, 0, 1) * puddle + float3(lawnW, lawnP, 0) * 0.6, 0);   // (1.97o: lawns: green by the screen, red by the map, yellow both)         // wetness, puddles
        else o.c = float4(n * 0.5 + 0.5, 0);                                                      // the normal used
        o.c.rgb *= DbgScale();
    }
    return o;
}
SsrOut PS_SSRApply(PSIn i) { return WetDbgEnd(SsrApplyAt(i), float4(0, 0, 0, 1), false); }   // (dev.404)

// The lamps' light scattered by the air towards the camera along a view ray (0..T, homogeneous air): per lamp the
// closed form of the integral of 1 / d^2 along the ray, (atan((T - tc) / h) - atan(-tc / h)) / h, h = the lamp's
// distance to the ray, tc = where along the ray it is nearest. A soft halo around every lamp, also against the sky.
float3 LampGlow(float3 Vd, float T, float2 uv, float3 camPos)
{
    float3 sum = 0;
    float day = LampDayF();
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
        float4 LA = LampA(k);   // 2.2.0-dev.16: z = its own glow's strength - 1, w = its own glow radius (0: the Lamps')
        float gr = LA.w > 0 ? min(LA.w, P8.z) : P8.z;
        if (h >= gr) continue;
        // 2.2.0-dev.60: the glow only where the lamp sees the air (a lamp under the ground glowed through it); dev.61: 4
        // points spread by the glow's own weight (equi-angular); dev.62: out only if none of them is seen (dev.61's share
        // drew shadow streaks in the glow that slid and turned with the camera: the lamp's own head, the map's texels)
        float gslot = LampX(k).x;
        float gv = 1;
        if (P9.w > 0 && gslot >= 0) {
            float gs = sqrt(gr * gr - h * h);
            float g0 = max(tc - gs, 0), g1 = min(tc + gs, T);
            if (g1 <= g0) continue;
            float b0 = atan((g0 - tc) / h), b1 = atan((g1 - tc) / h);
            gv = 0;
            float gD = LampDetailD(), lD2 = dot(Lr, Lr);
            int np = (((uint)LP.w >> 21) & 1) ? 1 : lD2 < gD * gD ? 4 : lD2 < 9 * gD * gD ? 2 : 1;   // (2.2.0-dev.79: simplified: 1)   // (2.2.0-dev.70: 4 points within LampDetailDist, 2 within 3x, 1 beyond)
            [loop] for (int gq = 0; gq < np; ++gq) {
                float3 Pq = Vd * (tc + h * tan(lerp(b0, b1, (gq + 0.5) / np)));
                gv = max(gv, LampMapVisGlow(Pq + camPos, LP.xyz, gslot));   // (2.2.0-dev.66: was LampMapVis: flickered at the globe)
            }
            gv = saturate(gv * 2);
            if (gv <= 0) continue;
        }
        float4 LD = LampD(k);
        float kk = (LampFades(LP.w) ? mapScale : 1) * max(1 + LA.z, 0);
        if (LD.w <= 0 && LA.x + LA.y <= 0) {   // a point: the closed form
            float f = saturate(1 - h * h / (gr * gr));   // within the lamp's light radius (as its light on surfaces)
            sum += LC.rgb * I * f * f * kk * gv;
            continue;
        }
        // 2.2.0-dev.40: a spot or a shaped lamp (a sign, a floodlight): its light in the air sampled along the ray within
        // its radius: the cone seen as a beam (its edge softer than on surfaces), the halo round the lamp's own shape
        // (the rectangle's nearest point, not its centre)
        if (h >= gr) continue;
        float s = sqrt(gr * gr - h * h);
        float t0 = max(tc - s, 0), t1 = min(tc + s, T);
        if (t1 <= t0) continue;
        // (2.2.0-dev.42: equi-angular steps about the ray's nearest point to the lamp: dense near it, sparse far; even
        // steps 7 m apart slid along the ground as the camera moved; dev.41's jitter showed as dots)
        float sD = LampDetailD(), sD2 = dot(Lr, Lr);
        int ns = sD2 < sD * sD ? 16 : sD2 < 9 * sD * sD ? 8 : 4;   // (2.2.0-dev.70: 16 steps within LampDetailDist, 8 within 3x, 4 beyond)
        float a0 = atan((t0 - tc) / h), a1 = atan((t1 - tc) / h), da = (a1 - a0) / ns;
        float acc = 0, hs2 = max(P5.z * P5.z, 0.01);
        float core = 0.3 + 0.5 * min(LA.x, LA.y) + 0.15 * max(LA.x, LA.y);   // 2.2.0-dev.46: a soft core by the shape's size
        float core2 = core * core;   // (right in front of a rectangle the nearest point is ~0 m away: a flat plate, hard edges)
        float4 LXo = LampX(k);
        float pb = P38.z, ph = P38.w;   // 2.2.0-dev.44: the lamp's own cone / halo: X.w = -(1 + 64 c + h), 0.1 steps
        if (LXo.w < -0.5) { float pv = -LXo.w - 1, pc = floor(pv / 64 + 0.001); pb *= pc * 0.1; ph *= (pv - pc * 64) * 0.1; }   // (dev.43: the cone (P38.z) and the halo round the shape (P38.w, P5.z m) apart)
        [loop] for (int q = 0; q < ns; ++q) {
            float tq = tc + h * tan(a0 + (q + 0.5) * da);
            float3 P = Vd * tq;
            float pd2 = h * h + (tq - tc) * (tq - tc);   // (the point lamp's distance^2: the step's weight)
            float3 src = LampNear(k, LP.xyz - camPos, LD, P);   // (camera-relative: the rectangle's frame does not care)
            float3 l = src - P;
            float d2 = dot(l, l);
            float r2 = dot(LP.xyz - camPos - P, LP.xyz - camPos - P);
            float f = saturate(1 - r2 / (gr * gr));
            float cone = 1;
            if (LD.w > 0) {
                float c = dot(-l * rsqrt(max(d2, 1e-6)), LD.xyz);
                float edge = max(1 - LD.w, 0.02) * 1.6;   // (softer than on surfaces: the air scatters past the edge)
                cone = saturate((c - LD.w) / edge + 0.35);
                cone *= cone;
                cone = lerp(LampSpill(LC), 1, cone);   // (dev.413: its light outside the cone)
            }
            float d2s = d2 + core2;
            float halo = exp(-2.5 * d2s / hs2);   // round the lamp's own shape: all ways (dev.46: a smooth fall)
            acc += f * f * (cone * pb + 0.25 * halo * ph) * (pd2 + core2) / d2s;
        }
        sum += LC.rgb * acc * (da / h) * kk * gv;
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
    uint t = (uint)i.pos.x, k = t / 5, c = t - k * 5;   // (2.2.0-dev.13: 5 entries a lamp)
    float4 raw = tLampsRaw.Load(t);
    float4 X = tLampsRaw.Load(k * 5 + 2);
    if (X.w < 0.5) return raw;
    float4 want = tLampsRaw.Load(k * 5 + 3);   // xyz: where the car should be, w: its heading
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
    float3 lo = tLampsRaw.Load(k * 5).xyz;   // the light on the car (local), from its bounds
    if (c == 0) return float4(T + ax * lo.x + ay * lo.y + az * lo.z, raw.w);
    if (c == 3) return float4(normalize(az * (head ? 1 : -1) - ay * (head ? 0.12 : 0.05)), X.z - 1);   // the cone from the upload
    return raw;
}

// Lamp light alone, at the shown resolution (the game may render wider: SSAA): the sun pass and the snapshot read it.
// The camera from this frame's record (t28): G[L1.w] read by a dynamic index is what d3dcompiler_47 gets wrong.
struct LampsOut3 { float4 l : SV_Target0; float4 g : SV_Target1; float4 b : SV_Target2; };   // (2.2.0-dev.83: without the history)
struct LampsOut { float4 l : SV_Target0; float4 g : SV_Target1; float4 b : SV_Target2; uint4 h : SV_Target3; };   // (2.2.0-dev.80: h the history)   // light / glow / strongest lamp
// 2.2.0-dev.22: the glow in the air alone, at half the lamp light's size (PS_Lamps then has P14.x, P15.x 0: none)
float4 PS_LampGlow(PSIn i) : SV_Target0
{
    float depth = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x;
    float dd = depth - i.t1.w;
    if (P8.x <= 0 || LampN.x <= 0) return 0;
    bool sky = abs(dd) < 1e-9;
    float3 camPos = tCamPrev.Load(int3(3, 0, 0)).xyz;
    float sg = sky ? -1 : sign(dd);
    float3 Vd = normalize(i.t1.xyz) * sg;
    float dist = sky ? 6e4 : length(i.t1.xyz / dd);
    float3 glow = P14.x > 0 ? LampGlow(Vd, min(dist, 300), i.t0.xy, camPos) * P8.x : 0;
    if (P15.x > 0) glow += HeadlightBeam(Vd, min(dist, 70), Ign(i.pos.xy));
    glow = glow == glow ? glow : 0;
    return float4(glow, dist);
}
// 2.2.0-dev.125 (LampGlowEvery, 490): the map lamps' glow (they stand still: PS_LampGlow without the headlight beam) made
// every N frames into its own target (t112, with that frame's camera record, t113); each frame this pass carries it to
// the view now (the point along the ray found again from the glow's camera, its texels taken as GlowAt does) and adds
// the headlights' beam (they move with the car: worked out every frame)
Texture2D<float4> tGlowOld : register(t112);
Texture2D<float4> tGlowCam : register(t113);
float4 PS_GlowWarp(PSIn i) : SV_Target0
{
    float depth = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x;
    float dd = depth - i.t1.w;
    bool sky = abs(dd) < 1e-9;
    float3 camPos = tCamPrev.Load(int3(3, 0, 0)).xyz;
    float sg = sky ? -1 : sign(dd);
    float3 Vd = normalize(i.t1.xyz) * sg;
    float dist = sky ? 6e4 : length(i.t1.xyz / dd);
    float3 P = camPos + Vd * min(dist, 2000);   // (the sky: a point far along the ray: the turn moves it, not the step)
    float4 A = tGlowCam.Load(int3(0, 0, 0)), B = tGlowCam.Load(int3(1, 0, 0)), C = tGlowCam.Load(int3(2, 0, 0));
    float3 oc = tGlowCam.Load(int3(3, 0, 0)).xyz;
    float3 rel = P - oc;
    float3 c12 = cross(C.xyz, -rel), b = -A.xyz;
    float det = dot(B.xyz, c12);
    float2 uv = i.t0.xy;
    if (abs(det) > 1e-12) {
        float2 u2 = float2(dot(b, c12), dot(B.xyz, cross(b, -rel))) / det;
        if (all(u2 > 0) && all(u2 < 1)) uv = u2;
    }
    float dOld = sky ? 6e4 : length(camPos + Vd * dist - oc);
    float3 glow = P14.x > 0 ? GlowAtT(tGlowOld, uv, dOld) : 0;
    if (P15.x > 0) glow += HeadlightBeam(Vd, min(dist, 70), Ign(i.pos.xy));
    glow = glow == glow ? glow : 0;
    return float4(glow, dist);
}
LampsOut LampsMain(PSIn i, bool hist, int mode, int bake)
{
    LampsOut lo;
    MaskViewSet(i);   // (2.2.0-dev.300)
    lo.l = 0; lo.g = 0; lo.b = 0; lo.h = 0;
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
    // 2.2.0-dev.80: the static lamps' history (LampShade)
    gHist = 0; gHistOk = false; gHistOut = 0; gHistN = 0;
    gRefresh = true;
    gHistOn = hist && LampMisc3.x > 0.5;
    if (gHistOn) {
        uint ph = ((uint)i.pos.x & 1) + 2 * ((uint)i.pos.y & 1);
        gRefresh = ((ph + (uint)LampMisc3.z) % (uint)max(LampMisc3.y, 1)) == 0;
        float2 puv; float pd;
        if (ReprojectOld(world, dd, puv, pd)) {
            uint4 h = tLsHist.Load(int3(puv * Size.xy, 0));
            float hd = asfloat(h.z);
            gHistOk = h.z != 0 && abs(hd - pd) < 0.02 * pd + 0.05;
            gHist = h;
        }
    }
    float3 c = LampShadeX(world, n, V, D.rgb * D.rgb, 1 - Sp.rgb, Sp, power, spec, i.t0.xy, P9.x > 0 && dist < max(LampScr.w, 20), P9.w > 0,
                         i, rel, dd, X, Y, Ign(i.pos.xy), mode, bake);
    if (hist) lo.h = uint4(gHistOut, asuint(dist), 0);
    // the strongest lamp's highlight is drawn by the sun pass at full size (sharp on glossy paint); 1.98e: at half size
    // split (P15.w) all of its light, with its shadow (the sun pass casts its screen ray if this one did: y < 0)
    if (gBestK >= 0 && P15.w > 0.5) {
        if (mode != 2 || all(gDefIds >= 0)) c -= gBestC * gBestVis;   // (dev.123: a deferred strongest is not in the sum)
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
// 2.2.0-dev.83: two variants: the plain one (3 targets, none of the history's work) and PS_LampsH (static lamps on)
LampsOut3 PS_Lamps(PSIn i)
{
    LampsOut a = LampsMain(i, false, 0, 0);
    LampsOut3 o; o.l = a.l; o.g = a.g; o.b = a.b;
    return o;
}
LampsOut3 PS_LampsBk(PSIn i)   // (2.2.0-dev.268: with the bake; dev.269: the pre-pass's)
{
    LampsOut a = LampsMain(i, false, 0, 1);
    LampsOut3 o; o.l = a.l; o.g = a.g; o.b = a.b;
    return o;
}
LampsOut3 PS_LampsBk0(PSIn i)   // (2.2.0-dev.269: as dev.268: its own gather; test 23)
{
    LampsOut a = LampsMain(i, false, 0, 2);
    LampsOut3 o; o.l = a.l; o.g = a.g; o.b = a.b;
    return o;
}
LampsOut3 PS_LampsLite(PSIn i)   // (2.2.0-dev.122)
{
    LampsOut a = LampsMain(i, false, 1, 0);
    LampsOut3 o; o.l = a.l; o.g = a.g; o.b = a.b;
    return o;
}

// 2.2.0-dev.123: the lamp pass in two (at half / a quarter size, split). The one-pass shader carried the soft shadows'
// code (blocker search, filter, screen rays) through the whole tile loop: compiled out it ran 1.6 ms faster with the
// same work (the bench, dev.122): its size, not its work. A: every lamp, the rest's hard shadows, the 4 strongest
// left as index + light (4 more targets); B: those 4's soft shadows (and the static lamps' history), added.
struct LampsOutA { float4 l : SV_Target0; float4 g : SV_Target1; float4 b : SV_Target2; float4 d0 : SV_Target3; float4 d1 : SV_Target4; float4 d2 : SV_Target5; float4 d3 : SV_Target6; };
LampsOutA LampsAMain(PSIn i, int bake)
{
    LampsOut a = LampsMain(i, false, 2, bake);
    LampsOutA o;
    o.l = a.l; o.g = a.g; o.b = a.b;
    o.d0 = gDefIds;
    o.d1 = float4(gDefC0, gDefC1.r); o.d2 = float4(gDefC1.gb, gDefC2.rg); o.d3 = float4(gDefC2.b, gDefC3);
    if (!(o.d0.x == o.d0.x)) o.d0 = 0;
    return o;
}
LampsOutA PS_LampsA(PSIn i) { return LampsAMain(i, 0); }
LampsOutA PS_LampsABk(PSIn i) { return LampsAMain(i, 1); }   // (2.2.0-dev.268: with the bake; dev.269: the pre-pass's)
LampsOutA PS_LampsABk0(PSIn i) { return LampsAMain(i, 2); }   // (2.2.0-dev.269: as dev.268; test 23)
// 2.2.0-dev.269: the bake's pre-pass (before PS_LampsBk / PS_LampsABk, at their size): BakeModeAt as LampShadeX had it,
// the rest's light (BakeShade) and the listed lamps (packed: tBkU0 above)
struct BkPreOut { uint4 u0 : SV_Target0; uint4 u1 : SV_Target1; float4 r : SV_Target2; };
BkPreOut PS_BakePre(PSIn i)
{
    BkPreOut o;
    MaskViewSet(i);   // (2.2.0-dev.300)
    o.u0 = 0; o.u1 = 0; o.r = 0;
    float depth = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x;
    float dd = depth - i.t1.w;
    if (P8.x <= 0 || LampN.x <= 0 || BakeM.x < 0.5 || abs(dd) < 1e-9) return o;   // (as LampsMain: the sky, past the lamps' reach)
    float3 rel = i.t1.xyz / dd;
    if (length(rel) >= P7.z) return o;
    float3 world = rel + tCamPrev.Load(int3(3, 0, 0)).xyz;
    float4 N = tNormal.SampleLevel(sPoint, i.t0.xy, 0);
    float3 n = normalize(N.xyz * 2 - 1);
    int zn = min(ZoneN.x, 16);
    bool zone = false;
    [loop] for (int z = 0; z < zn; ++z) if (ZoneIn(z, world) > 0) zone = true;
    int bkm = BakeModeAt(world, n, i.t0.xy, zone);
    bool dbg = BakeM.x > 1.5;
    if (bkm == 0) { if (dbg) o.r.rgb = float3(0.04, 0, 0); return o; }
    float4 D = tDiffuse.SampleLevel(sPoint, i.t0.xy, 0);
    bool spec = (L2.z & F_SPEC) != 0;
    float4 Sp = spec ? tSpec.SampleLevel(sPoint, i.t0.xy, 0) : 0;
    float power = SpecAA(exp2(N.w * -11.0 + 11.0001), n, DepthStep(i, depth));
    float3 V = normalize(i.t1.xyz);
    if (bkm == 1) o.r.rgb = BakeShade(n, V, D.rgb * D.rgb, 1 - Sp.rgb, Sp, power, spec, saturate(dot(n, V))) * lerp(lerp(1, P8.w, LampDayF()), 1, gBkAf);
    o.r.w = bkm;
    uint fl = bkm == 1 ? 0x80000000u : 0;
    bool edge = false;
    [unroll] for (int j = 0; j < 8; ++j) {
        float4 Iv = j < 4 ? gBkI0 : gBkI1, Wv = j < 4 ? gBkW0 : gBkW1;
        float fi = Iv[j & 3], w = Wv[j & 3];
        uint e = fl;
        if (w != 0 && fi >= 0) {
            uint q = bkm == 1 ? (uint)clamp(round(abs(w) * 16383), 1, 16383) : 16383u;
            e |= ((uint)fi & 65535) << 15 | (w < 0 ? 1u << 14 : 0) | q;
            edge = edge || w < 0;
        }
        if (j < 4) o.u0[j & 3] = e; else o.u1[j & 3] = e;
    }
    // (LampBaked 2: green the bake, yellow a lamp's edge (its shadow live), blue a zone or a live sphere, red live)
    if (dbg) o.r.rgb += bkm == 2 ? float3(0, 0.012, 0.04) : edge ? float3(0.03, 0.03, 0) : float3(0, 0.04, 0.01);
    return o;
}
Texture2D<float4> tLampLA : register(t105);   // A's light (the rest)
Texture2D<float4> tLampBA : register(t106);   // A's strongest lamp
Texture2D<float4> tLampD0 : register(t107);   // the 4 left: indices
Texture2D<float4> tLampD1 : register(t108);   // their light, packed
Texture2D<float4> tLampD2 : register(t109);
Texture2D<float4> tLampD3 : register(t110);
struct LampsOutB { float4 l : SV_Target0; float4 b : SV_Target1; };
struct LampsOutBH { float4 l : SV_Target0; float4 b : SV_Target1; uint4 h : SV_Target2; };
// 2.2.0-dev.271: PS_LampsB in two, the same result (LampsB part 1 / 2; part 0 the one pass: PerfTest 24). B1: the 4
// lamps' map shadows (the soft ones as before) everywhere, no screen ray; per lamp its map vis to tLampMv (2 none),
// negative where LampRayKind says its screen ray could change it; those pixels get stencil 1 (PS_LampRayMark), and B2
// works the whole sum out again there only: the rays (LampShadowRay with B1's vis), the others' vis as B1 had them.
// The rays were most of B's size (shstat: 1556 slots, 569 without them).
Texture2D<float4> tLampMv : register(t111);    // (PS_Sun's tLampFull: not bound together)
Texture2D<float> tCarB16 : register(t112);     // the car mask's blocks (1 any car pixel): 16 x 16 pixels,
Texture2D<float> tCarB128 : register(t113);    // 128 x 128,
Texture2D<float> tCarB1k : register(t114);     // 1024 x 1024 (PS_CarBlk16, PS_CarBlk8)
// the car ray (LampVis, 8 m, 6 steps: t 0.08 .. 0.08 + maxT) can hit a car only where the car mask has one on its way:
// the screen box of its two ends (+ 2 pixels; an end not in front: the whole screen) in the blocks' level where it
// spans 2 blocks at most a side: 4 reads. False: no car hit possible (the result is the map's vis: LampScrMix)
bool CarOnPath(PSIn i, float3 rel, float3 n, float3 lampRel, float dd, float4 X, float4 Y)
{
    float3 toL = lampRel - rel;
    float L = length(toL);
    toL /= max(L, 1e-4);
    float maxT = min(L - (0.6 + 0.06 * L), 8);
    if (maxT < 0.2) return false;   // (LampVis: 1 at once)
    RayProj rp = ProjSetup(rel + n * 0.05, toL, i.t1, X, Y, dd);
    uint W, H;
    tCarMask.GetDimensions(W, H);
    float2 wh = float2(W, H), lo = 0, hi = wh - 1;
    float2 d0, d1; float4 r0, r1;
    if (ProjAt(rp, 0.08, i.t1, X, Y, d0, r0) && ProjAt(rp, 0.08 + maxT, i.t1, X, Y, d1, r1)) {
        float2 u0 = (i.pos.xy + d0) / Size.xy, u1 = (i.pos.xy + d1) / Size.xy;
        lo = floor(min(u0, u1) * wh) - 2; hi = floor(max(u0, u1) * wh) + 2;
        if (any(hi < 0) || any(lo > wh + 1)) return false;   // (off the screen: not alive there)
        lo = max(lo, 0); hi = min(hi, wh - 1);
    }
    int2 a = (int2)lo, b = (int2)hi;
    int e = max(b.x - a.x, b.y - a.y) + 1;
    if (e > 1024) return true;
    int sh = e <= 16 ? 4 : e <= 128 ? 7 : 10;
    int2 a2 = a >> sh, b2 = b >> sh;
    float m;
    if (sh == 4) m = tCarB16.Load(int3(a2, 0)) + tCarB16.Load(int3(b2.x, a2.y, 0)) + tCarB16.Load(int3(a2.x, b2.y, 0)) + tCarB16.Load(int3(b2, 0));
    else if (sh == 7) m = tCarB128.Load(int3(a2, 0)) + tCarB128.Load(int3(b2.x, a2.y, 0)) + tCarB128.Load(int3(a2.x, b2.y, 0)) + tCarB128.Load(int3(b2, 0));
    else m = tCarB1k.Load(int3(a2, 0)) + tCarB1k.Load(int3(b2.x, a2.y, 0)) + tCarB1k.Load(int3(a2.x, b2.y, 0)) + tCarB1k.Load(int3(b2, 0));
    return m > 0;
}
// LampShadowRay's paths: 0 none (it returns mv as it is), 1 the short car ray (or the screen detail's tiny share just
// under 1), 2 a long ray (the map's penumbra with LampScreenDetail, a lamp with no map, LampScreenMode 2); 3 the car
// ray if CarOnPath (carTest false: left to PS_LampRayMark: its registers kept out of B1)
int LampRayKind(PSIn i, float3 rel, float3 n, float3 lampRel, float dd, float4 X, float4 Y, bool ss, bool hasMap, float mv, bool carTest)
{
    if (hasMap && LampMisc2.y > 1.5) return ss && mv > 0.001 ? 2 : 0;
    if (hasMap && LampScrMixOn()) {
        float dD = LampDetailD() * 2;
        if (!ss || mv <= 0.001 || dot(rel, rel) > dD * dD) return 0;
        if (mv < 0.999 && LampMisc.z > 0) return 2;
        if (LampMisc.w < 0.5) return 0;
        if (mv < 1 && LampMisc.z > 0) return 1;   // (LampScrMix: w = (1 - mv) x LampScreenDetail, not 0)
        if (!carTest) return 3;
        return CarOnPath(i, rel, n, lampRel, dd, X, Y) ? 1 : 0;
    }
    return ss && !hasMap ? 2 : 0;   // (a map without the mix: LampScrLen 0, no ray)
}
// tLampMv per lamp: its map vis v >= 0 (no ray: the result); -v a ray (B1 knew); -v - 2 a car ray if CarOnPath
// (the mark pass tests it); 2 none
static float4 gMv = 2;
static float2 gRayDbg = 0;
static bool gB1Car = false;   // (B1D: the car test in B1, for its debug)
// 2.2.0-dev.270 (LampPenTiles 593): a pixel where PS_LampsB's soft code mattered: one of its lamps with the soft map
// shadow in between (0.002 .. 0.998: a penumbra; all lit / all dark the hard one gives the same) or the long screen ray
// run (in the map's soft shade). PS_LampsBD only (the others carry none of it)
static bool gPenPx = false;
LampsOutBH LampsB(PSIn i, bool hist, int part)
{
    float4 X = ddx(i.t1), Y = ddy(i.t1);
    int3 p = int3(i.pos.xy, 0);
    LampsOutBH o;
    o.l = tLampLA.Load(p); o.b = tLampBA.Load(p); o.h = uint4(0, 0, asuint(o.l.w), 0);
    float4 ids = tLampD0.Load(p);
    if (all(ids == 0) || P8.x <= 0) return o;
    float4 d1 = tLampD1.Load(p), d2 = tLampD2.Load(p), d3 = tLampD3.Load(p);
    float4 mvB = part == 2 ? tLampMv.Load(p) : 0;   // (2.2.0-dev.271: B1's map vis)
    float depth = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x;
    float dd = depth - i.t1.w;
    float3 camPos = tCamPrev.Load(int3(3, 0, 0)).xyz;
    float3 rel = i.t1.xyz / dd;
    float3 world = rel + camPos;
    float4 Nb = tNormal.SampleLevel(sPoint, i.t0.xy, 0);
    float3 n = normalize(Nb.xyz * 2 - 1);
    float noise = Ign(i.pos.xy);
    float dist = length(rel);
    // 2.2.0-dev.274 (LampBestHalf, LampMisc5.x): the strongest lamp's shadow left to this pass whole (soft + its ray) on a
    // surface not glossy (gloss exponent <= 256; 2: everywhere): the full-size pass takes it (B.x + 0.25), no search there
    bool halfBest = LampMisc5.x > 1.5 || (LampMisc5.x > 0.5 && exp2(Nb.w * -11.0 + 11.0001) <= 256);
    // the static lamps' history (as LampsMain)
    gHist = 0; gHistOk = false; gHistOut = 0; gHistN = 0;
    gRefresh = true;
    gHistOn = hist && LampMisc3.x > 0.5;
    if (gHistOn) {
        uint ph = ((uint)i.pos.x & 1) + 2 * ((uint)i.pos.y & 1);
        gRefresh = ((ph + (uint)LampMisc3.z) % (uint)max(LampMisc3.y, 1)) == 0;
        float2 puv; float pd;
        if (ReprojectOld(world, dd, puv, pd)) {
            uint4 h = tLsHist.Load(int3(puv * Size.xy, 0));
            float hd = asfloat(h.z);
            gHistOk = h.z != 0 && abs(hd - pd) < 0.02 * pd + 0.05;
            gHist = h;
        }
    }
    // 2.2.0-dev.194: the pixel's lamp light (the rest, already shadowed, + these 4) for LampSoftOk's share
    float3 cq0 = d1.rgb, cq1 = float3(d1.a, d2.rg), cq2 = float3(d2.ba, d3.r), cq3 = d3.gba;
    float tot = Lum(o.l.rgb) + Lum(cq0) + Lum(cq1) + Lum(cq2) + Lum(cq3);
    bool bestWhole = LampMisc2.z < 0.5 && dist < LampDetailD() && !halfBest;   // (dev.274: not with LampBestHalf here)   // its shadow worked out again at full size (LampSurfAt): here only for the bounce's take-off
    float3 add = 0;
    [loop] for (int q = 0; q < 4; ++q) {
        float idv = q == 0 ? ids.x : q == 1 ? ids.y : q == 2 ? ids.z : ids.w;
        if (idv == 0) continue;
        bool best = idv < 0;
        idv = abs(idv) - 1;
        bool ss = idv >= 511.5;
        int k = (int)(idv - (ss ? 512 : 0) + 0.5);
        float3 c3 = q == 0 ? d1.rgb : q == 1 ? float3(d1.a, d2.rg) : q == 2 ? float3(d2.ba, d3.r) : d3.gba;
        float4 LP = LampP(k), LX = LampX(k);
        float s3 = P9.w > 0 ? LX.x : -1;
        bool st3 = gHistOn && s3 >= 0 && (((uint)LP.w >> 22) & 1) != 0;
        uint id3 = (uint)floor(max(s3, 0)) + 1;
        float mvIn = st3 && gHistOk && !gRefresh ? HistGet(id3) : -1, mvOut;
        gHard4 = true;
        bool cheap = best && bestWhole;   // (dev.194: the strongest within LampDetailDist: the map's hard shadow, no screen ray; was the soft one + its ray, thrown away at full size)
        bool soft = !cheap && LampSoftOk(rel, Lum(c3), tot);
        bool ssq = ss && !cheap && PerfT() != 8;
        float4 sel = float4(q == 0, q == 1, q == 2, q == 3);
        float vis;
        if (part == 1) {   // (2.2.0-dev.271: B1: the map's shadow as LampShadowAtC has it; the ray left for B2)
            bool hasMap = s3 >= 0 && P9.w > 0;
            float3 lr = LP.xyz - camPos;
            gLsSt = -1;
            float mv = hasMap ? LampMapVis(world, n, lr + (world - rel), s3, noise, soft) : 1;
            int kind = LampRayKind(i, rel, n, lr, dd, X, Y, ssq, hasMap, mv, gB1Car);
            vis = mv;
            gMv = sel > 0 ? (kind == 3 ? -mv - 2 : kind > 0 ? -mv : mv) : gMv;   // (a ray's: mv > 0.001 always)
            if ((soft && mv > 0.002 && mv < 0.998) || kind == 2) gPenPx = true;
            gRayDbg = max(gRayDbg, float2(kind == 1 ? 1 : 0, kind == 2 ? 1 : 0));
        } else if (part == 2) {   // (B2: the rays B1 left, its vis for the others)
            float mv = dot(mvB, sel), m = -mv;
            if (m >= 2) m -= 2;
            vis = mv < 0 ? LampShadowRay(i, rel, n, LP.xyz - camPos, dd, X, Y, noise, ssq, s3 >= 0 && P9.w > 0, m) : mv;
        } else {
            vis = LampShadowAtC(i, rel, n, LP.xyz - camPos, dd, X, Y, noise, ssq, s3, world, soft, mvIn, mvOut);
            if ((soft && gLsDbg.x > 0.002 && gLsDbg.x < 0.998) || gLsDbg.y > 0.5) gPenPx = true;   // (2.2.0-dev.270)
            if (st3) HistPut(id3, mvOut);
        }
        // (2.2.0-dev.309: the strongest is never added here: the full-size pass adds it (LampSurfAt); dev.274's line had
        // split this if from its else, so it was added twice at half / a quarter size: lamps brighter than at full)
        if (best) {
            o.b.z = vis;
            if (halfBest && dist < LampDetailD()) o.b.x = floor(o.b.x) + 0.25;   // (2.2.0-dev.274: worked out whole here)
        }
        else add += c3 * vis;
    }
    add *= P8.x;
    o.l.rgb += add == add ? add : 0;
    if (hist) o.h = uint4(gHistOut, asuint(o.l.w), 0);
    return o;
}
LampsOutB PS_LampsB(PSIn i) { LampsOutBH a = LampsB(i, false, 0); LampsOutB o; o.l = a.l; o.b = a.b; return o; }
// 2.2.0-dev.271: B1 (+ tLampMv), its debug (+ the LampPenTiles target: x a penumbra pixel, y lamps, z a car ray, w a
// long ray), B2 (under the stencil), the stencil's marking (a lamp with its ray left)
struct LampsOutB1 { float4 l : SV_Target0; float4 b : SV_Target1; float4 m : SV_Target2; };
struct LampsOutB1D { float4 l : SV_Target0; float4 b : SV_Target1; float4 m : SV_Target2; float4 p : SV_Target3; };
LampsOutB1 PS_LampsB1(PSIn i) { gMv = 2; LampsOutBH a = LampsB(i, false, 1); LampsOutB1 o; o.l = a.l; o.b = a.b; o.m = gMv; return o; }
LampsOutB1D PS_LampsB1D(PSIn i)
{
    gMv = 2; gPenPx = false; gRayDbg = 0; gB1Car = true;
    LampsOutBH a = LampsB(i, false, 1);
    LampsOutB1D o; o.l = a.l; o.b = a.b; o.m = gMv;
    o.p = float4(gPenPx ? 1 : 0, any(tLampD0.Load(int3(i.pos.xy, 0)) != 0) && P8.x > 0 ? 1 : 0, gRayDbg);
    return o;
}
LampsOutB PS_LampsB2(PSIn i) { LampsOutBH a = LampsB(i, false, 2); LampsOutB o; o.l = a.l; o.b = a.b; return o; }
float4 PS_LampRayMark(PSIn i) : SV_Target
{
    float4 X = ddx(i.t1), Y = ddy(i.t1);
    int3 p = int3(i.pos.xy, 0);
    float4 mv = tLampMv.Load(p);
    if (any(mv < 0 && mv > -1.5)) return 0;   // (a ray B1 knew of)
    if (!any(mv < -1.5)) discard;
    // the car-ray candidates: CarOnPath with B's own values (LampsB: rel, n, the lamp's place)
    float4 ids = tLampD0.Load(p);
    float depth = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x;
    float dd = depth - i.t1.w;
    float3 camPos = tCamPrev.Load(int3(3, 0, 0)).xyz;
    float3 rel = i.t1.xyz / dd;
    float3 n = normalize(tNormal.SampleLevel(sPoint, i.t0.xy, 0).xyz * 2 - 1);
    bool keep = false;
    [loop] for (int q = 0; q < 4; ++q) {
        float v = q == 0 ? mv.x : q == 1 ? mv.y : q == 2 ? mv.z : mv.w;
        if (v > -1.5) continue;
        float idv = abs(q == 0 ? ids.x : q == 1 ? ids.y : q == 2 ? ids.z : ids.w) - 1;
        int k = (int)(idv - (idv >= 511.5 ? 512 : 0) + 0.5);
        if (CarOnPath(i, rel, n, LampP(k).xyz - camPos, dd, X, Y)) keep = true;
    }
    if (!keep) discard;
    return 0;
}
// the car mask's blocks for CarOnPath: 1 where any pixel of the block has a car (16 x 16 of the mask; then 8 x 8 blocks)
Texture2D<float> tCarBlkSrc : register(t112);
float PS_CarBlk16(PSIn i) : SV_Target
{
    int2 b = int2(i.pos.xy) * 16;
    float m = 0;
    [loop] for (int y = 0; y < 16; ++y)
        [unroll] for (int x = 0; x < 16; ++x) m = max(m, tCarMask.Load(int3(b + int2(x, y), 0)) != 0 ? 1 : 0);
    return m;
}
float PS_CarBlk8(PSIn i) : SV_Target
{
    int2 b = int2(i.pos.xy) * 8;
    float m = 0;
    [unroll] for (int y = 0; y < 8; ++y)
        [unroll] for (int x = 0; x < 8; ++x) m = max(m, tCarBlkSrc.Load(int3(b + int2(x, y), 0)));
    return m;
}
// 2.2.0-dev.270 (LampPenTiles): PS_LampsB + a 3rd target: x the pixel's penumbra (gPenPx), y lamps left for B here; its
// mips (averaged) give the tiles: > 0 there is one in the tile (PS_LampPenTint, the share read back)
struct LampsOutBD { float4 l : SV_Target0; float4 b : SV_Target1; float4 p : SV_Target2; };
LampsOutBD PS_LampsBD(PSIn i)
{
    gPenPx = false;
    LampsOutBH a = LampsB(i, false, 0);
    LampsOutBD o; o.l = a.l; o.b = a.b;
    o.p = float4(gPenPx ? 1 : 0, any(tLampD0.Load(int3(i.pos.xy, 0)) != 0) && P8.x > 0 ? 1 : 0, 0, 0);
    return o;
}
// 2.2.0-dev.270: the tiles shown, added to the lamp light: yellow a penumbra pixel, red the rest of a tile with one (the
// soft code would run there), dim green a tile with lamps and none; a tile is 32 x 32 screen pixels (the lamps' tiles:
// mip log2(lamp width / tiles))
Texture2D<float4> tPenT : register(t105);   // (PS_LampsB's tLampLA: not bound together)
float4 PS_LampPenTint(PSIn i) : SV_Target
{
    int2 p = int2(i.pos.xy);
    int tm = (int)round(log2(Size.x / max((float)LampN.y, 1)));
    float2 px = tPenT.Load(int3(p, 0)).xy, tl = tPenT.Load(int3(p >> tm, tm)).xy;
    float3 c = px.x > 0.5 ? float3(0.10, 0.08, 0) : tl.x > 0 ? float3(0.08, 0, 0) : tl.y > 0 ? float3(0, 0.025, 0.008) : 0;
    if (tl.y > 0 && any((p & ((1 << tm) - 1)) == 0)) c += 0.02;   // (the tiles' borders)
    return float4(c, 1);
}
// 2.2.0-dev.271 (LampPenTiles 2, view 48): where the screen rays run (B2): red a long one, yellow a car ray only, blue
// lamps with the map's shadow alone
float4 PS_LampRayTint(PSIn i) : SV_Target
{
    float4 v = tPenT.Load(int3(i.pos.xy, 0));
    float3 c = v.w > 0 ? float3(0.10, 0, 0) : v.z > 0 ? float3(0.09, 0.07, 0) : v.y > 0 ? float3(0, 0.015, 0.05) : 0;
    return float4(c, 1);
}

// 2.2.0-dev.51: the far lamps (beyond the near ones' reach): each a quad over its light's sphere (facing the eye, at its
// front), drawn into the lamp light target after PS_Lamps (added; alpha, the distance, kept): its diffuse light only
Buffer<float4> tFarLamps : register(t98);   // place, radius | colour | spot direction, cone cosine (0: all round)
struct FarV { float4 pos : SV_Position; nointerpolation uint k : TEXCOORD0; };
float4 FarClip(float3 rel)
{
    float4 A = tCamPrev.Load(int3(0, 0, 0)), B = tCamPrev.Load(int3(1, 0, 0)), C = tCamPrev.Load(int3(2, 0, 0));
    float3 c12 = cross(C.xyz, -rel), b = -A.xyz;
    float det = dot(B.xyz, c12);
    if (abs(det) < 1e-12) return float4(0, 0, -1, 1);
    float2 uv = float2(dot(b, c12), dot(B.xyz, cross(b, -rel))) / det;
    float4 t1c = A + 0.5 * B + 0.5 * C;
    float w = dot(rel, (t1c.w > 0.5 ? -1 : 1) * normalize(t1c.xyz));
    return float4((uv.x * 2 - 1) * w, (1 - uv.y * 2) * w, 0.5 * w, w);
}
FarV VS_FarLamps(uint vid : SV_VertexID, uint inst : SV_InstanceID)
{
    FarV o;
    o.pos = float4(0, 0, -1, 1);
    o.k = inst;
    float4 F0 = tFarLamps.Load(inst * 3);
    float3 cam = tCamPrev.Load(int3(3, 0, 0)).xyz;
    float3 rel = F0.xyz - cam;
    float d = length(rel), r = max(F0.w, 0.5);
    if (d < r * 1.6) return o;   // (never this near: the near pass has it)
    float3 f = rel / d;
    float3 B = tCamPrev.Load(int3(1, 0, 0)).xyz;
    float3 R = normalize(B - f * dot(B, f) + 1e-9), U = cross(f, R);
    float2 cq = float2((vid & 2) ? 1 : -1, (vid & 1) ? 1 : -1);
    float4 c = FarClip(rel - f * r * 0.9 + (R * cq.x + U * cq.y) * r * 1.25);
    if (c.w < 0.05) return o;
    o.pos = c;
    return o;
}
float4 PS_FarLamps(FarV i) : SV_Target0
{
    float2 uv = i.pos.xy / Size.xy;
    float4 A = tCamPrev.Load(int3(0, 0, 0)), B = tCamPrev.Load(int3(1, 0, 0)), C = tCamPrev.Load(int3(2, 0, 0));
    float3 cam = tCamPrev.Load(int3(3, 0, 0)).xyz;
    float4 t1 = A + B * uv.x + C * uv.y;
    float dd = tDepth.SampleLevel(sPoint, uv, 0).x - t1.w;
    if (abs(dd) < 1e-9) discard;
    float3 world = t1.xyz / dd + cam;
    float4 F0 = tFarLamps.Load(i.k * 3), F1 = tFarLamps.Load(i.k * 3 + 1), F2 = tFarLamps.Load(i.k * 3 + 2);
    float3 d = F0.xyz - world;
    float r2 = dot(d, d), R2 = F0.w * F0.w;
    if (r2 >= R2) discard;
    float3 l = d * rsqrt(max(r2, 1e-6));
    float3 n = normalize(tNormal.SampleLevel(sPoint, uv, 0).xyz * 2 - 1);
    float ndl = saturate(dot(n, l));
    if (ndl <= 0) discard;
    float bs = 1;
    if (F1.w > 0.5 && PerfT() != 23) {   // (2.2.0-dev.269: the pre-pass's list; nothing bound (no pre-pass): mode 0, live)
        int3 bp = int3(i.pos.xy, 0);
        int bm = (int)(tBkRest.Load(bp).w + 0.5);
        if (bm != 0) {
            bool drop;
            float sh = abs(BakeListed(bp, F1.w - 1, drop));
            if (sh == 0) { if (bm == 1) discard; }
            else if (bm == 1) bs = sh;
        }
    }
    else if (F1.w > 0.5) {   // (2.2.0-dev.268: a baked lamp (its file index + 1): as LampShadeX, its share of the cells that list it)
        bool zone = false;
        int zn = min(ZoneN.x, 16);
        [loop] for (int z = 0; z < zn; ++z) if (ZoneIn(z, world) > 0) zone = true;
        int bm = BakeModeAt(world, n, uv, zone);
        if (bm != 0) {
            float fi = F1.w - 1;
            float sh = abs(dot((float4)(gBkI0 == fi), gBkW0) + dot((float4)(gBkI1 == fi), gBkW1));
            if (sh == 0) { if (bm == 1) discard; }
            else if (bm == 1) bs = sh;
        }
    }
    float f = saturate(1 - r2 / R2);
    f *= f * bs;
    if (F2.w > 0) { float fs = floor(F2.w * 0.5), fw = F2.w - 2 * fs; float cc = saturate((dot(-l, F2.xyz) - fw) / (1 - fw)); f *= lerp(fs * 0.001, 1, cc * cc); }   // (dev.413: w = the cone's cosine + 2 x the light outside it; dev.447: in 0.1 % steps, was 5 %)
    float day = LampDayF();
    float4 D = tDiffuse.SampleLevel(sPoint, uv, 0);
    float3 c = F1.rgb * (f / (r2 + 0.25)) * lerp(1, P8.w, day) * D.rgb * D.rgb * 0.318310 * ndl * P8.x;
    return float4(c == c ? c : 0, 1);
}

// 2.2.0-dev.167 (PLAN_2.3 step 4): the lamp probes. Is the game's lamp there (its post, its head, a wall) where a map lamp
// is? Lamps from the map stood in the air where the game has no post (outside its zones: the user). One pixel a lamp
// (a 256 x 1 target, a point each): 13 points round the lamp (up to 0.8 m off it) looked up on this frame's depth.
// 2: something drawn within ~0.5 m of one of them (the lamp's there); 3: nothing, the eye sees past 6 or more of them
// (the air there is empty); 1: hidden behind something nearer (nothing known); 0: not in view.
Buffer<float4> tProbe : register(t116);   // the lamp's light point (w: unused)
struct ProbeV { float4 pos : SV_Position; nointerpolation uint k : TEXCOORD0; };
ProbeV VS_LampProbe(uint vid : SV_VertexID)
{
    ProbeV o;
    o.k = vid;
    o.pos = float4((vid + 0.5) / 128.0 - 1, 0, 0.5, 1);   // (pixel vid of 256)
    return o;
}
float PS_LampProbe(ProbeV i) : SV_Target0
{
    float3 P = tProbe.Load(i.k).xyz;
    float4 A = tCamPrev.Load(int3(0, 0, 0)), B = tCamPrev.Load(int3(1, 0, 0)), C = tCamPrev.Load(int3(2, 0, 0));
    float3 cam = tCamPrev.Load(int3(3, 0, 0)).xyz;
    float4 t1c = A + 0.5 * B + 0.5 * C;
    float3 fw = (t1c.w > 0.5 ? -1 : 1) * normalize(t1c.xyz);
    int hit = 0, thru = 0, on = 0;
    [loop] for (int s = 0; s < 13; ++s) {
        int ax = s == 0 ? 0 : (s - 1) % 3, sg = s == 0 ? 0 : ((s - 1) / 3) & 1 ? -1 : 1;
        float off = s == 0 ? 0 : s < 7 ? 0.35 : 0.8;
        float3 o = 0;
        if (ax == 0) o.x = off * sg; else if (ax == 1) o.y = off * sg; else o.z = off * sg;
        float3 rel = P + o - cam;
        if (dot(rel, fw) < 0.5) continue;
        float3 c12 = cross(C.xyz, -rel), b = -A.xyz;
        float det = dot(B.xyz, c12);
        if (abs(det) < 1e-12) continue;
        float2 uv = float2(dot(b, c12), dot(B.xyz, cross(b, -rel))) / det;
        if (any(uv <= 0.001) || any(uv >= 0.999)) continue;
        ++on;
        float4 t1 = A + B * uv.x + C * uv.y;
        float dd = tDepth.SampleLevel(sPoint, uv, 0).x - t1.w;
        float dL = length(rel);
        if (abs(dd) < 1e-9) { ++thru; continue; }   // (the sky)
        float dS = length(t1.xyz / dd), tol = 0.5 + dL * 0.004;
        if (dS > dL + tol) ++thru;
        else if (dS >= dL - tol) ++hit;
    }
    return hit > 0 ? 2 : thru >= 6 ? 3 : on > 0 ? 1 : 0;
}

// 2.2.0-dev.429 (LampSeenCull): does a lamp light anything one sees? One pixel a lamp (256 x 1, VS_LampProbe's points),
// 3 entries a lamp in tProbe (bound to its own buffer): place, light reach | its sphere's screen rectangle u0 v0 u1 v1 |
// x its shadow map slot (-1 none), yz this frame's shift of the points. 8 x 8 points of the rectangle on this frame's
// depth and normals: a surface within reach, facing the lamp (a little slack: normal maps), not in its shadow map's
// shadow: lit. The count (0 .. 64); 0 a few looks in a row: the lamp is left out (newlook.cpp SeenDark)
float PS_LampSeen(ProbeV i) : SV_Target0
{
    float4 P = tProbe.Load(i.k * 3), R = tProbe.Load(i.k * 3 + 1), X = tProbe.Load(i.k * 3 + 2);
    float4 A = tCamPrev.Load(int3(0, 0, 0)), B = tCamPrev.Load(int3(1, 0, 0)), C = tCamPrev.Load(int3(2, 0, 0));
    float3 cam = tCamPrev.Load(int3(3, 0, 0)).xyz;
    float R2 = P.w * P.w;
    float lit = 0;
    [loop] for (int s = 0; s < 64; ++s) {
        float2 g = (float2(s & 7, s >> 3) + X.yz) / 8;
        float2 uv = lerp(R.xy, R.zw, g);
        float4 t1 = A + B * uv.x + C * uv.y;
        float dd = tDepth.SampleLevel(sPoint, uv, 0).x - t1.w;
        if (abs(dd) < 1e-9) continue;   // (the sky)
        float3 world = t1.xyz / dd + cam;
        float3 l = P.xyz - world;
        float r2 = dot(l, l);
        if (r2 > R2) continue;
        float3 n = normalize(tNormal.SampleLevel(sPoint, uv, 0).xyz * 2 - 1);
        if (dot(n, l) < -0.15 * sqrt(r2)) continue;   // (facing away)
        if (X.x >= 0 && LampMapVis(world, n, P.xyz, X.x, 0, false) <= 0) continue;
        lit += 1;
    }
    return lit;
}

// 2.2.0-dev.167 (PLAN_2.3 step 3, FarGlow 498 / 499): the map lamps far off (past the far lamps, to "Far glow: up to")
// as small glowing points in the air: one draw for all (a quad each, the list on the GPU, rebuilt every 15 frames), a
// few pixels wide whatever the distance, hidden behind what is nearer (the frame's depth), into the lamp light target
// (the game's fog over it later); the lamps without a post (LampZones), knocked down or off not in the list
Buffer<float4> tGlowL : register(t117);   // [0]: from, to (m), strength, the screen's width (px); [1] (dev.170): cones' strength, FarCones;
                                          // then per lamp: place, beam length | colour, cone cosine (0 none) | beam direction
Buffer<float> tGlowW : register(t101);   // dev.171: per lamp of the list: 1 not among the near lamps (no glow of theirs), eased
struct GlowV { float4 pos : SV_Position; float4 c : TEXCOORD0; float3 q : TEXCOORD1; };
GlowV VS_FarGlow(uint vid : SV_VertexID, uint inst : SV_InstanceID)
{
    GlowV o;
    o.pos = float4(0, 0, -1, 1); o.c = 0; o.q = 0;
    float4 H = tGlowL.Load(0);
    float3 P = tGlowL.Load(2 + inst * 3).xyz;
    float3 cam = tCamPrev.Load(int3(3, 0, 0)).xyz;
    float3 rel = P - cam;
    float d = length(rel);
    // (dev.171: wherever the near lamps' glow is not: from 30 m, by the weight; was from LampFarReach x 0.85 only: a
    // lamp left out of the near ones nearer than that had no glow at all, the user)
    float a = smoothstep(H.x, H.x + 20, d) * (1 - smoothstep(H.y * 0.8, H.y, d)) * tGlowW.Load(inst);
    if (a <= 0.001 || H.w < 64) return o;
    float4 A = tCamPrev.Load(int3(0, 0, 0)), B = tCamPrev.Load(int3(1, 0, 0)), C = tCamPrev.Load(int3(2, 0, 0));
    float3 f = rel / d;
    float3 R = normalize(B.xyz - f * dot(B.xyz, f) + 1e-9), U = cross(f, R);
    // its size from the projection itself: 1 m across it, in screen pixels (dev.167's first try, from the view record's
    // rays, came out ~80x too big: halos hundreds of pixels wide, the user)
    float4 c0 = FarClip(rel), c1 = FarClip(rel + R);
    if (c0.w < 2 || c1.w < 2) return o;   // (dev.172: in front by 2 m: a corner behind the eye stretches the quad)
    float ppm = length(c1.xy / c1.w - c0.xy / c0.w) * 0.5 * max(H.w, 1);
    float r = 1.0 / max(ppm, 1e-3);   // (the glow's sigma: 1 screen pixel; the quad 2 each way: at a half-size lamp target
                                      // still a pixel of it. dev.168: 2.5, the user: still big halos)
    float2 cq = float2((vid & 2) ? 1 : -1, (vid & 1) ? 1 : -1);
    float4 c = FarClip(rel + (R * cq.x + U * cq.y) * r * 2);
    if (c.w < 1) return o;
    o.pos = c;
    o.q = float3(cq * 2, d);
    float4 Cc = tGlowL.Load(3 + inst * 3);
    float face = 1;
    if (Cc.w > 0) face = 0.3 + 0.7 * saturate((dot(-f, tGlowL.Load(4 + inst * 3).xyz) - Cc.w + 0.3) / 0.6);   // (dev.170: a spot seen from behind: dimmer)
    o.c = float4(Cc.rgb * a * H.z * face * pow(saturate(300 / d), 0.7), 0);   // (dimmer further off)
    return o;
}
float4 PS_FarGlow(GlowV i) : SV_Target0
{
    float g = exp(-dot(i.q.xy, i.q.xy));
    if (g < 0.01) discard;
    float2 uv = i.pos.xy / Size.xy;
    float4 A = tCamPrev.Load(int3(0, 0, 0)), B = tCamPrev.Load(int3(1, 0, 0)), C = tCamPrev.Load(int3(2, 0, 0));
    float4 t1 = A + B * uv.x + C * uv.y;
    float dd = tDepth.SampleLevel(sPoint, uv, 0).x - t1.w;
    if (abs(dd) > 1e-9 && length(t1.xyz / dd) < i.q.z - max(4, i.q.z * 0.01)) discard;   // (behind something nearer)
    float day = LampDayF();
    float3 c = i.c.rgb * g * lerp(1, P8.w, day);   // (dev.169: not x the lamp light (2.5 here): its core was blown out, a disc)
    return float4(c == c ? c : 0, 1);   // (dev.176: alpha 1: the blend is src + dest x src.a: 0 wiped the lamp light under every far beam / point, the user: a dark cone)
}

// 2.2.0-dev.170 (FarCones 501 / 502): the spot lamps' beams far off, a quad along each one's axis facing the eye (wider
// down the beam, at least 1.5 screen pixels), one instanced draw from the same list. Its look by FarCones:
//   1 simple: across (1 - x^2)^2, along (1 - t)^1.5; hidden behind nearer things (a hard cut)
//   2 soft:   + its foot fades where the ground or a wall meets it (the depth, over 3 m), brighter seen across the beam
//   3 best:   + the light's own fall-off from the lamp (1 / distance^2 along it), a narrower core (exp), a little
//             forward scattering (brighter looking up the beam toward the lamp)
struct ConeV { float4 pos : SV_Position; float4 c : TEXCOORD0; float3 rel : TEXCOORD2; nointerpolation float3 ax : TEXCOORD3;
               nointerpolation float4 lp : TEXCOORD4; nointerpolation float2 lw : TEXCOORD5; };   // (lp: the lamp, tan of the cone; lw: length, least half width)
ConeV VS_FarCone(uint vid : SV_VertexID, uint inst : SV_InstanceID)
{
    ConeV o;
    o.pos = float4(0, 0, -1, 1); o.c = 0; o.rel = 0; o.ax = 0; o.lp = 0; o.lw = 0;
    float4 H = tGlowL.Load(0), H2 = tGlowL.Load(1);
    float4 P = tGlowL.Load(2 + inst * 3), Cc = tGlowL.Load(3 + inst * 3), D = tGlowL.Load(4 + inst * 3);
    if (Cc.w <= 0 || H2.y < 0.5 || H.w < 64) return o;   // (dev.173: no screen width known: no beams, not huge ones)
    float3 cam = tCamPrev.Load(int3(3, 0, 0)).xyz;
    float3 rel = P.xyz - cam;
    float d = length(rel);
    float a = smoothstep(H.x, H.x + 20, d) * (1 - smoothstep(H.y * 0.8, H.y, d)) * tGlowW.Load(inst);
    if (a <= 0.001) return o;
    float L = P.w, cosC = Cc.w, tanC = min(sqrt(max(1 - cosC * cosC, 0)) / max(cosC, 0.2), 1.5);
    float3 axis = D.xyz;
    float3 v = normalize(rel + axis * L * 0.5);
    float3 side = cross(axis, v);
    float sl = length(side);
    if (sl < 0.05) return o;   // (looking along the beam: nothing to draw as a beam)
    side /= sl;
    float4 c0 = FarClip(rel), c1 = FarClip(rel + side);
    if (c0.w < 0.05 || c1.w < 0.05) return o;
    float ppm = length(c1.xy / c1.w - c0.xy / c0.w) * 0.5 * max(H.w, 1);
    float t = (vid & 2) ? 1 : 0, s = (vid & 1) ? 1 : -1;
    float wmin = 1.5 / max(ppm, 1e-3);
    // (dev.172: all four corners in front of the eye by 2 m or none drawn: dev.171 drew from 30 m, and a corner behind
    // the eye alone dropped stretched the beam over the whole screen, the user; 12 ms)
    float wEnd = max(L * tanC + 0.15, wmin);
    [unroll] for (int k = 0; k < 4; ++k) {
        float3 kp = rel + axis * L * (k >> 1) + side * ((k & 1) ? 1 : -1) * ((k >> 1) ? wEnd : max(0.15, wmin));
        if (FarClip(kp).w < 2) return o;
    }
    float w = max(L * t * tanC + 0.15, wmin);
    float3 wp = rel + axis * L * t + side * s * w;
    float4 c = FarClip(wp);
    o.pos = c;
    o.rel = wp;
    o.ax = axis;
    o.lp = float4(rel, tanC);
    o.lw = float2(L, wmin);
    a *= smoothstep(H2.w, H2.w * 1.2 + 10, d);   // (dev.175: "Far cones: from": nearer, the lamps' own beams; the user: cones too near)
    if (a <= 0.001) return o;
    o.c = float4(Cc.rgb * a * H2.x * H2.z * pow(saturate(300 / d), 0.7), L);   // (dev.174: x the near beams' cone and air glow, in z)   // (dev.174: x the near beams' cone and air glow)
    return o;
}
float4 PS_FarCone(ConeV i) : SV_Target0
{
    float4 H2 = tGlowL.Load(1);
    int q = (int)(H2.y + 0.5);
    // (dev.171: where in the beam, from the pixel's own point: its distance down the axis and off it. dev.170 took them
    // from the quad's corners: a trapezoid in two triangles, one side bright to a hard line and the other faded, the user)
    float3 v = i.rel - i.lp.xyz;
    float z = dot(v, i.ax);
    float x = length(v - i.ax * z) / max(z * i.lp.w + 0.15, i.lw.y), t = saturate(z / max(i.lw.x, 0.1));
    if (x >= 1) discard;
    float k = q >= 3 ? exp(-x * x * 3) * (1 - x * x) : (1 - x * x) * (1 - x * x);
    k *= pow(1 - t, 1.5) * smoothstep(0, 0.06, t);
    float2 uv = i.pos.xy / Size.xy;
    float4 A = tCamPrev.Load(int3(0, 0, 0)), B = tCamPrev.Load(int3(1, 0, 0)), C = tCamPrev.Load(int3(2, 0, 0));
    float4 t1 = A + B * uv.x + C * uv.y;
    float dd = tDepth.SampleLevel(sPoint, uv, 0).x - t1.w;
    float dF = length(i.rel);
    float dS = abs(dd) > 1e-9 ? length(t1.xyz / dd) : 1e9;
    // (dev.175: every quality: the beam fades into what it meets over its own width there (at least 3 m); a hard cut
    // drew sharp edges where a beam met a wall or a gantry, the user)
    float wz = max(z * i.lp.w + 0.15, i.lw.y);
    k *= saturate((dS - dF + 1) / max(3, wz));
    if (k < 0.002) discard;
    if (q >= 2) {
        float3 vd = i.rel / max(dF, 1e-3);
        float across = 1 - abs(dot(vd, i.ax));
        k *= 0.5 + 0.5 * across;
        if (q >= 3) {
            float z = t * i.c.w;   // (metres down the beam)
            k *= 1.6 / (1 + z * z / (0.18 * i.c.w * i.c.w + 0.5));
            float up = saturate(-dot(vd, i.ax));   // (looking up the beam toward the lamp)
            k *= 1 + up * up * 1.5;
        }
    }
    if (k < 0.002) discard;
    float day = LampDayF();
    float3 c = i.c.rgb * k * lerp(1, P8.w, day);
    return float4(c == c ? c : 0, 1);   // (dev.176: alpha 1: the blend is src + dest x src.a: 0 wiped the lamp light under every far beam / point, the user: a dark cone)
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

// 2.2.0-dev.418: also drawn into a target of its own (ov), laid over the finished picture at Present: the gizmo above
// the game's bloom and the lamps' glare (the user: "blики перекрывают")
float4 EditorMain(PSIn i, bool ov)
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
    // 2.2.0-dev.122: the lamps of this pixel's tile only (their light spheres reach it: a lamp's dot, inside its sphere,
    // does too), when the tiles were made this frame (t31 / t32 bound); every pixel read all 256 before: 70 -> 45 FPS
    uint tw, th;
    tTileA.GetDimensions(tw, th);
    bool byTile = tw > 0;   // (dev.334: the CPU's dot cells (64 x 36) or the light tiles: the texture's own size)
    int2 tile = clamp(int2(i.t0.xy * float2(tw, th)), 0, int2(max((int)tw - 1, 0), max((int)th - 1, 0)));
    uint4 ta = byTile ? tTileA.Load(int3(tile, 0)) : uint4(~0u, ~0u, ~0u, ~0u), tb = byTile ? tTileB.Load(int3(tile, 0)) : uint4(~0u, ~0u, ~0u, ~0u);
    [loop] for (int w = 0; w * 32 < cnt; ++w) {
      uint4 tv = w < 4 ? ta : tb;
      int wc = w & 3;
      uint m = wc == 0 ? tv.x : wc == 1 ? tv.y : wc == 2 ? tv.z : tv.w;
      [loop] while (m != 0) {
        uint bb = m & (~m + 1);
        m ^= bb;
        int k = w * 32 + (int)(asuint((float)bb) >> 23) - 127;
        if (k >= cnt) break;
        float4 LP = LampP(k), LC = LampC(k);
        float3 lr = LP.xyz - cam;
        float t = length(lr);
        if (LampScr.z > 0 && t > LampScr.z) continue;   // 2.2.0-dev.52: within "Lamps drawn up to" only
        if (!ScreenOffset(i, X, Y, sgn, lr, dp)) continue;
        float rd = clamp(400 / t, 4, 12) * px, e = length(dp);
        float shade = t > dist + 0.5 ? 0.35 : 1;          // behind a surface: dimmer
        float3 lc = LC.rgb / max(max(LC.r, LC.g), max(LC.b, 1e-6));   // its own colour
        bool map = ((uint)LP.w & 1) != 0;
        if (e < rd && (map || e > rd * 0.5)) { col = (map ? lc * 0.9 : float3(0.9, 0.7, 0.1)) * shade; hit = true; }   // map: filled, found: a ring
        else if (map && (((uint)LP.w >> 20) & 1) && e < rd + 4 * px) { col = float3(0.25, 0.85, 1); hit = true; }
        else if (map && (((uint)LP.w >> 17) & 1) && e < rd + 3.5 * px) { col = float3(1, 0.25, 0.85); hit = true; }   // 2.2.0-dev.409: the placement window's sample lamp: a magenta ring   // 2.2.0-dev.48: in the selection (Ctrl+click): a cyan ring
        else if (ZoneN.y >= 0 && (((uint)LP.w >> (1 + ZoneN.y)) & 1) && e < rd + 3 * px) { col = float3(1, 1, 1); hit = true; }   // cut by the selected zone
        else if (e < rd + 1.5 * px) { col = 0; hit = true; }   // dark edge, readable on bright ground
      }
    }
    // 2.2.0-dev.140: the knocked-down lamps (not in the lamp list: no light): their dots only, darker
    [loop] for (int q = 0; q < min((int)LampMisc3.w, 32); ++q) {
        float3 lr = LampDead[q].xyz - cam;
        float t = length(lr);
        if (LampScr.z > 0 && t > LampScr.z) continue;
        if (!ScreenOffset(i, X, Y, sgn, lr, dp)) continue;
        float rd = clamp(400 / t, 4, 12) * px, e = length(dp);
        float shade = t > dist + 0.5 ? 0.35 : 1;
        uint pc = (uint)LampDead[q].w;
        float3 lc = float3(pc & 255, (pc >> 8) & 255, (pc >> 16) & 255) / 255.0;
        if (e < rd) { col = lc * 0.45 * shade; hit = true; }
        else if (e < rd + 1.5 * px) { col = 0; hit = true; }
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
            // 2.2.0-dev.151: a lamp with a width / height: the arrows along its sides (U, V) and its back (-aim)
            float3 ad = normalize(SelD.xyz + float3(0, 1e-5, 0));
            float3 aU = length(ad.xz) > 1e-6 ? normalize(float3(ad.z, 0, -ad.x)) : float3(1, 0, 0);
            bool own = SelA.w > 0.5 && ZoneN.y < 0;   // (2.2.0-dev.408: a cone's lamp too)
            [unroll] for (int a = 0; a < 3; ++a) {
                float3 e = a == 0 ? float3(1, 0, 0) : a == 1 ? float3(0, 1, 0) : float3(0, 0, 1);
                if (own) e = a == 0 ? aU : a == 1 ? -ad : cross(ad, aU);
                if (!ScreenOffset(i, X, Y, sgn, sr + e * LampSel.w, dp)) continue;
                bool on = LampUI.z == a + 1 || (LampUI.z == 0 && LampUI.w == a + 1);
                float w = (on ? 2.5 : 1.5) * px;
                if (SegDist(0, p0, dp) < w || length(dp) < w * 2.5) {
                    col = (a == 0 ? float3(0.8, 0.1, 0.1) : a == 1 ? float3(0.1, 0.7, 0.1) : float3(0.15, 0.3, 0.9)) * (on ? 1.4 : 1);
                    hit = true;
                }
            }
            if (length(p0) < 4 * px) { col = float3(0.9, 0.9, 0.9); hit = true; }
            // 2.2.0-dev.15: its cone (the circle where the light goes, 4 lines to it, the axis) and its shape (the
            // rectangle, an arrow where it faces); handles: 11 the rim (the angle), 12 the aim, 13 / 14 the sides
            if (SelA.w > 0.5) {
                float3 dir = normalize(SelD.xyz + float3(0, 1e-5, 0));
                float3 U = length(dir.xz) > 1e-6 ? normalize(float3(dir.z, 0, -dir.x)) : float3(1, 0, 0);   // (2.2.0-dev.21: cross(up, dir); the tilt is kept off +-90 by the CPU: the turn stays in dir)
                float3 V = cross(dir, U);
                int act = LampUI.z > 0 ? (int)LampUI.z : (int)LampUI.w;
                float L = SelA.z;
                float3 cc = float3(1, 0.8, 0.2), cr = float3(0.2, 0.9, 1);
                float2 pa;
                if (SelD.w > 0) {
                    float cw = SelD.w, r = L * sqrt(max(1 - cw * cw, 0)) / max(cw, 0.02);
                    float3 C = sr + dir * L;
                    float2 pc, pp = 0;
                    bool okC = ScreenOffset(i, X, Y, sgn, C, pc), okp = false;
                    if (okC && SegDist(0, p0, pc) < 1.0 * px) { col = cc * 0.8; hit = true; }
                    [loop] for (int k = 0; k <= 48; ++k) {
                        float a = k * 6.2831853 / 48;
                        float2 q;
                        bool ok = ScreenOffset(i, X, Y, sgn, C + (U * cos(a) + V * sin(a)) * r, q);
                        if (ok && okp && SegDist(0, pp, q) < 1.3 * px) { col = cc; hit = true; }
                        if (ok && (k % 12) == 0 && SegDist(0, p0, q) < 1.0 * px) { col = cc * 0.85; hit = true; }
                        okp = ok; pp = q;
                    }
                    if (ScreenOffset(i, X, Y, sgn, C + U * r, pa)) {
                        float2 m = abs(pa);
                        if (max(m.x, m.y) < (act == 11 ? 7 : 5) * px) { col = act == 11 ? float3(1, 1, 1) : float3(1, 0.5, 0.1); hit = true; }
                    }
                    if (okC) { float2 m = abs(pc); if (max(m.x, m.y) < (act == 12 ? 7 : 5) * px) { col = act == 12 ? float3(1, 1, 1) : cc; hit = true; } }
                } else if (ScreenOffset(i, X, Y, sgn, sr + dir * L * 0.5, pa)) {   // a shape without a cone: an arrow where it faces
                    if (SegDist(0, p0, pa) < 1.5 * px) { col = cr; hit = true; }
                    float2 m = abs(pa);
                    if (max(m.x, m.y) < (act == 12 ? 7 : 5) * px) { col = act == 12 ? float3(1, 1, 1) : cr; hit = true; }
                }
                // 2.2.0-dev.151: its rings: the turn (level, about the vertical; 15) and the tilt (upright, through its
                // facing, about U; 16), as the CPU tests them (LampRingPoint)
                {
                    float R = LampSel.w * 0.9;
                    float3 F = float3(-U.z, 0, U.x);
                    [unroll] for (int rg = 0; rg < 2; ++rg) {
                        bool on = act == 15 + rg;
                        float3 rc = on ? float3(1, 1, 1) : rg == 0 ? float3(0.95, 0.85, 0.25) : float3(0.9, 0.35, 0.9);
                        float2 pp = 0;
                        bool okp = false;
                        [loop] for (int k = 0; k <= 48; ++k) {
                            float a = k * 6.2831853 / 48;
                            float3 o = rg == 0 ? float3(sin(a), 0, cos(a)) : F * cos(a) + float3(0, sin(a), 0);
                            float2 q;
                            bool ok = ScreenOffset(i, X, Y, sgn, sr + o * R, q);
                            if (ok && okp && SegDist(0, pp, q) < (on ? 2.2 : 1.3) * px) { col = rc; hit = true; }
                            okp = ok; pp = q;
                        }
                    }
                }
                if (SelA.x + SelA.y > 0) {
                    float2 q0, q1, q2, q3;
                    bool ok = ScreenOffset(i, X, Y, sgn, sr - U * SelA.x - V * SelA.y, q0);
                    ok = ScreenOffset(i, X, Y, sgn, sr + U * SelA.x - V * SelA.y, q1) && ok;
                    ok = ScreenOffset(i, X, Y, sgn, sr + U * SelA.x + V * SelA.y, q2) && ok;
                    ok = ScreenOffset(i, X, Y, sgn, sr - U * SelA.x + V * SelA.y, q3) && ok;
                    if (ok && min(min(SegDist(0, q0, q1), SegDist(0, q1, q2)), min(SegDist(0, q2, q3), SegDist(0, q3, q0))) < 1.5 * px) { col = cr; hit = true; }
                    float2 h1, h2;
                    if (ScreenOffset(i, X, Y, sgn, sr + U * SelA.x, h1)) { float2 m = abs(h1); if (max(m.x, m.y) < (act == 13 ? 7 : 5) * px) { col = act == 13 ? float3(1, 1, 1) : float3(0.1, 0.6, 1); hit = true; } }
                    if (ScreenOffset(i, X, Y, sgn, sr + V * SelA.y, h2)) { float2 m = abs(h2); if (max(m.x, m.y) < (act == 14 ? 7 : 5) * px) { col = act == 14 ? float3(1, 1, 1) : float3(0.1, 0.6, 1); hit = true; } }
                }
            }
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
    // 2.2.0-dev.21: under the game's exposure (at night it multiplies a lot: the gizmo glowed and bloomed); ~0.7 after it
    if (ov) return hit ? float4(col, 1) : float4(0, 0, 0, 0);
    return hit ? float4(col * DbgScale() * 0.7, 0) : float4(0, 0, 0, 0.7);
}
float4 PS_Editor(PSIn i) : SV_Target0 { return EditorMain(i, false); }
float4 PS_EditorOv(PSIn i) : SV_Target0 { return EditorMain(i, true); }   // (2.2.0-dev.418)

// ---- 2.2.0-dev.397 (SunRays, P50.y): rays of sunlight through the sky's gaps (crepuscular rays). A quarter of the
// size: from each pixel 32 taps along the screen towards the sun; a tap counts where it sees the sky (scenery in the
// way: none: the shadows between the rays are the buildings and trees), through our clouds (their picture's
// transmittance: the clear gaps, not every bright cloud), most within a few degrees of the sun. PS_Air adds it as the
// sun's light (in the haze: over scenery by its distance).
Texture2D<float4> tRayCl : register(t80);    // PS_Rays: our clouds' picture (sky.inc: a = transmittance)
Texture2D<float> tSunRays : register(t123);  // PS_Air / PS_SSRAir: PS_Rays' result (dev.398: was t80: PS_SSRAir's car drops read the scene there)
float4 PS_Rays(PSIn i) : SV_Target0
{
    float4 X = ddx(i.t1), Y = ddy(i.t1);
    float3 S = -normalize(SunLd());
    if (S.y < -0.035) return 0;
    float dd = tDepth.SampleLevel(sPoint, i.t0.xy, 0).x - i.t1.w;
    float sgn = abs(dd) > 1e-9 ? sign(dd) : -1;
    float2 dp;
    float4 ra;
    if (!Project(S, i.t1, X, Y, sgn, dp, ra)) return 0;   // the sun behind
    float pa = length(X.xyz) / max(length(i.t1.xyz), 1e-20);   // radians per pixel (here)
    float ang0 = length(dp) * pa;
    if (ang0 > 1.0) return 0;
    float noise = Ign(i.pos.xy);
    float acc = 0;
    [loop] for (int k = 0; k < 32; ++k) {
        float t = (k + noise) / 32;
        float2 o = dp * t;
        float2 uv = i.t0.xy + o / Size.xy;
        if (any(uv < 0) || any(uv > 1)) continue;
        float4 rA = i.t1 + X * o.x + Y * o.y;
        float d2 = tDepth.SampleLevel(sPoint, uv, 0).x - rA.w;
        if (abs(d2) > 1e-9 && length(rA.xyz / d2) < 60000.0) continue;   // scenery in the way
        float a = (1 - t) * ang0;
        float m = exp2(-a * 14) + 0.2 * exp2(-a * 3.5);
        if (P50.z > 0.5) m *= saturate(tRayCl.SampleLevel(sLin, uv, 0).a);
        acc += m;
    }
    return float4(acc / 32, 0, 0, 0);
}
float3 SunRaysAt(float2 uv)
{
    float r = tSunRays.SampleLevel(sLin, uv, 0);
    float3 S = -normalize(SunLd());
    float3 warm = float3(1 + 0.18 * P3.w, 1 + 0.02 * P3.w, 1 - 0.30 * P3.w);
    warm /= dot(warm, float3(0.2126, 0.7152, 0.0722));
    float k = P50.y * 0.3 * smoothstep(-0.035, 0.01, S.y) * (1 - 0.85 * SunDeck()) * (0.35 + 0.65 * saturate(P4.y / 3));
    return SunLc() * warm * max(r, 0) * k;
}

// 2.2.0-dev.399: the shafts' value for a full-size pixel from the half-size target. HalfFetch's bilinear on foliage and
// edges took a tree's value for the wall seen between its leaves (a short ray: often the camera's shade): a dark pixel
// rim through the haze (the user). Now only texels of this surface (its distance within 3 %); none of the 4: the
// nearest in distance of the 4 x 4 around.
float ShaftFetch(float2 pos, float dist)
{
    float2 hp = pos * 0.5 - 0.5;
    int2 b0 = int2(floor(hp));
    float2 f = hp - b0;
    int2 hmax = int2(Size.xy * 0.5) - 1;
    float acc = 0, ws = 0, best = 1e9, bv = 1;
    float pb = 0, pw = 0, dLo = 1e9, dHi = 0;   // (dev.400: all 4 alike, the scenery's only; their distances' spread)
    [unroll] for (int k = 0; k < 4; ++k) {
        int2 o2 = int2(k & 1, k >> 1);
        float4 t = tHalf.Load(int3(clamp(b0 + o2, 0, hmax), 0));
        float e = abs(t.w - dist) / (dist * 0.03 + 0.1);
        float wb = (o2.x ? f.x : 1 - f.x) * (o2.y ? f.y : 1 - f.y);
        float w = wb * saturate(1 - e);
        acc += t.y * w; ws += w;
        if (e < best) { best = e; bv = t.y; }
        if (t.w < 5e4) { pb += t.y * (wb + 1e-3); pw += wb + 1e-3; dLo = min(dLo, t.w); dHi = max(dHi, t.w); }
    }
    float res = bv;
    [branch] if (ws < 0.03) {
        [loop] for (int q = 0; q < 16; ++q) {
            int2 o = int2(q & 3, q >> 2) - 1;
            float4 t = tHalf.Load(int3(clamp(b0 + o, 0, hmax), 0));
            float e = abs(t.w - dist) / (dist * 0.03 + 0.1);
            if (e < best) { best = e; bv = t.y; }
        }
        res = bv;
    } else res = acc / ws;
    // 2.2.0-dev.400: in foliage and on railings (near and far side by side: a spread of distances) a leaf's short ray
    // in the shade next to the wall's long one through lit air: right, but a crawl of dark dots (the user). There the
    // texels round it alike, whatever their distance
    float spread = pw > 0 ? saturate((dHi / max(dLo, 0.1) - 1.15) * 2) : 0;
    return lerp(res, pb / max(pw, 1e-6), 0.7 * spread);
}
// 2.2.0-dev.399 (ShaftsAir, P51.y): the shafts were seen only in thick haze (they shade the haze's light). An air of
// their own over the first 600 m, by the haze's height, lit by the sun alone (a wide forward lobe + the glow's): in
// the shade of buildings it adds nothing and veils a little: the shafts show at a light haze too. Not under a deck,
// not with the sun down. rgb: its light, a: what it lets through.
float4 ShaftAir(float3 rel, float dist, float camY, float sh)
{
    if (P51.y <= 0 || P5.x <= 0) return float4(0, 0, 0, 1);
    float3 S = -normalize(SunLd()), V = rel / max(dist, 1e-3);
    float dk = SunDeck();
    float k = P51.y * smoothstep(-0.03, 0.04, S.y) * (1 - dk);
    if (k <= 0) return float4(0, 0, 0, 1);
    float d6 = min(dist, 600);
    float tS = exp(-HazeDepth(V * d6, d6, camY, k * 0.0006, max(P4.z, 5)));
    float cosT = dot(V, S);
    float gw = 0.45, gw2 = gw * gw, g = 0.75, g2 = g * g;
    float wide = (1 - gw2) / (4 * 3.14159 * pow(1 + gw2 - 2 * gw * cosT, 1.5));
    float mie = (1 - g2) / (4 * 3.14159 * pow(1 + g2 - 2 * g * cosT, 1.5));
    float3 warm = float3(1 + 0.18 * P3.w, 1 + 0.02 * P3.w, 1 - 0.30 * P3.w);
    warm /= dot(warm, float3(0.2126, 0.7152, 0.0722));
    float3 L = SunLc() * warm * (wide * 0.5 + mie * 0.12 * P4.w) * sh;
    return float4(L * (1 - tS), tS);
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
    // 2.2.0-dev.349: lightning on the sky itself, here (after everything that draws the sky: sky.inc's glow did not show
    // in the game, dev.348, the user)
    [branch] if (P47.z > 0 && (abs(dd) < 1e-9 || length(i.t1.xyz / dd) > 60000.0)) skyGlow += FlashAirSky(normalize(i.t1.xyz));
    float3 rays = P50.y > 0 ? SunRaysAt(i.t0.xy) : 0;   // (2.2.0-dev.397)
    if (abs(dd) < 1e-9) return float4(skyGlow + rays, 1);
    float3 rel = i.t1.xyz / dd;
    float dist = length(rel);
    if (dist > 60000.0) return float4(skyGlow + rays, 1);              // the sky
    float shIn = -1;
    bool near = dist <= 3000.0;
    if (near && P5.w > 0.5) shIn = ShaftFetch(i.pos.xy, dist);   // (dev.399: was HalfFetch: rims on foliage)
    float hT, sh;
    float3 camPos = 0;
    [loop] for (int cq = 0; cq < 1 + (int)(P2.w * 0); ++cq) camPos = G[L1.w].xyz;
    float3 insc = AirLight(rel, dist, Ign(i.pos.xy), near && (L2.z & F_SHADOW), near ? shIn : -1, camPos, hT, sh);
    if (L2.w == 19) return float4((1 - hT).xxx * DbgScale(), 0);
    if (L2.w == 20) return float4(sh.xxx * DbgScale(), 0);
    float3 glow = P10.y > 0.5 ? GlowAt(i.t0.xy, dist) : 0;
    float4 sa = ShaftAir(rel, dist, camPos.y, sh);   // (2.2.0-dev.399)
    return float4(insc * (1 - hT) * sa.a + sa.rgb + glow + rays * (1 - exp(-dist / 300)), hT * sa.a);
}
float4 PS_Air(PSIn i) : SV_Target0
{
    float4 a = AirAt(i);
    if (WdBit(128) && (Bad3(a.rgb) || BadF(a.a))) a = float4(0, 0, 0, 1);   // (2.2.0-dev.404)
    if (L2.w == 51 && (Bad3(a.rgb) || BadF(a.a))) return float4(0, 1, 0, 0);
    return a;
}
// 2.2.0-dev.404: WetDebug's views (k 0: only what they show) and its bad-number fix; a: the air (none: 0, 1)
SsrOut WetDbgEnd(SsrOut r, float4 a, bool merged)
{
    bool bR = Bad3(r.c.rgb) || Bad3(r.k.rgb), bA = Bad3(a.rgb) || BadF(a.a);
    if (WdBit(128)) {
        if (bR) { r.c = 0; r.k = 1; }
        if (bA) a = float4(0, 0, 0, 1);
    }
    SsrOut o;
    int v = L2.w;
    if (v >= 51 && v <= 53) {
        o.k = 0;
        // 51: red = a bad number in the reflections' output, green = in the air's, blue = the full wet path ran (dim)
        bool oor = any(r.k.rgb < 0) || any(r.k.rgb > 1.001) || any(r.c.rgb < -1e-4);   // (dev.405: yellow: out of range)
        if (v == 51) o.c = oor && !bR ? float4(1, 1, 0, 0) : float4(bR ? 1 : 0, bA ? 1 : 0, gWd.w * 0.25, 0);
        // 52: red = the wet darkening (x3), green = what the reflection adds (x4), blue = wetVis
        else if (v == 52) o.c = float4(saturate((1 - r.k.r) * 3), saturate(Lum(r.c.rgb) * 4), gWdWet * 0.5, 0);
        // 53: red = foliage cut (dev.401), green = upHere cut (dev.402), blue = the wetness shared from PS_SSR (dim)
        else o.c = float4(gWd.x, gWd.y, (1 - gWdCoh) * gWd.w, 0);   // (dev.405: blue = the darkening's lone-pixel cut)
        if (bR && v != 51) o.c = float4(1, 0, 1, 0);   // (magenta: a bad number here)
        return o;
    }
    // 2.2.0-dev.406: the wet darkening (k < 1) multiplies the finished pixel, the game's own fog in it too: a wet road
    // stood out dark through the haze (the user: WetDebug 2 / 256: gone). Faded by the air's transmittance here (the
    // game's fog thickens with it): near full, deep in the haze none. WetDebug 2048: as before
    if (merged && !WdBit(2048)) r.k.rgb = lerp(1, r.k.rgb, a.a * a.a);
    o.c = float4(a.rgb + r.c.rgb * a.a, 0);
    o.k = float4(r.k.rgb * a.a, 1);
    if (!merged) { o.c = r.c; o.k = r.k; }
    return o;
}
// 2.1.0 (AirMerge): the reflections onto the frame and the air over them in one pass (one read and write of the frame,
// one depth read less): the reflections dest' = c + dest k, the air dest'' = rgb + dest' a: = (rgb + c a) + dest (k a)
SsrOut PS_SSRAir(PSIn i)
{
    SsrOut r = SsrApplyAt(i);
    float4 a = AirAt(i);
    return WetDbgEnd(r, a, true);   // (2.2.0-dev.404: + WetDebug's views and fix)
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
    float4 Gr7;   // dev.32: x = a hit's white flash (DroneCam); 2.2.0-dev.76: y = Thermal (the palette); 2.2.0-dev.391: z = NightPurkinje x the night
    float4 Gr8;   // 2.2.0-dev.234: the star filter: x strength, y ray length (screen heights), z rays, w turn (rad)
    float4 Gr9;   // x rainbow, y threshold, z on cars x (dev.238), w glow (dev.244)
    float4 Gr10;  // 2.2.0-dev.506: x = OvercastDepth x the flat light's share; 2.2.0-dev.519: y = a near miss's edge flash (DroneCam); zw free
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

// 2.2.0-dev.76 (Thermal): the palettes
float3 Pal6(float t, float3 a, float3 b, float3 c, float3 d, float3 e, float3 f)
{
    float s = saturate(t) * 5;
    return s < 1 ? lerp(a, b, s) : s < 2 ? lerp(b, c, s - 1) : s < 3 ? lerp(c, d, s - 2) : s < 4 ? lerp(d, e, s - 3) : lerp(e, f, s - 4);
}
float3 ThermalPal(float t, int m)
{
    if (m == 2) return (1 - t).xxx;
    if (m == 3) return Pal6(t, float3(0.0, 0.0, 0.06), float3(0.22, 0.0, 0.45), float3(0.66, 0.04, 0.48), float3(0.93, 0.33, 0.06), float3(1.0, 0.74, 0.08), float3(1.0, 1.0, 0.88));
    if (m == 4) return Pal6(t, float3(0.0, 0.0, 0.35), float3(0.0, 0.45, 1.0), float3(0.0, 0.85, 0.45), float3(0.85, 0.95, 0.0), float3(1.0, 0.35, 0.0), float3(1.0, 0.95, 0.95));
    return t.xxx;
}
float ThermalL(float3 c) { return dot(c, float3(0.299, 0.587, 0.114)); }

Texture2D<float4> tCamNow : register(t79);   // this frame's view ray record (PS_Cam: A, B, C, the camera)
// 2.2.0-dev.515 (the user's shot: a car's outline, a dark band and hatching on a wall: CarSeparation took the cars'
// mask (t120) with no depth test, so a car behind the wall lifted / darkened the wall): a mask texel counts only where its
// depth is this pixel's surface (as CarMaskAt: 1 % + 3 cm), from the scene's depth (t17) and this frame's view ray record
// (t79), both bound for the grade draw; without them no separation at all
float GradeCarVis(float2 uv, float m, float4 A, float4 B, float4 C, uint dw, uint dh)
{
    if (m == 0) return 0;
    float4 t1 = A + B * uv.x + C * uv.y;
    float z = tDepth.Load(int3(clamp(uv * float2(dw, dh), 0, float2(dw, dh) - 1), 0)).x;
    float dz = z - t1.w, dm = abs(m) - t1.w;
    if (abs(dz) < 1e-9 || abs(dm) < 1e-9) return 0;
    float dS = length(t1.xyz / dz);
    return abs(length(t1.xyz / dm) - dS) < dS * 0.01 + 0.03 ? 1 : 0;
}
float4 PS_Grade(VSOut i) : SV_Target
{
    float2 uv = i.uv;
    float4 src = tText.SampleLevel(sText, uv, 0);
    [branch] if (Gr7.y > 0.5) {   // 2.2.0-dev.76: Thermal: the automatic gain round the picture's own average, its detail lifted (as
                                  // a thermal camera's detail enhancement), the palette, a little sensor noise
        float h = ThermalL(src.rgb);
        float hl = ThermalL(tText.SampleLevel(sText, uv, Gr3.y).rgb);
        float ha = ThermalL(tText.SampleLevel(sText, float2(0.5, 0.5), 16).rgb);
        float t = saturate(0.5 + (h - ha) * 1.7 + (h - hl) * 1.3);
        float2 q = i.pos.xy + Gr4.y * float2(37.0, 17.0);
        t = saturate(t + (frac(52.9829189 * frac(dot(q, float2(0.06711056, 0.00583715)))) - 0.5) * 0.035);
        return float4(ThermalPal(t, (int)(Gr7.y + 0.5)), src.a);
    }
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
    // (2.2.0-dev.495: a dark picture (night) gets none, and a pixel darker than ~4 x the veil loses only its share of it:
    // the night's shadows went black under it)
    float3 veil = all * 0.3 * Gr2.y * smoothstep(0.01, 0.06, Lum(all));
    lin = (lin - veil * saturate(lin / max(4 * veil, 1e-5))) / max(1 - veil, 0.2);
    loc = (loc - veil * saturate(loc / max(4 * veil, 1e-5))) / max(1 - veil, 0.2);
    // exposure
    float ex = exp2(Gr0.x);
    lin *= ex; loc *= ex;
    float L = max(Lum(lin), 1e-5);
    float l = log2(L), la = log2(max(Lum(loc), 1e-5));
    // local contrast (clarity), in stops, limited
    // (2.2.0-dev.495: plus a finer level, 4 x smaller: the surfaces' own detail, not only the big shapes; still limited)
    float lf = log2(max(Lum(ToLin(tText.SampleLevel(sText, uv, max(Gr3.y - 2, 0)).rgb) * ex), 1e-5));
    // 2.2.0-dev.504 (CarSeparation 732, Gr7.w): the cars stand out from the scene, as the DLSS 5 uplift shots: the cars'
    // own local contrast up (the wheels most: their spokes out of the black), the wheels' dark parts lifted a little, and the
    // background held back softly round a car (2 rings of 8 taps of the cars' mask, 1 % and 2.5 % of the height out)
    float carK = 0, whK = 0, nearK = 0;
    [branch] if (Gr7.w > 0) {
        uint mw, mh, dw, dh, cw, ch; tCarMask.GetDimensions(mw, mh); tDepth.GetDimensions(dw, dh); tCamNow.GetDimensions(cw, ch);
        if (mw > 0 && dw > 0 && cw >= 4) {   // (2.2.0-dev.515: only the cars seen here, by depth)
            float4 cA = tCamNow.Load(int3(0, 0, 0)), cB = tCamNow.Load(int3(1, 0, 0)), cC = tCamNow.Load(int3(2, 0, 0));
            float2 ps = i.pos.xy * float2(mw, mh) * Gr3.zw;
            float cm = tCarMask.Load(int3(ps, 0));
            float vis = GradeCarVis((floor(ps) + 0.5) / float2(mw, mh), cm, cA, cB, cC, dw, dh);
            carK = vis; whK = cm < 0 ? vis : 0;
            [unroll] for (int ri = 0; ri < 2; ++ri) [unroll] for (int k = 0; k < 8; ++k) {
                float a = k * 0.785398 + ri * 0.392699;
                float2 q = clamp(ps + float2(cos(a), sin(a)) * mh * (ri ? 0.025 : 0.01), 0, float2(mw, mh) - 1);
                nearK += GradeCarVis((floor(q) + 0.5) / float2(mw, mh), tCarMask.Load(int3(q, 0)), cA, cB, cC, dw, dh) / 16;
            }
        }
    }
    float l2 = l + (Gr2.x + Gr7.w * (0.4 * carK + 0.8 * whK)) * (clamp(l - la, -1.5, 1.5) + 0.6 * clamp(l - lf, -0.75, 0.75));
    l2 += Gr7.w * (0.6 * whK * (1 - smoothstep(-7.0, -3.5, l2)) - 0.35 * nearK * (1 - carK));
    // contrast around middle grey
    l2 = -2.47 + (l2 + 2.47) * Gr0.y;
    // 2.2.0-dev.506 (OvercastDepth, Gr10.x): in flat light (overcast) the middle and bright tones down, the dark ones kept:
    // the DLSS 5 shots under clouds by the numbers (their mid-bright parts 0.3 .. 0.8 EV darker, the darks the same)
    l2 -= Gr10.x * 0.6 * smoothstep(-4.0, -1.0, l2);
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
    // 2.2.0-dev.506 (OvercastDepth): the dark and middle tones' colour cast taken back towards the picture's own grey (a
    // part grey world): under clouds our shade went blue-grey (blue / red 1.13 against DLSS 5's 1.07): the grey mush
    if (Gr10.x > 0) {
        float3 gw = clamp(Lum(all) / max(all, 1e-5), 0.85, 1.15);
        float dd = pow(saturate(Lum(lin)), 1 / 2.2);
        lin *= lerp(1, gw / Lum(gw), Gr10.x * 0.7 * (1 - smoothstep(0.2, 0.65, dd)));
    }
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
    // 2.2.0-dev.391 (NightPurkinje, Gr7.z = it x the night's share): in the dark the eye's rods take over: dim colours
    // fade and lean blue-green (the Purkinje shift; reds go dark first); lit parts (lamps, signs, windows) keep their
    // colour. The rods' light (scotopic weights, blue-green), tinted cool, by how dark the pixel is.
    if (Gr7.z > 0) {
        float Lp = Lum(lin);
        float kq = Gr7.z * 0.5 * (1 - smoothstep(0.004, 0.12, Lp));   // (dev.495: 0.5, was 0.75)
        float Ls = clamp(dot(lin, float3(0.02, 0.55, 0.43)), Lp * 0.85, Lp * 1.15);   // (dev.495: about its brightness: warm dark parts went darker by half)
        lin = lerp(lin, Ls * float3(0.82, 0.97, 1.30) / 0.962, kq);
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
    // (2.2.0-dev.238: the star filter drawn after this; dev.242: PS_StarBright, PS_StarStreak, PS_StarAdd)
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
    // 2.2.0-dev.519: a near miss (DroneCam): a flash at the frame's edges only, a touch cool, the middle left alone
    if (Gr10.y > 0) lin = lerp(lin, max(lin, 1.0) * float3(1.0, 1.04, 1.1), Gr10.y * 0.8 * smoothstep(0.08, 0.7, dot(v, v) * 2.2));
    // 1.65: the 8-bit picture dithered: triangular noise of +-1 step (two uniform ones added) before it is rounded, so
    // smooth gradients (the sky, haze, a lamp's falloff after the curves) show no bands; below what the eye sees
    float tp = IgnStill(i.pos.xy) + IgnStill(i.pos.xy + float2(37.17, 11.83)) - 1;
    return float4(ToDisp(lin) + tp / 255.0, src.a);
}

// 2.2.0-dev.391 (HueTone 699, HueToneWhite 700; huetone.inc): drawn right before the game's tone mapping (1 - exp(-c w)
// per channel, w = its 1x1 exposure's w), from its source into our copy, which it then reads: after its curve the
// brightest channel is as the game's (t = 1 - exp(-m)), the others keep their share of it (the hue), and near white
// they go towards white (film); blended with the game's own by Hu0.x. Hu0.x 0 = the source back exactly.
cbuffer HueCB : register(b12) { float4 Hu0; }   // x strength, y to white, z split view (left half untouched)
Texture2D<float4> tHueSrc : register(t0);
Texture2D<float4> tHueExpo : register(t1);
float4 PS_HueTone(VSOut i) : SV_Target
{
    float4 c = tHueSrc.Load(int3(i.pos.xy, 0));
    if (Hu0.z > 0.5 && i.uv.x < 0.5) return c;
    float w = tHueExpo.Load(int3(0, 0, 0)).w;
    if (!(w > 1e-6 && w < 1e6)) return c;
    float3 e = max(c.rgb * w, 0);
    float m = max(e.r, max(e.g, e.b));
    if (!(m > 1e-4 && m < 1e4)) return c;
    float t = 1 - exp(-m);
    float3 r = e / m;
    float s = smoothstep(0.8, 1.0, t);
    r = lerp(r, 1, s * s * Hu0.y);
    float3 d = lerp(1 - exp(-e), t * r, saturate(Hu0.x));
    c.rgb = -log(1 - min(d, 0.9999)) / w;
    return c;
}

// 2.2.0-dev.242: the star filter as light streaks (the user, dev.241: the drawn stars were sharp but flat, "a 2D
// texture"; the gathered ones (dev.234) looked real: the rays come out of the light itself). As a camera's star filter
// does (the picture convolved with a star): Kawase's streaks: the bright light (PS_StarBright, a quarter size) smeared
// along each ray's line both ways, 4 passes of 7 taps each 4x further apart (PS_StarStreak): falling off exponentially
// over the ray's length, smooth (no gaps between taps: each pass smears the last); its colour going through the
// spectrum outward, as the filter's grating splits it (the core white); added over the picture (PS_StarAdd)
Texture2D<float4> tStar : register(t1);
cbuffer StarCB : register(b2)
{
    float4 St0;   // xy a tap's step (uv), z the falloff a tap, w the last pass's scale (dev.245)
    float4 St1;   // x rainbow, y the last pass (coloured), z the taps' step (texels), w 1 / the ray's length (texels)
    float4 St2;   // dev.245: x threshold, y the cars' factor, zw the last pass's widening across (uv)
    float4 St3;   // dev.246: x the picture's pixels a texel (1 full, 2 half), y 1 the cars only, 2 the headlights' discs (dev.249), z how many, w show them
    float4 StHl[32];   // dev.249: the headlights: u, v, radius (screen heights), facing
};
float4 PS_StarBright(VSOut i) : SV_Target
{
    // the half size's 2x2 pixels (dev.243: was a quarter, 4x4: the rays thick, soft): their light over the threshold
    // (half sum, half the brightest: a 1-pixel glint kept)
    int bs = (int)St3.x;   // (dev.246: 1 at full size, StarFullRes)
    int2 base = int2(i.pos.xy) * bs;
    int2 dim = int2(1 / Gr3.zw + 0.5);
    float ex = exp2(Gr0.x), thr = St2.x;   // (dev.245: this run's: the star filter's or the smeared lens's)
    float3 sum = 0, mx = 0;
    [unroll] for (int y = 0; y < 2; ++y) {
        [unroll] for (int x = 0; x < 2; ++x) {
            if (x >= bs || y >= bs) continue;
            float3 c = ToLin(tText.Load(int3(min(base + int2(x, y), dim - 1), 0)).rgb) * ex;
            c = c == c ? min(c, 32) : 0;
            float l = 0.5 * (Lum(c) + max(c.r, max(c.g, c.b)));
            float e = saturate((l - thr) / max(1.05 - thr, 0.05));
            float3 b = c * e * e;
            // dev.248 (CarBurst): the game's headlights are not burnt out (~0.6 of white, a sun glint 1): over the
            // threshold a car's part counts as a hot light: its own hue at a fixed strong brightness
            if (St3.y > 1.5) b = c / max(max(c.r, max(c.g, c.b)), 1e-3) * smoothstep(thr, thr + 0.2, l) * 4;
            sum += b; mx = max(mx, b);
        }
    }
    float3 b = sum / (bs * bs) * 0.5 + mx * 0.5;
    // only light brighter than round it (a lamp, a glint, a lit window at night; not the bright sky by day)
    float2 uv = (base + 0.5 * bs) * Gr3.zw;
    float3 bg = ToLin(tText.SampleLevel(sText, uv, 5).rgb) * ex;
    float l = 0.5 * (Lum(mx) + max(mx.r, max(mx.g, mx.b))) + 1e-4, lb = 0.5 * (Lum(bg) + max(bg.r, max(bg.g, bg.b)));
    lb = lb == lb ? lb : l;
    float k = saturate((l - lb * 0.85) / (l * 0.5));
    b *= St3.y > 1.5 ? 1 : k * k;   // (dev.248: the burst: its discs and the threshold pick the lights)
    [branch] if (St3.y > 1.5) {   // dev.249: the burst: only inside the headlights' discs (by their facing)
        float w = 0, ring = 0;
        float asp = Gr3.w / Gr3.z;   // (width / height)
        [loop] for (int h = 0; h < (int)St3.z; ++h) {
            float2 dd = (uv - StHl[h].xy) * float2(asp, 1) / StHl[h].z;
            float r = length(dd);
            w = max(w, StHl[h].w * (1 - smoothstep(0.6, 1.0, r)));
            ring = max(ring, 1 - saturate(abs(r - 1) * 12));
        }
        b *= w;
        if (St3.w > 0.5) b += float3(0, 0.6, 1) * ring * 0.5;   // (CarBurstDebug: the discs drawn)
    }
    else b *= tCarMask.SampleLevel(sPoint, uv, 0) != 0 ? St2.y : (St3.y > 0.5 ? 0 : 1);   // (the cars' glints: StarCar; dev.246: CarBurst the cars only)
    return float4(b, 0);   // (dev.244: a = the light's brightness x how far it has come along the ray: none yet)
}
// 2.2.0-dev.244: the rainbow along the whole ray (the user, dev.243: only violet and green): each pass carries, in alpha,
// the light's brightness x how far (signed, texels) it has come along the ray (summed up over the passes as the taps'
// offsets add up); the last pass, at each tap, its distance from its source = alpha / brightness + this tap's offset;
// coloured by it: the spectrum, blue near, red far, repeating (a grating's orders), the core white
float3 StarSpectrum(float t)
{
    float h = frac(t / 0.42 + 0.02);                        // (each order ~0.42 of the ray's length)
    h -= 0.5 * sin(6.2831853 * h) / 6.2831853;               // (dev.250: the green middle passed faster, the ends slower)
    float3 sp = saturate(abs(frac(0.72 * (1 - h) + float3(0, 0.6667, 0.3333)) * 6 - 3) - 1);   // (violet/blue .. red)
    return sp * float3(2.40, 1.79, 2.24);                    // (dev.250: each channel's mean 1: the ray white on the whole, was green x1.9)
}
Texture2D<float4> tStarBright : register(t2);   // (dev.244: the bright light, with its smaller levels: the glow)
float4 PS_StarStreak(VSOut i) : SV_Target
{
    // 2.2.0-dev.263 (the user: the filter too costly): nothing bright within this pass's reach (its taps and the passes
    // before: 4 x step - 1 texels) -> nothing here. The bright light's level whose texel is twice that, one bilinear tap
    // (it covers +- half a texel round the pixel); only while that level is fine enough (<= 7: its average of a faint
    // glint still above 0 in half floats)
    float reach = 4 * St1.z - 1;
    float lv = ceil(log2(max(2 * reach, 1)));
    [branch] if (lv <= 7 && !any(tStarBright.SampleLevel(sText, i.uv, lv).rgb > 0)) return 0;
    float3 acc = 0;
    float accA = 0, wsum = 0;
    [unroll] for (int k = -3; k <= 3; ++k) {
        float w = pow(St0.z, abs(k));
        float4 c = tStar.SampleLevel(sText, i.uv + St0.xy * k, 0);
        float L = Lum(c.rgb);
        float off = k * St1.z;                               // (this tap's own offset, texels)
        float3 col = c.rgb;
        [branch] if (St1.y > 0.5 && L > 0) {   // (dev.263: the spectrum only where there is light)
            float d = abs(c.a / max(L, 1e-4) + off) * St1.w;  // (its distance from its light, of the ray's length)
            col *= lerp(1, StarSpectrum(d), St1.x * smoothstep(0.03, 0.16, d));
        }
        acc += col * w;
        accA += (c.a + L * off) * w;
        wsum += w;
    }
    return float4(acc / wsum * (St1.y > 0.5 ? St0.w : 1), accA / wsum);
}
// 2.2.0-dev.263: the smeared lens's width (was in each streak's last pass, 7 x 5 taps): the bright light blurred along
// St0.xy (x, then y), the old weights (0.4, 0.22 at +-1, 0.08 at +-2 widths)
float4 PS_StarWiden(VSOut i) : SV_Target
{
    float2 d = St0.xy;
    return tStar.SampleLevel(sText, i.uv, 0) * 0.4 + (tStar.SampleLevel(sText, i.uv + d, 0) + tStar.SampleLevel(sText, i.uv - d, 0)) * 0.22
         + (tStar.SampleLevel(sText, i.uv + d * 2, 0) + tStar.SampleLevel(sText, i.uv - d * 2, 0)) * 0.08;
}
// 2.2.0-dev.247 (StarWhere 2): the map lamps' discs cut out of the bright light (centre and radius in NDC each)
cbuffer StarMaskCB : register(b2) { float4 StmP[512]; };
VSOut VS_StarMask(uint id : SV_VertexID, uint inst : SV_InstanceID)
{
    VSOut o;
    float4 q = StmP[inst];
    float2 c = float2(id & 1, id >> 1) * 2 - 1;
    o.pos = float4(q.xy + c * q.zw, 0, 1);
    o.uv = c;
    return o;
}
float4 PS_StarMask(VSOut i) : SV_Target
{
    if (dot(i.uv, i.uv) > 1) discard;
    return 0;
}
float4 PS_StarAdd(VSOut i) : SV_Target
{
    float3 s = tStar.SampleLevel(sText, i.uv, 0).rgb;
    float3 o = s;   // (dev.245: each run's strength in its last pass)
    // dev.244 (StarGlow): a soft glow round the glints, as the filter's glass scatters a little: the bright light's
    // smaller levels (each twice as wide) added, the wider the fainter
    [branch] if (Gr9.w > 0) {
        float3 g = 0;
        [unroll] for (int m = 1; m <= 5; ++m) g += tStarBright.SampleLevel(sText, i.uv, m).rgb * (1.4 / (m + 1));
        o += g * Gr9.w * 0.6;
    }
    return float4(o, 0);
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
Texture2D<float4> tRainBg : register(t80);   // the scene, last frame (mips): the light round a drop (2.2.0-dev.92: the glass's drops too)
float4 RfClip(float3 world, out float dist);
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
    float2 bestO = 0, bestC = 0;
    // 2.2.0-dev.91 (CarGlassFog): the glass milky with the fine wet over it (the film), clear where a drop ran (its old
    // track) or sits (below: the drop over it); blown clear a little at speed
    float2 trl = tDropTrail.SampleLevel(sLin, tc / float2(2000, 2250), 0);
    float blownF = pl == 0 ? P28.y : pl <= 2 ? P28.z : P28.w;
    // (2.2.0-dev.92: it mists over faster than the paint's film and holds: a run clears most of its path, an old track
    // only a little; the light round it in it too: lamps, headlights)
    float fogA = saturate(P40.w * saturate(P40.y * 2.5) * 0.22 * (1 - 0.7 * saturate(trl.x * 2) - 0.25 * saturate(trl.y * 1.5)) * (1 - 0.6 * blownF));
    float3 fogC = (PanoSky(float3(0, 1, 0), 0.3) * 0.22 + PanoSky(n, 0.3) * 0.18 + SunLc() * 0.04 * P2.y * saturate(dot(n, -SunLd())) +
                   tRainBg.SampleLevel(sLin, uv, 4).rgb * 0.3) * fogA;
    [unroll] for (int k = 0; k < 8; ++k) {   // (2.2.0-dev.284: the atlas' nearest two per texel)
        uint2 id2 = tDropAtlas.Load(int3(clamp(b0 + int2(k & 1, (k >> 1) & 1), int2(0, 0), int2(1999, 2249)), 0));
        uint id = k < 4 ? id2.x : id2.y;
        if (id == 0) continue;
        uint idx = id - 1;
        int3 sq = int3(idx % 128, idx / 128, 0);
        float4 S = tDropS.Load(sq), Vd = tDropV.Load(sq);
        if (S.z <= 0 || abs(S.w - pl) > 0.5) continue;
        float sp = length(Vd.xy);
        float2 tl = Vd.zw - S.xy; tl = dot(tl, tl) > 0.0009 ? 0 : tl;   // (2.2.0-dev.306: to the tail's end, a rope dragged behind it)   // (carrain.inc's runlet)
        float t = saturate(dot(pp - S.xy, tl) / max(dot(tl, tl), 1e-12));
        float rr = DropFarR(S.z, pxs) * lerp(1, 0.3, saturate(t * length(tl) / max(S.z, 1e-4) / 2.4));   // (2.2.0-dev.305: a round head, a thin trail behind it from ~1 r)
        float2 o = DropMetric((pp - S.xy - tl * t) / rr);   // (2.2.0-dev.302: round on the surface)
        float fwk = pxs / rr, Rk = sqrt(1 + 0.25 * fwk * fwk);
        if (length(o) / Rk < bestD) { bestD = length(o) / Rk; bestO = o; bestR = rr; bestF = saturate((S.w - pl) * 40); bestC = S.xy; }
    }
    // 2.2.0-dev.283 (CarRivulets): a rivulet where no drop is (its edge's slope ~50 deg: caK)
    float caK = 0.985, xRv = 0, sRv = 0, hwRv = 1;
    float2 dRv = 0;
    float cRv = bestD >= 1 ? RivuletAt(pl, pp, pxs, xRv, dRv, sRv, hwRv) : 0;
    if (bestD >= 1 && cRv <= 0.001) { if (fogA < 0.002) discard; return float4(fogC, fogA); }   // (dev.91: the fog alone)
    float fw = pxs / bestR, Rs = sqrt(1 + 0.25 * fw * fw);
    float cov = saturate(saturate((1 - bestD) * Rs / (0.5 * fw + 0.08)) / DropSpread(Rs) * bestF * P33.w), x = min(bestD * Rs, 0.999), s = saturate(1.6 - fw);
    float2 dir2 = bestO / max(length(bestO), 1e-4);
    if (bestD >= 1) { cov = saturate(cRv * P33.w); x = xRv; s = sRv; dir2 = dRv; caK = 0.6; }   // (2.2.0-dev.287: 0.6, was 0.78)
    float rivK = bestD >= 1 ? 1 : 0;
    float3 Uw = pl == 1 || pl == 2 ? az : ax, Vw = pl == 0 ? az : ay;
    float st = x * caK, tilt = min(st / sqrt(1 - st * st), 5.0);
    float3 nd = normalize(n + (Uw * dir2.x + Vw * dir2.y) * tilt);
    float ndv = saturate(dot(nd, toC));
    float fr = 0.02 + 0.98 * pow(1 - ndv, 5);
    float3 rv = reflect(-toC, nd);
    float3 env = lerp(PanoSky(float3(rv.x, 0.02, rv.z), 0.5) * 0.15, PanoSky(rv, 0.97), saturate(rv.y * 4 + 0.5));
    // 2.2.0-dev.92: what is round it (the last frame's scene: lamps, headlights, lit signs; with the sky alone the drops
    // were unseen at night): along the mirrored way where that is on screen, else the light round it, blurred
    float3 lround = tRainBg.SampleLevel(sLin, uv, 5).rgb;
    {
        float dS;
        float4 cp = RfClip(world + rv * 60, dS);
        float3 scn = lround * 0.5;
        if (cp.w > 0.01) {
            float2 su = float2(cp.x / cp.w * 0.5 + 0.5, 0.5 - cp.y / cp.w * 0.5);
            if (all(su > 0.002) && all(su < 0.998)) scn = max(scn, tRainBg.SampleLevel(sLin, su, 2).rgb);
        }
        env = max(env, scn);
    }
    float3 Ld = SunLd(), Lc = SunLc();
    Lc *= CloudShadow(world, -Ld, sWrap) * lerp(1, SK12.x, SunDeck());   // (2.2.0-dev.290: through our clouds, the deck: a glint on every drop under an overcast sky)
    float3 hv = normalize(toC - Ld);
    float fwG = bestD < 1 ? fw : pxs / hwRv;   // (2.2.0-dev.284: the glint a pixel-wide sparkle: as PS_Sun)
    float dth = caK * fwG / sqrt(max(1 - st * st, 0.05)), aS = 0.0008 + 0.25 * dth * dth;
    float ndh = saturate(dot(nd, hv)), dg = ndh * ndh * (aS - 1) + 1;
    float fs = 0.02 + 0.98 * pow(1 - saturate(dot(hv, toC)), 5);
    float3 sunS = Lc * min(aS * aS / 0.0008 / (3.14159 * dg * dg) * fs / (4 * max(ndv, 0.1)), 16) * saturate(dot(nd, -Ld)) * P2.y * P48.x;   // (2.2.0-dev.307: CarDropsSunGlint) (2.2.0-dev.287: 16, was 40)
    float3 hz = normalize(toC + float3(0, 1, 0));
    float nz = saturate(dot(nd, hz)), dz = nz * nz * (0.06 - 1) + 1;
    float3 skyS = PanoSky(float3(0, 1, 0), 0.6) * min(0.06 / (3.14159 * dz * dz), 5) * fr * 0.4;   // (2.2.0-dev.289: 0.4, was 0.6)
    float edge = smoothstep(0.55, 0.95, x);
    float3 eC = env * fr + sunS + skyS;
    float eA = (0.12 + 0.6 * edge) * (1 - fr);
    // its average (the pixel bigger than it): ~10% of the sky mirrored, the sun's glint spread over it, darker through it
    float fA = 0.02 + 0.98 * pow(1 - saturate(dot(hv, toC)), 5);
    float spk = rivK > 0.5 ? 0 : WetHash(floor(bestC / 0.0004) + pl * 17.3) < 0.125 ? 1 : 0.04;   // (2.2.0-dev.287: as PS_Sun)
    // (2.2.0-dev.289, the user: on the glass the drops lit up under an overcast sky: a drop under a pixel 5 % of the sky at
    // any angle (was 8 .. 28 %: its cap's normals spread, a grazing view does not raise it), 4 % of the light round it (was 12)
    float3 aC = PanoSky(reflect(-toC, n), 0.6) * 0.05 * (1 - 0.75 * rivK) + Lc * min(1 / (3.14159 * 0.0008) * fA / 4, 12) * spk * pow(saturate(1.5 / max(fwG, 0.01)), 2) * P2.y * P48.w * step(sqrt(1 - caK * caK), dot(hv, n)) * saturate(dot(n, -Ld) * 3 + 0.5) + lround * 0.04;
    return float4(lerp(aC, eC, s) * cov + fogC * (1 - cov), cov * lerp(lerp(0.25, 0.1, rivK), eA, s) + fogA * (1 - cov));   // (dev.91: the drop over the fog)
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
    // 2.2.0-dev.364 (the user: driving, the splashes ride along): placed in the world, not round the camera: each one's
    // spot in a tile (16 m for half of them: more near; 50 m for the rest), the tile's copy nearest the camera; was
    // cam + an offset, so for its 0.14 s it moved with the camera (4 m at 100 km/h)
    float T = (inst & 1) ? 50.0 : 16.0;
    float2 loc = float2(RfRnd(seed, 1), RfRnd(seed, 2)) * T;
    float3 p = float3(loc.x + T * round((cam.x - loc.x) / T), 0, loc.y + T * round((cam.z - loc.y) / T));
    float rad = length(p.xz - cam.xz);
    if (rad < 0.6 || rad > 25) return o;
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
cbuffer SeasonCB : register(b4) { float4 SN0, SN1, SN2, SN3, SN4, SN5; float4 SK[80]; float4 SDr[25]; float4 SN6, SN7, SN8, SN9, SN10; };   // (SN9, 2.2.0-dev.376: the snow map's corner x, z, 1 / extent, made; SN10 dev.377: the far one's)
// SN8 (2.2.0-dev.200, spring: Season 3): x on, y the blossom's colours (0 pink, 1 white, 2 mixed), z flowers on the lawns.
// In spring SN0.y = the blossom, SN0.z = the share of the trees in bloom, SN0.w = the lawns' fresh green, SN1.x = petals
// on the ground, SN2.z = petals in the air (season.inc fills them from the spring's settings)
bool SnSpring() { return SN8.x > 0.5; }
float SnCellSz() { return SnSpring() ? 0.085 : 0.16; }   // (a petal's cell: smaller than a leaf's)
// the blossom's colours (linear albedo) by h, v (0..1)
float3 SpPetalCol(float h, float v)
{
    int m = (int)(SN8.y + 0.5);
    float3 pink = float3(0.90, 0.52, 0.64), white = float3(0.88, 0.86, 0.84), deep = float3(0.80, 0.28, 0.50);
    float3 c = m == 0 ? lerp(pink, deep, h * 0.55) : m == 1 ? lerp(white, pink, h * 0.25)
             : (h < 0.45 ? lerp(white, pink, h / 0.45) : lerp(pink, deep, (h - 0.45) / 0.55));
    return c * (0.85 + 0.2 * v);
}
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
    if (SnSpring()) w = len * (0.62 + 0.15 * h3) * pow(saturate(1 - u * u), 0.5);   // (dev.200: a petal: round)
    float e = max(abs(l.y) - w, abs(u) - 1);
    cov = saturate(0.5 - e / max(fw, 1e-4));
    tl = -pr * clamp(l.y / max(w, 1e-3), -1, 1) * 0.45 + (float2(h2, h3) - 0.5) * 0.4;
    if (SnSpring()) {   // (a petal: no midrib; a few days down: some paler, browning at the edge)
        float3 pc = SpPetalCol(frac(h1 * 3.7 + h2), h3);
        pc = lerp(pc, float3(0.62, 0.48, 0.42), h3 > 0.82 ? 0.45 : 0);
        return pc * (0.9 + 0.1 * saturate(1 - abs(u)));
    }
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
// 2.2.0-dev.376 (snowmesh.inc): the snow map, a: x road, y lawn, z weight (0 never seen), w the albedo's alpha
Texture2D<float4> tMshA : register(t49);
Texture2D<float4> tMshAF : register(t50);   // (dev.377: the far one: 1 m texels)
// PS_Season: the snow map at a world place (SN9: its corner, 1 / extent, made; SN10 the far one's; dev.377: the
// smoothed maps)
float4 MshMapAt(float2 xz)
{
    float4 m = 0;
    float2 uv = (xz - SN9.xy) * SN9.z, uf = (xz - SN10.xy) * SN10.z;
    if (SN9.w > 0.5 && all(uv > 0) && all(uv < 1)) m = tMshA.Load(int3(uv * 512, 0));
    if (m.z <= 0 && SN10.w > 0.5 && all(uf > 0) && all(uf < 1)) m = tMshAF.Load(int3(uf * 512, 0));
    return m;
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
    // 2.2.0-dev.200: spring: trees in bloom (pink, white, deep pink clusters over the crown; the share of the trees by
    // SN0.z), the rest a fresh light green
    if (leaf > 0.5 && SN0.y > 0 && SnSpring()) {
        float nT = WetNoise(world.xz / 6.0 + 3.1), nB = WetNoise(world.xz / 7.0 + 5.3);
        float nL = WetNoise(world.xz / 0.9 + world.y * 0.71 + 11.7), nC = WetNoise(world.xz / 0.33 + world.y * 1.3 + 2.1);
        float bloomTree = smoothstep(0.03, -0.03, nB - SN0.z);
        float cover = saturate(0.62 + 0.9 * (nC * 0.7 + nL * 0.3 - 0.5));   // (its clusters: green between them)
        float3 tc = SpPetalCol(frac(nT * 3.1 + nL * 0.2), nC);
        float3 rc = tc * clamp(Lum(alb) / max(Lum(tc), 1e-3) * 2.6, 0.3, 1.0);   // (the game's light and dark in the crown kept, brighter)
        float3 fg = float3(0.30, 0.56, 0.07) * (0.85 + 0.3 * nL);
        float3 gc = min(fg * (Lum(alb) / max(Lum(fg), 1e-3)) * 1.35, fg * 1.1);
        alb = lerp(alb, lerp(gc, rc, bloomTree * cover), green * saturate(SN0.y));
        if (SN6.x > 0.5) alb = SnCanopy(world.xz, 0).x > 0.01 ? float3(0, 0.5, 0) : float3(0.6, 0, 0.6);
    } else if (leaf > 0.5 && SN0.y > 0) {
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
    // 2.2.0-dev.376: our snow's mesh here (snowmesh.inc: the grass mask's x = 2): the ground's road and lawn under it
    // from the snow map (its own albedo is the snow's)
    bool mshPx = gm.x > 1.5 && abs(z - gm.y) <= max(1e-6, abs(z) * 2e-5);
    float4 mshM = mshPx ? MshMapAt(world.xz) : 0;
    if (mshPx) { lawn = 0; lawnK = mshM.y; }
    if (lawnK > 0 && leaf < 0.5 && SnSpring()) {
        // 2.2.0-dev.200: spring: the lawns a lush green; flowers in patches: dandelions, daisies (a yellow eye), crocuses
        float n = WetNoise(world.xz / 4.0 + 7.7) * 0.7 + WetNoise(world.xz / 1.1 + 2.3) * 0.3;
        float3 lush = float3(0.10, 0.30, 0.035) * (0.8 + 0.45 * n);
        alb = lerp(alb, min(lush * (Lum(alb) / max(Lum(lush), 1e-3)) * 1.25, lush * 1.4), lawnK * saturate(SN0.w));
        [branch] if (SN8.z > 0) {
            float patch = smoothstep(0.35, 0.75, WetNoise(world.xz / 5.0 + 31.7) * 0.75 + WetNoise(world.xz / 1.4 + 8.1) * 0.25);
            float Df = SN8.z * patch * 0.55 * lawnK;
            const float fc = 0.11;
            float fwf = fp / fc;
            float det = 1 - smoothstep(0.15, 0.5, fwf);
            float3 fsum = 0; float fcv = 0;
            [branch] if (det > 0 && Df > 0) {
                [unroll] for (int fl = 0; fl < 2; ++fl) {
                    float2 q = fl ? float2(dot(world.xz, float2(0.8, 0.6)), dot(world.xz, float2(-0.6, 0.8))) / (fc * 1.3) + 0.41 : world.xz / fc;
                    float2 c = floor(q), f = frac(q) - 0.5;
                    float4 h = SnCellHash(c + fl * 977);
                    if (h.x >= Df * (fl ? 0.6 : 1)) continue;
                    float2 o2 = f - (h.yz - 0.5) * 0.5;
                    float r = 0.16 + 0.12 * h.w;
                    float dd2 = length(o2);
                    float cv = saturate(0.5 - (dd2 - r) / max(fwf * (fl ? 1 / 1.3 : 1), 1e-4));
                    float3 col = h.y < 0.5 ? float3(0.85, 0.62, 0.04)                                  // a dandelion
                               : h.y < 0.85 ? (dd2 < r * 0.35 ? float3(0.85, 0.62, 0.05) : float3(0.90, 0.90, 0.86))   // a daisy
                               : float3(0.42, 0.18, 0.68);                                            // a crocus
                    fsum = lerp(fsum, col, cv); fcv = max(fcv, cv);
                }
            }
            float3 avgF = float3(0.85, 0.75, 0.40);
            alb = lerp(alb, fsum, fcv * det);
            alb = lerp(alb, avgF, Df * 0.12 * (1 - det));
        }
    } else if (lawnK > 0 && SN0.w > 0 && leaf < 0.5) {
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
    if (mshPx) road = mshM.x;   // (dev.376)
    if (SN1.x > 0 && up > 0 && leaf < 0.5 && car < 0.5 && dist < SN6.y && !underW) {   // (dev.22g: the range a setting, was 150 m)
        // (dev.22d: the trees' heap on any surface, SnFallenD)
        float near = SnNearTrees(world.xz);
        float D0 = SnFallenD(world.xz, near, road) * (1 + 0.6 * lawn) * up * (1 - car);
        D0 = saturate(D0 * 0.8) * saturate((SN6.y - dist) / (SN6.y * 0.2));   // (thinning out over the range's last fifth)
        float D = D0 * SnBack(world.xz);   // (swept up by the car: back slowly)
        float cell = SnCellSz();   // (dev.200: petals smaller)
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
        float3 avg = lerp(alb, SnSpring() ? SpPetalCol(0.4, 0.5) * 0.9 : float3(0.40, 0.22, 0.07), ka);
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
        { float3 sn = normalize(gn); gRainUpN = sn.y < 0 ? -sn : sn; }   // (dev.215)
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
            if (mshPx) S = 1;   // (dev.376: the mesh is the snow)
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
            if (!mshPx) o.gl = o.gl * (1 - S) + float4(nU * 0.5 + 0.5, 1) * S;   // (dev.376: the mesh keeps its own normal)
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
    float cell = SnCellSz();   // (dev.200)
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
    if (SnSpring()) { col = SpPetalCol(frac(h1 * 3.7 + h2), h3); wr = 1.35; }   // (dev.200: a petal)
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
            // 2.2.0-dev.9: the camera far from the player's car (the free camera, a zoomed-in shot of it): every other
            // flake round the car instead (the user: no snow round the car in the photos)
            float3 ctr = cam;
            if ((inst & 1) && SN4.y > 0.5 && length(SK[0].xz - cam.xz) > 14) ctr = float3(SK[0].x, SK[0].y + 1.5, SK[0].z);
            float2 los = ctr.xz - 18;
            float2 q0 = float2(RfRnd(seed, 1), RfRnd(seed, 2)) * 36;
            q0 = los + (q0 - los) - 36 * floor((q0 - los) / 36);
            age = us * Ts;
            float2 xs = q0 + (SnDrift(t) - SnDrift(t - age)) * lerp(0.8, 1.2, RfRnd(seed, 3))
                      + float2(sin(age * 0.9 + RfRnd(seed, 4) * 6.2832), cos(age * 0.7 + RfRnd(seed, 5) * 6.2832)) * 0.2;
            p = float3(xs.x, ctr.y + 10 - vs * age, xs.y);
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
        bool spr = SnSpring();
        if (RfRnd(inst, 21) >= SN2.z * (spr ? 0.6 : 0.25)) return r;   // (dev.23: twice the slots: a quarter; dev.200: petals: more)
        float vf = spr ? lerp(0.3, 0.75, RfRnd(inst, 22)) : lerp(0.7, 1.5, RfRnd(inst, 22));   // (petals: slower)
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
        if (spr) {   // (dev.200: a petal: fluttering to the sides as it falls)
            col = SpPetalCol(RfRnd(seed, 11), RfRnd(seed, 12));
            hl = lerp(0.009, 0.015, RfRnd(seed, 19)); wr = 1.35;
            float fq = lerp(1.5, 3.0, RfRnd(seed, 24));
            p.xz += float2(sin(age * fq + RfRnd(seed, 25) * 6.2832), cos(age * fq * 0.8 + RfRnd(seed, 26) * 6.2832)) * 0.25 * saturate(age);
        }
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
        if (SnSpring()) { hl = lerp(0.011, 0.017, RfRnd(seed, 9)); col = SpPetalCol(RfRnd(seed, 11), RfRnd(seed, 12)); wr = 1.35; }   // (dev.200)
    }
    // its turning: round the up axis (slowly), round its length: swinging, tumbling over (some), or a slow rock
    float yaw = (yaw0 > -0.5 ? yaw0 : RfRnd(seed, 13) * 6.2832) + lerp(-0.8, 0.8, RfRnd(seed, 14)) * age * (kind == 1 ? 2.5 : kind == 0 ? 0.5 : 1);
    float rk = RfRnd(seed, 15);
    float roll = rk < (kind == 0 ? (SnSpring() ? 0.6 : 0.2) : 0.55) ? (kind == 0 ? lerp(1.5, 3.5, RfRnd(seed, 16)) : lerp(2.5, 6.0, RfRnd(seed, 16))) * age * (kind == 1 ? saturate(age * 3) : 1)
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
    r.b = float4(col, SnSpring() ? 0.25 : 0);   // (w: dev.200 0.25 a petal)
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
// 2.2.0-dev.85: a leaf (or a flake) at night under the lamps: drawn after the air, it hid the lamps' glow in front of
// it and had no lamp light (black blots in the lamps' halos). Its lamp light: the surface behind's (t35) over a road's
// albedo (the leaves are mostly near the ground); the glow in front: the pixel's (t41) x its share of the way
float3 LeafLamps(LeafV i, float3 alb, out float3 glowF)
{
    glowF = 0;
    if (P10.y <= 0.5) return 0;
    float2 uv = i.pos.xy / Size.xy;
    float sd = max(RfSceneDist(i.pos.xy), 0.1);
    glowF = GlowAt(uv, sd) * saturate(i.a.w / sd);
    return alb * min(LampLightAt(uv, sd) / 0.25, 64);
}
float4 PS_Leaf(LeafV i) : SV_Target0
{
    float2 q = i.a.xy;
    float3 glowF;
    if (i.b.w > 0.5) {   // dev.23: a snowflake: a soft round dot, lit by the sky and the sun (its shadow)
        float cs = saturate((1 - dot(q, q)) * 2) * i.a.z * saturate((RfSceneDist(i.pos.xy) - i.a.w) / 0.1);
        if (cs < 0.01) discard;
        float3 Lds = SunLd(), Lcs = SunLc();
        float tops;
        bool topK = RfTop(i.w.xz, tops);
        if (topK && i.w.y < tops - 0.3) discard;   // 2.2.0-dev.375: none under a roof or a bridge (was only darker there)
        float shs = (topK ? 1.0 : 0.7) * LeafSunVis(i.w);
        float3 Ls = PanoSky(float3(0, 1, 0), 0.2) * P2.x + Lcs * P2.y * 0.5 * shs * 0.318310;
        float3 lmp = LeafLamps(i, i.b.rgb, glowF);
        return float4((i.b.rgb * Ls + lmp + glowF) * cs, cs);
    }
    float e = abs(q.y) - 0.95 * pow(saturate(1 - q.x * q.x), 0.7);   // its outline: pointed at both ends
    bool petal = i.b.w > 0.1;
    if (petal) e = max(length(float2(q.x * 0.97, q.y)) - 0.97, q.x > 0.72 ? 0.10 - abs(q.y) : -1);   // (dev.200: a petal: round, a notch at its tip)
    float cov = saturate(0.5 - e / max(fwidth(q.y) * 1.5, 1e-3)) * i.a.z;
    cov *= saturate((RfSceneDist(i.pos.xy) - i.a.w) / 0.15);         // behind the scene: hidden
    if (cov < 0.01) discard;
    float3 n = normalize(i.c.xyz + 1e-6);
    float3 Ld = SunLd(), Lc = SunLc();
    float top;
    float sh = (RfTop(i.w.xz, top) ? (i.w.y < top - 0.4 ? 0.35 : 1.0) : 0.7) * LeafSunVis(i.w);
    float3 amb = PanoSky(float3(0, 1, 0), 0.2) * 0.8 + PanoSky(float3(-Ld.x, 0.2, -Ld.z), 0.2) * 0.2;
    float3 L = amb * P2.x + Lc * P2.y * (0.3 + 0.7 * abs(dot(n, -Ld))) * sh * 0.318310;
    float3 c = (i.b.rgb * L + LeafLamps(i, i.b.rgb, glowF)) * (petal ? 1 : 1 - 0.18 * saturate(1 - abs(q.y) / 0.1));   // (a darker midrib)
    return float4((c + glowF) * cov, cov);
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

// ---------------------------------------------------------------- 2.2.0-dev.347: the lightning's bolt (lightning.inc)
// A strand's segment (an instance) as a ribbon facing the eye, BoH.w pixels each way (the glow), a hot core BoH.z wide;
// hidden behind the scene. Added to the scene before the game's post: its bloom makes it glow.
cbuffer BoltCB : register(b9)  { float4 BoH; float4 BoP[384]; }   /* (dev.348: 384: lightning.inc kBoMax) */   // BoH: brightness now, points, core / glow half-widths (px); a point: world, w brightness (0: a break)
struct BoltV { float4 pos : SV_Position; float4 a : TEXCOORD0; };
BoltV VS_Bolt(uint vid : SV_VertexID, uint inst : SV_InstanceID)
{
    BoltV o;
    o.pos = float4(0, 0, -1, 1); o.a = 0;
    int i = (int)inst;
    if (i >= (int)BoH.y - 1) return o;
    float4 p0 = BoP[i], p1 = BoP[i + 1];
    if (p0.w <= 0 || p1.w <= 0) return o;
    bool head = (vid & 1) == 0;
    float d0, d1;
    float4 c0 = RfClip(p0.xyz, d0), c1 = RfClip(p1.xyz, d1);
    if (c0.w < 1 || c1.w < 1) return o;
    float2 sd = (c1.xy / c1.w - c0.xy / c0.w) * Size.xy;
    float l = length(sd);
    float2 dir = l > 1e-4 ? sd / l : float2(0, 1);
    float2 nr = float2(-dir.y, dir.x);
    float s = (vid & 2) ? 1 : -1;
    float4 c = head ? c0 : c1;
    float2 px = nr * s * BoH.w + dir * (head ? -0.5 : 0.5) * BoH.w;   // (the ends past the points: no gaps at the joints)
    o.pos = c + float4(px / (Size.xy * 0.5) * c.w, 0, 0);
    o.a = float4(s, head ? p0.w : p1.w, head ? d0 : d1, 0);
    return o;
}
float4 PS_Bolt(BoltV i) : SV_Target0
{
    float x = abs(i.a.x) * BoH.w;   // (pixels from its middle)
    float hide = saturate((RfSceneDist(i.pos.xy) - i.a.z) / 60);   // behind the scene: hidden
    if (hide <= 0) discard;
    float core = saturate(1 - x / max(BoH.z, 0.5));
    float glow = exp(-x * x / (BoH.w * BoH.w) * 5);
    return float4(float3(0.85, 0.9, 1.0) * (core * core * 6 + glow * 0.5) * BoH.x * i.a.y * hide, 0);
}

// ---------------------------------------------------------------- dev.54: tyre smoke (smoke.inc)
// A puff: a quad facing the eye (its radius each way); its density a noise of its own (seed, age), a ball's light from our
// sun, the sky and the scene round it; soft against the scene behind it and near the eye.
Texture2D<float4> tSpray : register(t19);   // 2.2.0-dev.204 (smoke.inc): our spray's texture (R the mist, G the drops; 2 x 2 cells); t19 is tDiffuse's elsewhere
cbuffer SmokeCB : register(b10) { float4 SmH; float4 SmP[4000]; }   // SmH: puffs, brightness, (dev.202) the spray's brightness, time; a puff: (place, radius), (alpha, seed, age / life, pixel size (+ 10: spray))
struct SmokeV { float4 pos : SV_Position; float4 a : TEXCOORD0; float4 b : TEXCOORD1; float3 r : TEXCOORD2; float3 u : TEXCOORD3; float3 e : TEXCOORD4; float3 w : TEXCOORD5; float k : TEXCOORD6; float sp : TEXCOORD7; };
// 2.2.0-dev.207: a lawn under this place (the lawns' map from above, as SoftGroundW, its height not asked)
float LawnAt(float2 xz)
{
    float4 at = tGrassMapAt.Load(0);
    if (at.w < 0.5) return 0;
    float2 uv = (xz - at.xy) * at.z;
    if (any(uv < 0.02) || any(uv > 0.98)) return 0;
    uint w, h, lv;
    tGrassMap.GetDimensions(0, w, h, lv);
    float2 t = uv * float2(w, h) - 0.5, f = t - floor(t);
    int2 b = int2(floor(t));
    float4 a = lerp(lerp(tGrassMap.Load(int3(b, 0)), tGrassMap.Load(int3(b + int2(1, 0), 0)), f.x),
                    lerp(tGrassMap.Load(int3(b + int2(0, 1), 0)), tGrassMap.Load(int3(b + int2(1, 1), 0)), f.x), f.y);
    return a.y > 0.05 ? smoothstep(0.4, 0.75, a.z / max(a.y, 1e-5)) : 0;
}
SmokeV VS_Smoke(uint vid : SV_VertexID, uint inst : SV_InstanceID)
{
    SmokeV o;
    o.pos = float4(0, 0, -1, 1); o.a = 0; o.b = 0; o.r = 0; o.u = 0; o.e = 0; o.w = 0; o.k = 1; o.sp = 0;
    if (inst >= (uint)SmH.x) return o;
    float4 P = SmP[inst * 2], Q = SmP[inst * 2 + 1];
    float kind = floor(Q.w / 10);   // (2.2.0-dev.202: the wheels' spray: 1 the mist; dev.204: 2 the drops)
    float spray = kind > 0.5 ? kind : 0;
    Q.w -= kind * 10;
    if (spray > 0.5) Q.x *= 1 - LawnAt(P.xz);   // (dev.207: none over the lawns: wet grass throws no spray, the user)
    float3 B = tCamNow.Load(int3(1, 0, 0)).xyz, C = tCamNow.Load(int3(2, 0, 0)).xyz;
    float3 cam = tCamNow.Load(int3(3, 0, 0)).xyz;
    float3 R = normalize(B + 1e-9), U = -normalize(C + 1e-9) * (spray > 0.5 ? 0.55 : 0.6);   // (dev.55: flatter than wide: it lies along the ground; dev.202: 0.6 here, the spray 0.8)
    float2 cq = float2((vid & 2) ? 1 : -1, (vid & 1) ? 1 : -1);
    float d0, d;
    if (RfClip(P.xyz, d0).w < 0.3) return o;   // (at or behind the eye: left out)
    float3 wpos = P.xyz + (R * cq.x + U * cq.y) * P.w;
    // (dev.204-207 drew the drops as streaks along their motion; dev.208: round loose drops, no direction (the user))
    float4 c = RfClip(wpos, d);
    if (c.w < 0.05) return o;
    float ang = Q.y * 6.2832 + Q.z * 0.8;   // (its noise turned: puffs unlike; dev.204: the drops' streak not turned)
    float2 nq = float2(cq.x * cos(ang) - cq.y * sin(ang), cq.x * sin(ang) + cq.y * cos(ang));
    o.pos = c;
    o.a = float4(cq, nq);
    o.b = float4(Q.x, Q.y, Q.z, P.w);
    o.r = R * max(d0, 0.01);   // (its length: the eye's distance to the puff's middle)
    o.u = U;
    o.e = normalize(cam - P.xyz);
    o.w = wpos;   // (dev.56: the point in the world)
    o.k = Q.w;   // (dev.57: full-size pixels to one of the target's: 2 at half size)
    o.sp = spray;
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
    bool spray = i.sp > 0.5, drops = i.sp > 1.5;   // (2.2.0-dev.202: the wheels' spray: finer, softer, a mist; dev.204: 2 its drops)
    float3 wp = i.w * (spray ? 1.1 : 0.55) + float3(SmH.w * 0.05, -SmH.w * 0.18, SmH.w * 0.07) * (spray ? 2.5 : 1);
    float nw = SmNoise(wp) * 0.5 + SmNoise(wp * 2.07 + 3.3) * 0.3 + SmNoise(wp * 4.3 + 7.1) * 0.2;
    float3 np = float3(i.a.zw * 1.3 + i.b.y * 37.0, i.b.z * 1.2 + i.b.y * 11.0);
    float n = nw * 0.75 + SmNoise(np) * 0.25;
    float shape = 1 - r2;
    float dens = spray ? saturate(shape * shape * shape * (0.3 + 1.6 * (n - 0.3))) : saturate(shape * shape * (0.2 + 1.8 * (n - 0.3)));
    if (spray) {   // (dev.204: our texture (tSpray, t19): a cell picked by the seed, the mist turned (i.a.zw), the drops along their motion)
        float2 cell = floor(frac(i.b.y * float2(7.13, 3.71)) * 2);
        float2 uv = i.a.zw;   // (dev.208: the drops turned too: no direction)
        uv = (clamp(uv * 0.5 + 0.5, 0.01, 0.99) + cell) * 0.5;
        float4 tx = tSpray.Sample(sWrap, uv);
        dens = drops ? tx.g : tx.r * (0.75 + 0.5 * n);
        shape = 1;
    }
    float a = dens * i.b.x;
    float dist = length(i.r), rad = i.b.w;
    float z = sqrt(shape);
    // soft against the scene behind (its depth at the puff's front surface here), and near the eye
    a *= saturate((RfSceneDist(i.pos.xy * i.k) - (dist - rad * 0.4 * z)) / max(rad * (drops ? 0.3 : spray ? 1.5 : 0.5), 0.05));   // (dev.203: the spray far softer on the road: no flat-bottomed domes)
    a *= drops ? saturate((dist - 1.0) / 2.0) : spray ? saturate((dist - 2.0) / 4.0) : saturate((dist - 0.5) / 1.5);   // (dev.203: the spray thin right at the eye)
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
    if (spray) {   // (dev.202: water: white, a little blue; much light forward (against the sun, the lamps, the headlights behind it))
        float fwdS = pow(saturate(dot(i.e, Ld)), 4) * 1.6;
        float3 sunS = Lc * P2.y * 0.318310 * sh * (wrap * 0.6 + fwdS);
        // (dev.209: lit mostly by the scene round it (this place's light, blurred less: grey under a grey sky, dark at night,
        // the lamps' and headlights' colour); the sky and our sun only a little: it glowed in overcast weather, the user)
        float3 bgL = tRainBg.SampleLevel(sLin, i.pos.xy * i.k / Size.xy, 3).rgb;
        // (dev.211: no light of our sun of their own at all (it stayed full under a storm's clouds: in sunlit places the drops
        // shone beige, in the shade they were right, the user): the scene's own light only (the sun in it where it is), a
        // little sky; the glints toward the light: the scene's brightness that way, not the sun's)
        float glint = 1 + fwdS * 0.35;
        col = SmH.z * float3(0.95, 0.97, 1.0) * (0.9 * bgL + 0.25 * bg + 0.05 * amb);
        if (drops) col = SmH.z * float3(0.95, 0.97, 1.0) * ((1.0 * bgL + 0.3 * bg) * glint + 0.07 * amb);   // (dev.205: 0.6 bg: too white)   // (dev.204: drops: the light round them, glints against the sun)
    }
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

// ---------------------------------------------------------------- 2.2.0: the photo mode (photo.inc)
// DroneCam's free camera is the photo camera; here, on the finished picture (before our grading and the HUD):
// - the motion blur of a camera that follows the car (a "rolling shot"): the car sharp, the world streaked by the car's
//   travel over the shutter (each point's streak: where it is on screen with the camera that much back and on);
// - depth of field: a lens by the view's FOV (its focal length on a 24 mm high frame), its f-number and the focus
//   distance: each pixel's circle of confusion, gathered on a golden-angle spiral (nearer blurred things spread over
//   sharper ones behind them, not the other way round).
cbuffer PhotoCB : register(b3)
{
    float4 Ph0;   // xyz the car's travel over the shutter (m, world), w the longest streak (uv)
    float4 Ph1;   // x focus distance (m), y f-number, z the biggest blur radius (px), w -
    float4 Ph2;   // xy texel (1 / w, 1 / h), z the player's car's matrix on the GPU (t77) this frame, w the car known (Ph3..5)
    float4 Ph3, Ph4, Ph5;   // the player's car (CPU, a few frames old): x axis, z axis, place
    float4 Mb[44];          // 2.2.0-dev.529: the motion blur's (PS_Mb*, mblur.inc; the photo passes leave it out)
};
float PhDist(float2 uv, out float3 rel)
{
    float4 t1 = tCamNow.Load(int3(0, 0, 0)) + tCamNow.Load(int3(1, 0, 0)) * uv.x + tCamNow.Load(int3(2, 0, 0)) * uv.y;
    uint w, h;
    tDepth.GetDimensions(w, h);
    float z = tDepth.Load(int3(min(uint2(saturate(uv) * float2(w, h)), uint2(w - 1, h - 1)), 0)).x;
    float dd = z - t1.w;
    rel = abs(dd) < 1e-9 ? t1.xyz * 1e9 : t1.xyz / dd;
    return length(rel);
}
bool PhCar(out float3 P, out float3 ax, out float3 az)
{
    if (Ph2.z > 0.5) { ax = normalize(tPlayerMat.Load(0).xyz); az = normalize(tPlayerMat.Load(2).xyz); P = tPlayerMat.Load(3).xyz; return true; }
    ax = normalize(Ph3.xyz + 1e-6); az = normalize(Ph4.xyz + 1e-6); P = Ph5.xyz;
    return Ph2.w > 0.5;
}
// the surface's normal at a screen point, from the depth of its neighbours (the shorter side at each axis: edges)
float3 PhNormal(float2 uv, float3 rel)
{
    float3 r0, r1, r2, r3;
    PhDist(uv + float2(Ph2.x, 0), r0); PhDist(uv - float2(Ph2.x, 0), r1);
    PhDist(uv + float2(0, Ph2.y), r2); PhDist(uv - float2(0, Ph2.y), r3);
    float3 dx = length(r0 - rel) < length(rel - r1) ? r0 - rel : rel - r1;
    float3 dy = length(r2 - rel) < length(rel - r3) ? r2 - rel : rel - r3;
    return normalize(cross(dx, dy) + 1e-9);
}
// a point seen at uv (rel: from the camera) on the player's car (its box over the road: the road under and round it is not)
bool PhOnCar(float2 uv, float3 rel)
{
    float3 P, ax, az;
    if (!PhCar(P, ax, az)) return false;
    float3 up = normalize(cross(az, ax));
    if (up.y < 0) up = -up;
    float3 l = tCamNow.Load(int3(3, 0, 0)).xyz + rel - P;
    float ly = dot(l, up), lx = abs(dot(l, ax)), lz = abs(dot(l, az));
    if (lx > 1.15 || lz > 2.7 || ly > 1.8) return false;
    // 2.2.0-dev.7: low down, the road is told from the tyres by its slope: facing up = the road (dev.6's wheel zones down
    // to the road left patches of sharp road round the wheels); the wheels count down to the road, the rest from 6 cm
    bool wheel = lx > 0.5 && lz > 0.85 && lz < 2.0;
    if (ly < (wheel ? -0.08 : 0.06)) return false;
    if (ly < 0.25 && abs(dot(PhNormal(uv, rel), up)) > 0.9) return false;
    return true;
}
float2 PhUv(float3 world, out bool ok)
{
    float d;
    float4 c = RfClip(world, d);
    ok = c.w > 0.05;
    return ok ? float2(c.x / c.w * 0.5 + 0.5, 0.5 - c.y / c.w * 0.5) : float2(0, 0);
}
float4 PS_PhotoBlur(VSOut i) : SV_Target
{
    float2 uv = i.uv;
    float4 src = tText.SampleLevel(sText, uv, 0);
    float3 rel;
    float d = PhDist(uv, rel);
    float3 cam = tCamNow.Load(int3(3, 0, 0)).xyz, w = cam + rel;
    if (d > 1e5 || PhOnCar(uv, rel)) return src;   // (the sky: a camera moving along does not streak it)
    bool okA, okB;
    float2 a = PhUv(w - Ph0.xyz * 0.5, okA), b = PhUv(w + Ph0.xyz * 0.5, okB);
    if (!okA || !okB) return src;
    float2 v = b - a;
    float L = length(v / Ph2.xy);   // pixels
    float Lmax = Ph0.w / Ph2.y;
    if (L > Lmax) { v *= Lmax / L; L = Lmax; }
    if (L < 1) return src;
    int n = (int)clamp(L * 0.5, 4, 32);
    float3 acc = ToLin(src.rgb);
    float ws = 1;
    [loop] for (int k = 0; k < n; ++k) {
        float t = (k + 0.5) / n - 0.5;
        float2 su = uv + v * t;
        if (any(su != saturate(su))) continue;
        float3 sr;
        PhDist(su, sr);
        if (PhOnCar(su, sr)) continue;   // (the car not smeared over the world behind it)
        acc += ToLin(tText.SampleLevel(sText, su, 0).rgb);
        ws += 1;
    }
    return float4(ToDisp(acc / ws), src.a);
}
// the circle of confusion's radius (px) at a distance: coc = f^2 / N x |1/focus - 1/d| on a 24 mm frame, f from the view
float PhCoc(float d, float k)
{
    return min(k * abs(1 / Ph1.x - 1 / max(d, 0.05)), Ph1.z);
}
float4 PS_PhotoDof(VSOut i) : SV_Target
{
    float2 uv = i.uv;
    float4 src = tText.SampleLevel(sText, uv, 0);
    // the view's vertical half angle: between the rays at the top and the bottom of the screen's middle
    float3 ra = normalize((tCamNow.Load(int3(0, 0, 0)) + tCamNow.Load(int3(1, 0, 0)) * 0.5).xyz);
    float3 rb = normalize((tCamNow.Load(int3(0, 0, 0)) + tCamNow.Load(int3(1, 0, 0)) * 0.5 + tCamNow.Load(int3(2, 0, 0))).xyz);
    float cv = clamp(dot(ra, rb), -0.999, 0.9999);
    float t2 = (1 - cv) / (1 + cv);   // tan^2 of half the vertical FOV
    float k = 0.5 * (1 / Ph2.y) * 0.024 / (4 * t2 * Ph1.y);   // radius px per 1/m
    float3 rel;
    float d0 = PhDist(uv, rel);
    float c0 = PhCoc(d0, k);
    float R = c0;
    if (R < 0.5) return src;
    const int N = 48;
    float lod = max(0, log2(R * 2.2 / sqrt((float)N)));
    float3 acc = ToLin(src.rgb);
    float ws = 1;
    [loop] for (int j = 0; j < N; ++j) {
        float r = sqrt((j + 0.5) / N) * R;
        float th = j * 2.39996323;
        float2 su = uv + float2(cos(th), sin(th)) * r * Ph2.xy;
        if (any(su != saturate(su))) continue;
        float ds = PhDist(su, rel);
        float cs = PhCoc(ds, k);
        float wgt = ds < d0 ? saturate(cs - r + 1) : saturate(min(cs, c0) - r + 1);
        acc += ToLin(tText.SampleLevel(sText, su, lod).rgb) * wgt;
        ws += wgt;
    }
    return float4(ToDisp(acc / ws), src.a);
}

// 2.2.0-dev.264 (BakeScan, 591): the surfaces the camera sees, for NewLookBake.exe. The lamps' light baked into the map
// needs the ground: the lamps' shadow maps on disk hold only the game's shadow casters (no roads: a street lamp's face
// down is 94 % empty). A grid of the frame's depth (256 x 128 points, a new offset in its cells each time) as world
// points with their normals, read back by the CPU into NewLook_bake\scan.bin; drawn in the lamp pass (the frame's depth,
// normals and camera record bound), after the lamp probes. Cars (the car mask) and the sky left out.
Buffer<float4> tScanP : register(t116);   // [0]: offset in the cell (0..1) x y, the farthest point kept (m)
struct ScanV { float4 pos : SV_Position; };
ScanV VS_SurfScan(uint vid : SV_VertexID)
{
    ScanV o;
    float2 t = float2((vid << 1) & 2, vid & 2);
    o.pos = float4(t * float2(2, -2) + float2(-1, 1), 0.5, 1);
    return o;
}
float4 PS_SurfScan(ScanV i) : SV_Target0
{
    float4 S = tScanP.Load(0);
    float2 uv = (floor(i.pos.xy) + S.xy) / float2(256, 128);
    float4 A = tCamPrev.Load(int3(0, 0, 0)), B = tCamPrev.Load(int3(1, 0, 0)), C = tCamPrev.Load(int3(2, 0, 0));
    float3 cam = tCamPrev.Load(int3(3, 0, 0)).xyz;
    float4 t1 = A + B * uv.x + C * uv.y;
    float dd = tDepth.SampleLevel(sPoint, uv, 0).x - t1.w;
    if (abs(dd) < 1e-9) return 0;   // (the sky)
    float3 rel = t1.xyz / dd;
    float dl = length(rel);
    if (!(dl > 1 && dl < S.z)) return 0;
    if (tCarMask.SampleLevel(sPoint, uv, 0) != 0) return 0;
    float3 n = tNormal.SampleLevel(sPoint, uv, 0).xyz * 2 - 1;
    n /= max(abs(n.x) + abs(n.y) + abs(n.z), 1e-6);   // (octahedral: x z the plane, y up)
    float2 o = n.xz;
    if (n.y < 0) o = (1 - abs(o.yx)) * float2(o.x >= 0 ? 1 : -1, o.y >= 0 ? 1 : -1);
    float2 q = floor(saturate(o * 0.5 + 0.5) * 255 + 0.5);
    return float4(cam + rel, 1 + q.x + 256 * q.y);
}

// ---------------------------------------------------------------- 2.2.0-dev.376: the snow's mesh (snowmesh.inc)
// Real snow on the ground in winter: a height field drawn into the game's G-buffer and depth before its sun draw (as the
// grass blades): the ground's height + the snow's depth. The depth follows PS_Season's snow amount (amount, less on
// roads, none under roofs, less under trees, the drifts' noise) x SnowMeshDepth, carved by the player's car's ruts (the
// season's swept map). What the world does not know (the road by its albedo, the lawns, the ground's own G-buffer alpha
// and target 3) comes from the snow map: every 4th screen pixel of the ground facing up (before our mesh is drawn)
// scattered into it each frame, kept over the frames (MshKeep), smoothed (MshSmooth). Two levels (dev.377): near 512^2
// of 0.25 m (the ground from ground.inc's map), far 512^2 of 1 m (its own heights) for a ring out to 200 m. The mesh's
// pixels mark the grass mask with x = 2 (the blades' depth pass, the picture's clearing, no puddles); PS_Season keeps
// their normal.
// dev.377 (the user: "it flickers, sharp corners, it moves as if noisy", shots on a road: white squares and spikes):
// the road share was raw per texel (the markings white: not road; a texel's mean jumping as other pixels fell in it):
// now kept slower (a tenth a frame) and smoothed 5 x 5 (the road the larger of the mean and 0.6 of the max: markings
// count as road); the edge cut per pixel by the interpolated depth (was: whole triangles); the drift's octaves fixed
// per level (was: faded by the distance to the camera: the heights crawled as it moved).
cbuffer SnowMeshCB : register(b9) { float4 MshR0, MshR1, MshR2, MshZW, MshI0, MshI1, MshI2, MshSC, MshMP, MshPH, MshS0, MshS1, MshS2; };
// SC: the screen w, h, 1/w, 1/h | MP: the map's corner x, z, 1 / extent, texels | PH: the scatter's corner (pixels), the
// kept map's offset from the last one (texels) | S0: depth (m), the ring's outer radius (m), the camera x, z | S1: the
// camera y, the first tile x, z (32 texels each), tiles a row | S2: the ring's inner radius, the drift's pixel size (its
// finest octaves), the fade radius (m), its width (m)
Texture2D<float2> tMshG : register(t4);    // the ground's heights (x height, y weight; 0 not known)
Texture2D<float4> tMshB : register(t5);    // the snow map, b: the ground's G-buffer target 3
Texture2D<float4> tMshT6 : register(t6);
Texture2D<float4> tMshT7 : register(t7);
Texture2D<float4> tMshT8 : register(t8);
Texture2D<float4> tMshT9 : register(t9);
Texture2D<float4> tMshT12 : register(t12);
float4 MshToClip(float3 p)
{
    float d = dot(MshR2.xyz, p) + MshR2.w;
    return float4(dot(MshR0.xyz, p) + MshR0.w, dot(MshR1.xyz, p) + MshR1.w, d * MshZW.x + MshZW.y, d * MshZW.z + MshZW.w);
}
// 1) the scatter (every 4th pixel each way, the corner turning over 16 frames): t6 depth, t7 G0, t8 G1, t9 G3, t12 the
// grass mask (the lawns), t120 the car mask, t125 the leaves' mask (the paving: its negative depth)
struct MshSO { float4 pos : SV_Position; float4 a : TEXCOORD0; float4 b : TEXCOORD1; float h : TEXCOORD2; };
MshSO VS_MshScatter(uint id : SV_VertexID)
{
    MshSO o;
    o.pos = float4(-2, -2, 0.5, 1); o.a = 0; o.b = 0; o.h = 0;
    uint w4 = ((uint)MshSC.x + 3) >> 2;
    int2 px = int2(id % w4, id / w4) * 4 + int2(MshPH.xy);
    if (any(px >= (int2)MshSC.xy)) return o;
    int3 p3 = int3(px, 0);
    float z = tMshT6.Load(p3).x;
    if (z >= 0.99999 || z <= 0) return o;
    float3 n = tMshT7.Load(p3).xyz * 2 - 1;
    if (n.y < 0.85 * length(n)) return o;         // facing up only (dev.378: 0.85, was 0.6: no tops of poles, walls' edges)
    if (tCarMask.Load(p3) != 0) return o;          // not a car
    float2 ndc = (px + 0.5) * MshSC.zw * float2(2, -2) + float2(-1, 1);
    float d = (MshZW.y - z * MshZW.w) / (z * MshZW.z - MshZW.x);
    float wc = d * MshZW.z + MshZW.w;
    float3 b = float3(ndc.x * wc - MshR0.w, ndc.y * wc - MshR1.w, d - MshR2.w);
    float3 w = float3(dot(MshI0.xyz, b), dot(MshI1.xyz, b), dot(MshI2.xyz, b));
    float2 uv = (w.xz - MshMP.xy) * MshMP.z;
    if (any(uv <= 0) || any(uv >= 1)) return o;
    {   // dev.379: not above the ground known by 15 cm+ (a car, its roof or bonnet where the car mask lags: the snow had
        // "flowed" after the cars; a bench, a kerb's top)
        float2 gk = tMshG.Load(int3(uv * MshMP.w, 0));
        if (gk.y > 0 && w.y > gk.x + 0.15) return o;
    }
    // the road as PS_Season tells it (its albedo: grey and dark; not a lawn, not green, not the paving)
    float4 A = tMshT8.Load(p3);
    {   // dev.379: the albedo of a small area (5 taps, 3 px apart): close up the asphalt's bright grains had read as not
        // road (the snow "ran onto" the road as the camera came near)
        int2 mxp = (int2)MshSC.xy - 1;
        float3 sa = A.rgb;
        sa += tMshT8.Load(int3(clamp(px + int2(3, 0), 0, mxp), 0)).rgb + tMshT8.Load(int3(clamp(px - int2(3, 0), 0, mxp), 0)).rgb;
        sa += tMshT8.Load(int3(clamp(px + int2(0, 3), 0, mxp), 0)).rgb + tMshT8.Load(int3(clamp(px - int2(0, 3), 0, mxp), 0)).rgb;
        A.rgb = sa / 5;
    }
    float3 alb = A.rgb * A.rgb;
    float s = Lum(A.rgb);
    float mx = max(alb.r, max(alb.g, alb.b)), sat = (mx - min(alb.r, min(alb.g, alb.b))) / max(mx, 1e-3);
    float green = saturate((alb.g - max(alb.r, alb.b)) / max(alb.g, 1e-4) * 3);
    float2 gm = tMshT12.Load(p3).xy;
    float lawn = abs(z - gm.y) <= max(1e-6, abs(z) * 2e-5) ? gm.x : 0;
    float lawnK = saturate((lawn - 0.02) * 3);
    float lz = tSnLeaf.Load(p3);
    float pave = lz < 0 && abs(z + lz) <= max(1e-6, abs(z) * 2e-5) ? 1 : 0;
    if (lz > 0 && abs(z - lz) <= max(1e-6, abs(z) * 2e-5)) return o;   // (dev.378: not the trees' leaves)
    // dev.378: the weight: how finely this pixel sees the map's texel (its footprint along the ground; a far or grazing
    // view counts little: the map no longer changes as the camera comes near or goes away)
    float3 bx = float3((ndc.x + 2 * MshSC.z) * wc - MshR0.w, b.y, b.z);
    float3 wx = float3(dot(MshI0.xyz, bx), dot(MshI1.xyz, bx), dot(MshI2.xyz, bx));
    float3 bc = float3(-MshR0.w, -MshR1.w, -MshR2.w);
    float3 cw = float3(dot(MshI0.xyz, bc), dot(MshI1.xyz, bc), dot(MshI2.xyz, bc));
    float cosv = abs(dot(normalize(w - cw), normalize(n)));
    float foot = length(wx - w) / max(cosv, 0.15);
    float wgt = clamp(1 / (MshMP.z * MshMP.w) / max(foot, 1e-4), 0.02, 1);
    float road = (1 - smoothstep(0.40, 0.52, s)) * (1 - smoothstep(0.15, 0.32, sat)) * (1 - lawnK) * saturate(1 - green * 2) * (1 - pave);
    o.pos = float4(uv.x * 2 - 1, 1 - uv.y * 2, 0.5, 1);
    o.a = float4(road, lawnK, 1, A.a) * wgt;
    o.b = tMshT9.Load(p3) * wgt;
    o.h = w.y;
    return o;
}
struct MshSP { float4 a : SV_Target0; float4 b : SV_Target1; float2 h : SV_Target2; };
MshSP PS_MshScatter(MshSO i) { MshSP o; o.a = i.a; o.b = i.b; o.h = float2(i.h, 1) * i.a.z; return o; }   // (dev.378: weighted)
float4 VS_MshFull(uint id : SV_VertexID) : SV_Position
{
    float2 t = float2((id << 1) & 2, id & 2);
    return float4(t * float2(2, -2) + float2(-1, 1), 0.5, 1);
}
// 2) kept: this frame's sums (t6 a, t7 b; the far level: t12 its heights) into the last kept map (t8, t9; t4 the far
// heights; moved with the corner): a tenth of the way to what is seen now; not seen: as it was
struct MshKO { float4 a : SV_Target0; float4 b : SV_Target1; float2 h : SV_Target2; };
MshKO MshKeepAt(float4 pos)
{
    int2 p = int2(pos.xy), q = p + int2(MshPH.zw);
    bool qin = all(q >= 0) && all(q < (int)MshMP.w);
    float4 pa = qin ? tMshT8.Load(int3(q, 0)) : 0, pb = qin ? tMshT9.Load(int3(q, 0)) : 0;
    float4 ca = tMshT6.Load(int3(p, 0)), cb = tMshT7.Load(int3(p, 0));
    MshKO o;
    o.a = pa; o.b = pb; o.h = 0;
    if (ca.z < 0.01) return o;
    float4 a = ca / ca.z, b = cb / ca.z;
    float cz = min(ca.z, 4);   // (dev.379: at most 4 full samples a frame; the mean over up to 512: it settles; was 96)
    float k = cz / (min(pa.z, 512) + cz);   // (dev.378: the weighted mean so far; was a tenth a frame)
    o.a = float4(lerp(pa.xy, a.xy, k), min(pa.z + cz, 512), lerp(pa.w, a.w, k));
    o.b = lerp(pb, b, k);
    return o;
}
MshSP PS_MshKeep(float4 pos : SV_Position) { MshKO k = MshKeepAt(pos); MshSP o; o.a = k.a; o.b = k.b; o.h = 0; return o; }
// (the far level's heights: as ground.inc's map: lower by 12 cm+ taken (a thing stood there), higher by 15 cm+ the old
// kept (a thing on it now), else the mean so far, up to 64 points)
MshKO PS_MshKeepF(float4 pos : SV_Position)
{
    MshKO o = MshKeepAt(pos);
    int2 p = int2(pos.xy), q = p + int2(MshPH.zw);
    float2 cn = tMshT12.Load(int3(p, 0)).xy;
    float2 pv = any(q < 0) || any(q >= (int)MshMP.w) ? 0 : tMshG.Load(int3(q, 0));
    o.h = pv;
    if (cn.y < 0.01) return o;
    float c = cn.x / cn.y;
    if (pv.y <= 0 || c < pv.x - 0.12) o.h = float2(c, min(cn.y, 4));   // (dev.378: weights, not counts)
    else if (c <= pv.x + 0.15) { float w = pv.y + cn.y; o.h = float2((pv.x * pv.y + c * cn.y) / w, min(w, 64)); }
    return o;
}
// 3) smoothed (t6 the kept a): 5 x 5 texels; the road the larger of their mean and 0.6 of their max (the white markings
// on a road are road)
float4 PS_MshSmooth(float4 pos : SV_Position) : SV_Target
{
    int2 p = int2(pos.xy);
    float4 c = tMshT6.Load(int3(p, 0));
    if (c.z <= 0) return 0;
    float3 s = 0;
    float n = 0, mr = 0;
    [unroll] for (int y = -2; y <= 2; ++y)
        [unroll] for (int x = -2; x <= 2; ++x) {
            int2 q = clamp(p + int2(x, y), 0, (int)MshMP.w - 1);
            float4 v = tMshT6.Load(int3(q, 0));
            if (v.z <= 0) continue;
            float w = (3 - abs(x) * 0.5) * (3 - abs(y) * 0.5);
            s += float3(v.x, v.y, v.w) * w; n += w; mr = max(mr, v.x);
        }
    s /= max(n, 1e-3);
    return float4(max(s.x, 0.6 * mr), s.y, c.z, s.z);
}
// 4) the mesh: tiles of 32 x 32 quads (33 x 33 vertices at the texels' centres: fixed to the world), indexed
// dev.379: the ruts back over 20 minutes (the leaves' 2: the snow "flowed" back into them after the car)
float MshBackAt(int2 q)
{
    if (any(q < 0) || any(q >= 512)) return 1;
    float x = tSnSwept.Load(int3(q, 0)).x;
    return x <= 0 ? 1 : saturate((SN4.x - x) / (kSnRegrow * 10));
}
float MshBack(float2 xz)
{
    if (SN5.w < 0.5) return 1;
    float2 t = (xz - SN5.xy) * SN5.z * 512 - 0.5, f = frac(t);
    int2 b = (int2)floor(t);
    return lerp(lerp(MshBackAt(b), MshBackAt(b + int2(1, 0)), f.x), lerp(MshBackAt(b + int2(0, 1)), MshBackAt(b + int2(1, 1)), f.x), f.y);
}
float2 MshGround(int2 t) { return any(t < 0) || any(t >= (int)MshMP.w) ? 0 : tMshG.Load(int3(t, 0)); }
float4 MshMap(int2 t) { return any(t < 0) || any(t >= (int)MshMP.w) ? 0 : tMshA.Load(int3(t, 0)); }
// the snow's depth (m) as PS_Season's amount: rl the road and the lawn, the ground's up-facing, open (not under a roof),
// near the trees, the drift (dhx), its patches (nsn2), the ruts (back)
float MshDepthK(float2 rl, float upS, float openN, float nearT, float dhx, float nsn2, float back)
{
    float S = SN6.w * lerp(1, SN7.x, rl.x) * (1 + 0.4 * rl.y) * upS * openN * (1 - 0.45 * nearT);
    S = smoothstep(0.05, 0.6, saturate(S * (0.55 + 0.9 * nsn2 + 0.35 * dhx)));
    return MshS0.x * S * S * (0.7 + 0.3 * dhx) * lerp(0.12, 1, back) * (1 - 0.95 * smoothstep(0.3, 0.7, rl.x));   // (dev.377: roads 0.95 less: was 0.85; dev.379: as a step)
}
struct MshV { float4 pos : SV_Position; float4 n : TEXCOORD0; float4 g3 : TEXCOORD1; float3 m : TEXCOORD2; };
// (n.w: the ground and the map known; m: the albedo's alpha, the depth, the distance)
MshV VS_MshMesh(uint vid : SV_VertexID, uint inst : SV_InstanceID)
{
    MshV o;
    o.pos = float4(0, 0, -1, 1); o.n = float4(0, 1, 0, 0); o.g3 = 0; o.m = 0;
    uint nx = max((uint)MshS1.w, 1u);
    int2 tl = int2(MshS1.yz) + int2(inst % nx, inst / nx);
    float tex = 1 / (MshMP.z * MshMP.w);
    {   // a tile wholly inside the ring's hole: none
        float2 c0 = MshMP.xy + tl * 32 * tex - MshS0.zw, c1 = c0 + 32 * tex;
        float2 far = max(abs(c0), abs(c1));
        if (length(far) < MshS2.x - 1) return o;
    }
    int2 t = tl * 32 + int2(vid % 33, vid / 33);
    float2 xz = MshMP.xy + (t + 0.5) * tex;
    float2 g = MshGround(t);
    float dist = length(xz - MshS0.zw);
    float y = g.y > 0 ? g.x : MshS1.x - 1.6;
    float4 A = MshMap(t);
    float d = 0;
    bool gOk = g.y > 0;
    float2 g0 = MshGround(t - int2(1, 0)), g1 = MshGround(t + int2(1, 0)), g2 = MshGround(t - int2(0, 1)), g3 = MshGround(t + int2(0, 1));
    float hl = g0.y > 0 ? g0.x : g.x, hr = g1.y > 0 ? g1.x : g.x, hd = g2.y > 0 ? g2.x : g.x, hu = g3.y > 0 ? g3.x : g.x;
    {   // dev.378: standing out of its neighbours by more than 0.3 m (+ 0.6 a texel), or steep: not the ground (none here)
        float hmin = min(min(hl, hr), min(hd, hu)), hmax = max(max(hl, hr), max(hd, hu));
        float lim = 0.3 + 0.6 * tex;
        if (g.x - hmin > lim || hmax - g.x > lim) gOk = false;
    }
    [branch] if (gOk && A.z > 0) {
        float dgx = (hr - hl) / (2 * tex), dgz = (hu - hd) / (2 * tex);
        float3 ng = normalize(float3(-dgx, 1, -dgz));
        float upS = saturate((ng.y - 0.55) * 4);
        gRainUpN = ng;
        float openN = saturate((RainOpen(float3(xz.x, g.x + 0.05, xz.y)) - 0.5) * 2.5 + 0.5);
        float nearT = SnNearTrees(xz);
        float3 dh = SnDriftH(xz, float2(0.8, 0.6), MshS2.y);
        float nsn2 = saturate(SnGNoise(xz / 3.0 + 13.1).x * 0.8 + 0.5);
        float fade = saturate((MshS2.z - dist) / max(MshS2.w, 1));
        d = MshDepthK(A.xy, upS, openN, nearT, dh.x, nsn2, MshBack(xz)) * fade;
        // the slope of the depth: the neighbours' road / lawn and ruts, the drift's own slope
        float4 a0 = MshMap(t - int2(1, 0)), a1 = MshMap(t + int2(1, 0)), a2 = MshMap(t - int2(0, 1)), a3 = MshMap(t + int2(0, 1));
        float d0 = MshDepthK(a0.z > 0 ? a0.xy : A.xy, upS, openN, nearT, dh.x - dh.y * tex, nsn2, MshBack(xz - float2(tex, 0))) * fade;
        float d1 = MshDepthK(a1.z > 0 ? a1.xy : A.xy, upS, openN, nearT, dh.x + dh.y * tex, nsn2, MshBack(xz + float2(tex, 0))) * fade;
        float d2 = MshDepthK(a2.z > 0 ? a2.xy : A.xy, upS, openN, nearT, dh.x - dh.z * tex, nsn2, MshBack(xz - float2(0, tex))) * fade;
        float d3 = MshDepthK(a3.z > 0 ? a3.xy : A.xy, upS, openN, nearT, dh.x + dh.z * tex, nsn2, MshBack(xz + float2(0, tex))) * fade;
        float ddx0 = (d1 - d0) / (2 * tex), ddz0 = (d3 - d2) / (2 * tex);
        o.n = float4(normalize(float3(-(dgx + ddx0), 1, -(dgz + ddz0))), 1);
        y = g.x + 0.01 + d;
        o.g3 = tMshB.Load(int3(t, 0));
    }
    else if (gOk) o.n.w = 1;   // (dev.378: the ground known, the map not: no snow, but the edge tapers there; was cut straight)
    o.m = float3(A.w, d, dist);
    o.pos = MshToClip(float3(xz.x, y, xz.y));
    return o;
}
struct MshO { float4 o0 : SV_Target0; float4 o1 : SV_Target1; float4 o2 : SV_Target2; float4 o3 : SV_Target3; float4 o4 : SV_Target4; };
MshO PS_MshMesh(MshV i)
{
    // (not known at a corner: none; the edge where the depth falls under 1.5 cm, cut per pixel; outside the ring)
    if (i.n.w < 0.999 || i.m.y < 0.02 || i.m.z < MshS2.x || i.m.z > MshS0.y) discard;
    MshO o;
    o.o0 = float4(normalize(i.n.xyz) * 0.5 + 0.5, 1);
    o.o1 = float4(sqrt(float3(0.82, 0.84, 0.88)), i.m.x);
    o.o2 = float4(0.02, 0.02, 0.02, 1);
    o.o3 = i.g3;
    o.o4 = float4(2, i.pos.z, 0, 0);   // (the grass mask: x 2 = our snow; its depth)
    return o;
}

// ---------------------------------------------------------------- 2.2.0-dev.529: our motion blur (mblur.inc)
// The game's MotionBlurPixel pass is its tone mapping with 2 taps of a camera streak (x5 by HD Effects' MotionBlurStrength:
// the hatched, stepped streaks); its streak x the HDR scene's alpha. Ours goes into that scene right before it (linear HDR,
// before the tone mapping: bright things draw bright streaks), alpha 0 (its own streak none), the alpha put back after
// (PS_MbAlpha). McGuire et al. 2012, "A Reconstruction Filter for Plausible Motion Blur":
// 1 PS_MbVel: each pixel's streak over the shutter (px): its world point from the depth and the camera records, where it
//   was last frame (the player's car by its own motion, PlayerPrev; other cars by their velocity, Mb[8..]), the
//   difference x the shutter; the photo mode: a camera following the car (the car's travel over the shutter, the car
//   sharp). Also its distance and a mark for the player's wheels (the car mask's wheels, checked against the depth)
// 2 PS_MbTile: the longest streak per K x K tile; 3 PS_MbNbr: the longest of the 3 x 3 tiles round it
// 4 PS_MbWheelA / PS_MbWheelB: the player's four wheels found on screen (their pixels' extent in the car's frame: centre,
//   radius), for the wheels' spin
// 5 PS_MbGather: 8..32 taps along the neighbourhood's streak, jittered per pixel (no steps), each weighted by the
//   paper's cases with a soft depth test (a nearer sharp car is not smeared over the world behind it; the world behind
//   its outline is smeared); the player's wheels: taps round their axle by the turn over the shutter
Texture2D<float4> tMbVel : register(t3);    // xy the streak (px), z distance (m), w 1 the player's wheel, 0.5 the player's car
Texture2D<float4> tMbTile : register(t10);  // xy the tile's longest streak, z its length
Texture2D<float4> tMbNbr : register(t11);
Texture2D<float4> tMbWA : register(t13);    // per wheel tile: min z, max z, min y (the car's frame), pixels
Texture2D<float4> tMbWB : register(t14);    // per wheel (4 x 1): centre z, centre y, radius, pixels
Texture2D<float4> tMbWBPrev : register(t15);   // 2.2.0-dev.536: the last found (kept while the wheel is cut by the screen's edge)
// Mb (PhotoCB after Ph5): [0] w, h, K (px), taps | [1] shutter / frame, mode (0 drive, 1 photo), wheels, other cars
// [2] the player's travel over the shutter (m, for the wheels' turn), soft depth (share of the distance), -, -
// [3] the photo's travel over the shutter (m) | [4] tiles x, y, wheel tiles x, y | [8 + 3k] other car k: centre, half
// width | its forward axis, half length | its travel this frame (m), its height
float MbDist(int2 p, out float3 w, out float sg)
{
    uint W, H; tDepth.GetDimensions(W, H);
    float2 uv = (p + 0.5) / float2(W, H);
    float4 t1 = tCamNow.Load(int3(0, 0, 0)) + tCamNow.Load(int3(1, 0, 0)) * uv.x + tCamNow.Load(int3(2, 0, 0)) * uv.y;
    float z = tDepth.Load(int3(min(uint2(p), uint2(W - 1, H - 1)), 0)).x;
    float dd = z - t1.w;
    float3 rel;
    float d;
    // (the game's rays point back: rel = t1 / (depth - t1.w), that negative; the sky (no depth): its direction, far)
    if (abs(dd) < 1e-9) { sg = t1.w > 0 ? -1 : 1; rel = normalize(t1.xyz * sg) * 5000; d = 1e6; }
    else { sg = dd; rel = t1.xyz / dd; d = length(rel); }
    w = tCamNow.Load(int3(3, 0, 0)).xyz + rel;
    return d;
}
// where a world point was on the last frame's screen (uv, beyond the screen too); false: behind that camera
bool MbPrevUv(float3 world, float sgn, out float2 uv)
{
    float4 A = tCamPrev.Load(int3(0, 0, 0)), B = tCamPrev.Load(int3(1, 0, 0)), C = tCamPrev.Load(int3(2, 0, 0));
    float3 rel = world - tCamPrev.Load(int3(3, 0, 0)).xyz;
    float3 c0 = B.xyz, c1 = C.xyz, c2 = -rel, b = -A.xyz;
    float3 c12 = cross(c1, c2);
    float det = dot(c0, c12);
    uv = 0;
    if (abs(det) < 1e-12) return false;
    uv = float2(dot(b, c12), dot(c0, cross(b, c2))) / det;
    return dot(c0, cross(c1, b)) / det * sgn > 0;
}
// an other car's box holding the point: its travel this frame
bool MbOtherCar(float3 w, out float3 tr)
{
    tr = 0;
    int n = (int)Mb[1].w;
    [loop] for (int k = 0; k < n; ++k) {
        float4 c0 = Mb[8 + k * 3], c1 = Mb[9 + k * 3], c2 = Mb[10 + k * 3];
        float3 l = w - c0.xyz, az = c1.xyz, ax = normalize(cross(float3(0, 1, 0), az) + 1e-6);
        if (abs(dot(l, ax)) < c0.w + 0.12 && abs(dot(l, az)) < c1.w + 0.12 && l.y > 0.12 && l.y < c2.w + 0.2) { tr = c2.xyz; return true; }
    }
    return false;
}
// the player's car's frame (t77 / Ph3..5) and a point in it: x across, y up, z along
bool MbLocal(float3 w, out float3 lp)
{
    float3 P, ax, az;
    lp = 0;
    if (!PhCar(P, ax, az)) return false;
    float3 up = normalize(cross(az, ax));
    if (up.y < 0) up = -up;
    float3 l = w - P;
    lp = float3(dot(l, ax), dot(l, up), dot(l, az));
    return true;
}
float4 PS_MbVel(float4 pos : SV_Position) : SV_Target
{
    int2 p = int2(pos.xy);
    float3 w; float dd;
    float d = MbDist(p, w, dd);
    float2 uv = (p + 0.5) * Ph2.xy;
    float3 cam = tCamNow.Load(int3(3, 0, 0)).xyz;
    float3 rel = w - cam;
    bool sky = d > 1e5;
    bool car = !sky && PhOnCar(uv, rel);
    // 2.2.0-dev.536: PhOnCar drops low surfaces facing up (the road): a front lip's top too; a car draw at this very depth
    // (the car mask) inside the car's box is the car
    float mk = abs(tCarMask.Load(int3(p, 0)));
    if (!car && !sky && mk > 0) {
        float4 t1m = tCamNow.Load(int3(0, 0, 0)) + tCamNow.Load(int3(1, 0, 0)) * uv.x + tCamNow.Load(int3(2, 0, 0)) * uv.y;
        float dmk = mk - t1m.w;
        float lmk = abs(dmk) < 1e-9 ? 1e6 : length(t1m.xyz / dmk);
        float3 lb;
        if (abs(lmk - d) < 0.05 + 0.02 * d && MbLocal(w, lb) && abs(lb.x) < 1.15 && abs(lb.z) < 2.7 && lb.y > -0.1 && lb.y < 1.8) car = true;
    }
    // the player's wheels: the car mask's wheel draws (negative) at this very depth (not one behind a wall)
    float mark = car ? 0.5 : 0;
    float m = tCarMask.Load(int3(p, 0));
    if (car && m < 0) {
        float4 t1 = tCamNow.Load(int3(0, 0, 0)) + tCamNow.Load(int3(1, 0, 0)) * uv.x + tCamNow.Load(int3(2, 0, 0)) * uv.y;
        float dm = -m - t1.w;
        float lm = abs(dm) < 1e-9 ? 1e6 : length(t1.xyz / dm);
        if (abs(lm - d) < 0.05 + 0.02 * d) mark = 1;
    }
    float2 v = 0;
    if (Mb[1].y > 0.5) {   // the photo mode: the camera rides along with the car (its travel over the shutter)
        if (!car && !sky) {
            bool okA, okB;
            float2 a = PhUv(w - Mb[3].xyz * 0.5, okA), b = PhUv(w + Mb[3].xyz * 0.5, okB);
            if (okA && okB) v = (b - a) / Ph2.xy;
        }
    } else {
        float3 wp = w;
        float3 tr;
        if (sky) wp = tCamPrev.Load(int3(3, 0, 0)).xyz + (w - cam);   // (the sky: the camera's turn only)
        else if (car && RN4.w > 0.5 && RP[0].w > 0.5) wp = PlayerPrev(w);
        else if (Mb[1].w > 0 && MbOtherCar(w, tr)) wp = w - tr;
        float2 pu;
        if (MbPrevUv(wp, dd, pu)) v = (uv - pu) / Ph2.xy * Mb[1].x;
    }
    float L = length(v), Lmax = 2 * Mb[0].z;
    if (!(L < 1e5)) v = 0;
    else if (L > Lmax) v *= Lmax / L;
    return float4(v, min(d, 6e4), mark);
}
float4 PS_MbTile(float4 pos : SV_Position) : SV_Target
{
    int K = (int)Mb[0].z;
    int2 o = int2(pos.xy) * K;
    int st = max(1, K / 20);
    float2 best = 0; float bl = 0;
    int2 lim = int2(Mb[0].xy) - 1;
    [loop] for (int y = 0; y < K; y += st)
        [loop] for (int x = 0; x < K; x += st) {
            float2 v = tMbVel.Load(int3(min(o + int2(x, y), lim), 0)).xy;
            float l = dot(v, v);
            if (l > bl) { bl = l; best = v; }
        }
    return float4(best, sqrt(bl), 0);
}
float4 PS_MbNbr(float4 pos : SV_Position) : SV_Target
{
    int2 t = int2(pos.xy), lim = int2(Mb[4].xy) - 1;
    float4 best = 0;
    [unroll] for (int y = -1; y <= 1; ++y)
        [unroll] for (int x = -1; x <= 1; ++x) {
            float4 c = tMbTile.Load(int3(clamp(t + int2(x, y), 0, lim), 0));
            if (c.z > best.z) best = c;
        }
    return best;
}
// a wheel's index (0 front left .. 3 rear right) from its point in the car's frame
int MbWheelOf(float3 lp) { return (lp.z > 0 ? 0 : 2) + (lp.x > 0 ? 1 : 0); }
float4 PS_MbWheelA(float4 pos : SV_Position) : SV_Target
{
    int2 q = int2(pos.xy);
    int TW = (int)Mb[4].z, TH = (int)Mb[4].w;
    int wi = q.x / TW;
    int2 tile = int2(q.x - wi * TW, q.y);
    int2 sz = int2(ceil(Mb[0].x / TW), ceil(Mb[0].y / TH));
    int2 o = tile * sz, lim = int2(Mb[0].xy) - 1;
    float4 r = float4(1e4, -1e4, 1e4, 0);
    [loop] for (int y = 0; y < sz.y; y += 2)
        [loop] for (int x = 0; x < sz.x; x += 2) {
            int2 p = min(o + int2(x, y), lim);
            if (tMbVel.Load(int3(p, 0)).w < 0.75) continue;
            float3 w, lp; float dd;
            MbDist(p, w, dd);
            if (!MbLocal(w, lp) || MbWheelOf(lp) != wi) continue;
            r.x = min(r.x, lp.z); r.y = max(r.y, lp.z); r.z = min(r.z, lp.y); r.w += 4;
            if (any(p < 4) || any(p > lim - 4)) r.w += 1e6;   // (2.2.0-dev.536: cut by the screen's edge)
        }
    return r;
}
float4 PS_MbWheelB(float4 pos : SV_Position) : SV_Target
{
    int wi = (int)pos.x;
    int TW = (int)Mb[4].z, TH = (int)Mb[4].w;
    float4 r = float4(1e4, -1e4, 1e4, 0);
    [loop] for (int y = 0; y < TH; ++y)
        [loop] for (int x = 0; x < TW; ++x) {
            float4 c = tMbWA.Load(int3(wi * TW + x, y, 0));
            if (c.w <= 0) continue;
            r.x = min(r.x, c.x); r.y = max(r.y, c.y); r.z = min(r.z, c.z); r.w += c.w;
        }
    float R = (r.y - r.x) * 0.5;
    // 2.2.0-dev.536: one cut by the screen's edge (or not found) keeps the last whole one (the camera close: dev.535's
    // discs slid off the wheels)
    bool cut = r.w >= 1e6;
    float n = fmod(r.w, 1e6);
    float4 pv = tMbWBPrev.Load(int3(wi, 0, 0));
    bool ok = n >= 60 && R >= 0.18 && R <= 0.6;
    if ((!ok || cut) && pv.w > 0) return pv;
    if (!ok) return 0;
    return float4((r.x + r.y) * 0.5, r.z + R, R, n);
}
float MbCone(float dist, float r) { return saturate(1 - dist / max(r, 1e-3)); }
float MbCyl(float dist, float r) { return 1 - smoothstep(0.95 * r, 1.05 * r + 0.5, dist); }
float MbFront(float za, float zb) { return saturate(1 - (za - zb) / max(Mb[2].y * min(za, zb), 0.08)); }   // 1: a is nearer (or level)
float4 PS_MbGather(float4 pos : SV_Position) : SV_Target
{
    int2 p = int2(pos.xy);
    float2 uv = (p + 0.5) * Ph2.xy;
    float4 c0 = tText.Load(int3(p, 0));
    float4 X = tMbVel.Load(int3(p, 0));
    bool ldr = Mb[2].w > 0.5;   // (2.2.0-dev.533: the photo mode's finished picture: linear for the mix)
    if (ldr) c0.rgb = ToLin(c0.rgb);
    float jit = frac(IgnStill(pos.xy) + Mb[3].w * 0.6180340) - 0.5;   // (2.2.0-dev.538: another pattern each frame of a still photo, averaged: no grain)
    int S = (int)Mb[0].w;
    // the player's wheels: their spin (taps round the axle over the shutter's turn). 2.2.0-dev.535: any pixel inside a found
    // wheel's disc (the rim's spokes too: the car mask marks only the tyre and what is behind; dev.534 left the rims sharp),
    // on the car's outer side, near the camera
    bool whl = false;
    float3 wlp = 0; float4 Wh = 0; float2 wo = 0;
    [branch] if (Mb[1].z > 0.5 && X.z < 60 && (X.w > 0.25 || length(X.xy) < 1e5)) {
        float3 w; float dd;
        MbDist(p, w, dd);
        if (MbLocal(w, wlp) && abs(wlp.x) > 0.45 && abs(wlp.x) < 1.15) {   // (2.2.0-dev.536: not beyond the tyre: the road)
            Wh = tMbWB.Load(int3(MbWheelOf(wlp), 0, 0));
            wo = float2(wlp.z - Wh.x, wlp.y - Wh.y);
            whl = Wh.w > 0 && length(wo) < Wh.z * 1.03 && (X.w > 0.25 || (length(wo) < Wh.z * 0.85 && wo.y > -Wh.z * 0.97));   // (dev.539: the tyre's own bottom spins too: dev.536 left its last pixel row sharp)
        }
    }
    if (whl && Mb[2].z < 0.5) {
        float3 lp = wlp;
        float2 o = wo;
        float3 P, ax, az;
        if (PhCar(P, ax, az)) {
            float th = min(Mb[2].x / max(Wh.z, 0.1), 6.2832);   // (a full turn at most: an even disc)
            float3 camP = tCamNow.Load(int3(3, 0, 0)).xyz;
            if (th > 0.03) {
                float3 up = normalize(cross(az, ax));
                if (up.y < 0) up = -up;
                // 2.2.0-dev.536: mixed as shown (not linear: a glint on the tyre no longer lights the whole turn), each
                // tap's brightness held near the pixel's own
                float3 cd = ldr ? ToDisp(c0.rgb) : c0.rgb;
                float lc = Lum(cd);
                float3 acc = cd; float ws = 1;
                [loop] for (int k = 0; k < S; ++k) {
                    float a = th * ((k + 0.5 + jit) / S - 0.5);
                    float cs = cos(a), sn = sin(a);
                    float2 r2 = float2(o.x * cs - o.y * sn, o.x * sn + o.y * cs);
                    float3 q = P + ax * lp.x + up * (Wh.y + r2.y) + az * (Wh.x + r2.x);
                    bool ok;
                    float2 su = PhUv(q, ok);
                    if (!ok || any(su != saturate(su))) continue;
                    int2 sp = int2(su / Ph2.xy);
                    float zq = tMbVel.Load(int3(sp, 0)).z, lq = length(q - camP);
                    // (the wheel's own pixels: not something nearer (the arch), not far behind (the road); behind the
                    // spokes (the brake, the gaps) counts: dev.535 took the spokes only: their ghost)
                    if (zq < lq - 0.06 - 0.02 * lq || zq > lq + 0.45) continue;
                    float3 cw = tText.Load(int3(sp, 0)).rgb;
                    float lw = Lum(cw);
                    cw *= min(1, (lc * 1.6 + 0.04) / max(lw, 1e-4));
                    acc += cw; ws += 1;
                }
                float3 rs = acc / ws;
                return float4(ldr ? rs : rs, ldr ? c0.a : 0);
            }
        }
    }
    // 2.2.0-dev.535: the neighbourhood's tile read at a jittered point (half a tile; no tile edges: dev.534's squares)
    float2 jt = float2(jit, frac(IgnStill(pos.yx + 37.0) + Mb[3].w * 0.7548777) - 0.5) * Mb[0].z;
    float4 N = tMbNbr.Load(int3(clamp(int2(pos.xy + jt), 0, int2(Mb[0].xy) - 1) / (int)Mb[0].z, 0));
    [branch] if (Mb[2].z > 0.5) {   // (2.2.0-dev.534: debug views 1-6)
        int dv = (int)(Mb[2].z + 0.5);
        float Lm = 2 * Mb[0].z;
        float3 o = 0;
        if (dv == 1) o = float3(abs(X.xy) / Lm, X.w > 0.75 ? 1 : 0);                  // the streak: red across, green up / down, blue wheels
        else if (dv == 2) o = float3(abs(N.xy) / Lm, any(frac(pos.xy / Mb[0].z) < 0.03) ? 0.5 : 0);   // the tiles' longest (grid)
        else if (dv == 3) o = frac(X.z / 20).xxx * float3(1, 0.8, 0.6);              // distance, bands of 20 m
        else if (dv == 4) o = whl ? float3(0, 0.4, 1) : X.w > 0.25 ? float3(1, 0.2, 0.1) : c0.rgb * 0.3;   // car red, wheels blue
        else if (dv == 5) o = c0.rgb;                                                  // the source copy as read
        else o = length(X.xy) > 0.5 ? float3(0, 1, 0) : float3(1, 0, 0);              // green moving, red still
        return float4(dv == 5 && ldr ? ToDisp(o) : o, ldr ? c0.a : 0);
    }   // (2.2.0-dev.531: the streaks shown)
    // 2.2.0-dev.539: the car over the blur: its pixels as they are (dev.536: the road just under the bumper, level with it in
    // depth, still smeared over it)
    if (X.w > 0.25 && Mb[1].y > 0.5) return float4(ldr ? ToDisp(c0.rgb) : c0.rgb, ldr ? c0.a : 0);
    float rN = N.z * 0.5;
    if (rN < 0.5) return float4(ldr ? ToDisp(c0.rgb) : c0.rgb, ldr ? c0.a : 0);
    float rX = max(length(X.xy) * 0.5, 0.5);
    float2 dir = N.xy / max(N.z, 1e-4);
    // 2.2.0-dev.535 (Guertin et al. 2014): every other tap along the pixel's own streak (smooth across the tiles)
    float2 dirC = length(X.xy) > 1 ? X.xy / length(X.xy) : dir;
    float wX = 1 / rX;
    float3 acc = c0.rgb * wX; float ws = wX;
    [loop] for (int k = 0; k < S; ++k) {
        float t = lerp(-1, 1, (k + 0.5 + jit) / S);
        float2 off = ((k & 1) ? dirC : dir) * (t * rN);
        float dist = abs(t * rN);
        if (dist < 0.5) continue;
        float2 sp = pos.xy + off;
        if (any(sp < 0) || any(sp >= Mb[0].xy)) continue;
        float4 Y = tMbVel.Load(int3(sp, 0));
        if (Y.w > 0.25 && Mb[1].y > 0.5) continue;   // (2.2.0-dev.539: the sharp car's colour not streaked onto the world round it)
        float rY = max(length(Y.xy) * 0.5, 0.5);
        float f = MbFront(Y.z, X.z), b = MbFront(X.z, Y.z);
        float a = f * MbCone(dist, rY) + b * MbCone(dist, rX) + MbCyl(dist, rY) * MbCyl(dist, rX) * 2;
        float3 cs = tText.SampleLevel(sText, sp * Ph2.xy, 0).rgb;
        acc += (ldr ? ToLin(cs) : cs) * a; ws += a;
    }
    return float4(ldr ? ToDisp(acc / ws) : acc / ws, ldr ? c0.a : 0);
}
// the source's alpha put back (the game's pass and the scene), after the game's pass drew with ours (alpha 0: its own
// streak, x that alpha, none)
// 2.2.0-dev.538: also the photo's averaged blur (t3) put on the picture, its alpha kept (t0); the driving path (dev.529-532,
// no longer called) wrote only the alpha (its blend)
float4 PS_MbAlpha(float4 pos : SV_Position) : SV_Target { return float4(tMbVel.Load(int3(pos.xy, 0)).rgb, tText.Load(int3(pos.xy, 0)).a); }
