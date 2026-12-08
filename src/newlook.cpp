// NewLook 1.88 - better sun shadows, AO, bounce light and air for Need for Speed: Most Wanted (2012).
//
// An ASI plugin (loaded by the ASI loader of HD Effects, dinput8.dll), separate from DroneCam.
// It hooks D3D11 through the vtables of a throw-away device: CreatePixelShader recognises the
// game's deferred sun-pass shaders (by their reflection names), and right after every sun-pass
// draw we copy the render target and draw once more with our own pixel shader (NewLook.hlsl),
// which takes the game's sun light out again and puts it back with better shadows.
//
// Timing: the overlay shows FPS and the GPU time of every pass (D3D11 timestamp queries).
//
// Keys: Y on/off, U view (normal / split / masks), I/O select, K/L change, J reset,
//       H save, P overlay on/off, Shift+P reload NewLook.hlsl and NewLook.ini.

#include <windows.h>
#include <d3d11.h>
#include <algorithm>
#include <d3dcompiler.h>
#include <d3d11shader.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>

// 2.0.0: the version, one place (the menu's title, the log, the bench / profile files). MAJOR.MINOR.PATCH, and
// "-dev.N" for the test builds before it is published (_NFSLight/VERSIONING.md)
#include <intrin.h>
#define NL_VERSION "2.2.0-dev.541"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxguid.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")

// ---------------------------------------------------------------- log

static char g_dir[MAX_PATH], g_logPath[MAX_PATH], g_iniPath[MAX_PATH], g_hlslPath[MAX_PATH];
static int g_seenDev = -1;   // 2.2.0-dev.117: the build the menu was last opened in, an earlier session (the ini's [NewLookMenu])
static CRITICAL_SECTION g_logLock;

// 2.2.0-dev.222: the log written by a thread of its own (every 0.25 s, one open and close for all the lines then). Each
// line opened and closed the file on the calling thread: with the disk busy (the game streaming a block in, the props'
// search logging a burst) the render thread waited on it: freezes of 0.3 - 1.5 s ("ours round the draws" in the
// hitch lines, the user saw the disk working). After an exception (CrashLogger: g_logSync) the lines go straight in again
static char g_logQ[262144];
static int g_logQN;
static volatile LONG g_logThread, g_logSync;
static void LogWrite(const char* s, int n)
{
    FILE* f = fopen(g_logPath, "a");
    if (f) { fwrite(s, 1, n, f); fclose(f); }
}
static DWORD WINAPI LogThread(void*)
{
    static char out[262144];
    for (;;) {
        Sleep(250);
        EnterCriticalSection(&g_logLock);
        int n = g_logQN;
        if (n) memcpy(out, g_logQ, n);
        g_logQN = 0;
        LeaveCriticalSection(&g_logLock);
        if (n) LogWrite(out, n);
    }
}
static void LogPut(const char* line, int n)
{
    EnterCriticalSection(&g_logLock);
    if (g_logSync || g_logQN + n > (int)sizeof(g_logQ)) {   // (after a crash, or the queue full: what is queued, then this, now)
        if (g_logQN) { LogWrite(g_logQ, g_logQN); g_logQN = 0; }
        LogWrite(line, n);
    } else {
        memcpy(g_logQ + g_logQN, line, n); g_logQN += n;
        if (!InterlockedExchange(&g_logThread, 1)) CloseHandle(CreateThread(0, 0, LogThread, 0, 0, 0));
    }
    LeaveCriticalSection(&g_logLock);
}
static void Log(const char* fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf(buf, sizeof(buf) - 1, fmt, ap);
    va_end(ap);
    buf[sizeof(buf) - 1] = 0;
    SYSTEMTIME st;
    GetLocalTime(&st);
    char line[1100];
    int n = _snprintf(line, sizeof(line) - 1, "%02d:%02d:%02d.%03d %s\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, buf);
    if (n < 0) n = sizeof(line) - 1;
    line[n] = 0;
    LogPut(line, n);
}

// ---------------------------------------------------------------- settings

struct Param { const char* key; const char* label; float def, mn, mx, step, v; };
// 2.2.0-dev.407: WetDebug (708) is a list: 0 none, k: the part 1 << (k - 1) off (the shader and C++ read the bit)
#define WET_DBG (g_p[708].v >= 0.5f ? 1 << ((int)(g_p[708].v + 0.5f) - 1) : 0)
static Param g_p[] = {
    { "ContactStrength", "Contact shadows (screen space)", 0.0f, 0.0f, 1.0f, 0.1f, 0 },
    { "ContactLength", "Contact length, m", 0.9f, 0.1f, 4.0f, 0.1f, 0 },
    { "ContactThickness", "Contact thickness, m", 0.5f, 0.05f, 3.0f, 0.05f, 0 },
    { "SunSize", "Sun size (x real sun)", 3.0f, 0.0f, 40.0f, 0.5f, 0 },
    { "MinSoftCm", "Shadow softness near, cm", 1.0f, 0.0f, 20.0f, 0.5f, 0 },
    { "MaxSoftCm", "Shadow softness far, cm", 200.0f, 5.0f, 300.0f, 5.0f, 0 },
    { "AOStrength", "Ambient occlusion", 0.6f, 0.0f, 1.5f, 0.05f, 0 },
    { "AORadius", "AO radius, m", 1.4f, 0.1f, 4.0f, 0.1f, 0 },
    { "AmbientScale", "Ambient light", 1.0f, 0.0f, 2.0f, 0.05f, 0 },
    { "SunScale", "Sun strength", 1.0f, 0.0f, 3.0f, 0.05f, 0 },
    { "ContactBias", "Contact start offset, m", 0.03f, 0.0f, 0.5f, 0.01f, 0 },
    { "SharpCm", "Sharp shadow up to, cm", 45.0f, 0.0f, 300.0f, 5.0f, 0 },
    { "ShadowDarkness", "Shadow darkness (1 = game)", 0.85f, 0.3f, 1.5f, 0.05f, 0 },
    { "SkyTint", "Sky-blue tint in shadow", 1.1f, 0.0f, 2.0f, 0.1f, 0 },
    { "SunWarmth", "Sun warmth (- cool + warm)", 0.3f, -1.0f, 1.0f, 0.05f, 0 },
    { "AmbientTint", "Ambient tint (- cool + warm)", 0.2f, -1.0f, 1.0f, 0.05f, 0 },
    { "HazeAmount", "Haze", 0.6f, 0.0f, 6.0f, 0.1f, 0 },
    { "HazeHeight", "Haze height, m", 180.0f, 5.0f, 500.0f, 5.0f, 0 },
    { "SunGlow", "Glow around the sun", 1.0f, 0.0f, 4.0f, 0.1f, 0 },
    { "Shafts", "Light shafts", 1.0f, 0.0f, 1.0f, 0.1f, 0 },
    { "HazeBlue", "Haze colour (0 grey, 1 sky blue)", 0.6f, 0.0f, 1.0f, 0.05f, 0 },
    { "BounceLight", "Bounce light", 4.0f, 0.0f, 4.0f, 0.1f, 0 },
    { "BounceRadius", "Bounce light reach, m", 8.0f, 0.5f, 8.0f, 0.25f, 0 },
    { "FastPath", "Fast path (no frame copies)", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "BounceAllLights", "Bounce light source", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "BounceSmoothing", "Bounce smoothing over frames", 0.95f, 0.0f, 0.95f, 0.05f, 0 },
    { "LampLight", "Lamp light", 2.5f, 0.0f, 10.0f, 0.1f, 0 },
    { "LampThreshold", "Lamp detection threshold", 6.0f, 2.0f, 40.0f, 1.0f, 0 },
    { "LampReach", "Lamps drawn up to, m (green)", 200.0f, 20.0f, 1000.0f, 10.0f, 0 },
    { "LampSource", "Lamps used", 2.0f, 0.0f, 2.0f, 1.0f, 0 },
    { "LampMapByDay", "Map lamps by day", 0.0f, 0.0f, 1.0f, 0.1f, 0 },
    { "LampAutoLearn", "Learn steady lamps into the map", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "ManualLampPower", "First hand-placed lamp power", 20.0f, 1.0f, 200.0f, 1.0f, 0 },
    { "KnockedLamp", "Lamp of a knocked-down post", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "AutoLamps", "Lamps on every post (templates)", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "LampRadius", "Lamp light radius, m", 40.0f, 5.0f, 150.0f, 1.0f, 0 },
    { "LampShadows", "Lamp shadows (screen space)", 1.0f, 0.0f, 1.0f, 0.1f, 0 },
    { "LampShadowThickness", "Lamp shadow caster thickness, m", 1.5f, 0.2f, 6.0f, 0.1f, 0 },
    { "NightAmbient", "Night ambient (baked light, sky)", 0.65f, 0.1f, 1.0f, 0.05f, 0 },
    { "LampShadowMaps", "Lamp shadow maps (walls, buildings)", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "LampSize", "Lamp size (shadow softness), m", 0.3f, 0.02f, 2.0f, 0.02f, 0 },
    { "LampShadowBudget", "Lamp shadow objects a frame", 400.0f, 25.0f, 2000.0f, 25.0f, 0 },
    { "LampShadowCutouts", "Lamp shadow cut-outs (leaves, fences)", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SoftSunShadows", "Soft sun shadows (ours; off = the game's)", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "LampResolution", "Lamp light resolution (faster)", 1.0f, 0.0f, 2.0f, 1.0f, 0 },   // (2.2.0-dev.114: 2 = a quarter: the pixel's strongest lamp still at full size in the sun pass)
    { "Look", "Colour grading", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "LookExposure", "Exposure, EV", 0.0f, -2.0f, 2.0f, 0.05f, 0 },
    { "LookContrast", "Contrast", 1.0f, 0.5f, 2.0f, 0.05f, 0 },
    { "LookShadows", "Shadows (- deeper, + lifted)", 0.75f, -1.0f, 1.0f, 0.05f, 0 },
    { "LookHighlights", "Highlights (- recovered)", -0.1f, -1.0f, 1.0f, 0.05f, 0 },
    { "LookSaturation", "Saturation", 0.85f, 0.0f, 2.0f, 0.05f, 0 },
    { "LookVibrance", "Vibrance (dull colours)", 0.1f, -1.0f, 1.0f, 0.05f, 0 },
    { "LookTemperature", "Temperature (- cool + warm)", 0.15f, -1.0f, 1.0f, 0.05f, 0 },
    { "LookTint", "Tint (- green + magenta)", 0.05f, -1.0f, 1.0f, 0.05f, 0 },
    { "LookClarity", "Clarity (local contrast)", 0.2f, 0.0f, 1.0f, 0.05f, 0 },
    { "LookDehaze", "Dehaze", 0.25f, 0.0f, 1.0f, 0.05f, 0 },
    { "LookSharpen", "Sharpen", 0.1f, 0.0f, 1.0f, 0.05f, 0 },
    { "LookVignette", "Vignette", 0.2f, 0.0f, 1.0f, 0.05f, 0 },
    { "LookSplitTone", "Split toning (cool shadows, warm lights)", 0.35f, 0.0f, 1.0f, 0.05f, 0 },
    { "LookBloom", "Bloom (glow of bright parts)", 0.3f, 0.0f, 1.0f, 0.05f, 0 },
    { "LookGrain", "Film grain", 0.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "LookPreset", "Look preset", 0.0f, 0.0f, 5.0f, 1.0f, 0 },
    { "SkyOcclusion", "Sky light occlusion (large-scale AO)", 0.9f, 0.0f, 1.0f, 0.05f, 0 },
    { "SkyOcclusionRadius", "Sky occlusion radius, m", 10.5f, 1.0f, 20.0f, 0.5f, 0 },
    { "Reflections", "Reflections (screen space)", 0.8f, 0.0f, 1.5f, 0.05f, 0 },
    { "WetGround", "Wet ground (roads after rain)", 0.3f, 0.0f, 1.0f, 0.05f, 0 },
    { "ReflectionDistance", "Reflections up to, m", 400.0f, 30.0f, 400.0f, 10.0f, 0 },
    { "ReflectionScale", "Reflection resolution, % of the screen", 100.0f, 30.0f, 100.0f, 5.0f, 0 },
    { "LampGlow", "Lamp glow in the air", 0.3f, 0.0f, 4.0f, 0.1f, 0 },
    { "NightHazeGlow", "City glow in the night haze", 0.0f, 0.0f, 4.0f, 0.1f, 0 },
    { "HazeBrightness", "Haze brightness", 0.65f, 0.3f, 3.0f, 0.05f, 0 },
    { "HeadlightBeams", "Headlight beams in the air", 0.35f, 0.0f, 3.0f, 0.05f, 0 },
    { "GameHeadlights", "The game's headlight light on the road", 0.55f, 0.0f, 2.0f, 0.05f, 0 },
    { "HeadlightShadowSoftness", "Headlight shadow softness (0 = the game's)", 12.0f, 0.0f, 12.0f, 0.5f, 0 },
    { "HeadlightBeamLength", "Headlight beam length in the air, m", 30.0f, 5.0f, 80.0f, 1.0f, 0 },
    { "TrafficLights", "Traffic cars' lights (all)", 0.2f, 0.0f, 4.0f, 0.1f, 0 },
    { "TrafficLightReach", "Traffic headlights: reach, m", 10.0f, 4.0f, 40.0f, 1.0f, 0 },
    { "TrafficHeadBrightness", "Traffic headlights: brightness", 0.5f, 0.0f, 4.0f, 0.05f, 0 },
    { "TrafficHeadWarmth", "Traffic headlights: warmth (0 xenon, 1 halogen)", 0.5f, 0.0f, 1.0f, 0.05f, 0 },
    { "TrafficHeadSaturation", "Traffic headlights: saturation", 1.0f, 0.0f, 2.0f, 0.05f, 0 },
    { "TrafficHeadCone", "Traffic headlights: cone half angle, deg", 47.0f, 15.0f, 85.0f, 1.0f, 0 },
    { "TrafficTailBrightness", "Traffic tail lights: brightness", 0.7f, 0.0f, 4.0f, 0.05f, 0 },
    { "TrafficTailSaturation", "Traffic tail lights: saturation", 1.0f, 0.0f, 2.0f, 0.05f, 0 },
    { "TrafficTailReach", "Traffic tail lights: reach, m", 3.0f, 2.0f, 30.0f, 1.0f, 0 },
    { "TrafficTailCone", "Traffic tail lights: cone half angle, deg", 81.0f, 20.0f, 90.0f, 1.0f, 0 },
    { "AimedCarHeadOut", "Aimed car: headlights apart (+) / together", 0.0f, -1.0f, 1.0f, 0.02f, 0 },
    { "AimedCarHeadUp", "Aimed car: headlights up / down", 0.0f, -1.0f, 1.0f, 0.02f, 0 },
    { "AimedCarHeadForward", "Aimed car: headlights forward / back", 0.0f, -1.5f, 1.5f, 0.02f, 0 },
    { "AimedCarTailOut", "Aimed car: tail lights apart (+) / together", 0.0f, -1.0f, 1.0f, 0.02f, 0 },
    { "AimedCarTailUp", "Aimed car: tail lights up / down", 0.0f, -1.0f, 1.0f, 0.02f, 0 },
    { "AimedCarTailBack", "Aimed car: tail lights back (+) / forward", 0.0f, -1.5f, 1.5f, 0.02f, 0 },
    { "Sky", "Sky: ours (clouds, city glow, stars)", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SkyGameClouds", "Sky: more of the game's clouds", 0.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "SkyClouds", "Sky: cloud cover", 0.55f, 0.0f, 1.0f, 0.05f, 0 },
    { "SkyCloudBrightness", "Sky: cloud brightness", 0.25f, 0.0f, 4.0f, 0.05f, 0 },
    { "SkyCloudScale", "Sky: cloud size (smaller +)", 1.05f, 0.3f, 3.0f, 0.05f, 0 },
    { "SkyCloudSpeed", "Sky: wind", 1.0f, 0.0f, 5.0f, 0.1f, 0 },
    { "SkyCityGlow", "Sky: city glow at night", 0.0f, 0.0f, 4.0f, 0.1f, 0 },
    { "SkyStars", "Sky: stars", 1.35f, 0.0f, 2.0f, 0.05f, 0 },
    { "SkyCloudShadows", "Sky: cloud shadows (overcast at full cover)", 0.85f, 0.0f, 1.0f, 0.05f, 0 },
    { "SkyCloudType", "Sky: cloud type (flat > heaped > towering)", 0.4f, 0.0f, 1.0f, 0.05f, 0 },
    { "SkyCirrus", "Sky: high feathery clouds", 0.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "SkyRainClouds", "Sky: rain clouds (dark bellies)", 0.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "SkyWeather", "Sky: weather", 0.0f, 0.0f, 6.0f, 1.0f, 0 },
    { "SkyQuality", "Sky: cloud quality (steps)", 0.5f, 0.0f, 1.0f, 0.1f, 0 },
    { "SkyCloudRes", "Sky: cloud resolution", 2.0f, 0.0f, 3.0f, 1.0f, 0 },
    { "LookFilmCurve", "Film curve (soft highlights, photo tone)", 0.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "LookRedSaturation", "Red saturation", 0.95f, 0.0f, 1.5f, 0.05f, 0 },
    { "LookHighlightDesat", "Highlights towards white", 0.25f, 0.0f, 1.0f, 0.05f, 0 },
    { "CarPaintReflections", "Car paint reflections (clear coat; over 1: a mirror for shots)", 0.35f, 0.0f, 2.0f, 0.05f, 0 },
    { "GameWetness", "The game's own wet roads / puddles", 0.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "DryGloss", "Dry surfaces: the game's gloss kept (less = matte)", 1.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "Puddles", "Puddles, small mirrors (on wet asphalt)", 1.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "SunShadowMaps", "Sun shadows: our own maps (sharp near the caster, soft far)", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SunAngle", "Sun size for shadows (1 = the real sun, 0.53 deg)", 2.0f, 0.0f, 8.0f, 0.25f, 0 },
    { "ShadowResolution", "Shadow map resolution", 2.0f, 0.0f, 2.0f, 1.0f, 0 },
    { "ShadowDistance", "Shadow maps reach, m", 810.0f, 90.0f, 810.0f, 30.0f, 0 },
    { "ShadowSmoothing", "Shadow smoothing over frames", 0.95f, 0.0f, 0.95f, 0.05f, 0 },
    { "ShadowSharpestCm", "Sharpest shadow edge, cm", 0.3f, 0.0f, 5.0f, 0.1f, 0 },
    { "ShadowCasterReach", "Softening counted for casters up to, m", 80.0f, 10.0f, 300.0f, 10.0f, 0 },
    { "ShadowFarBudget", "Kept shadows: most objects a frame while redrawn", 400.0f, 50.0f, 4000.0f, 50.0f, 0 },
    { "Lighting", "Lighting model", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SurfaceReflectance", "Surfaces' own reflectance (1 = 4%, real stone)", 0.6f, 0.0f, 3.0f, 0.1f, 0 },
    { "SkyReflections", "Sky reflected by rough surfaces", 0.6f, 0.0f, 3.0f, 0.1f, 0 },
    { "Roughness", "Surface roughness (x the game's)", 1.0f, 0.3f, 1.5f, 0.05f, 0 },
    { "Relief", "Relief: small shadows and cavities from normal maps", 1.0f, 0.0f, 2.0f, 0.1f, 0 },
    { "ReliefDepth", "Relief depth (x)", 1.2f, 0.2f, 5.0f, 0.1f, 0 },
    { "ReliefReachCm", "Relief reach, cm", 12.0f, 2.0f, 40.0f, 1.0f, 0 },
    { "ReliefWalls", "Relief on walls (x, brick, stone)", 3.7f, 0.0f, 5.0f, 0.1f, 0 },
    { "Parallax", "Parallax: depth on roads and pavements", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "ParallaxDepthCm", "Parallax depth, cm", 3.0f, 0.5f, 15.0f, 0.5f, 0 },
    { "ParallaxFadeM", "Parallax up to, m", 30.0f, 5.0f, 100.0f, 5.0f, 0 },
    { "ParallaxWallsCm", "Parallax on buildings, cm (heights from normal maps)", 1.5f, 0.0f, 10.0f, 0.25f, 0 },
    { "ShadowMaskHalf", "Shadow mask at half resolution (faster; edges kept)", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SkipGameShadows", "The game's own shadow maps only past ours (faster)", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SunPath", "Sun path", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SunEdgeDeg", "Sun: light fades over its last deg", 0.5f, 0.0f, 20.0f, 0.1f, 0 },
    { "MoonShadows", "Night light", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "ClockShift", "Clock: shift, h (06:00 = the game's sun comes on)", 0.0f, -12.0f, 12.0f, 0.25f, 0 },
    { "SunriseHour", "Sunrise at", 3.75f, 0.0f, 12.0f, 0.25f, 0 },
    { "SunsetHour", "Sunset at", 24.0f, 12.0f, 24.0f, 0.25f, 0 },
    { "SunNoonDeg", "Sun: height at noon, deg", 50.0f, 10.0f, 89.0f, 1.0f, 0 },
    { "SunTurnDeg", "Sun: path turned around the sky, deg", 0.0f, -180.0f, 180.0f, 5.0f, 0 },
    { "SunColour", "Sun: colour", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "MoonLight", "Moon: brightness", 0.05f, 0.0f, 2.0f, 0.05f, 0 },
    { "SunPathDebug", "Debug: the sun's paths on the screen and a sky map", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "NightEV", "Night: brightness of the picture, EV (with LOOK on)", 0.0f, -4.0f, 1.0f, 0.25f, 0 },
    { "SkyNight", "Night: the sky darkens with our sun (not the game's)", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SunLowDim", "Sun: dimmer when low (strength ~ sin(height)^this)", 1.3f, 0.0f, 3.0f, 0.1f, 0 },
    { "HazeDawn", "Haze at sunrise (x the haze)", 0.373f, 0.0f, 5.0f, 0.1f, 0 },
    { "HazeDawnHours", "Haze: the dawn's thins over, h", 2.5f, 0.25f, 8.0f, 0.25f, 0 },
    { "HazeDay", "Haze by day (x the haze)", 0.35f, 0.0f, 3.0f, 0.05f, 0 },
    { "HazeNight", "Haze at night (x the haze)", 0.0f, 0.0f, 3.0f, 0.05f, 0 },
    { "MoonHeightDeg", "Moon: height, deg", 35.0f, 5.0f, 85.0f, 1.0f, 0 },
    { "MoonTurnDeg", "Moon: direction, deg (0 = over the sun's noon)", 0.0f, -180.0f, 180.0f, 5.0f, 0 },
    { "MoonDriftDeg", "Moon: moves over the night, deg", 20.0f, 0.0f, 120.0f, 1.0f, 0 },
    { "LampGroup", "Group", 0.0f, 0.0f, 255.0f, 1.0f, 0 },
    { "LampGroupOn", "  its lamps", 1.0f, 0.0f, 2.0f, 1.0f, 0 },   // (2.2.0-dev.213: 2 always on)
    { "LampGroupHue", "  colour: hue (0 red, 30 orange, 60 yellow, 210 blue)", 36.0f, 0.0f, 360.0f, 5.0f, 0 },
    { "LampGroupSat", "  colour: saturation (0 white)", 0.6f, 0.0f, 1.0f, 0.05f, 0 },
    { "LampGroupPower", "  brightness", 1.95f, 0.0f, 40.0f, 0.05f, 0 },
    { "LampGroupRadius", "  light reaches, m (0 = the Lamps' radius)", 0.0f, 0.0f, 150.0f, 1.0f, 0 },   // (2.2.0-dev.430: 60 -> 150)
    { "LampGroupReach", "  lit up to, m from the camera (0 = the Lamps')", 0.0f, 0.0f, 1500.0f, 25.0f, 0 },
    { "LampGroupGlow", "  glow in the air (haze)", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "LampsMax", "Lamps a frame, at most (fewer: faster)", 256.0f, 16.0f, 256.0f, 16.0f, 0 },
    { "SsrRay", "Reflections: ray length, m (up walls and towers)", 380.0f, 20.0f, 500.0f, 10.0f, 0 },
    { "SsrSky", "Reflections: our sky where the screen has none", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "WetOther", "Wet ground: pavements, roofs, tiles (x the roads')", 1.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "SsrSmooth", "Noise: reflections smoothed", 0.0f, 0.0f, 2.0f, 1.0f, 0 },
    { "SsrClamp", "Noise: reflections' bright dots cut (x spread; 0 = off)", 2.0f, 0.0f, 6.0f, 0.5f, 0 },
    { "SsrHistory", "Noise: reflections blended over frames (x)", 1.0f, 0.0f, 1.5f, 0.1f, 0 },
    { "SsrJitter", "Noise: reflection rays jittered (1.46: on: the history smooths them)", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "WetBumps", "Noise: wet stones' relief kept in reflections", 0.1f, 0.0f, 1.0f, 0.05f, 0 },
    { "SpecAA", "Noise: anti-shimmer (highlights and bumpy reflections)", 0.0f, 0.0f, 4.0f, 0.25f, 0 },
    { "WetLightGloss", "Noise: wet gloss for the game's own lights", 0.7f, 0.0f, 0.95f, 0.05f, 0 },
    { "WetSharp", "Wet ground: reflections' sharpness (1 = a mirror)", 0.8f, 0.4f, 1.0f, 0.05f, 0 },
    { "SsrClip", "Noise: reflections' history kept (x this frame's spread; more: steadier, less: no ghosts)", 1.25f, 0.25f, 4.0f, 0.25f, 0 },
    { "PuddleBig", "Puddles, big and matte (as the game's own): how much", 1.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "PuddleBigSize", "  their size (more: wider)", 0.75f, 0.0f, 1.0f, 0.05f, 0 },
    { "PuddleBigGloss", "  their sharpness (0.95 = a mirror)", 0.6f, 0.3f, 0.95f, 0.05f, 0 },
    { "SsrEarly", "Reflections: of the scene before the game's effects (no headlight halos over cars)", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "PuddleBigWater", "  water in them (0 = just damp: darker, a faint sheen; 1 = standing water)", 0.8f, 0.0f, 1.0f, 0.05f, 0 },
    { "PuddleSize", "  their size (more: wider)", 0.1f, 0.0f, 1.0f, 0.05f, 0 },
    { "PuddleGloss", "  their sharpness (0.95 = a mirror)", 0.95f, 0.3f, 0.95f, 0.05f, 0 },
    { "PuddleWater", "  water in them (0 = just damp: darker, a faint sheen; 1 = standing water)", 1.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "ShadowSunStep", "Shadows: far maps drawn again as the sun moves (x the step; less: smoother, costs more)", 0.3f, 0.1f, 1.0f, 0.05f, 0 },
    { "ShadowCityMap", "Shadows: buildings out of the game's view still cast (the city's height map)", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "ShadowOnly", "Shadows (test): only one of our maps everywhere it reaches (1 red near .. 4 yellow far), no help from the others", 0.0f, 0.0f, 4.0f, 1.0f, 0 },
    { "SkyOcclusionCosine", "Sky occlusion: cosine-weighted (GTAO): low horizons darken less", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "AOMultiBounce", "AO: light bounced in the corner (bright surfaces darken less)", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "AOBitmask", "AO: visibility bitmask (thin posts, rails cast no solid shade)", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "ReflSkyBright", "Reflected sky (off screen): brightness x", 1.0f, 0.0f, 3.0f, 0.05f, 0 },
    { "ReflSkySource", "Reflected sky (off screen): source (debug)", 0.0f, 0.0f, 3.0f, 1.0f, 0 },
    { "ReflSkyMatch", "Reflected sky: probe matched to the seen sky's colour", 1.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "ReflSkyLevel", "Reflected sky: the seen sky follows the sky's brightness", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "AntiAliasing", "Anti-aliasing: ours (FXAA 3.11, ~0.3 ms; the game's own off then)", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "AASoftness", "Anti-aliasing: softness inside textures (0 sharp .. 1 soft)", 0.5f, 0.0f, 1.0f, 0.05f, 0 },
    { "PaintClearCoat", "Car paint: clear coat, sharpness", 0.6f, 0.0f, 1.0f, 0.05f, 0 },   // (2.2.0-dev.292: P27.x, the new paint's coat glint: a = lerp(0.12, 0.02, x))
    { "PaintSoft", "Car paint: metallic sheen", 0.4f, 0.0f, 1.0f, 0.05f, 0 },   // (2.2.0-dev.292: P27.y, the new paint's flakes' broad lobe)
    { "PaintFlakes", "Car paint: flake sparkle", 0.6f, 0.0f, 1.0f, 0.05f, 0 },   // (2.2.0-dev.292: P27.z, the new paint's flakes one by one)
    { "CarRainDrops", "Rain on the player's car: on, how thick the drops sit (0 off)", 0.7f, 0.0f, 1.0f, 0.05f, 0 },
    // 1.81: the drops' behaviour (carrain.inc)
    { "CarRainLanding", "Rain on the car: how much lands (x: drops a second and how thick they may sit)", 3.0f, 0.2f, 3.0f, 0.1f, 0 },
    { "CarRainSlide", "Rain on the car: how readily drops run (x: the paint holds them less)", 0.9f, 0.3f, 3.0f, 0.1f, 0 },
    { "CarRainSpeed", "Rain on the car: how fast a running drop goes (x)", 0.6f, 0.3f, 3.0f, 0.1f, 0 },
    { "CarRainTrail", "Rain on the car: a run's wet track lasts (seconds)", 0.5f, 0.5f, 20.0f, 0.5f, 0 },
    { "CarRainSize", "Rain on the car: drop size (x)", 1.0f, 0.5f, 2.0f, 0.05f, 0 },
    { "CarRainWind", "Rain on the car: the air pushes drops back when driving (x)", 1.0f, 0.0f, 3.0f, 0.1f, 0 },
    { "CarRainDry", "Rain on the car: how fast drops dry after the rain (x)", 1.0f, 0.0f, 20.0f, 0.5f, 0 },
    // 1.82: the weather (weather.inc)
    { "Weather", "Weather: on (drives the sky, the wet ground, the puddles, the haze, the car's rain)", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "WeatherRain", "Weather: rain now, by hand (0 none .. 1 heavy)", 0.6f, 0.0f, 1.0f, 0.05f, 0 },
    { "WeatherClouds", "Weather: clouds, by hand (0 clear .. 1 storm; rain closes them in)", 0.35f, 0.0f, 1.0f, 0.05f, 0 },
    { "WeatherAuto", "Weather: changes by itself (clear .. heavy rain and back)", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "WeatherPhase", "Weather: minutes a phase (by itself)", 5.0f, 0.5f, 60.0f, 0.5f, 0 },
    { "WeatherSoak", "Weather: minutes of rain to soak the ground", 1.5f, 0.1f, 20.0f, 0.1f, 0 },
    { "WeatherDry", "Weather: minutes to dry after the rain", 8.0f, 0.5f, 120.0f, 0.5f, 0 },
    { "WeatherPuddles", "Weather: minutes of rain to fill the puddles", 4.0f, 0.5f, 60.0f, 0.5f, 0 },
    { "WeatherFog", "Weather: fog (thicker haze)", 0.0f, 0.0f, 1.0f, 0.05f, 0 },
    // 1.83: rain falling, the wind (rainfall.inc, weather.inc)
    { "Rain", "Rain falling: streaks (x; how hard: the weather's rain)", 1.0f, 0.0f, 3.0f, 0.1f, 0 },
    { "RainLength", "Rain falling: streaks' length (x: the eye's blur)", 1.0f, 0.2f, 3.0f, 0.1f, 0 },
    { "RainDropSize", "Rain falling: drops' size (x)", 3.0f, 0.5f, 3.0f, 0.1f, 0 },
    { "RainSplashes", "Rain falling: splashes on the ground (x)", 1.0f, 0.0f, 3.0f, 0.1f, 0 },
    { "RainRipples", "Rain falling: rings on puddles (x)", 0.6f, 0.0f, 3.0f, 0.1f, 0 },
    { "Wind", "Wind: strength, m/s (the rain slants, the car's drops blown)", 4.314f, 0.0f, 25.0f, 0.5f, 0 },
    { "WindDir", "Wind: blows towards, degrees (0 = +z)", 240.0f, 0.0f, 360.0f, 5.0f, 0 },
    { "WindGusts", "Wind: gusts (0 steady .. 1 gusty)", 0.62f, 0.0f, 1.0f, 0.05f, 0 },
    { "WindStorm", "Wind: + m/s in heavy rain (the weather)", 2.0f, 0.0f, 20.0f, 0.5f, 0 },
    // 1.84
    { "RainSpeed", "Rain falling: how fast the drops fall (x)", 1.358f, 0.3f, 2.0f, 0.05f, 0 },
    { "UnderCarDark", "Reflections: no sky under the player's car (its dark patch in puddles)", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "LensDrops", "Rain on the camera's lens (drops that slide, merge, blow off)", 3.0f, 0.0f, 3.0f, 0.1f, 0 },
    { "LensDropSize", "Rain on the camera's lens: drop size (x)", 1.6f, 0.3f, 3.0f, 0.1f, 0 },
    { "LensDropsOn", "Rain on the camera's lens: on / off", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 1.86
    { "WindLeaves", "Wind: trees' leaves sway (x; 0 off)", 3.0f, 0.0f, 3.0f, 0.1f, 0 },   // 1.87 (wind.inc)
    { "WindFlutter", "Wind: leaves flutter (x; 0 off)", 3.0f, 0.0f, 3.0f, 0.1f, 0 },
    { "RainBright", "Rain falling: how well the streaks are seen (x)", 1.0f, 0.2f, 3.0f, 0.1f, 0 },          // 1.88
    { "CarDropsVisible", "Rain on the car: how well the drops are seen (x)", 1.3f, 0.5f, 4.0f, 0.1f, 0 },
    { "RainHeadlights", "Rain falling: lit in the player's headlights (x)", 0.5f, 0.0f, 3.0f, 0.1f, 0 },
    { "SkyOvercastSun", "Sky: the sun through a thick cloud deck (overcast, storm; 1 as before)", 0.0f, 0.0f, 1.0f, 0.05f, 0 },   // 1.89
    { "WeatherKind", "Weather: now / go to (by itself: it walks on from it)", 0.0f, 0.0f, 17.0f, 1.0f, 0 },   // (dev.371: 12 -> 17 kinds)
    { "WeatherChange", "Weather: a change takes, minutes (the clouds; the rain in half)", 2.0f, 0.2f, 20.0f, 0.2f, 0 },
    { "GameReflOurSky", "Reflections: the game's own (windows, walls) in our sky's colour (0: its time of day)", 1.0f, 0.0f, 1.0f, 0.05f, 0 },   // 1.94
    // 1.96: the quality preset, the menu's view, the sections' switches (sections.inc)
    { "Quality", "Quality (what the costly settings are)", 0.0f, 0.0f, 5.0f, 1.0f, 0 },   // 2.2.0-dev.466: 5 = EXTREME
    { "MenuAdvanced", "Menu", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SecSunMoon", "Section: sun & moon", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SecSky", "Section: sky & clouds", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SecWeather", "Section: weather", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SecShadows", "Section: shadows", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SecAO", "Section: ambient occlusion & bounce light", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SecAir", "Section: air", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SecReflections", "Section: reflections", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SecWet", "Section: wet roads & puddles", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SecMaterials", "Section: materials", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SecLamps", "Section: street lamps", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SecCarLights", "Section: car lights", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SecRain", "Section: rain effects", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SecWind", "Section: wind", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SecLook", "Section: colour", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    // 1.96f: the clouds' march made cheaper (sky.inc): longer steps far off, fewer light samples, out when opaque
    { "SkyFast", "Clouds faster (0 as before, 2 most)", 1.0f, 0.0f, 2.0f, 1.0f, 0 },
    // 1.96g: the 1-pixel white rims on things' edges (reflections): the edge-on pixels' grazing Fresnel off (NewLook.hlsl PS_SSRApply)
    { "SsrEdges", "No white rims on edges", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    // 1.96j: the street lamps cheaper at night (NewLook.hlsl: PS_Tiles, LampShade, LampVis)
    { "LampTileDepth", "Lamps cut per tile by depth (faster)", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "LampShadowMin", "Lamp shadows skipped under, share", 0.2f, 0.0f, 0.2f, 0.01f, 0 },
    // 1.96n: a test (not saved as a look): one part of our sky left out, to see what it costs (sky.inc, skyrefl.inc)
    { "SkyTest", "Sky test: 1 march 2 shad 3 probe 4 tint 5 game", 0.0f, 0.0f, 5.0f, 1.0f, 0 },   // (1.98h: 6 is SkyViews)
    // 1.97a: grass on the lawns (grass.inc); stage 1: the lawns found (view 38)
    { "Grass", "Grass on the lawns", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // (1.98b: off by default: costly, put aside; 1.98: the blades only, the lawns found always)
    // 1.97g: the blades (grass.inc)
    { "GrassDist", "Grass distance, m", 100.0f, 5.0f, 100.0f, 5.0f, 0 },
    { "GrassDensity", "Grass density", 5.0f, 0.25f, 6.0f, 0.25f, 0 },
    { "GrassHeight", "Grass height", 0.8f, 0.3f, 2.5f, 0.1f, 0 },
    // 1.98: below 100 % resolution the sharp reflections' detail rebuilt at full size (PS_SSRSharp)
    { "ReflectionSharp", "Reflections below 100 %: sharp detail rebuilt at full size", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    // 1.98f: a test (as SkyTest): one part of the sun pass left out, for the pass profile (NewLook.hlsl: P34.x, PerfT)
    { "PerfTest", "Perf test: 1 2 relief 3 4 5 lamps 6 bounce 7-10 lamps", 0.0f, 0.0f, 30.0f, 1.0f, 0 },   // (2.2.0-dev.272: to 30: 23, 24 settable in the ini too)   // (2.2.0-dev.87: 7 the 4 strongest hard, 8 no screen ray, 9 no hard map shadow, 10 no lamp specular)
    // 1.98h: the sky in the game's other views (its reflections; sky.inc SkyBeforeDraw)
    { "SkyViews", "Sky in the game's reflections", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // (1.98c: 2, a march per view, out: heavy, it shook)   // (1.98j: 1: our clouds there ~1 ms)
    // 1.98q: the game's eye adaptation weakened (ExpoAdapt): 1 the game's, 0 a slow average only
    { "EyeAdapt", "Eye adaptation (1 = the game's)", 1.0f, 0.0f, 1.0f, 0.05f, 0 },
    // 1.98v: the light under a thick deck (overcast, storm: NewLook.hlsl ovUp): x its brightness (the game's sky's mean x 1.6)
    { "SkyOvercastLight", "Sky: light under a thick deck", 0.55f, 0.0f, 2.0f, 0.05f, 0 },
    // 1.98c: a test (the cars' colours under a deck): each value takes one suspect out (out before a release)
    { "CarTest", "Test: cars (1 glint, 2 cube, 3 tint, 4 fog, 5 cars' sun ratio, 6 sky light, 7 untouched)", 0.0f, 0.0f, 7.0f, 1.0f, 0 },
    // 1.98c: the cars' own care in our sun pass (found by OnCar): the smoothed sun shadow on the paint, less AO and
    // contact shadow, no relief, less blue in the shade, the deck's light by brightness only; 0: as the world (the
    // default: hardly seen, ~4 FPS, the user; by day the traffic then not followed, the shader looks for no car)
    { "CarCare", "Cars: their own corrections (shadow, AO, sky light)", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    // 1.98c: our own eye adaptation (autoexpo.inc)
    { "AeMode", "Eye adaptation", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "AeStrength", "Ours: follows the scene (0 fixed, 1 as the game)", 0.65f, 0.0f, 1.0f, 0.05f, 0 },
    { "AeSpeed", "Ours: speed", 4.0f, 0.2f, 4.0f, 0.1f, 0 },
    { "AeDayEV", "Ours: by day, EV", 0.3f, -3.0f, 3.0f, 0.1f, 0 },
    { "AeNightEV", "Ours: at night, EV", -1.3f, -3.0f, 4.0f, 0.1f, 0 },
    { "AeDeckEV", "Ours: under a thick deck, EV", -1.2f, -2.0f, 2.0f, 0.1f, 0 },
    { "AeAnchor", "Ours: a clear day's metered level (learned)", -5.111f, -40.0f, 40.0f, 0.1f, 0 },
    // 1.98c: the game's own cloud layers under ours (sky.inc; 0: none)
    { "SkyGameLayers", "Sky: the game's own clouds", 0.0f, 0.0f, 1.0f, 0.05f, 0 },
    // 1.98c: the river: our reflections on it (water.inc); the far mountains lit by our sun
    { "WaterReflect", "River: our reflections on it", 1.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "WaterRipple", "  its waves in them", 0.35f, 0.0f, 1.0f, 0.05f, 0 },
    { "FarSunOurs", "Far mountains lit by our sun", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SkyProbeSpeed", "  their sky: how fast it follows (1 slow, 6 every face each frame)", 2.0f, 1.0f, 6.0f, 1.0f, 0 },
    { "CarCubeMiss", "Car paint: the city round it where a reflection leaves the screen", 1.0f, 0.0f, 1.0f, 0.05f, 0 },
    // 1.98c: finishes for the player's car's paint (our reflections' pass, on the paint mask: water.inc)
    { "PaintFinish", "Player's car: paint finish", 0.0f, 0.0f, 8.0f, 1.0f, 0 },
    { "PaintFinishStrength", "  its strength", 1.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "PaintFinishHue", "  its colour (0: the car's own; then round the colour wheel)", 0.48f, 0.0f, 1.0f, 0.02f, 0 },
    { "PaintFinishBright", "  its colour's brightness, %", 63.0f, 1.0f, 150.0f, 1.0f, 0 },
    { "PaintFinishSat", "  its colour's saturation", 1.0f, 0.0f, 1.0f, 0.05f, 0 },
    // 1.98c: the grass's debug (the blades see-through): what the picture holds at each stage (grass.inc)
    { "GrassDebug", "Grass: debug view", 0.0f, 0.0f, 16.0f, 1.0f, 0 },
    // 1.98c: the first ring's radius (the near blades at the full density; each next ring twice as far, half as dense)
    { "GrassNear", "  full detail to, m", 15.0f, 10.0f, 50.0f, 5.0f, 0 },
    { "HalfChecker", "Sky occl., bounce: over 2 frames", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.1.0 (292): their samples over 2 frames (dev.1: the half-res pass on the checkerboard)
    { "SsrChecker", "Reflections: rays over 2 frames", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.1.0 (293): the reflections' rays on it
    { "SkyCloudHalf", "Clouds: march over 2 frames", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.1.0 (294): sky.inc, half the march a frame
    { "SunLean", "Sun pass: lean shader", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.1.0 (295): PS_Sun without the debug views / lamps
    { "AirMerge", "Reflections + air: one pass", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.1.0 (296): PS_SSRAir
    { "SunMaskHalf", "Sun mask: taps over 2 frames", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.1.0 (297): 8 of its 16 taps a frame
    { "ReliefSky2", "Relief sky: 2 directions", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.1.0 (298): relief's sky part, 2 of 4
    { "SsrEarlyOut", "Reflections: skip dry walls early", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.1.0 (299): SsrNone before Wetness
    { "SsrApplyOne", "Reflections at 100%: no blur", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.1.0 (300): the apply's own texel
    { "SkyKeepColour", "Sky: colour kept when bright", 1.0f, 0.0f, 1.0f, 0.1f, 0 },   // 2.1.0 (301): sky.inc SkyKeepHue
    { "PuddleByTexture", "Puddles: by ground texture", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.1.0 (302): NewLook_puddles.txt (grass.inc)
    { "PuddleMaxSlope", "Puddles: max slope, degrees", 5.0f, 0.0f, 30.0f, 1.0f, 0 },   // 2.1.0 (303): RN5.xy (0: any)
    { "PuddleLowGround", "Puddles: gather in low ground", 1.0f, 0.0f, 2.0f, 0.25f, 0 },   // 2.1.0 (304): RN5.z, LowGround
    { "SsrNoGraze", "Reflections: no road in the road", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.1.0 (305): P39.w & 8, SsrRay
    { "PuddleRim", "Puddles: soaked ground round them", 0.4f, 0.0f, 1.6f, 0.1f, 0 },   // 2.1.0 (306): RN5.w (was 1.6, a ring)
    { "Season", "Season: 0 sum 1 aut 2 win 3 spring", 0.0f, 0.0f, 3.0f, 1.0f, 0 },   // (2.2.0-dev.200: + 3 spring)              // 2.1.0 (307): season.inc
    { "AutumnLeaves", "Autumn: trees' leaves turned", 0.9f, 0.0f, 1.0f, 0.05f, 0 },     // (308)
    { "AutumnStillGreen", "Autumn: trees still green", 0.25f, 0.0f, 1.0f, 0.05f, 0 },   // (309)
    { "AutumnLawns", "Autumn: lawns dried", 0.7f, 0.0f, 1.0f, 0.05f, 0 },              // (310)
    { "AutumnFallen", "Autumn: fallen leaves", 0.6f, 0.0f, 1.5f, 0.05f, 0 },           // (311)
    { "AutumnRoadLeaves", "Autumn: fallen leaves on roads", 0.3f, 0.0f, 1.0f, 0.05f, 0 },   // (312)
    { "AutumnAwayFromTrees", "Autumn: leaves away from trees", 0.15f, 0.0f, 1.0f, 0.05f, 0 },   // dev.20 (313): SN1.z
    { "AutumnFalling", "Autumn: leaves falling", 1.0f, 0.0f, 3.0f, 0.1f, 0 },                  // (314): SN2.z, VS_Leaf
    { "AutumnThrownUp", "Autumn: leaves thrown up by car", 1.0f, 0.0f, 2.0f, 0.1f, 0 },        // (315): SN2.w
    { "AutumnWhirls", "Autumn: leaf whirls", 1.0f, 0.0f, 2.0f, 0.1f, 0 },                       // dev.21 (316): SN4.z
    { "AutumnUnderTrees", "Autumn: leaves under trees", 1.5f, 0.0f, 4.0f, 0.1f, 0 },            // dev.22b (317): SDr[24].w, SnFallenD
    { "AutumnDebug", "Autumn: debug view", 0.0f, 0.0f, 1.0f, 1.0f, 0 },                         // dev.22c (318): SN6.x, PS_Season
    { "AutumnRange", "Autumn: fallen leaves distance", 150.0f, 20.0f, 400.0f, 10.0f, 0 },        // dev.22g (319): SN6.y, PS_Season
    { "WinterSnow", "Winter: snow on the ground", 0.85f, 0.0f, 1.0f, 0.05f, 0 },                 // dev.23 (320): SN6.w
    { "WinterSnowRoads", "Winter: snow on roads", 0.3f, 0.0f, 1.0f, 0.05f, 0 },                  // (321): SN7.x
    { "WinterSnowTrees", "Winter: snow on trees", 0.7f, 0.0f, 1.0f, 0.05f, 0 },                  // (322): SN7.y
    { "WinterSnowfall", "Winter: snowfall", 1.0f, 0.0f, 3.0f, 0.1f, 0 },                         // (323): SN7.z, VS_Leaf
    { "AutumnDetail", "Autumn: leaf detail distance", 2.0f, 0.5f, 6.0f, 0.1f, 0 },               // dev.23e (324): SN7.w, PS_Season
    // dev.24 (325..343): DroneCam's settings (version.dll; its own ini: not saved in ours, sections.inc DcPull / DcPush)
    { "DC_Enabled", "DroneCam on", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "DC_SmoothDriftIn", "Drift: camera goes in, s", 0.15f, 0.02f, 1.0f, 0.01f, 0 },
    { "DC_SmoothDriftOut", "Drift: camera comes out, s", 0.25f, 0.02f, 1.5f, 0.01f, 0 },
    { "DC_HandbrakeMemory", "Drift: handbrake memory, s", 0.6f, 0.0f, 2.0f, 0.1f, 0 },
    { "DC_DriftFollow", "Drift: swing to the travel", 0.2f, 0.0f, 1.0f, 0.05f, 0 },
    { "DC_DroneFreq", "Drone: catch-up speed, Hz", 0.8f, 0.1f, 5.0f, 0.05f, 0 },
    { "DC_DroneDamping", "Drone: damping (1 no overshoot)", 0.65f, 0.2f, 2.0f, 0.05f, 0 },
    { "DC_DroneVelMatch", "Drone: keeps up with speed", 0.97f, 0.5f, 1.0f, 0.005f, 0 },
    { "DC_DroneMaxLag", "Drone: max sway, m", 4.0f, 0.1f, 15.0f, 0.1f, 0 },
    { "DC_DroneVertFreq", "Drone: vertical catch-up, Hz", 0.5f, 0.05f, 5.0f, 0.05f, 0 },
    { "DC_DroneVertUp", "Drone: may float up, m", 1.0f, 0.0f, 5.0f, 0.05f, 0 },
    { "DC_DroneVertDown", "Drone: may sink, m", 0.3f, 0.0f, 5.0f, 0.05f, 0 },
    { "DC_DroneAimSmooth", "Drone: aim lag, s", 0.12f, 0.0f, 1.0f, 0.01f, 0 },
    { "DC_DroneBank", "Drone: bank per m/s2", 0.25f, -1.0f, 1.0f, 0.01f, 0 },
    { "DC_DroneBankMax", "Drone: max bank, deg", 6.0f, 0.0f, 20.0f, 0.5f, 0 },
    { "DC_DroneTurbulence", "Drone: air wobble, m", 0.04f, 0.0f, 0.3f, 0.005f, 0 },
    { "DC_DroneTurbulenceRot", "Drone: wobble turn, deg", 0.2f, 0.0f, 2.0f, 0.02f, 0 },
    { "DC_MinCarDistance", "Never closer to the car, m", 4.0f, 1.0f, 10.0f, 0.1f, 0 },
    { "DC_CrashMode", "Crash: 0 game, 1 drone, 2 replay", 2.0f, 0.0f, 2.0f, 1.0f, 0 },   // (2.2.0-dev.516: 0..2, DroneCam 1.1.1)
    // dev.24c (344..352): the drone's presets (DroneCam 0.24 writes their values) and the pilot (RealDrone)
    { "DC_DronePreset", "Drone preset", 2.0f, 0.0f, 3.0f, 1.0f, 0 },
    { "DC_DronePilot", "Pilot: how much a person flies it", 0.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "DC_PilotOrbitLag", "Pilot: late round turns, s", 0.7f, 0.05f, 3.0f, 0.05f, 0 },
    { "DC_PilotCatchUp", "Pilot: catch-up time, s", 0.5f, 0.1f, 3.0f, 0.05f, 0 },
    { "DC_PilotMaxAccel", "Pilot: drone max accel, m/s2", 25.0f, 2.0f, 80.0f, 1.0f, 0 },
    { "DC_PilotResponse", "Pilot: drone response, s", 0.30f, 0.02f, 1.5f, 0.02f, 0 },
    { "DC_PilotAimLag", "Pilot: camera turn lag, s", 0.25f, 0.02f, 1.5f, 0.01f, 0 },
    { "DC_PilotTurnRate", "Pilot: fastest turn, deg/s", 150.0f, 20.0f, 720.0f, 10.0f, 0 },
    { "DC_PilotMaxOff", "Pilot: car off the aim, deg", 10.0f, 2.0f, 40.0f, 1.0f, 0 },
    { "DC_PilotLeash", "Pilot: pushes harder past, m", 3.0f, 0.5f, 30.0f, 0.5f, 0 },   // dev.24e (353)
    // dev.25 (354..357): the cop scene (DroneCam 0.29): a pursuit starts, slow motion, the camera on the cop
    { "DC_CopScene", "Cop scene: pursuit starts", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "DC_CopSlowMo", "Cop scene: game speed at slowest", 0.3f, 0.05f, 1.0f, 0.05f, 0 },
    { "DC_CopSceneTime", "Cop scene: length, s", 2.8f, 1.5f, 8.0f, 0.1f, 0 },
    { "DC_CopFov", "Cop scene: zoom (FOV), deg", -8.0f, -40.0f, 20.0f, 1.0f, 0 },
    // dev.26 (358..364): more of the cop scene (DroneCam 0.33)
    { "DC_CopSlowIn", "Cop scene: slowing down, s", 0.55f, 0.1f, 3.0f, 0.05f, 0 },
    { "DC_CopSlowOut", "Cop scene: back to normal, s", 0.8f, 0.1f, 3.0f, 0.05f, 0 },
    { "DC_CopAim", "Cop scene: look at car..cop", 0.8f, 0.0f, 1.0f, 0.05f, 0 },
    { "DC_CopRise", "Cop scene: camera up, m", 1.2f, 0.0f, 6.0f, 0.1f, 0 },
    { "DC_CopBack", "Cop scene: camera back, m", 1.5f, -3.0f, 8.0f, 0.1f, 0 },
    { "DC_CopMaxDist", "Cop scene: cop nearer than, m", 60.0f, 5.0f, 300.0f, 5.0f, 0 },
    { "DC_CopCooldown", "Cop scene: replay after, s", 30.0f, 0.0f, 300.0f, 5.0f, 0 },
    // dev.27 (365..369): the nitro look (DroneCam 0.34 sets how much, our grading draws it)
    { "DC_NitroFx", "Nitro look: blue, colour fades", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "DC_NitroFxBlue", "Nitro look: blue", 0.5f, 0.0f, 1.0f, 0.05f, 0 },
    { "DC_NitroFxDesat", "Nitro look: colour gone", 0.6f, 0.0f, 1.0f, 0.05f, 0 },
    { "DC_NitroFxIn", "Nitro look: build-up, s", 1.5f, 0.05f, 10.0f, 0.05f, 0 },
    { "DC_NitroFxOut", "Nitro look: fade back, s", 0.8f, 0.05f, 10.0f, 0.05f, 0 },
    // dev.28 (370, 371): its contrast, its darker edges (DroneCam 0.35)
    { "DC_NitroFxContrast", "Nitro look: more contrast", 0.25f, 0.0f, 1.0f, 0.05f, 0 },
    { "DC_NitroFxVignette", "Nitro look: darker edges", 0.4f, 0.0f, 1.0f, 0.05f, 0 },
    // dev.29 (372..375): the nitro dolly zoom (DroneCam 0.36)
    { "DC_NitroDolly", "Nitro zoom: closer + wider FOV", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "DC_NitroDollyFov", "Nitro zoom: FOV added, deg", 18.0f, 0.0f, 60.0f, 1.0f, 0 },
    { "DC_NitroDollyIn", "Nitro zoom: build-up, s", 1.2f, 0.05f, 10.0f, 0.05f, 0 },
    { "DC_NitroDollyOut", "Nitro zoom: back, s", 0.8f, 0.05f, 10.0f, 0.05f, 0 },
    // dev.30 (376, 377): the instant nitro (the game's nitrous punch): its effects stronger, quicker (DroneCam 0.37)
    { "DC_NitroPunchPower", "Instant nitro: effects x", 1.35f, 0.5f, 2.0f, 0.05f, 0 },
    { "DC_NitroPunchIn", "Instant nitro: build-up, s", 0.3f, 0.05f, 3.0f, 0.05f, 0 },
    // dev.31 (378, 379): the instant nitro's wait, the effects' curve (DroneCam 0.38)
    { "DC_NitroPunchDelay", "Instant nitro: delay, s", 0.4f, 0.0f, 2.0f, 0.05f, 0 },
    { "DC_NitroCurve", "Nitro effects: late strength", 1.4f, 1.0f, 4.0f, 0.1f, 0 },
    // dev.32 (380..388): the shakes (DroneCam 0.39)
    { "DC_SpeedShakeCm", "Speed shake, cm", 1.2f, 0.0f, 20.0f, 0.1f, 0 },
    { "DC_SpeedShakeRot", "Speed shake: aim, deg", 0.25f, 0.0f, 5.0f, 0.05f, 0 },
    { "DC_SpeedShakeFrom", "Speed shake: from, km/h", 150.0f, 0.0f, 500.0f, 10.0f, 0 },
    { "DC_SpeedShakeFull", "Speed shake: full at, km/h", 300.0f, 10.0f, 600.0f, 10.0f, 0 },
    { "DC_NitroBuzzCm", "Nitro buzz, cm", 1.0f, 0.0f, 20.0f, 0.1f, 0 },
    { "DC_NitroBuzzRot", "Nitro buzz: aim, deg", 0.3f, 0.0f, 5.0f, 0.05f, 0 },
    { "DC_ImpactShakeCm", "Hit shake, cm", 25.0f, 0.0f, 200.0f, 1.0f, 0 },
    { "DC_ImpactShakeRot", "Hit shake: aim, deg", 3.0f, 0.0f, 20.0f, 0.5f, 0 },
    { "DC_ImpactFlash", "Hit flash (white)", 0.5f, 0.0f, 1.0f, 0.05f, 0 },
    // dev.33 (389..391): the idle camera (DroneCam 0.40); 392: the menu's language (lang.inc)
    { "DC_IdleCam", "Idle camera (instead of the game's)", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "DC_IdleCamAfter", "Idle camera: after, s", 30.0f, 5.0f, 600.0f, 5.0f, 0 },
    { "DC_IdleShotTime", "Idle camera: a shot, s", 7.0f, 2.0f, 30.0f, 0.5f, 0 },
    { "Language", "Language / Язык", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    // dev.36 (393..396): the idle camera's shots (DroneCam 0.43)
    { "DC_IdleHeight", "Idle camera: height, x", 1.0f, 0.1f, 3.0f, 0.1f, 0 },
    { "DC_IdleDistance", "Idle camera: distance, x", 1.0f, 0.3f, 3.0f, 0.1f, 0 },
    { "DC_IdleFov", "Idle camera: FOV, deg", 0.0f, -40.0f, 40.0f, 1.0f, 0 },
    { "DC_IdleLookHeight", "Idle camera: aim height, m", 0.0f, -1.5f, 2.0f, 0.1f, 0 },
    // dev.37 (397..404): tail-light trails (DroneCam 0.46 records, trail.inc draws)
    { "DC_TailTrails", "Tail-light trails", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "DC_TrailLength", "Trails: length, m", 6.0f, 0.5f, 80.0f, 0.5f, 0 },   // (dev.40: a length)
    { "DC_TrailBright", "Trails: brightness", 4.0f, 0.0f, 30.0f, 0.5f, 0 },
    { "DC_TrailLightWidth", "Trails: light width, m", 0.3f, 0.02f, 1.5f, 0.02f, 0 },   // (dev.39: the light's shape)
    { "DC_TrailAfter", "Trails: after the nitro, s", 0.6f, 0.0f, 5.0f, 0.1f, 0 },   // (dev.38: only on nitro)
    { "DC_TrailLightRear", "Trails: lights back, m", 2.3f, -1.0f, 5.0f, 0.05f, 0 },   // (dev.38: on the car itself)
    { "DC_TrailLightApart", "Trails: lights apart (each), m", 0.68f, 0.0f, 1.5f, 0.02f, 0 },
    { "DC_TrailLightUp", "Trails: lights height, m", 0.68f, -1.0f, 3.0f, 0.02f, 0 },
    // dev.41 (405..407): four lights (two a side), round ones
    { "DC_TrailLightsPerSide", "Trails: lights a side", 1.0f, 1.0f, 2.0f, 1.0f, 0 },
    { "DC_TrailLightPairGap", "Trails: a pair's gap, m", 0.24f, 0.0f, 1.0f, 0.02f, 0 },
    { "DC_TrailLightTall", "Trails: light height (size), m", 0.07f, 0.01f, 1.0f, 0.01f, 0 },
    // dev.53 (408..410): when the streaks come and go
    { "DC_TrailDelay", "Trails: start after, s", 0.0f, 0.0f, 5.0f, 0.05f, 0 },
    { "DC_TrailFadeIn", "Trails: fade in, s", 0.15f, 0.0f, 5.0f, 0.05f, 0 },
    { "DC_TrailFadeOut", "Trails: fade out, s", 0.3f, 0.0f, 5.0f, 0.05f, 0 },
    // dev.54 (411..414): tyre smoke (smoke.inc)
    { "TyreSmoke", "Tyre smoke (ours)", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SmokeAmount", "Smoke: amount", 1.0f, 0.0f, 4.0f, 0.1f, 0 },
    { "SmokeSize", "Smoke: size", 1.0f, 0.3f, 3.0f, 0.1f, 0 },
    { "SmokeLife", "Smoke: lasts, s", 5.0f, 1.0f, 15.0f, 0.5f, 0 },
    { "SmokeLight", "Smoke: brightness", 0.5f, 0.05f, 2.0f, 0.05f, 0 },   // dev.55 (415)
    // dev.58 (416..420): the nitro plate (plate.inc)
    { "NitroPlate", "Nitro plate", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "NitroPlateSize", "Nitro plate: size", 1.0f, 0.4f, 3.0f, 0.1f, 0 },
    { "NitroPlateBright", "Nitro plate: brightness", 1.0f, 0.1f, 4.0f, 0.1f, 0 },
    { "NitroPlateHold", "Nitro plate: stays, s", 2.0f, 0.0f, 10.0f, 0.5f, 0 },
    { "NitroPlateSway", "Nitro plate: swing", 1.0f, 0.0f, 3.0f, 0.1f, 0 },
    { "NitroPlateHue", "Nitro plate: hue", 0.0f, 0.0f, 1.0f, 0.02f, 0 },   // dev.58h (421, 422)
    { "NitroPlateSat", "Nitro plate: saturation", 1.0f, 0.0f, 2.0f, 0.05f, 0 },
    { "TrafficPaths", "Traffic paths", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // dev.58l (423, 424): trafficviz.inc
    { "TrafficPathsSecs", "Traffic paths: seconds", 20.0f, 3.0f, 25.0f, 1.0f, 0 },
    { "TrafficPathsLanes", "Traffic paths: the lanes", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // dev.58p (425)
    { "AeHighlights", "Ours: keeps the bright part (the sky) from white", 0.7f, 0.0f, 1.0f, 0.05f, 0 },   // dev.58w (426): autoexpo.inc
    // 2.2.0 (427, 428): DroneCam's photo camera (its free camera: the ' key); (429..437) the photo mode (photo.inc)
    { "DC_FreeCamSmooth", "Camera: glide time, s", 0.25f, 0.02f, 3.0f, 0.05f, 0 },
    { "DC_FreeCamSpeed", "Camera: speed, m/s (also the wheel)", 12.0f, 1.0f, 100.0f, 1.0f, 0 },
    { "PhotoDof", "Depth of field", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "PhotoAperture", "Aperture, f/", 2.8f, 0.7f, 22.0f, 0.1f, 0 },
    { "PhotoFocus", "Focus, m (0 = the car)", 0.0f, 0.0f, 500.0f, 0.5f, 0 },
    { "PhotoBlur", "Motion blur (car sharp)", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "PhotoShutter", "Shutter, 1/s", 60.0f, 2.0f, 2000.0f, 1.0f, 0 },
    { "PhotoStreak", "Longest streak, % screen", 12.0f, 1.0f, 40.0f, 1.0f, 0 },
    { "PhotoHideHud", "Hide the game's HUD", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "PhotoPanel", "Panel with the values", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "PhotoBlurMax", "Biggest DOF blur, px", 24.0f, 4.0f, 64.0f, 1.0f, 0 },
    { "BounceRays", "Bounce light: rays (quality)", 16.0f, 8.0f, 24.0f, 8.0f, 0 },   // 2.2.0 (438)
    { "DC_FreeCamGlide", "Camera: smooth (glides)", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0 (439..441): DroneCam's; 0 plain, as before
    { "DC_FreeCamFollow", "Camera: follows the car", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "DC_FreeCamTime", "Game speed (when not stopped)", 1.0f, 0.02f, 1.0f, 0.02f, 0 },
    { "DC_FreeCamPhoto", "Photo mode (with the free camera)", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0 (442): the panel, the HUD, the effects
    { "DC_FreeCamFreeze", "Stopped time: game speed", 0.0005f, 0.0f, 0.01f, 0.0001f, 0 },   // 2.2.0 dev.3 (443): at 0 the game draws no new picture
    { "BakedLamps", "Game's baked lamps", 1.0f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.24 (444): skyrefl.inc; 0 only our lamps
    { "BakedLampsCh", "Baked light channels", 0.0f, 0.0f, 63.0f, 1.0f, 0 },   // 2.2.0-dev.27 (445): which of GLI's 4 channels it dims too (1 2 4 8); dev.28: 0 by default (GLI.x dims the windows too)
    { "DbgSkipPS", "Debug: skip pixel shader N", 0.0f, 0.0f, 2047.0f, 1.0f, 0 },   // 2.2.0-dev.33 (446): dbgskip.inc
    { "DbgSkipVS", "Debug: skip vertex shader N", 0.0f, 0.0f, 2047.0f, 1.0f, 0 },   // 2.2.0-dev.33 (447)
    { "GameRoadLamps", "Game's road lamps", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.34 (448): its spot light volumes (GameLampOf 2)
    { "GameWallLamps", "Game's park & wall lamps", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.34 (449): its point light volumes (GameLampOf 1)
    { "RoadBaked", "Road's baked light", 1.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "GameLampHalos", "Game's lamp halos", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.38 (451): its halo sprites (PS code hash b2dd1d22)
    { "GameLampBeams", "Game's lamp beams", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.38 (452): its light cones in the air (PS f922023d, a VFX)
    { "LampBeam", "Lamp glow: cone", 1.0f, 0.0f, 4.0f, 0.1f, 0 },   // 2.2.0-dev.43 (453): our spots' cone in the air (P38.z)
    { "LampHalo", "Lamp glow: halo", 1.0f, 0.0f, 4.0f, 0.1f, 0 },   // 2.2.0-dev.43 (454): the halo round a spot's / sign's own shape (P38.w)
    { "LampHaloSize", "Lamp glow: halo size, m", 0.6f, 0.1f, 3.0f, 0.1f, 0 },
    { "LampGameKnock", "Lamp out when game's is gone", 1.0f, 0.0f, 2.0f, 1.0f, 0 },   // (2.2.0-dev.51: 0 off, 1 the breakable ones (Ctrl+B, Shift+N), 2 + any at the game's road lamps)
    { "LampFarReach", "  red (cheap light) up to, m", 400.0f, 0.0f, 1000.0f, 25.0f, 0 },
    { "LampShadowDist", "Screen shadows up to, m", 60.0f, 20.0f, 400.0f, 10.0f, 0 },
    { "GameNearLights", "Game's near lamp lights", 1.0f, 0.0f, 2.0f, 1.0f, 0 },   // (2.2.0-dev.60: 2 = off only where our map lamps are: traffic lights etc. kept)
    { "BakedLampMaps", "Game's lamp light maps", 1.0f, 0.0f, 2.0f, 1.0f, 0 },
    { "LampShadowSmall", "Lamp shadows: small objects", 1.0f, 0.0f, 2.0f, 1.0f, 0 },   // (2.2.0-dev.383: 2 = test: the nearer cascades only, not the widest)
    { "LampScreenWithMap", "Screen shadow with a map, m", 0.0f, 0.0f, 3.0f, 0.25f, 0 },
    { "LampShadowBlur", "Lamp shadow blur up close", 4.0f, 1.0f, 12.0f, 1.0f, 0 },
    { "LampShadowFitting", "Lamp shadow: own fitting, m", 0.35f, 0.1f, 1.5f, 0.05f, 0 },
    { "LampCarShadows", "Lamp shadows of cars", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.67 (465): a lamp with a shadow map: the screen ray too, only the cars' paint stops it (the maps have no cars) -> LampMisc.w
    { "LampShadowCache", "Lamp shadow maps kept on disk", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "LampScreenDetail", "Screen shadow detail (map-checked)", 3.0f, 0.0f, 8.0f, 0.5f, 0 },
    { "LampDetailDist", "Lamp full detail up to, m", 60.0f, 10.0f, 120.0f, 5.0f, 0 },   // 2.2.0-dev.70 (468): the lamps' levels of detail by the camera's distance D: soft map shadows < D, screen rays (detail, cars) < 2 D, the sun pass's own shadow of the strongest lamp < D (beyond: the lamp pass's), the glow's occlusion 4 points < D, 2 < 3 D, 1 beyond, a spot's glow 16 / 8 / 4 steps -> LampMisc.x
    { "LampCutoff", "Lamp light cut-off (dim tails)", 0.0007f, 0.0f, 0.01f, 0.0001f, 0 },   // 2.2.0-dev.70 (469): a lamp's light at a point under this (irradiance) is left out (faded in over 2x): its BRDF and shadow not worked out -> LampMisc2.x   // 2.2.0-dev.68 (467): a lamp with a shadow map: the screen ray's shadow only where its map is in shadow too (x this: how much of the map's shade lets it in; 0 off) -> LampMisc.z   // 2.2.0-dev.67 (466): finished faces (drawn within 40 m) saved in NewLook_lampshadows\, loaded when the lamp comes back   // 2.2.0-dev.64 (464): the shadow maps' near plane: nothing this near the lamp casts (its glass globe, its head: a lamp inside its globe had no light)   // 2.2.0-dev.63 (463): the soft shadows' widest penumbra, texels of the lamp's map (was 12: near the camera they smeared, some almost went)   // 2.2.0-dev.62 (462): a lamp with a shadow map: its screen ray this long (0 none: its map's shadow only; a thin post next to the pixel made a false block)   // 2.2.0-dev.61 (461): the casters of every sun cascade, not only the widest (posts, poles: the game leaves small things out of it)   // 2.2.0-dev.58 (460): its LightmapLights textures: 0 none, 1 as the game, 2 not on the ground (roads, pavements, terrain: the pools flashing in near the camera)   // 2.2.0-dev.54 (459): its point lights lit near the camera (batches of 4, LightKindOf 1, and the objects' own): 0 off (before: only with BakedLamps < 0.5)   // 2.2.0-dev.53 (458): LampShadows (by the screen) this far from the camera (was 60 fixed) -> LampScr.w   // 2.2.0-dev.51 (457): beyond LampReach: light only, no shadows / zones / glow (0 = none)   // 2.2.0-dev.47 (456): a map lamp at a game lamp goes dark when the game no longer draws it (knocked down)   // 2.2.0-dev.43 (455): (P5.z)   // 2.2.0-dev.38 (450): matpom.inc: the light the game bakes in the road (its VS's TEXCOORD5) x this
    { "LampScreenMode", "Lamp screen shadows: mode", 1.0f, 0.0f, 2.0f, 1.0f, 0 },   // 2.2.0-dev.73 (470): a lamp with a shadow map: 0 the map only (+ cars), 1 the map + the screen's detail inside its shadow (LampScreenDetail), 2 the old way: the whole screen ray x the map -> LampMisc2.y
    { "Thermal", "Thermal vision", 0.0f, 0.0f, 4.0f, 1.0f, 0 },
    { "LampGroupPriority", "  priority (0 never out, 1 last .. 5 first)", 2.0f, 0.0f, 5.0f, 1.0f, 0 },   // 2.2.0-dev.79 (472): the selected group's (Preset.prio): with many lamps, which are left out (LampsMax) or simplified (LampFullCount) first
    { "LampFullCount", "Lamps at full quality, at most", 24.0f, 0.0f, 256.0f, 4.0f, 0 },
    { "LampGroupStatic", "  static shadows (kept between frames)", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.80 (474): the selected group's (Preset.stat): its lamps' map shadows kept (tLsHist), worked out again every LampStaticRefresh frames
    { "LampStaticRefresh", "Static lamps: shadows redone every N frames", 4.0f, 1.0f, 4.0f, 1.0f, 0 },   // 2.2.0-dev.80 (475): 1 = off (every frame)   // 2.2.0-dev.79 (473): the strongest this many (by brightness here x priority) keep soft shadows / the glow's 4 points; the rest the map's hard shadow, 1 point (0 = all full)
    // 2.2.0-dev.91: the wet car (476 .. 479)
    { "CarMist", "Rain on the car: fine mist and damp film (x)", 1.0f, 0.0f, 2.0f, 0.05f, 0 },   // (476) the sprayer-fine beads up close, the damp film (the paint a little darker, a soft sheen); 0 off
    { "CarGlassFog", "Rain on the car: misted glass (x)", 1.0f, 0.0f, 2.0f, 0.05f, 0 },          // (477) the glass milky with the fine wet; clear where a drop sits or ran
    { "CarRainTrack", "Rain on the car: a run's bead track lasts (s)", 40.0f, 0.0f, 120.0f, 5.0f, 0 },   // (478) the path a drop ran: wiped of the mist, a chain of beads; later drops follow it
    { "CarRainStick", "Rain on the car: drops stick and jerk (x)", 1.0f, 0.0f, 2.0f, 0.05f, 0 },     // (479) the paint's pinning spots: a drop stops, fills, breaks loose; and leaves water behind
    { "CarOvercast", "Cars: keep their sky light under a thick deck", 1.0f, 0.0f, 2.0f, 0.05f, 0 },   // (2.2.0-dev.109: up to 2: over 1 brighter than the clear sky's light, the user wanted lighter)
    { "CarRainSpeedHits", "Rain on the car: more drops hit at speed (x)", 1.0f, 0.0f, 3.0f, 0.1f, 0 },   // 2.2.0-dev.101 (481): the rain met faster: more drops land (the front most, by the flux), more room for them; 0 = by the flux alone   // 2.2.0-dev.95 (480): the deck's ratio (deck / clear sky light, by the game's cube) not on cars: their sky light is our probe's, dark under a deck already (a white car went grey, the user); 0 = as before
    { "CarDropsFar", "Rain on the car: drops seen from afar (x)", 2.0f, 1.0f, 4.0f, 0.1f, 0 },   // 2.2.0-dev.102 (482): far away (a pixel over ~1.2 .. 6 mm) a drop drawn up to this much bigger (its density's share x its square): they melted into the pixel at the chase camera; 1 = true size
    { "CarDropsFarMax", "Rain on the car: far drops at most (px)", 1.0f, 0.2f, 4.0f, 0.1f, 0 },   // (2.2.0-dev.105: in the screen's pixels, was mm: 2 mm hid them far away again, the user)   // 2.2.0-dev.104 (483): CarDropsFar grows a drop up to this radius (big ones not grown past it; never shrunk): x3-4 made 2.8 mm drops huge far away, the user
    { "GameReflDeck", "Reflections: the game's own under a thick deck (x)", 0.8f, 0.2f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.106 (484): their brightness at a full deck (was 0.45 fixed: the whole picture and the cars too dark under an overcast sky, the user); 1 = not darker
    { "CarSkyProbe", "Cars: their paint reflects our sky (0: the game's)", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.107 (485): the game's car cube (a clear day's sky) swapped for our sky probe (1.98n); the probe exists only with Reflections > 0: 0 -> 0.05 darkened the car at once (the user)
    { "ReflSkyLift", "Reflected sky: as bright as the sky seen (0: the probe's own)", 1.0f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.108 (486): the sky probe brightened to the seen sky (its haze, the deck's glow: the probe is the sky's draw without them, darker: a white car grey, the user); only ever brighter, up to x4
    { "CarDropsGrip", "Rain on the car: drops cling to the paint (0: slippery)", 0.6f, 0.0f, 1.0f, 0.05f, 0 },
    { "LampShadowReuse", "Lamps: reuse half-res shadow", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.116 (488): the sun pass takes the lamp pass's shadow of a pixel's strongest lamp where its 4 texels agree (only the penumbra worked out again) -> LampMisc2.z
    { "LampSoftShadows", "Lamps: soft shadows per pixel", 4.0f, 1.0f, 4.0f, 1.0f, 0 },
    { "LampGlowEvery", "Lamp glow: made every N frames", 2.0f, 1.0f, 4.0f, 1.0f, 0 },
    { "ProfileOnly", "Pass profile: only this part", 0.0f, 0.0f, 16.0f, 1.0f, 0 },   // 2.2.0-dev.132 (491): Ctrl+Shift+B measures only this section's items (0 all, 1..14 a section, 15 the grass)
    { "ProfileScenes", "Pass profile: day / night", 0.0f, 0.0f, 2.0f, 1.0f, 0 },     // 2.2.0-dev.132 (492): 0 both, 1 day only, 2 night only
    { "GrassTrail", "  tyre trail lasts, s", 60.0f, 0.0f, 600.0f, 10.0f, 0 },          // 2.2.0-dev.132 (493): the grass the player's tyres pressed down rises back over this; 0 off   // 2.2.0-dev.125 (490): the map lamps' glow in the air made every N frames, carried to the view between (the headlights' beam every frame); 1 = every frame, as before   // 2.2.0-dev.116 (489): of the 4 strongest lamps of a pixel, this many get the soft shadow (the others the map's hard one) -> LampMisc2.w   // 2.2.0-dev.112 (487): held harder, run slower, stop and stick again (stick-slip): they slid as if on ice, the user
    { "MapLink", "Lamp map page link", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.144 (494): tools\lampmap.html reads where you are and the lamps from 127.0.0.1:27060 (maplink.inc)
    { "SkyCloudDist", "Sky: cloud reach, km", 20.0f, 5.0f, 60.0f, 1.0f, 0 },          // 2.2.0-dev.166 (495): sky.inc SK14.x, none past it (the last 28 % fading); was ~30-60 km
    { "SkyCloudBase", "Sky: cloud base, m", 1500.0f, 500.0f, 4000.0f, 100.0f, 0 },    // 2.2.0-dev.166 (496): sky.inc SK14.y (was 1500 fixed)
    { "SkyCloudThick", "Sky: cloud layer thickness, m", 3500.0f, 800.0f, 6000.0f, 100.0f, 0 },   // 2.2.0-dev.166 (497): sky.inc SK14.z (was 3500 fixed)
    { "LampFarGlowTo", "Far glow: up to, m", 2000.0f, 0.0f, 4000.0f, 100.0f, 0 },          // 2.2.0-dev.167 (498): the map lamps' far glow points (FarGlowDraw) out to this; 0 off
    { "LampFarGlow", "Far glow: strength", 1.0f, 0.0f, 4.0f, 0.1f, 0 },                   // 2.2.0-dev.167 (499)
    { "LampZones", "Lamps: out where the game has none", 1.0f, 0.0f, 1.0f, 1.0f, 0 },      // 2.2.0-dev.167 (500): map lamps with nothing of the game's round them (outside its zones) go out (ProbeReadBack)
    { "FarCones", "Far cones: 0 off, 1-3 quality", 1.0f, 0.0f, 3.0f, 1.0f, 0 },        // 2.2.0-dev.170 (501): the spot lamps' beams far off (PS_FarCone): 1 simple, 2 soft, 3 best
    { "FarConesK", "Far cones: strength", 1.0f, 0.0f, 4.0f, 0.1f, 0 },                   // 2.2.0-dev.170 (502)
    { "FarConesFrom", "Far cones: from, m", 150.0f, 30.0f, 1000.0f, 10.0f, 0 },          // 2.2.0-dev.175 (503): the far cones start here (fading in over 20 %; near: the lamps' own beams)
    { "LampDebug", "Debug: lamp state (x-ray dots)", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "LampHiddenYield", "Lamps hidden by walls give way", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "LampBandNear", "Lamp priority: near band, m", 80.0f, 10.0f, 400.0f, 10.0f, 0 },        // 2.2.0-dev.181 (506): every lamp nearer first (cut only when these alone overfill the list)
    { "LampBandMid", "Lamp priority: middle band to, m", 250.0f, 20.0f, 1000.0f, 10.0f, 0 },  // 2.2.0-dev.181 (507): then these; further ones only into what room is left
    { "LampBandMidOff", "Middle band off if near over N", 0.0f, 0.0f, 256.0f, 8.0f, 0 },
    { "LampDistOnly", "Lamp priority: distance only", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "LampHiddenR", "Hidden test: sphere up to, m", 15.0f, 3.0f, 60.0f, 1.0f, 0 },
    { "LampOutOfView", "Lamps out of view: reach x", 0.5f, 0.1f, 1.0f, 0.05f, 0 },        // 2.2.0-dev.186 (511): a lamp out of the view (behind, aside) counts with its light sphere this many times as big         // 2.2.0-dev.184 (510): the light sphere tested against the scene's depth (505) at most this big: smaller, more lamps found hidden       // 2.2.0-dev.182 (509): the list by distance from the camera alone (hidden ones last): the groups' priorities, brightness and the bands not used     // 2.2.0-dev.181 (508): more lamps than this in the near band: the middle band ranks as the far (0 never)   // 2.2.0-dev.179 (505): a lamp whose light sphere is behind the scene (the tiles' depth, read back) ranks x0.02 in the list        // 2.2.0-dev.177 (504): a dot on every map lamp in reach, through walls: green in the list, yellow cut (no room: cheap), red beyond reach (cheap), grey out, blue hidden (dev.183: colours)
    { "LampViewMargin", "Lamps: view margin round, deg", 20.0f, 0.0f, 60.0f, 1.0f, 0 },
    { "MoonMaskQuarter", "Night: moon shadow mask 1/4 size", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "LampSoftShare", "Lamp soft shadows: min share", 0.15f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.194 (514): a lamp giving under this share of the pixel's lamp light: the map's hard shadow (2 reads), not the soft (12)
    { "LampSoftDist", "Lamp soft shadows up to, m", 60.0f, 5.0f, 200.0f, 5.0f, 0 },
    { "FarDeckSky", "Far mountains: light, overcast", 0.55f, 0.0f, 1.5f, 0.05f, 0 },   // (dev.196: the far scenery's whole light, in the sun pass too)   // 2.2.0-dev.195 (516): the far backdrop's sky light x this under a thick deck (its sun: SkyOvercastSun's share)
    { "FarDeckFog", "Far mountains: fog, overcast", 0.6f, 0.0f, 1.0f, 0.05f, 0 },
    { "FarDeckFogLight", "Far mountains: fog brightness", 1.0f, 0.1f, 3.0f, 0.05f, 0 },
    { "SkyAurora", "Sky: northern lights", 1.0f, 0.0f, 5.0f, 0.1f, 0 },               // 2.2.0-dev.197 (519): sky.inc Aurora, SK15.y; clear nights
    { "SkyAuroraColour", "  colour: green/violet/red/rainbow", 1.0f, 0.0f, 3.0f, 1.0f, 0 },   // 2.2.0-dev.197 (520): SK15.z
    { "SkyAuroraSpeed", "  their motion", 1.0f, 0.0f, 6.0f, 0.1f, 0 },                // 2.2.0-dev.197 (521): SK15.w
    { "SkyMilkyWay", "Sky: Milky Way", 1.0f, 0.0f, 5.0f, 0.1f, 0 },                   // 2.2.0-dev.197 (522): sky.inc MilkyWay, SK15.x
    { "SkyAuroraHigh", "  from north's edge to overhead", 0.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "MoonGlow", "Moon: glow round it", 1.0f, 0.0f, 5.0f, 0.1f, 0 },                 // 2.2.0-dev.198 (524): sky.inc SK16.y
    { "MoonHalo", "Moon: 22 deg ring", 0.5f, 0.0f, 5.0f, 0.1f, 0 },                   // 2.2.0-dev.198 (525): SK16.z
    { "SkyTurn", "Sky: stars turn with the hours", 1.0f, 0.0f, 1.0f, 1.0f, 0 },       // 2.2.0-dev.198 (526): SK16.w
    { "SpringBlossom", "Spring: blossom on the trees", 1.0f, 0.0f, 1.0f, 0.05f, 0 },        // 2.2.0-dev.200 (527): SN0.y in spring
    { "SpringBloomShare", "Spring: share of trees in bloom", 0.6f, 0.0f, 1.0f, 0.05f, 0 },  // (528): SN0.z
    { "SpringFlowers", "Spring: flowers on the lawns", 0.7f, 0.0f, 2.0f, 0.05f, 0 },        // (529): SN8.z
    { "SpringPetals", "Spring: petals on the ground", 0.6f, 0.0f, 1.5f, 0.05f, 0 },         // (530): SN1.x
    { "SpringPetalsAir", "Spring: petals in the air", 1.0f, 0.0f, 3.0f, 0.1f, 0 },          // (531): SN2.z
    { "SpringColours", "  colours: 0 pink 1 white 2 mixed", 2.0f, 0.0f, 2.0f, 1.0f, 0 },    // (532): SN8.y
    { "CarSpray", "Spray from wheels (wet roads)", 1.0f, 0.0f, 3.0f, 0.1f, 0 },             // 2.2.0-dev.202 (533): smoke.inc SprayEmit
    { "SpraySize", "  spray: size", 1.0f, 0.3f, 3.0f, 0.05f, 0 },                          // (534)
    { "SprayLife", "  spray: hangs in the air, s", 2.2f, 0.5f, 6.0f, 0.1f, 0 },            // (535)
    { "SprayTraffic", "  spray: from traffic", 1.0f, 0.0f, 2.0f, 0.1f, 0 },                // (536)
    { "SprayLight", "  spray: brightness", 1.0f, 0.2f, 3.0f, 0.05f, 0 },                   // (537): SmH.z
    { "SprayDrops", "  drops: amount", 1.0f, 0.0f, 3.0f, 0.1f, 0 },        // 2.2.0-dev.209 (538): smoke.inc the drops' rate
    { "SprayDropSize", "  drops: size", 1.0f, 0.3f, 3.0f, 0.05f, 0 },      // (539)
    { "SprayDropVis", "  drops: visibility", 1.0f, 0.0f, 3.0f, 0.05f, 0 },  // (540): their alpha
    { "SprayMist", "  mist: amount", 1.0f, 0.0f, 3.0f, 0.1f, 0 },          // (541): the mist's rate
    { "SprayMistSize", "  mist: size", 1.0f, 0.3f, 3.0f, 0.05f, 0 },       // (542)
    { "SprayMistVis", "  mist: visibility", 1.0f, 0.0f, 3.0f, 0.05f, 0 },  // (543): its alpha
    { "FoliageMatte", "Foliage: matte (no glass shine)", 1.0f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.212 (544): foliage.inc
    { "FoliageSheen", "  foliage: roughness", 1.0f, 0.0f, 2.0f, 0.05f, 0 },               // (545): the matte code 1 - 0.12 x this   // 2.2.0-dev.197 (523): SK16.x   // 2.2.0-dev.196 (518): the deck's fog on the far scenery x this          // 2.2.0-dev.195 (517): that much more of the fog's colour on it under a thick deck   // 2.2.0-dev.194 (515): beyond: hard (also the strongest at full size); capped by LampDetailDist   // 2.2.0-dev.191 (513): at night (our maps for the moon) the shadow mask at a quarter of the frame's size, not half: the moon's light is faint, its shadows soft   // 2.2.0-dev.188 (512): added to the view's half angle: a lamp past it counts as out of the view (LampOutOfView)
    { "LampOnBy", "Lamps switch on by", 1.0f, 0.0f, 1.0f, 1.0f, 0 },                 // 2.2.0-dev.213 (546): 1 our sun's height (sunshadow.inc), 0 the game's key light
    { "LampOnSun", "  on when our sun is below, deg", 2.0f, -10.0f, 15.0f, 0.5f, 0 }, // (547): fully on below it, off 5 deg above it
    { "MatteSheen", "Matte surfaces: sky sheen", 0.25f, 0.0f, 1.0f, 0.05f, 0 },       // (548): P43.y: NewLook.hlsl PbrMatteK
    { "AeMaxUp", "Ours: brightens at most, EV", 1.0f, 0.0f, 4.0f, 0.1f, 0 },          // (549): autoexpo.inc A2.x: over a clear day's exposure, by day
    { "WetSlope", "  wet: up to slope, deg", 15.0f, 5.0f, 40.0f, 1.0f, 0 },          // 2.2.0-dev.215 (550): rain.inc RN6, NewLook.hlsl WetSlopeK (none 7 deg steeper)
    { "GameParticles", "Game's spray, smoke, dust", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "GameGlows", "Game's glows (cranes, signs)", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "GameBeamsByPlace", "  beams: lamps by our lamp map", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "CarNormalSmooth", "Car paint: smooth the normals", 0.0f, 0.0f, 2.0f, 0.1f, 0 },   // (dev.234: off by default: dark blue streaks on the bonnet, the user)   // 2.2.0-dev.225 (554): P43.w: NewLook.hlsl NSmooth
    { "SprayTrafficCarry", "  traffic: carried along", 1.0f, 0.0f, 1.0f, 0.05f, 0 },   // (dev.227: 1, as before dev.225: the user)
    { "CarVolume", "Car paint: volume (sky from above)", 1.0f, 0.0f, 2.0f, 0.05f, 0 },   // 2.2.0-dev.226 (556): P44.x
    { "CarGlint", "Car paint: clear coat sun glint", 1.0f, 0.0f, 3.0f, 0.05f, 0 },       // (557): P44.y
    { "CarCoatSky", "Car paint: sky in the clear coat", 0.5f, 0.0f, 2.0f, 0.05f, 0 },     // (558): P44.z
    { "SprayPlayerCarry", "  your car: carried along", 1.4f, 0.0f, 1.8f, 0.05f, 0 },   // 2.2.0-dev.227 (559): smoke.inc g_spCarry (1 = dev.224's)
    { "CarAO", "Car paint: screen AO strength", 0.3f, 0.0f, 1.0f, 0.05f, 0 },         // 2.2.0-dev.227 (560): P44.w
    { "CarShadowSoft", "Car paint: sun shadow smoothing", 1.0f, 0.0f, 2.0f, 0.1f, 0 },   // 2.2.0-dev.229 (561): P45.x
    { "StarFilter", "Star filter: rays from bright spots", 0.0f, 0.0f, 3.0f, 0.05f, 0 },   // 2.2.0-dev.234 (562..567): grade.inc Gr8 / Gr9, PS_Grade
    { "StarLength", "  star: ray length, % screen", 10.0f, 2.0f, 40.0f, 1.0f, 0 },
    { "StarRays", "  star: rays", 6.0f, 2.0f, 8.0f, 2.0f, 0 },
    { "StarRainbow", "  star: rainbow along the rays", 0.6f, 0.0f, 1.0f, 0.05f, 0 },
    { "StarAngle", "  star: turned, deg", 15.0f, 0.0f, 90.0f, 1.0f, 0 },
    { "StarThreshold", "  star: from brightness", 0.8f, 0.4f, 1.0f, 0.02f, 0 },   // 2.2.0-dev.225 (555): smoke.inc SprayEmitOne   // 2.2.0-dev.223 (553): FxKind        // 2.2.0-dev.219 (552): the halo / beam shaders' additive draws with a texture not listed       // (551): the halo shader's draws not listed in NewLook_halos.txt
    { "StarCar", "  star: on cars, x", 5.0f, 0.0f, 10.0f, 0.5f, 0 },   // 2.2.0-dev.238 (568): Gr9.z (dev.241: after StarThreshold: put before it, it took 567, the threshold read 5)
    { "StarGlow", "  star: glow round the glints", 0.5f, 0.0f, 3.0f, 0.05f, 0 },   // 2.2.0-dev.244 (569): Gr9.w, PS_StarAdd
    { "LensStreaks", "Smeared lens: streaks, all lights", 0.0f, 0.0f, 3.0f, 0.05f, 0 },   // 2.2.0-dev.245 (570..576): grade.inc StarRun
    { "LensStreakLength", "  smear: length, % screen", 60.0f, 10.0f, 100.0f, 1.0f, 0 },
    { "LensStreakRays", "  smear: rays", 4.0f, 2.0f, 8.0f, 2.0f, 0 },
    { "LensStreakAngle", "  smear: turned, deg", 8.0f, 0.0f, 90.0f, 1.0f, 0 },
    { "LensStreakThreshold", "  smear: from brightness", 0.6f, 0.05f, 1.0f, 0.01f, 0 },   // (dev.246: down to 0.05, the user)
    { "LensStreakWidth", "  smear: width", 1.0f, 0.0f, 4.0f, 0.1f, 0 },
    { "LensStreakRainbow", "  smear: rainbow", 0.15f, 0.0f, 1.0f, 0.05f, 0 },
    { "StarFullRes", "Stars / smear / burst: full res", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.246 (577..583)
    { "CarBurst", "Car lights: ray burst", 0.0f, 0.0f, 3.0f, 0.05f, 0 },
    { "CarBurstRays", "  burst: rays", 12.0f, 4.0f, 16.0f, 2.0f, 0 },
    { "CarBurstLength", "  burst: length, % screen", 12.0f, 2.0f, 40.0f, 1.0f, 0 },
    { "CarBurstThreshold", "  burst: from brightness", 0.4f, 0.1f, 1.0f, 0.01f, 0 },   // (dev.248: 0.5: the headlights ~0.6; dev.249: 0.4, only inside the headlights' discs now)
    { "CarBurstGlow", "  burst: glow", 1.0f, 0.0f, 3.0f, 0.05f, 0 },
    { "CarBurstRainbow", "  burst: rainbow", 0.5f, 0.0f, 1.0f, 0.05f, 0 },
    { "StarWhere", "  star: where: all/cars/not lamps", 0.0f, 0.0f, 2.0f, 1.0f, 0 },   // 2.2.0-dev.247 (584): grade.inc StarMaskLamps
    { "CarBurstDebug", "  burst: show the headlights' discs", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.249 (585)
    { "TyrePBR", "Tyres: own rubber look (PBR), x", 1.0f, 0.0f, 2.0f, 0.1f, 0 },   // 2.2.0-dev.254 (586): P45.y, NewLook.hlsl TyreHere
    { "TyreDryGloss", "  tyres: dry gloss", 0.40f, 0.0f, 0.9f, 0.02f, 0 },   // 2.2.0-dev.254 (587): P45.z
    { "TyreWet", "  tyres: wet in the rain, x", 1.0f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.254 (588): P45.w
    { "LampCarFull", "  cars: lamp light at full size", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.257 (589): LampMisc4.z, NewLook.hlsl LampSurfAt
    { "TyreBlack", "  tyres: blackness", 0.0f, -1.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.261 (590): P46.x, NewLook.hlsl TyreAlbK
    { "BakeScan", "Bake: record surfaces (drive)", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.264 (591): SurfScanDraw, NewLook_bake\scan.bin for NewLookBake.exe
    { "LampBaked", "Lamps: baked light", 0.0f, 0.0f, 2.0f, 1.0f, 0 },   // 2.2.0-dev.267 (592): bake.inc, NewLook.hlsl BakeGather (1 on, 2 on + where; dev.268: baked shadows, version 3)
    { "LampPenTiles", "Debug: lamp penumbra / rays", 0.0f, 0.0f, 2.0f, 1.0f, 0 },   // 2.2.0-dev.270 (593): PS_LampsBD, PS_LampPenTint, EnsurePen; dev.271: 2 the screen rays (PS_LampRayTint)
    { "LampTileCone", "Lamp tiles: cut by spot cones", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.274 (594): LampMisc4.w, PS_Tiles (exact: a cut)
    { "LampGlowQuarter", "Lamp glow: at a quarter size", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.274 (595): g_lampGQ at a quarter of the lamp light (else half)
    { "LampBestHalf", "Strongest lamp shadow: half size", 0.0f, 0.0f, 2.0f, 1.0f, 0 },   // 2.2.0-dev.274 (596): LampMisc5.x: PS_LampsB whole, LampSurfAt takes it (1: not on glossy, 2: everywhere)
    { "CarRivulets", "Rain on the car: rivulets, x", 1.0f, 0.0f, 2.0f, 0.1f, 0 },   // 2.2.0-dev.283 (597): P46.y, NewLook.hlsl RivuletAt (carrain.inc g_crChan)
    { "CarRivuletLife", "Rain on the car: rivulets last, s", 60.0f, 5.0f, 300.0f, 5.0f, 0 },   // 2.2.0-dev.283 (598): a 1 mm half width dried in this
    { "CarDropsWander", "Rain on the car: drops wander, x", 1.0f, 0.0f, 1.4f, 0.1f, 0 },   // 2.2.0-dev.283 (599): D10.z, ps_sim: the front's weakest way (0: as before)
    { "CarRivuletWidth", "Rain on the car: rivulet width, x", 1.0f, 0.3f, 3.0f, 0.1f, 0 },   // 2.2.0-dev.283 (600): D10.w, half the drop's radius x it
    { "CarDropsLeave", "Rain on the car: run water loss, x", 1.0f, 0.0f, 3.0f, 0.1f, 0 },   // 2.2.0-dev.284 (601): D11.x, carrain.inc ps_sim: the water a run leaves on a dry path
    { "CarDropsCourse", "Rain on the car: run side steps, x", 1.0f, 0.0f, 2.0f, 0.1f, 0 },   // 2.2.0-dev.286 (602): D11.y, carrain.inc ps_sim: a running drop's own course (its jogs aside)
    { "CarDropsCourseStep", "Rain on the car: side step length", 10.0f, 2.0f, 30.0f, 1.0f, 0 },   // 2.2.0-dev.286 (603): D11.z (mm), how often it chooses its course anew
    { "CarCubeGroundDeck", "Car paint: overcast ground mirror", 0.5f, 0.3f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.290 (604): skyrefl.inc CcMake: the car cube's ground under the deck x this
    { "PaintModel", "Car paint: new model (your car)", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.292 (605): P46.z, NewLook.hlsl PaintNewHere, water.inc (the game's reflection out)
    { "PaintPeel", "Car paint: orange peel", 0.5f, 0.0f, 2.0f, 0.1f, 0 },   // 2.2.0-dev.292 (606): P46.w, PeelN
    { "PaintDeckSides", "Car paint: overcast, sides darker", 0.7f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.294 (607): P42.w, PS_Sun's paint block
    { "PaintPeelSize", "Car paint: orange peel size, mm", 3.0f, 0.5f, 10.0f, 0.5f, 0 },   // 2.2.0-dev.295 (608): P37.w, PeelN, PeelFade
    { "PaintFlakeSparse", "Car paint: sparse sparks (dev.296)", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.297 (609): P47.x, FlakeSparkle / PaintNewLobes
    { "PaintGlow", "Car paint: metallic glow", 0.3f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.297 (610): P47.y, PaintNewLobes
    { "CarDropsSunGlint", "Car rain: drops' sun glint", 0.5f, 0.0f, 2.0f, 0.05f, 0 },   // 2.2.0-dev.307 (611): P48.x
    { "CarDropsWheelGlint", "Car rain: wheel drops' sun glint", 0.35f, 0.0f, 2.0f, 0.05f, 0 },   // 2.2.0-dev.307 (612): P48.y
    { "CarDropsFits", "Car rain: stops and rushes", 1.0f, 0.0f, 3.0f, 0.1f, 0 },   // 2.2.0-dev.307 (613): carrain D11.w
    { "CarDropsSparkle", "Car rain: tiny sparkles", 0.2f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.308 (614): P48.w
    { "SkyHighlight", "Sky: tame its brightest parts", 0.6f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.313 (615): sky.inc SK14.w, SkyKeepHue; dev.315: + the game's sun glare x (1 - 0.65 x it) (sunshadow.inc c[20])
    { "ShadowCasterCache", "Shadows: keep every caster seen", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.318 (616): sunshadow.inc ScAdd / ScFill
    { "ShadowCacheBudget", "Shadows: kept casters a frame", 600.0f, 100.0f, 4000.0f, 100.0f, 0 },   // 2.2.0-dev.318 (617): ScFill
    { "ShadowNoiseInWorld", "Shadows: soft edges fixed in world", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.320 (618): SunShadowCB SD[2].z, NewLook.hlsl WNoise
    { "ShadowEdgeMinTexels", "Shadows: edge smoothing, texels", 1.5f, 0.5f, 4.0f, 0.25f, 0 },   // 2.2.0-dev.321 (619): SunShadowCB SD[3].z, SunMaskAt min disk
    { "ShadowNearKept", "Shadows: near map kept", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.322 (620): sunshadow.inc K0Frame (g_ssK0)
    { "ShadowCarSunSize", "Shadows: sun size on the car", 1.0f, 0.0f, 4.0f, 0.25f, 0 },   // 2.2.0-dev.328 (621): SunShadowCB SX2.x, SunMaskAt penM (car)
    { "ShadowCarSmooth", "Shadows: smoothing on the car", 2.0f, 0.0f, 4.0f, 1.0f, 0 },   // 2.2.0-dev.329 (622): SunShadowCB SX2.y, PS_SunUp (car)
    { "ShadowCarMap", "Shadows: the car's own map", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.331 (623): sunshadow.inc CsFrame, NewLook.hlsl CarMapVis
    { "LampKnockDebug", "Debug: lamp knocks (car boxes)", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.343 (624): trafficviz.inc KnockDbgFill
    { "Lightning", "Lightning: strength (0 off)", 1.0f, 0.0f, 3.0f, 0.1f, 0 },   // 2.2.0-dev.346 (625): lightning.inc -> P49.x, SK18.x
    { "LightningRate", "Lightning: strikes/min in a storm", 3.0f, 0.0f, 20.0f, 0.5f, 0 },   // 2.2.0-dev.346 (626)
    { "LightningTest", "Lightning: a test strike now", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.346 (627): back to 0 at once
    { "LightningBolt", "Lightning: the bolt (0 none)", 1.0f, 0.0f, 3.0f, 0.1f, 0 },   // 2.2.0-dev.347 (628): lightning.inc BoltDraw
    { "LightningThunder", "Lightning: thunder volume (0 off)", 1.0f, 0.0f, 3.0f, 0.05f, 0 },   // 2.2.0-dev.351 (629): thunder.inc
    { "LightningThunderDelay", "Thunder: delay, seconds a km", 1.0f, 0.0f, 3.0f, 0.1f, 0 },   // 2.2.0-dev.353 (630): thunder.inc (real ~2.9)
    { "RainSound", "Rain: sound volume (0 off)", 1.0f, 0.0f, 2.0f, 0.05f, 0 },   // 2.2.0-dev.353 (631): rainsound.inc
    { "ThunderTestClip", "Thunder test: recording number", 0.0f, 0.0f, 15.0f, 1.0f, 0 },   // 2.2.0-dev.356 (632): thunder.inc ThTestTick
    { "ThunderTestPlay", "Thunder test: play it, then next", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.356 (633): back to 0 at once
    { "SoundDebug", "Sound: show what plays", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.362 (634): menuui.inc UiDebugWindow
    { "RainRoofAround", "Rain sound: roof/glass all round", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.363 (635): rainsound.inc
    { "RainLayerLight", "Rain sound: light layer", 1.0f, 0.0f, 3.0f, 0.05f, 0 },   // 2.2.0-dev.363 (636-643): each layer's volume
    { "RainLayerMedium", "Rain sound: medium layer", 1.0f, 0.0f, 3.0f, 0.05f, 0 },
    { "RainLayerHeavy", "Rain sound: heavy layer", 1.0f, 0.0f, 3.0f, 0.05f, 0 },
    { "RainLayerTown", "Rain sound: town background", 1.0f, 0.0f, 3.0f, 0.05f, 0 },
    { "RainLayerAfter", "Rain sound: drops after rain", 1.0f, 0.0f, 3.0f, 0.05f, 0 },
    { "RainLayerTunnel", "Rain sound: tunnel", 1.0f, 0.0f, 3.0f, 0.05f, 0 },
    { "RainLayerTyres", "Rain sound: wet tyres", 1.0f, 0.0f, 3.0f, 0.05f, 0 },
    { "RainLayerCarRoof", "Rain sound: car roof and glass", 1.0f, 0.0f, 3.0f, 0.05f, 0 },
    { "RainLayerPass", "Rain sound: cars passing by", 1.0f, 0.0f, 3.0f, 0.05f, 0 },
    { "RainPassTest", "Rain sound test: a car passing", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.368 (645): back to 0 at once   // 2.2.0-dev.364 (644): rainsound.inc PassByTick
    { "WeatherNext", "Weather: next kind now", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.371 (646-677): weather.inc
    { "WeatherHours", "Weather: phase in game hours", 0.0f, 0.0f, 12.0f, 0.25f, 0 },
    { "WxEdit", "Kind to edit", 1.0f, 1.0f, 17.0f, 1.0f, 0 },
    { "WxKOn", "  comes by itself", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "WxKCloud", "  clouds (0 clear .. 1 storm)", 0.5f, 0.0f, 1.0f, 0.02f, 0 },
    { "WxKRain", "  rain (0 .. 1 heavy)", 0.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "WxKPulse", "  rain comes and goes", 0.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "WxKPulseMin", "  showers: a cycle, minutes", 4.0f, 1.0f, 30.0f, 0.5f, 0 },
    { "WxKDrop", "  drop size (x)", 1.0f, 0.3f, 2.0f, 0.05f, 0 },
    { "WxKFall", "  drops fall speed (x)", 1.0f, 0.3f, 2.0f, 0.05f, 0 },
    { "WxKWind", "  wind (x)", 1.0f, 0.0f, 4.0f, 0.1f, 0 },
    { "WxKGust", "  gusts (x)", 1.0f, 0.0f, 3.0f, 0.1f, 0 },
    { "WxKHaze", "  haze (x)", 1.0f, 0.0f, 4.0f, 0.1f, 0 },
    { "WxKDawn", "  haze at dawn (x)", 1.0f, 0.0f, 4.0f, 0.1f, 0 },
    { "WxKFog", "  fog (0 .. 1)", 0.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "WxKCirrus", "  high feathery clouds (+)", 0.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "WxKType", "  cloud type (flat .. towering)", -0.05f, -0.05f, 1.0f, 0.05f, 0 },
    { "WxKBellies", "  rain bellies (x)", 1.0f, 0.0f, 4.0f, 0.1f, 0 },
    { "WxKSpeed", "  clouds speed (x)", 1.0f, 0.0f, 4.0f, 0.1f, 0 },
    { "WxKWarm", "  sun warmth (+)", 0.0f, -1.0f, 1.0f, 0.05f, 0 },
    { "WxKHazeBlue", "  haze colour: blue (x)", 1.0f, 0.0f, 2.0f, 0.05f, 0 },
    { "WxKBright", "  cloud brightness (x)", 1.0f, 0.3f, 3.0f, 0.05f, 0 },
    { "WxKLight", "  lightning (x)", 1.0f, 0.0f, 3.0f, 0.1f, 0 },
    { "WxKShare", "  how common", 0.08f, 0.0f, 0.5f, 0.01f, 0 },
    { "WxKMinutes", "  how long (x the phase)", 1.0f, 0.1f, 5.0f, 0.1f, 0 },
    { "WxKFrom", "  more often from", 0.0f, 0.0f, 24.0f, 0.5f, 0 },
    { "WxKTo", "  more often until", 0.0f, 0.0f, 24.0f, 0.5f, 0 },
    { "WxKIn", "  then (x)", 1.0f, 0.0f, 10.0f, 0.25f, 0 },
    { "WxKOut", "  at other hours (x)", 1.0f, 0.0f, 5.0f, 0.05f, 0 },
    { "WxKReset", "  this kind: back to defaults", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "WxKGo", "  this kind: go to it now", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "WxKResetAll", "All kinds: back to defaults", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "WxKWetMin", "  ground damp anyway (0..1)", 0.0f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.372 (678-690): weather.inc, a kind's ground
    { "WxKWetMax", "  ground wets up to (0..1)", 1.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "WxKSoak", "  ground soaks in (x speed)", 1.0f, 0.2f, 5.0f, 0.1f, 0 },
    { "WxKDry", "  ground dries (x speed)", 1.0f, 0.2f, 5.0f, 0.1f, 0 },
    { "WxKPudMax", "  puddles fill up to (0..1)", 1.0f, 0.0f, 1.0f, 0.05f, 0 },
    { "WxKPudFill", "  puddles fill (x speed)", 1.0f, 0.2f, 5.0f, 0.1f, 0 },
    { "WxKPudSize", "  small puddles: size (x)", 1.0f, 0.0f, 8.0f, 0.1f, 0 },
    { "WxKBigSize", "  big puddles: size (x)", 1.0f, 0.0f, 2.0f, 0.05f, 0 },
    { "WxKBigAmt", "  big puddles: how many (x)", 1.0f, 0.0f, 2.0f, 0.05f, 0 },
    { "WxKPudWater", "  puddles: water in them (x)", 1.0f, 0.0f, 2.0f, 0.05f, 0 },
    { "WxKWetOther", "  pavements, roofs wet (x)", 1.0f, 0.0f, 2.0f, 0.05f, 0 },
    { "WxKRim", "  soaked rims round puddles (x)", 1.0f, 0.0f, 3.0f, 0.1f, 0 },
    { "WxKWetSharp", "  wet reflections: sharp (x)", 1.0f, 0.5f, 1.5f, 0.05f, 0 },
    { "WeatherTrend", "Weather: keeps its direction", 0.75f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.374 (691): weather.inc WxNextKind
    { "SnowMesh", "Winter: real snow (a mesh)", 1.0f, 0.0f, 1.0f, 1.0f, 0 },        // 2.2.0-dev.376 (692): snowmesh.inc
    { "SnowMeshDepth", "Winter: real snow depth, m", 0.25f, 0.05f, 0.6f, 0.05f, 0 },   // (693)
    { "SnowMeshDist", "Winter: real snow distance, m", 40.0f, 15.0f, 200.0f, 5.0f, 0 },  // (694; dev.377: up to 200: a far level past 56 m)
    { "GrassClumps", "Grass: 0 blades 1 mixed 2 clumps", 1.0f, 0.0f, 2.0f, 1.0f, 0 },          // 2.2.0-dev.384 (695): grass.inc ClEnsure / vsClump (GRASS_PLAN.md)
    { "GrassClumpDensity", "  clumps density", 1.0f, 0.25f, 2.0f, 0.25f, 0 },                 // (696): a clump a cell of 0.35 m / sqrt(this)
    { "GrassBushes", "  bushes among the clumps", 0.3f, 0.0f, 1.0f, 0.1f, 0 },                // (697): x 6 % of the cells where the lawn is wide
    { "GrassClumpLight", "  clumps: light on the shade side", 0.5f, 0.0f, 1.0f, 0.1f, 0 },    // 2.2.0-dev.385 (698): normals drawn to up (1 = lit as the ground)
    { "HueTone", "Tone map: bright colours kept", 0.6f, 0.0f, 1.0f, 0.05f, 0 },               // 2.2.0-dev.391 (699): huetone.inc, PS_HueTone (0 = the game's per channel curve)
    { "HueToneWhite", "  tone map: brightest to white", 0.35f, 0.0f, 1.0f, 0.05f, 0 },        // (700): Hu0.y
    { "NightPurkinje", "Night: dark parts bluer", 0.5f, 0.0f, 1.0f, 0.05f, 0 },               // (701): PS_Grade Gr7.z (x the night's share)
    { "TodWhiteBalance", "White balance by time of day", 0.5f, 0.0f, 1.0f, 0.05f, 0 },        // (702): grade.inc: the temperature by our sun's height
    { "WetStreaks", "Wet road: light streaks", 0.7f, 0.0f, 2.0f, 0.1f, 0 },                   // 2.2.0-dev.393 (703): SsrApplyAt, P47.w
    { "WetStreakRelief", "  streaks: keep the relief", 1.0f, 0.0f, 1.0f, 0.1f, 0 },          // 2.2.0-dev.395 (704): P50.x
    { "SunRays", "Sun rays through gaps", 1.0f, 0.0f, 3.0f, 0.1f, 0 },                           // 2.2.0-dev.397 (705): PS_Rays, P50.y
    { "ShaftsContrast", "  shafts: shadows in the haze", 1.0f, 0.0f, 1.0f, 0.1f, 0 },             // 2.2.0-dev.398 (706): AirLight, P51.x
    { "ShaftsAir", "  shafts: their own air", 1.0f, 0.0f, 4.0f, 0.1f, 0 },                        // 2.2.0-dev.399 (707): ShaftAir, P51.y
    { "WetDebug", "  debug: a wet part off", 0.0f, 0.0f, 12.0f, 1.0f, 0 },                  // 2.2.0-dev.404 (708): P51.z + C++ (1 GlossFix, 32 rain map, 64 ground map); dev.407: a list, one part (WET_DBG)
    { "WetDarken", "  wet ground: darker", 0.0f, 0.0f, 1.0f, 0.05f, 0 },                    // 2.2.0-dev.407 (709): SsrApplyAt's wet darkening, P51.w
    { "WeKeepFx", "World editor (Ctrl+J): effects on", 0.0f, 0.0f, 1.0f, 1.0f, 0 },          // 2.2.0-dev.422 (710): FxRefresh: 0 = off while it is open (as before); dev.423: WeToggle leaves g_userOn, menu: by Quality
    { "LampMapWait", "Lamp dark till its shadow is made", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "LampGraph", "Debug: lamp count graph", 0.0f, 0.0f, 2.0f, 1.0f, 0 },        // 2.2.0-dev.428 (712): lampgraph.inc, bottom right: lamps by dot colour; dev.429: 2 = without "all"
    { "LampSeenCull", "Lamps lighting nothing seen: out", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "LampCutFarReach", "  yellow (list's rest) up to, m", 0.0f, 0.0f, 1000.0f, 10.0f, 0 },   // (2.2.0-dev.431: the list's yellow tier past the green reach, the nearest first; 0 none)        // 2.2.0-dev.430 (714): a cut lamp (in reach, no room in the list) gets the far pass's cheap light only this near        // 2.2.0-dev.429 (713): PS_LampSeen looks, SeenDark / SeenFade        // 2.2.0-dev.425 (711): a lamp's face with no shadow map yet gives no light (was: all, through decks) -> LampMisc5.y, LsSlotOf
    { "LampCutoffSoft", "  cut-off: fade width (x)", 1.0f, 1.0f, 8.0f, 0.5f, 0 },        // 2.2.0-dev.431 (715): LampCutoff faded in from cut-off x (1 + this) (1: as before, 2x), smooth
    { "CpuProfile", "Debug: CPU profile, 10 s", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.434 (716): cpuprof.inc -> NewLook_cpuprof.txt
    { "EngineTokens", "Debug: engine command log, 20 s", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.454 (717): engtok.inc -> NewLook_engtok.txt
    { "GamePassesGpu", "Debug: game passes GPU time, 20 s", 0.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "SecCars", "Section: cars", 1.0f, 0.0f, 1.0f, 1.0f, 0 },
    { "ProfileSlot", "Settings profile", 1.0f, 1.0f, 5.0f, 1.0f, 0 },       // 2.2.0-dev.468 (720): profiles.inc
    { "ProfileLoad", "Profile: load", 0.0f, 0.0f, 1.0f, 1.0f, 0 },         // (721) an action: L
    { "ProfileSave", "Profile: save here", 0.0f, 0.0f, 1.0f, 1.0f, 0 },    // (722) an action: L
    { "ProfileRename", "Profile: rename", 0.0f, 0.0f, 1.0f, 1.0f, 0 },     // 2.2.0-dev.469 (723) an action: L, then type   // 2.2.0-dev.464 (719): CARS' switch (sections.inc S_CARS)   // 2.2.0-dev.460 (718): gpupass.inc -> NewLook_gamepasses.txt
    { "CarGroundAO", "Shade under the cars", 0.85f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.497 (724): CarGroundOcc, P52.x
    { "FoliageTaa", "Foliage: leaf edges over frames", 1.0f, 0.0f, 1.0f, 0.05f, 0 },        // 2.2.0-dev.499 (725): foliage.inc FolTaaPass (history weight x 0.85)
    { "FoliageTranslucency", "Foliage: sun through leaves", 0.5f, 0.0f, 2.0f, 0.05f, 0 }, // (726): FolTransPass (needs our sun shadows)
    { "BrickDepthCm", "Parallax on brick paving, cm", 2.0f, 0.0f, 6.0f, 0.25f, 0 },   // 2.2.0-dev.500 (727): matbrick.inc, the 3-layer brick shader
    { "SurfDetail", "Close-up surface grain", 1.0f, 0.0f, 2.0f, 0.25f, 0 },          // 2.2.0-dev.500 (728): matbrick.inc, a grain below the texel close up
    { "WetDarkStone", "Wet ground: brick, stone darker", 0.3f, 0.0f, 0.6f, 0.05f, 0 },   // 2.2.0-dev.501 (729): PS_WetAlb (gamewet.inc WetAlbPass), the albedo x (1 - this) fully wet
    { "WetDarkConcrete", "Wet ground: concrete, kerbs darker", 0.2f, 0.0f, 0.6f, 0.05f, 0 },   // 2.2.0-dev.501 (730)
    { "WetDarkAsphalt", "Wet ground: asphalt darker", 0.1f, 0.0f, 0.6f, 0.05f, 0 },   // 2.2.0-dev.501 (731)
    { "CarSeparation", "Cars stand out (edges, wheels)", 0.5f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.504 (732)
    { "OvercastDepth", "Overcast: depth (flat light)", 0.6f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.506 (733)
    { "WetSheen", "Wet ground: glancing sky sheen", 0.7f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.507 (734)
    { "DC_CrashPhotoSlowIn", "Replay: slow-down, s", 0.3f, 0.0f, 2.0f, 0.05f, 0 },   // 2.2.0-dev.516 (735): DroneCam 1.1.1-dev.3 crash replay
    { "DC_CrashPhotoScale", "Replay: slowed game speed", 0.1f, 0.02f, 1.0f, 0.02f, 0 },   // 2.2.0-dev.516 (736): DroneCam 1.1.1-dev.3 crash replay
    { "DC_CrashPhotoShots", "Replay: short shots", 3.0f, 0.0f, 8.0f, 1.0f, 0 },   // 2.2.0-dev.516 (737): DroneCam 1.1.1-dev.3 crash replay
    { "DC_CrashPhotoShotMin", "Replay: shot length from, s", 0.31f, 0.1f, 1.5f, 0.01f, 0 },   // 2.2.0-dev.516 (738): DroneCam 1.1.1-dev.3 crash replay
    { "DC_CrashPhotoShotMax", "Replay: shot length to, s", 0.35f, 0.1f, 1.5f, 0.01f, 0 },   // 2.2.0-dev.516 (739): DroneCam 1.1.1-dev.3 crash replay
    { "DC_CrashPhotoLast", "Replay: last shot, s", 0.5f, 0.0f, 3.0f, 0.05f, 0 },   // 2.2.0-dev.516 (740): DroneCam 1.1.1-dev.3 crash replay
    { "DC_CrashPhotoOut", "Replay: back to normal speed, s", 0.7f, 0.0f, 3.0f, 0.05f, 0 },   // 2.2.0-dev.516 (741): DroneCam 1.1.1-dev.3 crash replay
    { "DC_CrashPhotoEase", "Replay: speed-up curve", 2.0f, 1.0f, 5.0f, 0.25f, 0 },   // 2.2.0-dev.516 (742): DroneCam 1.1.1-dev.3 crash replay
    { "DC_CrashPhotoFlash", "Replay: white flash at cuts", 0.8f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.516 (743): DroneCam 1.1.1-dev.3 crash replay
    { "DC_CrashPhotoLook", "Replay: photo look", 0.6f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.516 (744): DroneCam 1.1.1-dev.3 crash replay
    { "DC_CrashPhotoHideHud", "Replay: hide game's crash frame", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.516 (745): DroneCam 1.1.1-dev.3 crash replay
    { "DC_CrashPhotoSkip", "Replay: rest of crash sped up", 1.0f, 1.0f, 6.0f, 0.5f, 0 },   // 2.2.0-dev.516 (746): DroneCam 1.1.1-dev.3 crash replay
    { "DC_CrashPhotoHoldMax", "Replay: sped-up rest at most, s", 3.0f, 0.0f, 10.0f, 0.5f, 0 },   // 2.2.0-dev.516 (747): DroneCam 1.1.1-dev.3 crash replay
    { "DC_BillboardScene", "Billboard: slow-motion scene", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.517 (748): DroneCam 1.1.1-dev.4 billboard scene
    { "DC_BillboardSlowIn", "Billboard: slow-down, s", 0.4f, 0.05f, 2.0f, 0.05f, 0 },   // 2.2.0-dev.517 (749): DroneCam 1.1.1-dev.4 billboard scene
    { "DC_BillboardScale", "Billboard: slowed game speed", 0.4f, 0.05f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.517 (750): DroneCam 1.1.1-dev.4 billboard scene
    { "DC_BillboardEase", "Billboard: slow-down curve", 2.0f, 1.0f, 5.0f, 0.25f, 0 },   // 2.2.0-dev.517 (751): DroneCam 1.1.1-dev.4 billboard scene
    { "DC_BillboardHold", "Billboard: held slow, s", 0.2f, 0.0f, 3.0f, 0.05f, 0 },   // 2.2.0-dev.517 (752): DroneCam 1.1.1-dev.4 billboard scene
    { "DC_BillboardOut", "Billboard: back to normal, s", 0.2f, 0.05f, 2.0f, 0.05f, 0 },   // 2.2.0-dev.517 (753): DroneCam 1.1.1-dev.4 billboard scene
    { "DC_BillboardFovTime", "Billboard: camera eases off, s", 0.6f, 0.05f, 3.0f, 0.05f, 0 },   // 2.2.0-dev.517 (754): DroneCam 1.1.1-dev.4 billboard scene
    { "DC_BillboardFov", "Billboard: view wider, deg", 8.0f, -20.0f, 30.0f, 1.0f, 0 },   // 2.2.0-dev.517 (755): DroneCam 1.1.1-dev.4 billboard scene
    { "DC_BillboardBack", "Billboard: camera back, m", 1.0f, -3.0f, 6.0f, 0.1f, 0 },   // 2.2.0-dev.517 (756): DroneCam 1.1.1-dev.4 billboard scene
    { "DC_BillboardUp", "Billboard: camera up, m", 0.5f, -2.0f, 4.0f, 0.1f, 0 },   // 2.2.0-dev.517 (757): DroneCam 1.1.1-dev.4 billboard scene
    { "DC_BillboardRoll", "Billboard: camera tilt, deg", 2.5f, 0.0f, 15.0f, 0.5f, 0 },   // 2.2.0-dev.517 (758): DroneCam 1.1.1-dev.4 billboard scene
    { "DC_BillboardShake", "Billboard: hit jolt", 0.4f, 0.0f, 2.0f, 0.05f, 0 },   // 2.2.0-dev.517 (759): DroneCam 1.1.1-dev.4 billboard scene
    { "DC_BillboardFlash", "Billboard: white flash", 0.25f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.517 (760): DroneCam 1.1.1-dev.4 billboard scene
    { "DC_BillboardLook", "Billboard: photo look", 0.25f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.517 (761): DroneCam 1.1.1-dev.4 billboard scene
    { "DC_BillboardMinSpeed", "Billboard: from speed, m/s", 15.0f, 3.0f, 80.0f, 1.0f, 0 },   // 2.2.0-dev.517 (762): DroneCam 1.1.1-dev.4 billboard scene
    { "DC_BillboardMinDrop", "Billboard: speed lost, m/s", 2.5f, 0.5f, 20.0f, 0.1f, 0 },   // 2.2.0-dev.517 (763): DroneCam 1.1.1-dev.4 billboard scene
    { "DC_BillboardCooldown", "Billboard: not again for, s", 3.0f, 0.0f, 60.0f, 0.5f, 0 },   // 2.2.0-dev.517 (764): DroneCam 1.1.1-dev.4 billboard scene
    { "DC_BillboardPhysics", "Billboard: also by speed lost", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.518 (765): DroneCam 1.1.1-dev.5
    { "DC_FinishScene", "Finish: our scene", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.519 (766): DroneCam 1.1.1-dev.7
    { "DC_FinishHideHud", "Finish: hide game's screen", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.519 (767): DroneCam 1.1.1-dev.7
    { "DC_FinishSlowIn", "Finish: slow-down, s", 0.3f, 0.05f, 2.0f, 0.05f, 0 },   // 2.2.0-dev.519 (768): DroneCam 1.1.1-dev.7
    { "DC_FinishScale", "Finish: time, x", 0.3f, 0.05f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.519 (769): DroneCam 1.1.1-dev.7
    { "DC_FinishPass", "Finish: shot from the line, s", 1.2f, 0.2f, 5.0f, 0.1f, 0 },   // 2.2.0-dev.519 (770): DroneCam 1.1.1-dev.7
    { "DC_FinishWide", "Finish: wide shot, s", 0.8f, 0.2f, 5.0f, 0.1f, 0 },   // 2.2.0-dev.519 (771): DroneCam 1.1.1-dev.7
    { "DC_FinishOut", "Finish: time back, s", 0.9f, 0.05f, 3.0f, 0.05f, 0 },   // 2.2.0-dev.519 (772): DroneCam 1.1.1-dev.7
    { "DC_FinishFlash", "Finish: white flash", 0.5f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.519 (773): DroneCam 1.1.1-dev.7
    { "DC_FinishLook", "Finish: photo look", 0.35f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.519 (774): DroneCam 1.1.1-dev.7
    { "DC_NearMiss", "Near miss: effect", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.519 (775): DroneCam 1.1.1-dev.7
    { "DC_NearMissFov", "Near miss: zoom, deg", -4.0f, -20.0f, 20.0f, 0.5f, 0 },   // 2.2.0-dev.519 (776): DroneCam 1.1.1-dev.7
    { "DC_NearMissTime", "Near miss: push to peak, s", 0.3f, 0.08f, 1.5f, 0.02f, 0 },   // 2.2.0-dev.519 (777): DroneCam 1.1.1-dev.7; 2.2.0-dev.521: the spring's time to its peak
    { "DC_NearMissFlash", "Near miss: edge flash", 0.0f, 0.0f, 1.0f, 0.05f, 0 },   // 2.2.0-dev.519 (778): DroneCam 1.1.1-dev.7
    { "DC_NearMissOncoming", "Near miss: oncoming, x", 1.5f, 0.0f, 3.0f, 0.1f, 0 },   // 2.2.0-dev.519 (779): DroneCam 1.1.1-dev.7
    { "DC_IdleBlockGame", "Idle: keep game's scene away", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.519 (780): DroneCam 1.1.1-dev.7
    { "DC_IdleHideHud", "Idle: hide game's screen", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.519 (781): DroneCam 1.1.1-dev.7
    { "DC_NearMissShift", "Near miss: dodge, m", 0.4f, 0.0f, 3.0f, 0.05f, 0 },   // 2.2.0-dev.520 (782): DroneCam 1.1.1-dev.8
    { "DC_NearMissRoll", "Near miss: lean, deg", 3.0f, -15.0f, 15.0f, 0.5f, 0 },   // 2.2.0-dev.520 (783): DroneCam 1.1.1-dev.8
    { "DC_NearMissIn", "Near miss: swing out, s", 0.35f, 0.05f, 2.0f, 0.05f, 0 },   // 2.2.0-dev.522 (784): DroneCam 1.1.1-dev.10
    { "DC_NearMissHold", "Near miss: held, s", 0.1f, 0.0f, 2.0f, 0.05f, 0 },   // 2.2.0-dev.522 (785)
    { "DC_NearMissOut", "Near miss: swing back, s", 0.8f, 0.05f, 3.0f, 0.05f, 0 },   // 2.2.0-dev.522 (786)
    { "DC_NearMissSoft", "Near miss: extra smoothing, s", 0.08f, 0.0f, 0.5f, 0.01f, 0 },   // 2.2.0-dev.522 (787)
    { "LampTilesCS", "Lamp tiles: compute (FL 11)", 0.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.526 (788): CS_Tiles for PS_TileZ + PS_Tiles
    { "MotionBlur", "Motion blur: new method", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.529 (789): mblur.inc
    { "MotionBlurShutter", "Motion blur: shutter angle, deg", 270.0f, 0.0f, 720.0f, 15.0f, 0 },   // 2.2.0-dev.529 (790)
    { "MotionBlurMax", "Motion blur: longest streak, %", 10.0f, 1.0f, 25.0f, 0.5f, 0 },   // 2.2.0-dev.529 (791): of the screen height
    { "MotionBlurTaps", "Motion blur: samples", 16.0f, 8.0f, 32.0f, 4.0f, 0 },   // 2.2.0-dev.529 (792)
    { "MotionBlurWheels", "Motion blur: wheels spin", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.529 (793)
    { "MotionBlurCars", "Motion blur: traffic's own motion", 1.0f, 0.0f, 1.0f, 1.0f, 0 },   // 2.2.0-dev.529 (794)
    { "MotionBlurSoftZ", "Motion blur: soft depth, %", 5.0f, 1.0f, 20.0f, 1.0f, 0 },   // 2.2.0-dev.529 (795)
    { "MotionBlurWheelK", "Motion blur: wheel spin, x", 1.0f, 0.0f, 6.0f, 0.25f, 0 },   // 2.2.0-dev.529 (796): the discs' radial blur x
    { "MotionBlurDebug", "Motion blur: debug view", 0.0f, 0.0f, 6.0f, 1.0f, 0 },   // 2.2.0-dev.531 (797): each pixel's streak as colour
    { "MotionBlurAverage", "Motion blur: still frames averaged", 64.0f, 1.0f, 255.0f, 1.0f, 0 },   // 2.2.0-dev.539 (798): a still photo's frames averaged (no grain)
};
static bool PhotoStill();   // 2.2.0-dev.5 (photo.inc): the photo mode with time stopped
enum { P_BOUNCE = 21,P_BOUNCE_R = 22, P_FAST = 23, P_BOUNCE_ALL = 24, P_BOUNCE_HIST = 25, P_LAMP = 26, P_LAMP_THR = 27,
       P_LAMP_REACH = 28, P_LAMP_SRC = 29, P_LAMP_DAY = 30, P_LAMP_AUTO = 31, P_LAMP_POWER = 32, P_KNOCK = 33, P_AUTO_LAMPS = 34, P_LAMP_RADIUS = 35, P_LAMP_SHADOW = 36, P_LAMP_SHADOW_T = 37, P_NIGHT_AMB = 38, P_LAMP_SHADOW_MAPS = 39, P_LAMP_SIZE = 40, P_LAMP_SHADOW_BUDGET = 41, P_LAMP_SHADOW_CUT = 42, P_SOFT_SUN = 43, P_LAMP_RES = 44, P_LOOK = 45, P_LOOK_PRESET = 61, P_SKY_OCC = 62, P_SSR = 64, P_GLOW = 68, P_HL_BEAM = 71, P_HL_GAME = 72, P_HL_SOFT = 73, P_HL_LEN = 74, P_TRAFFIC = 75, P_TR_HEAD = 77, P_TR_TAIL = 81, P_TR_FIX = 85, P_SKY = 91, P_LOOK_X = 106, P_SS = 113, P_PBR = 121, P_REL = 125, P_POM = 129, P_SS_HALF = 133, P_SS_SKIP = 134, P_SUN_PATH = 135, P_SUN_FADE = 136, P_MOON_SHADOWS = 137,
       P_CLOCK = 138, P_SUNRISE = 139, P_SUNSET = 140, P_SUN_NOON = 141, P_SUN_TURN = 142, P_SUN_COL = 143, P_MOON_LIGHT = 144,
       P_SUN_DEBUG = 145, P_NIGHT_EV = 146, P_SKY_NIGHT = 147, P_SUN_LOW = 148,
       P_HAZE_DAWN = 149, P_HAZE_DAWN_H = 150, P_HAZE_DAY = 151, P_HAZE_NIGHT = 152, P_MOON_EL = 153, P_MOON_AZ = 154, P_MOON_DRIFT = 155,
       P_LG = 156, P_LAMP_MAX = 164, P_SSR_RAY = 165, P_SSR_SKY = 166, P_WET_OTHER = 167,
       P_NOISE = 168,     // 1.43: 168 smoothing, 169 dots cut, 170 history, 171 jitter, 172 bumps, 173 spec AA, 174 wet light gloss; 175 wet sharpness; 1.46: 176 history clip
       P_PUDDLE_BIG = 177, P_SSR_EARLY = 180, P_SSR_SHARP = 265, P_SKY_VIEWS = 267, P_EYE_ADAPT = 268,
       P_HALF_CB = 292, P_SSR_CB = 293, P_SKY_HALF = 294, P_SUN_LEAN = 295, P_AIR_MERGE = 296,
       P_SS_MASK_HALF = 297, P_REL_SKY2 = 298, P_SSR_EARLY_OUT = 299, P_SSR_ONE = 300, P_SKY_HUE = 301, P_PUD_TEX = 302, P_PUD_SLOPE = 303, P_PUD_LOW = 304, P_SSR_GRAZE = 305, P_PUD_RIM = 306, P_SEASON = 307, P_AUT_LEAVES = 308, P_AUT_AWAY = 313, P_AUT_FALL = 314, P_AUT_KICK = 315, P_AUT_WHIRL = 316, P_AUT_UNDER = 317, P_AUT_DEBUG = 318, P_AUT_RANGE = 319, P_WIN_SNOW = 320, P_AUT_DETAIL = 324, P_DC0 = 325, P_DC_N = 67, P_LANG = 392, P_DC2 = 393, P_DC2_N = 18, P_DC3 = 427, P_DC3_N = 2, P_DC4 = 439, P_DC4_N = 5, P_PHOTO_ON = 442, P_DC5 = 735, P_DC5_N = 53 };   // 1.47: 177 big matte puddles, 178 their size, 179 their gloss; 180 the reflections' source before the effects; 1.48: 181 their water; 1.49: 182..184 the small ones' size, gloss, water
static void LookApplyPreset(int k);
static const int kParams = sizeof(g_p) / sizeof(g_p[0]);
static bool g_teOn;   // dev.58z7: the traffic editor (Ctrl+T, trafficviz.inc)
#include "sections.inc"   // 1.96: the sections' switches, the quality presets
static const char* kViews[] = { "normal", "split: left = the game's own", "contact shadow mask", "AO mask",
                                "new shadow", "original shadow", "check: red = estimate error",
                                "game sun light x4", "coverage (magenta = processed)", "", "", "", "", "", "", "",
                                "distance to caster (white = 10 m)", "penumbra width (ours: white = 50 cm)", "shadow cascades (red near, green, blue, yellow far)",
                                "haze amount", "light shafts (white = air in sun)", "bounce + lamp light x4",
                                "bounce source: green = last frame, red = sun only", "lamp light alone x4",
                                "lamp editor: click a lamp, drag its arrows",
                                "gloss (the game's G-buffer)", "specular colour (G-buffer)",
                                "rain: blue wet, white puddles, red dry under a roof",
                                "reflections: only what they add (x2)", "reflections: source (red wet, green dry gloss, blue paint)",
                                "reflections: what the ray found", "wetness (white) and puddles (blue)", "reflections: the normal used",
                                "sun shadow: this frame alone (before smoothing)",
                                "modern lighting: the sky reflected (x4)", "modern lighting: roughness (white = rough)",
                                "relief: grey = cavities, red = small sun shadows",
                                "car rain: red drops held, green running, blue fine beads, yellow wet trails",
                                "grass: the lawns found (green)",
                                "cars: red = OnCar, blue = near a box, green squares top = boxes", "cars: the sun, red = the game's taken out, green = ours (x4)",
                                "cars: the ratio (grey 0.5 = 1, darker = darkened)",
                                "traffic paths: green driving, yellow > red standing, grey parked",
                                "lamp shadows: grey map, green penumbra, red screen hit, blue from disk, purple no map",
                                "sky deck: red its ratio, green the factor used, blue the deck", "sky light: its factor in all (x0.5)",
                                "reflections: cost: blue skipped, teal dry, green no hit, yellow hit",
                                "reflections: ray steps: blue few .. red all 28 (dim: no hit)",
                                "lamp shadows: screen rays: red long, yellow car, blue map only (lamp light x4)",   // (2.2.0-dev.271: 48)
                                "lamps per tile: blue 1, green 3, yellow 15, red 63+ (the shares in NewLook.log)",
                                "sun shadow on the car: green paint found, yellow car w/o paint, grey other",
                                "wet debug: red = bad number in reflections, green = in the air, yellow = out of range, blue = wet path ran",
                                "wet debug: red = wet darkening x3, green = reflection added x4, blue = wet",
                                "wet debug: red = foliage cut, green = up-facing cut, blue = lone wet pixel cut (dev.405)",
                                "car paint parts: red = colour, green = sky soft box x4, blue = sun / lamps / coat added" };   // (2.2.0-dev.404: 51-53)   // (2.2.0-dev.328: 50)   // (2.2.0-dev.275: 49)   // (2.2.0-dev.127: 44, 45 were in PS_Sun unnamed)   // (2.2.0-dev.74)   // (dev.58m: trafficviz.inc)
static const int kViewCount = 55;   // (2.2.0-dev.509: 54 car paint parts)
// views that show the game's own image need the copy of the frame
static bool ViewNeedsCopy(int v) { return v == 6 || v == 8 || v == 9 || v == 13; }
static volatile LONG g_wantDump;  // log the next main sun pass in detail

static bool g_enabled = true, g_overlay = true, g_halfRes = true;
static bool g_userOn = true;   // 2.2.0-dev.332: the player's switch (Y, the ini); g_enabled = it and something of ours to do (FxRefresh)
static int g_view = 0, g_sel = 0;
#define g_viewR (g_view == 42 ? 0 : g_view)   // dev.58n: what is drawn (42, the traffic's paths: the normal picture under them)

// the colour / group of the last lamp set up by hand: new lamps start with it
struct NewLamp { int valid, group; float c[3]; };
static NewLamp g_newLamp;
struct LampClip { int valid, group, channel; float c[3]; float cone, aimYaw, aimPitch, width, height; int glowSet; float glow, glowR, beam, halo; int breakable, always; float spill, rad, fit; int blink; float bOn, bOff, bIn, bOut, bPh; };   // (2.2.0-dev.450: + blinking)   // (2.2.0-dev.413: + spill; dev.447: float, + rad)
     // (2.2.0-dev.365: + breakable, always on)   // (2.2.0-dev.13: + the spot and shape)   // Ctrl+C / Ctrl+V in the lamp editor
static LampClip g_clip;
static int g_menuStyle = 1;   // 2.2.0-dev.335: ini [NewLook] MenuStyle: 1 the menu in windows (menuui.inc), 0 the old text menu
static bool g_menuDbg;   // 2.2.0-dev.302: ini [NewLook] MenuDebugInfo=1: the menu's debug lines at its bottom (else only the FPS / GPU / mod line)

static void LoadIni()
{
    char b[64];
    GetPrivateProfileStringA("NewLook", "NewLamp", "", b, sizeof(b), g_iniPath);
    g_newLamp.valid = sscanf(b, "%f %f %f %d", &g_newLamp.c[0], &g_newLamp.c[1], &g_newLamp.c[2], &g_newLamp.group) == 4;
    g_userOn = GetPrivateProfileIntA("NewLook", "Enabled", 1, g_iniPath) != 0;
    g_enabled = g_userOn;
    g_overlay = GetPrivateProfileIntA("NewLook", "ShowOverlay", 1, g_iniPath) != 0;
    if (g_seenDev < 0) g_seenDev = GetPrivateProfileIntA("NewLookMenu", "SeenDev", 115, g_iniPath);   // (2.2.0-dev.117: menu.inc MarkOf; none yet: 115, the last build the user ran before the marks)
    g_halfRes = GetPrivateProfileIntA("NewLook", "HalfResEffects", 1, g_iniPath) != 0;
    g_menuDbg = GetPrivateProfileIntA("NewLook", "MenuDebugInfo", 0, g_iniPath) != 0;
    g_menuStyle = GetPrivateProfileIntA("NewLook", "MenuStyle", 1, g_iniPath);   // 2.2.0-dev.335
    g_view = GetPrivateProfileIntA("NewLook", "View", 0, g_iniPath);
    if (g_view < 0 || g_view >= kViewCount) g_view = 0;
    SecReset();   // (1.96: the ini's values are the player's own)
    for (int i = 0; i < kParams; ++i) {
        char def[32];
        sprintf(def, "%g", g_p[i].def);
        GetPrivateProfileStringA("NewLook", g_p[i].key, def, b, sizeof(b), g_iniPath);
        float v = (float)atof(b);
        g_p[i].v = v < g_p[i].mn ? g_p[i].mn : v > g_p[i].mx ? g_p[i].mx : v;
    }
    SecEnforce();   // 1.96: switched-off sections
    QualLoad();
    DcPull();   // (dev.24: DroneCam's settings from DroneCam)
}

// "custom" in a preset choice (Look preset, sky weather) keeps what you set: going to a preset saves your values,
// coming back to custom brings them back; changing one of them under a preset turns the choice to custom.
struct PresetMemory { int preset; int members[24]; int n; float saved[24]; bool has; const char* key; };
static PresetMemory g_presetMem[2] = {
    { 61, { 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 106, 107, 108 }, 18, {}, false, "LookCustom" },
    { 103, { 93, 100, 101, 102, 99 }, 5, {}, false, "SkyCustom" },
};
static void PresetMemSave(PresetMemory& m) { for (int i = 0; i < m.n; ++i) m.saved[i] = g_p[m.members[i]].v; m.has = true; }
static void PresetMemLoad() {
    for (int s = 0; s < 2; ++s) {
        PresetMemory& m = g_presetMem[s];
        char b[512];
        GetPrivateProfileStringA("NewLook", m.key, "", b, sizeof(b), g_iniPath);
        char* p = b;
        int i = 0;
        for (; i < m.n; ++i) { char* e; float v = strtof(p, &e); if (e == p) break; m.saved[i] = v; p = e; }
        m.has = i == m.n;
    }
}
// called after a parameter changed by a key; before: its value before the change
static const char* PresetMemChanged(int idx, float before)   // a message, or 0
{
    const char* msg = 0;
    for (int s = 0; s < 2; ++s) {
        PresetMemory& m = g_presetMem[s];
        if (idx == m.preset) {
            int now = (int)(g_p[idx].v + 0.5f), was = (int)(before + 0.5f);
            if (now == was) continue;
            if (was == 0) PresetMemSave(m);   // leaving custom: keep it
            if (now == 0 && m.has) { for (int i = 0; i < m.n; ++i) g_p[m.members[i]].v = m.saved[i]; msg = "custom: your settings back"; }
            continue;
        }
        for (int i = 0; i < m.n; ++i)
            if (m.members[i] == idx && g_p[m.preset].v > 0.5f) { g_p[m.preset].v = 0; PresetMemSave(m); msg = "changed by hand: custom"; }
    }
    return msg;
}

static void SaveIni()
{
    // 1.65: the section written once: ~200 single writes each read and rewrote the whole file (a stall on H). Our keys
    // replaced or added; any other line of the section kept.
    struct KV { const char* k; char v[512]; };
    static KV kv[kParams + 9];
    int nk = 0;
    auto put = [&](const char* k, const char* v) { kv[nk].k = k; strncpy(kv[nk].v, v, 511); kv[nk].v[511] = 0; ++nk; };
    char b[64];
    put("Enabled", g_userOn ? "1" : "0");
    put("ShowOverlay", g_overlay ? "1" : "0");
    sprintf(b, "%d", g_view);
    put("View", b);
    for (int i = 0; i < kParams; ++i) { if (DcIdx(i) >= 0) continue; sprintf(b, "%.3f", UserValue(i)); put(g_p[i].key, b); }   // (dev.24: DroneCam's in its own ini)   // (1.96: a switched-off section's own values)
    { static char ql[1024]; QualSaveLine(ql); if (ql[0]) put("QualityCustom", ql); }
    { static char ql[1024]; QualLowLine(ql); if (ql[0]) put("QualityLowKeep", ql); }   // (2.2.0-dev.470)
    for (int s = 0; s < 2; ++s) {
        PresetMemory& m = g_presetMem[s];
        if (g_p[m.preset].v < 0.5f) PresetMemSave(m);   // custom now: these are its values
        if (!m.has) continue;
        char lb[512] = "";
        for (int i = 0; i < m.n; ++i) { char t[24]; sprintf(t, "%s%.3f", i ? " " : "", m.saved[i]); strcat(lb, t); }
        put(m.key, lb);
    }
    if (g_newLamp.valid) {
        sprintf(b, "%.4f %.4f %.4f %d", g_newLamp.c[0], g_newLamp.c[1], g_newLamp.c[2], g_newLamp.group);
        put("NewLamp", b);
    }
    static char cur[65536], out[65536];
    bool used[kParams + 9] = {};
    DWORD got = GetPrivateProfileSectionA("NewLook", cur, sizeof(cur) - 2, g_iniPath);
    cur[got] = cur[got + 1] = 0;
    char* o = out;
    size_t left = sizeof(out) - 2;
    auto add = [&](const char* line) { size_t l = strlen(line) + 1; if (l <= left) { memcpy(o, line, l); o += l; left -= l; } };
    for (const char* line = cur; *line; line += strlen(line) + 1) {
        const char* eq = strchr(line, '=');
        int f = -1;
        if (eq) for (int i = 0; i < nk && f < 0; ++i) if (!used[i] && strlen(kv[i].k) == (size_t)(eq - line) && !_strnicmp(line, kv[i].k, eq - line)) f = i;
        if (f < 0) { add(line); continue; }
        used[f] = true;
        char t[600];
        _snprintf(t, sizeof(t) - 1, "%s=%s", kv[f].k, kv[f].v); t[sizeof(t) - 1] = 0;
        add(t);
    }
    for (int i = 0; i < nk; ++i) {
        if (used[i]) continue;
        char t[600];
        _snprintf(t, sizeof(t) - 1, "%s=%s", kv[i].k, kv[i].v); t[sizeof(t) - 1] = 0;
        add(t);
    }
    *o = 0;
    if (!WritePrivateProfileSectionA("NewLook", out, g_iniPath)) Log("settings: the ini could not be written");
    else Log("settings saved");
}

// ---------------------------------------------------------------- d3dcompiler

typedef HRESULT(WINAPI* D3DCompileFn)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, ID3DInclude*, LPCSTR,
                                      LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);
typedef HRESULT(WINAPI* D3DReflectFn)(LPCVOID, SIZE_T, REFIID, void**);
static D3DCompileFn g_compile;
static D3DReflectFn g_reflect;

// 1.59: compiled shaders kept on disk (scripts\NewLook_cache\<key>.cso, the key: the source, entry, target, defines,
// flags): the first switch-on compiled the 28 shaders of the 150 KB source one after another (~25 s, the game stood
// still); now they come from the cache, are compiled in the background from the game's start, several at once
typedef HRESULT(WINAPI* D3DCreateBlobFn)(SIZE_T, ID3DBlob**);
static D3DCompileFn g_compileReal;
static D3DCreateBlobFn g_createBlob;
static char g_cacheDir[MAX_PATH];
static volatile LONG g_cacheHits, g_cacheMisses;
static unsigned long long CacheFnv(unsigned long long h, const void* p, size_t n)
{
    const unsigned char* b = (const unsigned char*)p;
    for (size_t k = 0; k < n; ++k) h = (h ^ b[k]) * 1099511628211ull;
    return h;
}
static HRESULT WINAPI CachedCompile(LPCVOID src, SIZE_T n, LPCSTR name, const D3D_SHADER_MACRO* mac, ID3DInclude* inc,
                                    LPCSTR entry, LPCSTR target, UINT f1, UINT f2, ID3DBlob** code, ID3DBlob** err)
{
    if (inc || !code || !g_createBlob || !g_cacheDir[0] || !entry || !target)
        return g_compileReal(src, n, name, mac, inc, entry, target, f1, f2, code, err);
    unsigned long long h = 14695981039346656037ull;
    h = CacheFnv(h, src, n);
    h = CacheFnv(h, entry, strlen(entry) + 1);
    h = CacheFnv(h, target, strlen(target) + 1);
    for (const D3D_SHADER_MACRO* m = mac; m && m->Name; ++m) {
        h = CacheFnv(h, m->Name, strlen(m->Name) + 1);
        if (m->Definition) h = CacheFnv(h, m->Definition, strlen(m->Definition) + 1);
    }
    UINT fl[2] = { f1, f2 };
    h = CacheFnv(h, fl, sizeof(fl));
    char path[MAX_PATH];
    _snprintf(path, MAX_PATH - 1, "%s%016llx.cso", g_cacheDir, h);
    path[MAX_PATH - 1] = 0;
    if (FILE* f = fopen(path, "rb")) {
        fseek(f, 0, SEEK_END);
        long sz = ftell(f);
        fseek(f, 0, SEEK_SET);
        ID3DBlob* b = 0;
        bool ok = sz > 32 && SUCCEEDED(g_createBlob(sz, &b)) && fread(b->GetBufferPointer(), 1, sz, f) == (size_t)sz
                  && !memcmp(b->GetBufferPointer(), "DXBC", 4);
        fclose(f);
        if (ok) { *code = b; if (err) *err = 0; InterlockedIncrement(&g_cacheHits); return S_OK; }
        if (b) b->Release();
    }
    InterlockedIncrement(&g_cacheMisses);
    HRESULT hr = g_compileReal(src, n, name, mac, inc, entry, target, f1, f2, code, err);
    if (SUCCEEDED(hr) && *code) {
        char tmp[MAX_PATH];
        _snprintf(tmp, MAX_PATH - 1, "%s.%lu.tmp", path, GetCurrentThreadId());
        tmp[MAX_PATH - 1] = 0;
        if (FILE* f = fopen(tmp, "wb")) {
            bool ok = fwrite((*code)->GetBufferPointer(), 1, (*code)->GetBufferSize(), f) == (*code)->GetBufferSize();
            ok = fclose(f) == 0 && ok;
            if (!ok || !MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING)) DeleteFileA(tmp);
        }
    }
    return hr;
}
// the cache tidied when it grows past 600 files (old sources' shaders pile up there). 2.2.0-dev.262: the oldest only,
// the newest 300 kept (it emptied it all: the cache NewLookCC.exe had just made for this source with it, the user's
// start compiled in the game again)
static int CacheTimeCmp(const void* a, const void* b)
{
    unsigned long long x = *(const unsigned long long*)a, y = *(const unsigned long long*)b;
    return x < y ? -1 : x > y ? 1 : 0;
}
static void CacheTidy()
{
    char pat[MAX_PATH];
    sprintf(pat, "%s*.cso", g_cacheDir);
    WIN32_FIND_DATAA fd;
    int n = 0;
    HANDLE fh = FindFirstFileA(pat, &fd);
    if (fh == INVALID_HANDLE_VALUE) return;
    do ++n; while (FindNextFileA(fh, &fd));
    FindClose(fh);
    if (n <= 600) return;
    unsigned long long* t = (unsigned long long*)malloc(sizeof(unsigned long long) * n);
    if (!t) return;
    int m = 0;
    fh = FindFirstFileA(pat, &fd);
    if (fh == INVALID_HANDLE_VALUE) { free(t); return; }
    do if (m < n) t[m++] = ((unsigned long long)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime; while (FindNextFileA(fh, &fd));
    FindClose(fh);
    qsort(t, m, sizeof(t[0]), CacheTimeCmp);
    unsigned long long cut = t[m - 300];   // (older than the 300th newest: gone)
    free(t);
    int gone = 0;
    fh = FindFirstFileA(pat, &fd);
    if (fh == INVALID_HANDLE_VALUE) return;
    do {
        unsigned long long w = ((unsigned long long)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime;
        if (w < cut) { char p[MAX_PATH]; sprintf(p, "%s%s", g_cacheDir, fd.cFileName); if (DeleteFileA(p)) ++gone; }
    } while (FindNextFileA(fh, &fd));
    FindClose(fh);
    Log("shader cache: %d files, the %d oldest deleted", n, gone);
}

static void StartShaderPrewarm();
static bool LoadCompiler()
{
    HMODULE m = LoadLibraryA("d3dcompiler_47.dll");
    if (!m) { Log("d3dcompiler_47.dll not found"); return false; }
    g_compileReal = (D3DCompileFn)GetProcAddress(m, "D3DCompile");
    g_reflect = (D3DReflectFn)GetProcAddress(m, "D3DReflect");
    g_createBlob = (D3DCreateBlobFn)GetProcAddress(m, "D3DCreateBlob");
    if (!g_compileReal || !g_reflect) return false;
    sprintf(g_cacheDir, "%sNewLook_cache\\", g_dir);
    if (!CreateDirectoryA(g_cacheDir, 0) && GetLastError() != ERROR_ALREADY_EXISTS) g_cacheDir[0] = 0;
    if (g_cacheDir[0]) CacheTidy();
    g_compile = CachedCompile;
    StartShaderPrewarm();
    return true;
}

// ---------------------------------------------------------------- sun-pass shaders

struct SunInfo {
    ID3D11PixelShader* ps;
    int tDepth, tNormal, tDiffuse, tSpec, tAdd, tShadow, tCloud, tVfx, sCmp, tIrr;
    bool lambert, ashikhmin;  // which diffuse models the variant contains
    int oKeyCol, oKeyDir, oC, oC2, oArr4, oScale, oW2L, oView, oCamDir, oMask;
    bool writesDepth;
};
static SunInfo g_sun[128];
static volatile LONG g_sunCount;
static char g_lastReject[160];

static int BindSlot(ID3D11ShaderReflection* r, const char* name, D3D_SHADER_INPUT_TYPE type)
{
    // the game names a texture and its sampler the same, so match name and type
    D3D11_SHADER_DESC sd;
    if (FAILED(r->GetDesc(&sd))) return -1;
    for (UINT i = 0; i < sd.BoundResources; ++i) {
        D3D11_SHADER_INPUT_BIND_DESC bd;
        if (SUCCEEDED(r->GetResourceBindingDesc(i, &bd)) && bd.Type == type && strcmp(bd.Name, name) == 0) return (int)bd.BindPoint;
    }
    return -1;
}

static int VarIndex(ID3D11ShaderReflection* r, const char* cb, const char* name, int extra = 0)
{
    ID3D11ShaderReflectionConstantBuffer* c = r->GetConstantBufferByName(cb);
    if (!c) return -1;
    ID3D11ShaderReflectionVariable* v = c->GetVariableByName(name);
    D3D11_SHADER_VARIABLE_DESC vd;
    if (!v || FAILED(v->GetDesc(&vd))) return -1;
    if (vd.StartOffset % 16) return -2;
    return (int)(vd.StartOffset / 16) + extra;
}

static bool HasBytes(const void* p, SIZE_T n, const char* s)
{
    size_t l = strlen(s);
    const char* b = (const char*)p;
    for (SIZE_T i = 0; i + l <= n; ++i)
        if (b[i] == s[0] && memcmp(b + i, s, l) == 0) return true;
    return false;
}

static void ExamineShader(const void* code, SIZE_T size, ID3D11PixelShader* ps)
{
    if (!HasBytes(code, size, "deferred_normalBufferSampler") || !HasBytes(code, size, "KeyLightDirection")) return;
    if (HasBytes(code, size, "Thermal")) return;          // thermal-vision variant
    if (HasBytes(code, size, "LightRigColours")) return;  // front-end / garage light rig
    ID3D11ShaderReflection* r = 0;
    if (FAILED(g_reflect(code, size, __uuidof(ID3D11ShaderReflection), (void**)&r)) || !r) return;
    SunInfo s;
    memset(&s, 0, sizeof(s));
    s.ps = ps;
    s.tDepth = BindSlot(r, "deferred_depthBufferSampler", D3D_SIT_TEXTURE);
    s.tNormal = BindSlot(r, "deferred_normalBufferSampler", D3D_SIT_TEXTURE);
    s.tDiffuse = BindSlot(r, "DiffuseSampler", D3D_SIT_TEXTURE);
    s.tSpec = BindSlot(r, "SpecularSampler", D3D_SIT_TEXTURE);
    s.tAdd = BindSlot(r, "AdditiveSampler", D3D_SIT_TEXTURE);
    s.tShadow = BindSlot(r, "shadowMap0", D3D_SIT_TEXTURE);
    s.tCloud = BindSlot(r, "KeylightProjectedShadowMaskSampler", D3D_SIT_TEXTURE);
    s.tVfx = BindSlot(r, "shadowMapVfx", D3D_SIT_TEXTURE);
    s.sCmp = BindSlot(r, "shadowMapSamplerHighDetail", D3D_SIT_SAMPLER);
    s.tIrr = BindSlot(r, "cubeIrradianceSampler", D3D_SIT_TEXTURE);   // the sky-light cube (modern lighting reflects it)
    // the two diffuse models leave their constants (1/pi and 28/(23 pi)) in the bytecode
    for (SIZE_T k = 0; k + 4 <= size; k += 4) {
        float f;
        memcpy(&f, (const char*)code + k, 4);
        if (fabsf(f - 0.3183099f) < 2e-6f) s.lambert = true;
        if (fabsf(f - 0.3875081f) < 2e-6f) s.ashikhmin = true;
    }
    int cbG = BindSlot(r, "gGlobalCB", D3D_SIT_CBUFFER);
    int cbO = BindSlot(r, "gObjectCB", D3D_SIT_CBUFFER);
    s.oKeyCol = VarIndex(r, "gGlobalCB", "KeyLightColour");
    s.oKeyDir = VarIndex(r, "gGlobalCB", "KeyLightDirection");
    s.oC = VarIndex(r, "gGlobalCB", "ShadowMap_Constants");
    s.oC2 = VarIndex(r, "gGlobalCB", "ShadowMap_Constants2");
    s.oArr4 = VarIndex(r, "gGlobalCB", "ShadowMap_ConstantsArray", 4);
    s.oScale = VarIndex(r, "gGlobalCB", "ShadowMap_ScaleOffset");
    s.oW2L = VarIndex(r, "gGlobalCB", "ShadowMap_WorldToLight0");
    s.oView = VarIndex(r, "gGlobalCB", "ViewPosition");
    s.oCamDir = VarIndex(r, "gGlobalCB", "deferred_cameraDirection");
    s.oMask = cbO == 1 ? VarIndex(r, "gObjectCB", "KeylightProjectedShadowMaskSettings") : -1;
    D3D11_SHADER_DESC sd;
    r->GetDesc(&sd);
    for (UINT i = 0; i < sd.OutputParameters; ++i) {
        D3D11_SIGNATURE_PARAMETER_DESC pd;
        if (SUCCEEDED(r->GetOutputParameterDesc(i, &pd)) && pd.SystemValueType == D3D_NAME_DEPTH) s.writesDepth = true;
    }
    r->Release();

    const char* why = 0;
    if (cbG != 0) why = "gGlobalCB not in b0";
    else if (s.tDepth < 0 || s.tNormal < 0 || s.tDiffuse < 0) why = "missing G-buffer inputs";
    else if (s.oKeyCol < 0 || s.oKeyDir < 0 || s.oView < 0) why = "missing light / camera constants";
    else if (s.tShadow >= 0 && (s.sCmp < 0 || s.oC < 0 || s.oC2 < 0 || s.oScale < 0 || s.oW2L < 0 || s.oCamDir < 0))
        why = "single-cascade variant (reflections), left alone";
    if (!why && !s.lambert && !s.ashikhmin) why = "unknown diffuse model (debug variant), left alone";
    if (why) {
        _snprintf(g_lastReject, sizeof(g_lastReject) - 1, "%s", why);
        Log("shader %p looks like a sun pass but is skipped: %s", ps, why);
        return;
    }
    if (s.oArr4 < -1) s.oArr4 = -1;
    LONG n = g_sunCount;
    if (n >= 128) return;
    g_sun[n] = s;
    InterlockedIncrement(&g_sunCount);
    Log("sun-pass shader %p #%ld: shadow %s (%s), spec %d, additive %d, cloud mask %d, depth out %d", ps, n + 1,
        s.tShadow >= 0 ? "yes" : "no", s.oArr4 >= 0 ? "5 taps" : "1 tap", s.tSpec >= 0, s.tAdd >= 0, s.tCloud >= 0 && s.oMask >= 0,
        s.writesDepth);
}

// Short description of every pixel shader (first bound textures / constants), for the frame trace.
struct PsName { ID3D11PixelShader* ps; char name[96]; };
static ID3D11PixelShader* volatile g_postPS[16];
static float g_timeMul = 1.0f;   // 2.2.0-dev.537: the game's time against real (DroneCam's camera: 0 stopped, its slow motion; else 1; photo.inc PhotoRead)
static ID3D11PixelShader* volatile g_tonePS[8];   // the game's shaders that read the 1x1 HDRToneMapping texture (exposure)
static ID3D11Texture2D *g_expoTex, *g_expoStage;   // our copy of it (t56: the debug views divide by its w), a readback
static ID3D11ShaderResourceView* g_expoSrv;
static UINT g_expoFrame;
static PsName g_psNames[4096];
static volatile LONG g_psNameCount;

static void NoteFinalPS(ID3D11PixelShader* ps, const char* names);
static bool HlReady();
static int g_carN;   // traffic cars followed (carlights.inc)
static void CarsRead(ID3D11DeviceContext* ctx);
static int CarLights(int c, float (*pos)[4], float (*col)[4], float (*dir)[4], float (*lo)[4]);   // lo w: the cone's cosine
static int CarMatCount();
static ID3D11PixelShader* HlSubstitute(ID3D11DeviceContext* ctx, ID3D11PixelShader* ps);
static void HlBind(ID3D11DeviceContext* ctx, bool on);
static ID3D11ShaderResourceView* g_hlShadow;
struct LightPS { ID3D11PixelShader* ps; int kind, var, shadow; };   // var: 0 = position from gGlobalCB, 1 = from the view ray
static LightPS g_lightPS[64];
static volatile LONG g_lightPSN;
// 2.2.0-dev.32: the game's lights one per object (a street lamp's own: gone when it is knocked down): their PSs read
// deferred_lightPosition (one, in gObjectCB), not the batches' deferred_lightPositions
static ID3D11PixelShader* g_objLightPS[128];
static volatile LONG g_objLightN;
static bool ObjLightScan(ID3D11PixelShader* ps)
{
    LONG n = g_objLightN;
    for (LONG i = 0; i < n && i < 128; ++i) if (g_objLightPS[i] == ps) return true;
    return false;
}
// 2.2.0-dev.34: the game's lamps (found with dbgskip.inc): light volumes reading deferred_depthBuffer / normalBuffer +
// DiffuseSampler + SpecularSampler, the light's data from the VS (no deferred_light* constants in the PS); a spot (the
// road lamps) has TEXCOORD3 in (its direction), a point (parks, walls) not
static ID3D11PixelShader* g_gameLampPS[64];
static unsigned char g_gameLampType[64];
static volatile LONG g_gameLampN;
// 2.2.0-dev.38: the lamps' halos and beams (found with dbgskip.inc), by their code's hash (FNV-1a 64, low 32 bits)
static ID3D11PixelShader* g_lampHaloPS[8];
static ID3D11PixelShader* g_lampBeamPS[8];
static volatile LONG g_lampHaloN, g_lampBeamN;
static unsigned g_haloSkipped;
static void LampFxNote(const void* code, SIZE_T size, ID3D11PixelShader* ps)
{
    unsigned long long h = 1469598103934665603ull;
    for (SIZE_T q = 0; q < size; ++q) { h ^= ((const unsigned char*)code)[q]; h *= 1099511628211ull; }
    unsigned lo = (unsigned)h;
    if (lo == 0xb2dd1d22u) { LONG k = InterlockedIncrement(&g_lampHaloN) - 1; if (k < 8) g_lampHaloPS[k] = ps; else g_lampHaloN = 8; Log("the game's lamps: their halo shader %p", ps); }
    if (lo == 0xf922023du) { LONG k = InterlockedIncrement(&g_lampBeamN) - 1; if (k < 8) g_lampBeamPS[k] = ps; else g_lampBeamN = 8; Log("the game's lamps: their beam shader %p", ps); }
}
static int LampFxScan(ID3D11PixelShader* ps)
{
    for (LONG i = 0; i < g_lampHaloN && i < 8; ++i) if (g_lampHaloPS[i] == ps) return 1;
    for (LONG i = 0; i < g_lampBeamN && i < 8; ++i) if (g_lampBeamPS[i] == ps) return 2;
    return 0;
}
static int GameLampScan(ID3D11PixelShader* ps)
{
    LONG n = g_gameLampN;
    for (LONG i = 0; i < n && i < 64; ++i) if (g_gameLampPS[i] == ps) return g_gameLampType[i];
    return 0;
}
static int LightKindScan(ID3D11PixelShader* ps)
{
    LONG n = g_lightPSN;
    for (LONG i = 0; i < n; ++i) if (g_lightPS[i].ps == ps) return g_lightPS[i].kind;
    return 0;
}
// 2.2.0-dev.153: what a pixel shader is among the game's lights, kept per shader (dev.152's "draw hooks:" log:
// GameLightSkip 0.5 - 1.4 ms a frame, HlScaleBegin 0.2 - 0.36, HlAfterDraw 0.2: each draw walked these tables, up to 64 +
// 128 + the light kinds + 16 entries). The tables only grow: a record holds their sizes as it was made (sig) and is
// made again when one grew. One slot per hash (another shader there: made again)
struct PsRec { ID3D11PixelShader* ps; unsigned sig; unsigned char gl, lk, ol, fx; };
static PsRec g_psRec[2048];
static PsRec PsRecOf(ID3D11PixelShader* ps)
{
    unsigned sig = (unsigned)g_gameLampN ^ ((unsigned)g_lightPSN << 8) ^ ((unsigned)g_objLightN << 16) ^ ((unsigned)g_lampHaloN << 24) ^ ((unsigned)g_lampBeamN << 28) ^ 0x80000000u;
    static PsRec last;   // (2.2.0-dev.438: asked 4-5 times a draw for the same shader: the last one kept)
    if (last.ps == ps && last.sig == sig && ps) return last;
    PsRec& e = g_psRec[(((unsigned)(size_t)ps >> 4) * 2654435761u) >> 21];
    PsRec r = e;
    if (r.ps == ps && r.sig == sig && e.ps == ps) { last = r; return r; }
    r.ps = ps; r.sig = sig;
    r.gl = (unsigned char)GameLampScan(ps); r.lk = (unsigned char)LightKindScan(ps); r.ol = ObjLightScan(ps) ? 1 : 0; r.fx = (unsigned char)LampFxScan(ps);
    e.ps = 0; e.sig = sig; e.gl = r.gl; e.lk = r.lk; e.ol = r.ol; e.fx = r.fx; e.ps = ps;
    last = r;
    return r;
}
static bool ObjLightOf(ID3D11PixelShader* ps) { return PsRecOf(ps).ol != 0; }
static int LampFxOf(ID3D11PixelShader* ps) { return PsRecOf(ps).fx; }
static int GameLampOf(ID3D11PixelShader* ps) { return PsRecOf(ps).gl; }
static int LightKindOf(ID3D11PixelShader* ps) { return PsRecOf(ps).lk; }
static void SkyNote(const void* code, SIZE_T size, ID3D11PixelShader* ps, const char* name);
static void WetNote(const void* code, SIZE_T size, ID3D11PixelShader* ps, const char* name);
static void PuddleNote(const void* code, SIZE_T size, ID3D11PixelShader* ps);
static void SkyNoteGame(const void* code, SIZE_T size, ID3D11PixelShader* ps, const char* name);
static ID3D11PixelShader* SkySubstitute(ID3D11DeviceContext* ctx, ID3D11PixelShader* ps);
static void SkyBindForSun(ID3D11DeviceContext* ctx);
static ID3D11ShaderResourceView* SkyCloudNow();   // 2.2.0-dev.397 (sky.inc)
static void RainBind(ID3D11DeviceContext* ctx);   // rain.inc
static void RainFrame(ID3D11DeviceContext* ctx);  // (rain.inc) 1.84: the player's car this frame, the rain constants
static void SkyAfterDraw(ID3D11DeviceContext* ctx);
static void SkyApplyWeather(int k);
struct DrawCall;
static void SkyBeforeDraw(ID3D11DeviceContext* ctx, const DrawCall& d);
static bool g_skyPending;
static bool g_skyOursBound;   // 1.98g: our sky shader bound now (the immediate context; counted per draw)
static bool g_skyDrawLog;
static void WaterNote(ID3D11PixelShader* ps, const char* name);   // water.inc
// 2.2.0-dev.60: the game's near lights' PSs (deferred_lightPositions, a batch; or deferred_lightPosition, one): where
// their positions and colours are in the PS constants, so the ones at our map lamps can be put out one by one
struct NlSh { ID3D11PixelShader* ps; short slot, posOff, posN, colOff; };
static NlSh g_nl[128];
static volatile LONG g_nlN;
static void NlReflect(ID3D11ShaderReflection* r, ID3D11PixelShader* ps)
{
    D3D11_SHADER_DESC sd;
    r->GetDesc(&sd);
    for (UINT c = 0; c < sd.ConstantBuffers; ++c) {
        ID3D11ShaderReflectionConstantBuffer* cb = r->GetConstantBufferByIndex(c);
        D3D11_SHADER_BUFFER_DESC cbd;
        if (!cb || FAILED(cb->GetDesc(&cbd))) continue;
        int posOff = -1, posN = 0, colOff = -1;
        char vars[600] = "";
        for (UINT v = 0; v < cbd.Variables; ++v) {
            ID3D11ShaderReflectionVariable* var = cb->GetVariableByIndex(v);
            D3D11_SHADER_VARIABLE_DESC vd;
            if (FAILED(var->GetDesc(&vd))) continue;
            D3D11_SHADER_TYPE_DESC td = {};
            if (var->GetType()) var->GetType()->GetDesc(&td);
            int el = td.Elements ? (int)td.Elements : 1;
            if (strlen(vars) < 520) { char one[96]; _snprintf(one, sizeof(one), " %s@%u[%d]", vd.Name, vd.StartOffset, el); one[95] = 0; strcat(vars, one); }
            if (!strcmp(vd.Name, "deferred_lightPositions") || !strcmp(vd.Name, "deferred_lightPosition")) { posOff = (int)vd.StartOffset; posN = el; }
            else if (colOff < 0 && strstr(vd.Name, "deferred_light") && (strstr(vd.Name, "olour") || strstr(vd.Name, "olor"))) colOff = (int)vd.StartOffset;
        }
        if (posOff < 0) continue;
        D3D11_SHADER_INPUT_BIND_DESC bind;
        if (FAILED(r->GetResourceBindingDescByName(cbd.Name, &bind))) return;
        static int logged;
        if (logged++ < 6) Log("the game's near lights: ps %p, %s (b%u, %u bytes):%s", ps, cbd.Name, bind.BindPoint, cbd.Size, vars);
        LONG k = InterlockedIncrement(&g_nlN) - 1;
        if (k >= 128) { g_nlN = 128; return; }
        g_nl[k].slot = (short)bind.BindPoint; g_nl[k].posOff = (short)posOff; g_nl[k].posN = (short)(posN > 8 ? 8 : posN); g_nl[k].colOff = (short)colOff;
        MemoryBarrier();
        g_nl[k].ps = ps;
        return;
    }
}
static void MbNote(const void* code, SIZE_T size, ID3D11PixelShader* ps, const char* name);   // 2.2.0-dev.529 (mblur.inc)
static void NameShader(const void* code, SIZE_T size, ID3D11PixelShader* ps)
{
    LONG n = g_psNameCount;
    if (n >= 4096 || !g_reflect) return;
    ID3D11ShaderReflection* r = 0;
    if (FAILED(g_reflect(code, size, __uuidof(ID3D11ShaderReflection), (void**)&r)) || !r) return;
    char buf[96] = "";
    D3D11_SHADER_DESC sd;
    r->GetDesc(&sd);
    for (UINT i = 0; i < sd.BoundResources && strlen(buf) < 70; ++i) {
        D3D11_SHADER_INPUT_BIND_DESC bd;
        if (SUCCEEDED(r->GetResourceBindingDesc(i, &bd)) && bd.Type == D3D_SIT_TEXTURE) {
            strncat(buf, bd.Name, 24);
            strcat(buf, ",");
        }
    }
    if (sd.ConstantBuffers) {
        ID3D11ShaderReflectionConstantBuffer* c = r->GetConstantBufferByIndex(0);
        D3D11_SHADER_BUFFER_DESC cd;
        if (c && SUCCEEDED(c->GetDesc(&cd)) && cd.Variables) {
            D3D11_SHADER_VARIABLE_DESC vd;
            if (SUCCEEDED(c->GetVariableByIndex(0)->GetDesc(&vd)) && strlen(buf) < 80) { strcat(buf, "|"); strncat(buf, vd.Name, 14); }
        }
    }
    {   // the game's light shaders
        int kind = 0;
        bool objLight = false;
        for (UINT c = 0; c < sd.ConstantBuffers && !kind; ++c) {
            ID3D11ShaderReflectionConstantBuffer* cb = r->GetConstantBufferByIndex(c);
            D3D11_SHADER_BUFFER_DESC cbd;
            if (!cb || FAILED(cb->GetDesc(&cbd))) continue;
            for (UINT v = 0; v < cbd.Variables; ++v) {
                D3D11_SHADER_VARIABLE_DESC vd;
                if (FAILED(cb->GetVariableByIndex(v)->GetDesc(&vd))) continue;
                if (!strcmp(vd.Name, "deferred_lightPositions")) kind = 1;
                else if (!strcmp(vd.Name, "deferred_lightProjectionMatrix")) kind = 2;
                else if (!strcmp(vd.Name, "deferred_lightPosition")) objLight = true;
            }
        }
        D3D11_SHADER_INPUT_BIND_DESC lb;
        if (!kind && SUCCEEDED(r->GetResourceBindingDescByName("deferred_depthBufferSampler", &lb)) && SUCCEEDED(r->GetResourceBindingDescByName("deferred_normalBufferSampler", &lb))
            && SUCCEEDED(r->GetResourceBindingDescByName("DiffuseSampler", &lb)) && SUCCEEDED(r->GetResourceBindingDescByName("SpecularSampler", &lb))
            && strstr(buf, "normalBufferSam,DiffuseSampler,")) {   // (dev.36: the world's own lighting has AdditiveSampler there: not a lamp)
            int type = 1;
            for (UINT i = 0; i < sd.InputParameters; ++i) {
                D3D11_SIGNATURE_PARAMETER_DESC pd;
                if (SUCCEEDED(r->GetInputParameterDesc(i, &pd)) && pd.SemanticName && !_stricmp(pd.SemanticName, "TEXCOORD") && pd.SemanticIndex == 3) type = 2;
            }
            LONG k = InterlockedIncrement(&g_gameLampN) - 1;
            if (k < 64) { g_gameLampType[k] = (unsigned char)type; g_gameLampPS[k] = ps; } else g_gameLampN = 64;
            Log("the game's lamps: a %s light shader %p (%s)", type == 2 ? "spot (road lamps)" : "point (parks, walls)", ps, buf);
        }
        if (kind == 1 || (!kind && objLight)) NlReflect(r, ps);   // (2.2.0-dev.60)
        if (!kind && objLight) {
            LONG k = InterlockedIncrement(&g_objLightN) - 1;
            if (k < 128) g_objLightPS[k] = ps; else g_objLightN = 128;
        }
        if (kind) {
            int var = 1, shadow = 0;
            D3D11_SHADER_INPUT_BIND_DESC ib;
            if (SUCCEEDED(r->GetResourceBindingDescByName("gGlobalCB", &ib))) var = 0;
            if (SUCCEEDED(r->GetResourceBindingDescByName("shadowMap0", &ib))) shadow = 1;
            LONG k = InterlockedIncrement(&g_lightPSN) - 1;
            if (k < 64) { g_lightPS[k].ps = ps; g_lightPS[k].kind = kind; g_lightPS[k].var = var; g_lightPS[k].shadow = shadow; } else g_lightPSN = 64;
        }
    }
    r->Release();
    LampFxNote(code, size, ps);   // 2.2.0-dev.38
    g_psNames[n].ps = ps;
    memcpy(g_psNames[n].name, buf, sizeof(buf));
    SkyNote(code, size, ps, buf);   // sky research (skyrecon.inc)
    WetNote(code, size, ps, buf);   // the game's wetness (skyrecon.inc)
    PuddleNote(code, size, ps);     // its puddle maps (gamewet.inc)
    SkyNoteGame(code, size, ps, buf);   // the sky we replace (sky.inc)
    WaterNote(ps, buf);                 // 1.98c: the river (water.inc)
    // the first post-processing passes (motion blur, else the HDR downsample): the air goes in before them
    if (strstr(buf, "HDRToneMapping"))
        for (int k = 0; k < 8; ++k) if (!g_tonePS[k]) { g_tonePS[k] = ps; break; }
    if (strstr(buf, "MotionBlurPixe") || strstr(buf, "HDRToneMapping")) {
        for (int k = 0; k < 16; ++k) if (!g_postPS[k]) { g_postPS[k] = ps; Log("post-processing shader %p: %s", ps, buf); break; }
    }
    MbNote(code, size, ps, buf);   // 2.2.0-dev.529: the game's motion blur (mblur.inc)
    NoteFinalPS(ps, buf);
    InterlockedIncrement(&g_psNameCount);
}

static const char* PsNameOf(ID3D11PixelShader* ps)
{
    LONG n = g_psNameCount;
    for (LONG i = 0; i < n; ++i) if (g_psNames[i].ps == ps) return g_psNames[i].name;
    return "?";
}

static SunInfo* FindSun(ID3D11PixelShader* ps)
{
    if (!ps) return 0;
    LONG n = g_sunCount;
    for (LONG i = 0; i < n; ++i)
        if (g_sun[i].ps == ps) return &g_sun[i];
    return 0;
}

// ---------------------------------------------------------------- hooks

typedef HRESULT(STDMETHODCALLTYPE* CreatePSFn)(ID3D11Device*, const void*, SIZE_T, ID3D11ClassLinkage*, ID3D11PixelShader**);
typedef void(STDMETHODCALLTYPE* PSSetShaderFn)(ID3D11DeviceContext*, ID3D11PixelShader*, ID3D11ClassInstance* const*, UINT);
typedef void(STDMETHODCALLTYPE* DrawFn)(ID3D11DeviceContext*, UINT, UINT);
typedef void(STDMETHODCALLTYPE* DrawIndexedFn)(ID3D11DeviceContext*, UINT, UINT, INT);
typedef void(STDMETHODCALLTYPE* DrawIndexedInstancedFn)(ID3D11DeviceContext*, UINT, UINT, UINT, INT, UINT);
typedef void(STDMETHODCALLTYPE* DrawInstancedFn)(ID3D11DeviceContext*, UINT, UINT, UINT, UINT);
typedef HRESULT(STDMETHODCALLTYPE* PresentFn)(IDXGISwapChain*, UINT, UINT);
static CreatePSFn oCreatePS;
static PSSetShaderFn oPSSetShader;
// 2.2.0-dev.437: the immediate context's vertex shader kept as it is set (the CPU profile: VSGetShader once a draw,
// ~2.5 % of the drawing thread). Checked against Direct3D every 256th draw: 4 differences -> asked every draw as before
typedef void(STDMETHODCALLTYPE* VSSetShaderFn)(ID3D11DeviceContext*, ID3D11VertexShader*, ID3D11ClassInstance* const*, UINT);
static VSSetShaderFn oVSSetShader;
static ID3D11VertexShader* g_curVs;
static bool g_vsKnown, g_vsTrackOff;
static unsigned g_vsCheckN, g_vsBad;
static DrawFn oDraw;
static DrawIndexedFn oDrawIndexed;
// 2.2.0-dev.155: NFS13Fix ("Most Wanted 2012 GAMEFIX", nfsmods 8022: DLSS / FSR, borderless, no 60 FPS cap) in the game.
// It hooks the same Draw / DrawIndexed / UpdateSubresource code (only where they still start "mov edi,edi; push ebp":
// ours there first, it hooked nothing and its upscaling broke: no jitter, the game's blit drawn over the upscaled
// picture), and in a copy of the context's table OMSetRenderTargets (the scene colour it upscales: the last scene-sized
// target bound before the back buffer) and PSSetSamplers (a mip bias). So with it: our three code hooks go in after
// its own, in front of them (CodeHooksTick); the game's draws go on through it (oDrawNext), ours straight to Direct3D
// (oDraw: its draw hook skips what follows its upscale until a draw with another texture: our look pass would end the
// skipping), and our own target binds and samplers past it (OmSet, PsSmp)
static ID3D11DeviceContext* g_immCtx;
static unsigned g_rtGen = 1;
// 2.2.0-dev.434: the targets' number from a counter that never repeats; the game's own binding remembered: our draws
// inside a game draw (the car mask, late cut-outs, paint, grass...) bound their target and put the game's back, and every
// such OmSet gave a new number: MainTarget / DrawDsv / the G-buffer test asked Direct3D again on the next game draws (4-6
// calls each). Put back exactly (the same views), the number is the game's binding's again: its answers still good
static unsigned g_rtGenNext = 1;
static ID3D11RenderTargetView* g_gameRt[8];
static ID3D11DepthStencilView* g_gameDs;
static unsigned g_gameRtGen;
static bool g_gameRtOk;
static unsigned g_rtKept;   // (counted: put back with the number kept)
static void RtGenNew() { g_rtGen = ++g_rtGenNext; g_gameRtOk = false; }
static void RtNoteGame(UINT n, ID3D11RenderTargetView* const* v, ID3D11DepthStencilView* d)
{
    g_rtGen = ++g_rtGenNext;
    for (UINT k = 0; k < 8; ++k) g_gameRt[k] = v && k < n ? v[k] : 0;
    g_gameDs = d; g_gameRtGen = g_rtGen; g_gameRtOk = true;
}
static bool RtIsGame(UINT n, ID3D11RenderTargetView* const* v, ID3D11DepthStencilView* d)
{
    if (!g_gameRtOk || d != g_gameDs) return false;
    for (UINT k = 0; k < 8; ++k) if ((v && k < n ? v[k] : 0) != g_gameRt[k]) return false;
    return true;
}
static bool g_omOurs;   // OmSet through the hooked OMSetRenderTargets (no raw one): HkOMSetRT leaves the number to it
static bool g_fix13;
typedef void(STDMETHODCALLTYPE* RawOMSetRTFn)(ID3D11DeviceContext*, UINT, ID3D11RenderTargetView* const*, ID3D11DepthStencilView*);
typedef void(STDMETHODCALLTYPE* RawPSSmpFn)(ID3D11DeviceContext*, UINT, UINT, ID3D11SamplerState* const*);
static RawOMSetRTFn g_rawOM;
static RawPSSmpFn g_rawSmp;
static void** g_omLaterVt;   // (2.2.0-dev.157: with NFS13Fix our OMSetRenderTargets hook put in at the first Present)
static bool IsFix13Code(const void* p)
{
    HMODULE m = 0, f = GetModuleHandleA("NFS13Fix.asi");
    return f && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)p, &m) && m == f;
}
static DrawFn oDrawNext;
static DrawIndexedFn oDrawIndexedNext;
// 2.2.0-dev.156: a recursion trap: dev.155 with NFS13Fix and no ReShade ran out of stack (a crash in Log, the first to
// touch it after); a hook entered 48 deep says where from (once) and does nothing more, the loop broken
static void RecTrap(const char* name, void* ret)
{
    static char said[8];
    int k = name[0] & 7;
    if (said[k]) return;
    said[k] = 1;
    HMODULE m = 0; char full[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)ret, &m))
        GetModuleFileNameA(m, full, MAX_PATH);
    const char* b = strrchr(full, 92);
    Log("RECURSION: %s entered 48 deep, called from %p (%s+%lx): broken", name, ret, b ? b + 1 : full,
        (unsigned long)((char*)ret - (char*)m));
}
struct RecGuard {
    int* d; bool deep;
    RecGuard(int& depth, const char* name, void* ret) : d(&depth) { deep = ++depth > 48; if (deep) RecTrap(name, ret); }
    ~RecGuard() { --*d; }
};
#define REC_GUARD(name) static int s_recDepth; RecGuard recGuard(s_recDepth, name, _ReturnAddress()); if (recGuard.deep) return
static void OmSet(ID3D11DeviceContext* c, UINT n, ID3D11RenderTargetView* const* v, ID3D11DepthStencilView* d)
{
    REC_GUARD("OmSet");
    if (c != g_immCtx) { c->OMSetRenderTargets(n, v, d); return; }
    bool game = RtIsGame(n, v, d);   // (2.2.0-dev.434: the game's own put back: its number again)
    unsigned keep = g_gameRtGen;
    if (g_rawOM) g_rawOM(c, n, v, d);
    else { g_omOurs = true; c->OMSetRenderTargets(n, v, d); g_omOurs = false; }
    if (game) { g_rtGen = keep; ++g_rtKept; }
    else { g_rtGen = ++g_rtGenNext; }   // (the game's binding still remembered: ours is put back after)
}
static void PsSmp(ID3D11DeviceContext* c, UINT s, UINT n, ID3D11SamplerState* const* v)
{
    REC_GUARD("PsSmp");
    if (g_rawSmp && c == g_immCtx) g_rawSmp(c, s, n, v);
    else c->PSSetSamplers(s, n, v);
}
static DrawIndexedInstancedFn oDrawIndexedInstanced;
static DrawInstancedFn oDrawInstanced;
static PresentFn oPresent;

// sun-pass shader currently bound, per context (the game may record on deferred contexts)
struct CtxState { ID3D11DeviceContext* ctx; SunInfo* sun; };
static CtxState g_ctxState[16];
static ID3D11PixelShader* g_lastPS;   // last pixel shader on the immediate context (frame trace)
static ID3D11PixelShader* g_psFin;    // 1.99: what HkPSSetShader bound for it (ours instead: the split view draws both)
static CRITICAL_SECTION g_ctxLock;
static volatile LONG g_sunBindsImm, g_sunBindsDef, g_sunDrawsImm, g_sunDrawsDef, g_psCalls;
static volatile LONG g_drawCnt[8];   // Draw, DrawIndexed, DrawInstanced, DrawIndexedInstanced, DrawAuto, IndexedIndirect, InstancedIndirect, ExecuteCommandList
static volatile LONG g_traceLeft = 40;  // calls to log right after the first sun-shader binds
static void Trace(const char* what, ID3D11DeviceContext* ctx, const void* p)
{
    if (g_traceLeft <= 0) return;
    InterlockedDecrement(&g_traceLeft);
    Log("trace: %s ctx %p %p", what, ctx, p);
}
static volatile LONG g_tracing;

static SunInfo** CurSlot(ID3D11DeviceContext* ctx)
{
    for (int i = 0; i < 16; ++i) if (g_ctxState[i].ctx == ctx) return &g_ctxState[i].sun;
    EnterCriticalSection(&g_ctxLock);
    SunInfo** r = 0;
    for (int i = 0; i < 16 && !r; ++i) if (g_ctxState[i].ctx == ctx) r = &g_ctxState[i].sun;
    for (int i = 0; i < 16 && !r; ++i) if (!g_ctxState[i].ctx) { g_ctxState[i].ctx = ctx; r = &g_ctxState[i].sun; }
    LeaveCriticalSection(&g_ctxLock);
    static SunInfo* dummy;
    return r ? r : &dummy;
}

// our resources
static ID3D11Device* g_dev;

// 2.2.0-dev.167 (PLAN_2.3 step 5.3): what our own GPU resources take. The game is 32-bit: every texture and buffer we
// make takes address space too (staging copies all of theirs), 4 GB in all. Every one we make goes through NlTex2D /
// NlTex3D / NlTex1D / NlBuf (the call's file and line are its "site") and carries a tag (SetPrivateDataInterface): the
// runtime lets it go when the resource is destroyed, and its bytes come off its site's count. MemReport: the totals and
// the biggest sites, in the log (3 minutes after the start, then every 5 minutes).
struct MemSite { const char* file; int line; volatile LONG64 bytes; volatile LONG count; int kind; };   // kind: 0 texture, 1 staging, 2 buffer
static MemSite g_memSite[384];
static volatile LONG g_memSiteN;
static CRITICAL_SECTION g_memCs;
static volatile LONG g_memCsInit;
static const GUID kNlMemGuid = { 0x6b1e2f47, 0x3c9a, 0x4d2e, { 0x9a, 0x51, 0x7e, 0x20, 0x4c, 0x11, 0xd3, 0x67 } };
struct NlMemTag : IUnknown {
    LONG ref; int site; LONG64 bytes;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** o) { *o = 0; return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() { return InterlockedIncrement(&ref); }
    ULONG STDMETHODCALLTYPE Release()
    {
        LONG r = InterlockedDecrement(&ref);
        if (r == 0) { InterlockedExchangeAdd64(&g_memSite[site].bytes, -bytes); InterlockedDecrement(&g_memSite[site].count); delete this; }
        return r;
    }
};
static int MemSiteOf(const char* file, int line, int kind)
{
    if (InterlockedCompareExchange(&g_memCsInit, 1, 0) == 0) { InitializeCriticalSection(&g_memCs); InterlockedExchange(&g_memCsInit, 2); }
    while (g_memCsInit != 2) Sleep(0);
    EnterCriticalSection(&g_memCs);
    int n = g_memSiteN, k = 0;
    for (; k < n; ++k) if (g_memSite[k].line == line && g_memSite[k].kind == kind && g_memSite[k].file == file) break;
    if (k == n) {
        if (n >= 383) k = 383;   // (the last one: all the rest)
        else { g_memSite[n].file = file; g_memSite[n].line = line; g_memSite[n].kind = kind; InterlockedExchange(&g_memSiteN, n + 1); }
    }
    LeaveCriticalSection(&g_memCs);
    return k;
}
static void MemTag(ID3D11DeviceChild* r, const char* file, int line, int kind, LONG64 bytes)
{
    if (!r) return;
    NlMemTag* t = new NlMemTag;
    t->ref = 1; t->site = MemSiteOf(file, line, kind); t->bytes = bytes;
    InterlockedExchangeAdd64(&g_memSite[t->site].bytes, bytes);
    InterlockedIncrement(&g_memSite[t->site].count);
    if (FAILED(r->SetPrivateDataInterface(kNlMemGuid, t))) { InterlockedExchangeAdd64(&g_memSite[t->site].bytes, -bytes); InterlockedDecrement(&g_memSite[t->site].count); }
    t->Release();
}
static int FmtBits(DXGI_FORMAT f)
{
    switch (f) {
    case DXGI_FORMAT_R32G32B32A32_TYPELESS: case DXGI_FORMAT_R32G32B32A32_FLOAT: case DXGI_FORMAT_R32G32B32A32_UINT: case DXGI_FORMAT_R32G32B32A32_SINT: return 128;
    case DXGI_FORMAT_R32G32B32_TYPELESS: case DXGI_FORMAT_R32G32B32_FLOAT: case DXGI_FORMAT_R32G32B32_UINT: case DXGI_FORMAT_R32G32B32_SINT: return 96;
    case DXGI_FORMAT_R16G16B16A16_TYPELESS: case DXGI_FORMAT_R16G16B16A16_FLOAT: case DXGI_FORMAT_R16G16B16A16_UNORM: case DXGI_FORMAT_R16G16B16A16_UINT:
    case DXGI_FORMAT_R16G16B16A16_SNORM: case DXGI_FORMAT_R16G16B16A16_SINT: case DXGI_FORMAT_R32G32_TYPELESS: case DXGI_FORMAT_R32G32_FLOAT:
    case DXGI_FORMAT_R32G32_UINT: case DXGI_FORMAT_R32G32_SINT: case DXGI_FORMAT_R32G8X24_TYPELESS: case DXGI_FORMAT_D32_FLOAT_S8X24_UINT: return 64;
    case DXGI_FORMAT_R16_TYPELESS: case DXGI_FORMAT_R16_FLOAT: case DXGI_FORMAT_D16_UNORM: case DXGI_FORMAT_R16_UNORM: case DXGI_FORMAT_R16_UINT:
    case DXGI_FORMAT_R16_SNORM: case DXGI_FORMAT_R16_SINT: case DXGI_FORMAT_R8G8_TYPELESS: case DXGI_FORMAT_R8G8_UNORM: case DXGI_FORMAT_R8G8_UINT:
    case DXGI_FORMAT_R8G8_SNORM: case DXGI_FORMAT_R8G8_SINT: return 16;
    case DXGI_FORMAT_R8_TYPELESS: case DXGI_FORMAT_R8_UNORM: case DXGI_FORMAT_R8_UINT: case DXGI_FORMAT_R8_SNORM: case DXGI_FORMAT_R8_SINT: case DXGI_FORMAT_A8_UNORM: return 8;
    case DXGI_FORMAT_BC1_TYPELESS: case DXGI_FORMAT_BC1_UNORM: case DXGI_FORMAT_BC1_UNORM_SRGB: case DXGI_FORMAT_BC4_TYPELESS: case DXGI_FORMAT_BC4_UNORM: case DXGI_FORMAT_BC4_SNORM: return 4;
    case DXGI_FORMAT_BC2_TYPELESS: case DXGI_FORMAT_BC2_UNORM: case DXGI_FORMAT_BC2_UNORM_SRGB: case DXGI_FORMAT_BC3_TYPELESS: case DXGI_FORMAT_BC3_UNORM:
    case DXGI_FORMAT_BC3_UNORM_SRGB: case DXGI_FORMAT_BC5_TYPELESS: case DXGI_FORMAT_BC5_UNORM: case DXGI_FORMAT_BC5_SNORM: case DXGI_FORMAT_BC7_TYPELESS:
    case DXGI_FORMAT_BC7_UNORM: case DXGI_FORMAT_BC7_UNORM_SRGB: case DXGI_FORMAT_BC6H_TYPELESS: case DXGI_FORMAT_BC6H_UF16: case DXGI_FORMAT_BC6H_SF16: return 8;
    default: return 32;
    }
}
static LONG64 TexBytes(UINT w, UINT h, UINT d, UINT arr, UINT mips, UINT samples, DXGI_FORMAT f)
{
    LONG64 sum = 0;
    UINT levels = mips ? mips : 32;
    for (UINT k = 0; k < levels; ++k) {
        sum += (LONG64)w * h * d;
        if (w == 1 && h == 1 && d == 1) break;
        w = w > 1 ? w / 2 : 1; h = h > 1 ? h / 2 : 1; d = d > 1 ? d / 2 : 1;
    }
    return sum * (arr ? arr : 1) * (samples ? samples : 1) * FmtBits(f) / 8;
}
static HRESULT NlTex2D(const char* file, int line, const D3D11_TEXTURE2D_DESC* d, const D3D11_SUBRESOURCE_DATA* s, ID3D11Texture2D** o)
{
    HRESULT hr = g_dev->CreateTexture2D(d, s, o);
    if (SUCCEEDED(hr) && o && *o) MemTag(*o, file, line, d->Usage == D3D11_USAGE_STAGING ? 1 : 0, TexBytes(d->Width, d->Height, 1, d->ArraySize, d->MipLevels, d->SampleDesc.Count, d->Format));
    return hr;
}
static HRESULT NlTex3D(const char* file, int line, const D3D11_TEXTURE3D_DESC* d, const D3D11_SUBRESOURCE_DATA* s, ID3D11Texture3D** o)
{
    HRESULT hr = g_dev->CreateTexture3D(d, s, o);
    if (SUCCEEDED(hr) && o && *o) MemTag(*o, file, line, d->Usage == D3D11_USAGE_STAGING ? 1 : 0, TexBytes(d->Width, d->Height, d->Depth, 1, d->MipLevels, 1, d->Format));
    return hr;
}
static HRESULT NlTex1D(const char* file, int line, const D3D11_TEXTURE1D_DESC* d, const D3D11_SUBRESOURCE_DATA* s, ID3D11Texture1D** o)
{
    HRESULT hr = g_dev->CreateTexture1D(d, s, o);
    if (SUCCEEDED(hr) && o && *o) MemTag(*o, file, line, d->Usage == D3D11_USAGE_STAGING ? 1 : 0, TexBytes(d->Width, 1, 1, d->ArraySize, d->MipLevels, 1, d->Format));
    return hr;
}
static HRESULT NlBuf(const char* file, int line, const D3D11_BUFFER_DESC* d, const D3D11_SUBRESOURCE_DATA* s, ID3D11Buffer** o)
{
    HRESULT hr = g_dev->CreateBuffer(d, s, o);
    if (SUCCEEDED(hr) && o && *o) MemTag(*o, file, line, d->Usage == D3D11_USAGE_STAGING ? 1 : 2, d->ByteWidth);
    return hr;
}
static void MemReport(const char* why)
{
    int n = g_memSiteN;
    LONG64 tot[3] = {}; LONG cnt[3] = {};
    int order[384];
    for (int k = 0; k < n; ++k) { tot[g_memSite[k].kind] += g_memSite[k].bytes; cnt[g_memSite[k].kind] += g_memSite[k].count; order[k] = k; }
    for (int a = 0; a < n; ++a) for (int b = a + 1; b < n; ++b) if (g_memSite[order[b]].bytes > g_memSite[order[a]].bytes) { int t = order[a]; order[a] = order[b]; order[b] = t; }
    MEMORYSTATUSEX ms; ms.dwLength = sizeof(ms); GlobalMemoryStatusEx(&ms);
    Log("memory (%s): ours %.1f MB: textures %.1f MB (%ld), staging copies %.1f MB (%ld), buffers %.1f MB (%ld); the process's free address space %u of %u MB",
        why, (tot[0] + tot[1] + tot[2]) / 1048576.0, tot[0] / 1048576.0, cnt[0], tot[1] / 1048576.0, cnt[1], tot[2] / 1048576.0, cnt[2],
        (unsigned)(ms.ullAvailVirtual >> 20), (unsigned)(ms.ullTotalVirtual >> 20));
    char line[1024]; int len = 0;
    for (int j = 0; j < n && j < 16; ++j) {
        const MemSite& S = g_memSite[order[j]];
        if (S.bytes < 1048576) break;
        const char* f = S.file; for (const char* c = S.file; *c; ++c) if (*c == '\\' || *c == '/') f = c + 1;
        len += _snprintf(line + len, sizeof(line) - len, "%s%s:%d %.1f MB (%ld%s)", j ? ", " : "", f, S.line, S.bytes / 1048576.0, S.count, S.kind == 1 ? " staging" : S.kind == 2 ? " buf" : "");
        if (len > (int)sizeof(line) - 80) break;
    }
    if (len) Log("memory: the biggest (file:line of the making): %s", line);
}
static void MemTick()
{
    static DWORD start, next;
    DWORD now = GetTickCount();
    if (!start) { start = now; next = now + 180000; }
    if ((LONG)(now - next) >= 0) { next = now + 300000; MemReport("every 5 min"); }
}
static ID3D11PixelShader* g_psSun[4];     // [0] copy, [1] copy + SV_Depth, [2] blended, [3] blended + SV_Depth
static ID3D11PixelShader* g_psSunLean[2][4];   // 2.1.0 (SunLean): as g_psSun, [0] no debug views, [1] nor lamps
static ID3D11PixelShader* g_psHalf;       // half res: AO, shafts, contact, bounce light
static ID3D11PixelShader* g_psGIBlur;     // half res: bounce light blur + history
static ID3D11PixelShader* g_psSnap;       // half res copy of the finished scene (next frame's bounce source)
static ID3D11PixelShader* g_psCam;        // 4x2 record of the view ray (reprojection)
static ID3D11PixelShader* g_psEmit;       // lamp finder (one pixel per 32x32 tile)
static ID3D11PixelShader* g_psEditor;     // lamp editor overlay (view 24)
static ID3D11PixelShader* g_psEditorOv;   // 2.2.0-dev.418: the same into g_edOv, laid over the finished picture (DrawOverlay)
static bool g_edOvReady;
static ID3D11PixelShader* g_psAir;        // haze / glow / shafts after the transparents
static ID3D11PixelShader* g_psCarGlass;   // 1.81: the rain drops on the player's car's glass (carrain.inc)
static ID3D11VertexShader *g_vsRain, *g_vsSplash;   // 1.83: rain falling (rainfall.inc)
static ID3D11PixelShader *g_psRain, *g_psSplash;
static ID3D11VertexShader* g_vsSmoke; static ID3D11PixelShader* g_psSmoke;
static ID3D11VertexShader* g_vsSmokeUp; static ID3D11PixelShader* g_psSmokeUp;   // dev.57
static ID3D11PixelShader* g_psLampGlow;
static ID3D11VertexShader* g_vsFar; static ID3D11PixelShader* g_psFar;   // 2.2.0-dev.51: the far lamps   // 2.2.0-dev.22: the lamps' glow in the air, half the lamp light's size (a quarter of the screen)
static ID3D11PixelShader* g_psPhotoBlur; static ID3D11PixelShader* g_psPhotoDof;   // 2.2.0: the photo mode (photo.inc)
static ID3D11VertexShader* g_vsTrPath; static ID3D11PixelShader* g_psTrPath;   // dev.58l: the traffic's paths (trafficviz.inc)
static ID3D11VertexShader* g_vsPlate; static ID3D11PixelShader* g_psPlate;   // dev.58: the nitro plate (plate.inc)   // dev.54: tyre smoke (smoke.inc)
static ID3D11VertexShader *g_vsMshScatter, *g_vsMshFull, *g_vsMshMesh;   // 2.2.0-dev.376: the snow's mesh (snowmesh.inc)
static ID3D11PixelShader *g_psMshScatter, *g_psMshKeep, *g_psMshMesh, *g_psMshKeepF, *g_psMshSmooth;
static ID3D11PixelShader* g_psRays;      // 2.2.0-dev.397: the sun's rays through the sky's gaps (AirPass)
static ID3D11PixelShader* g_psHueTone;   // 2.2.0-dev.391 (huetone.inc)   // (dev.377: + the far keep, the smoothing)
static ID3D11VertexShader* g_vsBolt; static ID3D11PixelShader* g_psBolt;   // 2.2.0-dev.347: the lightning's bolt (lightning.inc)
static ID3D11VertexShader* g_vsTrail; static ID3D11PixelShader* g_psTrail;   // dev.37: tail-light trails (trail.inc)
static ID3D11VertexShader* g_vsLens;   // 1.84: rain on the lens (rainfall.inc)
static ID3D11PixelShader* g_psLens;
static ID3D11VertexShader* g_vsText;
static ID3D11PixelShader* g_psText;
static ID3D11Buffer* g_cb;
static ID3D11Buffer* g_cbText;
static ID3D11SamplerState *g_sPoint, *g_sWrap, *g_sText;
static ID3D11BlendState* g_blendAlpha;
static ID3D11BlendState* g_blendDual;     // result = src0 + dest * src1 (sun pass without a copy)
static ID3D11BlendState* g_blendAir;      // result = src.rgb + dest * src.a
static ID3D11RasterizerState* g_rsNoCull;
static ID3D11Texture2D* g_copy;
static ID3D11ShaderResourceView* g_copySrv;
static D3D11_TEXTURE2D_DESC g_copyDesc;
// half-res targets: [0] ao / shafts / contact / distance, [1] bounce light, [2] [3] bounce light blurred
// (this frame / last frame, swapped every frame), [4] the finished scene of the last frame (with mips: average).
// Camera records (4x2): this frame / last frame.
struct HalfRT { ID3D11Texture2D* t; ID3D11RenderTargetView* rtv; ID3D11ShaderResourceView* srv; };
static const int kHalfRT = 11;   // 1.49: [9] [10]: the AO over frames, this frame / last frame (swapped)   // [7] [8]: the smoothed reflections, this frame / last frame (swapped)   // [5]: the AO target smoothed (sky occlusion), then the reflections; [6] the whole scene (mips)
static HalfRT g_hrt[kHalfRT], g_camRec[2];
static HalfRT g_edOv;   // 2.2.0-dev.418: the lamp editor's gizmo apart (g_psEditorOv)
static unsigned g_snapUsed = 0x80000000u;   // 2.2.0-dev.22: the frame the rain's drops or the smoke last read the snapshot (g_hrt[6])
static HalfRT g_lampGQ;   // 2.2.0-dev.22: the glow at half the lamp light's size (t41 now)
static HalfRT g_lampLA, g_lampBA, g_lampD[4];   // 2.2.0-dev.123: the split's first half: its light, its strongest, the 4 left
static HalfRT g_lampLT, g_lampGT, g_lampBT;          // lamp light at the shown resolution (t35), the lamps' glow in the air (t41)
static UINT g_lampLW, g_lampLH;
static bool g_lampSplit;   // 1.98e: this frame's lamp pass at half size, split (the strongest lamp of a pixel in the sun pass)
static unsigned g_lampLFrame;              // frame + 1 it was made
static ID3D11PixelShader* g_psLamps;
static ID3D11PixelShader *g_psLampsA, *g_psLampsB, *g_psLampsBH;
static ID3D11PixelShader *g_psLampFull, *g_psLampFullAll;
static ID3D11PixelShader* g_psGlowWarp;
static ID3D11PixelShader* g_psSSRDbg;   // 2.2.0-dev.127: PS_SSR with the views 46, 47 (what each ray pixel did, its steps)   // 2.2.0-dev.125: the kept glow carried to the view (LampGlowEvery)   // 2.2.0-dev.125: the lamps at full size, before PS_Sun (its SUN_LEAN 1 reads them)   // 2.2.0-dev.123: the lamp pass in two (split sizes)
static ID3D11PixelShader* g_psLampsLite;   // 2.2.0-dev.122: PS_Lamps compiled without the soft shadows / screen rays (PerfTest 12)
static ID3D11PixelShader *g_psLampsBk, *g_psLampsABk;   // 2.2.0-dev.268: PS_Lamps / PS_LampsA with the bake (LampBaked on and read)
static ID3D11PixelShader *g_psBakePre, *g_psLampsBk0, *g_psLampsABk0;   // 2.2.0-dev.269: the bake's pre-pass; the dev.268 ones (test 23)
static ID3D11PixelShader *g_psLampsBD, *g_psLampPenTint;   // 2.2.0-dev.270 (LampPenTiles): PS_LampsB with the penumbra out; its tiles shown
static ID3D11PixelShader *g_psLampsB1, *g_psLampsB1D, *g_psLampsB2, *g_psLampRayMark, *g_psLampRayTint, *g_psCarBlk16, *g_psCarBlk8;   // 2.2.0-dev.271: B split (maps / rays)
static ID3D11PixelShader* g_psLampsH;   // 2.2.0-dev.83: PS_Lamps with the static lamps' history (4 targets); the plain one without it
static ID3D11PixelShader* g_psGrade;
static ID3D11PixelShader* g_psStarBright; static ID3D11PixelShader* g_psStarStreak; static ID3D11PixelShader* g_psStarAdd; static ID3D11PixelShader* g_psStarWiden;   // (2.2.0-dev.263)   // 2.2.0-dev.242: the star filter (grade.inc)
static ID3D11VertexShader* g_vsStarMask; static ID3D11PixelShader* g_psStarMask;   // 2.2.0-dev.247: the map lamps cut out of the star filter
static ID3D11PixelShader* g_psABlur;
static ID3D11PixelShader* g_psSSR;
static ID3D11PixelShader* g_psCity;                // 1.54: the city's sun shadow from the rain map (sunshadow.inc)
static ID3D11PixelShader* g_psPano;                // 1.39: our sky as seen, into a panorama (the reflections' sky)
static ID3D11Texture2D* g_panoTex[2];
static ID3D11RenderTargetView* g_panoRtv[2];
static ID3D11ShaderResourceView* g_panoSrv[2];
static bool g_panoCleared[2];
static int g_panoLast;
static ID3D11Texture2D* g_panoStage;   // (its smallest level read back now and then: how much is seen, its mean colour)
static unsigned g_panoStageFrame;
static ID3D11ShaderResourceView* g_probeSrv;   // 1.46: the sky probe (sky.inc): our sky all around, the reflections' (t68)
static ID3D11Texture2D* g_earlyTex;            // 1.47: the scene before the game's effects (the reflections' source, t70)
static ID3D11ShaderResourceView* g_earlySrv;
static unsigned g_earlyArm, g_earlyFrame;      // frame + 1: our sun pass ran / the copy was made
static unsigned g_probeFrame;
// 2.2.0-dev.108 (ReflSkyLift): the probe x this when drawn (sky.inc SK13.w): the seen sky's brightness (the panorama's mean,
// read back) over the probe's own (its faces but the lower one, read back in skyrefl.inc), only up
static float g_probeGain = 1, g_probeRawL, g_seenSkyL;                  // frame + 1 it was last drawn into
static float HalfToFloat(unsigned short h)
{
    unsigned e = (h >> 10) & 31, f = h & 1023;
    float v = e == 0 ? f / 1024.0f / 16384.0f : e == 31 ? 65504.0f : (1 + f / 1024.0f) * powf(2.0f, (float)e - 15);
    return h & 0x8000 ? -v : v;
}
static ID3D11PixelShader* g_psSSRApply;
static ID3D11PixelShader* g_psSSRAir;   // 2.1.0 (AirMerge): the reflections and the air in one pass
static void GrassSoftBind(ID3D11DeviceContext* ctx);   // 1.97l: the lawns (grass.inc): no puddles, t85
static void GrassDbgStage(ID3D11DeviceContext* ctx, int stage);
static void GrassNoteCopy(ID3D11DeviceContext* ctx, ID3D11Resource* dst, ID3D11Resource* src);   // 1.98c (grass.inc)   // 1.98c: the grass's debug (grass.inc)
static ID3D11PixelShader* g_psSSRBlur;
static ID3D11PixelShader *g_psSunMask, *g_psSunTemporal, *g_psSunUp;   // our sun shadows' mask (sunshadow.inc)
static const int kLampsUp = 256;          // lamps sent a frame (shader buffer t33)
static ID3D11Buffer* g_lampBuf;
static ID3D11ShaderResourceView* g_lampSrv;
static ID3D11UnorderedAccessView* g_tileUav[7];   // 2.2.0-dev.526: g_tileRT[0..5], g_tileZ (FL 11)
static bool Fl11();
static HalfRT g_tileRT[6];                // which lamps light which screen tile (256 bits: t31, t32; 1.96j: cut by the tile's depth: t81, t82; 1.96k: their glow: t83, t84)
static UINT g_tileW, g_tileH, g_tileFor[2];
static void TileCBind(ID3D11DeviceContext* ctx)   // 1.96j: the depth-cut tiles at t81, t82 (LampShade); 1.96k: the glow's at t83, t84
{
    ID3D11ShaderResourceView* t[4] = { g_tileRT[2].srv, g_tileRT[3].srv, g_tileRT[4].srv, g_tileRT[5].srv };
    ctx->PSSetShaderResources(81, 4, t);
}
static unsigned g_tileFrame;              // frame + 1 the tiles were made
// 2.2.0-dev.275 (view 49): the depth-cut tiles' lamp counts read back every 2 s (a copy 2 s old: ready), logged
static ID3D11Texture2D* g_tileSt[2];
static UINT g_tileStW, g_tileStH;
static DWORD g_tileStT;
static bool g_tileStPend, g_tileStCone;   // (dev.276: the cones' state when copied: the log line was one copy behind)
static int PopCnt(UINT v) { int c = 0; while (v) { v &= v - 1; ++c; } return c; }
static void TileStats(ID3D11DeviceContext* ctx)
{
    DWORD now = GetTickCount();
    if (g_tileStT && now - g_tileStT < 2000) return;
    g_tileStT = now;
    if (!g_tileRT[2].t || !g_tileRT[3].t) return;
    D3D11_TEXTURE2D_DESC d;
    g_tileRT[2].t->GetDesc(&d);
    if (g_tileStPend && g_tileStW == d.Width && g_tileStH == d.Height) {
        D3D11_MAPPED_SUBRESOURCE m0, m1;
        if (SUCCEEDED(ctx->Map(g_tileSt[0], 0, D3D11_MAP_READ, 0, &m0))) {
            if (SUCCEEDED(ctx->Map(g_tileSt[1], 0, D3D11_MAP_READ, 0, &m1))) {
                int used = 0, mx = 0, hist[5] = {};
                double sum = 0;
                for (UINT y = 0; y < d.Height; ++y) {
                    const UINT* a = (const UINT*)((const char*)m0.pData + y * m0.RowPitch);
                    const UINT* b = (const UINT*)((const char*)m1.pData + y * m1.RowPitch);
                    for (UINT x = 0; x < d.Width; ++x) {
                        int c = 0;
                        for (int q = 0; q < 4; ++q) c += PopCnt(a[x * 4 + q]) + PopCnt(b[x * 4 + q]);
                        if (!c) continue;
                        ++used; sum += c; if (c > mx) mx = c;
                        ++hist[c <= 2 ? 0 : c <= 7 ? 1 : c <= 15 ? 2 : c <= 31 ? 3 : 4];
                    }
                }
                Log("lamps per tile (cones %s): %d of %u tiles with lamps, %.1f on average, the most %d; 1-2: %d, 3-7: %d, 8-15: %d, 16-31: %d, 32+: %d",
                    g_tileStCone ? "on" : "off", used, d.Width * d.Height, used ? sum / used : 0.0, mx, hist[0], hist[1], hist[2], hist[3], hist[4]);
                ctx->Unmap(g_tileSt[1], 0);
            }
            ctx->Unmap(g_tileSt[0], 0);
        }
    }
    g_tileStPend = false;
    if (!g_tileSt[0] || g_tileStW != d.Width || g_tileStH != d.Height) {
        for (int k = 0; k < 2; ++k) if (g_tileSt[k]) { g_tileSt[k]->Release(); g_tileSt[k] = 0; }
        D3D11_TEXTURE2D_DESC s = d;
        s.Usage = D3D11_USAGE_STAGING; s.BindFlags = 0; s.CPUAccessFlags = D3D11_CPU_ACCESS_READ; s.MiscFlags = 0;
        for (int k = 0; k < 2; ++k) if (FAILED(NlTex2D(__FILE__, __LINE__, &s, 0, &g_tileSt[k]))) return;
        g_tileStW = d.Width; g_tileStH = d.Height;
    }
    ctx->CopyResource(g_tileSt[0], g_tileRT[2].t);
    ctx->CopyResource(g_tileSt[1], g_tileRT[3].t);
    g_tileStPend = true;
    g_tileStCone = g_p[594].v > 0.5f;
}
static ID3D11PixelShader* g_psTiles;
static ID3D11ComputeShader* g_csTiles;   // 2.2.0-dev.526 (LampTilesCS 788, FL 11 only)
static ID3D11PixelShader* g_psTileZ;       // 1.98f: the tiles' depth range in 8 x 8 blocks first
static HalfRT g_tileZ;                     // its target (the tiles' size x 4: nearest, furthest, sky)
static UINT g_halfW, g_halfH;
static unsigned g_giFrame[2], g_camFrame[2], g_radFrame, g_ssrFrame[2], g_aoFrame[2];
static HalfRT g_ssrRT[3];                  // reflections: raw, smoothed this frame / last frame (swapped)
static HalfRT g_ssrAux;
static HalfRT g_ssrHit;                    // 1.98: the raw ones' sharp hits (R32G32B32A32F: uv, distance, mip + conf), their size
static UINT g_ssrHitW, g_ssrHitH;   // 2.2.0-dev.127: g_ssrHit made lazily (EnsureSsrHit)
static HalfRT g_ssrDet;                    // 1.98: the sharp detail at full size (signed)
static HalfRT g_raysRT; static UINT g_raysW, g_raysH;   // 2.2.0-dev.397: PS_Rays' target (a quarter of the frame)
static bool g_shOurs;                      // 2.2.0-dev.397: this frame's shafts marched in our maps x the clouds (PS_Half)
static UINT g_ssrDetW, g_ssrDetH;
static ID3D11PixelShader* g_psSSRSharp;                    // 1.46: the raw ones' gloss and ray length (R16G16F; the gloss on w overflowed FP16)
static UINT g_ssrW, g_ssrH;
   // frame each one was written (+1, 0 = never)

static void FreeRT(HalfRT& r)
{
    if (r.srv) r.srv->Release();
    if (r.rtv) r.rtv->Release();
    if (r.t) r.t->Release();
    memset(&r, 0, sizeof(r));
}

static UINT g_mkBind;   // 2.2.0-dev.526: extra bind flags for MakeRT (EnsureTiles: UAV at FL 11)
static bool MakeRT(HalfRT& r, UINT w, UINT h, DXGI_FORMAT f, bool mips)
{
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = w; d.Height = h; d.MipLevels = mips ? 0 : 1; d.ArraySize = 1; d.Format = f;
    d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE | g_mkBind;
    d.MiscFlags = mips ? D3D11_RESOURCE_MISC_GENERATE_MIPS : 0;
    if (SUCCEEDED(NlTex2D(__FILE__, __LINE__, &d, 0, &r.t)) && SUCCEEDED(g_dev->CreateRenderTargetView(r.t, 0, &r.rtv)) &&
        SUCCEEDED(g_dev->CreateShaderResourceView(r.t, 0, &r.srv))) {
        // 1.98b: cleared at once: a new texture holds whatever was in that memory on AMD (zeros on NVIDIA as a rule);
        // a pass reading a target before it is first drawn (last frame's, a mip) read NaNs there
        ID3D11DeviceContext* ic = 0;
        g_dev->GetImmediateContext(&ic);
        if (ic) { const FLOAT z[4] = { 0, 0, 0, 0 }; ic->ClearRenderTargetView(r.rtv, z); ic->Release(); }
        return true;
    }
    FreeRT(r);   // (1.65: no half-made target left: its texture was kept, and a retry leaked it)
    return false;
}

static bool g_glowApart;   // 2.2.0-dev.22: this frame's glow is in g_lampGQ (else in g_lampGT, as before)
static ID3D11ShaderResourceView* GlowSrv() { return g_glowApart ? g_lampGQ.srv : g_lampGT.srv; }
// 2.2.0-dev.124: glowFull: the glow target at the lamp size (a quarter: the glow pass draws lw x lh there, dev.114); it
// was made half that, so the glow held the screen's top-left quarter, stretched: the haze slid apart from the view
// 2.2.0-dev.274 (LampGlowQuarter): gd, the glow's divisor (1 the same, 2 half, 4 a quarter)
static int g_lampGD;
static bool EnsureLampLT(UINT w, UINT h, int gd)
{
    if (g_lampBT.srv && g_lampLW == w && g_lampLH == h && g_lampGD == gd) return true;
    static bool failed;
    if (failed) return false;
    FreeRT(g_lampLT);
    FreeRT(g_lampGT);
    FreeRT(g_lampBT);
    FreeRT(g_lampGQ);
    if (!MakeRT(g_lampLT, w, h, DXGI_FORMAT_R16G16B16A16_FLOAT, false) || !MakeRT(g_lampGT, w, h, DXGI_FORMAT_R16G16B16A16_FLOAT, false) ||
        !MakeRT(g_lampBT, w, h, DXGI_FORMAT_R16G16B16A16_FLOAT, false) || !MakeRT(g_lampGQ, (w + gd - 1) / gd, (h + gd - 1) / gd, DXGI_FORMAT_R16G16B16A16_FLOAT, false)) {
        Log("lamp light target failed"); failed = true; return false;
    }
    g_lampLW = w; g_lampLH = h; g_lampGD = gd;
    Log("lamp light target %ux%u (glow 1/%d: %ux%u)", w, h, gd, (w + gd - 1) / gd, (h + gd - 1) / gd);
    return true;
}

// 2.2.0-dev.123: the split lamp pass's own targets (made when first used, at the lamp size): A's light and strongest
// lamp, the 4 left (indices; their light, 3 x 4 channels packed in 3)
static UINT g_lampSW, g_lampSH;
static bool EnsureLampSplit(UINT w, UINT h)
{
    if (g_lampD[3].srv && g_lampSW == w && g_lampSH == h) return true;
    static bool failed;
    if (failed) return false;
    FreeRT(g_lampLA); FreeRT(g_lampBA);
    for (int q = 0; q < 4; ++q) FreeRT(g_lampD[q]);
    bool ok = MakeRT(g_lampLA, w, h, DXGI_FORMAT_R16G16B16A16_FLOAT, false) && MakeRT(g_lampBA, w, h, DXGI_FORMAT_R16G16B16A16_FLOAT, false);
    for (int q = 0; q < 4 && ok; ++q) ok = MakeRT(g_lampD[q], w, h, DXGI_FORMAT_R16G16B16A16_FLOAT, false);
    if (!ok) {
        Log("lamp split targets failed: the one pass");
        FreeRT(g_lampLA); FreeRT(g_lampBA);
        for (int q = 0; q < 4; ++q) FreeRT(g_lampD[q]);
        failed = true; return false;
    }
    g_lampSW = w; g_lampSH = h;
    Log("lamp split targets %ux%u", w, h);
    return true;
}
// 2.2.0-dev.269: the bake's pre-pass targets (PS_BakePre, at the lamp size): the listed lamps (2 x RGBA32 uint), the
// rest's light (RGBA16F, w the mode); read at t107 .. t109 by PS_LampsBk / PS_LampsABk and the far lamps
static HalfRT g_bkPre[3];
static UINT g_bkPreW, g_bkPreH;
static bool EnsureBakePre(UINT w, UINT h)
{
    if (g_bkPre[2].srv && g_bkPreW == w && g_bkPreH == h) return true;
    static bool failed;
    if (failed) return false;
    for (int q = 0; q < 3; ++q) FreeRT(g_bkPre[q]);
    bool ok = MakeRT(g_bkPre[0], w, h, DXGI_FORMAT_R32G32B32A32_UINT, false) && MakeRT(g_bkPre[1], w, h, DXGI_FORMAT_R32G32B32A32_UINT, false) &&
              MakeRT(g_bkPre[2], w, h, DXGI_FORMAT_R16G16B16A16_FLOAT, false);
    if (!ok) {
        Log("lamps baked: the pre-pass targets failed (%ux%u): the gather in the lamp shader, as dev.268", w, h);
        for (int q = 0; q < 3; ++q) FreeRT(g_bkPre[q]);
        failed = true; return false;
    }
    g_bkPreW = w; g_bkPreH = h;
    Log("lamps baked: pre-pass targets %ux%u (%.1f MB)", w, h, w * h * 40.0 / 1048576.0);
    return true;
}
// 2.2.0-dev.270 (LampPenTiles 593, a debug): PS_LampsBD's 3rd target (R16G16F with mips: x the pixel's penumbra, y lamps
// left for PS_LampsB there); its mip at the lamps' tile size (32 x 32 screen pixels) shown by PS_LampPenTint and read
// back (every 30 frames, 2+ frames later) for the shares in the log and the menu: how much the soft code is needed
static unsigned g_frame;   // (2.2.0-dev.47 / dev.50: moved up; dev.270: up here, EnsurePen's read-back)
static HalfRT g_penRT;
static UINT g_penW, g_penH;
static const int kPenStages = 3;
static ID3D11Texture2D* g_penStage[kPenStages];
static UINT g_penSW[kPenStages], g_penSH[kPenStages];
static unsigned g_penFrame[kPenStages];
static int g_penNext, g_penTiles = -1, g_penSoft;
static float g_penPx, g_penCar, g_penLong;   // (dev.271: the pixels with lamps that ran a car ray / a long ray (B2))
static bool g_penSplit;
static DWORD g_penLog;
static bool EnsurePen(UINT w, UINT h)
{
    if (g_penRT.srv && g_penW == w && g_penH == h) return true;
    static bool failed;
    if (failed) return false;
    FreeRT(g_penRT);
    if (!MakeRT(g_penRT, w, h, DXGI_FORMAT_R16G16B16A16_FLOAT, true)) { Log("lamp penumbra tiles: the target failed (%ux%u)", w, h); failed = true; return false; }   // (dev.271: RGBA: + z a car ray, w a long one)
    g_penW = w; g_penH = h;
    return true;
}
// 2.2.0-dev.271: PS_LampsB in two (B1 the maps, B2 the screen rays under a stencil): B1's per-lamp map vis (RGBA32F),
// the stencil (D24S8 at the lamp size), its two states (mark: always, replace 1; B2: equal 1)
static HalfRT g_lampMv;
static ID3D11Texture2D* g_rayDsTex;
static ID3D11DepthStencilView* g_rayDsv;
static ID3D11DepthStencilState *g_dsMark, *g_dsRay;
static UINT g_rayW, g_rayH;
static bool EnsureRaySplit(UINT w, UINT h)
{
    if (g_lampMv.srv && g_rayDsv && g_dsMark && g_dsRay && g_rayW == w && g_rayH == h) return true;
    static bool failed;
    if (failed) return false;
    FreeRT(g_lampMv);
    if (g_rayDsv) { g_rayDsv->Release(); g_rayDsv = 0; }
    if (g_rayDsTex) { g_rayDsTex->Release(); g_rayDsTex = 0; }
    bool ok = MakeRT(g_lampMv, w, h, DXGI_FORMAT_R32G32B32A32_FLOAT, false);
    if (ok) {
        D3D11_TEXTURE2D_DESC d = {};
        d.Width = w; d.Height = h; d.MipLevels = 1; d.ArraySize = 1; d.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        ok = SUCCEEDED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_rayDsTex)) && SUCCEEDED(g_dev->CreateDepthStencilView(g_rayDsTex, 0, &g_rayDsv));
    }
    if (ok && !g_dsMark) {
        D3D11_DEPTH_STENCIL_DESC ds = {};
        ds.DepthEnable = FALSE; ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; ds.DepthFunc = D3D11_COMPARISON_ALWAYS;
        ds.StencilEnable = TRUE; ds.StencilReadMask = 0xFF; ds.StencilWriteMask = 0xFF;
        D3D11_DEPTH_STENCILOP_DESC op = { D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_REPLACE, D3D11_COMPARISON_ALWAYS };
        ds.FrontFace = op; ds.BackFace = op;
        ok = SUCCEEDED(g_dev->CreateDepthStencilState(&ds, &g_dsMark));
        D3D11_DEPTH_STENCILOP_DESC eq = { D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_COMPARISON_EQUAL };
        ds.FrontFace = eq; ds.BackFace = eq; ds.StencilWriteMask = 0;
        ok = ok && SUCCEEDED(g_dev->CreateDepthStencilState(&ds, &g_dsRay));
    }
    if (!ok) {
        Log("lamp shadows: the split's targets failed (%ux%u): PS_LampsB in one pass, as dev.270", w, h);
        FreeRT(g_lampMv);
        if (g_rayDsv) { g_rayDsv->Release(); g_rayDsv = 0; }
        if (g_rayDsTex) { g_rayDsTex->Release(); g_rayDsTex = 0; }
        failed = true; return false;
    }
    g_rayW = w; g_rayH = h;
    Log("lamp shadows: maps / screen rays apart, targets %ux%u", w, h);
    return true;
}
// the car mask's blocks for CarOnPath (R8: 1 any car pixel): 16, 128, 1024 mask pixels a side
static HalfRT g_carB[3];
static UINT g_carBW, g_carBH;
static bool EnsureCarBlk(UINT W, UINT H)
{
    if (g_carB[2].srv && g_carBW == W && g_carBH == H) return true;
    static bool failed;
    if (failed) return false;
    for (int k = 0; k < 3; ++k) FreeRT(g_carB[k]);
    const UINT sz[3] = { 16, 128, 1024 };
    for (int k = 0; k < 3; ++k)
        if (!MakeRT(g_carB[k], (W + sz[k] - 1) / sz[k], (H + sz[k] - 1) / sz[k], DXGI_FORMAT_R8_UNORM, false)) {
            Log("lamp shadows: the car blocks failed: the car rays everywhere");
            for (int q = 0; q < 3; ++q) FreeRT(g_carB[q]);
            failed = true; return false;
        }
    g_carBW = W; g_carBH = H;
    return true;
}
static int PenMip()   // (the tiles' mip: log2(lamp width / tiles), as PS_LampPenTint)
{
    if (!g_tileW || !g_penW) return 0;
    int m = (int)floorf(log2f((float)g_penW / g_tileW) + 0.5f);
    return m < 0 ? 0 : m > 8 ? 8 : m;
}
static void PenCopy(ID3D11DeviceContext* ctx)
{
    if (!g_penRT.t || (g_frame % 30) != 0) return;
    int k = g_penNext;
    if (g_penFrame[k]) return;   // (its last copy not read yet)
    int tm = PenMip();
    UINT w = g_penW >> tm, h = g_penH >> tm;
    if (!w) w = 1;
    if (!h) h = 1;
    if (!g_penStage[k] || g_penSW[k] != w || g_penSH[k] != h) {
        if (g_penStage[k]) { g_penStage[k]->Release(); g_penStage[k] = 0; }
        D3D11_TEXTURE2D_DESC d = {};
        d.Width = w; d.Height = h; d.MipLevels = 1; d.ArraySize = 1; d.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_STAGING; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_penStage[k]))) { g_penStage[k] = 0; return; }
        g_penSW[k] = w; g_penSH[k] = h;
    }
    ctx->CopySubresourceRegion(g_penStage[k], 0, 0, 0, 0, g_penRT.t, (UINT)tm, 0);
    g_penFrame[k] = g_frame + 1;
    g_penNext = (k + 1) % kPenStages;
}
static void PenRead(ID3D11DeviceContext* ctx)
{
    unsigned best = 0; int bk = -1;
    for (int k = 0; k < kPenStages; ++k) if (g_penFrame[k] && g_frame + 1 - g_penFrame[k] >= 2 && g_penFrame[k] > best) { best = g_penFrame[k]; bk = k; }
    if (bk < 0) return;
    D3D11_MAPPED_SUBRESOURCE m;
    if (ctx->Map(g_penStage[bk], 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m) != S_OK) return;
    int lampT = 0, soft = 0;
    double px = 0, lp = 0, cr = 0, lr = 0;
    for (UINT y = 0; y < g_penSH[bk]; ++y) {
        const unsigned short* r = (const unsigned short*)((const char*)m.pData + y * m.RowPitch);
        for (UINT x = 0; x < g_penSW[bk]; ++x) {
            float a = HalfToFloat(r[x * 4]), b = HalfToFloat(r[x * 4 + 1]), c = HalfToFloat(r[x * 4 + 2]), d = HalfToFloat(r[x * 4 + 3]);
            if (!(b > 0)) continue;
            ++lampT; lp += b;
            if (a > 0) { ++soft; px += a; }
            if (c > 0) cr += c;
            if (d > 0) lr += d;
        }
    }
    g_penCar = lp > 0 ? (float)(cr / lp) : 0.0f; g_penLong = lp > 0 ? (float)(lr / lp) : 0.0f;
    ctx->Unmap(g_penStage[bk], 0);
    for (int k = 0; k < kPenStages; ++k) if (g_penFrame[k] && g_penFrame[k] <= best) g_penFrame[k] = 0;   // (older ones done with too)
    g_penTiles = lampT; g_penSoft = soft; g_penPx = lp > 0 ? (float)(px / lp) : 0.0f;
    if (GetTickCount() - g_penLog >= 2000) {
        g_penLog = GetTickCount();
        Log("lamp penumbra tiles: %d tiles with lamps for the soft pass, %d of them (%.1f %%) with a penumbra; its pixels %.1f %% of those with lamps",
            lampT, soft, lampT ? 100.0 * soft / lampT : 0.0, 100.0 * g_penPx);
        if (g_penSplit) Log("lamp screen rays (B2): a car ray %.1f %%, a long ray %.1f %% of the pixels with lamps", 100.0 * g_penCar, 100.0 * g_penLong);
    }
}
// 2.2.0-dev.125 (LampGlowEvery): the map lamps' glow kept between its frames, with that frame's camera record
static HalfRT g_glowKeep, g_glowCam;
static UINT g_glowKeepW, g_glowKeepH;
static unsigned g_glowKeepFrame;   // (frame + 1 it was made; 0: none)
static bool EnsureGlowKeep(UINT w, UINT h)
{
    if (g_glowKeep.srv && g_glowCam.srv && g_glowKeepW == w && g_glowKeepH == h) return true;
    static bool failed;
    if (failed) return false;
    FreeRT(g_glowKeep);
    if (!g_glowCam.srv && !MakeRT(g_glowCam, 4, 2, DXGI_FORMAT_R32G32B32A32_FLOAT, false)) { Log("glow camera record failed"); failed = true; return false; }
    if (!MakeRT(g_glowKeep, w, h, DXGI_FORMAT_R16G16B16A16_FLOAT, false)) { Log("kept glow target failed: every frame"); failed = true; return false; }
    g_glowKeepW = w; g_glowKeepH = h; g_glowKeepFrame = 0;
    return true;
}
// 2.2.0-dev.125: the lamps' light at full size (PS_LampFull): the sun's target's size
static HalfRT g_lampFull, g_lampFb;   // (2.2.0-dev.192: + the pixels PS_LampFullAll does, R8, t47)
static UINT g_lampFullW, g_lampFullH;
static bool EnsureLampFull(UINT w, UINT h)
{
    if (g_lampFull.srv && g_lampFb.srv && g_lampFullW == w && g_lampFullH == h) return true;
    static bool failed;
    if (failed) return false;
    FreeRT(g_lampFull); FreeRT(g_lampFb);
    if (!MakeRT(g_lampFull, w, h, DXGI_FORMAT_R16G16B16A16_FLOAT, false) || !MakeRT(g_lampFb, w, h, DXGI_FORMAT_R8_UNORM, false)) {
        Log("full-size lamp target failed: the lamps in the sun pass"); FreeRT(g_lampFull); FreeRT(g_lampFb); failed = true; return false; }
    g_lampFullW = w; g_lampFullH = h;
    Log("full-size lamp target %ux%u", w, h);
    return true;
}
static bool EnsureTiles(UINT rtW, UINT rtH)
{
    if (g_tileRT[5].srv && g_tileFor[0] == rtW && g_tileFor[1] == rtH) return true;
    static bool failed;
    if (failed) return false;
    for (int k = 0; k < 6; ++k) FreeRT(g_tileRT[k]);
    FreeRT(g_tileZ);
    for (int k = 0; k < 7; ++k) if (g_tileUav[k]) { g_tileUav[k]->Release(); g_tileUav[k] = 0; }
    UINT tw = (rtW + 31) / 32, th = (rtH + 31) / 32;
    bool uav = Fl11();   // (2.2.0-dev.526: written by CS_Tiles too)
    g_mkBind = uav ? D3D11_BIND_UNORDERED_ACCESS : 0;
    bool made = true;
    for (int k = 0; k < 6 && made; ++k) made = MakeRT(g_tileRT[k], tw, th, DXGI_FORMAT_R32G32B32A32_UINT, false);
    made = made && MakeRT(g_tileZ, tw * 4, th * 4, DXGI_FORMAT_R32G32B32A32_FLOAT, false);
    g_mkBind = 0;
    if (!made) { Log("lamp tiles failed"); failed = true; return false; }
    if (uav) {
        bool ok = true;
        for (int k = 0; k < 7 && ok; ++k) ok = SUCCEEDED(g_dev->CreateUnorderedAccessView(k < 6 ? (ID3D11Resource*)g_tileRT[k].t : (ID3D11Resource*)g_tileZ.t, 0, &g_tileUav[k]));
        if (!ok) { Log("lamp tiles: no UAVs (the compute tiles off)"); for (int k = 0; k < 7; ++k) if (g_tileUav[k]) { g_tileUav[k]->Release(); g_tileUav[k] = 0; } }
    }
    g_tileW = tw; g_tileH = th; g_tileFor[0] = rtW; g_tileFor[1] = rtH;
    Log("lamp tiles %ux%u", tw, th);
    return true;
}

// 2.2.0-dev.127: the sharp hits (R32 x 4: 118 MB at 5120 x 1440) made only when the sharp detail is used (below 100 %:
// it was always made); the share (PS_SSR's wetness for the apply, at 100 %): 2 x RGBA8
static HalfRT g_ssrS[2];
static bool EnsureSsrHit()
{
    if (g_ssrHit.srv && g_ssrHitW == g_ssrW && g_ssrHitH == g_ssrH) return true;
    FreeRT(g_ssrHit);
    if (!g_ssrW || !MakeRT(g_ssrHit, g_ssrW, g_ssrH, DXGI_FORMAT_R32G32B32A32_FLOAT, false)) { g_ssrHitW = 0; return false; }
    g_ssrHitW = g_ssrW; g_ssrHitH = g_ssrH;
    return true;
}
static bool EnsureSsrShare()
{
    if (g_ssrS[1].srv) return true;
    static UINT failW;
    if (failW == g_ssrW || !g_ssrW) return false;
    if (!MakeRT(g_ssrS[0], g_ssrW, g_ssrH, DXGI_FORMAT_R8G8B8A8_UNORM, false) || !MakeRT(g_ssrS[1], g_ssrW, g_ssrH, DXGI_FORMAT_R8G8B8A8_UNORM, false)) {
        FreeRT(g_ssrS[0]); FreeRT(g_ssrS[1]); failW = g_ssrW; Log("reflection share targets failed"); return false;
    }
    Log("reflection share targets %ux%u", g_ssrW, g_ssrH);
    return true;
}
static bool EnsureSsrRT(UINT w, UINT h)
{
    if (g_ssrRT[2].srv && g_ssrAux.srv && g_ssrW == w && g_ssrH == h) return true;
    static UINT failW, failH;   // (1.65: a size that failed is not tried (and logged) again every frame)
    if (failW == w && failH == h) return false;
    for (int k = 0; k < 3; ++k) FreeRT(g_ssrRT[k]);
    FreeRT(g_ssrAux);
    FreeRT(g_ssrHit);
    g_ssrFrame[0] = g_ssrFrame[1] = 0;
    for (int k = 0; k < 3; ++k)
        if (!MakeRT(g_ssrRT[k], w, h, DXGI_FORMAT_R16G16B16A16_FLOAT, false)) { Log("reflection targets failed"); g_ssrW = 0; failW = w; failH = h; return false; }
    if (!MakeRT(g_ssrAux, w, h, DXGI_FORMAT_R16G16_FLOAT, false)) { Log("reflection targets failed"); g_ssrW = 0; failW = w; failH = h; return false; }
    g_ssrW = w; g_ssrH = h;
    FreeRT(g_ssrS[0]); FreeRT(g_ssrS[1]);
    Log("reflection targets %ux%u", w, h);
    return true;
}

// 2.1.0: the checkerboard's narrow targets (half as wide): the rays' 3; formats as theirs
static ID3D11PixelShader* g_psCbFill;
static ID3D11PixelShader* g_psSeason;   // 2.1.0: the season (season.inc)
static volatile LONG g_mbGameN;   // 2.2.0-dev.529: the game's MB shaders seen (mblur.inc)
static unsigned g_mbArmed;        // (frame + 1: ours drew, the alpha due back after the game's draw)
static ID3D11PixelShader *g_psMbVel, *g_psMbTile, *g_psMbNbr, *g_psMbWheelA, *g_psMbWheelB, *g_psMbGather, *g_psMbAlpha;   // 2.2.0-dev.529: our motion blur (mblur.inc)
static ID3D11PixelShader* g_psWetAlb;   // 2.2.0-dev.501: the wet floors' albedo by material (gamewet.inc WetAlbPass)
static ID3D11VertexShader* g_vsLeaf;    // dev.20: the leaves in the air (season.inc)
static ID3D11PixelShader* g_psLeaf;
static HalfRT g_scb[3];
static UINT g_scbW, g_scbH;
static bool EnsureCb(HalfRT* r, int n, const DXGI_FORMAT* f, UINT w, UINT h, UINT& haveW, UINT& haveH, const char* what)
{
    if (r[n - 1].srv && haveW == w && haveH == h) return true;
    for (int k = 0; k < n; ++k) FreeRT(r[k]);
    haveW = haveH = 0;
    for (int k = 0; k < n; ++k)
        if (!MakeRT(r[k], w, h, f[k], false)) { Log("checkerboard targets (%s) failed", what); return false; }
    haveW = w; haveH = h;
    Log("checkerboard targets (%s) %ux%u", what, w, h);
    return true;
}
static bool EnsureSsrCb(UINT w, UINT h)
{
    static const DXGI_FORMAT f[3] = { DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R16G16_FLOAT, DXGI_FORMAT_R32G32B32A32_FLOAT };
    return EnsureCb(g_scb, 3, f, (w + 1) / 2, h, g_scbW, g_scbH, "the reflections' rays");
}

static bool EnsureHalf(UINT w, UINT h)
{
    if (g_hrt[kHalfRT - 1].srv && g_halfW == w && g_halfH == h) return true;
    static bool failed;
    if (failed) return false;
    for (int k = 0; k < kHalfRT; ++k) FreeRT(g_hrt[k]);
    for (int k = 0; k < 2; ++k) FreeRT(g_camRec[k]);
    g_giFrame[0] = g_giFrame[1] = g_camFrame[0] = g_camFrame[1] = g_radFrame = 0;
    for (int k = 0; k < kHalfRT; ++k)
        if (!MakeRT(g_hrt[k], w, h, DXGI_FORMAT_R16G16B16A16_FLOAT, k == 4 || k == 6)) { Log("half-res target %d failed", k); failed = true; return false; }
    for (int k = 0; k < 2; ++k)
        if (!MakeRT(g_camRec[k], 4, 2, DXGI_FORMAT_R32G32B32A32_FLOAT, false)) { Log("camera record failed"); failed = true; return false; }
    g_halfW = w; g_halfH = h;
    Log("half-res targets %ux%u", w, h);
    return true;
}

// ---------------------------------------------------------------- lamps
// The lamp finder (PS_Emit) leaves one candidate per 32x32 tile of the snapshot: world position and
// intensity. Read back a few frames later (never waiting), clustered and kept in a world-space list,
// so lamps keep lighting when they leave the screen. The 32 that matter most near the camera go to the shaders.

struct LampCB { int n[4]; float tgt[2][4], sel[4], ui[4], scr[4], obj[4], zc[16][4], zh[16][4]; int zn[4]; float selD[4], selA[4], misc[4], lsNear[64], misc2[4], misc3[4], dead[32][4], misc4[4];
                float bakeO[4], bakeC[4], bakeM[4], bakeK[16][4], bakeI[64][4], misc5[4]; };   /* (2.2.0-dev.274: misc5 x LampBestHalf) */   /* (2.2.0-dev.268: bakeI: every slot's index in the bake's file, -1 none) */   /* (2.2.0-dev.267, bake.inc: the baked light's table: its corner + cell, the centre + radius it holds, mode / mask / shift / live spheres, the live spheres) */   /* (2.2.0-dev.194: misc4: LampSoftShare, LampSoftDist) */   // (2.2.0-dev.140: dead: the knocked-down lamps' editor dots, misc3.w their count)   // (2.2.0-dev.71: 64 slots, 32-bit again; dev.70: 72; misc2.x = LampCutoff)   // (2.2.0-dev.65: lsNear: every shadow map slot's near plane)   // (2.2.0-dev.15: selD, selA: the selected lamp's aim, cone, shape)   // (2.2.0-dev.62: misc.x = the screen ray of a lamp with a shadow map, m)
struct Lamp { float p[3], c[3]; DWORD seen; int hits, misses; };
static const int kMaxLamps = 256, kStages = 4;
static Lamp g_lamps[kMaxLamps];
static int g_lampCount, g_lampUse;
static int g_lampSimple;   // 2.2.0-dev.79: lamps simplified this frame (LampFullCount)
static int g_lampStatic;   // 2.2.0-dev.80: lamps with static shadows this frame
// 2.2.0-dev.80: the static lamps' shadow history (PS_Lamps' 4th target; read the next frame at t102, with the camera at t103)
static HalfRT g_lsHist[2];
static UINT g_lsHistW, g_lsHistH;
static unsigned g_lsHistFrame;   // (frame + 1 written)
static bool MakeRT(HalfRT& r, UINT w, UINT h, DXGI_FORMAT f, bool mips);
static void FreeRT(HalfRT& r);
static bool LsHistEnsure(UINT w, UINT h)
{
    if (g_lsHist[1].rtv && g_lsHistW == w && g_lsHistH == h) return true;
    static bool failed;
    if (failed || (unsigned long long)w * h * 16 > 64ull << 20) return false;   // (one target under 64 MB: the half-size lamp pass)
    FreeRT(g_lsHist[0]); FreeRT(g_lsHist[1]);
    if (!MakeRT(g_lsHist[0], w, h, DXGI_FORMAT_R32G32B32A32_UINT, false) || !MakeRT(g_lsHist[1], w, h, DXGI_FORMAT_R32G32B32A32_UINT, false)) {
        Log("lamp shadow history: failed (%ux%u)", w, h); failed = true; return false;
    }
    g_lsHistW = w; g_lsHistH = h; g_lsHistFrame = 0;
    Log("lamp shadow history %ux%u", w, h);
    return true;
}
static ID3D11Buffer* g_cbLamp;
static HalfRT g_emit[2];                  // tile candidates: position, intensity
static ID3D11Texture2D* g_stage[kStages][3];   // read-back copies: position, intensity, camera record
static unsigned g_stageFrame[kStages];    // frame + 1 of a pending copy, 0 = free
static int g_stageNext;
static UINT g_tilesW, g_tilesH;
ID3D11Resource* g_sunShadowTex;           // the sun shadow atlas (seen in the sun pass; identity only, not referenced)
static float g_cam[4][4];                 // last camera record read back: A, B, C, position
static float g_aim[4];                    // world point at the screen centre (w = 1 if valid)
static int g_tgtDel = -1, g_tgtAdd = -1;  // lamp editor: map lamp / found lamp in the cross (by direction)
static bool g_camKnown;
static bool g_weOn, g_cbsOn, g_cbsCopy;   // world editor open (per-draw edits live); the game's constant buffers copied (worldedit.inc)
static int g_weDrag;                      // world editor: the handle held

static float Lum3(const float* c) { return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]; }

static bool EnsureEmit()
{
    UINT tw = (g_halfW + 31) / 32, th = (g_halfH + 31) / 32;
    if (g_emit[1].srv && tw == g_tilesW && th == g_tilesH) return true;
    static bool failed;
    if (failed || !tw || !th) return false;
    for (int k = 0; k < 2; ++k) FreeRT(g_emit[k]);
    for (int k = 0; k < kStages; ++k) for (int j = 0; j < 3; ++j) if (g_stage[k][j]) { g_stage[k][j]->Release(); g_stage[k][j] = 0; }
    for (int k = 0; k < 2; ++k)
        if (!MakeRT(g_emit[k], tw, th, DXGI_FORMAT_R32G32B32A32_FLOAT, false)) { failed = true; Log("lamp finder target failed"); return false; }
    D3D11_TEXTURE2D_DESC d = {};
    d.MipLevels = 1; d.ArraySize = 1; d.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_STAGING; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    for (int k = 0; k < kStages; ++k)
        for (int j = 0; j < 3; ++j) {
            d.Width = j < 2 ? tw : 4; d.Height = j < 2 ? th : 2;
            if (FAILED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_stage[k][j]))) { failed = true; Log("lamp read-back failed"); return false; }
        }
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = (sizeof(LampCB) + 15) & ~15;
    bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (!g_cbLamp && FAILED(NlBuf(__FILE__, __LINE__, &bd, 0, &g_cbLamp))) { failed = true; Log("lamp constants failed"); return false; }
    g_tilesW = tw; g_tilesH = th;
    memset(g_stageFrame, 0, sizeof(g_stageFrame));
    Log("lamp finder: %ux%u tiles", tw, th);
    return true;
}

// Where is a world point on the screen of the camera record (u, v = 0..1)? False if behind the camera.
static bool ProjectUV(const float* p, float* uo, float* vo)
{
    float rel[3] = { p[0] - g_cam[3][0], p[1] - g_cam[3][1], p[2] - g_cam[3][2] };
    const float *c0 = g_cam[1], *c1 = g_cam[2];
    float c2[3] = { -rel[0], -rel[1], -rel[2] }, b[3] = { -g_cam[0][0], -g_cam[0][1], -g_cam[0][2] };
    #define CROSS(o, a, b_) { o[0] = a[1] * b_[2] - a[2] * b_[1]; o[1] = a[2] * b_[0] - a[0] * b_[2]; o[2] = a[0] * b_[1] - a[1] * b_[0]; }
    #define DOT(a, b_) (a[0] * b_[0] + a[1] * b_[1] + a[2] * b_[2])
    float c12[3], bc2[3], c1b[3];
    CROSS(c12, c1, c2); CROSS(bc2, b, c2); CROSS(c1b, c1, b);
    float det = DOT(c0, c12);
    if (fabsf(det) < 1e-12f) return false;
    float u = DOT(b, c12) / det, v = DOT(c0, bc2) / det, sc = DOT(c0, c1b) / det;
    #undef CROSS
    #undef DOT
    *uo = u; *vo = v;
    return sc < 0;   // in game the ray scale (depth - w) is negative
}

static bool OnScreen(const float* p)
{
    float u, v;
    return ProjectUV(p, &u, &v) && u > 0.03f && u < 0.97f && v > 0.03f && v < 0.97f;
}

// The view ray through screen point (u, v) of the camera record, normalised.
static void CamRay(float u, float v, float* d)
{
    float l = 0;
    for (int j = 0; j < 3; ++j) { d[j] = -(g_cam[0][j] + g_cam[1][j] * u + g_cam[2][j] * v); l += d[j] * d[j]; }
    l = sqrtf(l) + 1e-9f;
    for (int j = 0; j < 3; ++j) d[j] /= l;
}

// the cars' lights of the last lamp-finder round
struct CarLight { float p[3], c[3]; int tail, age, misses; };
static CarLight g_carLight[64];
static int g_carLightN;
static int MapNearest(const float* p, float maxD);


// 2.1.0 dev.22f: the camera record read back every frame on its own (the CPU's g_cam came only with the lamp finder's
// results: in full day, lamps off, it stood still where the lamps last ran: the trees' map, the swept map and the rain
// map stayed round that place, "no leaves under the trees, none thrown up by the car", the user's debug view: the map's
// edge through a tree). A ring of small staging copies, read 2+ frames later, never waiting
static const int kCamStages = 4;
static ID3D11Texture2D* g_camStage[kCamStages];
static unsigned g_camStageFrame[kCamStages];
static int g_camStageNext;
static void CamStageCopy(ID3D11DeviceContext* ctx, ID3D11Texture2D* rec, unsigned frame)
{
    if (!rec || g_camStageFrame[g_camStageNext]) return;
    ID3D11Texture2D*& t = g_camStage[g_camStageNext];
    if (!t) {
        D3D11_TEXTURE2D_DESC d;
        rec->GetDesc(&d);
        d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0;
        if (FAILED(NlTex2D(__FILE__, __LINE__, &d, 0, &t))) { t = 0; return; }
    }
    ctx->CopyResource(t, rec);
    g_camStageFrame[g_camStageNext] = frame + 1;
    g_camStageNext = (g_camStageNext + 1) % kCamStages;
}
static void CamReadBack(ID3D11DeviceContext* ctx, unsigned frame)
{
    for (int k = 0; k < kCamStages; ++k) {
        int i = (g_camStageNext + k) % kCamStages;   // (oldest first)
        if (!g_camStageFrame[i] || !g_camStage[i] || frame + 1 - g_camStageFrame[i] < 2) continue;
        D3D11_MAPPED_SUBRESOURCE m;
        if (ctx->Map(g_camStage[i], 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m) != S_OK) continue;
        for (int r = 0; r < 4; ++r) memcpy(g_cam[r], (const float*)m.pData + r * 4, 16);
        memcpy(g_aim, (const float*)((const char*)m.pData + m.RowPitch), 16);
        g_camKnown = true;
        ctx->Unmap(g_camStage[i], 0);
        g_camStageFrame[i] = 0;
    }
}

// Read back the oldest pending lamp-finder result if the GPU has finished it (never waits).
static void LampsReadBack(ID3D11DeviceContext* ctx, unsigned frame)
{
    for (int k = 0; k < kStages; ++k) {
        if (!g_stageFrame[k] || frame + 1 - g_stageFrame[k] < 2) continue;
        D3D11_MAPPED_SUBRESOURCE m[3];
        int got = 0;
        for (; got < 3; ++got)
            if (ctx->Map(g_stage[k][got], 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m[got]) != S_OK) break;
        if (got == 3) {
            for (int r = 0; r < 4; ++r) memcpy(g_cam[r], (const float*)m[2].pData + r * 4, 16);
            memcpy(g_aim, (const float*)((const char*)m[2].pData + m[2].RowPitch), 16);
            g_camKnown = true;
            // (1.92: the lamps found on screen are no longer used or learnt into the map (asked by the user: Shift+L once
            // put thousands of them in); the pass stays for the camera record and the aim point)
            g_lampCount = 0;
            g_stageFrame[k] = 0;
        }
        for (int j = 0; j < got; ++j) ctx->Unmap(g_stage[k][j], 0);
    }
}

// ---- lamp map: lamps kept for good (NewLook_lamps.txt), placed by hand or learnt from the found ones
// ---- lamp groups: every map lamp is "custom" (its own colour / power, editable) or belongs to a group with a
// fixed colour and power (NewLook_lamp_presets.txt: name hue saturation power; edit the file, Shift+P reloads).
struct Preset { char name[32]; float hue, sat, power, on, radius, reach, glow;
    // 2.2.0-dev.47: what its lamps share besides the colour (all but their place and aim), set bits GS_*: the cone, the
    // shape, the glow in the air (strength, radius), the cone / halo in the air, the zone channel
    unsigned set; float lCone, lW, lH, lGlow, lGlowR, lBeam, lHalo; int lChan; float lFit;
    float prio, stat; int lBrk; float lSpill;
    int lBlink; float lBOn, lBOff, lBIn, lBOut; };   // (2.2.0-dev.451: its lamps' blinking (not the shift), GS_BLINK; saved " B<lit>:<dark>:<in>:<out>" at the line's end)   // (2.2.0-dev.413: lSpill: its lamps' light outside the cone, %, GS_SPILL)
      // (2.2.0-dev.365: lBrk: its lamps' breakable, GS_BRK)   // (2.2.0-dev.80: stat: static shadows)   // (2.2.0-dev.79: 0 never cut, 1 last .. 5 first)   // (2.2.0-dev.67: lFit: the shadow fitting, GS_FIT)   // (1.39: on, own light radius / reach (0: the Lamps'), glow in the air)
static const int kMaxGroups = 256;   // 2.2.0-dev.339: lamp groups (was 32; the user: too few)
static Preset g_presets[kMaxGroups];
static int g_presetCount;
static char g_presetPath[MAX_PATH];
static const Preset kDefaultPresets[] = {
    { "sodium", 28, 0.80f, 20, 1, 0, 0, 1 }, { "warm_white", 35, 0.40f, 18, 1, 0, 0, 1 }, { "neutral", 40, 0.12f, 18, 1, 0, 0, 1 },
    { "cold_led", 215, 0.22f, 22, 1, 0, 0, 1 }, { "window", 35, 0.45f, 3, 1, 8, 150, 0 }, { "neon_red", 0, 1, 6, 1, 0, 0, 1 },
    { "neon_orange", 22, 1, 6, 1, 0, 0, 1 }, { "neon_green", 125, 1, 6, 1, 0, 0, 1 }, { "neon_cyan", 185, 1, 6, 1, 0, 0, 1 },
    { "neon_blue", 225, 1, 6, 1, 0, 0, 1 }, { "neon_magenta", 300, 1, 6, 1, 0, 0, 1 } };
static bool g_presetReload = true;   // (the menu's group values: taken from the groups again)

static float Lum3(const float* c);
static void Hsv2Rgb(float h, float s, float* rgb)
{
    h = fmodf(h, 360.0f); if (h < 0) h += 360.0f;
    float c = s, x = c * (1 - fabsf(fmodf(h / 60.0f, 2.0f) - 1)), m = 1 - c;
    float r = 0, g = 0, b = 0;
    if (h < 60) { r = c; g = x; } else if (h < 120) { r = x; g = c; } else if (h < 180) { g = c; b = x; }
    else if (h < 240) { g = x; b = c; } else if (h < 300) { r = x; b = c; } else { r = c; b = x; }
    rgb[0] = r + m; rgb[1] = g + m; rgb[2] = b + m;
}

// colour of a hue / saturation at a given power (luminance)
static void ColourOf(float hue, float sat, float power, float* c)
{
    float rgb[3];
    Hsv2Rgb(hue, sat, rgb);
    float l = 0.2126f * rgb[0] + 0.7152f * rgb[1] + 0.0722f * rgb[2] + 1e-6f;
    for (int j = 0; j < 3; ++j) c[j] = rgb[j] / l * power;
}

static void BakeExport();   // 2.2.0-dev.264 (NewLookBake.exe's lamps: with every save of the lamp map or its groups)
static void PresetsSave()
{
    FILE* f = fopen(g_presetPath, "w");
    if (!f) return;
    fprintf(f, "# NewLook lamp groups: name hue(0-360) saturation(0-1) power [on(1/0) radius(m, 0 = the Lamps') reach(m, 0 = the\n"
               "# Lamps') glow(1/0) [shared(bits: 1 cone 2 shape 4 glow 8 cone/halo 16 channel) cone width height glow glowR\n"
               "# glow-cone glow-halo channel]]. The order is the group number in NewLook_lamps.txt (7th number, -1 = custom), so add new\n"
               "# groups at the end. Edited in the menu (LAMP GROUPS) or here (Shift+P reloads).\n");
    for (int i = 0; i < g_presetCount; ++i) {
        const Preset& P = g_presets[i];
        fprintf(f, "%s %.0f %.2f %.2f %.0f %.1f %.0f %.0f", P.name, P.hue, P.sat, P.power, P.on, P.radius, P.reach, P.glow);
        if (P.set || P.prio != 2 || P.stat > 0.5f) fprintf(f, " %u %.1f %.2f %.2f %.2f %.2f %.1f %.1f %d %.2f", P.set, P.lCone, P.lW, P.lH, P.lGlow, P.lGlowR, P.lBeam, P.lHalo, P.lChan, P.lFit);   // (2.2.0-dev.47; dev.67: + fitting)
        bool spl = (P.set & 128u) != 0;   // 2.2.0-dev.413: the light outside the cone after the breakable
        bool brk = (P.set & 64u) != 0 || spl;   // 2.2.0-dev.365: the breakable after them
        if (P.prio != 2 || P.stat > 0.5f || brk) fprintf(f, " %.0f", P.prio);   // (2.2.0-dev.79: the priority)
        if (P.stat > 0.5f || brk) fprintf(f, " %d", P.stat > 0.5f ? 1 : 0);   // (2.2.0-dev.80: static shadows)
        if (brk) fprintf(f, " %d", P.lBrk);
        if (spl) fprintf(f, " %g", P.lSpill);   // (2.2.0-dev.447: fractions of a %)
        if (P.set & 256u) fprintf(f, " B%d:%g:%g:%g:%g", P.lBlink, P.lBOn, P.lBOff, P.lBIn, P.lBOut);   // (2.2.0-dev.451: blinking)
        fprintf(f, "\n");
    }
    fclose(f);
    BakeExport();   // (2.2.0-dev.264)
}
static void PresetsLoad()
{
    g_presetCount = 0;
    FILE* f = fopen(g_presetPath, "r");
    if (f) {
        char line[256];
        while (fgets(line, sizeof(line), f) && g_presetCount < kMaxGroups) {
            Preset P;
            if (line[0] == '#') continue;
            memset(&P, 0, sizeof(P));
            P.on = 1; P.radius = 0; P.reach = 0; P.glow = 1; P.prio = 2; P.stat = 0;
            int got = sscanf(line, "%31s %f %f %f %f %f %f %f %u %f %f %f %f %f %f %f %d %f %f %f %d %f", P.name, &P.hue, &P.sat, &P.power, &P.on, &P.radius, &P.reach, &P.glow,
                             &P.set, &P.lCone, &P.lW, &P.lH, &P.lGlow, &P.lGlowR, &P.lBeam, &P.lHalo, &P.lChan, &P.lFit, &P.prio, &P.stat, &P.lBrk, &P.lSpill);
            if (got < 22) { P.lSpill = 0; P.set &= ~128u; }   // (2.2.0-dev.413)
            P.set &= ~256u;   // 2.2.0-dev.451: blinking, by its tag
            if (const char* bp = strstr(line, " B")) {
                int on = 0; float v[4] = { 0.5f, 0.5f, 0.1f, 0.1f };
                if (sscanf(bp + 2, "%d:%f:%f:%f:%f", &on, &v[0], &v[1], &v[2], &v[3]) >= 3) { P.set |= 256u; P.lBlink = on ? 1 : 0; P.lBOn = v[0]; P.lBOff = v[1]; P.lBIn = v[2]; P.lBOut = v[3]; }
            }
            P.lSpill = P.lSpill < 0 ? 0 : P.lSpill > 100 ? 100 : P.lSpill;
            if (got < 21) { P.lBrk = 0; P.set &= ~64u; }   // (2.2.0-dev.365)
            P.lBrk = P.lBrk < 0 || P.lBrk > 2 ? 0 : P.lBrk;
            if (got < 19) P.prio = 2;   // (2.2.0-dev.79)
            if (got < 20) P.stat = 0;   // (2.2.0-dev.80)
            P.stat = P.stat > 0.5f ? 1.0f : 0.0f;
            P.prio = P.prio < 0 ? 0 : P.prio > 5 ? 5 : floorf(P.prio + 0.5f);
            if (got < 18) { P.lFit = 0; P.set &= ~32u; }   // (2.2.0-dev.67)
            P.lFit = P.lFit < 0.05f ? 0 : P.lFit > 3 ? 3 : P.lFit;
            if (got < 17) { P.set = 0; P.lCone = P.lW = P.lH = P.lGlowR = 0; P.lGlow = P.lBeam = P.lHalo = 1; P.lChan = 0; }   // (2.2.0-dev.47)
            P.lChan = P.lChan < 0 ? 0 : P.lChan > 15 ? 15 : P.lChan;
            if (got >= 4) g_presets[g_presetCount++] = P;
        }
        fclose(f);
    }
    if (!g_presetCount) {   // first run: the defaults, written out for editing
        g_presetCount = sizeof(kDefaultPresets) / sizeof(kDefaultPresets[0]);
        memcpy(g_presets, kDefaultPresets, sizeof(kDefaultPresets));
        for (int q = 0; q < g_presetCount; ++q) g_presets[q].prio = 2;   // (2.2.0-dev.79)
        f = fopen(g_presetPath, "w");
        if (f) {
            fclose(f);
        }
        PresetsSave();
    }
    g_presetReload = true;
    Log("lamp groups: %d", g_presetCount);
}

// c = its own colour (used when custom), group -1 = custom, obj = position of the game object it is tied to
struct MapLamp {
    float p[3], c[3]; int group; float obj[3]; int hasObj;
    int channel;   // light zones: 0 = cut only by zones for all lamps, N = also by the zones of channel N
    // 2.2.0-dev.13: a spot's cone (half angle, deg; 0 = all round), where it points (yaw from +z, pitch; deg), and a shape:
    // a rectangle facing that way (width, height, m; 0 0 = a point): a sign lit evenly along it
    float cone, aimYaw, aimPitch, width, height;
    // 2.2.0-dev.16: its own glow in the air (only when glowSet: else x1 and the Lamps' radius): glow = the strength (x, 0 =
    // none), glowR = how far round the lamp the air glows (m, 0 = the Lamps' light radius)
    int glowSet; float glow, glowR;
    // 2.2.0-dev.44: its own cone and halo in the air (x the LampBeam / LampHalo settings; 1 1 unless glowSet)
    float beam, halo;
    // not saved: the tied prop's instance in the game's memory and what it does (proplink.inc)
    unsigned char* propAddr; int propState, propLoose; float propLocal[3], propFade, propM[16]; DWORD propNext, propFlicker, propFlagAt;   // (2.2.0-dev.145: propFlagAt: when its post was first seen flagged hit)
    // 2.2.0-dev.47: the game's own lamp here (its light volume drawn within 4 m): the frame last seen, how often, and
    // how dark ours is for it being gone (0 lit .. 1 out: knocked down)
    unsigned glSeen, glHits; float glKnock;
    bool glOutLogged;    // (2.2.0-dev.138: its going out logged)
    unsigned glCarHit;   // 2.2.0-dev.110: the frame (+1) the player's car last touched its post (GlCarHitTick)
    unsigned glCarDeep;   // 2.2.0-dev.147: the frame (+1) the car went into its post (its own object, 0.25 m round the car): out until the game draws its lamp again
    unsigned glMiss;      // 2.2.0-dev.345: frames in a row in view, near, the game not drawing its lamp (a tied lamp with its post not found: out at 120)
    int propFlagCar;      // 2.2.0-dev.147: its post got the hit flag with the player's car within 8 m
    unsigned char multi;   // 2.2.0-dev.48: in the lamp editor's selection (Ctrl+click)
    unsigned upFrame;      // 2.2.0-dev.50: the frame it was last sent to the shaders (drawn: it can be picked)
    unsigned char breakable;   // 2.2.0-dev.51 (saved: channel + 256): goes out when the game's lamp there is gone (Ctrl+B)
    unsigned char always;      // 2.2.0-dev.213 (saved: " A1"): lit by day too (Ctrl+E: tunnels, underpasses)
    unsigned char glType;      // the kind of the game's lamp seen there (2 = a road lamp, a spot)
    float glNear;              // 2.2.0-dev.141: the nearest the game's lamp there was seen drawn from (0: never)
    float glFar;               // 2.2.0-dev.53: the furthest the game's lamp there was seen drawn from (it draws small lamps only near)
    int tpl;                   // 2.2.0-dev.54: the post template it came from (-1 none; saved as " T<n>" at the line's end)
    float fit;                 // 2.2.0-dev.65: its own shadow fitting (the maps' near plane, m; 0 = LampShadowFitting; saved as " F<m>")
    unsigned occAt;   // 2.2.0-dev.180: the frame occN was last stepped
    unsigned char occN;   // 2.2.0-dev.179 (LampHiddenYield): frames in a row its light sphere was found hidden behind the scene
    unsigned char probeEmpty; bool orphan; float orphK; DWORD probeAt;   // 2.2.0-dev.167 (LampZones, not saved): looks with nothing there; no post; its darkness for it; the last look counted
    bool probeSeen;   // 2.2.0-dev.264 (LampZones): the game's things seen round it this session (till the camera is 300 m away): never an orphan
    bool baked;       // 2.2.0-dev.267 (LampBaked, not saved): its light is in the bake as it is now (bake.inc BakeMatch): bit 19 of its flags
    int bkIdx;        // 2.2.0-dev.268: its index in the bake's file (-1 none; LampCB bakeI by slot, the far lamps' F[7] - 1)
    signed char prio, stat;    // 2.2.0-dev.87: its own priority (0 never cut .. 5 first) and static shadows (0 / 1); -1 = the group's (saved " P<n>", " S<n>")
    short smp; signed char smpK;   // 2.2.0-dev.409 (lampplace.inc): the sample it came from and its lamp there (-1 none; saved " M<s>:<k>")
    float spill;   // 2.2.0-dev.413: a spot's light outside its cone, % (0 = none .. 100 = as all round; saved " O<n>"; GS_SPILL; dev.447: float, SpillStep's steps)
    float rad;     // 2.2.0-dev.447: its own light radius (m; 0 = its group's / the Lamps'; saved " R<m>"; LampRad)
    // 2.2.0-dev.450: blinking (saved " B<on>:<off>:<in>:<out>:<shift>"): a cycle of fade in, lit (bOn s), fade out, dark
    // (bOff s); bPh shifts it (s: lamps side by side out of step). LampBlink
    unsigned char blink; float bOn, bOff, bIn, bOut, bPh;
};
static void MapLampClear(MapLamp& L) { memset(&L, 0, sizeof(L)); L.group = -1; L.propFade = 1; L.beam = L.halo = 1; L.tpl = -1; L.prio = L.stat = -1; L.smp = -1; L.smpK = -1; }

static void LampColour(const MapLamp& L, float* c)
{
    if (L.group >= 0 && L.group < g_presetCount) ColourOf(g_presets[L.group].hue, g_presets[L.group].sat, g_presets[L.group].power, c);
    else memcpy(c, L.c, 12);
}
static const int kMaxMap = 32768;   // (2.2.0-dev.452: was 8192: the user's map full (lamps by sample in the tunnels))
// 2.2.0-dev.409: lamps by sample (lampplace.inc, Ctrl+M in the lamp editor)
static bool g_bsOpen, g_bsOn, g_bsPick, g_bsKeepGeo;
static int g_bsCur, g_bsMkStage;
static void LpExclude(int s, const float* p);
static void LpWindowDraw(int W, int& y);
static bool Pressed(int vk, bool repeat);
static void TlOpen(bool on);
static void GpOpen(bool on);
static MapLamp g_map[kMaxMap];
static int g_mapCount;
static char g_mapPath[MAX_PATH], g_lampMsg[256];
static bool g_mapDirty;
// (g_frame: up with the lamp targets, 2.2.0-dev.270)

// 2.2.0-dev.47: groups share all but the place and the aim. A lamp put in a group takes what the group has; a change
// to a group's lamp (its cone, shape, glow, cone / halo in the air, zone channel) goes to the group and all its lamps
enum { GS_CONE = 1, GS_SHAPE = 2, GS_GLOW = 4, GS_FX = 8, GS_CHAN = 16, GS_FIT = 32, GS_BRK = 64, GS_SPILL = 128, GS_BLINK = 256, GS_ALL = 511 };   // (2.2.0-dev.451: + blinking)   // (2.2.0-dev.413: + the light outside the cone)   // (2.2.0-dev.365: + breakable)   // (2.2.0-dev.67: + the shadow fitting)
static void GroupFieldsTo(MapLamp& M, const Preset& P, unsigned bits)
{
    bits &= P.set;
    bool wasPlain = M.cone <= 0 && M.width <= 0 && M.height <= 0;
    if (bits & GS_CONE) M.cone = P.lCone;
    if (bits & GS_SHAPE) { M.width = P.lW; M.height = P.lH; }
    if ((bits & (GS_GLOW | GS_FX)) && !M.glowSet) { M.glowSet = 1; M.glow = 1; M.glowR = 0; }
    if (bits & GS_GLOW) { M.glow = P.lGlow; M.glowR = P.lGlowR; }
    if (bits & GS_FX) { M.beam = P.lBeam; M.halo = P.lHalo; }
    if (bits & GS_CHAN) M.channel = P.lChan;
    if (bits & GS_FIT) M.fit = P.lFit;
    if (bits & GS_BRK) M.breakable = (unsigned char)P.lBrk;   // (2.2.0-dev.365)
    if (bits & GS_SPILL) M.spill = P.lSpill;   // (2.2.0-dev.413)
    if (bits & GS_BLINK) { M.blink = (unsigned char)P.lBlink; M.bOn = P.lBOn; M.bOff = P.lBOff; M.bIn = P.lBIn; M.bOut = P.lBOut; }   // (2.2.0-dev.451; the shift: the lamp's own)
    if (wasPlain && M.cone > 0 && M.aimYaw == 0 && M.aimPitch == 0) M.aimPitch = -90;   // (a new spot points down)
}
static void GroupTake(MapLamp& M)
{
    if (M.group >= 0 && M.group < g_presetCount) GroupFieldsTo(M, g_presets[M.group], GS_ALL);
}
// lamp i's values (bits) into its group and every lamp of it; how many other lamps took them
static int GroupPut(int i, unsigned bits)
{
    if (i < 0 || i >= g_mapCount || !bits) return 0;
    const MapLamp& S = g_map[i];
    if (S.group < 0 || S.group >= g_presetCount) return 0;
    Preset& P = g_presets[S.group];
    P.set |= bits;
    if (bits & GS_CONE) P.lCone = S.cone;
    if (bits & GS_SHAPE) { P.lW = S.width; P.lH = S.height; }
    if (bits & GS_GLOW) { P.lGlow = S.glowSet ? S.glow : 1; P.lGlowR = S.glowSet ? S.glowR : 0; }
    if (bits & GS_FX) { P.lBeam = S.beam; P.lHalo = S.halo; }
    if (bits & GS_CHAN) P.lChan = S.channel;
    if (bits & GS_FIT) P.lFit = S.fit;
    if (bits & GS_BRK) P.lBrk = S.breakable;   // (2.2.0-dev.365)
    if (bits & GS_SPILL) P.lSpill = S.spill;   // (2.2.0-dev.413)
    if (bits & GS_BLINK) { P.lBlink = S.blink; P.lBOn = S.bOn; P.lBOff = S.bOff; P.lBIn = S.bIn; P.lBOut = S.bOut; }   // (2.2.0-dev.451)
    int n = 0;
    for (int k = 0; k < g_mapCount; ++k) if (k != i && g_map[k].group == S.group) { GroupFieldsTo(g_map[k], P, bits); ++n; }
    PresetsSave();
    g_mapDirty = true;
    return n;
}
static int GroupSize(int g) { int n = 0; for (int k = 0; k < g_mapCount; ++k) n += g_map[k].group == g; return n; }
// 2.2.0-dev.48: the lamp editor's selection of several lamps (the selected one, g_lampSel, is one of them)
static int MultiCount() { int n = 0; for (int k = 0; k < g_mapCount; ++k) n += g_map[k].multi; return n; }
static void MultiClear() { for (int k = 0; k < g_mapCount; ++k) g_map[k].multi = 0; }
// the change of prop on the selected lamp S (B = it before) onto the other selected lamps; their groups too (unless only)
static int MultiApply(int sel, const MapLamp& B, int prop, bool only)
{
    if (sel < 0 || sel >= g_mapCount) return 0;
    const MapLamp& S = g_map[sel];
    unsigned bits = prop >= 20 && prop <= 24 ? GS_BLINK : prop >= 20 ? 0 : prop == 19 ? GS_SPILL : prop == 17 ? GS_BRK : prop == 18 ? 0 : prop == 4 ? GS_CHAN : prop == 5 ? GS_CONE : prop == 8 || prop == 9 ? GS_SHAPE : prop == 10 || prop == 11 ? GS_GLOW : prop == 14 ? GS_FIT : prop >= 12 ? GS_FX : 0;
    bool done[kMaxGroups] = {};
    if (S.group >= 0 && S.group < kMaxGroups) done[S.group] = true;   // (its own group: done already)
    int n = 0;
    for (int k = 0; k < g_mapCount; ++k) {
        if (!g_map[k].multi || k == sel) continue;
        MapLamp& M = g_map[k];
        bool wasPlain = M.cone <= 0 && M.width <= 0 && M.height <= 0;
        if (prop == 0) { if (S.group < 0 && M.group >= 0) LampColour(M, M.c); M.group = S.group; GroupTake(M); }
        else if (prop >= 1 && prop <= 3) { if (S.group >= 0 || M.group >= 0) continue; memcpy(M.c, S.c, 12); }   // (custom lamps: the same colour)
        else if (prop == 4) M.channel = S.channel;
        else if (prop == 5) M.cone = S.cone;
        else if (prop == 6) M.aimYaw = fmodf(M.aimYaw + (S.aimYaw - B.aimYaw) + 720, 360);
        else if (prop == 7) { M.aimPitch += S.aimPitch - B.aimPitch; M.aimPitch = M.aimPitch < -90 ? -90 : M.aimPitch > 90 ? 90 : M.aimPitch; }
        else if (prop == 8 || prop == 9) { M.width = S.width; M.height = S.height; }
        else if (prop == 10 || prop == 11) { M.glowSet = S.glowSet; M.glow = S.glow; M.glowR = S.glowR; }
        else if (prop == 14) M.fit = S.fit;   // (2.2.0-dev.65)
        else if (prop == 15) M.prio = S.prio;   // (2.2.0-dev.87)
        else if (prop == 16) {}   // (2.2.0-dev.431: the group's light radius: the groups' own)
        else if (prop == 17) M.breakable = S.breakable;   // (2.2.0-dev.365)
        else if (prop == 19) M.spill = S.spill;   // (2.2.0-dev.413)
        else if (prop == 18) {}   // (always on: done by its K/L itself, the groups' or the lamps')
        else if (prop >= 20 && prop <= 25) { M.blink = S.blink; M.bOn = S.bOn; M.bOff = S.bOff; M.bIn = S.bIn; M.bOut = S.bOut; if (prop == 25) M.bPh = S.bPh; }   // (2.2.0-dev.450)
        else if (prop >= 12) { if (!M.glowSet) { M.glowSet = 1; M.glow = 1; M.glowR = 0; } M.beam = S.beam; M.halo = S.halo; }
        if (prop == 5 && wasPlain && M.cone > 0 && M.aimYaw == 0 && M.aimPitch == 0) M.aimPitch = -90;
        ++n;
        if (!only && bits && M.group >= 0 && M.group < kMaxGroups && !done[M.group]) { done[M.group] = true; GroupPut(k, bits); }
    }
    g_mapDirty = true;
    return n;
}

// 2.2.0-dev.447: a lamp's light radius: its own (rad), else its group's, else the Lamps'; the biggest own one (the shadow
// maps' reach, LampReachAll) kept by LampRadMaxCalc (the map loaded, saved, the radius edited)
static float g_lampRadMax;
static float LampRad(const MapLamp& M)
{
    if (M.rad > 0) return M.rad;
    return M.group >= 0 && M.group < g_presetCount && g_presets[M.group].radius > 0 ? g_presets[M.group].radius : g_p[P_LAMP_RADIUS].v;
}
// 2.2.0-dev.450: a blinking lamp's light now (0..1): fade in, lit, fade out, dark; smooth ramps
static float LpGameBlink(const MapLamp& M, float own);   // 2.2.0-dev.480 (lampplace.inc): a sample's lamp lit as the game lights its fitting
static float LampBlinkOwn(const MapLamp& M);
static float LampBlink(const MapLamp& M)
{
    float own = LampBlinkOwn(M);
    return M.smp >= 0 ? LpGameBlink(M, own) : own;   // (2.2.0-dev.480: the game's light; its group's blinking when the game draws none)
}
static float LampBlinkOwn(const MapLamp& M)
{
    if (!M.blink) return 1;
    float a = fmaxf(M.bIn, 0), b = fmaxf(M.bOn, 0), c = fmaxf(M.bOut, 0), d = fmaxf(M.bOff, 0), per = a + b + c + d;
    if (per < 0.02f) return 1;
    static double t0; static unsigned tf = ~0u; static double tNow;
    if (tf != g_frame) { tf = g_frame; tNow = (double)GetTickCount64() * 0.001; if (t0 == 0) t0 = tNow; }
    double t = fmod(tNow - t0 + M.bPh, (double)per);
    float x;
    if (t < a) x = (float)(t / a);
    else if (t < a + b) return 1;
    else if (t < a + b + c) x = 1 - (float)((t - a - b) / c);
    else return 0;
    return x * x * (3 - 2 * x);
}
// the blinking's times in steps (s)
static float BlinkStep(float v, bool up, bool zero)
{
    static const float st[] = { 0, 0.03f, 0.05f, 0.08f, 0.1f, 0.15f, 0.2f, 0.25f, 0.3f, 0.4f, 0.5f, 0.6f, 0.75f, 1, 1.25f, 1.5f, 2, 2.5f, 3, 4, 5, 6, 8, 10, 15, 20, 30, 45, 60 };
    const int n = sizeof(st) / sizeof(st[0]);
    float r = v;
    if (up) { r = st[n - 1]; for (int i = 0; i < n; ++i) if (st[i] > v + 0.001f) { r = st[i]; break; } }
    else { r = 0; for (int i = n - 1; i >= 0; --i) if (st[i] < v - 0.001f) { r = st[i]; break; } }
    if (!zero && r < 0.03f) r = 0.03f;
    return r;
}
static void LampRadMaxCalc() { float m = 0; for (int i = 0; i < g_mapCount; ++i) if (g_map[i].rad > m) m = g_map[i].rad; g_lampRadMax = m; }
// 2.2.0-dev.447: the light outside the cone in steps (the user: 5 % of a strong spot was far too much): fine near 0
static float SpillStep(float v, bool up)
{
    static const float st[] = { 0, 0.2f, 0.5f, 1, 1.5f, 2, 3, 4, 5, 6, 8, 10, 12, 15, 20, 25, 30, 40, 50, 60, 70, 80, 90, 100 };
    const int n = sizeof(st) / sizeof(st[0]);
    if (up) { for (int i = 0; i < n; ++i) if (st[i] > v + 0.01f) return st[i]; return 100; }
    for (int i = n - 1; i >= 0; --i) if (st[i] < v - 0.01f) return st[i];
    return 0;
}
static void MapLoad()
{
    g_mapCount = 0;
    FILE* f = fopen(g_mapPath, "r");
    if (!f) { Log("lamp map: none yet (%s)", g_mapPath); return; }
    char line[256];
    while (fgets(line, sizeof(line), f) && g_mapCount < kMaxMap) {
        MapLamp L;
        if (line[0] == '#') continue;
        MapLampClear(L);
        int got = sscanf(line, "%f %f %f %f %f %f %d %f %f %f %d %f %f %f %f %f %f %f %f %f", &L.p[0], &L.p[1], &L.p[2], &L.c[0], &L.c[1], &L.c[2], &L.group,
                         &L.obj[0], &L.obj[1], &L.obj[2], &L.channel, &L.cone, &L.aimYaw, &L.aimPitch, &L.width, &L.height, &L.glow, &L.glowR, &L.beam, &L.halo);
        if (got < 20) L.beam = L.halo = 1;   // (2.2.0-dev.44)
        L.beam = L.beam < 0 ? 0 : L.beam > 6.3f ? 6.3f : L.beam; L.halo = L.halo < 0 ? 0 : L.halo > 6.3f ? 6.3f : L.halo;
        if (got >= 18) { L.glowSet = 1; L.glow = L.glow < 0 ? 0 : L.glow; L.glowR = L.glowR < 0 ? 0 : L.glowR; }   // (2.2.0-dev.16)
        else L.glow = L.glowR = 0;
        if (got < 16) L.cone = L.aimYaw = L.aimPitch = L.width = L.height = 0;   // (2.2.0-dev.13: the spot and shape)
        if (got >= 10 && (L.obj[0] != 0 || L.obj[1] != 0 || L.obj[2] != 0)) L.hasObj = 1;
        if (got < 10) L.obj[0] = L.obj[1] = L.obj[2] = 0;
        if (got >= 11) { L.breakable = L.channel >= 512 ? 2 : L.channel >= 256 ? 1 : 0; L.channel &= 255; L.channel = L.channel < 0 ? 0 : L.channel > 15 ? 15 : L.channel; }   // (2.2.0-dev.51: + 256 breakable)
        if (const char* tp = strstr(line, " T")) { int v = atoi(tp + 2); L.tpl = v >= 0 && v < 64 ? v : -1; }   // (2.2.0-dev.149: 64)   // (2.2.0-dev.54)
        if (const char* fp = strstr(line, " F")) { float v = (float)atof(fp + 2); L.fit = v < 0.05f ? 0 : v > 3 ? 3 : v; }   // (2.2.0-dev.65)
        if (const char* pp = strstr(line, " P")) { int v = atoi(pp + 2); L.prio = (signed char)(v < 0 ? -1 : v > 5 ? 5 : v); }   // (2.2.0-dev.87)
        if (const char* sp = strstr(line, " S")) { int v = atoi(sp + 2); L.stat = (signed char)(v < 0 ? -1 : v > 0 ? 1 : 0); }
        if (const char* ap = strstr(line, " A")) L.always = atoi(ap + 2) > 0 ? 1 : 0;   // (2.2.0-dev.213)
        if (const char* mp = strstr(line, " M")) { int a = -1, b = -1; if (sscanf(mp + 2, "%d:%d", &a, &b) == 2 && a >= 0 && a < 4096 && b >= 0 && b < 16) { L.smp = (short)a; L.smpK = (signed char)b; } }   // (2.2.0-dev.409)
        if (const char* op = strstr(line, " O")) { float v = (float)atof(op + 2); L.spill = v < 0 ? 0 : v > 100 ? 100 : v; }   // (2.2.0-dev.413; dev.447: fractions)
        if (const char* bp = strstr(line, " B")) {   // (2.2.0-dev.450: blinking)
            float v[5] = { 0.5f, 0.5f, 0.1f, 0.1f, 0 };
            if (sscanf(bp + 2, "%f:%f:%f:%f:%f", &v[0], &v[1], &v[2], &v[3], &v[4]) >= 2) { L.blink = 1; L.bOn = v[0]; L.bOff = v[1]; L.bIn = v[2]; L.bOut = v[3]; L.bPh = v[4]; }
        }
        if (const char* rp = strstr(line, " R")) { float v = (float)atof(rp + 2); L.rad = v < 1 ? 0 : v > 150 ? 150 : v; }   // (2.2.0-dev.447: its own light radius)
        if (got >= 6) g_map[g_mapCount++] = L;
    }
    fclose(f);
    Log("lamp map: %d lamps loaded", g_mapCount);
    LampRadMaxCalc();   // (2.2.0-dev.447)
}

// 2.2.0-dev.489: the lamp map's text from an array (g_map, or a copy written by MapSaveAsync's thread)
static bool MapWriteFile(const char* path, const MapLamp* g_map, int g_mapCount)
{
    FILE* f = fopen(path, "w");
    if (!f) { Log("lamp map: cannot write %s", path); return false; }
    fprintf(f, "# NewLook lamp map: x y z (world, m)  r g b (own colour x power)  group (-1 = custom, else a line of\n"
               "# NewLook_lamp_presets.txt counting from 0)  [object x y z (0 0 0 = none)  zone channel  [cone (half angle, deg;\n"
               "# 0 = all round)  aim yaw  aim pitch (deg)  width  height (m: a rectangle facing the aim; 0 0 = a point)\n"
               "# [glow in the air (x)  glow radius (m, 0 = the Lamps' light radius)  [its cone  its halo in the air (x)]]]].\n"
               "# Edit freely; lines starting with # are ignored.\n");
    for (int i = 0; i < g_mapCount; ++i)
    {
        const MapLamp& M = g_map[i];
        bool shaped = M.cone > 0 || M.width > 0 || M.height > 0;
        if (M.hasObj || M.channel || shaped || M.glowSet || M.breakable || M.tpl >= 0 || M.fit > 0 || M.always || M.smp >= 0 || M.spill > 0 || M.rad > 0 || M.blink) {
            fprintf(f, "%.3f %.3f %.3f %.4f %.4f %.4f %d %.4f %.4f %.4f %d", M.p[0], M.p[1], M.p[2], M.c[0],
                    M.c[1], M.c[2], M.group, M.hasObj ? M.obj[0] : 0, M.hasObj ? M.obj[1] : 0,
                    M.hasObj ? M.obj[2] : 0, M.channel + (M.breakable == 2 ? 512 : M.breakable ? 256 : 0));
            if (shaped || M.glowSet) fprintf(f, " %.1f %.1f %.1f %.2f %.2f", M.cone, M.aimYaw, M.aimPitch, M.width, M.height);
            if (M.glowSet) fprintf(f, " %.2f %.2f %.1f %.1f", M.glow, M.glowR, M.beam, M.halo);   // (2.2.0-dev.44: + cone, halo)
            if (M.tpl >= 0) fprintf(f, " T%d", M.tpl);   // (2.2.0-dev.54: its template)
            if (M.fit > 0) fprintf(f, " F%.2f", M.fit);   // (2.2.0-dev.65: its own shadow fitting)
            if (M.prio >= 0) fprintf(f, " P%d", M.prio);   // (2.2.0-dev.87: its own priority, static shadows)
            if (M.stat >= 0) fprintf(f, " S%d", M.stat);
            if (M.always) fprintf(f, " A1");   // (2.2.0-dev.213: always on)
            if (M.smp >= 0) fprintf(f, " M%d:%d", M.smp, M.smpK);   // (2.2.0-dev.409: its sample)
            if (M.spill > 0) fprintf(f, " O%g", M.spill);   // (2.2.0-dev.413: its light outside the cone, %; dev.447: fractions)
            if (M.rad > 0) fprintf(f, " R%g", M.rad);   // (2.2.0-dev.447: its own light radius)
            if (M.blink) fprintf(f, " B%g:%g:%g:%g:%g", M.bOn, M.bOff, M.bIn, M.bOut, M.bPh);   // (2.2.0-dev.450: blinking)
            fprintf(f, "\n");
        }
        else
            fprintf(f, "%.3f %.3f %.3f %.4f %.4f %.4f %d\n", g_map[i].p[0], g_map[i].p[1], g_map[i].p[2], g_map[i].c[0], g_map[i].c[1],
                    g_map[i].c[2], g_map[i].group);
    }
    fclose(f);
    return true;
}
static void MapSaveWait();   // 2.2.0-dev.489 (below BakeExport)
static void MapSave()
{
    MapSaveWait();   // (a save in the background finished first: one writer)
    LampRadMaxCalc();   // (2.2.0-dev.447)
    if (!MapWriteFile(g_mapPath, g_map, g_mapCount)) return;
    g_mapDirty = false;
    Log("lamp map: %d lamps saved", g_mapCount);
    BakeExport();   // (2.2.0-dev.264)
}
static void MapSaveAsync();   // 2.2.0-dev.489 (below BakeExport): the periodic saves off the drawing thread

static float Dist2(const float* a, const float* b)
{
    float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return dx * dx + dy * dy + dz * dz;
}

static int MapNearest(const float* p, float maxD)
{
    int best = -1;
    float bd = maxD * maxD;
    for (int i = 0; i < g_mapCount; ++i) { float d = Dist2(g_map[i].p, p); if (d < bd) { bd = d; best = i; } }
    return best;
}
// 1.65: the map lamps by 4 m cells, made again at every upload: "a map lamp within 2.5 m?" for every found lamp, twice a
// frame, was a scan of the whole map (4000 lamps: ~800k distances a frame). For radii up to 4 m.
static const int kMapGrid = 4096;
static int g_mapGridHead[kMapGrid], g_mapGridNext[kMaxMap];
static unsigned MapCell(int x, int y, int z) { return ((unsigned)x * 73856093u ^ (unsigned)y * 19349663u ^ (unsigned)z * 83492791u) & (kMapGrid - 1); }
// 2.2.0-dev.224: built yet, and for how many lamps: dev.223 asked it (the beams by place) during the load, before its
// first build: the heads all 0, lamp 0's next 0: an endless loop (the game hung at the load, the user)
static int g_mapGridN = -1;
// 2.2.0-dev.338: the tied lamps by their post's place (obj) in 4 m cells, made with the lamps' grid: GlNote's "the other
// lamps on this post" walked the whole map for each of the game's ~170 lamp draws a frame (~1 M tests: GameLightSkip ~1 ms)
static int g_postGridHead[kMapGrid], g_postGridNext[kMaxMap];
static void MapGridBuild()
{
    g_mapGridN = g_mapCount;
    memset(g_mapGridHead, 0xff, sizeof(g_mapGridHead));
    memset(g_postGridHead, 0xff, sizeof(g_postGridHead));
    for (int i = 0; i < g_mapCount; ++i) {
        unsigned c = MapCell((int)floorf(g_map[i].p[0] * 0.25f), (int)floorf(g_map[i].p[1] * 0.25f), (int)floorf(g_map[i].p[2] * 0.25f));
        g_mapGridNext[i] = g_mapGridHead[c];
        g_mapGridHead[c] = i;
        g_postGridNext[i] = -1;
        if (!g_map[i].hasObj) continue;
        unsigned o = MapCell((int)floorf(g_map[i].obj[0] * 0.25f), (int)floorf(g_map[i].obj[1] * 0.25f), (int)floorf(g_map[i].obj[2] * 0.25f));
        g_postGridNext[i] = g_postGridHead[o];
        g_postGridHead[o] = i;
    }
}
static int MapNearestGrid(const float* p, float maxD)
{
    int best = -1;
    if (g_mapGridN < 0) return -1;   // (dev.224: not built yet)
    float bd = maxD * maxD;
    int cx = (int)floorf(p[0] * 0.25f), cy = (int)floorf(p[1] * 0.25f), cz = (int)floorf(p[2] * 0.25f);
    for (int dx = -1; dx <= 1; ++dx) for (int dy = -1; dy <= 1; ++dy) for (int dz = -1; dz <= 1; ++dz)
        for (int i = g_mapGridHead[MapCell(cx + dx, cy + dy, cz + dz)], guard = 0; i >= 0 && i < g_mapGridN && guard < 4096; i = g_mapGridNext[i], ++guard) {
            float d = Dist2(g_map[i].p, p);
            if (d < bd || (d == bd && best >= 0 && i < best)) { bd = d; best = i; }   // (ties: the lowest index, as the scan)
        }
    return best;
}

// 2.2.0-dev.438: a found lamp (g_lamps) is a map lamp's (within 2.5 m: w 0; 2 m: w 1): asked twice a frame for each of up
// to 256 (the CPU profile: MapNearestGrid 1.8 % of the drawing thread); the answer kept 8 frames (the map's grid redone:
// asked again)
static unsigned g_lampInMapF[256][2]; static int g_lampInMapG[256][2]; static bool g_lampInMapR[256][2]; static float g_lampInMapP[256][2][3];
static bool LampInMap(int li, const float* p, int w)
{
    if (li < 0 || li >= 256) return MapNearestGrid(p, w ? 2.0f : 2.5f) >= 0;
    if (g_lampInMapF[li][w] && g_frame + 1 - g_lampInMapF[li][w] < 8 && g_lampInMapG[li][w] == g_mapGridN && Dist2(g_lampInMapP[li][w], p) < 0.04f) return g_lampInMapR[li][w];   // (the same lamp: within 20 cm)
    bool r = MapNearestGrid(p, w ? 2.0f : 2.5f) >= 0;
    g_lampInMapF[li][w] = g_frame + 1; g_lampInMapG[li][w] = g_mapGridN; g_lampInMapR[li][w] = r; for (int j = 0; j < 3; ++j) g_lampInMapP[li][w][j] = p[j];
    return r;
}
static void SelLoad();
static int g_lampSel = -1, g_dragAxis;
static float g_dragShape0[5];   // (2.2.0-dev.47: the cone and shape as a handle drag started; dev.48: + the aim)

// ---- light zones: boxes around tunnels, garages, underpasses. Light from outside a zone does not get in and light
// from inside does not get out (soft 1 m edge). NewLook_zones.txt: centre x y z, half sizes x y z, turn (degrees).
// soft: width of the edge where the light fades (m); channel: 0 = cuts every lamp, N = only the lamps of channel N
struct Zone { float c[3], h[3], yaw, soft; int channel; };
static Zone g_zone[512];
static int g_zoneCount, g_zoneSel = -1, g_zoneProp;
static char g_zonePath[MAX_PATH];
static bool g_zoneDirty;
static int g_zoneUp[16], g_zoneUpN;   // the zones in the shaders' constants this frame

static void ZoneSave()
{
    FILE* f = fopen(g_zonePath, "w");
    if (!f) return;
    fprintf(f, "# NewLook light zones: centre x y z, half size x y z (m), turn about the vertical (degrees), soft edge (m),\n"
               "# channel (0 = cuts every lamp, N = only the lamps of channel N)\n");
    for (int i = 0; i < g_zoneCount; ++i)
        fprintf(f, "%.3f %.3f %.3f %.3f %.3f %.3f %.2f %.2f %d\n", g_zone[i].c[0], g_zone[i].c[1], g_zone[i].c[2], g_zone[i].h[0], g_zone[i].h[1],
                g_zone[i].h[2], g_zone[i].yaw, g_zone[i].soft, g_zone[i].channel);
    fclose(f);
    g_zoneDirty = false;
}

static void ZoneLoad()
{
    g_zoneCount = 0;
    FILE* f = fopen(g_zonePath, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f) && g_zoneCount < 512) {
        Zone z;
        z.soft = 1;
        z.channel = 0;
        if (line[0] != '#' && sscanf(line, "%f %f %f %f %f %f %f %f %d", &z.c[0], &z.c[1], &z.c[2], &z.h[0], &z.h[1], &z.h[2], &z.yaw, &z.soft,
                                     &z.channel) >= 7)
            g_zone[g_zoneCount++] = z;
    }
    fclose(f);
    Log("light zones: %d", g_zoneCount);
}

static bool ZoneInside(const Zone& z, const float* p)
{
    float d[3] = { p[0] - z.c[0], p[1] - z.c[1], p[2] - z.c[2] };
    float a = z.yaw * 0.0174533f, sn = sinf(a), cs = cosf(a);
    float lx = d[0] * cs - d[2] * sn, lz = d[0] * sn + d[2] * cs;
    return fabsf(lx) <= z.h[0] && fabsf(d[1]) <= z.h[1] && fabsf(lz) <= z.h[2];
}

// ---- undo / redo for the lamp editor: the whole lamp map and zones before every edit (24 steps)
struct UndoSnap { MapLamp* lamps; int lampN; Zone* zones; int zoneN; char what[48]; };
static UndoSnap g_undo[24], g_redo[24];
static int g_undoN, g_redoN;
static DWORD g_undoLast;
static char g_undoLastWhat[48];
static void MapSave();
static void ZoneSave();
static void SnapFree(UndoSnap& u) { free(u.lamps); free(u.zones); memset(&u, 0, sizeof(u)); }
static void SnapTake(UndoSnap& u, const char* what);
static void SnapPut(UndoSnap& u);

// before an edit; edits of the same kind within 0.7 s (holding K/L) make one step
static void UndoPush(const char* what)
{
    DWORD now = GetTickCount();
    if (!strcmp(what, g_undoLastWhat) && now - g_undoLast < 700) { g_undoLast = now; return; }
    g_undoLast = now;
    strncpy(g_undoLastWhat, what, 47);
    if (g_undoN == 24) { SnapFree(g_undo[0]); memmove(g_undo, g_undo + 1, 23 * sizeof(UndoSnap)); --g_undoN; }
    // 2.2.0-dev.452: at most ~48 MB of undo (each step is the whole map: 8k+ lamps x 24 steps was 60 MB+ of the game's
    // 32-bit address space); the oldest steps dropped first, at least 4 kept
    while (g_undoN > 4 && (size_t)(g_undoN + 1) * (g_mapCount + 1) * sizeof(MapLamp) > (size_t)48 << 20) { SnapFree(g_undo[0]); memmove(g_undo, g_undo + 1, (g_undoN - 1) * sizeof(UndoSnap)); --g_undoN; }
    SnapTake(g_undo[g_undoN++], what);
    for (int i = 0; i < g_redoN; ++i) SnapFree(g_redo[i]);
    g_redoN = 0;
}

static const char* kZoneProps[] = { "width (half), m", "height (half), m", "length (half), m", "turn, degrees", "soft edge, m", "cuts lamps of channel" };

static void SnapTake(UndoSnap& u, const char* what)
{
    memset(&u, 0, sizeof(u));
    u.lamps = (MapLamp*)malloc((g_mapCount + 1) * sizeof(MapLamp));
    u.zones = (Zone*)malloc((g_zoneCount + 1) * sizeof(Zone));
    if (u.lamps) memcpy(u.lamps, g_map, g_mapCount * sizeof(MapLamp));
    if (u.zones) memcpy(u.zones, g_zone, g_zoneCount * sizeof(Zone));
    u.lampN = g_mapCount; u.zoneN = g_zoneCount;
    strncpy(u.what, what, 47);
}

static void SnapPut(UndoSnap& u)
{
    if (!u.lamps || !u.zones) return;
    memcpy(g_map, u.lamps, u.lampN * sizeof(MapLamp));
    memcpy(g_zone, u.zones, u.zoneN * sizeof(Zone));
    g_mapCount = u.lampN; g_zoneCount = u.zoneN;
    // propState 1 / 0 = PS_SEARCH / PS_NONE (declared below)
    for (int i = 0; i < g_mapCount; ++i) { g_map[i].propAddr = 0; g_map[i].propState = g_map[i].hasObj ? 1 : 0; g_map[i].propNext = 0; }
    g_lampSel = g_zoneSel = -1;
    g_dragAxis = 0;
    for (int i = 0; i < g_mapCount; ++i) g_map[i].multi = 0;   // (2.2.0-dev.48)
    MapSave();
    ZoneSave();
}

static void UndoStep(bool redo)
{
    UndoSnap* from = redo ? g_redo : g_undo;
    UndoSnap* to = redo ? g_undo : g_redo;
    int& nf = redo ? g_redoN : g_undoN;
    int& nt = redo ? g_undoN : g_redoN;
    if (!nf) { strcpy(g_lampMsg, redo ? "nothing to redo" : "nothing to undo"); return; }
    UndoSnap& u = from[--nf];
    if (nt == 24) { SnapFree(to[0]); memmove(to, to + 1, 23 * sizeof(UndoSnap)); --nt; }
    SnapTake(to[nt++], u.what);   // the current state, for the other way
    SnapPut(u);
    sprintf(g_lampMsg, "%s: %s  (%d more)", redo ? "redone" : "undone", u.what, nf);
    SnapFree(u);
    g_undoLastWhat[0] = 0;
}

static bool g_obConnect;          // lamp editor: the next click picks a game object (Shift+N; was Shift+O)
static bool PropRequest(const float* T, bool isNear);
static void PropTick();
static float PropLight(MapLamp& L, float* pos);
enum { PS_NONE, PS_SEARCH, PS_LIT, PS_KNOCKED, PS_GONE };   // a tied lamp's prop: GONE = was hit, its instance is gone
static float g_obT[3];            // the picked object's world position (object tools)
static float g_obM[16];           // its axes (rows) and position from its draw's constants
static bool g_obHaveT;
static void ObPickRequest();

// Shift+J: the map lamp nearest to the aim point (within 4 m) goes away
static void MapDeleteAtAim()
{
    UndoPush("delete lamp");
    int k = g_lampSel >= 0 && g_lampSel < g_mapCount ? g_lampSel : g_tgtDel >= 0 && g_tgtDel < g_mapCount ? g_tgtDel : -1;
    if (k < 0) { strcpy(g_lampMsg, "delete: no map lamp in the cross (red ring)"); return; }
    if (g_map[k].smp >= 0) LpExclude(g_map[k].smp, g_map[k].p);   // 2.2.0-dev.409: a sample's lamp: that place left out (not put again)
    g_map[k] = g_map[--g_mapCount];
    g_tgtDel = -1;
    g_lampSel = -1;
    MapSave();
    sprintf(g_lampMsg, "deleted a lamp, %d left", g_mapCount);
    Log("lamp map: %s", g_lampMsg);
}


static UINT g_rtW, g_rtH, g_bbW, g_bbH;
// 2.2.0-dev.155: NFS13Fix's DLSS / FSR: the game draws its scene smaller than the screen (3413x960 for 5120x1440 at
// "quality"); that was taken for a reflection's or a small view: our passes left the scene alone. The scene's size is
// now the biggest G-buffer (3+ targets and depth, the screen's shape) of the last frame that had one (NFS13Fix only)
static UINT g_scnW, g_scnH, g_scnFrameW, g_scnFrameH;
static UINT MainW() { return g_scnW && g_scnW < g_bbW ? g_scnW : g_bbW; }
static UINT MainH() { return g_scnW && g_scnW < g_bbW ? g_scnH : g_bbH; }   // (2.2.0-dev.164)
// ---- lamp editor (view 24): click a map lamp to select it, drag one of its three arrows to move it
// along that axis (like Blender), I/O/K/L change its colour and power while it is selected.
static int g_hoverAxis, g_lampProp;
static float g_dragP0[3], g_dragS0, g_mouseU = 0.5f, g_mouseV = 0.5f;
static bool g_lmbDown;
static HWND g_hwnd;
static float g_ptrX, g_ptrY;   // pointer in client pixels while dragging
static float g_clientW, g_clientH;

// DroneCam's free camera asks this: while 1 the mouse belongs to the lamp editor (no camera turning).
extern "C" __declspec(dllexport) int __cdecl NewLook_MouseCaptured() { return g_dragAxis != 0 || g_weDrag != 0; }
extern "C" __declspec(dllexport) int __cdecl NFSLight_MouseCaptured() { return g_dragAxis != 0 || g_weDrag != 0; }   // (the name before 1.64: older DroneCam)
static float g_selHue, g_selSat, g_selPow;
static int g_selPreset = -1;   // group of the selected lamp, -1 = custom
static const char* kLampProps[] = { "group", "hue", "saturation", "power", "zone channel", "cone, deg", "aim: turn", "aim: tilt", "width, m", "height, m", "glow in air", "glow radius", "glow: cone", "glow: halo", "fitting, m", "priority", "light radius, m", "breakable", "always on", "outside cone, %",
                                   "blinking", "lit, s", "dark, s", "fade in, s", "fade out, s", "shift, s" };   // (2.2.0-dev.450: 20..25)
static const int kLampPropN = 26;   // (2.2.0-dev.450: + blinking 20..25)   // (2.2.0-dev.413: + the light outside the cone)   // (2.2.0-dev.365: + breakable, always on: in the window, not only Ctrl+B / Ctrl+E)   // (2.2.0-dev.87: + priority, static shadows)   // (2.2.0-dev.65: + its own shadow fitting)
// 2.2.0-dev.48: the order they are shown in (and I/O go through): group | colour | shape | aim | glow in the air | zone
static const int kLampOrder[kLampPropN] = { 0, 17, 18, 1, 2, 3, 16, 5, 19, 8, 9, 6, 7, 10, 11, 12, 13, 14, 15, 4, 20, 21, 22, 23, 24, 25 };   // (2.2.0-dev.431: 16 the group's light radius under the power; static shadows out of the window)   // (2.2.0-dev.365: 17 18 under the group)
static int LampPropStep(int prop, int d)
{
    int p = 0;
    for (int k = 0; k < kLampPropN; ++k) if (kLampOrder[k] == prop) p = k;
    return kLampOrder[(p + d + kLampPropN) % kLampPropN];
}   // (2.2.0-dev.44: + its cone and halo in the air)   // (2.2.0-dev.16: + its own glow in the air)
//   // (2.2.0-dev.13: + the cone, the aim, the shape)

static float GizmoLen(const float* p) { return sqrtf(Dist2(p, g_cam[3])) * 0.12f + 0.05f; }

// what the arrows move: the selected zone's centre or the selected lamp
static float* SelPos()
{
    if (g_zoneSel >= 0 && g_zoneSel < g_zoneCount) return g_zone[g_zoneSel].c;
    if (g_lampSel >= 0 && g_lampSel < g_mapCount) return g_map[g_lampSel].p;
    return 0;
}

// Shift+B: a zone at the aim point, turned like the camera, 10 x 8 x 30 m
static void ZoneAddAtAim()
{
    UndoPush("add zone");
    if (!g_camKnown || g_zoneCount >= 512) return;
    float d[3];
    CamRay(0.5f, 0.5f, d);
    Zone z;
    // at the surface under the cross if that is near; else 15 m ahead (the cross may be on the sky)
    if (g_aim[3] > 0.5f && Dist2(g_aim, g_cam[3]) < 60.0f * 60.0f) { z.c[0] = g_aim[0]; z.c[1] = g_aim[1] + 3; z.c[2] = g_aim[2]; }
    else for (int j = 0; j < 3; ++j) z.c[j] = g_cam[3][j] + d[j] * 15;
    z.h[0] = 5; z.h[1] = 4; z.h[2] = 15;
    z.soft = 2;
    z.channel = 0;
    z.yaw = atan2f(d[0], d[2]) * 57.29578f;
    g_zone[g_zoneCount++] = z;
    g_zoneSel = g_zoneCount - 1;
    g_lampSel = -1;
    ZoneSave();
    sprintf(g_lampMsg, "zone %d added: arrows move, side squares stretch, the ring turns it, [I/O] [K/L] values, [Del] delete", g_zoneCount);
}

static void SelLoad()
{
    if (g_lampSel < 0) return;
    g_selPreset = g_map[g_lampSel].group;
    float own[3];
    LampColour(g_map[g_lampSel], own);   // a group lamp shows its group's values
    const float* c = own;
    g_selPow = Lum3(c);
    float mx = c[0] > c[1] ? c[0] : c[1]; if (c[2] > mx) mx = c[2];
    float mn = c[0] < c[1] ? c[0] : c[1]; if (c[2] < mn) mn = c[2];
    g_selSat = mx > 0 ? (mx - mn) / mx : 0;
    float d = mx - mn, h = 0;
    if (d > 1e-6f) {
        if (mx == c[0]) h = 60 * fmodf((c[1] - c[2]) / d, 6.0f);
        else if (mx == c[1]) h = 60 * ((c[2] - c[0]) / d + 2);
        else h = 60 * ((c[0] - c[1]) / d + 4);
    }
    g_selHue = h < 0 ? h + 360 : h;
}

static void SelApply()
{
    if (g_lampSel < 0 || g_map[g_lampSel].group >= 0) return;   // only custom lamps have their own colour
    ColourOf(g_selHue, g_selSat, g_selPow, g_map[g_lampSel].c);
    g_mapDirty = true;
}

// where along an axis line (through p0, direction e) the mouse ray passes closest
static float AxisParam(const float* p0, const float* e, const float* d)
{
    float w[3] = { g_cam[3][0] - p0[0], g_cam[3][1] - p0[1], g_cam[3][2] - p0[2] };
    float b = d[0] * e[0] + d[1] * e[1] + d[2] * e[2];
    float we = w[0] * e[0] + w[1] * e[1] + w[2] * e[2], wd = w[0] * d[0] + w[1] * d[1] + w[2] * d[2];
    float den = 1 - b * b;
    return den > 1e-4f ? (we - b * wd) / den : 0;
}

// 2.2.0-dev.15: the selected lamp's spot / shape in the editor: its aim, the rectangle's axes (as NewLook.hlsl's
// LampNear), the cone's drawn length; the handles: 11 the cone's rim (its angle), 12 the aim (the circle's centre, or
// the arrow's tip without a cone), 13 / 14 the rectangle's side / top (its width / height)
#ifndef DOT3
#define DOT3(a, b) ((a)[0] * (b)[0] + (a)[1] * (b)[1] + (a)[2] * (b)[2])
#endif
static void LampAimAxes(const MapLamp& M, float* dir, float* U, float* V)
{
    float y = M.aimYaw * 0.0174533f, p = (M.aimPitch < -89.9f ? -89.9f : M.aimPitch > 89.9f ? 89.9f : M.aimPitch) * 0.0174533f;   // (2.2.0-dev.21: off +-90: the turn kept)
    dir[0] = sinf(y) * cosf(p); dir[1] = sinf(p); dir[2] = cosf(y) * cosf(p);
    U[0] = cosf(y); U[1] = 0; U[2] = -sinf(y);   // cross(up, dir), normalized: from the turn alone (2.2.0-dev.21)
    V[0] = dir[1] * U[2] - dir[2] * U[1]; V[1] = dir[2] * U[0] - dir[0] * U[2]; V[2] = dir[0] * U[1] - dir[1] * U[0];
}
static float LampConeLen(const MapLamp& M)   // 2.2.0-dev.50: at most the lamp's light reach (2..12 m): from far away it covered half the city
{
    float r = LampRad(M);   // (2.2.0-dev.447: its own too)
    r = r < 2 ? 2 : r > 12 ? 12 : r;
    float g = GizmoLen(M.p) * 3;
    return g < r ? g : r;
}
static bool LampShaped(const MapLamp& M) { return M.cone > 0 || M.width > 0 || M.height > 0; }
static void LampHandle(const MapLamp& M, int h, float* out)
{
    float dir[3], U[3], V[3], L = LampConeLen(M);
    LampAimAxes(M, dir, U, V);
    float r = M.cone > 0 ? L * tanf(M.cone * 0.0174533f) : 0;
    for (int j = 0; j < 3; ++j) {
        if (h == 11) out[j] = M.p[j] + dir[j] * L + U[j] * r;
        else if (h == 12) out[j] = M.p[j] + dir[j] * (M.cone > 0 ? L : L * 0.5f);
        else if (h == 13) out[j] = M.p[j] + U[j] * M.width * 0.5f;
        else out[j] = M.p[j] + V[j] * M.height * 0.5f;
    }
}
static int LampHandleCount(const MapLamp& M, int* hs)
{
    int n = 0;
    if (M.cone > 0) hs[n++] = 11;
    if (LampShaped(M)) hs[n++] = 12;
    if (M.width > 0 || M.height > 0) { hs[n++] = 13; hs[n++] = 14; }
    return n;
}
static float g_dragDist0;   // the aim handle's distance from the camera at the grab

static float SegDist2D(float px, float py, float ax, float ay, float bx, float by)
{
    float abx = bx - ax, aby = by - ay, l2 = abx * abx + aby * aby;
    float t = l2 > 1e-6f ? ((px - ax) * abx + (py - ay) * aby) / l2 : 0;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    float dx = px - ax - abx * t, dy = py - ay - aby * t;
    return sqrtf(dx * dx + dy * dy);
}

// The selected zone's handles. Codes: 1-3 move arrows, 4-9 its sides (-x +x -y +y -z +z, its own axes), 10 the turn ring.
static void ZoneAxes(const Zone& z, float e[3][3])
{
    float a = z.yaw * 0.0174533f, sn = sinf(a), cs = cosf(a);
    float ex[3] = { cs, 0, -sn }, ey[3] = { 0, 1, 0 }, ez[3] = { sn, 0, cs };
    memcpy(e[0], ex, 12); memcpy(e[1], ey, 12); memcpy(e[2], ez, 12);
}
static void ZoneFace(const Zone& z, int code, float* p)
{
    float e[3][3];
    ZoneAxes(z, e);
    int ax = (code - 4) / 2;
    float sg = ((code - 4) & 1) ? 1.0f : -1.0f;
    for (int j = 0; j < 3; ++j) p[j] = z.c[j] + e[ax][j] * z.h[ax] * sg;
}
static float ZoneRing(const Zone& z) { return GizmoLen(z.c) * 1.5f; }
static Zone g_dragZone;
static float g_dragAng0;

// where the view ray through the pointer meets the level plane at height y (false if it does not)
// 2.2.0-dev.151 (the user: turn a shaped lamp by rings, as Ctrl+J's): 15 = the turn (a level ring about the vertical),
// 16 = the tilt (an upright ring through its facing, about its side axis U). Radius 0.9 of the arrows
static void LampRingPoint(const MapLamp& M, int ring, float a, float* out)
{
    float R = GizmoLen(M.p) * 0.9f, y = M.aimYaw * 0.0174533f;
    float F[3] = { sinf(y), 0, cosf(y) };
    for (int j = 0; j < 3; ++j)
        out[j] = M.p[j] + (ring == 15 ? (j == 0 ? sinf(a) : j == 2 ? cosf(a) : 0.0f) : F[j] * cosf(a) + (j == 1 ? sinf(a) : 0.0f)) * R;
}
// the angle on a ring where the ray meets its plane (false: no hit)
static bool LampRingAngle(const MapLamp& M, int ring, const float* d, float* ang)
{
    float y = M.aimYaw * 0.0174533f;
    float n[3] = { 0, 1, 0 };
    if (ring == 16) { n[0] = cosf(y); n[1] = 0; n[2] = -sinf(y); }   // U
    float den = d[0] * n[0] + d[1] * n[1] + d[2] * n[2];
    if (fabsf(den) < 1e-4f) return false;
    float w[3] = { M.p[0] - g_cam[3][0], M.p[1] - g_cam[3][1], M.p[2] - g_cam[3][2] };
    float t = (w[0] * n[0] + w[1] * n[1] + w[2] * n[2]) / den;
    if (t <= 0) return false;
    float h[3];
    for (int j = 0; j < 3; ++j) h[j] = g_cam[3][j] + d[j] * t - M.p[j];
    if (ring == 15) *ang = atan2f(h[0], h[2]);
    else *ang = atan2f(h[1], h[0] * sinf(y) + h[2] * cosf(y));
    return true;
}
static bool RayLevel(const float* d, float y, float* p)
{
    if (fabsf(d[1]) < 1e-4f) return false;
    float t = (y - g_cam[3][1]) / d[1];
    if (t <= 0) return false;
    for (int j = 0; j < 3; ++j) p[j] = g_cam[3][j] + d[j] * t;
    return true;
}

// 2.2.0-dev.14: the middle button adds a lamp at the aim again (lamp editor only; 1.92 took it away with Shift+K: a key
// pressed by mistake): 2 cm in front of the surface in the cross (dev.408; was 30 cm), the settings of the last lamp set up by hand
static void MapAddAtAim()
{
    if (!g_camKnown || g_aim[3] < 0.5f) { strcpy(g_lampMsg, "add: nothing in the cross"); return; }
    if (g_mapCount >= kMaxMap) { strcpy(g_lampMsg, "add: the lamp map is full"); return; }
    UndoPush("add lamp");
    g_undoLastWhat[0] = 0;
    MapLamp& L = g_map[g_mapCount];
    MapLampClear(L);
    float v[3] = { g_aim[0] - g_cam[3][0], g_aim[1] - g_cam[3][1], g_aim[2] - g_cam[3][2] };
    float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]) + 1e-6f;
    for (int j = 0; j < 3; ++j) L.p[j] = g_aim[j] - v[j] / l * 0.02f;   // (2.2.0-dev.408: 2 cm, was 30: the user: put far off the object)
    float pw = 1.0f;   // (2.2.0-dev.70: was ManualLampPower (hidden): a new lamp takes the last selected one's values anyway)
    L.c[0] = pw; L.c[1] = pw * 0.8f; L.c[2] = pw * 0.55f;
    if (g_newLamp.valid) {
        memcpy(L.c, g_newLamp.c, 12);
        L.group = g_newLamp.group < g_presetCount ? g_newLamp.group : -1;
        GroupTake(L);   // 2.2.0-dev.47: its group's cone, shape, glow (not the aim)
    }
    ++g_mapCount;
    MapSave();
    if (g_zoneDirty) ZoneSave();
    g_lampSel = g_mapCount - 1;
    g_zoneSel = -1;
    SelLoad();
    sprintf(g_lampMsg, "added lamp %d (%s), selected", g_mapCount, g_newLamp.valid ? "the last lamp's settings" : "warm white");
    Log("lamp map: %s", g_lampMsg);
}

static void EditorUpdate(bool active)
{
    if (g_viewR != 24 || !g_camKnown) {
        if (g_dragAxis) { MapSave(); if (g_zoneDirty) ZoneSave(); }
        g_lampSel = -1; g_zoneSel = -1; g_dragAxis = g_hoverAxis = 0;
        return;
    }
    if (g_lampSel >= g_mapCount) { g_lampSel = -1; g_dragAxis = 0; }
    if (g_zoneSel >= g_zoneCount) { g_zoneSel = -1; g_dragAxis = 0; }
    POINT ms;
    RECT rc;
    if (!g_hwnd || !GetCursorPos(&ms) || !GetClientRect(g_hwnd, &rc) || rc.right <= 0 || rc.bottom <= 0) return;
    float cw = (float)rc.right, ch = (float)rc.bottom;
    POINT centre = { rc.right / 2, rc.bottom / 2 };
    ClientToScreen(g_hwnd, &centre);
    struct { float x, y; } cp = { cw * 0.5f, ch * 0.5f };   // the pointer: the screen centre (the red cross)
    if (g_dragAxis) {
        if (active) { g_ptrX += ms.x - centre.x; g_ptrY += ms.y - centre.y; SetCursorPos(centre.x, centre.y); }
        cp.x = g_ptrX; cp.y = g_ptrY;
    }
    g_mouseU = cp.x / cw; g_mouseV = cp.y / ch;
    g_clientW = cw; g_clientH = ch;
    float d[3];
    CamRay(g_mouseU, g_mouseV, d);
    bool lmb = active && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    {   // 2.2.0-dev.14: the middle button: a lamp at the aim
        static bool mmbDown;
        bool mmb = active && (GetAsyncKeyState(VK_MBUTTON) & 0x8000) != 0;
        if (mmb && !mmbDown && !g_dragAxis) MapAddAtAim();
        mmbDown = mmb;
    }
    float axes[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
    // 2.2.0-dev.151 (the user): a lamp with a width / height: its arrows along its own sides (U red, V blue) and its
    // back (-aim, green: up for one facing down), as PS_Editor draws them
    // 2.2.0-dev.408 (the user: a lamp turned with its rings kept the world's arrows): any lamp with an aim (a cone too)
    if (g_zoneSel < 0 && g_lampSel >= 0 && g_lampSel < g_mapCount && LampShaped(g_map[g_lampSel])) {
        float dir[3], U[3], V[3];
        LampAimAxes(g_map[g_lampSel], dir, U, V);
        for (int j = 0; j < 3; ++j) { axes[0][j] = U[j]; axes[1][j] = -dir[j]; axes[2][j] = V[j]; }
    }
    // the arrow under the cursor
    g_hoverAxis = 0;
    if (SelPos() && !g_dragAxis) {
        const float* P = SelPos();
        float len = GizmoLen(P), u0, v0, best = 12;
        if (ProjectUV(P, &u0, &v0))
            for (int a = 0; a < 3; ++a) {
                float q[3] = { P[0] + axes[a][0] * len, P[1] + axes[a][1] * len, P[2] + axes[a][2] * len }, u1, v1;
                if (!ProjectUV(q, &u1, &v1)) continue;
                float dd = SegDist2D(cp.x, cp.y, u0 * cw, v0 * ch, u1 * cw, v1 * ch);
                if (dd < best) { best = dd; g_hoverAxis = a + 1; }
            }
        if (g_zoneSel >= 0 && g_zoneSel < g_zoneCount) {
            const Zone& Z = g_zone[g_zoneSel];
            for (int c = 4; c <= 9; ++c) {   // side squares
                float fp[3], u, v;
                ZoneFace(Z, c, fp);
                if (!ProjectUV(fp, &u, &v)) continue;
                float dx = u * cw - cp.x, dy = v * ch - cp.y, dd = sqrtf(dx * dx + dy * dy);
                if (dd < best) { best = dd; g_hoverAxis = c; }
            }
            float R = ZoneRing(Z), pu = 0, pv = 0;   // the ring
            bool havePrev = false;
            for (int k = 0; k <= 48; ++k) {
                float a = k * 6.2831853f / 48, rp[3] = { Z.c[0] + sinf(a) * R, Z.c[1], Z.c[2] + cosf(a) * R }, u, v;
                bool ok = ProjectUV(rp, &u, &v);
                if (ok && havePrev) {
                    float dd = SegDist2D(cp.x, cp.y, pu * cw, pv * ch, u * cw, v * ch);
                    if (dd < best) { best = dd; g_hoverAxis = 10; }
                }
                havePrev = ok; pu = u; pv = v;
            }
        }
    }
    if (!g_dragAxis && g_lampSel >= 0 && g_lampSel < g_mapCount && LampShaped(g_map[g_lampSel])) {   // 2.2.0-dev.15: its handles first
        int hs[4], hn = LampHandleCount(g_map[g_lampSel], hs);
        float best = 14;
        for (int k = 0; k < hn; ++k) {
            float hp[3], u, v;
            LampHandle(g_map[g_lampSel], hs[k], hp);
            if (!ProjectUV(hp, &u, &v)) continue;
            float dx = u * cw - cp.x, dy = v * ch - cp.y, dd = sqrtf(dx * dx + dy * dy);
            if (dd < best) { best = dd; g_hoverAxis = hs[k]; }
        }
        if (g_hoverAxis < 11) {   // 2.2.0-dev.151: its rings (handles before them)
            float rb = 7;
            for (int ring = 15; ring <= 16; ++ring) {
                float pu = 0, pv = 0;
                bool havePrev = false;
                for (int k = 0; k <= 48; ++k) {
                    float rp[3], u, v;
                    LampRingPoint(g_map[g_lampSel], ring, k * 6.2831853f / 48, rp);
                    bool ok = ProjectUV(rp, &u, &v);
                    if (ok && havePrev) {
                        float dd = SegDist2D(cp.x, cp.y, pu * cw, pv * ch, u * cw, v * ch);
                        if (dd < rb) { rb = dd; g_hoverAxis = ring; }
                    }
                    havePrev = ok; pu = u; pv = v;
                }
            }
        }
    }
    if (lmb && !g_lmbDown && g_obConnect) {   // connect mode: the click picks the game object under the cross
        ObPickRequest();
    } else if (lmb && !g_lmbDown) {   // click: grab an arrow, else pick the map lamp under the cursor
        if (g_hoverAxis) {
            UndoPush(g_zoneSel >= 0 ? "change zone" : "move lamp");
            g_undoLastWhat[0] = 0;   // every drag is its own step
            g_dragAxis = g_hoverAxis;
            g_ptrX = cp.x; g_ptrY = cp.y;
            SetCursorPos(centre.x, centre.y);
            memcpy(g_dragP0, SelPos(), 12);
            if (g_dragAxis <= 3) g_dragS0 = AxisParam(g_dragP0, axes[g_dragAxis - 1], d);
            else if (g_dragAxis >= 11 && g_lampSel >= 0) {   // 2.2.0-dev.15: a cone / shape handle
                g_dragShape0[0] = g_map[g_lampSel].cone; g_dragShape0[1] = g_map[g_lampSel].width; g_dragShape0[2] = g_map[g_lampSel].height;
                g_dragShape0[3] = g_map[g_lampSel].aimYaw; g_dragShape0[4] = g_map[g_lampSel].aimPitch;
                float hp[3];
                if (g_dragAxis <= 14) { LampHandle(g_map[g_lampSel], g_dragAxis, hp); g_dragDist0 = sqrtf(Dist2(hp, g_cam[3])); }
                else if (!LampRingAngle(g_map[g_lampSel], g_dragAxis, d, &g_dragAng0)) g_dragAng0 = 0;   // (2.2.0-dev.151: a ring)
            }
            else if (g_zoneSel >= 0) {
                g_dragZone = g_zone[g_zoneSel];
                if (g_dragAxis <= 9) {
                    float e[3][3], fp[3];
                    ZoneAxes(g_dragZone, e);
                    ZoneFace(g_dragZone, g_dragAxis, fp);
                    g_dragS0 = AxisParam(fp, e[(g_dragAxis - 4) / 2], d);
                } else {
                    float hp[3];
                    g_dragAng0 = RayLevel(d, g_dragZone.c[1], hp) ? atan2f(hp[0] - g_dragZone.c[0], hp[2] - g_dragZone.c[2]) : 0;
                }
            }
        } else {
            int best = -1, bestZone = -1;
            float bd = 24;
            // 2.2.0-dev.50: only lamps drawn now (sent to the shaders), not behind the surface in the cross;
            // dev.52: and within "Lamps drawn up to" (LampReach), as their dots
            float reachE = g_p[P_LAMP_REACH].v + 2;
            float aimD = reachE;   // (2.2.0-dev.59: through walls and objects too: not only before the surface in the cross)
            for (int i = 0; i < g_mapCount; ++i) {
                float u, v;
                if (g_frame - g_map[i].upFrame > 4 || Dist2(g_map[i].p, g_cam[3]) > aimD * aimD) continue;
                if (!ProjectUV(g_map[i].p, &u, &v)) continue;
                float dx = u * cw - cp.x, dy = v * ch - cp.y, dd = sqrtf(dx * dx + dy * dy);
                if (dd < bd) { bd = dd; best = i; }
            }
            for (int z = 0; z < g_zoneUpN; ++z) {   // zone centres (the squares) shown now
                float u, v;
                if (!ProjectUV(g_zone[g_zoneUp[z]].c, &u, &v)) continue;
                float dx = u * cw - cp.x, dy = v * ch - cp.y, dd = sqrtf(dx * dx + dy * dy);
                if (dd < bd) { bd = dd; bestZone = g_zoneUp[z]; best = -1; }
            }
            if (g_lampSel >= 0 && g_mapDirty) MapSave();
            if (g_zoneDirty) ZoneSave();
            if ((GetAsyncKeyState(VK_CONTROL) & 0x8000) && best < 0) {   // 2.2.0-dev.50: Ctrl+click on nothing: the selection kept
                strcpy(g_lampMsg, "Ctrl+click: no lamp there (the selection is kept)");
                g_lmbDown = lmb;
                return;
            }
            if ((GetAsyncKeyState(VK_CONTROL) & 0x8000) && best >= 0) {   // 2.2.0-dev.48: Ctrl+click: one more lamp in the selection (or out of it)
                if (g_lampSel >= 0 && g_lampSel < g_mapCount) g_map[g_lampSel].multi = 1;
                g_map[best].multi ^= 1;
                if (g_map[best].multi) g_lampSel = best;
                else { g_lampSel = -1; for (int k = 0; k < g_mapCount; ++k) if (g_map[k].multi) { g_lampSel = k; break; } }
                if (MultiCount() < 2) MultiClear();
                g_zoneSel = -1;
                SelLoad();
                int mn = MultiCount();
                sprintf(g_lampMsg, "%d lamps selected (Ctrl+click adds / takes off, a click alone: one)", mn ? mn : g_lampSel >= 0 ? 1 : 0);
                g_lmbDown = lmb;
                return;
            }
            MultiClear();
            g_lampSel = best;
            g_zoneSel = bestZone;
            SelLoad();
            if (best >= 0) sprintf(g_lampMsg, "selected lamp %d", best + 1);
            else if (bestZone >= 0) sprintf(g_lampMsg, "selected zone %d", bestZone + 1);
            else strcpy(g_lampMsg, "nothing selected");
        }
    }
    if (lmb && g_dragAxis && SelPos() && g_dragAxis <= 3) {
        const float* e = axes[g_dragAxis - 1];
        float sNow = AxisParam(g_dragP0, e, d);
        float* P = SelPos();
        for (int j = 0; j < 3; ++j) P[j] = g_dragP0[j] + e[j] * (sNow - g_dragS0);
    }
    if (lmb && g_dragAxis >= 4 && g_dragAxis <= 9 && g_zoneSel >= 0) {   // a side: stretch the zone that way only
        Zone& Z = g_zone[g_zoneSel];
        float e[3][3], fp[3];
        ZoneAxes(g_dragZone, e);
        ZoneFace(g_dragZone, g_dragAxis, fp);
        int ax = (g_dragAxis - 4) / 2;
        float sg = ((g_dragAxis - 4) & 1) ? 1.0f : -1.0f;
        float ds = AxisParam(fp, e[ax], d) - g_dragS0;
        if (g_dragZone.h[ax] + sg * ds * 0.5f < 0.25f) ds = (0.25f - g_dragZone.h[ax]) * 2 * sg;
        Z.h[ax] = g_dragZone.h[ax] + sg * ds * 0.5f;
        for (int j = 0; j < 3; ++j) Z.c[j] = g_dragZone.c[j] + e[ax][j] * ds * 0.5f;
        g_zoneDirty = true;
    }
    if (lmb && g_dragAxis >= 11 && g_lampSel >= 0 && g_lampSel < g_mapCount) {   // 2.2.0-dev.15: the cone, the aim, the shape
        MapLamp& M = g_map[g_lampSel];
        float dir[3], U[3], V[3], L = LampConeLen(M);
        LampAimAxes(M, dir, U, V);
        if (g_dragAxis == 11) {   // the rim: the cone's angle (where the ray meets the circle's plane)
            float C[3] = { M.p[0] + dir[0] * L, M.p[1] + dir[1] * L, M.p[2] + dir[2] * L };
            float den = DOT3(d, dir);
            if (fabsf(den) > 1e-4f) {
                float w[3] = { C[0] - g_cam[3][0], C[1] - g_cam[3][1], C[2] - g_cam[3][2] };
                float t = DOT3(w, dir) / den;
                if (t > 0) {
                    float h[3] = { g_cam[3][0] + d[0] * t - C[0], g_cam[3][1] + d[1] * t - C[1], g_cam[3][2] + d[2] * t - C[2] };
                    float r = sqrtf(DOT3(h, h));
                    float a = atanf(r / L) * 57.29578f;
                    M.cone = a < 1 ? 1 : a > 85 ? 85 : a;
                }
            }
        } else if (g_dragAxis == 12) {   // the aim: the handle kept at its distance from the camera
            float h[3] = { g_cam[3][0] + d[0] * g_dragDist0 - M.p[0], g_cam[3][1] + d[1] * g_dragDist0 - M.p[1], g_cam[3][2] + d[2] * g_dragDist0 - M.p[2] };
            float l = sqrtf(DOT3(h, h));
            if (l > 1e-3f) {
                M.aimPitch = asinf(h[1] / l) * 57.29578f;
                M.aimYaw = fmodf(atan2f(h[0], h[2]) * 57.29578f + 360, 360);
            }
        } else if (g_dragAxis == 15 || g_dragAxis == 16) {   // 2.2.0-dev.151: a ring: turned / tilted by the angle gone round
            float a;
            if (LampRingAngle(M, g_dragAxis, d, &a)) {
                float da = (a - g_dragAng0) * 57.29578f;
                if (g_dragAxis == 15) M.aimYaw = fmodf(g_dragShape0[3] + da + 720, 360);
                else { float p = g_dragShape0[4] + da; M.aimPitch = p < -90 ? -90 : p > 90 ? 90 : p; }
            }
        } else {   // a side: the width / the height (both ways from the middle)
            float s = fabsf(AxisParam(M.p, g_dragAxis == 13 ? U : V, d)) * 2;
            s = s < 0.05f ? 0.05f : s > 30 ? 30 : s;
            if (g_dragAxis == 13) M.width = s; else M.height = s;
        }
        g_mapDirty = true;
        sprintf(g_lampMsg, "lamp %d: cone %.0f, aim %.0f / %.0f, %.2f x %.2f m", g_lampSel + 1, M.cone, M.aimYaw, M.aimPitch, M.width, M.height);
    }
    if (lmb && g_dragAxis == 10 && g_zoneSel >= 0) {   // the ring: turn it about the vertical
        float hp[3];
        if (RayLevel(d, g_dragZone.c[1], hp)) {
            float a = atan2f(hp[0] - g_dragZone.c[0], hp[2] - g_dragZone.c[2]);
            g_zone[g_zoneSel].yaw = fmodf(g_dragZone.yaw + (a - g_dragAng0) * 57.29578f + 720, 360);
            g_zoneDirty = true;
        }
    }
    if (!lmb && g_lmbDown && g_dragAxis) {
        int ax = g_dragAxis;
        g_dragAxis = 0;
        if (g_zoneSel >= 0) { ZoneSave(); sprintf(g_lampMsg, "zone %d changed", g_zoneSel + 1); }
        else {
            if (ax >= 11 && g_lampSel >= 0 && g_lampSel < g_mapCount && !(GetAsyncKeyState(VK_CONTROL) & 0x8000)) {   // 2.2.0-dev.47: to its group
                const MapLamp& M = g_map[g_lampSel];
                unsigned bits = (M.cone != g_dragShape0[0] ? GS_CONE : 0) | (M.width != g_dragShape0[1] || M.height != g_dragShape0[2] ? GS_SHAPE : 0);
                int n = GroupPut(g_lampSel, bits);
                if (n) sprintf(g_lampMsg + strlen(g_lampMsg), "  (and %d more lamps of %s)", n, g_presets[M.group].name);
            }
            if (ax >= 11 && g_lampSel >= 0 && g_lampSel < g_mapCount && MultiCount() > 1) {   // 2.2.0-dev.48: the selected lamps too
                MapLamp B = g_map[g_lampSel];
                B.cone = g_dragShape0[0]; B.width = g_dragShape0[1]; B.height = g_dragShape0[2]; B.aimYaw = g_dragShape0[3]; B.aimPitch = g_dragShape0[4];
                const MapLamp& M = g_map[g_lampSel];
                bool only = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
                int n = 0;
                if (M.cone != B.cone) n = MultiApply(g_lampSel, B, 5, only);
                if (M.width != B.width || M.height != B.height) n = MultiApply(g_lampSel, B, 8, only);
                if (M.aimYaw != B.aimYaw) n = MultiApply(g_lampSel, B, 6, only);
                if (M.aimPitch != B.aimPitch) n = MultiApply(g_lampSel, B, 7, only);
                if (n) sprintf(g_lampMsg + strlen(g_lampMsg), "  (+%d selected)", n);
            }
            MapSave();
            if (ax < 11) sprintf(g_lampMsg, "moved lamp %d", g_lampSel + 1);
        }
    }
    g_lmbDown = lmb;
}

#ifndef DOT3
#define DOT3(a, b) ((a)[0] * (b)[0] + (a)[1] * (b)[1] + (a)[2] * (b)[2])
#endif
static void LsAssign(const int* lampIdx, const float (*pos)[4], int n, float farM);
static float LsSlotOf(int lamp);
static void LsNears(float* out);   // (2.2.0-dev.65)
static void LsBindCache(ID3D11DeviceContext* ctx);   // (2.2.0-dev.69: t99, the faces loaded from the disk)
static void BakeBind(ID3D11DeviceContext* ctx);      // (2.2.0-dev.267, bake.inc: t116, the baked light's table; from LsBindCache)
static ID3D11ShaderResourceView* g_lsSrv;
static ID3D11Buffer* g_lampFixBuf;         // the lamps' final buffer (render target + t33)
static ID3D11RenderTargetView* g_lampFixRtv;
static ID3D11ShaderResourceView* g_lampFixSrv;
static ID3D11ShaderResourceView* g_lampUseSrv;   // what t33 shows this frame: the fixed buffer, or the CPU's
static ID3D11PixelShader* g_psLampFix;
static ID3D11PixelShader *g_psWetGloss, *g_psWetGlossAdd;   // the game's gloss before its lighting (gamewet.inc): x a, + b
static ID3D11ShaderResourceView* g_carMatSrv;
static int g_carMatN;
static unsigned g_carMatFrame;
// The lamps that matter most near the camera and in view (their light sphere), into the shaders' lamp buffer. Returns how many.
// Sources: the map (steady), the found ones (live), or both (found ones next to a map lamp are skipped).
// 1.39: the lamp group editor (LAMP GROUPS): LampGroup picks one, the rest show and set its values (saved to the file)
static int g_groupLamps[kMaxGroups];
static void LampGroupSync()
{
    static int lastSel = -1;
    static float last[9];
    static DWORD dirtyAt, countAt;
    if (!g_presetCount) return;
    int sel = (int)(g_p[P_LG].v + 0.5f);
    sel = sel < 0 ? 0 : sel >= g_presetCount ? g_presetCount - 1 : sel;
    g_p[P_LG].v = (float)sel;
    Preset& P = g_presets[sel];
    float* fields[9] = { &P.on, &P.hue, &P.sat, &P.power, &P.radius, &P.reach, &P.glow, &P.prio, &P.stat };
    auto pi = [](int k) { return k < 7 ? P_LG + 1 + k : k == 7 ? 472 : 474; };   // (2.2.0-dev.79: + the priority; dev.80: + static)
    if (sel != lastSel || g_presetReload) {
        for (int k = 0; k < 9; ++k) { g_p[pi(k)].v = *fields[k]; last[k] = *fields[k]; }
        lastSel = sel; g_presetReload = false;
    } else {
        for (int k = 0; k < 9; ++k)
            if (g_p[pi(k)].v != last[k]) { *fields[k] = last[k] = g_p[pi(k)].v; dirtyAt = GetTickCount() | 1; }
    }
    DWORD now = GetTickCount();
    if (dirtyAt && now - dirtyAt > 1000) { PresetsSave(); dirtyAt = 0; Log("lamp groups: %s changed and saved", P.name); }
    if (now - countAt > 2000) {   // (how many map lamps each group has: shown in the menu)
        countAt = now;
        memset(g_groupLamps, 0, sizeof(g_groupLamps));
        for (int i = 0; i < g_mapCount; ++i) if (g_map[i].group >= 0 && g_map[i].group < kMaxGroups) ++g_groupLamps[g_map[i].group];
    }
}

// 2.2.0-dev.47: knocked-down lamps without a tie (GlNote, with GameLightSkip): a map lamp the game's own lamp was seen
// at goes dark when, at night, near and in view, the game no longer draws it; lit again once it is drawn again
static unsigned g_glDraws, g_glDrawsLast, g_glFrame, g_glVotes[3], g_glNoData, g_glDark;
// 2.2.0-dev.49: its position is camera-relative and our camera record a few frames old: at speed the match missed (lamps
// went dark driving past): the offset seen on the matches of a frame corrects the next; a frame with constants not
// readable for some of its lamps counts as not seen for none
static float g_glCorr[3], g_glAcc[3];
static unsigned g_glAccN, g_glNoDataNow, g_glNoDataLast;
static float g_glFar;
// 2.2.0-dev.51: which lamps may go out (the user: lamps on no post went out too): marked breakable (Ctrl+B) or tied to
// an object (Shift+N); LampGameKnock 2: also any lamp the game's road lamp (a spot) was seen at
static bool GlCanKnock(const MapLamp& M)
{
    int mode = (int)(g_p[456].v + 0.5f);
    if (mode <= 0 || M.glHits < 20) return false;
    if (M.breakable == 2) return false;   // (2.2.0-dev.80: made unbreakable)
    return M.breakable || M.hasObj || (mode >= 2 && M.glType == 2);
}
// 2.2.0-dev.264: "breakable: yes" in the lamp editor (as GlCanKnock judges it, before its 20 sightings): Ctrl+B turns it
// to 2 (never out: no check of any kind) and back to 1
static bool LampShownBreakable(const MapLamp& M)
{
    if (M.breakable) return M.breakable == 1;
    return M.hasObj || ((int)(g_p[456].v + 0.5f) >= 2 && M.glType == 2);
}
static void GlCarHitTick();   // (2.2.0-dev.110: rain.inc, after the player's matrix)
static float g_carNow[3];      // 2.2.0-dev.147: the player's car, where GlCarHitTick saw it last (proplink.inc)
static unsigned g_carNowFrame;
static float GlKnockStep(MapLamp& M)
{
    // 2.2.0-dev.147: the car went into its post (the user: the post broken, its light on while the camera stayed near:
    // dev.146's log, lamp 2616: touched, out 17 min later: the car path waited for the game not drawing its lamp beyond
    // 20 m; and the post's instance in memory never changes for such a hit: 0 words in 2 s). Out at once, until the game
    // draws its lamp there again (the post put back, or only brushed past), 4 s on at the soonest
    if (M.glCarDeep) {
        if (M.breakable == 2 || (g_frame - M.glSeen <= 3 && g_frame + 1 - M.glCarDeep > 480)) { M.glCarDeep = 0; M.glKnock = 0; M.glOutLogged = false; }
        else {
            if (!M.glOutLogged) {
                M.glOutLogged = true;
                Log("lamps: lamp %d out (the car went into its post), %.0f m from the camera", (int)(&M - g_map) + 1, sqrtf(Dist2(M.p, g_cam[3])));
            }
            M.glKnock = 1;
            ++g_glDark;
            return 0;
        }
    }
    if (!GlCanKnock(M)) { M.glKnock = 0; return 1; }
    // 2.2.0-dev.141: a tied lamp whose post is found standing in the game's memory: that decides (proplink.inc), not
    // whether the game draws its lamp (the user: lamps out driving up to them, dev.140's log: 9 .. 23 m, "in view", the
    // game drew them up to 350 .. 470 m: near, it does not draw some lamps' lights the way we read them)
    if (M.hasObj && M.propAddr && M.propState == PS_LIT) { M.glKnock = 0; M.glOutLogged = false; return 1; }
    // and the rest only out where the game was seen drawing it before: not nearer than the nearest it was drawn from
    float camD = sqrtf(Dist2(M.p, g_cam[3]));
    // (2.2.0-dev.142: + 6 m, was - 2: dev.141's log: the game stops drawing them (as we read it) at 22 .. 25 m from the
    // camera, every time (inside its light's volume, the DroneCam far behind the car); out at 22 .. 23 m with glNear
    // 23 .. 25 learnt on the way in)
    bool drawnHere = M.glNear > 0 && camD > M.glNear + 6;
    unsigned since = g_frame - M.glSeen;
    // 2.2.0-dev.340: a tied lamp whose post is not found in the game's memory: only the player's car into its post puts it
    // out (the user: lamps at the road's sides out driving past, not hit; dev.338's log 15:53: lamps 1769 1770 2423 2424
    // 2426, "tied, its post not found", out after 9 frames not drawn at 15 m; along that road 12 of 13 posts never found)
    bool postUnknown = M.hasObj && !M.propAddr;
    // (2.2.0-dev.345: and back, slower: 120 frames in a row in view not drawn (the user: a post knocked down while the
    // player's car was taken for a police car, its lamp lit on the ground; driving past, lamps leave the view sooner)
    if (since <= 3) { M.glKnock = M.glKnock > 0.15f ? M.glKnock - 0.15f : 0; M.glMiss = 0; }
    else if (g_glDrawsLast >= 1 && !g_glNoDataLast && since > 6 && Dist2(M.p, g_cam[3]) > 7.0f * 7.0f) {   // (2.2.0-dev.48: 6 frames, not 40; dev.49: not with data missing, not right at it)
        float rr = g_glFar * 0.75f;
        rr = rr < 15 ? 15 : rr > 60 ? 60 : rr;
        if (rr > M.glFar * 0.8f) rr = M.glFar * 0.8f;   // 2.2.0-dev.53: not further than the game drew this one (a far lamp went out for good)
        bool inView = false;   // 2.2.0-dev.48: the lamp, or the light under it (its pool: the game draws its volume then), well in view
        if (Dist2(M.p, g_cam[3]) < rr * rr)
            for (int s = 0; s < 4 && !inView; ++s) {
                float q[3] = { M.p[0], M.p[1] - s * 2.0f, M.p[2] }, u, v;
                inView = ProjectUV(q, &u, &v) && u > 0.1f && u < 0.9f && v > 0.1f && v < 0.9f;
            }
        if (!inView || !drawnHere) M.glMiss = 0;
        else if (postUnknown && ++M.glMiss < 120) {}   // (2.2.0-dev.345)
        else M.glKnock = M.glKnock < 0.75f ? M.glKnock + 0.25f : 1;
    }
    // 2.2.0-dev.110: the player's car hit its post a moment ago and the game no longer draws its light: out, seen or not
    // (it stayed lit while neither the lamp nor its pool was in view: the parks' double lamps, the user); back as before
    // when the game draws it again (only brushed past)
    if (since > 6 && M.glCarHit && g_frame + 1 - M.glCarHit < 120 && g_glDrawsLast >= 1 && !g_glNoDataLast && drawnHere)
        M.glKnock = M.glKnock < 0.75f ? M.glKnock + 0.25f : 1;
    if (M.glKnock > 0.5f) ++g_glDark;
    // 2.2.0-dev.138: why it went out, logged (the user: lamps out driving past again)
    if (M.glKnock > 0.5f && !M.glOutLogged) {
        M.glOutLogged = true;
        Log("lamps: lamp %d out (the game's lamp there not drawn %u frames%s), %.0f m from the camera, the game drew it from %.0f to %.0f m, its lamp draws last frame %u%s",
            (int)(&M - g_map) + 1, since, M.glCarHit && g_frame + 1 - M.glCarHit < 120 ? ", the car touched its post" : postUnknown ? ", in view 120 frames in a row" : ", in view",
            camD, M.glNear, M.glFar, g_glDrawsLast, M.hasObj ? (M.propAddr ? ", tied, its post not standing" : ", tied, its post not found") : ", not tied");
    }
    if (M.glKnock <= 0.01f) M.glOutLogged = false;
    return 1 - M.glKnock;
}

// 2.2.0-dev.51: the far lamps: 3 float4 each (place, light radius | colour | spot's direction, cone cosine) at t98
static const int kFarMax = 2048;
static float g_farData[kFarMax * 12];
static int g_farN;
static float g_lampDay;
// 2.2.0-dev.213: the map lamps' day factor (sunshadow.inc: by our sun's height, LampOnSun) and whether it is ours; our sun's
// height then; any lamp always on (its own, Ctrl+E, or its group's: tunnels); the lamps off now (full day, no LampDay)
static float g_lampDayF = 1, g_lampSunEl;
static bool g_lampDayOurs, g_lampAlwaysAny, g_lampDayOff;
static ID3D11Buffer* g_farBuf;
static ID3D11ShaderResourceView* g_farSrv;
static bool FarBufEnsure()
{
    if (g_farSrv) return true;
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = kFarMax * 48; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_SHADER_RESOURCE; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
    sv.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; sv.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
    sv.Buffer.FirstElement = 0; sv.Buffer.NumElements = kFarMax * 3;
    if (FAILED(NlBuf(__FILE__, __LINE__, &bd, 0, &g_farBuf)) || FAILED(g_dev->CreateShaderResourceView(g_farBuf, &sv, &g_farSrv))) {
        if (g_farBuf) g_farBuf->Release();
        g_farBuf = 0; g_farSrv = 0;
        Log("far lamps: buffer failed");
        return false;
    }
    return true;
}
// drawn into the lamp light target right after PS_Lamps (its viewport, constants, G-buffer bound): additive, alpha kept
static void FarDraw(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11ShaderResourceView* camSrv)
{
    if (!g_farN || !g_farSrv || !g_vsFar || !g_psFar) return;
    ID3D11VertexShader* sVs = 0; ID3D11InputLayout* sIl = 0; D3D11_PRIMITIVE_TOPOLOGY sTop; ID3D11RasterizerState* sRs = 0;
    ID3D11BlendState* sBl = 0; float sBf[4]; UINT sBm; ID3D11ShaderResourceView* sV[2] = {}; ID3D11ShaderResourceView* sP = 0;
    ID3D11DepthStencilState* sDs = 0; UINT sRef = 0;
    ctx->VSGetShader(&sVs, 0, 0); ctx->IAGetInputLayout(&sIl); ctx->IAGetPrimitiveTopology(&sTop); ctx->RSGetState(&sRs);
    ctx->OMGetBlendState(&sBl, sBf, &sBm); ctx->VSGetShaderResources(28, 1, &sV[0]); ctx->VSGetShaderResources(98, 1, &sV[1]);
    ctx->PSGetShaderResources(98, 1, &sP); ctx->OMGetDepthStencilState(&sDs, &sRef);
    OmSet(ctx, 1, &rtv, 0);
    ctx->VSSetShader(g_vsFar, 0, 0);
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx->RSSetState(g_rsNoCull);
    ctx->OMSetBlendState(g_blendAir, 0, 0xffffffff);
    ctx->VSSetShaderResources(28, 1, &camSrv);
    ctx->VSSetShaderResources(98, 1, &g_farSrv);
    ctx->PSSetShaderResources(98, 1, &g_farSrv);
    oPSSetShader(ctx, g_psFar, 0, 0);
    oDrawInstanced(ctx, 4, g_farN, 0, 0);
    ctx->VSSetShader(sVs, 0, 0); ctx->IASetInputLayout(sIl); ctx->IASetPrimitiveTopology(sTop); ctx->RSSetState(sRs);
    ctx->OMSetBlendState(sBl, sBf, sBm); ctx->VSSetShaderResources(28, 2, sV); ctx->PSSetShaderResources(98, 1, &sP);
    ctx->OMSetDepthStencilState(sDs, sRef);
    IUnknown* rel[] = { sVs, sIl, sRs, sBl, sV[0], sV[1], sP, sDs };
    for (int i = 0; i < 8; ++i) if (rel[i]) rel[i]->Release();
}

// 2.2.0-dev.167 (PLAN_2.3 step 4, LampZones 500): map lamps where the game has nothing (its zones not there: lamps in the
// air, the user) found as you drive: up to 256 map lamps a frame, 3..70 m off and in view, are looked up on the frame's
// depth (PS_LampProbe: is anything drawn round the lamp's point?), read back 2+ frames later. 6 looks 0.15 s or more
// apart with the air empty and none with something there: "no post" (orphan), its light fades out (near, far lamps);
// something seen there again: back. Not saved: judged anew each session (the game's zones stream in and out).
static const int kProbeN = 256, kProbeStages = 3;
static ID3D11VertexShader* g_vsLp; static ID3D11PixelShader* g_psLp;
static ID3D11Buffer* g_lpBuf; static ID3D11ShaderResourceView* g_lpSrv;
static ID3D11Texture2D* g_lpTex; static ID3D11RenderTargetView* g_lpRtv;
static ID3D11Texture2D* g_lpStage[kProbeStages];
static unsigned g_lpStageFrame[kProbeStages];
static int g_lpStageIdx[kProbeStages][kProbeN], g_lpStageN[kProbeStages];
static float g_lpStageP[kProbeStages][kProbeN][3];
static int g_lpNext;
static int g_lpIdx[kProbeN], g_lpN;   // this frame's lamps (map indices)
static float g_lpData[kProbeN * 4];
static unsigned g_lpRot;
static int g_orphanN, g_orphanLogged;
static bool LampProbeEnsure()
{
    if (g_lpRtv) return true;
    static bool failed;
    if (failed) return false;
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = kProbeN * 16; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_SHADER_RESOURCE; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
    sv.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; sv.ViewDimension = D3D11_SRV_DIMENSION_BUFFER; sv.Buffer.NumElements = kProbeN;
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = kProbeN; td.Height = 1; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R32_FLOAT; td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_RENDER_TARGET;
    bool ok = SUCCEEDED(NlBuf(__FILE__, __LINE__, &bd, 0, &g_lpBuf)) && SUCCEEDED(g_dev->CreateShaderResourceView(g_lpBuf, &sv, &g_lpSrv)) &&
              SUCCEEDED(NlTex2D(__FILE__, __LINE__, &td, 0, &g_lpTex)) && SUCCEEDED(g_dev->CreateRenderTargetView(g_lpTex, 0, &g_lpRtv));
    td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    for (int k = 0; ok && k < kProbeStages; ++k) ok = SUCCEEDED(NlTex2D(__FILE__, __LINE__, &td, 0, &g_lpStage[k]));
    if (!ok) { failed = true; g_lpRtv = 0; Log("lamp probes: resources failed"); return false; }
    return true;
}
// 2.2.0-dev.264 (the user: lamps out again as one drives up to them; "breakable: no" did not keep them lit; dev.263's
// log: tunnel roof lamps out and back every few seconds, 5 times): LampZones leaves alone a lamp made never to go out
// (breakable 2), one always on (its own or its group's: tunnels), one whose post is found standing in the game's memory
static bool OrphanExempt(const MapLamp& L)
{
    if (L.breakable == 2 || L.always) return true;
    if (!LampShownBreakable(L)) return true;   // 2.2.0-dev.337 (the user again: "breakable: no" lamps out; log 14:24:50: lamps 6884-6886, untied, breakable 0, put out by LampZones): shown "no" = never out
    if (L.group >= 0 && L.group < g_presetCount && g_presets[L.group].on > 1.5f) return true;
    return L.hasObj && L.propAddr && L.propState == PS_LIT;
}
// the results of a probe drawn 2+ frames ago (never waits)
static void LampProbeReadBack(ID3D11DeviceContext* ctx)
{
    DWORD now = GetTickCount();
    for (int k = 0; k < kProbeStages; ++k) {
        if (!g_lpStageFrame[k] || g_frame + 1 - g_lpStageFrame[k] < 2) continue;
        D3D11_MAPPED_SUBRESOURCE m;
        if (ctx->Map(g_lpStage[k], 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m) != S_OK) continue;
        const float* v = (const float*)m.pData;
        for (int j = 0; j < g_lpStageN[k]; ++j) {
            int i = g_lpStageIdx[k][j];
            if (i < 0 || i >= g_mapCount || Dist2(g_map[i].p, g_lpStageP[k][j]) > 0.01f) continue;   // (the map changed meanwhile)
            MapLamp& L = g_map[i];
            int r = (int)(v[j] + 0.5f);
            if (r == 2) {
                L.probeEmpty = 0;
                L.probeSeen = true;   // (2.2.0-dev.264: seen there once: never an orphan this session, till 300 m away)
                if (L.orphan) {
                    L.orphan = false; --g_orphanN;
                    if (g_orphanLogged < 60) { ++g_orphanLogged; Log("lamp zones: lamp %d at %.1f %.1f %.1f: something there again, lit", i + 1, L.p[0], L.p[1], L.p[2]); }
                }
            } else if (r == 3 && !L.orphan && !L.probeSeen && !OrphanExempt(L) && Dist2(L.p, g_cam[3]) >= 12.0f * 12.0f && now - L.probeAt >= 200) {   // (dev.264: + seen, exempt, 12 m: near and fast the looks miss)
                L.probeAt = now;
                if (++L.probeEmpty >= 10) {   // (10 looks 0.2 s apart: 2 s at least; 6 / 0.15 s took a lamp out as its zone loaded)
                    L.orphan = true; ++g_orphanN;
                    if (g_orphanLogged < 60) { ++g_orphanLogged; Log("lamp zones: lamp %d at %.1f %.1f %.1f: nothing of the game's round it (10 looks): out (%d so far)", i + 1, L.p[0], L.p[1], L.p[2], g_orphanN); }
                }
            }
        }
        ctx->Unmap(g_lpStage[k], 0);
        g_lpStageFrame[k] = 0;
    }
}
// which lamps to look at this frame: 3..70 m, in view (a wide margin), a turn of the list a frame when more than fit
static void LampProbePick(const float* fwd, float viewAng)
{
    g_lpN = 0;
    if (g_p[500].v < 0.5f || !g_camKnown) return;
    static int cand[kMaxMap];   // (2.2.0-dev.452: was 8192)
    int nc = 0;
    float cv = cosf(viewAng < 3.0f ? viewAng : 3.0f);
    for (int i = 0; i < g_mapCount && nc < kMaxMap; ++i) {
        MapLamp& M = g_map[i];
        float rel[3] = { M.p[0] - g_cam[3][0], M.p[1] - g_cam[3][1], M.p[2] - g_cam[3][2] };
        float d2 = rel[0] * rel[0] + rel[1] * rel[1] + rel[2] * rel[2];
        if (d2 > 90000) { M.probeSeen = false; continue; }   // (2.2.0-dev.264: 300 m away: its zone may go; judged again)
        if (d2 < 9 || d2 > 4900) continue;
        if (M.probeSeen || (!M.orphan && OrphanExempt(M))) continue;   // (dev.264: nothing to find out)
        if (rel[0] * fwd[0] + rel[1] * fwd[1] + rel[2] * fwd[2] < cv * sqrtf(d2)) continue;
        cand[nc++] = i;
    }
    if (!nc) return;
    unsigned start = nc > kProbeN ? g_lpRot % (unsigned)nc : 0;
    g_lpRot += kProbeN;
    for (int j = 0; j < nc && g_lpN < kProbeN; ++j) {
        int i = cand[(start + j) % nc];
        g_lpIdx[g_lpN] = i;
        float* d = g_lpData + 4 * g_lpN;
        d[0] = g_map[i].p[0]; d[1] = g_map[i].p[1]; d[2] = g_map[i].p[2]; d[3] = 0;
        ++g_lpN;
    }
}
// drawn in the lamp pass (the frame's depth at t17, its camera record at t28 bound), after the far lamps
static void LampProbeDraw(ID3D11DeviceContext* ctx)
{
    if (!g_lpN || !g_vsLp || !g_psLp || !LampProbeEnsure()) return;
    int k = g_lpNext;
    if (g_lpStageFrame[k]) return;   // (its last one not read yet)
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_lpBuf, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    memcpy(m.pData, g_lpData, g_lpN * 16);
    ctx->Unmap(g_lpBuf, 0);
    ID3D11RenderTargetView* sRt[8] = {}; ID3D11DepthStencilView* sDs = 0;
    ctx->OMGetRenderTargets(8, sRt, &sDs);
    UINT nv = 1; D3D11_VIEWPORT sVp = {}; ctx->RSGetViewports(&nv, &sVp);
    ID3D11VertexShader* sVs = 0; ID3D11InputLayout* sIl = 0; D3D11_PRIMITIVE_TOPOLOGY sTop; ID3D11RasterizerState* sRs = 0;
    ID3D11BlendState* sBl = 0; float sBf[4]; UINT sBm; ID3D11ShaderResourceView* sP = 0;
    ctx->VSGetShader(&sVs, 0, 0); ctx->IAGetInputLayout(&sIl); ctx->IAGetPrimitiveTopology(&sTop); ctx->RSGetState(&sRs);
    ctx->OMGetBlendState(&sBl, sBf, &sBm); ctx->PSGetShaderResources(116, 1, &sP);
    OmSet(ctx, 1, &g_lpRtv, 0);
    D3D11_VIEWPORT pv = { 0, 0, (float)kProbeN, 1, 0, 1 };
    ctx->RSSetViewports(1, &pv);
    float zero[4] = {};
    ctx->ClearRenderTargetView(g_lpRtv, zero);
    ctx->VSSetShader(g_vsLp, 0, 0);
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    ctx->RSSetState(g_rsNoCull);
    ctx->OMSetBlendState(0, 0, 0xffffffff);
    ctx->PSSetShaderResources(116, 1, &g_lpSrv);
    oPSSetShader(ctx, g_psLp, 0, 0);
    oDrawInstanced(ctx, g_lpN, 1, 0, 0);
    ctx->CopyResource(g_lpStage[k], g_lpTex);
    g_lpStageFrame[k] = g_frame + 1;
    g_lpStageN[k] = g_lpN;
    memcpy(g_lpStageIdx[k], g_lpIdx, g_lpN * sizeof(int));
    for (int j = 0; j < g_lpN; ++j) memcpy(g_lpStageP[k][j], g_lpData + 4 * j, 12);
    g_lpNext = (k + 1) % kProbeStages;
    UINT nrt = 0; for (UINT j = 0; j < 8; ++j) if (sRt[j]) nrt = j + 1;
    OmSet(ctx, nrt, sRt, sDs);
    if (nv) ctx->RSSetViewports(1, &sVp);
    ctx->VSSetShader(sVs, 0, 0); ctx->IASetInputLayout(sIl); ctx->IASetPrimitiveTopology(sTop); ctx->RSSetState(sRs);
    ctx->OMSetBlendState(sBl, sBf, sBm); ctx->PSSetShaderResources(116, 1, &sP);
    IUnknown* rel[] = { sVs, sIl, sRs, sBl, sP, sDs, sRt[0], sRt[1], sRt[2], sRt[3], sRt[4], sRt[5], sRt[6], sRt[7] };
    for (int j = 0; j < 14; ++j) if (rel[j]) rel[j]->Release();
}
// 2.2.0-dev.429 (LampSeenCull 713): does a lamp light anything one sees? The user: from above the ground the lamps under
// it (tunnels) were all in the list (green dots) and cost, though none of their light reached the picture (the ground
// faces away from them; LampHiddenYield's sphere test needs the whole sphere behind the scene). Up to 256 of the near
// loop's candidates a frame (the dark ones first, the rest in turn) are looked at by PS_LampSeen: 8 x 8 points of the
// light sphere's screen rectangle on this frame's depth and normals: within its reach, facing it, not in its shadow map's
// shadow (when it has a slot). Read back 2+ frames later (never waits). Dark in kSeenDark looks in a row: left out (as
// the hidden ones, a blue dot), still looked at; lit again: back, its light fading in over ~6 frames.
static const int kSeenN = 256, kSeenStages = 3, kSeenDark = 6;   // (2.2.0-dev.430: 3 -> 6, off by default: the user, among trees they blinked like fairy lights)
static ID3D11PixelShader* g_psSeen;
static ID3D11Buffer* g_snBuf; static ID3D11ShaderResourceView* g_snSrv;
static ID3D11Texture2D* g_snTex; static ID3D11RenderTargetView* g_snRtv;
static ID3D11Texture2D* g_snStage[kSeenStages];
static unsigned g_snStageFrame[kSeenStages];
static int g_snStageIdx[kSeenStages][kSeenN], g_snStageN[kSeenStages];
static float g_snStageP[kSeenStages][kSeenN][3];
static int g_snNext;
static float g_snData[kSeenN * 12];
static int g_snIdx[kSeenN], g_snN;
static unsigned char g_snDark[kMaxMap];   // dark looks in a row (255 most)
static float g_snFade[kMaxMap];           // its light coming back: 0 .. 1 (1: as normal)
static int g_snMapN = -1;                 // (the map's count they were for: changed, all reset)
static int g_snCand[kMaxMap]; static float g_snCandR[kMaxMap]; static int g_snCandN;   // this frame's candidates (the near loop)
static unsigned g_snRot;
static int g_snCut, g_snBack;             // this frame: left out dark; came back (for the log)
static bool SeenOn() { return g_p[713].v > 0.5f && g_viewR != 24; }   // (off in the lamp editor, as LampHiddenYield)
static bool SeenEnsure()
{
    if (g_snRtv) return true;
    static bool failed;
    if (failed) return false;
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = kSeenN * 48; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_SHADER_RESOURCE; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
    sv.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; sv.ViewDimension = D3D11_SRV_DIMENSION_BUFFER; sv.Buffer.NumElements = kSeenN * 3;
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = kSeenN; td.Height = 1; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R32_FLOAT; td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_RENDER_TARGET;
    bool ok = SUCCEEDED(NlBuf(__FILE__, __LINE__, &bd, 0, &g_snBuf)) && SUCCEEDED(g_dev->CreateShaderResourceView(g_snBuf, &sv, &g_snSrv)) &&
              SUCCEEDED(NlTex2D(__FILE__, __LINE__, &td, 0, &g_snTex)) && SUCCEEDED(g_dev->CreateRenderTargetView(g_snTex, 0, &g_snRtv));
    td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    for (int k = 0; ok && k < kSeenStages; ++k) ok = SUCCEEDED(NlTex2D(__FILE__, __LINE__, &td, 0, &g_snStage[k]));
    if (!ok) { failed = true; g_snRtv = 0; Log("lamp seen test: resources failed"); return false; }
    Log("lamp seen test: on");
    return true;
}
static void SeenReset() { memset(g_snDark, 0, sizeof(g_snDark)); for (int i = 0; i < kMaxMap; ++i) g_snFade[i] = 1; for (int k = 0; k < kSeenStages; ++k) g_snStageFrame[k] = 0; }
// is lamp i left out: dark in its last looks (and fading in when it comes back: its light x the fade)
static bool SeenDark(int i) { return i >= 0 && i < g_mapCount && g_snDark[i] >= kSeenDark; }
static float SeenFade(int i)
{
    if (i < 0 || i >= g_mapCount) return 1;
    float& f = g_snFade[i];
    if (f < 1) { float v = f; f = fminf(1.0f, f + 0.17f); return v; }
    return 1;
}
// the results of a look drawn 2+ frames ago (never waits)
static void SeenReadBack(ID3D11DeviceContext* ctx)
{
    if (g_snMapN != g_mapCount) { g_snMapN = g_mapCount; SeenReset(); }
    for (int k = 0; k < kSeenStages; ++k) {
        if (!g_snStageFrame[k] || g_frame + 1 - g_snStageFrame[k] < 2) continue;
        D3D11_MAPPED_SUBRESOURCE m;
        if (ctx->Map(g_snStage[k], 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m) != S_OK) continue;
        const float* v = (const float*)m.pData;
        for (int j = 0; j < g_snStageN[k]; ++j) {
            int i = g_snStageIdx[k][j];
            if (i < 0 || i >= g_mapCount || Dist2(g_map[i].p, g_snStageP[k][j]) > 0.01f) continue;
            if (v[j] < 0.5f) { if (g_snDark[i] < 255) ++g_snDark[i]; }
            else {
                if (g_snDark[i] >= kSeenDark) { g_snFade[i] = 0; ++g_snBack; }   // (back: fades in)
                g_snDark[i] = 0;
            }
        }
        ctx->Unmap(g_snStage[k], 0);
        g_snStageFrame[k] = 0;
    }
}
// the screen rectangle of a sphere (+20 %, as OccRect), clamped to the screen; false: not on it / behind the eye
static bool SeenRect(const float* p, float r, float* q)
{
    float u, v;
    if (!ProjectUV(p, &u, &v)) return false;
    float R[3], U[3], lr = 0, lu = 0;
    for (int j = 0; j < 3; ++j) { R[j] = g_cam[1][j]; U[j] = g_cam[2][j]; lr += R[j] * R[j]; lu += U[j] * U[j]; }
    lr = sqrtf(lr); lu = sqrtf(lu);
    if (lr < 1e-9f || lu < 1e-9f) return false;
    float pr[3], pu[3];
    for (int j = 0; j < 3; ++j) { pr[j] = p[j] + R[j] / lr * r; pu[j] = p[j] + U[j] / lu * r; }
    float u1, v1, u2, v2;
    if (!ProjectUV(pr, &u1, &v1) || !ProjectUV(pu, &u2, &v2)) return false;
    float ru = fabsf(u1 - u) * 1.2f + 0.01f, rv = fabsf(v2 - v) * 1.2f + 0.01f;
    float a0 = u - ru, a1 = u + ru, b0 = v - rv, b1 = v + rv;
    if (a1 <= 0 || a0 >= 1 || b1 <= 0 || b0 >= 1) return false;
    q[0] = a0 < 0 ? 0 : a0; q[1] = b0 < 0 ? 0 : b0; q[2] = a1 > 1 ? 1 : a1; q[3] = b1 > 1 ? 1 : b1;
    return true;
}
// this frame's looks: from the near loop's candidates (g_snCand), the dark ones first, then the rest in turn
static void SeenPick()
{
    g_snN = 0;
    if (!SeenOn() || !g_camKnown || !g_snCandN) return;
    float jx = (float)((g_frame * 37u) % 64u) / 64.0f, jy = (float)((g_frame * 23u + 11u) % 64u) / 64.0f;
    auto add = [&](int c) {
        int i = g_snCand[c];
        float r = g_snCandR[c], q[4];
        float d2 = Dist2(g_map[i].p, g_cam[3]);
        if (d2 < (r + 5) * (r + 5)) { g_snDark[i] = 0; return; }   // (the eye in or by its light: lit, not looked at)
        if (!SeenRect(g_map[i].p, r, q)) { g_snDark[i] = 0; return; }   // (not known: lit)
        float* d = g_snData + 12 * g_snN;
        d[0] = g_map[i].p[0]; d[1] = g_map[i].p[1]; d[2] = g_map[i].p[2]; d[3] = r;
        d[4] = q[0]; d[5] = q[1]; d[6] = q[2]; d[7] = q[3];
        d[8] = LsSlotOf(i); d[9] = jx; d[10] = jy; d[11] = 0;
        g_snIdx[g_snN++] = i;
    };
    int nDark = 0;
    for (int c = 0; c < g_snCandN && g_snN < kSeenN / 2; ++c) if (g_snDark[g_snCand[c]] >= 1) { add(c); ++nDark; }
    unsigned start = g_snCandN > 0 ? g_snRot % (unsigned)g_snCandN : 0;
    int taken = 0;
    for (int j = 0; j < g_snCandN && g_snN < kSeenN; ++j) {
        int c = (int)((start + j) % (unsigned)g_snCandN);
        if (g_snDark[g_snCand[c]] >= 1 && nDark) continue;   // (already in)
        add(c); ++taken;
    }
    g_snRot += (unsigned)(taken > 0 ? taken : 1);
}
// drawn in the lamp pass after the far lamps (depth t17, normals t18, camera record t28 and the lamps' shadow maps bound)
static void SeenDraw(ID3D11DeviceContext* ctx)
{
    if (!g_snN || !g_vsLp || !g_psSeen || !SeenEnsure()) return;
    int k = g_snNext;
    if (g_snStageFrame[k]) return;
    {   // (no shadow maps bound here: the slots left out, the light taken as unshadowed: never wrongly dark)
        ID3D11ShaderResourceView* sm = 0; ctx->PSGetShaderResources(34, 1, &sm);
        if (!sm) for (int j = 0; j < g_snN; ++j) g_snData[12 * j + 8] = -1;
        if (sm) sm->Release();
    }
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_snBuf, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    memcpy(m.pData, g_snData, g_snN * 48);
    ctx->Unmap(g_snBuf, 0);
    ID3D11RenderTargetView* sRt[8] = {}; ID3D11DepthStencilView* sDs = 0;
    ctx->OMGetRenderTargets(8, sRt, &sDs);
    UINT nv = 1; D3D11_VIEWPORT sVp = {}; ctx->RSGetViewports(&nv, &sVp);
    ID3D11VertexShader* sVs = 0; ID3D11InputLayout* sIl = 0; D3D11_PRIMITIVE_TOPOLOGY sTop; ID3D11RasterizerState* sRs = 0;
    ID3D11BlendState* sBl = 0; float sBf[4]; UINT sBm; ID3D11ShaderResourceView* sP = 0;
    ctx->VSGetShader(&sVs, 0, 0); ctx->IAGetInputLayout(&sIl); ctx->IAGetPrimitiveTopology(&sTop); ctx->RSGetState(&sRs);
    ctx->OMGetBlendState(&sBl, sBf, &sBm); ctx->PSGetShaderResources(116, 1, &sP);
    OmSet(ctx, 1, &g_snRtv, 0);
    D3D11_VIEWPORT pv = { 0, 0, (float)kSeenN, 1, 0, 1 };
    ctx->RSSetViewports(1, &pv);
    float zero[4] = {};
    ctx->ClearRenderTargetView(g_snRtv, zero);
    ctx->VSSetShader(g_vsLp, 0, 0);
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    ctx->RSSetState(g_rsNoCull);
    ctx->OMSetBlendState(0, 0, 0xffffffff);
    ctx->PSSetShaderResources(116, 1, &g_snSrv);
    oPSSetShader(ctx, g_psSeen, 0, 0);
    oDrawInstanced(ctx, g_snN, 1, 0, 0);
    ctx->CopyResource(g_snStage[k], g_snTex);
    g_snStageFrame[k] = g_frame + 1;
    g_snStageN[k] = g_snN;
    memcpy(g_snStageIdx[k], g_snIdx, g_snN * sizeof(int));
    for (int j = 0; j < g_snN; ++j) memcpy(g_snStageP[k][j], g_snData + 12 * j, 12);
    g_snNext = (k + 1) % kSeenStages;
    UINT nrt = 0; for (UINT j = 0; j < 8; ++j) if (sRt[j]) nrt = j + 1;
    OmSet(ctx, nrt, sRt, sDs);
    if (nv) ctx->RSSetViewports(1, &sVp);
    ctx->VSSetShader(sVs, 0, 0); ctx->IASetInputLayout(sIl); ctx->IASetPrimitiveTopology(sTop); ctx->RSSetState(sRs);
    ctx->OMSetBlendState(sBl, sBf, sBm); ctx->PSSetShaderResources(116, 1, &sP);
    IUnknown* rel[] = { sVs, sIl, sRs, sBl, sP, sDs, sRt[0], sRt[1], sRt[2], sRt[3], sRt[4], sRt[5], sRt[6], sRt[7] };
    for (int j = 0; j < 14; ++j) if (rel[j]) rel[j]->Release();
}
// 2.2.0-dev.429: the lamps' CPU time (the near loop: every candidate's tests and ranking; the far loop), ms, smoothed
static double g_lcpuNear, g_lcpuFar;
static double LcpuNow() { static LARGE_INTEGER f; if (!f.QuadPart) QueryPerformanceFrequency(&f); LARGE_INTEGER t; QueryPerformanceCounter(&t); return (double)t.QuadPart * 1000.0 / (double)f.QuadPart; }
// 2.2.0-dev.264 (BakeScan, 591; off by default): the surfaces the camera sees, kept for NewLookBake.exe (the lamps' light
// baked into the map: their shadow maps have no ground, the receivers come from here). Every 2nd frame PS_SurfScan
// writes 256 x 128 world points (+ normal) of the frame's depth; read back 2+ frames later (3 staging copies, never
// waits); each point's cell (0.5 m) goes into a table (1 M cells, 16 MB): its place in the cell (8 bits an axis), its
// normal (octahedral, 8 + 8 bits), how often seen. The table is appended to NewLook_bake\scan.bin (blocks: "NLSC", 1,
// cell size, count, then 16 bytes a cell) when 70 % full, every 30 s, and when BakeScan is turned off; then emptied.
// NewLookBake.exe merges the blocks (the same cell seen in many: one).
static const int kScW = 256, kScH = 128, kScStages = 3, kScCap = 1 << 20;
static const float kScCell = 0.5f;
static ID3D11VertexShader* g_vsScan; static ID3D11PixelShader* g_psScan;
static ID3D11Texture2D* g_scTex; static ID3D11RenderTargetView* g_scRtv;
static ID3D11Texture2D* g_scStage[kScStages];
static unsigned g_scStageFrame[kScStages];
static int g_scNext;
static ID3D11Buffer* g_scBuf; static ID3D11ShaderResourceView* g_scSrv;
struct ScCell { unsigned long long key; unsigned short n; unsigned char off[3], hits; unsigned short pad; };
static ScCell* g_scT;
static int g_scN;
static unsigned long long g_scPoints, g_scSaved;
static unsigned g_scBlocks;
static DWORD g_scFlushAt;
static bool g_scWasOn;
static bool SurfScanEnsure()
{
    if (g_scRtv && g_scT) return true;
    static bool failed;
    if (failed) return false;
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = 16; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_SHADER_RESOURCE; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
    sv.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; sv.ViewDimension = D3D11_SRV_DIMENSION_BUFFER; sv.Buffer.NumElements = 1;
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = kScW; td.Height = kScH; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_RENDER_TARGET;
    bool ok = SUCCEEDED(NlBuf(__FILE__, __LINE__, &bd, 0, &g_scBuf)) && SUCCEEDED(g_dev->CreateShaderResourceView(g_scBuf, &sv, &g_scSrv)) &&
              SUCCEEDED(NlTex2D(__FILE__, __LINE__, &td, 0, &g_scTex)) && SUCCEEDED(g_dev->CreateRenderTargetView(g_scTex, 0, &g_scRtv));
    td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    for (int k = 0; ok && k < kScStages; ++k) ok = SUCCEEDED(NlTex2D(__FILE__, __LINE__, &td, 0, &g_scStage[k]));
    if (ok && !g_scT) { g_scT = (ScCell*)calloc(kScCap, sizeof(ScCell)); ok = g_scT != 0; }
    if (!ok) { failed = true; g_scRtv = 0; Log("bake scan: resources failed"); return false; }
    Log("bake scan: on (%d x %d points every 2nd frame, %.2f m cells)", kScW, kScH, kScCell);
    return true;
}
static void SurfScanFlush(const char* why)
{
    if (!g_scT || !g_scN) return;
    char path[MAX_PATH];
    sprintf(path, "%sNewLook_bake", g_dir);
    CreateDirectoryA(path, 0);
    strcat(path, "\\scan.bin");
    FILE* f = fopen(path, "ab");
    if (f) {
        struct { char m[4]; int ver; float cell; int count; } H = { { 'N', 'L', 'S', 'C' }, 1, kScCell, g_scN };
        fwrite(&H, sizeof(H), 1, f);
        int w = 0;
        for (int k = 0; k < kScCap; ++k) if (g_scT[k].key) { fwrite(&g_scT[k], sizeof(ScCell), 1, f); ++w; }
        fclose(f);
        g_scSaved += w; ++g_scBlocks;
        Log("bake scan: %d cells to scan.bin (%s; %u blocks, %llu cells, %llu points so far)", w, why, g_scBlocks, g_scSaved, g_scPoints);
    } else Log("bake scan: cannot write %s", path);
    memset(g_scT, 0, kScCap * sizeof(ScCell));
    g_scN = 0;
}
static void SurfScanAdd(const float* v)
{
    float q = v[3] - 1;
    if (q < 0) return;
    int qi = (int)(q + 0.5f);
    float fx = v[0] / kScCell, fy = v[1] / kScCell, fz = v[2] / kScCell;
    int ix = (int)floorf(fx), iy = (int)floorf(fy), iz = (int)floorf(fz);
    unsigned long long key = ((unsigned long long)(unsigned)(ix + (1 << 20)) & 0x1FFFFF) | (((unsigned long long)(unsigned)(iy + (1 << 20)) & 0x1FFFFF) << 21) |
                             (((unsigned long long)(unsigned)(iz + (1 << 20)) & 0x1FFFFF) << 42) | (1ull << 63);   // (bit 63: never 0)
    unsigned h = (unsigned)((key * 0x9E3779B97F4A7C15ull) >> 44) & (kScCap - 1);
    for (int probe = 0; probe < 64; ++probe, h = (h + 1) & (kScCap - 1)) {
        ScCell& c = g_scT[h];
        if (c.key == key) {
            if (c.hits < 255) {   // (its place in the cell: the average of the points seen)
                float w = 1.0f / (c.hits + 1);
                c.off[0] = (unsigned char)(c.off[0] + ((fx - ix) * 255 - c.off[0]) * w + 0.5f);
                c.off[1] = (unsigned char)(c.off[1] + ((fy - iy) * 255 - c.off[1]) * w + 0.5f);
                c.off[2] = (unsigned char)(c.off[2] + ((fz - iz) * 255 - c.off[2]) * w + 0.5f);
                ++c.hits;
            }
            return;
        }
        if (!c.key) {
            c.key = key; c.n = (unsigned short)qi; c.hits = 1;
            c.off[0] = (unsigned char)((fx - ix) * 255 + 0.5f); c.off[1] = (unsigned char)((fy - iy) * 255 + 0.5f); c.off[2] = (unsigned char)((fz - iz) * 255 + 0.5f);
            ++g_scN;
            return;
        }
    }
}
static void SurfScanDraw(ID3D11DeviceContext* ctx)
{
    bool on = g_p[591].v > 0.5f && g_vsScan && g_psScan && g_dir[0];
    if (!on) { if (g_scWasOn) { SurfScanFlush("turned off"); g_scWasOn = false; } return; }
    if (!SurfScanEnsure()) return;
    if (!g_scWasOn) { g_scWasOn = true; g_scFlushAt = GetTickCount(); }
    // the points of a scan drawn 2+ frames ago
    for (int k = 0; k < kScStages; ++k) {
        if (!g_scStageFrame[k] || g_frame + 1 - g_scStageFrame[k] < 2) continue;
        D3D11_MAPPED_SUBRESOURCE m;
        if (ctx->Map(g_scStage[k], 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m) != S_OK) continue;
        for (int y = 0; y < kScH; ++y) {
            const float* row = (const float*)((const char*)m.pData + y * m.RowPitch);
            for (int x = 0; x < kScW; ++x) if (row[x * 4 + 3] >= 1) { SurfScanAdd(row + x * 4); ++g_scPoints; }
        }
        ctx->Unmap(g_scStage[k], 0);
        g_scStageFrame[k] = 0;
    }
    DWORD now = GetTickCount();
    if (g_scN > kScCap * 7 / 10) { SurfScanFlush("table full"); g_scFlushAt = now; }
    else if (now - g_scFlushAt > 30000) { SurfScanFlush("30 s"); g_scFlushAt = now; }
    if (g_frame & 1) return;
    int k = g_scNext;
    if (g_scStageFrame[k]) return;   // (its last one not read yet)
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_scBuf, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    {   // a new offset in the cells each time (R2 sequence)
        static unsigned n;
        ++n;
        float* d = (float*)m.pData;
        d[0] = fmodf(0.5f + n * 0.7548777f, 1.0f); d[1] = fmodf(0.5f + n * 0.5698403f, 1.0f); d[2] = 120; d[3] = 0;
    }
    ctx->Unmap(g_scBuf, 0);
    ID3D11RenderTargetView* sRt[8] = {}; ID3D11DepthStencilView* sDs = 0;
    ctx->OMGetRenderTargets(8, sRt, &sDs);
    UINT nv = 1; D3D11_VIEWPORT sVp = {}; ctx->RSGetViewports(&nv, &sVp);
    ID3D11VertexShader* sVs = 0; ID3D11InputLayout* sIl = 0; D3D11_PRIMITIVE_TOPOLOGY sTop; ID3D11RasterizerState* sRs = 0;
    ID3D11BlendState* sBl = 0; float sBf[4]; UINT sBm; ID3D11ShaderResourceView* sP = 0;
    ctx->VSGetShader(&sVs, 0, 0); ctx->IAGetInputLayout(&sIl); ctx->IAGetPrimitiveTopology(&sTop); ctx->RSGetState(&sRs);
    ctx->OMGetBlendState(&sBl, sBf, &sBm); ctx->PSGetShaderResources(116, 1, &sP);
    OmSet(ctx, 1, &g_scRtv, 0);
    D3D11_VIEWPORT pv = { 0, 0, (float)kScW, (float)kScH, 0, 1 };
    ctx->RSSetViewports(1, &pv);
    ctx->VSSetShader(g_vsScan, 0, 0);
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->RSSetState(g_rsNoCull);
    ctx->OMSetBlendState(0, 0, 0xffffffff);
    ctx->PSSetShaderResources(116, 1, &g_scSrv);
    oPSSetShader(ctx, g_psScan, 0, 0);
    oDrawInstanced(ctx, 3, 1, 0, 0);
    ctx->CopyResource(g_scStage[k], g_scTex);
    g_scStageFrame[k] = g_frame + 1;
    g_scNext = (k + 1) % kScStages;
    UINT nrt = 0; for (UINT j = 0; j < 8; ++j) if (sRt[j]) nrt = j + 1;
    OmSet(ctx, nrt, sRt, sDs);
    if (nv) ctx->RSSetViewports(1, &sVp);
    ctx->VSSetShader(sVs, 0, 0); ctx->IASetInputLayout(sIl); ctx->IASetPrimitiveTopology(sTop); ctx->RSSetState(sRs);
    ctx->OMSetBlendState(sBl, sBf, sBm); ctx->PSSetShaderResources(116, 1, &sP);
    IUnknown* rel[] = { sVs, sIl, sRs, sBl, sP, sDs, sRt[0], sRt[1], sRt[2], sRt[3], sRt[4], sRt[5], sRt[6], sRt[7] };
    for (int j = 0; j < 14; ++j) if (rel[j]) rel[j]->Release();
}

// how dark a lamp is for having no post (0 lit .. 1 out), eased over ~0.5 s; LampZones off: 0
static float OrphanStep(MapLamp& L)
{
    if (L.orphan && OrphanExempt(L)) { L.orphan = false; --g_orphanN; L.probeEmpty = 0; }   // (2.2.0-dev.264: made never out / always on)
    float target = g_p[500].v > 0.5f && L.orphan ? 1.0f : 0.0f;
    L.orphK += (target - L.orphK) * 0.1f;
    if (fabsf(target - L.orphK) < 0.005f) L.orphK = target;
    return L.orphK;
}

// 2.2.0-dev.167 (PLAN_2.3 step 3, FarGlow 498 / 499): every map lamp that is lit as a glowing point far off (PS_FarGlow);
// the list (place, colour) made every 15 frames on the CPU, all drawn in one instanced draw (the distance, its fading
// in past the far lamps and out at "Far glow: up to", the size on the GPU)
static const int kGlowMax = kMaxMap;   // (2.2.0-dev.452: was 8192)
static ID3D11VertexShader* g_vsGlow; static ID3D11PixelShader* g_psGlow;
static ID3D11VertexShader* g_vsCone; static ID3D11PixelShader* g_psCone;   // (dev.170)
static ID3D11Buffer* g_glowBuf; static ID3D11ShaderResourceView* g_glowSrv;
static float g_glowData[(2 + 3 * kGlowMax) * 4];   // (dev.170: 2 header entries, 3 a lamp)
static int g_glowN, g_glowCones;   // (dev.170: how many of them have a beam)
static int g_glowMap[kGlowMax];     // dev.171: each one's map lamp
static float g_glowWData[kGlowMax]; // dev.171: its weight this frame (t101): 1 not among the near lamps
static ID3D11Buffer* g_glowWBuf; static ID3D11ShaderResourceView* g_glowWSrv;
static unsigned g_glowBuilt;
static void GlowBuild(ID3D11DeviceContext* ctx, float from)
{
    static int lastCount = -1;
    if (g_frame - g_glowBuilt < 15 && g_mapCount == lastCount) return;
    g_glowBuilt = g_frame; lastCount = g_mapCount;
    g_glowN = 0;
    float to = g_p[498].v;
    if (to <= from + 50 || (g_p[499].v <= 0 && (g_p[502].v <= 0 || g_p[501].v < 0.5f)) || !g_vsGlow || !g_psGlow) return;
    if (!g_glowSrv) {
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = sizeof(g_glowData); bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_SHADER_RESOURCE; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
        sv.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; sv.ViewDimension = D3D11_SRV_DIMENSION_BUFFER; sv.Buffer.NumElements = 2 + 3 * kGlowMax;
        D3D11_BUFFER_DESC wd = bd; wd.ByteWidth = kGlowMax * 4;
        D3D11_SHADER_RESOURCE_VIEW_DESC wv = sv; wv.Format = DXGI_FORMAT_R32_FLOAT; wv.Buffer.NumElements = kGlowMax;
        if (FAILED(NlBuf(__FILE__, __LINE__, &wd, 0, &g_glowWBuf)) || FAILED(g_dev->CreateShaderResourceView(g_glowWBuf, &wv, &g_glowWSrv))) { g_glowWBuf = 0; g_glowWSrv = 0; }
        if (!g_glowWSrv || FAILED(NlBuf(__FILE__, __LINE__, &bd, 0, &g_glowBuf)) || FAILED(g_dev->CreateShaderResourceView(g_glowBuf, &sv, &g_glowSrv))) {
            if (g_glowBuf) g_glowBuf->Release();
            g_glowBuf = 0; g_glowSrv = 0; g_p[498].v = 0;
            Log("far glow: buffer failed (off)");
            return;
        }
    }
    float* H = g_glowData;
    H[4] = g_p[502].v * 0.025f; H[5] = floorf(g_p[501].v + 0.5f);   // (dev.170: the far cones; dev.174: 0.05 -> 0.025: far off too strong, the user)
    // dev.174: the far cones follow the near lamps' own beams: "Lamp glow: cone" x "Lamp glow in the air" (to its 0.3 default):
    // whatever makes the near beams fainter makes the far ones fainter too (they were strong far off, faint near, the user)
    H[6] = g_p[453].v * g_p[P_GLOW].v / 0.3f; H[7] = g_p[503].v;   // (dev.175: both in z; w: "Far cones: from")
    // (dev.173: dev.171 put its comment in front of H[2] and H[3] on this one line: both left 0, the screen width 0 made
    // every far beam ~1000 x too wide (its 1.5 px least width in metres), streaks over the map, 12 ms; the far glow strength 0)
    H[0] = 30; H[1] = to; (void)from;   // (dev.171: from 30 m, where the near lamps are not: the weights)
    H[2] = g_p[499].v * 0.15f; H[3] = (float)MainW();   // (dev.167: was x2 and the target's size: big bright discs, the user)
    int cones = 0;
    for (int i = 0; i < g_mapCount && g_glowN < kGlowMax; ++i) {
        const MapLamp& M = g_map[i];
        const Preset* G = M.group >= 0 && M.group < g_presetCount ? &g_presets[M.group] : 0;
        if (G && (G->on < 0.5f || G->glow < 0.5f)) continue;   // (dev.171: nor a group without glow)
        float k = (1 - M.glKnock) * (M.hasObj ? M.propFade : 1) * (1 - M.orphK) * LampBlink(M);   // (2.2.0-dev.450: blinking)
        if (k < 0.3f) continue;
        g_glowMap[g_glowN] = i;
        float col[3];
        LampColour(M, col);
        float mc = fmaxf(fmaxf(col[0], col[1]), col[2]);
        if (mc <= 1e-4f) continue;
        float s = k * sqrtf(fminf(mc, 16.0f)) * 0.5f / mc;   // (the hue; the power counts a little: a dot is a dot)
        float* E = g_glowData + 8 + 12 * g_glowN;
        float rr = LampRad(M);   // (2.2.0-dev.447: its own too)
        E[0] = M.p[0]; E[1] = M.p[1]; E[2] = M.p[2]; E[3] = rr < 4 ? 4.0f : rr > 10 ? 10.0f : rr;   // (the beam's length)
        E[4] = col[0] * s; E[5] = col[1] * s; E[6] = col[2] * s; E[7] = 0;
        E[8] = E[9] = E[10] = E[11] = 0;
        // 2.2.0-dev.511: its own glow in the air (glowSet) at 0, or its own cone x 0: no far cone either (the user: lamps
        // with "glow in air" 0 still had cones from afar)
        bool farBeam = M.cone > 0 && !(M.glowSet && (M.glow <= 0.01f || M.beam <= 0.01f));
        if (farBeam) {   // (dev.170: its beam: the far cones, the point dimmer from behind)
            float y = M.aimYaw * 0.0174533f, pt = (M.aimPitch < -89.9f ? -89.9f : M.aimPitch > 89.9f ? 89.9f : M.aimPitch) * 0.0174533f;
            E[8] = sinf(y) * cosf(pt); E[9] = sinf(pt); E[10] = cosf(y) * cosf(pt);
            E[7] = cosf((M.cone < 80 ? M.cone : 80) * 0.0174533f);
            ++cones;
        }
        ++g_glowN;
    }
    D3D11_MAPPED_SUBRESOURCE m;
    if (g_glowN && SUCCEEDED(ctx->Map(g_glowBuf, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
        memcpy(m.pData, g_glowData, (2 + 3 * g_glowN) * 16);
        ctx->Unmap(g_glowBuf, 0);
    } else g_glowN = 0;
    g_glowCones = cones;
}
// into the lamp light target after the far lamps (its viewport, LightCB at b5, the G-buffer bound)
static void FarGlowDraw(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11ShaderResourceView* camSrv)
{
    if (!g_glowN || !g_glowSrv || !g_vsGlow || !g_psGlow || g_p[498].v <= 0) return;
    ID3D11VertexShader* sVs = 0; ID3D11InputLayout* sIl = 0; D3D11_PRIMITIVE_TOPOLOGY sTop; ID3D11RasterizerState* sRs = 0;
    ID3D11BlendState* sBl = 0; float sBf[4]; UINT sBm; ID3D11ShaderResourceView* sV[2] = {}; ID3D11ShaderResourceView* sP = 0; ID3D11Buffer* sCb = 0;
    ctx->VSGetShader(&sVs, 0, 0); ctx->IAGetInputLayout(&sIl); ctx->IAGetPrimitiveTopology(&sTop); ctx->RSGetState(&sRs);
    ctx->OMGetBlendState(&sBl, sBf, &sBm); ctx->VSGetShaderResources(28, 1, &sV[0]); ctx->VSGetShaderResources(117, 1, &sV[1]); ID3D11ShaderResourceView* sW = 0; ctx->VSGetShaderResources(101, 1, &sW);
    ctx->PSGetShaderResources(117, 1, &sP); ctx->VSGetConstantBuffers(5, 1, &sCb);
    OmSet(ctx, 1, &rtv, 0);
    ctx->VSSetShader(g_vsGlow, 0, 0);
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx->RSSetState(g_rsNoCull);
    ctx->OMSetBlendState(g_blendAir, 0, 0xffffffff);
    ctx->VSSetShaderResources(28, 1, &camSrv);
    ctx->VSSetShaderResources(117, 1, &g_glowSrv);
    ctx->VSSetShaderResources(101, 1, &g_glowWSrv);
    ctx->PSSetShaderResources(117, 1, &g_glowSrv);
    ctx->VSSetConstantBuffers(5, 1, &g_cb);
    oPSSetShader(ctx, g_psGlow, 0, 0);
    oDrawInstanced(ctx, 4, g_glowN, 0, 0);
    if (g_glowCones && g_p[501].v >= 0.5f && g_p[502].v > 0 && g_vsCone && g_psCone) {   // dev.170: the far beams
        ctx->VSSetShader(g_vsCone, 0, 0);
        oPSSetShader(ctx, g_psCone, 0, 0);
        oDrawInstanced(ctx, 4, g_glowN, 0, 0);
    }
    ctx->VSSetShader(sVs, 0, 0); ctx->IASetInputLayout(sIl); ctx->IASetPrimitiveTopology(sTop); ctx->RSSetState(sRs);
    ctx->OMSetBlendState(sBl, sBf, sBm); ctx->VSSetShaderResources(28, 1, &sV[0]); ctx->VSSetShaderResources(117, 1, &sV[1]); ctx->VSSetShaderResources(101, 1, &sW); if (sW) sW->Release();
    ctx->PSSetShaderResources(117, 1, &sP); ctx->VSSetConstantBuffers(5, 1, &sCb);
    IUnknown* rel[] = { sVs, sIl, sRs, sBl, sV[0], sV[1], sP, sCb };
    for (int i = 0; i < 8; ++i) if (rel[i]) rel[i]->Release();
}

// 2.2.0-dev.179 (LampHiddenYield 505): which lamps are hidden. The tiles' depth ranges (PS_TileZ: 8 x 8 pixel blocks of the
// lamp target, nearest / furthest surface, sky) copied to the CPU (3 staging copies, read 2+ frames later, never waited
// for) and kept per 32 x 32 tile: the furthest surface and whether sky is seen. A lamp whose whole light sphere (its
// screen rectangle, a margin round it) lies behind the furthest surface of every tile there is hidden: behind a building.
// Hidden 3 frames in a row: it ranks x0.02 in the list (it gives way to the lamps one sees; still lit if there is room).
static const int kTzStages = 3;
static ID3D11Texture2D* g_tzStage[kTzStages];
static unsigned g_tzFrame[kTzStages];
static UINT g_tzSW[kTzStages], g_tzSH[kTzStages];
static int g_tzNext;
static const int kOccMax = 32768;   // (dev.189: was 4096: 5120 x 1440 is 160 x 45 = 7200 tiles: never read, nothing hidden; 8K: 240 x 135)
static float g_occFar[kOccMax], g_occNear[kOccMax];   // (dev.179: the nearest too: the far lamps with nothing to light)
static unsigned char g_occSky[kOccMax];
static int g_occW, g_occH;
// 2.2.0-dev.435: 4 x 4 tiles' furthest / any sky (the hidden test: a lamp over many tiles told hidden at once; all of
// them read only when it is not)
static float g_occFar4[kOccMax / 16 + 64];
static unsigned char g_occSky4[kOccMax / 16 + 64];
static int g_occW4, g_occH4;
static unsigned g_occAt;   // (the frame read: 0 none)
// 2.2.0-dev.526: the lamp tiles by compute (CS_Tiles, LampTilesCS 788, FL 11): the constants and the depth as the pixel
// shaders have them bound at this point (b5 LightCB, b6 LampCB, t17), this frame's camera record (t28) and the lamps
// (t33); the 6 tile textures and the 8 x 8 blocks' texture as UAVs u0 .. u6; everything unbound again after
static void TilesCS(ID3D11DeviceContext* ctx, ID3D11ShaderResourceView* cam, ID3D11ShaderResourceView* lamps)
{
    ID3D11Buffer* cbs[2] = {};
    ctx->PSGetConstantBuffers(5, 2, cbs);
    ID3D11ShaderResourceView* dep = 0;
    ctx->PSGetShaderResources(17, 1, &dep);
    ctx->CSSetShader(g_csTiles, 0, 0);
    ctx->CSSetConstantBuffers(5, 2, cbs);
    ctx->CSSetShaderResources(17, 1, &dep);
    ctx->CSSetShaderResources(28, 1, &cam);
    ctx->CSSetShaderResources(33, 1, &lamps);
    ctx->CSSetUnorderedAccessViews(0, 7, g_tileUav, 0);
    ctx->Dispatch(g_tileW, g_tileH, 1);
    ID3D11UnorderedAccessView* nu[7] = {};
    ctx->CSSetUnorderedAccessViews(0, 7, nu, 0);
    ID3D11ShaderResourceView* ns = 0;
    ctx->CSSetShaderResources(17, 1, &ns);
    ctx->CSSetShaderResources(28, 1, &ns);
    ctx->CSSetShaderResources(33, 1, &ns);
    ID3D11Buffer* nb[2] = {};
    ctx->CSSetConstantBuffers(5, 2, nb);
    ctx->CSSetShader(0, 0, 0);
    if (cbs[0]) cbs[0]->Release();
    if (cbs[1]) cbs[1]->Release();
    if (dep) dep->Release();
    static bool said;
    if (!said) { said = true; Log("lamp tiles: by compute (CS_Tiles, %ux%u groups)", g_tileW, g_tileH); }
}
static void TzCopy(ID3D11DeviceContext* ctx)
{
    if (g_p[505].v < 0.5f || !g_tileZ.t) return;
    int k = g_tzNext;
    if (g_tzFrame[k]) return;   // (its last copy not read yet)
    UINT w = g_tileW * 4, h = g_tileH * 4;
    if (!g_tzStage[k] || g_tzSW[k] != w || g_tzSH[k] != h) {
        if (g_tzStage[k]) { g_tzStage[k]->Release(); g_tzStage[k] = 0; }
        D3D11_TEXTURE2D_DESC d = {};
        d.Width = w; d.Height = h; d.MipLevels = 1; d.ArraySize = 1; d.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
        d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_STAGING; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_tzStage[k]))) { g_tzStage[k] = 0; return; }
        g_tzSW[k] = w; g_tzSH[k] = h;
    }
    ctx->CopyResource(g_tzStage[k], g_tileZ.t);
    g_tzFrame[k] = g_frame + 1;
    g_tzNext = (k + 1) % kTzStages;
}
static void TzRead(ID3D11DeviceContext* ctx)
{
    unsigned best = 0; int bk = -1;
    for (int k = 0; k < kTzStages; ++k) if (g_tzFrame[k] && g_frame + 1 - g_tzFrame[k] >= 2 && g_tzFrame[k] > best) { best = g_tzFrame[k]; bk = k; }
    if (bk < 0) return;
    D3D11_MAPPED_SUBRESOURCE m;
    if (ctx->Map(g_tzStage[bk], 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m) != S_OK) return;
    int tw = (int)g_tzSW[bk] / 4, th = (int)g_tzSH[bk] / 4;
    if (tw * th <= kOccMax) {
        for (int ty = 0; ty < th; ++ty)
            for (int tx = 0; tx < tw; ++tx) {
                float far_ = 0, near_ = 1e9f; unsigned char sky = 0;
                for (int by = 0; by < 4; ++by) {
                    const float* row = (const float*)((const char*)m.pData + (ty * 4 + by) * m.RowPitch) + tx * 16;
                    for (int bx = 0; bx < 4; ++bx) {
                        const float* z = row + bx * 4;
                        if (z[1] > far_) far_ = z[1];
                        if (z[1] > 0 && z[0] < near_) near_ = z[0];
                        if (z[2] - 2.0f * (float)(int)(z[2] * 0.5f) >= 0.5f) sky = 1;   // (2.2.0-dev.435: fmodf(z, 2) without the call, ~15k a frame)
                    }
                }
                g_occFar[ty * tw + tx] = far_; g_occNear[ty * tw + tx] = near_; g_occSky[ty * tw + tx] = sky;
            }
        g_occW = tw; g_occH = th; g_occAt = g_frame;
        g_occW4 = (tw + 3) / 4; g_occH4 = (th + 3) / 4;   // (2.2.0-dev.435)
        for (int cy = 0; cy < g_occH4; ++cy)
            for (int cx = 0; cx < g_occW4; ++cx) {
                float mx = 0; unsigned char sk = 0;
                for (int ty = cy * 4; ty < cy * 4 + 4 && ty < th; ++ty)
                    for (int tx = cx * 4; tx < cx * 4 + 4 && tx < tw; ++tx) { int t = ty * tw + tx; if (g_occFar[t] > mx) mx = g_occFar[t]; sk |= g_occSky[t]; }
                g_occFar4[cy * g_occW4 + cx] = mx; g_occSky4[cy * g_occW4 + cx] = sk;
            }
    }
    else { static bool said; if (!said) { said = true; Log("hidden lamps: %d x %d tiles, more than %d: not tested", tw, th, kOccMax); } }
    ctx->Unmap(g_tzStage[bk], 0);
    for (int k = 0; k < kTzStages; ++k) if (g_tzFrame[k] && g_tzFrame[k] <= best) g_tzFrame[k] = 0;   // (older ones done with too)
}
// the tiles under a sphere (centre p, radius r) on screen (+20 %): false if it is off the screen / not known
static bool OccRect(const float* p, float r, int* x0o, int* x1o, int* y0o, int* y1o)
{
    if (!g_occAt || g_frame - g_occAt > 10 || !g_occW) return false;
    float u, v;
    if (!ProjectUV(p, &u, &v)) return false;
    float R[3], U[3], lr = 0, lu = 0;
    for (int j = 0; j < 3; ++j) { R[j] = g_cam[1][j]; U[j] = g_cam[2][j]; lr += R[j] * R[j]; lu += U[j] * U[j]; }
    lr = sqrtf(lr); lu = sqrtf(lu);
    if (lr < 1e-9f || lu < 1e-9f) return false;
    float pr[3], pu[3];
    for (int j = 0; j < 3; ++j) { pr[j] = p[j] + R[j] / lr * r; pu[j] = p[j] + U[j] / lu * r; }
    float u1, v1, u2, v2;
    if (!ProjectUV(pr, &u1, &v1) || !ProjectUV(pu, &u2, &v2)) return false;
    float ru = fabsf(u1 - u) * 1.2f + 0.02f, rv = fabsf(v2 - v) * 1.2f + 0.02f;
    float a0 = u - ru, a1 = u + ru, b0 = v - rv, b1 = v + rv;
    if (a1 <= 0 || a0 >= 1 || b1 <= 0 || b0 >= 1) return false;
    *x0o = (int)((a0 < 0 ? 0 : a0) * g_occW); *x1o = (int)((a1 > 0.9999f ? 0.9999f : a1) * g_occW);
    *y0o = (int)((b0 < 0 ? 0 : b0) * g_occH); *y1o = (int)((b1 > 0.9999f ? 0.9999f : b1) * g_occH);
    return true;
}
// dev.179: a far (cheap) lamp with no surface within its sphere on screen (a part of the city not loaded, the open air):
// nothing for it to light (the user: lamps counted over an unloaded district)
static bool OccNothing(const float* p, float r, float d)
{
    if (d < r + 5) return false;
    int x0, x1, y0, y1;
    if (!OccRect(p, r, &x0, &x1, &y0, &y1)) return false;
    float lo = (d - r) / 1.05f - 3, hi = (d + r) * 1.05f + 3;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            int t = y * g_occW + x;
            if (g_occFar[t] > 0 && g_occFar[t] >= lo && g_occNear[t] <= hi) return false;   // (a surface in its range)
        }
    return true;
}
static bool OccHidden(const float* p, float r, float d);
// dev.180: once a frame per lamp: hidden 3 frames in a row (the near list's candidates and the far lamps alike)
static bool OccStep(MapLamp& M, const float* p, float r, float d)
{
    if (M.occAt != g_frame) {
        M.occAt = g_frame;
        if (OccHidden(p, r, d)) { if (M.occN < 255) ++M.occN; } else M.occN = 0;
    }
    return M.occN >= 3;
}
// is the sphere (centre p, radius r, d from the eye) behind everything on screen where it would be?
static bool OccHidden(const float* p, float r, float d)
{
    if (!g_occAt || g_frame - g_occAt > 10 || d < r + 5 || !g_occW) return false;
    float u, v;
    if (!ProjectUV(p, &u, &v)) return false;
    float R[3], U[3], lr = 0, lu = 0;
    for (int j = 0; j < 3; ++j) { R[j] = g_cam[1][j]; U[j] = g_cam[2][j]; lr += R[j] * R[j]; lu += U[j] * U[j]; }
    lr = sqrtf(lr); lu = sqrtf(lu);
    if (lr < 1e-9f || lu < 1e-9f) return false;
    float pr[3], pu[3];
    for (int j = 0; j < 3; ++j) { pr[j] = p[j] + R[j] / lr * r; pu[j] = p[j] + U[j] / lu * r; }
    float u1, v1, u2, v2;
    if (!ProjectUV(pr, &u1, &v1) || !ProjectUV(pu, &u2, &v2)) return false;
    float ru = fabsf(u1 - u) * 1.2f + 0.02f, rv = fabsf(v2 - v) * 1.2f + 0.02f;
    float a0 = u - ru, a1 = u + ru, b0 = v - rv, b1 = v + rv;
    if (a1 <= 0 || a0 >= 1 || b1 <= 0 || b0 >= 1) return false;   // (off the screen: the view test's)
    int x0 = (int)((a0 < 0 ? 0 : a0) * g_occW), x1 = (int)((a1 > 0.9999f ? 0.9999f : a1) * g_occW);
    int y0 = (int)((b0 < 0 ? 0 : b0) * g_occH), y1 = (int)((b1 > 0.9999f ? 0.9999f : b1) * g_occH);
    // (2.2.0-dev.435: hidden = every tile's furthest under th and no sky; the 4 x 4 cells first (they cover the rectangle:
    // all under th there: hidden for sure); else the tiles, out at the first that is not: the same answer, sooner)
    float th = (d - r - 3) / 1.05f;
    if ((y1 - y0 + 1) * (x1 - x0 + 1) > 16 && g_occW4) {
        bool all = true;
        for (int y = y0 >> 2; y <= y1 >> 2 && all; ++y)
            for (int x = x0 >> 2; x <= x1 >> 2; ++x) { int c = y * g_occW4 + x; if (g_occSky4[c] || g_occFar4[c] >= th) { all = false; break; } }
        if (all) return true;
    }
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            int t = y * g_occW + x;
            if (g_occSky[t] || g_occFar[t] >= th) return false;
        }
    return true;
}

// 2.2.0-dev.177 (LampDebug 504): each map lamp's state this frame, for the debug dots (LampDbgFill, trafficviz.inc):
// 0 not looked at (out of reach / view), 1 in the list (full light), 2 the far lamps (cheap), 3 cut (in reach and view, no
// room in the list), 4 out (knocked down, no post: LampZones)
static unsigned char g_lampSt[kMaxMap];
// 2.2.0-dev.426: why a cut lamp (yellow) got no cheap light either: 0 given it / not looked at, 1 zone channel, 2 off group,
// 3 beyond the far reach, 4 near (under 30 m), 5 out of the view, 6 knocked / faded, 7 nothing to light (OccNothing), 8 hidden
static unsigned char g_lampFarWhy[kMaxMap];
static int g_carHid, g_carOut;   // 2.2.0-dev.190: car lights left out: hidden behind the scene / out of the view
static int g_carLit, g_lampCutN, g_farNothing, g_nearBandN; static bool g_midOff;
static volatile LONG g_lampMapReq;   // 2.2.0-dev.186: Shift+U: the lamps' map from above (LampMapPng)
static bool LampDbgOn() { return g_p[504].v > 0.5f || g_lampMapReq; }
// 2.2.0-dev.428 (LampGraph 712, lampgraph.inc): the states counted every frame for the graph: all with a dot, green, yellow, red, blue
static bool LampGraphOn() { return g_p[712].v > 0.5f; }
// 2.2.0-dev.432: how far from the eye a list lamp's light can fall: the green reach, the yellow tier's (714), the groups'
// own reach, + the biggest radius (the Lamps', the groups'). The shaders' P7.z (was LampReach + LampRadius: the yellow
// tier lit nothing, the user: a band with no light between green and red)
static float LampReachAll()
{
    float rr = g_p[P_LAMP_RADIUS].v, lr = fmaxf(g_p[P_LAMP_REACH].v, g_p[714].v);
    if (g_lampRadMax > rr) rr = g_lampRadMax;   // (2.2.0-dev.447: the lamps' own)
    for (int q = 0; q < g_presetCount; ++q) {
        const Preset& P = g_presets[q];
        if (P.on < 0.5f) continue;
        if (P.radius > rr) rr = P.radius;
        if (P.reach > 0 && P.reach + (P.radius > 0 ? P.radius : g_p[P_LAMP_RADIUS].v) > lr) lr = P.reach + (P.radius > 0 ? P.radius : g_p[P_LAMP_RADIUS].v);
    }
    return lr + rr;
}
static int g_lgNow[5]; static unsigned g_lgFrame;
static bool KnockDbgOn() { return g_p[624].v > 0.5f; }   // 2.2.0-dev.343 (LampKnockDebug: trafficviz.inc KnockDbgFill)
static void WritePng(const char* path, const unsigned char* rgb, int w, int h);
// 2.2.0-dev.186: the map lamps round the camera seen from above, the view up the picture (NewLook_capture\lamps_150m.png,
// lamps_600m.png): the camera in the middle, its view's sides (white), rings every 50 m (150 m) / 200 m (600 m), each lamp
// LampsUpload looked at in the debug dots' colours; a lamp in the list (full light) out of the view: cyan
// 2.2.0-dev.187: the lamps' states for the lamp map page (maplink: GET /state live while "Debug: lamp state" is on, 4 times
// a second; GET /shot the last Shift+U, also NewLook_capture\\lamps_state.json): {"cam":[x,y,z],"fwd":[x,z],"half":rad,
// "l":[[x,z,state,index],...]}, state as the dots (1 list, 2 far, 3 cut, 4 out, 5 hidden, 6 in the list but out of the view)
static SRWLOCK g_lsLock = SRWLOCK_INIT;
static char* g_lsLive; static int g_lsLiveN; static char* g_lsShot; static int g_lsShotN;
static DWORD g_lsNext;
static void LampFlatView(float& fx, float& fz, float& rx, float& rz, float& half)
{
    float f[3], l[3], r[3];
    CamRay(0.5f, 0.5f, f); CamRay(0.0f, 0.5f, l); CamRay(1.0f, 0.5f, r);
    fx = f[0]; fz = f[2]; float fl = sqrtf(fx * fx + fz * fz);
    if (fl < 1e-4f) { fx = 0; fz = 1; } else { fx /= fl; fz /= fl; }
    rx = r[0] - l[0]; rz = r[2] - l[2]; float rl = sqrtf(rx * rx + rz * rz);
    if (rl < 1e-6f) { rx = fz; rz = -fx; } else { rx /= rl; rz /= rl; }
    float lx = l[0] * rx + l[2] * rz, lf = l[0] * fx + l[2] * fz;
    half = atan2f(fabsf(lx), lf > 1e-4f ? lf : 1e-4f);
}
static void LampStateSnap(bool shot)
{
    float fx, fz, rx, rz, half;
    LampFlatView(fx, fz, rx, rz, half);
    int cnt = 0;
    for (int i = 0; i < g_mapCount; ++i) if (g_lampSt[i] && g_lampSt[i] <= 5) ++cnt;
    int cap = 512 + cnt * 48;
    char* b = (char*)malloc(cap);
    if (!b) return;
    int p = _snprintf(b, cap, "{\"t\": %lu, \"shot\": %d, \"version\": \"%s\", \"cam\": [%.2f, %.2f, %.2f], \"fwd\": [%.4f, %.4f], \"half\": %.4f, \"margin\": %.4f, \"carLit\": %d, \"l\": [",
                      GetTickCount(), shot ? 1 : 0, NL_VERSION, g_cam[3][0], g_cam[3][1], g_cam[3][2], fx, fz, half, g_p[512].v * 0.0174533f, g_carLit);
    bool first = true;
    for (int i = 0; i < g_mapCount && p < cap - 64; ++i) {
        int st = g_lampSt[i];
        if (!st || st > 5) continue;
        if (st == 1) {
            float ex = g_map[i].p[0] - g_cam[3][0], ez = g_map[i].p[2] - g_cam[3][2];
            float px = ex * rx + ez * rz, py = ex * fx + ez * fz;
            if (!(py > 0 && atan2f(fabsf(px), py) <= half)) st = 6;
        }
        p += _snprintf(b + p, cap - p, "%s[%.1f,%.1f,%d,%d]", first ? "" : ",", g_map[i].p[0], g_map[i].p[2], st, i);
        first = false;
    }
    p += _snprintf(b + p, cap - p, "]}");
    if (p >= cap) p = cap - 1;
    AcquireSRWLockExclusive(&g_lsLock);
    char*& d = shot ? g_lsShot : g_lsLive; int& dn = shot ? g_lsShotN : g_lsLiveN;
    free(d); d = b; dn = p;
    ReleaseSRWLockExclusive(&g_lsLock);
    if (shot) {
        char path[MAX_PATH]; sprintf(path, "%sNewLook_capture\\lamps_state.json", g_dir);
        if (FILE* f = fopen(path, "wb")) { fwrite(b, 1, p, f); fclose(f); }
    }
}
// for maplink's thread: a copy (free it)
static char* LampStateCopy(bool shot, int& n)
{
    AcquireSRWLockShared(&g_lsLock);
    const char* s = shot ? g_lsShot : g_lsLive; n = shot ? g_lsShotN : g_lsLiveN;
    char* b = s ? (char*)malloc(n + 1) : 0;
    if (b) memcpy(b, s, n);
    ReleaseSRWLockShared(&g_lsLock);
    if (!b) n = 0;
    return b;
}
static void LampMapPng()
{
    float f[3], l[3], r[3];
    CamRay(0.5f, 0.5f, f); CamRay(0.0f, 0.5f, l); CamRay(1.0f, 0.5f, r);
    float fx = f[0], fz = f[2], fl = sqrtf(fx * fx + fz * fz);
    if (fl < 1e-4f) { fx = 0; fz = 1; } else { fx /= fl; fz /= fl; }
    float rx = r[0] - l[0], rz = r[2] - l[2], rl = sqrtf(rx * rx + rz * rz);
    if (rl < 1e-6f) { rx = fz; rz = -fx; } else { rx /= rl; rz /= rl; }
    // the view's half angle across (from above)
    float lx = l[0] * rx + l[2] * rz, lf = l[0] * fx + l[2] * fz;
    float half = atan2f(fabsf(lx), lf > 1e-4f ? lf : 1e-4f);
    const int W = 1024;
    unsigned char* img = (unsigned char*)malloc(W * W * 3);
    if (!img) return;
    char dir[MAX_PATH]; sprintf(dir, "%sNewLook_capture", g_dir); CreateDirectoryA(dir, 0);
    static const unsigned char kC[7][3] = { { 0, 0, 0 }, { 50, 255, 80 }, { 255, 40, 25 }, { 255, 215, 25 },   /* (dev.187: 2 red, 3 yellow as the dots since dev.183; dev.186 had them the old way) */ { 140, 140, 140 }, { 64, 128, 255 }, { 0, 255, 255 } };
    for (int pass = 0; pass < 2; ++pass) {
        float R = pass ? 600.0f : 150.0f, ring = pass ? 200.0f : 50.0f, sc = (W / 2 - 8) / R;
        for (int k = 0; k < W * W * 3; ++k) img[k] = 18;
        // rings
        for (int y = 0; y < W; ++y) for (int x = 0; x < W; ++x) {
            float dx = (x - W / 2) / sc, dy = (W / 2 - y) / sc, d = sqrtf(dx * dx + dy * dy);
            float m = fmodf(d, ring);
            if (d <= R && (m < 0.6f / sc * 1.5f || ring - m < 0.6f / sc * 1.5f)) { unsigned char* q = img + (y * W + x) * 3; q[0] = q[1] = q[2] = 55; }
            // the view's sides
            float a = atan2f(fabsf(dx), dy);
            if (dy > 0 && fabsf(a - half) * d * sc < 1.2f && d <= R) { unsigned char* q = img + (y * W + x) * 3; q[0] = q[1] = q[2] = 230; }
        }
        int inV = 0, outV = 0;
        for (int i = 0; i < g_mapCount; ++i) {
            int st = g_lampSt[i];
            if (!st || st > 5) continue;
            float ex = g_map[i].p[0] - g_cam[3][0], ez = g_map[i].p[2] - g_cam[3][2];
            float px = ex * rx + ez * rz, py = ex * fx + ez * fz;
            int ci = st;
            if (st == 1) {
                float a = atan2f(fabsf(px), py);
                bool in = py > 0 && a <= half;
                if (!in) ci = 6;
                if (pass == 0) { if (in) ++inV; else ++outV; }
            }
            int cx = W / 2 + (int)(px * sc), cy = W / 2 - (int)(py * sc);
            int rad = st == 1 ? 3 : 2;
            for (int yy = cy - rad; yy <= cy + rad; ++yy) for (int xx = cx - rad; xx <= cx + rad; ++xx)
                if (xx >= 0 && xx < W && yy >= 0 && yy < W) { unsigned char* q = img + (yy * W + xx) * 3; q[0] = kC[ci][0]; q[1] = kC[ci][1]; q[2] = kC[ci][2]; }
        }
        for (int yy = W / 2 - 5; yy <= W / 2 + 5; ++yy) for (int xx = W / 2 - 5; xx <= W / 2 + 5; ++xx) { unsigned char* q = img + (yy * W + xx) * 3; q[0] = 255; q[1] = 0; q[2] = 255; }
        char path[MAX_PATH]; sprintf(path, "%s\\lamps_%dm.png", dir, (int)R);
        WritePng(path, img, W, W);
        if (pass == 0) Log("lamp map: %s (full light: %d in the view, %d out of it, cyan; + %d car lights, %d hidden, %d out of the view)", path, inV, outV, g_carLit, g_carHid, g_carOut);
    }
    free(img);
}
static void BakeTick(ID3D11DeviceContext* ctx, LampCB& lc);   // 2.2.0-dev.267 (bake.inc): the baked light's table, its constants
static int g_bkLive;   // (bake.inc: 1 while the bake is read this frame; dev.268: here, for the lamp slots and the lamp pass)
static void BakeKnocked(const MapLamp& M);                    // (a baked lamp out or dimmed now: its sphere live)
// 2.2.0-dev.334: the lamp editor's dots by screen cell. PS_Editor read every lamp whose LIGHT reached the pixel's tile
// (tens of lamps a pixel, ~2.5 ms at 2560x1440) to draw dots of at most ~16 px. Now each 64 x 36 cell lists the lamps
// whose dot can touch it (t31 / t32: 256 bits, as the light tiles); a lamp the CPU cannot place (a car's) goes in all.
static const UINT kEdW = 64, kEdH = 36;
static ID3D11Texture2D* g_edTex[2];
static ID3D11ShaderResourceView* g_edSrv[2];
static unsigned g_edFrame;   // frame + 1 the cells were made
static void EdDotBins(ID3D11DeviceContext* ctx, int n, const float (*pos)[4], const int* map)
{
    static bool failed;
    if (failed) return;
    if (!g_edTex[0]) {
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = kEdW; td.Height = kEdH; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R32G32B32A32_UINT;
        td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        for (int k = 0; k < 2; ++k)
            if (FAILED(NlTex2D(__FILE__, __LINE__, &td, 0, &g_edTex[k])) || FAILED(g_dev->CreateShaderResourceView(g_edTex[k], 0, &g_edSrv[k]))) {
                failed = true; Log("lamp editor: dot cells not made"); return;
            }
    }
    static UINT bins[2][kEdH][kEdW][4];
    memset(bins, 0, sizeof(bins));
    float ru = 20.0f / 2560.0f, aspect = g_bbH ? (float)g_bbW / (float)g_bbH : 1.78f, rv = ru * aspect * 2.0f;   // (a dot: <= 16 px of a 2560 wide picture; v: the 2x taller render too)
    for (int k = 0; k < n && k < 256; ++k) {
        int x0 = 0, x1 = kEdW - 1, y0 = 0, y1 = kEdH - 1;
        if (map[k] != -2) {
            float u, v;
            if (!ProjectUV(pos[k], &u, &v)) continue;   // behind the camera: no dot
            if (u + ru < 0 || u - ru > 1 || v + rv < 0 || v - rv > 1) continue;
            x0 = (int)floorf((u - ru) * kEdW); x1 = (int)floorf((u + ru) * kEdW);
            y0 = (int)floorf((v - rv) * kEdH); y1 = (int)floorf((v + rv) * kEdH);
            x0 = x0 < 0 ? 0 : x0; y0 = y0 < 0 ? 0 : y0; x1 = x1 >= (int)kEdW ? kEdW - 1 : x1; y1 = y1 >= (int)kEdH ? kEdH - 1 : y1;
        }
        UINT bit = 1u << (k & 31);
        int w = k >> 5;
        for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) bins[w >> 2][y][x][w & 3] |= bit;
    }
    for (int t = 0; t < 2; ++t) ctx->UpdateSubresource(g_edTex[t], 0, 0, bins[t], kEdW * 16, 0);
    g_edFrame = g_frame + 1;
}
static int LampsUpload(ID3D11DeviceContext* ctx)
{
    if (!g_cbLamp) {
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = (sizeof(LampCB) + 15) & ~15;
        bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(NlBuf(__FILE__, __LINE__, &bd, 0, &g_cbLamp))) return 0;
    }
    if (!g_lampBuf) {
        D3D11_BUFFER_DESC lb = {};
        lb.ByteWidth = kLampsUp * 5 * 16;   // (2.2.0-dev.13: 5 entries a lamp)
        lb.Usage = D3D11_USAGE_DYNAMIC; lb.BindFlags = D3D11_BIND_SHADER_RESOURCE; lb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
        sv.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; sv.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        sv.Buffer.FirstElement = 0; sv.Buffer.NumElements = kLampsUp * 5;
        if (FAILED(NlBuf(__FILE__, __LINE__, &lb, 0, &g_lampBuf)) || FAILED(g_dev->CreateShaderResourceView(g_lampBuf, &sv, &g_lampSrv))) {
            if (g_lampBuf) g_lampBuf->Release();
            g_lampBuf = 0; g_lampSrv = 0;
            Log("lamp buffer failed");
            return 0;
        }
    }
    LampCB lc;
    static float s_dead[32][4];   // 2.2.0-dev.140: the knocked-down lamps' editor dots (position, colour packed)
    static int s_deadN;
    memset(&lc, 0, sizeof(lc));
    static float upPos[kLampsUp][4], upCol[kLampsUp][4];
    int n = 0;
    static int upChan[kLampsUp];   // zone channel of every lamp sent
    static int upMap[kLampsUp];    // its map index (-1: a found lamp, -2: a car's light)
    static float upX[kLampsUp][4], upD[kLampsUp][4], upLo[kLampsUp][3], upA[kLampsUp][4];   // upA (2.2.0-dev.13): a shape's half width, half height   // upLo: a car light's place on its car (fix pass)   // radius / car flag, a spot's direction and cone
    static float upScore[kLampsUp];
    static int upPrio[kLampsUp];   // 2.2.0-dev.79: its group's priority (0 never cut, 1 last .. 5 first)
    static float upRank[kLampsUp];  // 2.2.0-dev.80: for LampFullCount: its light here x how much of the view it lights x priority
    static bool upStat[kLampsUp];   // 2.2.0-dev.80: its group's static shadows
    static bool upYel[kLampsUp];    // 2.2.0-dev.431: beyond its green reach (LampReach / the group's): the list's yellow tier
    int src = 2;   // (1.92: the map only; LampSource no longer used)
    int cap = (int)(g_p[P_LAMP_MAX].v + 0.5f);   // (1.39: the most lamps a frame)
    cap = cap < 8 ? 8 : cap > kLampsUp ? kLampsUp : cap;
    LampGroupSync();
    { static bool s_exp; if (!s_exp && g_presetCount && g_mapCount) { s_exp = true; BakeExport(); } }   // (2.2.0-dev.264: NewLookBake.exe's lamps at the start too)
    PropTick();
    {   // 2.2.0-dev.47 (the log)
        static unsigned logAt;
        if (g_frame - logAt >= 900) {
            logAt = g_frame;
            Log("lamps at the game's: its lamp draws %u a frame, no data %u, matched (as given / + camera / its matrix) %u %u %u, seen up to %.0f m, ours dark %u, camera offset %.1f %.1f %.1f; far lamps %d",
                g_glDrawsLast, g_glNoData, g_glVotes[0], g_glVotes[1], g_glVotes[2], g_glFar, g_glDark, g_glCorr[0], g_glCorr[1], g_glCorr[2], g_farN);
            g_glNoData = 0; g_glVotes[0] = g_glVotes[1] = g_glVotes[2] = 0;
        }
        g_glDark = 0;
    }
    MapGridBuild();
    if (g_camKnown) {
        float radius = g_p[P_LAMP_RADIUS].v;
        float reach = g_p[P_LAMP_REACH].v + radius;
        static float score[kLampsUp];
        // the view (from the camera record, a few frames old: a wide margin; the tiles are cut exactly on the GPU)
        float fwd[3], cr[3], cosView = 1;
        CamRay(0.5f, 0.5f, fwd);
        for (int c = 0; c < 4; ++c) { CamRay((float)(c & 1), (float)(c >> 1), cr); float d = DOT3(fwd, cr); if (d < cosView) cosView = d; }
        float viewAng = acosf(cosView < -1 ? -1 : cosView) + g_p[512].v * 0.0174533f;   // + LampViewMargin (512, dev.188; was 20 degrees fixed)
        LampProbeReadBack(ctx);         // 2.2.0-dev.167 (LampZones)
        LampProbePick(fwd, viewAng);
        SeenReadBack(ctx);              // 2.2.0-dev.429 (LampSeenCull)
        g_snCandN = 0; g_snCut = 0;
        bool seenOn = SeenOn();
        GlowBuild(ctx, g_p[457].v > 0 ? g_p[457].v * 0.85f : reach);   // 2.2.0-dev.167 (FarGlow): from where the far lamps end
        bool farOn = g_p[457].v > 0 && g_vsFar && g_psFar && g_lampUse > 0;   // 2.2.0-dev.51
        int total = (src >= 1 ? g_mapCount : 0) + (src <= 1 ? g_lampCount : 0);
        if (src >= 1) GlCarHitTick();   // (2.2.0-dev.110)
        s_deadN = 0;   // (2.2.0-dev.140)
        bool dbg = LampDbgOn() || LampGraphOn();   // (2.2.0-dev.428: the graph needs the states too)
        if (dbg) memset(g_lampSt, 0, g_mapCount);
        bool yield = g_p[505].v > 0.5f && g_viewR != 24;   // 2.2.0-dev.179 (dev.206: off in the lamp editor: lamps behind walls stay lit there, the user)
        // 2.2.0-dev.181: the distance bands (in the near loop); last frame's count of lamps in the near band
        static int s_nearBandLast;
        float bandNear = g_p[506].v, bandMid = g_p[507].v > bandNear ? g_p[507].v : bandNear;
        bool midOff = g_p[508].v >= 1 && s_nearBandLast > (int)g_p[508].v;
        int nearBandN = 0;
        bool distOnly = g_p[509].v > 0.5f;   // 2.2.0-dev.182
        if (yield) TzRead(ctx);
        int hiddenN = 0;
        double tNear0 = LcpuNow();   // (2.2.0-dev.429)
        for (int i = 0; i < total; ++i) {
            bool fromMap = src >= 1 && i < g_mapCount;
            const float* pp;
            float col[3];
            float mpos[3];
            const Preset* G = fromMap && g_map[i].group >= 0 && g_map[i].group < g_presetCount ? &g_presets[g_map[i].group] : 0;
            if (G && G->on < 0.5f) continue;   // (1.39: its group off)
            bool lampAlways = fromMap && (g_map[i].always || (G && G->on > 1.5f));   // 2.2.0-dev.213: always on (tunnels)
            if (g_lampDayOff && !lampAlways) continue;   // (full day: only those)
            if (fromMap) {
                float gk = GlKnockStep(g_map[i]);   // 2.2.0-dev.47: the game's own lamp here gone: knocked down
                float k = PropLight(g_map[i], mpos) * gk;   // a knocked-down post's lamp goes out
                k *= 1 - OrphanStep(g_map[i]);   // 2.2.0-dev.167 (LampZones): nothing of the game's there
                if (g_map[i].baked && k < 0.98f) BakeKnocked(g_map[i]);   // 2.2.0-dev.267: its baked light wrong now: live round it
                // 2.2.0-dev.140: a knocked-down lamp is not sent at all (no light, shadow map, glow; the user: no load from
                // them): in the lamp editor only its dot (LampCB.dead, PS_Editor), it can still be seen, picked, Ctrl+B.
                // Before (dev.53 / dev.80) it stayed in the list at 3 %: its light and shadow map still drawn
                if (k < 0.01f) {
                    if (dbg && Dist2(mpos, g_cam[3]) < reach * reach) g_lampSt[i] = 4;
                    if (g_viewR == 24 && s_deadN < 32 && Dist2(mpos, g_cam[3]) < (g_p[P_LAMP_REACH].v + 2) * (g_p[P_LAMP_REACH].v + 2)) {
                        LampColour(g_map[i], col);
                        float mc = fmaxf(fmaxf(col[0], col[1]), fmaxf(col[2], 1e-6f));
                        float* D = s_dead[s_deadN++];
                        D[0] = mpos[0]; D[1] = mpos[1]; D[2] = mpos[2];
                        D[3] = floorf(col[0] / mc * 255) + 256.0f * floorf(col[1] / mc * 255) + 65536.0f * floorf(col[2] / mc * 255);
                    }
                    continue;
                }
                k *= LampBlink(g_map[i]);   // 2.2.0-dev.450: blinking (kept in the list when dark: its slot, its shadow map stay)
                pp = mpos;
                LampColour(g_map[i], col);
                for (int j = 0; j < 3; ++j) col[j] *= k;
            }
            else {
                const Lamp& L = g_lamps[src >= 1 ? i - g_mapCount : i];
                if (L.hits < 3) continue;   // seen a few times: not a passing glint
                if (src == 1 && LampInMap(i - g_mapCount, L.p, 0)) continue;   // (2.2.0-dev.438: cached 8 frames)
                pp = L.p;
                float fade = L.hits < 8 ? L.hits / 8.0f : 1.0f;
                for (int j = 0; j < 3; ++j) col[j] = L.c[j] * fade;
            }
            float gRad = fromMap && g_map[i].rad > 0 ? g_map[i].rad : G && G->radius > 0 ? G->radius : radius, gReach = G && G->reach > 0 ? G->reach + gRad : reach;   // (its group's own; 2.2.0-dev.447: its own)
            float d2 = Dist2(pp, g_cam[3]);
            // 2.2.0-dev.431 (LampCutFarReach 714, the yellow tier): map lamps past their green reach (LampReach / the group's)
            // up to 714 are candidates too, ranked after every green one, the nearest first (the list's room left over;
            // the user: green - yellow - red outwards, not green - red - yellow - red)
            float yReach = fromMap ? fmaxf(gReach, g_p[714].v) : gReach;
            if (d2 > yReach * yReach) continue;
            float dist = sqrtf(d2);
            if (farOn && fromMap) {   // 2.2.0-dev.51: the far lamps take over over the last 25 m
                float nf = (yReach - dist) / 25;
                if (nf < 0.01f) continue;
                if (nf < 1) for (int j = 0; j < 3; ++j) col[j] *= nf;
            }
            // 2.2.0-dev.80: how far its light really goes (to LampCutoff: beyond it the shaders leave it out, PS_Tiles)
            float lRad = gRad;
            if (g_p[469].v > 0) {
                float mc = col[0] > col[1] ? col[0] : col[1]; mc = mc > col[2] ? mc : col[2];
                mc *= g_p[P_LAMP_DAY].v > 1 ? g_p[P_LAMP_DAY].v : 1.0f;
                float rc = sqrtf(fmaxf(mc / g_p[469].v - 0.25f, 1e-4f));
                if (rc < lRad) lRad = rc;
            }
            bool glowOn = !(G && G->glow < 0.5f);
            float vRad = glowOn ? gRad : lRad;   // (its glow in the air: the old sphere)
            // 2.2.0-dev.186 (LampOutOfView 511): a lamp whose centre is out of the view counts with its sphere this many
            // times as big: behind the camera only its light's near part can reach what one sees (the user: the lamps
            // behind loaded as far as those ahead). dev.185 and before: every lamp within its sphere's radius, all round
            float oRad = vRad * g_p[511].v;
            if (dist > 0.5f) {
                float rel[3] = { (pp[0] - g_cam[3][0]) / dist, (pp[1] - g_cam[3][1]) / dist, (pp[2] - g_cam[3][2]) / dist };
                float c = DOT3(fwd, rel);
                float ang = acosf(c > 1 ? 1 : c < -1 ? -1 : c);
                float rr = ang <= viewAng ? vRad : oRad;
                if (dist > rr + 2 && ang > viewAng + asinf(rr < dist ? rr / dist : 1.0f)) continue;   // its light sphere is out of view: not sent
            }
            // 2.2.0-dev.179: its rank: how much of the view it lights (its reach's share: lRad^2 / (d^2 + lRad^2)) x the root
            // of its brightness; was brightness / d^2: a very bright group far off (153) outranked the lamps right here
            float sc = sqrtf(Lum3(col)) * lRad * lRad / (d2 + lRad * lRad);
            // its light sphere hidden behind the scene 3 frames in a row: it gives way. dev.180: the sphere tested is 3/4 of
            // its light's own reach (lRad; dev.179: the glow's radius, 60 m: its rectangle took in the sky over the
            // building almost always: lamps behind a wall stayed in, the user); its outer quarter lights ~1/5 at most
            bool hid = false;
            // 2.2.0-dev.430: priority 0 (its own or its group's): never out: not hidden, not left out dark (the user: a few
            // places need it); was: only never cut by the list's size
            bool keepOn = fromMap && (g_map[i].prio >= 0 ? g_map[i].prio : G ? (int)(G->prio + 0.5f) : 2) <= 0;
            // (dev.184: and at most "Hidden test: sphere up to" (510, 15 m): a 45 m sphere (the lamps' radius 60) was almost
            // never behind anything on screen, the user: "a short check". A lamp cut so still gets the cheap light past 30 m)
            if (yield && fromMap && !keepOn) { hid = OccStep(g_map[i], pp, fmaxf(fminf(fminf(vRad, lRad) * 0.75f, g_p[510].v), 3.0f), dist); if (hid) { ++hiddenN; if (dbg) g_lampSt[i] = 5; continue; } }   // (dev.185: hidden: out of the list altogether; dev.179-184 only ranked it last: with room left it kept its full light, the user)
            if (seenOn && fromMap && !keepOn) {   // 2.2.0-dev.429 (LampSeenCull): looked at on the screen; dark: left out (blue), lit again: fades in
                if (g_snCandN < kMaxMap) { g_snCand[g_snCandN] = i; g_snCandR[g_snCandN] = lRad; ++g_snCandN; }
                if (SeenDark(i)) { ++g_snCut; if (dbg) g_lampSt[i] = 5; continue; }
                float fd = SeenFade(i);
                if (fd < 1) { for (int j = 0; j < 3; ++j) col[j] *= fd; sc *= fd; }
            }
            int prio = fromMap && g_map[i].prio >= 0 ? g_map[i].prio : G ? (int)(G->prio + 0.5f) : 2;   // (2.2.0-dev.87: its own first)
            sc *= prio <= 0 ? 1e6f : 2.0f / (float)(1 << prio);   // (2.2.0-dev.79: 1 x1, 2 x0.5, 3 x0.25 ..; 0 always kept)
            // 2.2.0-dev.181: the bands (the user: "it guesses which to cut"): every lamp within the near band (506, 80 m)
            // before any in the middle band (to 507, 250 m), those before any further off; the rank orders them within
            // a band only. The middle band left to the cheap lamps when the near band had more than 508 last frame
            if (distOnly) {   // 2.2.0-dev.182 (509): the nearest first, those hidden behind the scene after all the seen ones; no priority, no brightness
                sc = (hid ? 1.0f : 100000.0f) / (dist + 1);
                if (!hid && dist < bandNear && fromMap) ++nearBandN;
            }
            else if (prio > 0) {
                float tb = hid ? 0.0f : dist < bandNear ? 2000.0f : dist < bandMid ? (midOff ? 0.0f : 1000.0f) : 0.0f;
                sc = (sc < 999 ? sc : 999) + tb;
                if (!hid && dist < bandNear && fromMap) ++nearBandN;
            }
            bool yel = fromMap && dist > gReach;
            if (yel && prio > 0) sc = -dist;   // (2.2.0-dev.431: after every green one, the nearest first)
            // (a candidate: 1 green / 3 yellow if it is in the list at the end; 5 hidden; 2.2.0-dev.431: 7 cut (no room):
            // red when the far pass gives it the cheap light, else a dim dot; was 3, yellow)
            if (dbg && fromMap) g_lampSt[i] = hid ? 5 : 7;
            int slot = n < cap ? n++ : -1;
            if (slot < 0) {
                slot = 0;
                for (int k = 1; k < cap; ++k) if (score[k] < score[slot]) slot = k;
                if (score[slot] >= sc) continue;
            }
            score[slot] = sc;
            for (int j = 0; j < 3; ++j) { upPos[slot][j] = pp[j]; upCol[slot][j] = col[j]; }
            upCol[slot][3] = 0;   // its zone mask, below
            upChan[slot] = fromMap ? g_map[i].channel : 0;
            upMap[slot] = fromMap ? i : -1;
            upScore[slot] = sc;
            upPrio[slot] = prio;
            upRank[slot] = Lum3(col) * lRad * lRad / (d2 + lRad * lRad) * (prio <= 0 ? 1e6f : 2.0f / (float)(1 << prio));
            upYel[slot] = yel;
            upStat[slot] = fromMap && (g_map[i].stat >= 0 ? g_map[i].stat > 0 : G && G->stat > 0.5f);   // (2.2.0-dev.87: its own first)
            upPos[slot][3] = (fromMap ? (g_map[i].multi && g_viewR == 24 ? 1048577.0f : 1.0f) : 0.0f) + (lampAlways ? 8388608.0f : 0.0f)   // (2.2.0-dev.213: bit 23 = always on)   // (2.2.0-dev.48: bit 20 = in the selection)
                             + (fromMap && g_map[i].baked ? 524288.0f : 0.0f)
                             + (fromMap && g_bsOpen && g_viewR == 24 && g_map[i].smp >= 0 && g_map[i].smp == g_bsCur ? 131072.0f : 0.0f);   // (2.2.0-dev.409: bit 17 = the sample's lamp: a magenta ring)   // (2.2.0-dev.267: bit 19 = baked: left out where the pixel has the bake)
            memset(upX[slot], 0, 16); memset(upD[slot], 0, 16); memset(upA[slot], 0, 16);
            if (fromMap) {   // 2.2.0-dev.13: its cone, its aim, its shape
                const MapLamp& M = g_map[i];
                if (M.cone > 0 || M.width > 0 || M.height > 0) {
                    float y = M.aimYaw * 0.0174533f, pt = (M.aimPitch < -89.9f ? -89.9f : M.aimPitch > 89.9f ? 89.9f : M.aimPitch) * 0.0174533f;   // (2.2.0-dev.21: off +-90: the turn kept)
                    upD[slot][0] = sinf(y) * cosf(pt); upD[slot][1] = sinf(pt); upD[slot][2] = cosf(y) * cosf(pt);
                    upD[slot][3] = M.cone > 0 ? cosf((M.cone < 89 ? M.cone : 89) * 0.0174533f) : 0.0f;
                    upA[slot][0] = M.width * 0.5f; upA[slot][1] = M.height * 0.5f;
                }
                if (M.cone > 0 && M.spill > 0) upCol[slot][3] = (M.spill > 100 ? 100 : M.spill) * 0.005f;   // 2.2.0-dev.413: its light outside the cone: LC.w's fraction x 0.5 (the zones add whole bits below)
                if (M.glowSet) { upA[slot][2] = M.glow - 1; upA[slot][3] = M.glowR; }   // 2.2.0-dev.16: its own glow in the air
                if (M.glowSet && M.glow <= 0) upX[slot][2] = 1;   // none: left out of the glow (as a group without it)
                if (M.glowSet && (M.beam != 1 || M.halo != 1))   // 2.2.0-dev.44: its cone, its halo (0.1 steps) packed: -(1 + 64 c + h)
                    upX[slot][3] = -(1.0f + 64.0f * floorf(M.beam * 10 + 0.5f) + floorf(M.halo * 10 + 0.5f));
            }
            if (G) { upX[slot][1] = G->radius; upX[slot][2] = G->glow < 0.5f ? 1.0f : 0.0f; }   // (its own light radius; no glow in the air)
            if (fromMap && g_map[i].rad > 0) upX[slot][1] = g_map[i].rad;   // (2.2.0-dev.447: the lamp's own radius)
        }
        s_nearBandLast = nearBandN; g_nearBandN = nearBandN; g_midOff = midOff;   // (2.2.0-dev.181)
        g_lcpuNear = g_lcpuNear * 0.95 + (LcpuNow() - tNear0) * 0.05;   // (2.2.0-dev.429)
        SeenPick();
        // the traffic cars' lights (tied to the cars: carlights.inc): spots, small reach, no glow, no shadow maps
        if (g_p[P_TRAFFIC].v > 0) {
            CarsRead(ctx);
            float tr = g_p[P_TRAFFIC + 1].v;
            // 2.2.0-dev.177: at most a quarter of the list for the cars' lights (their best by rank), and before the far
            // lamps are picked: with the traffic on (66 cars, 4 lights each) they pushed map lamps out of the list after
            // the far list was made: those went dark (the user: lamps going out as the camera turns, the traffic on)
            static float cS[1024]; static short cCar[1024]; static unsigned char cQ[1024];
            // 2.2.0-dev.190: as the map lamps: a light whose sphere is out of the view (LampViewMargin; past it LampOutOfView's
            // smaller sphere) or hidden behind the scene 3 frames in a row (LampHiddenYield, the tiles' depth) takes no room in
            // the list (the user: the 64 car slots full of cars on the streets behind the houses). Per car slot and light
            static unsigned s_cOccAt[4096]; static unsigned char s_cOccN[4096];
            g_carHid = 0; g_carOut = 0;
            int cN = 0;
            for (int c = 0; c < g_carN; ++c) {
                float cp[4][4], cc[4][4], cd[4][4], cl[4][4];
                int nl = CarLights(c, cp, cc, cd, cl);
                for (int q = 0; q < nl && cN < 1024; ++q) {
                    float d2 = Dist2(cp[q], g_cam[3]);
                    if (d2 > 300.0f * 300.0f) continue;
                    float cR = q < 2 ? tr : g_p[P_TR_TAIL + 2].v; cR = cR > 2 ? cR : 2;   // (2.2.0-dev.179: the map lamps' rank's scale)
                    {   // (2.2.0-dev.190: the view, then hidden)
                        float dist = sqrtf(d2);
                        if (dist > 0.5f) {
                            float rel[3] = { (cp[q][0] - g_cam[3][0]) / dist, (cp[q][1] - g_cam[3][1]) / dist, (cp[q][2] - g_cam[3][2]) / dist };
                            float cv = DOT3(fwd, rel);
                            float ang = acosf(cv > 1 ? 1 : cv < -1 ? -1 : cv);
                            float rr = ang <= viewAng ? cR : cR * g_p[511].v;
                            if (dist > rr + 2 && ang > viewAng + asinf(rr < dist ? rr / dist : 1.0f)) { ++g_carOut; continue; }
                        }
                        int key = c * 4 + q;
                        if (yield && key < 4096) {
                            if (s_cOccAt[key] != g_frame) {
                                s_cOccAt[key] = g_frame;
                                if (OccHidden(cp[q], fmaxf(fminf(cR * 0.75f, g_p[510].v), 3.0f), dist)) { if (s_cOccN[key] < 255) ++s_cOccN[key]; }
                                else s_cOccN[key] = 0;
                            }
                            if (s_cOccN[key] >= 3) { ++g_carHid; continue; }
                        }
                    }
                    cS[cN] = sqrtf(Lum3(q < 2 ? cc[q] : cc[0])) * cR * cR / (d2 + cR * cR) * 1.5f;
                    cS[cN] += d2 < bandNear * bandNear ? 2000.0f : d2 < bandMid * bandMid && !midOff ? 1000.0f : 0.0f;   // (2.2.0-dev.181: the bands)
                    if (distOnly) cS[cN] = 100000.0f / (sqrtf(d2) + 1);   // (2.2.0-dev.182: by distance only, as the lamps)
                    cCar[cN] = (short)c; cQ[cN] = (unsigned char)q; ++cN;   // tail lights rank as their car's headlights
                }
            }
            int carCap = cap / 4;
            for (int a = 0; a < cN && a < carCap; ++a) {   // (the best carCap first: a partial selection sort)
                int b = a;
                for (int k = a + 1; k < cN; ++k) if (cS[k] > cS[b]) b = k;
                if (b != a) { float t = cS[a]; cS[a] = cS[b]; cS[b] = t; short tc = cCar[a]; cCar[a] = cCar[b]; cCar[b] = tc; unsigned char tq = cQ[a]; cQ[a] = cQ[b]; cQ[b] = tq; }
            }
            g_carLit = 0;
            for (int e = 0; e < cN && e < carCap; ++e) {
                int c = cCar[e];
                float cp[4][4], cc[4][4], cd[4][4], cl[4][4];
                CarLights(c, cp, cc, cd, cl);
                {
                    int q = cQ[e];
                    float sc = cS[e];
                    int slot = n < cap ? n++ : -1;
                    if (slot < 0) {
                        slot = 0;
                        for (int k = 1; k < cap; ++k) if (score[k] < score[slot]) slot = k;
                        if (score[slot] >= sc) continue;
                    }
                    score[slot] = sc;
                    memcpy(upPos[slot], cp[q], 16); memcpy(upCol[slot], cc[q], 16);
                    upChan[slot] = 0; upMap[slot] = -2; upScore[slot] = sc; upPrio[slot] = 2; upRank[slot] = sc; upStat[slot] = false; upYel[slot] = false;
                    // car light q (fix pass); z = 1 + the cone's cosine (> 0.5: a car's light)
                    upX[slot][0] = -2; upX[slot][1] = q < 2 ? tr : g_p[P_TR_TAIL + 2].v; upX[slot][2] = 1 + cl[q][3]; upX[slot][3] = (float)(q + 1);
                    memcpy(upD[slot], cd[q], 16);
                    memcpy(upLo[slot], cl[q], 12);
                    memset(upA[slot], 0, 16);
                    ++g_carLit;
                }
            }
        }
        // 2.2.0-dev.51: the far lamps (FarDraw): the map lamps not sent above (beyond their reach, or more than fit), up to
        // LampFarReach, in view: light only (no shadows, zones, glow), each a small quad over its light's sphere
        g_farN = 0; g_farNothing = 0;
        if (dbg) {   // (2.2.0-dev.177: the list's map lamps: 1; the candidates left out stay 3)
            for (int s2 = 0; s2 < n; ++s2) if (upMap[s2] >= 0 && upMap[s2] < g_mapCount) g_lampSt[upMap[s2]] = upYel[s2] ? 3 : 1;
        }
        if (g_glowN && g_glowWBuf) {   // dev.171: the far glow's weights: 0 for the near lamps (they have their own glow), eased
            static unsigned char nearMark[kMaxMap];
            static float mapW[kMaxMap];
            memset(nearMark, 0, g_mapCount);
            for (int s2 = 0; s2 < n; ++s2) if (upMap[s2] >= 0 && upMap[s2] < g_mapCount) nearMark[upMap[s2]] = 1;
            for (int g = 0; g < g_glowN; ++g) {
                int i = g_glowMap[g];
                float& w = mapW[i];
                // (dev.174: a near lamp's own glow in the air fades with its distance (~1 / distance at the same angle):
                // past 40 m the far glow comes in for it too, all of it from 120 m; the user: no glow in the middle)
                float tw = 1;
                if (nearMark[i]) { float dd = sqrtf(Dist2(g_map[i].p, g_cam[3])); tw = dd <= 40 ? 0.0f : dd >= 120 ? 1.0f : (dd - 40) / 80; tw = tw * tw * (3 - 2 * tw); }
                w += (tw - w) * 0.15f;
                g_glowWData[g] = w;
            }
            D3D11_MAPPED_SUBRESOURCE wm;
            if (SUCCEEDED(ctx->Map(g_glowWBuf, 0, D3D11_MAP_WRITE_DISCARD, 0, &wm))) { memcpy(wm.pData, g_glowWData, g_glowN * 4); ctx->Unmap(g_glowWBuf, 0); }
        }
        if (farOn) {
            static unsigned char inNear[kMaxMap];
            memset(inNear, 0, g_mapCount);
            for (int s = 0; s < n; ++s) if (upMap[s] >= 0 && upMap[s] < g_mapCount) inNear[upMap[s]] = 1;
            float farR = g_p[457].v, day = g_lampDay;
            double tFar0 = LcpuNow();   // (2.2.0-dev.429)
            if (g_lampMapReq) memset(g_lampFarWhy, 0, g_mapCount);   // (2.2.0-dev.426: Shift+U: why a cut one got nothing)
            for (int i = 0; i < g_mapCount && g_farN < kFarMax; ++i) {
                MapLamp& M = g_map[i];
                unsigned char& why = g_lampFarWhy[i];
                const Preset* G = M.group >= 0 && M.group < g_presetCount ? &g_presets[M.group] : 0;
                if (G && G->on < 0.5f) { why = 2; continue; }
                float gRad = M.rad > 0 ? M.rad : G && G->radius > 0 ? G->radius : radius, gReach = G && G->reach > 0 ? G->reach + gRad : reach;   // (2.2.0-dev.447: its own)
                float d2 = Dist2(M.p, g_cam[3]);
                if (d2 > farR * farR || d2 < 1) { why = 3; continue; }
                // (in a zone's channel: tunnels; left to the near pass. 2.2.0-dev.427: only when it stands in a zone acting on
                // it: the street lamps on the deck over a tunnel (channel 1, outside every zone) went dark past the near
                // reach, no cheap light, no dot (the user: road lamps green -> yellow -> gone, park lamps -> red))
                if (M.channel > 0) {
                    bool inZ = false;
                    for (int z = 0; z < g_zoneCount && !inZ; ++z) inZ = (g_zone[z].channel == 0 || g_zone[z].channel == M.channel) && ZoneInside(g_zone[z], M.p);
                    if (inZ) { why = 1; continue; }
                }
                float dist = sqrtf(d2);
                float w = 1;
                float yReach = fmaxf(gReach, g_p[714].v);   // (2.2.0-dev.431: the list's lamps reach out to the yellow tier's)
                if (inNear[i]) { w = 1 - (yReach - dist) / 25; if (w <= 0.01f) continue; if (w > 1) w = 1; }
                else if (dist < 30) { why = 4; continue; }   // (near and left out: its own reach / the cap; not drawn cheap under the eye)
                float rel[3] = { (M.p[0] - g_cam[3][0]) / dist, (M.p[1] - g_cam[3][1]) / dist, (M.p[2] - g_cam[3][2]) / dist };
                float c = DOT3(fwd, rel);
                float ang = acosf(c > 1 ? 1 : c < -1 ? -1 : c);
                { float rr = ang <= viewAng ? gRad : gRad * g_p[511].v;   // (dev.186: out of the view: smaller)
                  if (dist > rr && ang > viewAng + asinf(rr < dist ? rr / dist : 1.0f)) { why = 5; continue; } }
                float k = (1 - M.glKnock) * (M.hasObj ? M.propFade : 1) * (1 - M.orphK) * LampBlink(M);   // (dev.167: nothing of the game's there; 2.2.0-dev.450: blinking)
                if (k < 0.01f) { why = 6; continue; }
                if (seenOn && !inNear[i] && SeenDark(i)) { why = 8; if (dbg && g_lampSt[i] != 1) g_lampSt[i] = 5; continue; }   // (2.2.0-dev.429: lights nothing one sees)
                if (yield && OccNothing(M.p, gRad, dist)) { ++g_farNothing; why = 7; continue; }   // (dev.179: nothing there to light)
                if (yield && !inNear[i] && OccStep(M, M.p, fmaxf(fminf(gRad * 0.75f, g_p[510].v), 3.0f), dist)) {   // (dev.180: hidden behind the scene: none)
                    ++g_farNothing; why = 8; if (dbg && g_lampSt[i] != 1) g_lampSt[i] = 5; continue;
                }
                float col[3];
                LampColour(M, col);
                float* F = g_farData + 12 * g_farN;
                F[0] = M.p[0]; F[1] = M.p[1]; F[2] = M.p[2]; F[3] = gRad;
                for (int j = 0; j < 3; ++j) F[4 + j] = col[j] * k * w;
                F[7] = M.baked ? (float)(M.bkIdx + 1) : 0.0f;   // (2.2.0-dev.267: baked: PS_FarLamps takes the bake's share; dev.268: its file index + 1)
                F[8] = F[9] = F[10] = F[11] = 0;
                if (M.cone > 0) {
                    float y = M.aimYaw * 0.0174533f, pt = (M.aimPitch < -89.9f ? -89.9f : M.aimPitch > 89.9f ? 89.9f : M.aimPitch) * 0.0174533f;
                    F[8] = sinf(y) * cosf(pt); F[9] = sinf(pt); F[10] = cosf(y) * cosf(pt);
                    F[11] = cosf((M.cone < 89 ? M.cone : 89) * 0.0174533f) + 2.0f * floorf((M.spill > 100 ? 100 : M.spill) * 10.0f + 0.5f);   // (2.2.0-dev.413: + 2 x its light outside the cone; dev.447: in 0.1 % steps, was 5 %)
                }
                if (dbg && (g_lampSt[i] == 0 || g_lampSt[i] == 7)) g_lampSt[i] = 2;   // (dev.180: a cut one stays red: cut, given the cheap light)
                ++g_farN;
            }
            (void)day;
            g_lcpuFar = g_lcpuFar * 0.95 + (LcpuNow() - tFar0) * 0.05;   // (2.2.0-dev.429)
            if (g_farN && FarBufEnsure()) {
                D3D11_MAPPED_SUBRESOURCE fm;
                if (SUCCEEDED(ctx->Map(g_farBuf, 0, D3D11_MAP_WRITE_DISCARD, 0, &fm))) { memcpy(fm.pData, g_farData, g_farN * 48); ctx->Unmap(g_farBuf, 0); }
                else g_farN = 0;
            } else g_farN = 0;
        }
    }
    if (LampGraphOn() && g_camKnown) {   // 2.2.0-dev.428: the graph's counts (the states are final here)
        int c[6] = {};
        for (int s2 = 0; s2 < n; ++s2) if (upMap[s2] >= 0 && upMap[s2] < g_mapCount) g_lampSt[upMap[s2]] = upYel[s2] ? 3 : 1;
        int c7 = 0;
        for (int i = 0; i < g_mapCount; ++i) { int st = g_lampSt[i]; if (st >= 1 && st <= 5) ++c[st]; else if (st == 7) ++c7; }
        g_lgNow[0] = c[1] + c[2] + c[3] + c[4] + c[5] + c7; g_lgNow[1] = c[1]; g_lgNow[2] = c[3]; g_lgNow[3] = c[2]; g_lgNow[4] = c[5];
        g_lgFrame = g_frame;
    }
    if (g_lampMapReq && g_camKnown) {   // 2.2.0-dev.186: Shift+U: the states are final here
        for (int s2 = 0; s2 < n; ++s2) if (upMap[s2] >= 0 && upMap[s2] < g_mapCount) g_lampSt[upMap[s2]] = upYel[s2] ? 3 : 1;
        {   // 2.2.0-dev.426: the cut ones (yellow) within 300 m and why the far (cheap) pass gave them nothing
            static const char* kWhy[] = { "-", "zone channel", "group off", "beyond far reach", "under 30 m", "out of view", "knocked/faded", "nothing to light", "hidden" };
            int nCut = 0, byWhy[9] = {};
            for (int i = 0; i < g_mapCount; ++i) {
                int w = g_lampFarWhy[i] < 9 ? g_lampFarWhy[i] : 0;
                // (the cut ones, yellow; and those with no dot at all (state 0) the far pass left out but not for being out
                // of the view or beyond its reach: the user, road lamps green -> yellow -> gone, park lamps -> red)
                bool cut = g_lampSt[i] == 7, gone = g_lampSt[i] == 0 && w && w != 3 && w != 5;
                if ((!cut && !gone) || Dist2(g_map[i].p, g_cam[3]) > 300.0f * 300.0f) continue;
                ++nCut; ++byWhy[w];
                const MapLamp& Mq = g_map[i];
                if (nCut <= 60) Log("lamp map: %s lamp %d at %.1f %.1f %.1f (%.0f m), group %d (%s), channel %d, tied %d fade %.2f, game lamp gone %.2f, orphan %.2f: cheap light %s",
                                    cut ? "cut (yellow)" : "no dot", i, Mq.p[0], Mq.p[1], Mq.p[2], sqrtf(Dist2(Mq.p, g_cam[3])), Mq.group,
                                    Mq.group >= 0 && Mq.group < g_presetCount ? g_presets[Mq.group].name : "-", Mq.channel, (int)Mq.hasObj, Mq.propFade, Mq.glKnock, Mq.orphK, w ? kWhy[w] : "given");
            }
            Log("lamp map: %d cut / dotless lamps within 300 m; no cheap light: zone %d, group off %d, far %d, under 30 m %d, out of view %d, knocked %d, nothing %d, hidden %d; mid band given away %d (near band %d)",
                nCut, byWhy[1], byWhy[2], byWhy[3], byWhy[4], byWhy[5], byWhy[6], byWhy[7], byWhy[8], (int)g_midOff, g_nearBandN);
        }
        LampMapPng();
        LampStateSnap(true);   // (dev.187: and for the lamp map page)
        InterlockedExchange(&g_lampMapReq, 0);
    }
    else if (g_p[504].v > 0.5f && g_p[494].v > 0.5f && g_camKnown && (LONG)(GetTickCount() - g_lsNext) >= 0) {   // dev.187: live, for the page
        g_lsNext = GetTickCount() + 250;
        for (int s2 = 0; s2 < n; ++s2) if (upMap[s2] >= 0 && upMap[s2] < g_mapCount) g_lampSt[upMap[s2]] = upYel[s2] ? 3 : 1;
        LampStateSnap(false);
    }
    lc.n[0] = n;
    for (int s = 0; s < n; ++s) if (upMap[s] >= 0 && upMap[s] < g_mapCount) g_map[upMap[s]].upFrame = g_frame;   // (2.2.0-dev.50: picking)
    lc.n[1] = (int)g_tileW; lc.n[2] = (int)g_tileH;
    lc.n[3] = CarMatCount();   // this frame's car matrices (t46)
    // light zones: the 16 nearest to the camera, and which of them every lamp is in
    g_zoneUpN = 0;
    lc.zn[1] = -1;
    if (g_camKnown) {
        float zd[16];
        for (int z = 0; z < g_zoneCount; ++z) {
            const Zone& Z = g_zone[z];
            float r = sqrtf(Z.h[0] * Z.h[0] + Z.h[1] * Z.h[1] + Z.h[2] * Z.h[2]);
            float d = sqrtf(Dist2(Z.c, g_cam[3])) - r;
            if (d > LampReachAll() + 30) continue;   // (2.2.0-dev.432: the yellow tier's lamps too)
            int slot = g_zoneUpN < 16 ? g_zoneUpN++ : -1;
            if (slot < 0) { slot = 0; for (int k = 1; k < 16; ++k) if (zd[k] > zd[slot]) slot = k; if (zd[slot] <= d) continue; }
            zd[slot] = d;
            g_zoneUp[slot] = z;
        }
        for (int k = 0; k < g_zoneUpN; ++k) {
            const Zone& Z = g_zone[g_zoneUp[k]];
            memcpy(lc.zc[k], Z.c, 12); lc.zc[k][3] = Z.yaw * 0.0174533f;
            memcpy(lc.zh[k], Z.h, 12); lc.zh[k][3] = Z.soft;
            if (g_zoneUp[k] == g_zoneSel) lc.zn[1] = k;
            for (int l = 0; l < n; ++l) {
                if (ZoneInside(Z, upPos[l])) upCol[l][3] += (float)(1 << k);
                if (Z.channel == 0 || Z.channel == upChan[l]) upPos[l][3] += (float)(2 << k);   // this zone acts on it
            }
        }
    }
    lc.zn[0] = g_zoneUpN;
    // 2.2.0-dev.79: beyond LampFullCount (by the score: brightness here x priority) a lamp is simplified (bit 21 of its
    // flags): no soft shadow (the map's hard one), its glow checked at 1 point; priority 0 never
    {
        int full = (int)(g_p[473].v + 0.5f);
        static int ord[kLampsUp];
        g_lampSimple = 0;
        if (full > 0 && n > full) {
            for (int k = 0; k < n; ++k) ord[k] = k;
            std::sort(ord, ord + n, [](int x, int y) { return upRank[x] > upRank[y]; });   // (2.2.0-dev.80: by upRank)
            for (int r = full; r < n; ++r) if (upPrio[ord[r]] > 0) { upPos[ord[r]][3] += 2097152.0f; ++g_lampSimple; }
        }
        // 2.2.0-dev.80: static shadows (bit 22): their map shadows kept between frames (PS_Lamps' history)
        // (2.2.0-dev.138: removed: the history saved nothing measurable, dev.136's profile +0.01 +-0.06 ms)
        g_lampStatic = 0;
        lc.misc3[0] = 0; lc.misc3[1] = 1; lc.misc3[2] = (float)(g_frame & 1023);
        lc.misc3[3] = g_viewR == 24 ? (float)s_deadN : 0.0f;   // (2.2.0-dev.140)
        if (g_viewR == 24) memcpy(lc.dead, s_dead, sizeof(lc.dead));
    }
    // lamp editor targets: the lamps nearest to the pointer on screen (within 24 pixels), as the click picks them
    g_tgtDel = g_tgtAdd = -1;
    if (g_camKnown && g_clientW > 0) {
        float bestDel = 24, bestAdd = 24;
        for (int i = 0; i < g_mapCount + g_lampCount; ++i) {
            bool isMap = i < g_mapCount;
            const float* pp = isMap ? g_map[i].p : g_lamps[i - g_mapCount].p;
            if (!isMap && (g_lamps[i - g_mapCount].hits < 3 || LampInMap(i - g_mapCount, pp, 1))) continue;   // already in the map (2.2.0-dev.438: cached)
            float tr = g_p[P_LAMP_REACH].v + 2;   // (2.2.0-dev.52: within "Lamps drawn up to" only)
            if (Dist2(pp, g_cam[3]) > tr * tr) continue;
            float u, v;
            if (!ProjectUV(pp, &u, &v)) continue;
            float dx = (u - g_mouseU) * g_clientW, dy = (v - g_mouseV) * g_clientH, d = sqrtf(dx * dx + dy * dy);
            if (isMap && d < bestDel) { bestDel = d; g_tgtDel = i; }
            if (!isMap && d < bestAdd) { bestAdd = d; g_tgtAdd = i - g_mapCount; }
        }
        if (g_tgtDel >= 0) { memcpy(lc.tgt[0], g_map[g_tgtDel].p, 12); lc.tgt[0][3] = 1; }
        if (g_tgtAdd >= 0) { memcpy(lc.tgt[1], g_lamps[g_tgtAdd].p, 12); lc.tgt[1][3] = 1; }
    }
    if (g_zoneSel >= 0 && g_zoneSel < g_zoneCount) { memcpy(lc.sel, g_zone[g_zoneSel].c, 12); lc.sel[3] = GizmoLen(g_zone[g_zoneSel].c); }
    if (g_lampSel >= 0 && g_lampSel < g_mapCount) {
        memcpy(lc.sel, g_map[g_lampSel].p, 12); lc.sel[3] = GizmoLen(g_map[g_lampSel].p);
        const MapLamp& S = g_map[g_lampSel];
        if (LampShaped(S)) {   // 2.2.0-dev.15: its cone / shape drawn
            float U[3], V[3];
            LampAimAxes(S, lc.selD, U, V);
            lc.selD[3] = S.cone > 0 ? cosf(S.cone * 0.0174533f) : 0;
            lc.selA[0] = S.width * 0.5f; lc.selA[1] = S.height * 0.5f; lc.selA[2] = LampConeLen(S); lc.selA[3] = 1;
        }
        if (S.hasObj) {   // its prop: cyan = found standing, orange = knocked down, grey = still looking for it
            memcpy(lc.obj, S.propState == PS_KNOCKED ? S.propM + 12 : S.obj, 12);
            lc.obj[3] = S.propState == PS_LIT ? 1.0f : S.propState == PS_KNOCKED || S.propState == PS_GONE ? 2.0f : 3.0f;
        }
    }
    if (lc.obj[3] < 0.5f && g_obHaveT && (g_obConnect || g_lampSel < 0)) { memcpy(lc.obj, g_obT, 12); lc.obj[3] = 1; }   // the last picked object (2.2.0-dev.57: not on a lamp that is not tied to it: the line stayed from every selected lamp to it)
    lc.ui[0] = g_mouseU; lc.ui[1] = g_mouseV; lc.ui[2] = (float)g_dragAxis; lc.ui[3] = (float)g_hoverAxis;
    lc.scr[0] = g_bbW && g_bbH && g_rtW && g_rtH ? ((float)g_bbH / g_rtH) / ((float)g_bbW / g_rtW) : 1.0f;
    // 2.2.0-dev.52: the shadow maps' reach: the widest light radius (a group's own too: before, its light beyond the
    // Lamps' radius had no shadow at all); the editor's dots within "Lamps drawn up to"
    float lsFar = g_p[P_LAMP_RADIUS].v;
    for (int q = 0; q < g_presetCount; ++q) if (g_presets[q].radius > lsFar) lsFar = g_presets[q].radius;
    if (g_lampRadMax > lsFar) lsFar = g_lampRadMax;   // (2.2.0-dev.447: the lamps' own)
    lsFar = lsFar < 2 ? 2 : lsFar > 150 ? 150 : lsFar;   // (2.2.0-dev.430: 80 -> 150, the groups' radius to 150)
    lc.scr[1] = lsFar;
    lc.scr[2] = g_p[P_LAMP_REACH].v + 2;
    lc.scr[3] = g_p[458].v;   // 2.2.0-dev.53: the screen shadows' reach
    lc.misc[0] = g_p[468].v;  // 2.2.0-dev.70: LampDetailDist (was LampScreenWithMap, 462: hidden, replaced by LampScreenDetail)
    lc.misc4[0] = g_p[514].v; lc.misc4[1] = g_p[515].v; lc.misc4[2] = g_p[589].v; lc.misc4[3] = g_p[594].v;   // 2.2.0-dev.194 (dev.257: z LampCarFull; dev.274: w LampTileCone)
    lc.misc5[0] = g_p[596].v; lc.misc5[1] = g_p[711].v; lc.misc5[2] = g_p[715].v; lc.misc5[3] = 0;   // (2.2.0-dev.431: z = LampCutoffSoft)   // (2.2.0-dev.274: LampBestHalf; 2.2.0-dev.425: LampMapWait)
    lc.misc2[0] = g_p[469].v; // 2.2.0-dev.70: LampCutoff
    // 2.2.0-dev.70: settings taken out of the menu (no effect seen, or replaced): held at their defaults
    g_p[460].v = g_p[460].def; g_p[462].v = 0;
    lc.misc[1] = g_p[463].v;  // 2.2.0-dev.63: LampShadowBlur
    lc.misc[2] = (int)(g_p[470].v + 0.5f) == 1 ? g_p[467].v : 0.0f;   // (2.2.0-dev.73: LampScreenMode 1 only)
    // 2.2.0-dev.116: LampShadowReuse, LampSoftShadows; dev.120: out of the menu (the bench: nothing saved, the shadows
    // coarser), held at 0 and 4 (as before them)
    g_p[488].v = 0; g_p[489].v = 4;
    lc.misc2[2] = g_p[488].v; lc.misc2[3] = (float)(int)(g_p[489].v + 0.5f);
    lc.misc2[1] = (float)(int)(g_p[470].v + 0.5f);  // 2.2.0-dev.68: LampScreenDetail (dev.64-65's near plane went to lsNear)
    lc.misc[3] = g_p[465].v;  // 2.2.0-dev.67: LampCarShadows
    // shadow maps: the strongest map lamps get one (2.2.0-dev.65: before the constants: every slot's own near plane in them)
    bool maps = g_p[P_LAMP_SHADOW_MAPS].v > 0.5f;
    if (n && maps) {
        static int order[kLampsUp], ordMap[kLampsUp];
        static float ordPos[kLampsUp][4];
        for (int k = 0; k < n; ++k) order[k] = k;
        std::sort(order, order + n, [](int x, int y) { return upScore[x] > upScore[y]; });
        for (int k = 0; k < n; ++k) { ordMap[k] = upMap[order[k]]; memcpy(ordPos[k], upPos[order[k]], 16); }
        LsAssign(ordMap, ordPos, n, lsFar);
    }
    LsNears(lc.lsNear);
    BakeTick(ctx, lc);   // 2.2.0-dev.267 (LampBaked)
    for (int k = 0; k < 256; ++k) lc.bakeI[k >> 2][k & 3] = -1.0f;   // 2.2.0-dev.268: every slot's index in the bake's file
    if (g_bkLive) for (int k = 0; k < n && k < 256; ++k)
        if (upMap[k] >= 0 && upMap[k] < g_mapCount && g_map[upMap[k]].baked) lc.bakeI[k >> 2][k & 3] = (float)g_map[upMap[k]].bkIdx;
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(ctx->Map(g_cbLamp, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &lc, sizeof(lc)); ctx->Unmap(g_cbLamp, 0); }
    if (n && SUCCEEDED(ctx->Map(g_lampBuf, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
        float (*o)[4] = (float (*)[4])m.pData;
        for (int k = 0; k < n; ++k) {
            memcpy(o[5 * k], upPos[k], 16); memcpy(o[5 * k + 1], upCol[k], 16);   // (2.2.0-dev.13: 5 entries a lamp)
            memcpy(o[5 * k + 2], upX[k], 16); memcpy(o[5 * k + 3], upD[k], 16); memcpy(o[5 * k + 4], upA[k], 16);
            if (upMap[k] != -2) o[5 * k + 2][0] = maps ? LsSlotOf(upMap[k]) : -1.0f;
            else memcpy(o[5 * k], upLo[k], 12);   // the fix pass makes it the world position
        }
        ctx->Unmap(g_lampBuf, 0);
    }
    if (g_viewR == 24) EdDotBins(ctx, n, upPos, upMap);   // dev.334: the lamp editor's dots by screen cell (PS_Editor)
    return n;
}
static char g_compileError[256];

// stats
static int g_frameSun, g_lastFrameSun, g_skipSmall;
static DXGI_FORMAT g_rtFmt;

struct LightCB {
    int L0[4], L1[4], L2[4];
    float size[4], P0[4], P1[4], P2[4], P3[4], P4[4], P5[4], P6[4], P7[4], P8[4], P9[4], P10[4], P11[4], P12[4], P13[4], P14[4], P15[4], P16[4], P17[4];
    float P18[4], P19[4];   // our sun (SunPath, sunshadow.inc): its direction (light -> scene) and light; its colour and on
    float P20[4];           // the game's key light's share (the moon at night); it with our maps (MoonShadows)
    float P21[4];           // 1.39: x = our sky's panorama for the reflections (t67)
    float P22[4], P23[4];   // 1.43: noise settings (spec AA, wet bumps, dots cut, smoothing; history)
    float P24[4];           // 1.46: the reflections' history clip; the sky probe ready (t68)
    float P25[4];           // 1.66: sky occlusion cosine-weighted, AO multi-bounce, AO bitmask (options to compare)
    float P26[4];           // 1.67: the reflected sky: brightness, source, the probe's colour match, the seen sky by the level
    float P27[4];           // 1.70: car paint: clear coat, soft base highlight, metallic flakes
    float P28[4];           // 1.74: the car's simulated rain drops there (t73 .. t76); fine beads blown off: top, sides, front / back
    float P29[4];           // 1.75: x = seconds (real time, wrapped at an hour: the beads' life cycles)
    float P30[4], P31[4], P32[4], P33[4];   // 1.83: rain falling (rainfall.inc): streaks, wind / ripples, the camera's velocity, rain now
    float P34[4];           // 1.98f: x = PerfTest (the pass profile's A / B tests); 1.98v: y = SkyOvercastLight
    float P35[4];           // 1.98c: the river (water.inc, t91): x = its target this frame, y = its waves, z = strength, w = gloss
    float P36[4];           // 1.98c: x = the game's cube round the player's car (t92) for the reflections' misses on paint, y = how much,
                            // z = the cars' paint mask this frame (t93)
    float P37[4];           // 1.98c: the player's car's paint finish: x = kind (0 none, 1 colour, 2 pearl, 3 colour shift, 4 candy, 5 chrome,
                            // 6 satin, 7 matte, 8 matte metallic),
                            // y = strength, z = hue (0: the car's own)
    float P38[4];           // 1.98c: x = the finish colour's brightness, y = its saturation
    float P39[4];           // 2.1.0: x = this draw on the checkerboard, y = the narrow target's width (PS_CbFill)
    float P40[4];           // 2.2.0-dev.76: x = Thermal (its palette; 0 off)
    float P41[4];           // 2.2.0-dev.95: x = CarOvercast
    float P42[4];           // 2.2.0-dev.196: the far scenery under a deck: FarDeckSky, FarDeckFog, FarDeckFogLight
    float P43[4];           // 2.2.0-dev.213: the map lamps' day factor, MatteSheen, the factor ours
    float P44[4];           // 2.2.0-dev.226: the car paint: CarVolume, CarGlint, CarCoatSky
    float P45[4];           // 2.2.0-dev.229: x CarShadowSoft
    float P46[4];           // 2.2.0-dev.261: x TyreBlack
    float P47[4];           // 2.2.0-dev.297: x PaintFlakeSparse, y PaintGlow
    float P48[4];           // 2.2.0-dev.307: x CarDropsSunGlint, y CarDropsWheelGlint, z the wheels' droplets gathered (carrain.inc); dev.308: w CarDropsSparkle
    float P49[4];           // 2.2.0-dev.346: lightning (lightning.inc): x the flash's light now, yzw towards it
    float P50[4];           // 2.2.0-dev.395: x WetStreakRelief; dev.397: y SunRays, z PS_Rays: the clouds' picture, w the shafts in our maps
    float P51[4];           // 2.2.0-dev.398: x ShaftsContrast; dev.399: y ShaftsAir; zw free
    float P52[4];           // 2.2.0-dev.497: x CarGroundAO (0 with the AO section off)
};
static ID3D11ShaderResourceView* g_waterSrv;   // 1.98c: the river's normal and distance (water.inc)
static unsigned g_waterFrame;
static ID3D11ShaderResourceView* g_paintSrv;   // 1.98c: the cars' paint mask (water.inc)
static ID3D11ShaderResourceView* g_carMaskSrv;   // 2.2.0-dev.68: every car's pixels, for the lamps (water.inc CarMaskAfterDraw)
static unsigned g_carMaskFrame;
static void CarMaskAfterDraw(ID3D11DeviceContext* ctx, const DrawCall& d);
static unsigned g_paintFrame, g_paintPlayerFrame;
static ID3D11ShaderResourceView* g_carCubeSrv;   // 1.98c: the game's cube drawn round the player's car (skyrefl.inc: our reflections' misses on paint)
static unsigned g_carCubeFrame;
static bool g_crValid;                       // (carrain.inc) the drops' atlas made this frame
static float g_wxRain = -1;                  // (weather.inc) 1.82: rain falling now (0..1; -1: the weather off)
// 2.2.0-dev.375 (snow, step 1): winter (Season 2) turns the weather's rain into snow: g_wxRain stays the weather's fall
// (its clouds, haze, timing), but nothing rains: the streaks, splashes, lens, the car's drops, the rain sound, lightning
// get WxRainFall() (0 in winter); the snowfall gets WxSnowK() (season.inc)
static bool SnowWinter() { return g_p[P_SEASON].v >= 1.5f && g_p[P_SEASON].v < 2.5f; }
static float WxRainFall() { return SnowWinter() || g_wxRain <= 0 ? 0.0f : g_wxRain; }
static float g_wxSnow = -1;                  // the weather's snowfall now (0..1; -1: the weather off or not winter)
static float WxSnowK() { return g_wxSnow >= 0 ? fminf(g_wxSnow * 2.0f, 2.0f) : 1.0f; }   // x WinterSnowfall
static float g_lnScene, g_lnSky, g_lnDir[3] = { 0, 1, 0 }, g_lnQuiet = 1e9f, g_lnDl = 1;   /* (dev.348: g_lnDl how much from one spot) */   // 2.2.0-dev.346 (lightning.inc): the flash now
static double g_cloudOff[2];   // (dev.55: the clouds' way, m: weather.inc)
static float g_wind[3], g_camVel[3];         // (weather.inc) 1.83: the wind (m/s, world), the camera's velocity (m/s)
static void RainfallDraw(ID3D11DeviceContext* ctx, int cur, ID3D11ShaderResourceView* depth);   // (rainfall.inc)
static void TrailDraw(ID3D11DeviceContext* ctx, int cur, ID3D11ShaderResourceView* depth);   // (dev.37: trail.inc)
static void BoltDraw(ID3D11DeviceContext* ctx, int cur, ID3D11ShaderResourceView* depth);    // (2.2.0-dev.347: lightning.inc)
static void TrailPreviewTick(int idx, bool menu);   // (dev.50: trail.inc)
static void SmokeDraw(ID3D11DeviceContext* ctx, int cur, ID3D11ShaderResourceView* depth);   // (dev.54: smoke.inc)
static bool g_sprayCars;   // 2.2.0-dev.202 (smoke.inc): the wheels' spray wants the traffic's places (carlights.inc: by day too)
static void PlateDraw(ID3D11DeviceContext* ctx, int cur);   // (dev.58: plate.inc)
static void TrPathDraw(ID3D11DeviceContext* ctx, int cur, ID3D11ShaderResourceView* depth);
static bool LpTestOn(); static void LpTestFill();   // 2.2.0-dev.448 (lampplace.inc: the sample test's boxes)
static void LampDbgFill(int cur, ID3D11ShaderResourceView* depth);   // (2.2.0-dev.177: trafficviz.inc)   // (dev.58l: trafficviz.inc)
static void LensDraw(ID3D11DeviceContext* ctx);   // (rainfall.inc) 1.84: rain on the lens
static void SeasonAirDraw(ID3D11DeviceContext* ctx, int cur, ID3D11ShaderResourceView* depth);   // (season.inc) dev.20: the leaves in the air
static void SeasonMaps(ID3D11DeviceContext* ctx, int cur, ID3D11ShaderResourceView* depth);      // (season.inc) dev.21: the trees' map, the ground's leaves on it
static void RainSndProbe(ID3D11DeviceContext* ctx);   // (rain.inc) 2.2.0-dev.360: the roof over the camera for the rain's sound
static void RainCeil(ID3D11DeviceContext* ctx, int cur, ID3D11ShaderResourceView* depth);        // (rain.inc) dev.21: the ceilings seen from below into the rain map
static void LensTick(float dt);
static bool HlOnNow();   // (rainfall.inc) 1.88b: the game's headlights captured lately
static float g_crWheelWet;                   // (carrain.inc) 2.2.0-dev.307: the wheels' droplets gathered 0..1 (gone on the move)
static unsigned g_playerGpuFrame;            // (rain.inc) 1.78: the player's car's matrix copied on the GPU this frame (+1)
static float g_crBlown[3];
static float g_crFilm;   // 2.2.0-dev.91: how wet the car is all over (0..1): builds up in the rain, dries after (P40.y)
static void CarRainBind(ID3D11DeviceContext* ctx);
static void CarRivBind(ID3D11DeviceContext* ctx);   // 2.2.0-dev.283 (carrain.inc)
static ID3D11ShaderResourceView* CarMapSrv();   // (carrain.inc) 1.80: the car's shape in use (0: none yet)

static const char* CloudCommonSrc();
#include "shlist.inc"   // (2.2.0-dev.260: the list in its own file: NewLookCC.exe uses it too)
// 1.59: the 28 (1.81: 29; 1.83: 33; 1.84: 35) compiled on several threads (each its own entry; d3dcompiler_47 is thread-safe), through the cache
static D3D_FEATURE_LEVEL g_fl;
static bool Fl11() { return g_fl >= D3D_FEATURE_LEVEL_11_0; }   // (2.2.0-dev.526: compute shaders)
// 2.2.0-dev.86: the device's (10.1 and up: the pixel shaders as ps_4_1, LS_CMP: the lamp maps' filtered tests)
struct ShJob { const char* src; long n; ID3DBlob* code[kShN]; ID3DBlob* err[kShN]; HRESULT hr[kShN]; volatile LONG next; volatile LONG done; };   // (dev.101: + done, for the status line)
// 2.2.0-dev.100: a PS_Sun compiled takes ~250 MB for ~50 s; 8 at once with the game loading its world left ~160 MB of
// the 32-bit address space: a crash (dev.98, dev.99). One more starts only with 700 MB free (one always may)
static volatile LONG g_shHeavy;
static DWORD WINAPI ShWorker(LPVOID p)
{
    ShJob* j = (ShJob*)p;
    for (;;) {
        LONG kq = InterlockedIncrement(&j->next) - 1;
        if (kq >= kShN) return 0;
        // 2.2.0-dev.103: the 12 PS_Sun (~1 min each) and the light ones taken in turn (the status line stood at 0 a long
        // while: the threads were all on PS_Sun first)
        static int order[kShN];
        static volatile LONG orderMade;
        if (InterlockedCompareExchange(&orderMade, 1, 0) == 0) {
            int nh = 0, nl = 0, hv[kShN], lt[kShN];
            for (int q = 0; q < kShN; ++q) { if (!strcmp(kShList[q].entry, "PS_Sun")) hv[nh++] = q; else lt[nl++] = q; }
            int o2 = 0, ih = 0, il = 0;
            while (ih < nh || il < nl) {
                if (ih < nh) order[o2++] = hv[ih++];
                for (int r = 0; r < 4 && il < nl; ++r) order[o2++] = lt[il++];
            }
            InterlockedExchange(&orderMade, 2);
        }
        while (orderMade != 2) Sleep(1);
        LONG k = order[kq];
        if (kShList[k].target[0] == 'c' && !Fl11()) { j->hr[k] = S_OK; j->code[k] = 0; InterlockedIncrement(&j->done); continue; }   // (2.2.0-dev.526: compute only at FL 11)
        bool heavy = !strcmp(kShList[k].entry, "PS_Sun");
        if (heavy) {
            for (int w = 0; w < 2400; ++w) {   // (at most 10 minutes' waiting)
                MEMORYSTATUSEX ms = { sizeof(ms) };
                if (g_shHeavy == 0 || (GlobalMemoryStatusEx(&ms) && ms.ullAvailVirtual > (700ull << 20))) break;
                Sleep(250);
            }
            InterlockedIncrement(&g_shHeavy);
        }
        D3D_SHADER_MACRO mac[5] = {};   // (2.2.0-dev.525: 4 + the end; depth + blend + lean + LS_CMP left no end from 10.1 up: a crash at FL 11)
        int nm = 0;
        if (kShList[k].depth) { mac[nm].Name = "WRITE_DEPTH"; mac[nm++].Definition = "1"; }
        if (kShList[k].blend) { mac[nm].Name = "BLEND_OUT"; mac[nm++].Definition = "1"; }
        if (kShList[k].lean) { mac[nm].Name = "SUN_LEAN"; mac[nm++].Definition = kShList[k].lean == 2 ? "2" : "1"; }
        const char* tgt = kShList[k].target;
        if (g_fl >= D3D_FEATURE_LEVEL_10_1 && !strcmp(tgt, "ps_4_0")) { tgt = "ps_4_1"; mac[nm].Name = "LS_CMP"; mac[nm++].Definition = "1"; }   // (2.2.0-dev.86)
        j->hr[k] = g_compile(j->src, j->n, "NewLook.hlsl", mac, 0, kShList[k].entry, tgt, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &j->code[k], &j->err[k]);
        if (heavy) InterlockedDecrement(&g_shHeavy);
        InterlockedIncrement(&j->done);
    }
}
// the source (our clouds' common part + NewLook.hlsl) compiled into j's blobs; false: no file
static bool ShCompileAll(ShJob* j)
{
    memset(j, 0, sizeof(*j));
    FILE* f = fopen(g_hlslPath, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    const char* common = CloudCommonSrc();   // our clouds (sky.inc), used by the sun pass's cloud shadows
    size_t nc = strlen(common);
    char* src = (char*)malloc(nc + n + 1);
    memcpy(src, common, nc);
    fread(src + nc, 1, n, f);
    src[nc + n] = 0;
    fclose(f);
    j->src = src; j->n = n + (long)nc;
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    int nt = (int)si.dwNumberOfProcessors - 1;
    nt = nt < 1 ? 1 : nt > 4 ? 4 : nt;   // (2.2.0-dev.100: 4, was 8: the memory)
    HANDLE th[8];
    int made = 0;
    for (int t = 0; t < nt; ++t) if ((th[made] = CreateThread(0, 1 << 20, ShWorker, j, 0, 0)) != 0) ++made;
    if (!made) ShWorker(j);
    WaitForMultipleObjects(made, th, TRUE, INFINITE);
    for (int t = 0; t < made; ++t) CloseHandle(th[t]);
    free(src);
    j->src = 0;
    return true;
}
static void ShRelease(ShJob* j)
{
    for (int k = 0; k < kShN; ++k) { if (j->code[k]) j->code[k]->Release(); if (j->err[k]) j->err[k]->Release(); j->code[k] = j->err[k] = 0; }
}
// at the game's start (the compiler loaded with its first shaders): the cache filled in the background, at a low
// priority, so the switch-on finds it ready
static HANDLE g_prewarm;
static ShJob g_prewarmJob;   // (dev.101: its progress shown)
static DWORD g_prewarmT0;
// 2.2.0-dev.260 (the TODO's "compile out of the game's process"): NewLookCC.exe beside NewLook.asi, 64-bit: every
// shader at once on all cores, no 32-bit address space to guard (~1-1.5 min where the game took ~2.5-5), into the same
// cache with the same keys. Started here; the prewarm waits for it, then finds the cache full
static HANDLE g_ccProc;
static void StartHelperCompile()
{
    char exe[MAX_PATH], cmd[MAX_PATH * 2];
    sprintf(exe, "%sNewLookCC.exe", g_dir);
    if (GetFileAttributesA(exe) == INVALID_FILE_ATTRIBUTES) { Log("NewLookCC.exe not there: the shaders compiled in the game"); return; }
    _snprintf(cmd, sizeof(cmd) - 1, "\"%s\" \"%s.\"", exe, g_dir);   // (dev.262: "...scripts\." : a closing \" was read as a quote, the folder lost: exit 3)
    cmd[sizeof(cmd) - 1] = 0;
    STARTUPINFOA si = { sizeof(si) };
    PROCESS_INFORMATION pi = {};
    if (CreateProcessA(exe, cmd, 0, 0, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, 0, g_dir, &si, &pi)) {
        CloseHandle(pi.hThread);
        g_ccProc = pi.hProcess;
        Log("NewLookCC.exe started (pid %lu): the shaders compiled outside the game", pi.dwProcessId);
    } else Log("NewLookCC.exe: CreateProcess failed (%lu)", GetLastError());
}
static DWORD WINAPI ShPrewarm(LPVOID)
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    if (g_ccProc) {
        DWORD tw = GetTickCount();
        DWORD r = WaitForSingleObject(g_ccProc, 15 * 60 * 1000);
        DWORD code = 0; GetExitCodeProcess(g_ccProc, &code);
        Log("NewLookCC.exe: %s in %lu ms (exit %lu)", r == WAIT_OBJECT_0 ? "done" : "still running, not waited for", GetTickCount() - tw, code);
        CloseHandle(g_ccProc); g_ccProc = 0;
    }
    DWORD t0 = GetTickCount();
    LONG m0 = g_cacheMisses;
    ShJob& j = g_prewarmJob;
    if (ShCompileAll(&j)) {
        int bad = 0;
        for (int k = 0; k < kShN; ++k) bad += FAILED(j.hr[k]);
        Log("shader cache: ready in the background in %lu ms (%ld compiled, %d failed)", GetTickCount() - t0, g_cacheMisses - m0, bad);
        ShRelease(&j);
    }
    return 0;
}
static void StartShaderPrewarm()
{
    if (!g_cacheDir[0] || g_prewarm) return;
    g_prewarmT0 = GetTickCount();
    StartHelperCompile();
    g_prewarm = CreateThread(0, 1 << 20, ShPrewarm, 0, 0, 0);
}
static bool PrewarmRunning() { return g_prewarm && WaitForSingleObject(g_prewarm, 0) == WAIT_TIMEOUT; }
// 2.2.0-dev.101: while the shaders compile (a new NewLook.hlsl: minutes) a status line on the screen, top left: drawn by
// GDI into a texture of the back buffer's format and copied over it (no shader of ours needed: none is ready yet)
static ID3D11Texture2D* g_stTex;
static DXGI_FORMAT g_stFmt;
static LONG g_stShown = -1;
static const int kStW = 1100, kStH = 30;   // (2.2.0-dev.310: 980 -> 1100, the warm-up text)
// 2.2.0-dev.310: NewLookCC.exe's progress (nlcc.cpp NlccShared; the one warming the cache after an install too: the
// line stood at 0 / 100 while the game waited for it)
struct NlccShared { volatile LONG running, total, done, t0, pid, expect; };
static bool CcProgress(LONG& done, LONG& total, DWORD& t0, LONG& expect)
{
    static DWORD next; static bool on; static LONG d, n, e; static DWORD s;
    DWORD now = GetTickCount();
    if ((LONG)(now - next) >= 0) {
        next = now + 250; on = false;
        HANDLE h = OpenFileMappingA(FILE_MAP_READ, FALSE, "Local\\NewLookCCProgress");
        if (h) {
            const NlccShared* p = (const NlccShared*)MapViewOfFile(h, FILE_MAP_READ, 0, 0, sizeof(NlccShared));
            if (p) { on = p->running != 0 && p->total > 0; d = p->done; n = p->total; s = (DWORD)p->t0; e = p->expect; UnmapViewOfFile(p); }
            CloseHandle(h);
        }
    }
    done = d; total = n; t0 = s; expect = e;
    return on;
}
static void CompileStatusDraw(IDXGISwapChain* sc, ID3D11DeviceContext* ctx)
{
    ID3D11Texture2D* bb = 0;
    if (FAILED(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&bb)) || !bb) return;
    D3D11_TEXTURE2D_DESC bd; bb->GetDesc(&bd);
    int kind = 0;   // 1 BGRA, 2 RGBA, 3 R10G10B10A2
    switch (bd.Format) {
    case DXGI_FORMAT_B8G8R8A8_UNORM: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: case DXGI_FORMAT_B8G8R8A8_TYPELESS: kind = 1; break;
    case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: case DXGI_FORMAT_R8G8B8A8_TYPELESS: kind = 2; break;
    case DXGI_FORMAT_R10G10B10A2_UNORM: case DXGI_FORMAT_R10G10B10A2_TYPELESS: kind = 3; break;
    default: break;
    }
    if (!kind || bd.SampleDesc.Count != 1 || bd.Width < (UINT)kStW + 40 || bd.Height < (UINT)kStH + 40) {
        static bool said; if (!said) { said = true; Log("status line: the back buffer's format %d (x%u) not handled", (int)bd.Format, bd.SampleDesc.Count); }
        bb->Release(); return;
    }
    if (g_stTex && g_stFmt != bd.Format) { g_stTex->Release(); g_stTex = 0; }
    if (!g_stTex) {
        D3D11_TEXTURE2D_DESC d = {};
        d.Width = kStW; d.Height = kStH; d.MipLevels = 1; d.ArraySize = 1; d.Format = bd.Format; d.SampleDesc.Count = 1;
        d.Usage = D3D11_USAGE_DEFAULT;
        if (FAILED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_stTex))) { bb->Release(); return; }
        g_stFmt = bd.Format; g_stShown = -1;
        Log("status line: shown while the shaders compile");
    }
    LONG done = g_prewarmJob.done;
    if (done > kShN) done = kShN;
    DWORD sec = (GetTickCount() - g_prewarmT0) / 1000;
    LONG ccDone = 0, ccTotal = 0, ccExp = 0; DWORD ccT0 = 0;
    bool cc = done == 0 && CcProgress(ccDone, ccTotal, ccT0, ccExp);   // (2.2.0-dev.310: NewLookCC.exe still warming the cache)
    long left = -1;
    if (cc) {
        DWORD el = GetTickCount() - ccT0;
        if (ccExp > 0) left = ccExp > (LONG)el + 5000 ? (long)((ccExp - (LONG)el) / 1000) : 5;   // (the last full run's time; the big ones come last, a share by count would lie)
    }
    LONG key = cc ? 0x40000000 + ccDone * 65536 + (LONG)(left < 0 ? 0 : left > 65535 ? 65535 : left) : done * 4096 + (LONG)sec;
    if (key != g_stShown) {
        g_stShown = key;
        char s[220];
        if (cc && left >= 0)
            _snprintf(s, sizeof(s) - 1, "NewLook: warming the shader cache after an update %ld / %ld, ~%ld:%02ld left (in the background)  -  the effects switch on by themselves",
                      (long)ccDone, (long)ccTotal, left / 60, left % 60);
        else if (cc)
            _snprintf(s, sizeof(s) - 1, "NewLook: warming the shader cache after an update %ld / %ld (in the background, a few minutes)  -  the effects switch on by themselves",
                      (long)ccDone, (long)ccTotal);
        else
            _snprintf(s, sizeof(s) - 1, "NewLook: loading shaders %ld / %d  (%lu s)  -  the effects switch on after", (long)done, kShN, (unsigned long)sec);
        s[sizeof(s) - 1] = 0;
        HDC dc = CreateCompatibleDC(0);
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = kStW; bi.bmiHeader.biHeight = -kStH;
        bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
        void* bits = 0;
        HBITMAP bm = dc ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, 0, 0) : 0;
        if (bm && bits) {
            HGDIOBJ ob = SelectObject(dc, bm);
            HFONT f = CreateFontA(-16, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, ANSI_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, "Segoe UI");
            HGDIOBJ of = SelectObject(dc, f);
            RECT r = { 0, 0, kStW, kStH };
            HBRUSH br = CreateSolidBrush(RGB(16, 18, 22));
            FillRect(dc, &r, br); DeleteObject(br);
            RECT bar = { 0, kStH - 3, (LONG)(kStW * done / kShN), kStH };
            HBRUSH bg = CreateSolidBrush(RGB(70, 170, 90));
            FillRect(dc, &bar, bg); DeleteObject(bg);
            SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(235, 235, 235));
            TextOutA(dc, 10, 5, s, (int)strlen(s));
            GdiFlush();
            unsigned* px = (unsigned*)bits;
            for (int k = 0; k < kStW * kStH; ++k) {
                unsigned c = px[k] & 0xffffff, r8 = (c >> 16) & 255, g8 = (c >> 8) & 255, b8 = c & 255;
                px[k] = kind == 1 ? (c | 0xff000000u) : kind == 2 ? (0xff000000u | (b8 << 16) | (g8 << 8) | r8)
                      : (3u << 30) | ((b8 * 1023 / 255) << 20) | ((g8 * 1023 / 255) << 10) | (r8 * 1023 / 255);
            }
            ctx->UpdateSubresource(g_stTex, 0, 0, bits, kStW * 4, 0);
            SelectObject(dc, of); DeleteObject(f);
            SelectObject(dc, ob);
        }
        if (bm) DeleteObject(bm);
        if (dc) DeleteDC(dc);
    }
    ctx->CopySubresourceRegion(bb, 0, 24, 24, 0, g_stTex, 0, 0);
    bb->Release();
}

static bool CompileShaders(ID3D11Device* dev)
{
    DWORD t0 = GetTickCount();
    if (g_prewarm) {   // (still at it: its results are the cache's)
        WaitForSingleObject(g_prewarm, INFINITE);
        CloseHandle(g_prewarm);
        g_prewarm = 0;
    }
    LONG h0 = g_cacheHits, m0 = g_cacheMisses;
    static ShJob j;
    if (!ShCompileAll(&j)) { sprintf(g_compileError, "NewLook.hlsl not found"); Log("%s", g_compileError); return false; }
    ID3D11DeviceChild* made[kShN] = {};
    bool ok = true;
    for (int k = 0; k < kShN && ok; ++k) {
        HRESULT hr = j.hr[k];
        if (kShList[k].target[0] == 'c') {   // (2.2.0-dev.526: a compute shader: FL 11 only, never fatal)
            if (FAILED(hr) || !j.code[k]) {
                if (Fl11()) Log("compute shader %s not made: %s", kShList[k].entry, j.err[k] ? (const char*)j.err[k]->GetBufferPointer() : "compile failed");
            } else if (FAILED(dev->CreateComputeShader(j.code[k]->GetBufferPointer(), j.code[k]->GetBufferSize(), 0, (ID3D11ComputeShader**)&made[k]))) {
                Log("create compute shader %s failed", kShList[k].entry); made[k] = 0;
            }
            continue;
        }
        if (FAILED(hr) || !j.code[k]) {
            _snprintf(g_compileError, sizeof(g_compileError) - 1, "%s", j.err[k] ? (const char*)j.err[k]->GetBufferPointer() : "compile failed");
            Log("shader compile error (%s%s%s): %s", kShList[k].entry, kShList[k].depth ? " depth" : "", kShList[k].blend ? " blend" : "", g_compileError);
            ok = false;
        } else {
            if (kShList[k].target[0] == 'v')
                hr = dev->CreateVertexShader(j.code[k]->GetBufferPointer(), j.code[k]->GetBufferSize(), 0, (ID3D11VertexShader**)&made[k]);
            else
                hr = dev->CreatePixelShader(j.code[k]->GetBufferPointer(), j.code[k]->GetBufferSize(), 0, (ID3D11PixelShader**)&made[k]);
            if (FAILED(hr)) { sprintf(g_compileError, "create shader %s failed %08lx", kShList[k].entry, hr); Log("%s", g_compileError); ok = false; }
        }
    }
    ShRelease(&j);
    Log("NewLook.hlsl: %lu ms (%ld from the cache, %ld compiled)", GetTickCount() - t0, g_cacheHits - h0, g_cacheMisses - m0);
    if (!ok) {
        for (int k = 0; k < kShN; ++k) if (made[k]) made[k]->Release();
        return false;
    }
    ID3D11DeviceChild** dst[kShN] = { (ID3D11DeviceChild**)&g_psSun[0], (ID3D11DeviceChild**)&g_psSun[1], (ID3D11DeviceChild**)&g_psSun[2],
                                   (ID3D11DeviceChild**)&g_psSun[3], (ID3D11DeviceChild**)&g_psHalf, (ID3D11DeviceChild**)&g_psGIBlur,
                                   (ID3D11DeviceChild**)&g_psAir, (ID3D11DeviceChild**)&g_vsText, (ID3D11DeviceChild**)&g_psText,
                                   (ID3D11DeviceChild**)&g_psSnap, (ID3D11DeviceChild**)&g_psCam,
                                   (ID3D11DeviceChild**)&g_psEmit, (ID3D11DeviceChild**)&g_psEditor, (ID3D11DeviceChild**)&g_psTiles, (ID3D11DeviceChild**)&g_psLamps, (ID3D11DeviceChild**)&g_psGrade, (ID3D11DeviceChild**)&g_psABlur, (ID3D11DeviceChild**)&g_psSSR,
                                   (ID3D11DeviceChild**)&g_psSSRApply, (ID3D11DeviceChild**)&g_psSSRBlur, (ID3D11DeviceChild**)&g_psLampFix,
                                   (ID3D11DeviceChild**)&g_psWetGloss, (ID3D11DeviceChild**)&g_psWetGlossAdd,
                                   (ID3D11DeviceChild**)&g_psSunMask, (ID3D11DeviceChild**)&g_psSunTemporal, (ID3D11DeviceChild**)&g_psSunUp,
                                   (ID3D11DeviceChild**)&g_psPano, (ID3D11DeviceChild**)&g_psCity, (ID3D11DeviceChild**)&g_psCarGlass,
                                   (ID3D11DeviceChild**)&g_vsRain, (ID3D11DeviceChild**)&g_psRain, (ID3D11DeviceChild**)&g_vsSplash, (ID3D11DeviceChild**)&g_psSplash,
                                   (ID3D11DeviceChild**)&g_vsLens, (ID3D11DeviceChild**)&g_psLens, (ID3D11DeviceChild**)&g_psSSRSharp,
                                   (ID3D11DeviceChild**)&g_psTileZ, (ID3D11DeviceChild**)&g_psCbFill,
                                   (ID3D11DeviceChild**)&g_psSunLean[0][0], (ID3D11DeviceChild**)&g_psSunLean[0][1],
                                   (ID3D11DeviceChild**)&g_psSunLean[0][2], (ID3D11DeviceChild**)&g_psSunLean[0][3],
                                   (ID3D11DeviceChild**)&g_psSunLean[1][0], (ID3D11DeviceChild**)&g_psSunLean[1][1],
                                   (ID3D11DeviceChild**)&g_psSunLean[1][2], (ID3D11DeviceChild**)&g_psSunLean[1][3],
                                   (ID3D11DeviceChild**)&g_psSSRAir, (ID3D11DeviceChild**)&g_psSeason,
                                   (ID3D11DeviceChild**)&g_vsLeaf, (ID3D11DeviceChild**)&g_psLeaf,
                                   (ID3D11DeviceChild**)&g_vsTrail, (ID3D11DeviceChild**)&g_psTrail,
                                   (ID3D11DeviceChild**)&g_vsSmoke, (ID3D11DeviceChild**)&g_psSmoke,
                                   (ID3D11DeviceChild**)&g_vsSmokeUp, (ID3D11DeviceChild**)&g_psSmokeUp,
                                   (ID3D11DeviceChild**)&g_vsPlate, (ID3D11DeviceChild**)&g_psPlate,
                                   (ID3D11DeviceChild**)&g_vsTrPath, (ID3D11DeviceChild**)&g_psTrPath,
                                   (ID3D11DeviceChild**)&g_psPhotoBlur, (ID3D11DeviceChild**)&g_psPhotoDof, (ID3D11DeviceChild**)&g_psLampGlow,
                                   (ID3D11DeviceChild**)&g_psStarBright, (ID3D11DeviceChild**)&g_psStarStreak, (ID3D11DeviceChild**)&g_psStarAdd,
                                   (ID3D11DeviceChild**)&g_vsStarMask, (ID3D11DeviceChild**)&g_psStarMask, (ID3D11DeviceChild**)&g_psStarWiden,
                                   (ID3D11DeviceChild**)&g_vsFar, (ID3D11DeviceChild**)&g_psFar, (ID3D11DeviceChild**)&g_psLampsLite,
                                   (ID3D11DeviceChild**)&g_psLampsA, (ID3D11DeviceChild**)&g_psLampsB,
                                   (ID3D11DeviceChild**)&g_psLampFull, (ID3D11DeviceChild**)&g_psLampFullAll, (ID3D11DeviceChild**)&g_psGlowWarp, (ID3D11DeviceChild**)&g_psSSRDbg,
                                   (ID3D11DeviceChild**)&g_vsLp, (ID3D11DeviceChild**)&g_psLp, (ID3D11DeviceChild**)&g_vsGlow, (ID3D11DeviceChild**)&g_psGlow, (ID3D11DeviceChild**)&g_vsCone, (ID3D11DeviceChild**)&g_psCone,
                                   (ID3D11DeviceChild**)&g_vsScan, (ID3D11DeviceChild**)&g_psScan,   // (2.2.0-dev.264)
                                   (ID3D11DeviceChild**)&g_psLampsBk, (ID3D11DeviceChild**)&g_psLampsABk,   // (2.2.0-dev.268)
                                   (ID3D11DeviceChild**)&g_psBakePre, (ID3D11DeviceChild**)&g_psLampsBk0, (ID3D11DeviceChild**)&g_psLampsABk0,   // (2.2.0-dev.269)
                                   (ID3D11DeviceChild**)&g_psLampsBD, (ID3D11DeviceChild**)&g_psLampPenTint,   // (2.2.0-dev.270)
                                   (ID3D11DeviceChild**)&g_psLampsB1, (ID3D11DeviceChild**)&g_psLampsB1D, (ID3D11DeviceChild**)&g_psLampsB2,
                                   (ID3D11DeviceChild**)&g_psLampRayMark, (ID3D11DeviceChild**)&g_psLampRayTint,
                                   (ID3D11DeviceChild**)&g_psCarBlk16, (ID3D11DeviceChild**)&g_psCarBlk8,   // (2.2.0-dev.271)
                                   (ID3D11DeviceChild**)&g_vsBolt, (ID3D11DeviceChild**)&g_psBolt,
                                   (ID3D11DeviceChild**)&g_vsMshScatter, (ID3D11DeviceChild**)&g_psMshScatter, (ID3D11DeviceChild**)&g_vsMshFull,
                                   (ID3D11DeviceChild**)&g_psMshKeep, (ID3D11DeviceChild**)&g_vsMshMesh, (ID3D11DeviceChild**)&g_psMshMesh,
                                   (ID3D11DeviceChild**)&g_psMshKeepF, (ID3D11DeviceChild**)&g_psMshSmooth, (ID3D11DeviceChild**)&g_psHueTone, (ID3D11DeviceChild**)&g_psRays, (ID3D11DeviceChild**)&g_psEditorOv, (ID3D11DeviceChild**)&g_psSeen, (ID3D11DeviceChild**)&g_psWetAlb, (ID3D11DeviceChild**)&g_csTiles,
                                   (ID3D11DeviceChild**)&g_psMbVel, (ID3D11DeviceChild**)&g_psMbTile, (ID3D11DeviceChild**)&g_psMbNbr, (ID3D11DeviceChild**)&g_psMbWheelA,
                                   (ID3D11DeviceChild**)&g_psMbWheelB, (ID3D11DeviceChild**)&g_psMbGather, (ID3D11DeviceChild**)&g_psMbAlpha };   // (2.2.0-dev.529: mblur.inc)   // (2.2.0-dev.526)   // (2.2.0-dev.429)   // (2.2.0-dev.418)   // (2.2.0-dev.397)   // (2.2.0-dev.391)   // (2.2.0-dev.377)   // (2.2.0-dev.376)   // (2.2.0-dev.347)
    for (int k = 0; k < kShN; ++k) { if (*dst[k]) (*dst[k])->Release(); *dst[k] = made[k]; }
    g_compileError[0] = 0;
    Log("NewLook.hlsl compiled");
    return true;
}

static bool EnsureResources(ID3D11DeviceContext* ctx)
{
    static bool done;
    if (done) return g_psSun[0] != 0;
    if (!g_compile) {
        static bool said;
        if (!said) { said = true; Log("resources: waiting for the shader compiler"); }
        return false;
    }
    // 2.2.0-dev.101: the cache still being filled (a new NewLook.hlsl): the game goes on without us meanwhile, a status line
    // says so (CompileStatusDraw). dev.98 did so too and crashed (8 PS_Sun compiles at once: the address space); since
    // dev.100 they wait for it. dev.99/100 waited here: the game hung for minutes
    if (PrewarmRunning()) {
        static bool said;
        if (!said) { said = true; Log("resources: the shaders still compiling in the background, the game goes on without us"); }
        return false;
    }
    done = true;
    Log("resources: creating (device %p)", g_dev);
    if (!g_dev) ctx->GetDevice(&g_dev);
    if (!g_dev) return false;
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = sizeof(LightCB);
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    NlBuf(__FILE__, __LINE__, &bd, 0, &g_cb);
    bd.ByteWidth = 16;
    NlBuf(__FILE__, __LINE__, &bd, 0, &g_cbText);
    D3D11_SAMPLER_DESC sd = {};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    g_dev->CreateSamplerState(&sd, &g_sPoint);
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    g_dev->CreateSamplerState(&sd, &g_sText);
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    g_dev->CreateSamplerState(&sd, &g_sWrap);
    D3D11_BLEND_DESC bl = {};
    bl.RenderTarget[0].BlendEnable = TRUE;
    bl.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bl.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bl.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bl.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bl.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
    bl.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bl.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    g_dev->CreateBlendState(&bl, &g_blendAlpha);
    // colour = src0 + dest * src1, alpha kept
    bl.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
    bl.RenderTarget[0].DestBlend = D3D11_BLEND_SRC1_COLOR;
    bl.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
    bl.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
    if (FAILED(g_dev->CreateBlendState(&bl, &g_blendDual))) Log("dual-source blend state failed: frame copies stay on");
    // colour = src.rgb + dest * src.a, alpha kept
    bl.RenderTarget[0].DestBlend = D3D11_BLEND_SRC_ALPHA;
    g_dev->CreateBlendState(&bl, &g_blendAir);
    D3D11_RASTERIZER_DESC rd = {};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = TRUE;
    g_dev->CreateRasterizerState(&rd, &g_rsNoCull);
    return CompileShaders(g_dev);
}

static bool EnsureCopy(ID3D11Texture2D* rt, ID3D11RenderTargetView* rtv)
{
    D3D11_TEXTURE2D_DESC d;
    rt->GetDesc(&d);
    if (d.SampleDesc.Count != 1) return false;
    if (g_copy && g_copyDesc.Width == d.Width && g_copyDesc.Height == d.Height && g_copyDesc.Format == d.Format) return true;
    if (g_copySrv) { g_copySrv->Release(); g_copySrv = 0; }
    if (g_copy) { g_copy->Release(); g_copy = 0; }
    D3D11_TEXTURE2D_DESC c = d;
    c.MipLevels = 1;
    c.ArraySize = 1;
    c.Usage = D3D11_USAGE_DEFAULT;
    c.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    c.CPUAccessFlags = 0;
    c.MiscFlags = 0;
    if (d.MipLevels != 1 || d.ArraySize != 1) return false;
    if (FAILED(NlTex2D(__FILE__, __LINE__, &c, 0, &g_copy))) { Log("copy texture create failed (fmt %d)", d.Format); return false; }
    D3D11_RENDER_TARGET_VIEW_DESC rv;
    rtv->GetDesc(&rv);
    D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
    sv.Format = rv.Format;
    sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    sv.Texture2D.MipLevels = 1;
    if (FAILED(g_dev->CreateShaderResourceView(g_copy, &sv, &g_copySrv))) { Log("copy SRV create failed (fmt %d)", rv.Format); return false; }
    g_copyDesc = c;
    Log("lighting buffer %ux%u format %d (view %d)", d.Width, d.Height, d.Format, rv.Format);
    return true;
}

static bool Immediate(ID3D11DeviceContext* ctx);
static volatile LONG g_dumpsLeft = 3;

// Detailed log of one sun pass: variant, inputs and the game's constants (read back from the GPU).
static void DumpPass(ID3D11DeviceContext* ctx, SunInfo* s)
{
    int idx = (int)(s - g_sun) + 1;
    Log("dump: variant #%d ps %p: depth t%d normal t%d diffuse t%d spec t%d add t%d shadow t%d cloud t%d vfx t%d cmp s%d lambert %d ashikhmin %d",
        idx, s->ps, s->tDepth, s->tNormal, s->tDiffuse, s->tSpec, s->tAdd, s->tShadow, s->tCloud, s->tVfx, s->sCmp, s->lambert, s->ashikhmin);
    if (s->tShadow >= 0) {
        ID3D11ShaderResourceView* v = 0;
        ctx->PSGetShaderResources(s->tShadow, 1, &v);
        if (v) {
            D3D11_SHADER_RESOURCE_VIEW_DESC vd; v->GetDesc(&vd);
            ID3D11Resource* r = 0; v->GetResource(&r);
            ID3D11Texture2D* t = 0; if (r) r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t);
            D3D11_TEXTURE2D_DESC td = {}; if (t) t->GetDesc(&td);
            Log("dump: shadow map %ux%u tex fmt %d view fmt %d", td.Width, td.Height, td.Format, vd.Format);
            if (t) t->Release(); if (r) r->Release(); v->Release();
        } else Log("dump: shadow map slot is EMPTY");
        ID3D11SamplerState* sm = 0;
        if (s->sCmp >= 0) ctx->PSGetSamplers(s->sCmp, 1, &sm);
        if (sm) { D3D11_SAMPLER_DESC sd; sm->GetDesc(&sd); Log("dump: cmp sampler filter %d func %d", sd.Filter, sd.ComparisonFunc); sm->Release(); }
        else Log("dump: comparison sampler EMPTY");
    }
    for (int b = 0; b < 2; ++b) {
        ID3D11Buffer* cb = 0;
        ctx->PSGetConstantBuffers(b, 1, &cb);
        if (!cb) { Log("dump: cb%d empty", b); continue; }
        D3D11_BUFFER_DESC bd; cb->GetDesc(&bd);
        D3D11_BUFFER_DESC sd = bd; sd.Usage = D3D11_USAGE_STAGING; sd.BindFlags = 0; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ; sd.MiscFlags = 0;
        ID3D11Buffer* st = 0;
        if (SUCCEEDED(NlBuf(__FILE__, __LINE__, &sd, 0, &st))) {
            ctx->CopyResource(st, cb);
            D3D11_MAPPED_SUBRESOURCE m;
            if (SUCCEEDED(ctx->Map(st, 0, D3D11_MAP_READ, 0, &m))) {
                const float* f = (const float*)m.pData;
                int n4 = bd.ByteWidth / 16;
                for (int i = 0; i < n4 && i < 40; ++i)
                    Log("dump: cb%d[%2d] = %10.4f %10.4f %10.4f %10.4f", b, i, f[i * 4], f[i * 4 + 1], f[i * 4 + 2], f[i * 4 + 3]);
                ctx->Unmap(st, 0);
            }
            st->Release();
        }
        cb->Release();
    }
    {
        ID3D11RenderTargetView* rv[8] = {};
        ID3D11DepthStencilView* dv = 0;
        ctx->OMGetRenderTargets(8, rv, &dv);
        int nrt = 0;
        for (int k = 0; k < 8; ++k) if (rv[k]) { ++nrt; rv[k]->Release(); }
        ID3D11BlendState* bs = 0; FLOAT bf[4]; UINT bm;
        ctx->OMGetBlendState(&bs, bf, &bm);
        D3D11_BLEND_DESC bd = {};
        if (bs) { bs->GetDesc(&bd); bs->Release(); }
        Log("dump: %d render targets, depth %d, blend %d (src %d dest %d op %d, alpha src %d dest %d)", nrt, dv != 0,
            bd.RenderTarget[0].BlendEnable, bd.RenderTarget[0].SrcBlend, bd.RenderTarget[0].DestBlend, bd.RenderTarget[0].BlendOp,
            bd.RenderTarget[0].SrcBlendAlpha, bd.RenderTarget[0].DestBlendAlpha);
        if (dv) dv->Release();
    }
    Log("dump: offsets keycol %d keydir %d C %d C2 %d arr4 %d scale %d w2l %d view %d camdir %d mask %d",
        s->oKeyCol, s->oKeyDir, s->oC, s->oC2, s->oArr4, s->oScale, s->oW2L, s->oView, s->oCamDir, s->oMask);
}

// Our extra draw right after a sun-pass draw.
// The game's draw call, to repeat it with our shader.
enum DrawKind { DK_DRAW, DK_INDEXED, DK_INSTANCED, DK_INDEXED_INSTANCED };
struct DrawCall { DrawKind kind; UINT a, b, c, e; INT base; };
// world editor (worldedit.inc): before a draw (draw it, skip it, or draw it with our matrix), after it; the constant-buffer copies
enum { WE_DRAW, WE_SKIP, WE_SUBST, WE_SPLIT };
static int WeBefore(ID3D11DeviceContext* ctx, const DrawCall& d);
static bool TkVsCb(ID3D11DeviceContext* ctx, int slot, ID3D11Buffer** out);   // 2.2.0-dev.458 (engtok.inc): the engine's own VS constant buffer binding
static void WeSplitDraw(ID3D11DeviceContext* ctx, const DrawCall& d);   // a model with edited parts, drawn piece group by group
static void WeEnd(ID3D11DeviceContext* ctx, const DrawCall& d, int we);
static unsigned long long g_weCopyFrom;   // 1.58: the key of the draw now going on, kept for its copies (worldedit.inc)
static void WeCopiesDraw(ID3D11DeviceContext* ctx, const DrawCall& d);
static void CbsOnMap(ID3D11Resource* r, D3D11_MAP type, D3D11_MAPPED_SUBRESOURCE* m);
static void CbsOnUnmap(ID3D11Resource* r);
static void CbsOnUpdate(ID3D11Resource* r, const D3D11_BOX* box, const void* data);
static void ScBufWritten(ID3D11Resource* r);   // 2.2.0-dev.319 (sunshadow.inc): a vertex / index buffer written
struct VsInfo;
static unsigned long long WeInstKey(ID3D11DeviceContext* ctx, VsInfo* e, const DrawCall& d, unsigned long long* mesh, float* T, bool* placed, float* scale);
static int WeCbNow(ID3D11Buffer* b, const unsigned char** data, UINT* size, unsigned* ver = 0);
static void WeCbImm(ID3D11Buffer* b);   // 2.2.0-dev.419 (worldedit.inc)
static int CbsCount();   // worldedit.inc
static unsigned g_cbsRbDone;
static int g_cbWhy;   // 2.2.0-dev.53: why WeCbNow had no copy: 1 not known yet, 2 table full, 3 being written, 4 not copied (immutable etc.), 5 not filled yet   // worldedit.inc (1.96: ver: the copy's fill number)
static void CoronaNote(const void* code, SIZE_T size, void* sh);               // sunshadow.inc
static void SkyReflNote(const void* code, SIZE_T size, void* sh);              // skyrefl.inc (1.94)
static void VsGliNote(const void* code, SIZE_T size, void* sh);   // skyrefl.inc (2.2.0-dev.39)
static float WeBakedK();   // worldedit.inc (2.2.0-dev.41)
static void WeGlowBefore(ID3D11DeviceContext* ctx);   // worldedit.inc (2.2.0-dev.417)
static void WeGlowAfter(ID3D11DeviceContext* ctx);
static bool WeKeyed();
static void FlareNote(const void* code, SIZE_T size, void* sh, bool vs);       // sunshadow.inc
static void Replay(ID3D11DeviceContext* ctx, const DrawCall& d);
static volatile LONG g_captureReq;
static void Capture(ID3D11DeviceContext* ctx, SunInfo* s, const DrawCall& dc, struct LightCB* cb, ID3D11RenderTargetView* rtv,
                    ID3D11DepthStencilView* dsv);

static void SunPassLocked(ID3D11DeviceContext* ctx, SunInfo* s, const DrawCall& dc);
static void SsNote(ID3D11DeviceContext* ctx, ID3D11Texture2D* camRec, int oKeyDir, int oKeyCol);           // sunshadow.inc
static bool g_ssFullDay;
static float g_sunSky[3] = { 0, -1, 0 }, g_sunSkyW, g_nightF;
static float g_starPole[3], g_starAng;   // 2.2.0-dev.199: the night sky's pole (our sun's path's axis) and the hour angle (sky.inc SK17)
static float g_sunDisc[2], g_moonDisc[4], g_skyLum;
static float g_hazeMul = 1;                           // 1.36: the haze by the clock (x HazeAmount)   // 1.35: our sun's disc (strength, warmth), the moon's (towards, strength); the sky's light for the haze   // 1.33: the sun for the sky (at night under the horizon), its light; the night's share (0..1)
static float g_sunOurs[3] = { 0, -1, 0 }, g_sunCol[3], g_sunW;   // our sun (SunPath, sunshadow.inc): light -> scene, colour, its light
static float g_sunG = 1;                                          // the game's key light's share (1 at night: the moon)
static bool g_sunMoonMaps;                                        // it gets our maps (MoonShadows, our maps on at night)
static bool g_sunActive;
static bool SsMaskPass(ID3D11DeviceContext* ctx, const DrawCall& dc, ID3D11ShaderResourceView* prevCam);
static void SsUnbind(ID3D11DeviceContext* ctx);
static CRITICAL_SECTION g_passLock;
static void FolTransPass(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rt);   // 2.2.0-dev.498 (foliage.inc)
static void SunPass(ID3D11DeviceContext* ctx, SunInfo* s, const DrawCall& dc)
{
    // deferred contexts may record on several threads; our copy texture and constants are shared
    EnterCriticalSection(&g_passLock);
    ID3D11RenderTargetView* sunRt = 0;
    ctx->OMGetRenderTargets(1, &sunRt, 0);   // (dev.498: the sun draw's target: the sun through the leaves added to it)
    SunPassLocked(ctx, s, dc);
    FolTransPass(ctx, sunRt);
    if (sunRt) sunRt->Release();
    LeaveCriticalSection(&g_passLock);
}

// ---------------------------------------------------------------- capture (Shift+U)
// Renders our shader in several debug modes into a small float target and saves PNGs next to
// the plugin (NewLook_capture\), so the buffers can be looked at outside the game.

static unsigned Crc32(const unsigned char* p, size_t n, unsigned c = 0xffffffff)
{
    static unsigned t[256];
    if (!t[1]) for (unsigned i = 0; i < 256; ++i) { unsigned x = i; for (int k = 0; k < 8; ++k) x = x & 1 ? 0xedb88320 ^ (x >> 1) : x >> 1; t[i] = x; }
    for (size_t i = 0; i < n; ++i) c = t[(c ^ p[i]) & 255] ^ (c >> 8);
    return c;
}

static void PngChunk(FILE* f, const char* type, const unsigned char* d, unsigned n)
{
    unsigned char hdr[8] = { (unsigned char)(n >> 24), (unsigned char)(n >> 16), (unsigned char)(n >> 8), (unsigned char)n,
                             (unsigned char)type[0], (unsigned char)type[1], (unsigned char)type[2], (unsigned char)type[3] };
    fwrite(hdr, 1, 8, f);
    if (n) fwrite(d, 1, n, f);
    unsigned c = Crc32(hdr + 4, 4);
    if (n) c = Crc32(d, n, c);
    c ^= 0xffffffff;
    unsigned char cc[4] = { (unsigned char)(c >> 24), (unsigned char)(c >> 16), (unsigned char)(c >> 8), (unsigned char)c };
    fwrite(cc, 1, 4, f);
}

static void WritePng(const char* path, const unsigned char* rgb, int w, int h)
{
    FILE* f = fopen(path, "wb");
    if (!f) return;
    static const unsigned char sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    fwrite(sig, 1, 8, f);
    unsigned char ih[13] = { (unsigned char)(w >> 24), (unsigned char)(w >> 16), (unsigned char)(w >> 8), (unsigned char)w,
                             (unsigned char)(h >> 24), (unsigned char)(h >> 16), (unsigned char)(h >> 8), (unsigned char)h, 8, 2, 0, 0, 0 };
    PngChunk(f, "IHDR", ih, 13);
    // zlib stream made of stored (uncompressed) blocks
    size_t row = (size_t)w * 3 + 1, raw = (size_t)h * row;
    unsigned char* r = (unsigned char*)malloc(raw);
    for (int y = 0; y < h; ++y) { r[y * row] = 0; memcpy(r + y * row + 1, rgb + (size_t)y * w * 3, (size_t)w * 3); }
    size_t blocks = (raw + 65534) / 65535;
    unsigned char* z = (unsigned char*)malloc(2 + raw + blocks * 5 + 4);
    size_t o = 0;
    z[o++] = 0x78; z[o++] = 0x01;
    unsigned a = 1, b = 0;
    for (size_t i = 0; i < raw; ++i) { a = (a + r[i]) % 65521; b = (b + a) % 65521; }
    for (size_t p = 0; p < raw; p += 65535) {
        unsigned len = (unsigned)(raw - p < 65535 ? raw - p : 65535);
        z[o++] = p + len >= raw ? 1 : 0;
        z[o++] = (unsigned char)(len & 255); z[o++] = (unsigned char)(len >> 8);
        z[o++] = (unsigned char)(~len & 255); z[o++] = (unsigned char)((~len >> 8) & 255);
        memcpy(z + o, r + p, len); o += len;
    }
    unsigned ad = (b << 16) | a;
    z[o++] = (unsigned char)(ad >> 24); z[o++] = (unsigned char)(ad >> 16); z[o++] = (unsigned char)(ad >> 8); z[o++] = (unsigned char)ad;
    PngChunk(f, "IDAT", z, (unsigned)o);
    PngChunk(f, "IEND", 0, 0);
    fclose(f);
    free(r);
    free(z);
}

static void Capture(ID3D11DeviceContext* ctx, SunInfo* s, const DrawCall& dc, LightCB* cb, ID3D11RenderTargetView* rtv,
                    ID3D11DepthStencilView* dsv)
{
    const int W = 1280, H = 720;
    char dir[MAX_PATH];
    sprintf(dir, "%sNewLook_capture", g_dir);
    CreateDirectoryA(dir, 0);
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = W; td.Height = H; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_RENDER_TARGET;
    ID3D11Texture2D *tex = 0, *st = 0;
    ID3D11RenderTargetView* trtv = 0;
    if (FAILED(NlTex2D(__FILE__, __LINE__, &td, 0, &tex)) || FAILED(g_dev->CreateRenderTargetView(tex, 0, &trtv))) { Log("capture: target failed"); return; }
    td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(NlTex2D(__FILE__, __LINE__, &td, 0, &st))) { Log("capture: staging failed"); trtv->Release(); tex->Release(); return; }
    D3D11_VIEWPORT savedVp[16];
    UINT nVp = 16;
    ctx->RSGetViewports(&nVp, savedVp);
    D3D11_VIEWPORT vp = { 0, 0, (float)W, (float)H, 0, 1 };
    ctx->RSSetViewports(1, &vp);
    struct Shot { int mode; const char* name; bool hdr; } shots[] = {
        { 13, "01_game_before", true }, { 0, "02_with_mod", true }, { 7, "03_game_sun_light", true },
        { 10, "04_additive_buffer", true }, { 9, "05_everything_but_sun", true }, { 5, "06_shadow_game", false },
        { 4, "07_shadow_new_with_contact", false }, { 2, "08_contact_mask", false }, { 3, "09_ao_mask", false },
        { 11, "10_diffuse_alpha", false }, { 12, "11_n_dot_l", false }, { 14, "12_albedo", false }, { 15, "13_cloud_alpha_factor", false },
        { 16, "14_caster_distance", false }, { 17, "15_penumbra_width", false }, { 18, "16_cascades", false },
        { 19, "17_haze_amount", false }, { 20, "18_light_shafts", false },
        { 25, "19_gloss", false }, { 26, "20_specular", false }, { 27, "21_rain_wetness", false },
        // 2.2.0-dev.112: what else adds up in 02 (a facet's patch came from none of the above)
        { 21, "22_bounce_x4", false }, { 34, "23_sky_reflected_x4", false }, { 40, "24_sun_game_r_ours_g_x4", false },
        { 44, "25_overcast_ratio_r_used_g_deck_b", false }, { 45, "26_sky_light_factor_x05", false } };
    LightCB c = *cb;
    c.P5[2] = 0; c.P5[3] = 0;   // compute everything in place at the capture size
    c.size[0] = (float)W;
    c.size[1] = (float)H;
    float expo = 0;
    unsigned char* rgb = (unsigned char*)malloc(W * H * 3);
    for (int k = 0; k < (int)(sizeof(shots) / sizeof(shots[0])); ++k) {
        c.L2[3] = shots[k].mode;
        D3D11_MAPPED_SUBRESOURCE m;
        if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &c, sizeof(c)); ctx->Unmap(g_cb, 0); }
        float clear[4] = { 0, 0, 0, 0 };
        ctx->ClearRenderTargetView(trtv, clear);
        OmSet(ctx, 1, &trtv, 0);
        oPSSetShader(ctx, g_psSun[0], 0, 0);
        Replay(ctx, dc);
        ctx->CopyResource(st, tex);
        if (FAILED(ctx->Map(st, 0, D3D11_MAP_READ, 0, &m))) continue;
        if (shots[k].hdr && expo == 0) {  // one exposure for all colour shots, from the game's image
            double sum = 0;
            int n = 0;
            for (int y = 0; y < H; y += 4)
                for (int x = 0; x < W; x += 4) {
                    const float* px = (const float*)((char*)m.pData + y * m.RowPitch) + x * 4;
                    float l = 0.2126f * px[0] + 0.7152f * px[1] + 0.0722f * px[2];
                    if (l > 0 && l < 1e6f) { sum += log(l + 1e-4); ++n; }
                }
            expo = n ? (float)(0.18 / exp(sum / n)) : 1.0f;
            Log("capture: exposure %.3f", expo);
        }
        double mn = 1e30, mx = -1e30, avg = 0;
        for (int y = 0; y < H; ++y) {
            const float* px = (const float*)((char*)m.pData + y * m.RowPitch);
            for (int x = 0; x < W; ++x)
                for (int ch = 0; ch < 3; ++ch) {
                    float v = px[x * 4 + ch];
                    if (!(v == v)) v = 0;
                    if (v < mn) mn = v;
                    if (v > mx) mx = v;
                    avg += v;
                    float o = shots[k].hdr ? v * expo / (1 + v * expo) : v;
                    o = o < 0 ? 0 : o > 1 ? 1 : o;
                    rgb[(y * W + x) * 3 + ch] = (unsigned char)(powf(o, shots[k].hdr ? 1 / 2.2f : 1.0f) * 255 + 0.5f);
                }
        }
        ctx->Unmap(st, 0);
        char path[MAX_PATH];
        sprintf(path, "%s\\%s.png", dir, shots[k].name);
        WritePng(path, rgb, W, H);
        Log("capture: %s min %.4f max %.4f mean %.4f", shots[k].name, mn, mx, avg / (W * H * 3));
    }
    free(rgb);
    // back to the game's target and our normal constants
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, cb, sizeof(*cb)); ctx->Unmap(g_cb, 0); }
    OmSet(ctx, 1, &rtv, dsv);
    ctx->RSSetViewports(nVp, savedVp);
    trtv->Release();
    tex->Release();
    st->Release();
    Log("capture saved to %s", dir);
}

// ---------------------------------------------------------------- timing
// GPU time of every pass from D3D11 timestamp queries (read back 4 frames later, never waiting),
// CPU frame time from QueryPerformanceCounter. Shown in the overlay, logged with the stats.

// (snap runs inside air: the mod's total counts air only)
enum { PR_GAMESUN, PR_COPY, PR_HALF, PR_BLUR, PR_LAMPS, PR_SUN, PR_SNAP, PR_SSR, PR_AIR, PR_LOOK, PR_OVERLAY, PR_SSMASK, PR_SHPASS, PR_PAD, PR_EARLY, PR_PROBE,
       PR_CLOUDS, PR_CSHADOW, PR_SKYDRAW, PR_GRASS, PR_TILES, PR_AO, PR_APPLY, PR_AIRPS, PR_WETGLOSS, PR_GRASSMAP, PR_SEASON, PR_LEAVES, PR_RAINFX, PR_LENS, PR_LPASS, PR_LFAR, PR_LGLOW, PR_LFULL, PR_SPANO, PR_SRAY, PR_SBLUR, PR_SSHARP, PR_GCOPY, PR_GBLADE, PR_GOUT, PR_LPA, PR_LPB, PR_EDITOR, PR_MBLUR, PR_COUNT };   // (2.2.0-dev.529: + the motion blur)   // (2.2.0-dev.273: the light pass's A and B apart)   // (2.2.0-dev.129: the grass in parts)   // (1.96f: the sky's: the clouds' march and resolve, their shadow map, the sky draw)
// (1.98b: parts timed apart: in half-res the camera record with the lamps' fix and tiles, its own pass with the AO blur;
// in air the reflections onto the frame, the air itself; and the wet gloss, untimed before)
static const char* kProfNames[PR_COUNT] = { "game sun", "copy", "half-res", "blur", "lamps", "sun", "snap", "reflections", "air (with snap, refl.)", "look", "overlay", "sun shadow mask", "shadow pass (game + ours)", "bench padding", "reflections' copy", "sky probe",
                                            "clouds", "cloud shadows", "sky", "grass", "tiles (in half)", "half pass (in half)", "refl. apply (in air)",
                                            "air itself (in air)", "wet gloss", "grass map (in grass)", "season", "leaves (in air)", "rain, trails, smoke (in air)", "lens drops (in air)", "lamp light pass (in lamps)", "far lamps (in lamps)", "lamp glow pass (in lamps)", "lamps at full size (in sun)", "refl: sky panorama (in rays)", "refl: rays (in rays)", "refl: smoothing (in rays)", "refl: sharp detail (in apply)", "grass copies (in grass)", "grass blades (in grass)", "grass depth + clearing (in grass)",
                                            "lamps A: light, all lamps (in light pass)", "lamps B: 4 strongest shadows (in light pass)", "lamp editor marks (in air)", "motion blur" };
// 1.98b: the mod's own passes, each once (snap, the reflections and the parts of air are in air; the sun shadow mask, the
// tiles and the half pass in half-res). (The quick bench counted the mask twice.)
static const int kModPass[] = { PR_COPY, PR_HALF, PR_BLUR, PR_LAMPS, PR_SUN, PR_AIR, PR_LOOK, PR_EARLY, PR_PROBE, PR_CLOUDS, PR_CSHADOW, PR_SKYDRAW,
                                PR_GRASS, PR_WETGLOSS, PR_SEASON, PR_MBLUR };
static double ModPassMs(const double* g) { double s = 0; for (int k : kModPass) s += g[k]; return s; }
static bool g_skyDrawTimed;   // 1.96f: the sky draw's end mark due (AfterDraw)
// 1.98h: the frame map: marks at the game's views (their sky draws), its sun-shadow pass, its lighting, its final
// picture and our late pass; the GPU time and the game's draws between them, logged with the stats (every 10 s). To see
// what costs in the game's own frame (the traffic: ~10 FPS, none of it in our passes' timings)
enum { FM_VIEW, FM_SHADOW, FM_SHADOW_END, FM_LIGHT, FM_FINAL, FM_AIR, FM_KINDS };
static const int kFmMax = 16;
static LONG g_fmDraws;   // the game's draws this frame (AfterDraw)
struct ProfFrame { ID3D11Query* dis; ID3D11Query* t[PR_COUNT][2]; ID3D11Query* f[2]; bool used[PR_COUNT]; bool live; int tag; unsigned flags;
                   ID3D11Query* m[kFmMax]; int mN; unsigned char mK[kFmMax]; unsigned short mW[kFmMax], mH[kFmMax]; LONG mD[kFmMax], endD; };
static int g_pfTag, g_pfTagRead;   // 1.98c: the pass profile's state for the frame opened next; of the frame read (0: none)
static unsigned g_pfFlagsRead;     // 1.98d: the frame read's states (1 the sun shadow mask missing, 2 no half-res pass, 4 lamp tiles not ready)
static const int kProfLag = 5;
static ProfFrame g_pf[kProfLag];
static int g_pfIdx;
static bool g_profOk, g_profFailed, g_pfStarted;
static double g_gpuMs[PR_COUNT], g_gpuFrameMs, g_cpuFrameMs, g_cpuModMs, g_cpuModAcc;
static unsigned g_profLost;
static LARGE_INTEGER g_qpf, g_lastPresentQpc;

static bool ProfInit()
{
    if (g_profOk || g_profFailed || !g_dev) return g_profOk;
    QueryPerformanceFrequency(&g_qpf);
    D3D11_QUERY_DESC dj = { D3D11_QUERY_TIMESTAMP_DISJOINT, 0 }, ts = { D3D11_QUERY_TIMESTAMP, 0 };
    for (int f = 0; f < kProfLag; ++f) {
        bool ok = SUCCEEDED(g_dev->CreateQuery(&dj, &g_pf[f].dis));
        for (int k = 0; k < PR_COUNT && ok; ++k)
            ok = SUCCEEDED(g_dev->CreateQuery(&ts, &g_pf[f].t[k][0])) && SUCCEEDED(g_dev->CreateQuery(&ts, &g_pf[f].t[k][1]));
        ok = ok && SUCCEEDED(g_dev->CreateQuery(&ts, &g_pf[f].f[0])) && SUCCEEDED(g_dev->CreateQuery(&ts, &g_pf[f].f[1]));
        for (int k = 0; k < kFmMax && ok; ++k) ok = SUCCEEDED(g_dev->CreateQuery(&ts, &g_pf[f].m[k]));   // (1.98h: the frame map)
        if (!ok) { g_profFailed = true; Log("timing: queries not available"); return false; }
    }
    g_profOk = true;
    Log("timing: GPU timestamp queries ready");
    return true;
}

// marks on the immediate context only
static void ProfMark(ID3D11DeviceContext* ctx, int id, int end)
{
    if (!g_pfStarted || !Immediate(ctx)) return;
    ProfFrame& f = g_pf[g_pfIdx];
    ctx->End(f.t[id][end]);
    if (end) f.used[id] = true;
}

// 1.98h: a frame map mark (the immediate context; a view's: the size of what it draws into)
static void FmMark(ID3D11DeviceContext* ctx, int kind)
{
    if (!g_pfStarted || !Immediate(ctx)) return;
    ProfFrame& f = g_pf[g_pfIdx];
    if (f.mN >= kFmMax) return;
    UINT w = 0, h = 0;
    if (kind == FM_VIEW) {
        ID3D11RenderTargetView* rt = 0;
        ctx->OMGetRenderTargets(1, &rt, 0);
        if (rt) {
            ID3D11Resource* r = 0; rt->GetResource(&r);
            ID3D11Texture2D* t = 0; if (r) { r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t); r->Release(); }
            if (t) { D3D11_TEXTURE2D_DESC td; t->GetDesc(&td); w = td.Width; h = td.Height; t->Release(); }
            rt->Release();
        }
    }
    ctx->End(f.m[f.mN]);
    f.mK[f.mN] = (unsigned char)kind; f.mW[f.mN] = (unsigned short)w; f.mH[f.mN] = (unsigned short)h; f.mD[f.mN] = g_fmDraws;
    ++f.mN;
}
// the frames read since the last log: those with the first one's marks summed (the others counted)
static int g_fmRefN;
static unsigned char g_fmRefK[kFmMax];
static unsigned short g_fmRefW[kFmMax], g_fmRefH[kFmMax];
static double g_fmT[kFmMax + 1], g_fmD[kFmMax + 1];
static unsigned g_fmN, g_fmOdd;
static void FmRead(ID3D11DeviceContext* ctx, ProfFrame& f, double ms)
{
    UINT64 a = 0, b = 0, t[kFmMax];
    if (ctx->GetData(f.f[0], &a, 8, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK || ctx->GetData(f.f[1], &b, 8, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK || b < a) return;
    for (int k = 0; k < f.mN; ++k)
        if (ctx->GetData(f.m[k], &t[k], 8, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK || t[k] < a || t[k] > b) return;
    bool same = g_fmRefN == f.mN;
    for (int k = 0; k < f.mN && same; ++k) same = g_fmRefK[k] == f.mK[k] && g_fmRefW[k] == f.mW[k] && g_fmRefH[k] == f.mH[k];
    if (!same) {
        if (g_fmN) { ++g_fmOdd; return; }
        g_fmRefN = f.mN;
        for (int k = 0; k < f.mN; ++k) { g_fmRefK[k] = f.mK[k]; g_fmRefW[k] = f.mW[k]; g_fmRefH[k] = f.mH[k]; }
        for (int k = 0; k <= kFmMax; ++k) g_fmT[k] = g_fmD[k] = 0;
    }
    UINT64 prev = a;
    LONG pd = 0;
    for (int k = 0; k < f.mN; ++k) { g_fmT[k] += (t[k] - prev) * ms; g_fmD[k] += f.mD[k] - pd; prev = t[k]; pd = f.mD[k]; }
    g_fmT[f.mN] += (b - prev) * ms; g_fmD[f.mN] += f.endD - pd;
    ++g_fmN;
}
// the stats' line: each part of the frame, up to the mark that ends it
static void FmText(char* out, int n)
{
    *out = 0;
    if (g_fmN) {
        static const char* kNames[FM_KINDS] = { "view", "sun shadows (the game's + ours)", "after its shadows", "the game's lighting",
                                                "its final picture", "our late pass" };
        double k = 1.0 / g_fmN, all = 0;
        for (int j = 0; j <= g_fmRefN; ++j) all += g_fmT[j];
        char* p = out;
        p += _snprintf(p, n - 1, "frame map: %u frames alike (%u others), GPU %.2f ms; the parts up to each mark (ms, the game's draws):",
                       g_fmN, g_fmOdd, all * k);
        for (int j = 0; j <= g_fmRefN && p - out < n - 120; ++j) {
            if (j == g_fmRefN) p += sprintf(p, " | to Present %.2f, %.0f", g_fmT[j] * k, g_fmD[j] * k);
            else if (g_fmRefK[j] == FM_VIEW) p += sprintf(p, " | to view %ux%u %.2f, %.0f", g_fmRefW[j], g_fmRefH[j], g_fmT[j] * k, g_fmD[j] * k);
            else p += sprintf(p, " | to %s %.2f, %.0f", kNames[g_fmRefK[j]], g_fmT[j] * k, g_fmD[j] * k);
        }
        out[n - 1] = 0;
    }
    g_fmN = g_fmOdd = 0; g_fmRefN = 0;
}

static double Smooth(double old, double v) { return old <= 0 ? v : old + (v - old) * 0.08; }
static void BenchSample(double frameMs, const double* pass);
static void BenchCpu(double ms, double modMs);

// End of a frame (before Present): close it, read the oldest one, open the next (after Present).
static void ProfFrameEnd(ID3D11DeviceContext* ctx)
{
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (g_lastPresentQpc.QuadPart && g_qpf.QuadPart) {
        double raw = (now.QuadPart - g_lastPresentQpc.QuadPart) * 1000.0 / g_qpf.QuadPart;
        g_cpuFrameMs = Smooth(g_cpuFrameMs, raw);
        BenchCpu(raw, g_cpuModAcc);
    }
    g_lastPresentQpc = now;
    g_cpuModMs = Smooth(g_cpuModMs, g_cpuModAcc);
    g_cpuModAcc = 0;
    if (!g_pfStarted) return;
    ProfFrame& f = g_pf[g_pfIdx];
    ctx->End(f.f[1]);
    ctx->End(f.dis);
    f.endD = g_fmDraws;
    f.live = true;
}

static void ProfFrameBegin(ID3D11DeviceContext* ctx)
{
    if (!ProfInit()) return;
    g_pfIdx = (g_pfIdx + 1) % kProfLag;
    ProfFrame& f = g_pf[g_pfIdx];
    if (f.live) {   // the oldest frame: read it if the GPU is done with it
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj;
        if (ctx->GetData(f.dis, &dj, sizeof(dj), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK && !dj.Disjoint && dj.Frequency) {
            UINT64 a = 0, b = 0;
            double ms = 1000.0 / (double)dj.Frequency, rawFrame = -1, raw[PR_COUNT] = {};
            if (ctx->GetData(f.f[0], &a, 8, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK &&
                ctx->GetData(f.f[1], &b, 8, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK && b >= a) {
                rawFrame = (b - a) * ms;
                g_gpuFrameMs = Smooth(g_gpuFrameMs, rawFrame);
            }
            for (int k = 0; k < PR_COUNT; ++k) {
                double v = 0;
                if (f.used[k] && ctx->GetData(f.t[k][0], &a, 8, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK &&
                    ctx->GetData(f.t[k][1], &b, 8, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK && b >= a)
                    v = (b - a) * ms;
                g_gpuMs[k] = g_gpuMs[k] + (v - g_gpuMs[k]) * 0.08;
                raw[k] = v;
            }
            if (f.mN) FmRead(ctx, f, ms);   // (1.98h)
            g_pfTagRead = f.tag; g_pfFlagsRead = f.flags;
            BenchSample(rawFrame, raw);
            g_pfTagRead = 0; g_pfFlagsRead = 0;
        } else ++g_profLost;
    }
    f.live = false;
    f.tag = g_pfTag;
    f.flags = 0;
    f.mN = 0; g_fmDraws = 0;
    for (int k = 0; k < PR_COUNT; ++k) f.used[k] = false;
    ctx->Begin(f.dis);
    ctx->End(f.f[0]);
    g_pfStarted = true;
}

struct CpuTimer {
    LARGE_INTEGER t0;
    CpuTimer() { QueryPerformanceCounter(&t0); }
    ~CpuTimer() { LARGE_INTEGER t1; QueryPerformanceCounter(&t1); if (g_qpf.QuadPart) g_cpuModAcc += (t1.QuadPart - t0.QuadPart) * 1000.0 / g_qpf.QuadPart; }
};

// 2.2.0-dev.118: bounded (cap: the buffer's size). Unbounded, the text (~750 chars since dev.114's two more timers) ran
// past BuildMenu's pt[512]: dev.117's bigger frame put the stack cookie there: the game crashed at the menu's first draw
static int ProfText(char* p, size_t cap)
{
    size_t n = 0;
    auto put = [&](const char* fmt, ...) {
        if (n + 1 >= cap) return;
        va_list ap; va_start(ap, fmt);
        int w = _vsnprintf(p + n, cap - 1 - n, fmt, ap);
        va_end(ap);
        n = w < 0 ? cap - 1 : n + (size_t)w;
        p[n] = 0;
    };
    p[0] = 0;
    double fps = g_cpuFrameMs > 0 ? 1000.0 / g_cpuFrameMs : 0;
    double mod = ModPassMs(g_gpuMs);
    put("FPS %.1f (%.2f ms)   GPU frame %.2f ms   mod GPU %.2f ms   mod CPU %.2f ms\n", fps, g_cpuFrameMs, g_gpuFrameMs, mod, g_cpuModMs);
    put("GPU ms:");
    for (int k = 0; k < PR_COUNT; ++k) {
        if (k == PR_OVERLAY || k == PR_CLOUDS || k == PR_TILES || k == PR_WETGLOSS) put("\n       ");   // (1.96g: wrapped: the line ran past the menu)
        put(" %s %.2f%s", kProfNames[k], g_gpuMs[k], k == PR_GAMESUN ? " |" : "");
    }
    put("\n");
    return (int)n;
}

// What the late air pass needs from the main sun pass of this frame.
struct AirState {
    unsigned frame;
    ID3D11VertexShader* vs;
    ID3D11InputLayout* il;
    ID3D11Buffer* vb[2];
    UINT stride[2], offset[2];
    ID3D11Buffer* ib;
    DXGI_FORMAT ibFmt;
    UINT ibOff;
    D3D11_PRIMITIVE_TOPOLOGY top;
    ID3D11Buffer* vscb[4];
    ID3D11Buffer* pscb[2];
    ID3D11ShaderResourceView* depth;
    ID3D11ShaderResourceView* shadow;
    ID3D11ShaderResourceView* diffuse;
    ID3D11ShaderResourceView* spec;
    ID3D11ShaderResourceView* normal;
    ID3D11SamplerState* cmp;
    ID3D11Texture2D* scene;
    DXGI_FORMAT rtvFmt;
    DrawCall dc;
    LightCB cb;
};
static AirState g_air;
static bool g_airWorks = true;     // false: no post-processing pass found, the air stays in the sun pass
static unsigned g_airDoneFrame, g_airMisses;
static ID3D11RenderTargetView* g_sceneRtv;
static ID3D11ShaderResourceView* g_sceneSrv;
static ID3D11Texture2D* g_sceneRtvTex;

static void ReleaseAir()
{
    IUnknown* u[] = { g_air.vs, g_air.il, g_air.vb[0], g_air.vb[1], g_air.ib, g_air.vscb[0], g_air.vscb[1], g_air.vscb[2],
                      g_air.vscb[3], g_air.pscb[0], g_air.pscb[1], g_air.depth, g_air.shadow, g_air.cmp, g_air.scene,
                      g_air.diffuse, g_air.spec, g_air.normal };
    for (int i = 0; i < (int)(sizeof(u) / sizeof(u[0])); ++i) if (u[i]) u[i]->Release();
    memset(&g_air, 0, sizeof(g_air));
}

// A copy of one of the game's constant buffers as it is now (the game maps new contents into them later in
// the frame, and the late passes must see the sun pass's camera and light).
static ID3D11Buffer* g_cbCopy[6];
static UINT g_cbCopySize[6];
static void KeepCopy(ID3D11DeviceContext* ctx, int slot, ID3D11Buffer*& b)
{
    if (!b) return;
    D3D11_BUFFER_DESC d;
    b->GetDesc(&d);
    if (!g_cbCopy[slot] || g_cbCopySize[slot] != d.ByteWidth) {
        if (g_cbCopy[slot]) { g_cbCopy[slot]->Release(); g_cbCopy[slot] = 0; }
        D3D11_BUFFER_DESC n = {};
        n.ByteWidth = d.ByteWidth; n.Usage = D3D11_USAGE_DEFAULT; n.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        if (FAILED(NlBuf(__FILE__, __LINE__, &n, 0, &g_cbCopy[slot]))) { g_cbCopy[slot] = 0; return; }
        g_cbCopySize[slot] = d.ByteWidth;
    }
    ctx->CopyResource(g_cbCopy[slot], b);
    b->Release();
    b = g_cbCopy[slot];
    b->AddRef();
}

static void SaveAir(ID3D11DeviceContext* ctx, const DrawCall& dc, const LightCB& cb, ID3D11ShaderResourceView* depth,
                    ID3D11ShaderResourceView* diffuse, ID3D11ShaderResourceView* spec, ID3D11ShaderResourceView* normal,
                    ID3D11ShaderResourceView* shadow, ID3D11SamplerState* cmp, ID3D11Texture2D* scene, DXGI_FORMAT rtvFmt)
{
    ReleaseAir();
    g_air.frame = g_frame;
    ctx->VSGetShader(&g_air.vs, 0, 0);
    ctx->IAGetInputLayout(&g_air.il);
    ctx->IAGetVertexBuffers(0, 2, g_air.vb, g_air.stride, g_air.offset);
    ctx->IAGetIndexBuffer(&g_air.ib, &g_air.ibFmt, &g_air.ibOff);
    ctx->IAGetPrimitiveTopology(&g_air.top);
    ctx->VSGetConstantBuffers(0, 4, g_air.vscb);
    ctx->PSGetConstantBuffers(0, 2, g_air.pscb);
    for (int k = 0; k < 4; ++k) KeepCopy(ctx, k, g_air.vscb[k]);
    for (int k = 0; k < 2; ++k) KeepCopy(ctx, 4 + k, g_air.pscb[k]);
    g_air.depth = depth; if (depth) depth->AddRef();
    g_air.shadow = shadow; if (shadow) shadow->AddRef();
    g_air.diffuse = diffuse; if (diffuse) diffuse->AddRef();
    g_air.spec = spec; if (spec) spec->AddRef();
    g_air.normal = normal; if (normal) normal->AddRef();
    g_air.cmp = cmp; if (cmp) cmp->AddRef();
    g_air.scene = scene; if (scene) scene->AddRef();
    g_air.rtvFmt = rtvFmt;
    g_air.dc = dc;
    g_air.cb = cb;
}

// The air pass: haze, glow and light shafts blended onto the finished 3D image.
static void AirPass(ID3D11DeviceContext* ctx)
{
    if (!g_air.scene || !g_psAir || !g_air.vs || !g_blendAir) return;
    CpuTimer cpu;
    D3D11_TEXTURE2D_DESC sd;
    g_air.scene->GetDesc(&sd);
    if (g_sceneRtvTex != g_air.scene) {
        if (g_sceneRtv) { g_sceneRtv->Release(); g_sceneRtv = 0; }
        D3D11_RENDER_TARGET_VIEW_DESC rd = {};
        rd.Format = g_air.rtvFmt;
        rd.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
        if (FAILED(g_dev->CreateRenderTargetView(g_air.scene, &rd, &g_sceneRtv))) { Log("air: scene RTV failed"); return; }
        if (g_sceneSrv) { g_sceneSrv->Release(); g_sceneSrv = 0; }
        D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
        sv.Format = g_air.rtvFmt;
        sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        sv.Texture2D.MipLevels = 1;
        if (FAILED(g_dev->CreateShaderResourceView(g_air.scene, &sv, &g_sceneSrv))) { g_sceneSrv = 0; Log("air: scene SRV failed, bounce light from the sun only"); }
        g_sceneRtvTex = g_air.scene;
    }
    // save
    ID3D11VertexShader* sVs = 0; ID3D11PixelShader* sPs = 0;
    ctx->VSGetShader(&sVs, 0, 0); ctx->PSGetShader(&sPs, 0, 0);
    ID3D11InputLayout* sIl = 0; ctx->IAGetInputLayout(&sIl);
    ID3D11Buffer* sVb[2]; UINT sSt[2], sOf[2]; ctx->IAGetVertexBuffers(0, 2, sVb, sSt, sOf);
    ID3D11Buffer* sIb = 0; DXGI_FORMAT sIbF; UINT sIbO; ctx->IAGetIndexBuffer(&sIb, &sIbF, &sIbO);
    D3D11_PRIMITIVE_TOPOLOGY sTop; ctx->IAGetPrimitiveTopology(&sTop);
    ID3D11Buffer* sVcb[4]; ctx->VSGetConstantBuffers(0, 4, sVcb);
    ID3D11Buffer* sPcb[7]; ctx->PSGetConstantBuffers(0, 7, sPcb);
    ID3D11ShaderResourceView* sSrv[42]; ctx->PSGetShaderResources(0, 42, sSrv);
    ID3D11SamplerState* sSmp[5]; ctx->PSGetSamplers(9, 5, sSmp);   // (2.2.0-dev.86: + s9, the lamp maps' comparison)
    ID3D11RenderTargetView* sRtv[8] = {}; ID3D11DepthStencilView* sDsv = 0; ctx->OMGetRenderTargets(8, sRtv, &sDsv);
    D3D11_VIEWPORT sVp[16]; UINT nVp = 16; ctx->RSGetViewports(&nVp, sVp);
    ID3D11BlendState* sBl = 0; FLOAT sBf[4]; UINT sBm; ctx->OMGetBlendState(&sBl, sBf, &sBm);
    ID3D11DepthStencilState* sDs = 0; UINT sRef; ctx->OMGetDepthStencilState(&sDs, &sRef);
    ID3D11RasterizerState* sRs = 0; ctx->RSGetState(&sRs);

    // draw
    FmMark(ctx, FM_AIR);   // (1.98h: the frame map)
    ProfMark(ctx, PR_AIR, 0);
    ID3D11ShaderResourceView* noSrv[42] = {};
    ctx->PSSetShaderResources(0, 42, noSrv);          // the scene may be bound as an input right now
    ctx->PSSetShaderResources(56, 1, &g_expoSrv);     // the game's exposure (the debug views)
    ctx->PSSetShaderResources(91, 1, g_waterSrv && g_waterFrame == g_frame + 1 ? &g_waterSrv : noSrv);   // 1.98c: the river (water.inc) (dev.251: + the late cut-outs, without RiverReflections too)
    ctx->PSSetShaderResources(120, 1, g_carMaskSrv && g_carMaskFrame == g_frame + 1 ? &g_carMaskSrv : noSrv);   // (2.2.0-dev.252: the cars' mask: no wet ground on a tyre's lower half)
    ctx->PSSetShaderResources(92, 1, g_carCubeSrv && g_frame + 1 - g_carCubeFrame < 30 && g_p[284].v > 0 ? &g_carCubeSrv : noSrv);   // 1.98c: the car's cube (skyrefl.inc)
    ctx->PSSetShaderResources(93, 1, g_paintSrv && g_paintFrame == g_frame + 1 ? &g_paintSrv : noSrv);   // 1.98c: the cars' paint (water.inc)
    SkyBindForSun(ctx);   // 1.91: our clouds over the camera dim the glow round the sun (sky.inc)
    LightCB cb = g_air.cb;
    cb.L2[3] = g_viewR;
    // 1.98c: the river this frame (water.inc): its target for the reflections
    cb.P35[0] = g_waterSrv && g_waterFrame == g_frame + 1 ? 1.0f : 0.0f;   // (dev.251: the late cut-outs' marks too)
    cb.P35[1] = g_p[281].v; cb.P35[2] = g_p[280].v; cb.P35[3] = 0.97f;
    bool carCube = g_carCubeSrv && g_frame + 1 - g_carCubeFrame < 30 && g_p[284].v > 0;
    cb.P36[0] = carCube ? 1.0f : 0.0f; cb.P36[1] = g_p[284].v;
    cb.P36[2] = g_paintSrv && g_paintFrame == g_frame + 1 ? 1.0f : 0.0f;
    cb.P36[3] = cb.P36[2] > 0.5f && g_paintPlayerFrame == g_frame + 1 ? 1.0f : 0.0f;   // (the player's paint told in the mask)
    cb.P37[0] = cb.P36[2] > 0.5f ? (float)(int)(g_p[285].v + 0.5f) : 0.0f; cb.P37[1] = g_p[286].v; cb.P37[2] = g_p[287].v; cb.P37[3] = g_p[608].v;   /* (dev.295: PaintPeelSize) */
    cb.P38[0] = g_p[288].v * 0.01f; cb.P38[1] = g_p[289].v; cb.P38[2] = g_p[453].v; cb.P38[3] = g_p[454].v;   // (2.2.0-dev.43: z w the lamps' cone / halo in the air)
    cb.P50[1] = 0; cb.P50[2] = 0; cb.P50[3] = g_shOurs && cb.P5[3] > 0.5f ? 1.0f : 0.0f;   // (2.2.0-dev.397: SunRays below)
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &cb, sizeof(cb)); ctx->Unmap(g_cb, 0); }
    ID3D11ShaderResourceView* in[10] = { 0, g_air.depth, 0, 0, 0, 0, g_air.shadow, 0, 0, cb.P5[3] > 0.5f ? (g_aoFrame[g_frame & 1] == g_frame + 1 ? g_hrt[9 + (g_frame & 1)].srv : g_hrt[0].srv) : 0 };   // (2.2.0-dev.397: the smoothed one: the shafts too)
    ctx->PSSetShaderResources(16, 10, in);
    ID3D11SamplerState* smp[4] = { g_air.cmp, g_sPoint, g_sWrap, g_sText };
    PsSmp(ctx, 10, 4, smp);
    ctx->PSSetConstantBuffers(0, 2, g_air.pscb);
    ctx->PSSetConstantBuffers(5, 1, &g_cb);
    ctx->VSSetShader(g_air.vs, 0, 0);
    ctx->VSSetConstantBuffers(0, 4, g_air.vscb);
    ctx->IASetInputLayout(g_air.il);
    ctx->IASetVertexBuffers(0, 2, g_air.vb, g_air.stride, g_air.offset);
    ctx->IASetIndexBuffer(g_air.ib, g_air.ibFmt, g_air.ibOff);
    ctx->IASetPrimitiveTopology(g_air.top);
    ctx->OMSetDepthStencilState(0, 0);
    ctx->RSSetState(g_rsNoCull);
    // the finished scene at half resolution, light source of the next frame's bounce light
    int cur = g_frame & 1;
    // 2.2.0-dev.22: the lamp finder is gone (1.92 stopped using what it found; the camera has its own read-back): no
    // pass, no snapshot for it (0.65 ms at 5120x1440); the snapshot only for the bounce, the reflections, the rain's drops
    // and the smoke (g_snapUsed: they drew lately)
    bool lamps = false && ((g_p[P_LAMP].v > 0 && (!g_ssFullDay || g_p[P_LAMP_DAY].v > 0)) || g_viewR == 24 || g_weOn) && g_psEmit &&
                 g_camFrame[cur] == g_frame + 1;   // the lamp finder (the camera is read back with it); not in full day
    if (g_camFrame[cur] == g_frame + 1) CamStageCopy(ctx, g_camRec[cur].t, g_frame);   // (dev.22f: the camera for the CPU every frame)
    bool ssrOn = g_p[P_SSR].v > 0 && g_psSSR && g_psSSRApply && g_blendDual && g_air.normal;
    bool ssrDone = false;
    bool ssrSharp = false;                     // 1.98: the full-size detail of the sharp reflections (PS_SSRSharp)
    bool ssrOne = false;                       // 2.1.0 (SsrApplyOne): at the frame's size: the apply takes its own texel
    bool ssrShare = false;                     // 2.2.0-dev.127: PS_SSR's wetness for the apply (t114, t115)
    ID3D11ShaderResourceView* ssrSrc = 0;      // the frame they were read from
    if (g_sceneSrv && g_psSnap && g_hrt[4].rtv && ((g_p[P_BOUNCE].v > 0 && g_p[P_BOUNCE_ALL].v > 0.5f) || lamps || ssrOn || g_frame - g_snapUsed < 8) &&
        sd.Width == g_halfW * 2 && sd.Height == g_halfH * 2) {
        ProfMark(ctx, PR_SNAP, 0);
        ctx->OMSetBlendState(0, 0, 0xffffffff);
        ID3D11RenderTargetView* snapT[2] = { g_hrt[4].rtv, g_hrt[6].rtv };
        OmSet(ctx, 2, snapT, 0);
        ctx->PSSetShaderResources(16, 1, &g_sceneSrv);
        // 1.47: the reflections' source (the snapshot's [1], the sharp one) from the scene before the game's effects
        bool early = ssrOn && g_p[P_SSR_EARLY].v >= 0.5f && g_earlySrv && g_earlyFrame == g_frame + 1;
        cb.P24[2] = early ? 1.0f : 0.0f;
        ctx->PSSetShaderResources(70, 1, early ? &g_earlySrv : noSrv);
        // our own bounce / lamp light of this frame, to take it out of the snapshot
        bool gi = cb.P7[3] > 0.5f && g_giFrame[cur] == g_frame + 1;
        bool lampsOn = g_lampUse > 0 && g_cbLamp && g_tileFrame == g_frame + 1;
        ID3D11ShaderResourceView* gin[3] = { g_air.normal, gi || lampsOn ? g_air.diffuse : 0, gi || lampsOn ? g_air.spec : 0 };
        ctx->PSSetShaderResources(18, 3, gin);
        ctx->PSSetShaderResources(28, 1, &g_camRec[cur].srv);
        if (lampsOn) {
            ctx->PSSetConstantBuffers(6, 1, &g_cbLamp);
            bool lt = g_lampLFrame == g_frame + 1;
            ID3D11ShaderResourceView* li[5] = { g_tileRT[0].srv, g_tileRT[1].srv, g_lampUseSrv ? g_lampUseSrv : g_lampSrv, g_lsSrv, lt ? g_lampLT.srv : 0 };
            ctx->PSSetShaderResources(31, 5, li);
            LsBindCache(ctx);
            TileCBind(ctx);
            cb.P10[1] = lt ? 1.0f : 0.0f;
            cb.P15[3] = lt && g_lampSplit ? 1.0f : 0.0f;   // 1.98e: the split's strongest lamps (t42) taken out too
            ctx->PSSetShaderResources(42, 1, lt ? &g_lampBT.srv : noSrv);
            if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &cb, sizeof(cb)); ctx->Unmap(g_cb, 0); }
        }
        if (!lampsOn) { cb.P8[0] = 0; if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &cb, sizeof(cb)); ctx->Unmap(g_cb, 0); } }
        ctx->PSSetShaderResources(26, 1, gi ? &g_hrt[2 + cur].srv : noSrv);
        if (!gi) { cb.P7[3] = 0; if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &cb, sizeof(cb)); ctx->Unmap(g_cb, 0); } }
        D3D11_VIEWPORT hv = { 0, 0, (float)g_halfW, (float)g_halfH, 0, 1 };
        ctx->RSSetViewports(1, &hv);
        oPSSetShader(ctx, g_psSnap, 0, 0);
        Replay(ctx, g_air.dc);
        OmSet(ctx, 1, &g_sceneRtv, 0);   // unbinds the snapshot as a target
        ctx->PSSetShaderResources(16, 10, in);         // the air pass's own inputs again
        ctx->PSSetShaderResources(26, 1, noSrv);
        ctx->PSSetShaderResources(70, 1, noSrv);
        ctx->GenerateMips(g_hrt[4].srv);
        ctx->GenerateMips(g_hrt[6].srv);
        g_radFrame = g_frame + 1;
        // reflections, half resolution (the source: the whole scene just copied, with its blurred levels)
        // the reflections' size: a share of the screen's (the game may render wider for SSAA: the screen's at most)
        UINT bw = g_bbW && g_bbW < sd.Width ? g_bbW : sd.Width, bh = g_bbH && g_bbH < sd.Height ? g_bbH : sd.Height;
        float ssrS = g_p[P_SSR + 3].v * 0.01f;
        UINT sw = (UINT)(bw * ssrS + 0.5f), sh = (UINT)(bh * ssrS + 0.5f);
        if (sw < 64) sw = 64;
        if (sh < 36) sh = 36;
        if (ssrOn && !EnsureSsrRT(sw, sh)) ssrOn = false;
        if (ssrOn) RainBind(ctx);   // the rain map for the wetness (rain.inc)
        if (ssrOn) {
            ProfMark(ctx, PR_SSR, 0);
            cb.P13[0] = (float)sw / sd.Width; cb.P13[1] = (float)sh / sd.Height; cb.P13[2] = (float)sw; cb.P13[3] = (float)sh;
            LightCB sc = cb;
            sc.size[0] = (float)sw; sc.size[1] = (float)sh;
            if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &sc, sizeof(sc)); ctx->Unmap(g_cb, 0); }
            OmSet(ctx, 1, &g_ssrRT[0].rtv, 0);
            D3D11_VIEWPORT hv2 = { 0, 0, (float)sw, (float)sh, 0, 1 };
            ctx->RSSetViewports(1, &hv2);
            ID3D11ShaderResourceView* gb[4] = { g_air.depth, g_air.normal, g_air.diffuse, g_air.spec };   // albedo: wetness by material
            ctx->PSSetShaderResources(17, 4, gb);
            ctx->PSSetShaderResources(37, 1, &g_hrt[6].srv);
            ctx->PSSetShaderResources(39, 1, early ? &g_earlySrv : &g_sceneSrv);
            // 1.39: our sky as seen into the panorama (1024 x 256: azimuth, 90 .. -10 deg up; mips: blurred, the unseen filled)
            bool pano = g_p[P_SSR_SKY].v > 0.5f && g_psPano && g_camFrame[cur] == g_frame + 1;
            if (pano && !g_panoTex[1]) {
                D3D11_TEXTURE2D_DESC pd = {};
                pd.Width = 1024; pd.Height = 256; pd.MipLevels = 8; pd.ArraySize = 1; pd.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; pd.SampleDesc.Count = 1;
                pd.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE; pd.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
                for (int k = 0; k < 2; ++k)
                    if (FAILED(NlTex2D(__FILE__, __LINE__, &pd, 0, &g_panoTex[k])) || FAILED(g_dev->CreateRenderTargetView(g_panoTex[k], 0, &g_panoRtv[k])) ||
                        FAILED(g_dev->CreateShaderResourceView(g_panoTex[k], 0, &g_panoSrv[k]))) { Log("sky panorama failed"); pano = false; break; }
                if (pano) Log("sky panorama: 1024 x 256 for the reflections' sky");
            }
            if (pano && g_panoSrv[1] && !(g_lnSky > 0 || g_lnQuiet < 0.25f)) {   // (2.2.0-dev.347: not while lightning flashes: PanoSky adds it itself)
                ProfMark(ctx, PR_SPANO, 0);
                int pc = g_frame & 1, pl = pc ^ 1;
                float zero[4] = { 0, 0, 0, 0 };
                for (int k = 0; k < 2; ++k) if (!g_panoCleared[k]) { ctx->ClearRenderTargetView(g_panoRtv[k], zero); g_panoCleared[k] = true; }
                OmSet(ctx, 1, &g_panoRtv[pc], 0);
                D3D11_VIEWPORT pv = { 0, 0, 1024, 256, 0, 1 };
                ctx->RSSetViewports(1, &pv);
                ctx->PSSetShaderResources(67, 1, &g_panoSrv[pl]);
                ctx->PSSetShaderResources(28, 1, &g_camRec[cur].srv);
                oPSSetShader(ctx, g_psPano, 0, 0);
                Replay(ctx, g_air.dc);
                ctx->PSSetShaderResources(67, 1, noSrv);
                OmSet(ctx, 1, &g_ssrRT[0].rtv, 0);
                ctx->RSSetViewports(1, &hv2);
                ctx->GenerateMips(g_panoSrv[pc]);
                ctx->PSSetShaderResources(67, 1, &g_panoSrv[pc]);
                g_panoLast = pc;
                ProfMark(ctx, PR_SPANO, 1);
                if (!g_panoStage) {
                    D3D11_TEXTURE2D_DESC sd2 = {};
                    sd2.Width = 8; sd2.Height = 2; sd2.MipLevels = 1; sd2.ArraySize = 1; sd2.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; sd2.SampleDesc.Count = 1;
                    sd2.Usage = D3D11_USAGE_STAGING; sd2.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                    NlTex2D(__FILE__, __LINE__, &sd2, 0, &g_panoStage);
                }
                if (g_panoStage) {
                    D3D11_MAPPED_SUBRESOURCE pm;
                    if (g_panoStageFrame && g_frame - g_panoStageFrame > 3 && ctx->Map(g_panoStage, 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &pm) == S_OK) {
                        float s[4] = {};
                        for (int y = 0; y < 2; ++y) for (int x = 0; x < 8; ++x) {
                            const unsigned short* h = (const unsigned short*)((const char*)pm.pData + y * pm.RowPitch) + x * 4;
                            for (int j = 0; j < 4; ++j) s[j] += HalfToFloat(h[j]);
                        }
                        ctx->Unmap(g_panoStage, 0);
                        {   // 2.2.0-dev.108: the seen sky's brightness (the panorama is kept divided by the sky's level)
                            float lv = g_p[194].v > 0.5f && g_sunActive ? 0.02f + g_skyLum : 1.0f;
                            float sl = s[3] > 0.08f ? (0.2126f * s[0] + 0.7152f * s[1] + 0.0722f * s[2]) / s[3] * lv : 0.0f;
                            g_seenSkyL = sl;
                        }
                        static unsigned panoLog;
                        if (g_frame - panoLog > 600) {
                            panoLog = g_frame;
                            Log("sky panorama: %.0f%% seen, its mean %.3f %.3f %.3f; the seen sky %.4f, the probe's own %.4f: the probe x %.2f", s[3] / 16 * 100, s[3] > 0 ? s[0] / s[3] : 0.0f, s[3] > 0 ? s[1] / s[3] : 0.0f, s[3] > 0 ? s[2] / s[3] : 0.0f, g_seenSkyL, g_probeRawL, g_probeGain);
                        }
                        g_panoStageFrame = 0;
                    }
                    static DWORD nextPano;
                    if (!g_panoStageFrame && (LONG)(GetTickCount() - nextPano) >= 0) {
                        nextPano = GetTickCount() + 1000;   // (2.2.0-dev.108: each second, was 10: ReflSkyLift)
                        ctx->CopySubresourceRegion(g_panoStage, 0, 0, 0, 0, g_panoTex[pc], 7, 0);
                        g_panoStageFrame = g_frame;
                    }
                }
            }
            sc.P21[0] = pano && g_panoSrv[1] ? 1.0f : 0.0f;
            if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &sc, sizeof(sc)); ctx->Unmap(g_cb, 0); }
            {   // 1.46: + the gloss and the ray's length (the smoothing, the history); the sky probe (sky.inc)
                ssrSharp = g_p[P_SSR_SHARP].v > 0.5f && ssrS < 0.995f && g_psSSRSharp && EnsureSsrHit();
                ssrSrc = early ? g_earlySrv : g_sceneSrv;
                // 2.2.0-dev.127 (the share): at 100 %, one ray a pixel, not on the checkerboard: its wetness for the apply
                ssrShare = sw == sd.Width && sh == sd.Height && g_p[P_SSR_ONE].v > 0.5f && g_p[P_SSR_CB].v < 0.5f &&
                           (int)(g_p[266].v + 0.5f) != 15 && EnsureSsrShare();
                ID3D11RenderTargetView* srt[5] = { g_ssrRT[0].rtv, g_ssrAux.rtv, ssrSharp ? g_ssrHit.rtv : 0, ssrShare ? g_ssrS[0].rtv : 0, ssrShare ? g_ssrS[1].rtv : 0 };   // (1.98: + the hits)
                OmSet(ctx, ssrShare ? 5 : ssrSharp ? 3 : 2, srt, 0);
                ctx->PSSetShaderResources(68, 1, sc.P24[1] > 0.5f ? &g_probeSrv : noSrv);
            }
            oPSSetShader(ctx, (g_viewR == 46 || g_viewR == 47) && g_psSSRDbg ? g_psSSRDbg : g_psSSR, 0, 0);
            GrassSoftBind(ctx);   // (1.97l: t85 was not bound here: puddles on the lawns)
            ProfMark(ctx, PR_SRAY, 0);
            // 2.1.0: on the checkerboard (half the rays a frame, PS_CbFill puts them back; the blur's history settles them)
            bool scb = g_p[P_SSR_CB].v > 0.5f && g_psCbFill && EnsureSsrCb(sw, sh);
            ssrOne = !scb && sw == sd.Width && sh == sd.Height && g_p[P_SSR_ONE].v > 0.5f;
            if (scb) {
                LightCB nc = sc;
                nc.size[0] = (float)g_scbW; nc.P39[0] = 1; nc.P39[1] = (float)g_scbW;
                if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &nc, sizeof(nc)); ctx->Unmap(g_cb, 0); }
                ID3D11RenderTargetView* nr[3] = { g_scb[0].rtv, g_scb[1].rtv, g_scb[2].rtv };
                OmSet(ctx, ssrSharp ? 3 : 2, nr, 0);
                D3D11_VIEWPORT nv = { 0, 0, (float)g_scbW, (float)sh, 0, 1 };
                ctx->RSSetViewports(1, &nv);
                Replay(ctx, g_air.dc);
                sc.P39[1] = (float)g_scbW;
                if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &sc, sizeof(sc)); ctx->Unmap(g_cb, 0); }
                ID3D11RenderTargetView* srt2[3] = { g_ssrRT[0].rtv, g_ssrAux.rtv, g_ssrHit.rtv };
                OmSet(ctx, ssrSharp ? 3 : 2, srt2, 0);
                ctx->RSSetViewports(1, &hv2);
                ID3D11ShaderResourceView* ci[3] = { g_scb[0].srv, g_scb[1].srv, ssrSharp ? g_scb[2].srv : 0 };
                ctx->PSSetShaderResources(94, 3, ci);
                oPSSetShader(ctx, g_psCbFill, 0, 0);
                Replay(ctx, g_air.dc);
                ctx->PSSetShaderResources(94, 3, noSrv);
            } else {
                ctx->RSSetViewports(1, &hv2);
                Replay(ctx, g_air.dc);
            }
            ProfMark(ctx, PR_SRAY, 1);
            ctx->PSSetShaderResources(39, 1, noSrv);
            ctx->PSSetShaderResources(67, 2, noSrv);
            ProfMark(ctx, PR_SBLUR, 0);
            if (g_psSSRBlur) {   // smoothed, and over frames, into hrt[7 + cur] (hrt[7 + last]: last frame's)
                int last = cur ^ 1;
                bool hist = g_ssrFrame[last] == g_frame && g_camFrame[last] == g_frame;
                sc.P12[3] = hist ? 1.0f : 0.0f;
                if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &sc, sizeof(sc)); ctx->Unmap(g_cb, 0); }
                OmSet(ctx, 1, &g_ssrRT[1 + cur].rtv, 0);
                ID3D11ShaderResourceView* bi[5] = { g_ssrRT[0].srv, 0, hist ? g_ssrRT[1 + last].srv : 0, 0, g_camRec[cur].srv };
                ctx->PSSetShaderResources(36, 5, bi);
                ctx->PSSetShaderResources(28, 1, hist ? &g_camRec[last].srv : noSrv);
                ctx->PSSetShaderResources(69, 1, &g_ssrAux.srv);   // 1.46
                oPSSetShader(ctx, g_psSSRBlur, 0, 0);
                Replay(ctx, g_air.dc);
                ctx->PSSetShaderResources(36, 5, noSrv);
                ctx->PSSetShaderResources(28, 1, noSrv);
                ctx->PSSetShaderResources(69, 1, noSrv);
                g_ssrFrame[cur] = g_frame + 1;
            }
            ProfMark(ctx, PR_SBLUR, 1);
            OmSet(ctx, 1, &g_sceneRtv, 0);
            ctx->PSSetShaderResources(37, 1, noSrv);
            ctx->PSSetShaderResources(16, 10, in);
            if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &cb, sizeof(cb)); ctx->Unmap(g_cb, 0); }
            ssrDone = true;
            ProfMark(ctx, PR_SSR, 1);
        }
        // lamp finder on the snapshot, copied for the CPU (read back a few frames later)
        if (lamps && EnsureEmit() && !g_stageFrame[g_stageNext]) {
            ID3D11RenderTargetView* et[2] = { g_emit[0].rtv, g_emit[1].rtv };
            OmSet(ctx, 2, et, 0);
            D3D11_VIEWPORT ev = { 0, 0, (float)g_tilesW, (float)g_tilesH, 0, 1 };
            ctx->RSSetViewports(1, &ev);
            ID3D11ShaderResourceView* ein[2] = { g_camRec[cur].srv, g_hrt[4].srv };

            ctx->PSSetShaderResources(28, 2, ein);
            oPSSetShader(ctx, g_psEmit, 0, 0);
            Replay(ctx, g_air.dc);
            OmSet(ctx, 1, &g_sceneRtv, 0);
            ctx->PSSetShaderResources(28, 2, noSrv);
            ctx->CopyResource(g_stage[g_stageNext][0], g_emit[0].t);
            ctx->CopyResource(g_stage[g_stageNext][1], g_emit[1].t);
            ctx->CopyResource(g_stage[g_stageNext][2], g_camRec[cur].t);
            g_stageFrame[g_stageNext] = g_frame + 1;
            g_stageNext = (g_stageNext + 1) % kStages;
        }
        ProfMark(ctx, PR_SNAP, 1);
    }
    bool drawAir = g_viewR == 0 || g_viewR == 1 || g_viewR == 19 || g_viewR == 20 || g_viewR == 24;
    bool glowOk = cb.P10[1] > 0.5f && g_lampLFrame == g_frame + 1 && g_lampGT.srv;
    if (drawAir && !glowOk && cb.P10[1] > 0.5f) {
        cb.P10[1] = 0;
        if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &cb, sizeof(cb)); ctx->Unmap(g_cb, 0); }
    }
    // 2.1.0 (AirMerge): the air drawn with the reflections (PS_SSRAir: one blend), not after them
    bool airMerged = ssrDone && drawAir && g_viewR == 0 && g_psSSRAir && g_p[P_AIR_MERGE].v > 0.5f;
    // 2.2.0-dev.397 (SunRays): the sun's rays through the sky's gaps, a quarter of the size (PS_Rays), for the air (t80)
    bool rays = false;
    if (drawAir && g_viewR == 0 && g_psRays && g_p[705].v > 0 && SecOn(S_AIR) && g_nightF < 0.98f) {
        UINT qw = (sd.Width + 3) / 4, qh = (sd.Height + 3) / 4;
        if (g_raysW != qw || g_raysH != qh || !g_raysRT.srv) {
            FreeRT(g_raysRT);
            g_raysW = g_raysH = 0;
            if (MakeRT(g_raysRT, qw, qh, DXGI_FORMAT_R16_FLOAT, false)) { g_raysW = qw; g_raysH = qh; Log("sun rays: %ux%u", qw, qh); }
            else Log("sun rays: no target");
        }
        if (g_raysRT.rtv) {
            ID3D11ShaderResourceView* cl = SkyCloudNow();
            LightCB rc = cb;
            rc.size[0] = (float)qw; rc.size[1] = (float)qh;
            rc.P50[2] = cl ? 1.0f : 0.0f;
            if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &rc, sizeof(rc)); ctx->Unmap(g_cb, 0); }
            ctx->OMSetBlendState(0, 0, 0xffffffff);
            OmSet(ctx, 1, &g_raysRT.rtv, 0);
            D3D11_VIEWPORT rv = { 0, 0, (float)qw, (float)qh, 0, 1 };
            ctx->RSSetViewports(1, &rv);
            ctx->PSSetShaderResources(80, 1, &cl);
            oPSSetShader(ctx, g_psRays, 0, 0);
            Replay(ctx, g_air.dc);
            OmSet(ctx, 1, &g_sceneRtv, 0);
            ctx->PSSetShaderResources(80, 1, noSrv);
            ctx->PSSetShaderResources(123, 1, &g_raysRT.srv);   // (2.2.0-dev.398: was t80: CarRainBind puts the scene there for PS_SSRAir)
            cb.P50[1] = g_p[705].v;
            rays = true;
        }
        if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &cb, sizeof(cb)); ctx->Unmap(g_cb, 0); }
    }
    if (ssrDone && ssrOne) {   // (2.1.0: SsrApplyOne)
        cb.P39[0] = 1;
        if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &cb, sizeof(cb)); ctx->Unmap(g_cb, 0); }
    }
    if (ssrDone) {   // the reflections onto the frame, before the air (they get hazed with everything else)
        ProfMark(ctx, PR_APPLY, 0);   // (1.98b: timed apart)
        // 1.98: the sharp ones' detail at full size first (it reads the frame: not while drawing onto it)
        bool det = false;
        ProfMark(ctx, PR_SSHARP, 0);
        if (ssrSharp && ssrSrc) {
            if (g_ssrDetW != sd.Width || g_ssrDetH != sd.Height || !g_ssrDet.srv) {
                FreeRT(g_ssrDet);
                g_ssrDetW = g_ssrDetH = 0;
                if (MakeRT(g_ssrDet, sd.Width, sd.Height, DXGI_FORMAT_R16G16B16A16_FLOAT, false)) { g_ssrDetW = sd.Width; g_ssrDetH = sd.Height; Log("reflections: full-size detail target %ux%u", sd.Width, sd.Height); }
                else Log("reflections: no full-size detail target");
            }
            if (g_ssrDet.rtv) {
                ctx->OMSetBlendState(0, 0, 0xffffffff);
                OmSet(ctx, 1, &g_ssrDet.rtv, 0);
                D3D11_VIEWPORT dv = { 0, 0, (float)sd.Width, (float)sd.Height, 0, 1 };
                ctx->RSSetViewports(1, &dv);
                ID3D11ShaderResourceView* gbS[4] = { g_air.depth, g_air.normal, g_air.diffuse, g_air.spec };
                ctx->PSSetShaderResources(17, 4, gbS);
                ctx->PSSetShaderResources(37, 1, &g_hrt[6].srv);
                ctx->PSSetShaderResources(39, 1, &ssrSrc);
                ctx->PSSetShaderResources(88, 1, &g_ssrHit.srv);
                oPSSetShader(ctx, g_psSSRSharp, 0, 0);
                Replay(ctx, g_air.dc);
                ctx->PSSetShaderResources(37, 1, noSrv);
                ctx->PSSetShaderResources(39, 1, noSrv);
                ctx->PSSetShaderResources(88, 1, noSrv);
                det = true;
            }
        }
        ProfMark(ctx, PR_SSHARP, 1);
        if (ssrShare) {   // (2.2.0-dev.127: the share)
            cb.P39[3] += 64;
            if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &cb, sizeof(cb)); ctx->Unmap(g_cb, 0); }
            ID3D11ShaderResourceView* ss2[2] = { g_ssrS[0].srv, g_ssrS[1].srv };
            ctx->PSSetShaderResources(114, 2, ss2);
        }
        OmSet(ctx, 1, &g_sceneRtv, 0);
        D3D11_VIEWPORT fv = { 0, 0, (float)sd.Width, (float)sd.Height, 0, 1 };
        ctx->RSSetViewports(1, &fv);
        ctx->OMSetBlendState(g_blendDual, 0, 0xffffffff);
        ID3D11ShaderResourceView* gb[4] = { g_air.depth, g_air.normal, g_air.diffuse, g_air.spec };   // albedo: wetness by material
        ctx->PSSetShaderResources(17, 4, gb);
        ctx->PSSetShaderResources(36, 1, g_psSSRBlur ? &g_ssrRT[1 + cur].srv : &g_ssrRT[0].srv);
        // 1.42: this frame's camera record (t28: the lamp finder and the blur left none / the last frame's): without it the
        // wetness, the puddles and the roofs' dry patches were placed around the camera, riding with it
        ctx->PSSetShaderResources(28, 1, &g_camRec[cur].srv);
        oPSSetShader(ctx, airMerged ? g_psSSRAir : g_psSSRApply, 0, 0);
        GrassSoftBind(ctx);
        CarRainBind(ctx);   // 2.2.0-dev.92: the car's drops over its paint's reflection and finish (t73 .. t78)
        ctx->PSSetShaderResources(89, 1, det ? &g_ssrDet.srv : noSrv);
        { ID3D11ShaderResourceView* gs = glowOk ? GlowSrv() : 0; ctx->PSSetShaderResources(41, 1, &gs); }   // (2.2.0-dev.87: the reflections' glow too)
        Replay(ctx, g_air.dc);
        ctx->PSSetShaderResources(89, 1, noSrv);
        ctx->PSSetShaderResources(36, 1, noSrv);
        ctx->PSSetShaderResources(28, 1, noSrv);
        ctx->PSSetShaderResources(16, 10, in);
        if (ssrShare) {
            ctx->PSSetShaderResources(114, 2, noSrv);
            cb.P39[3] -= 64;
            if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &cb, sizeof(cb)); ctx->Unmap(g_cb, 0); }
        }
        ProfMark(ctx, PR_APPLY, 1);
    }
    OmSet(ctx, 1, &g_sceneRtv, 0);
    D3D11_VIEWPORT vp = { 0, 0, (float)sd.Width, (float)sd.Height, 0, 1 };
    ctx->RSSetViewports(1, &vp);
    ctx->OMSetBlendState(g_blendAir, 0, 0xffffffff);
    ctx->OMSetDepthStencilState(0, 0);
    ctx->RSSetState(g_rsNoCull);
    // 2.2.0-dev.116: AIR and WEATHER off and no lamps' glow: nothing in it (it was drawn anyway, ~0.2 ms)
    bool airIdle = g_viewR == 0 && !glowOk && !SecOn(S_AIR) && !SecOn(S_WX);
    if (drawAir && !airMerged && !airIdle) {
        { ID3D11ShaderResourceView* gs = glowOk ? GlowSrv() : 0; ctx->PSSetShaderResources(41, 1, &gs); }
        ProfMark(ctx, PR_AIRPS, 0);   // (1.98b: timed apart)
        oPSSetShader(ctx, g_psAir, 0, 0);
        Replay(ctx, g_air.dc);
        ProfMark(ctx, PR_AIRPS, 1);
    }
    if (rays) ctx->PSSetShaderResources(123, 1, noSrv);   // (2.2.0-dev.397; dev.398: t123)
    if (drawAir) { ProfMark(ctx, PR_RAINFX, 0); RainCeil(ctx, cur, g_air.depth); RainSndProbe(ctx); RainfallDraw(ctx, cur, g_air.depth); TrailDraw(ctx, cur, g_air.depth); BoltDraw(ctx, cur, g_air.depth); SmokeDraw(ctx, cur, g_air.depth); PlateDraw(ctx, cur); TrPathDraw(ctx, cur, g_air.depth); LampDbgFill(cur, g_air.depth); ProfMark(ctx, PR_RAINFX, 1); ProfMark(ctx, PR_LEAVES, 0); SeasonMaps(ctx, cur, g_air.depth); SeasonAirDraw(ctx, cur, g_air.depth); ProfMark(ctx, PR_LEAVES, 1); ProfMark(ctx, PR_LENS, 0); LensDraw(ctx); ProfMark(ctx, PR_LENS, 1); }   // (2.2.0-dev.114: rain .. paths, the lens timed apart)   // 1.83: rain falling; 1.84: on the lens (rainfall.inc); 2.1.0 dev.20: leaves (season.inc); dev.21: the rain map's ceilings (rain.inc), the trees' map
    if (g_viewR == 24 && g_psEditor && g_cbLamp && g_camFrame[cur] == g_frame + 1) {
        ctx->PSSetConstantBuffers(6, 1, &g_cbLamp);
        ctx->PSSetShaderResources(28, 1, &g_camRec[cur].srv);   // this frame's camera
        ctx->PSSetShaderResources(33, 1, g_lampUseSrv ? &g_lampUseSrv : &g_lampSrv);
        ctx->PSSetShaderResources(56, 1, &g_expoSrv);   // 2.2.0-dev.21: the game's exposure (the gizmo under it)
        {   // 2.2.0-dev.122: the lamp tiles, when made this frame (PS_Editor: each pixel its tile's lamps only)
            bool tl = g_tileFrame == g_frame + 1, ed = g_edFrame == g_frame + 1;   // (dev.334: the dot cells first)
            ID3D11ShaderResourceView* ts[2] = { ed ? g_edSrv[0] : tl ? g_tileRT[0].srv : 0, ed ? g_edSrv[1] : tl ? g_tileRT[1].srv : 0 };
            ctx->PSSetShaderResources(31, 2, ts);
        }
        oPSSetShader(ctx, g_psEditor, 0, 0);
        ProfMark(ctx, PR_EDITOR, 0);   // (dev.333: timed apart)
        Replay(ctx, g_air.dc);
        if (g_psEditorOv) {   // 2.2.0-dev.418: again into a target of its own: over the finished picture at Present
            D3D11_TEXTURE2D_DESC od = {};
            if (g_edOv.t) g_edOv.t->GetDesc(&od);
            if (!g_edOv.t || od.Width != sd.Width || od.Height != sd.Height) { FreeRT(g_edOv); MakeRT(g_edOv, sd.Width, sd.Height, DXGI_FORMAT_R8G8B8A8_UNORM, false); }
            if (g_edOv.rtv) {
                const FLOAT z[4] = { 0, 0, 0, 0 };
                ctx->ClearRenderTargetView(g_edOv.rtv, z);
                OmSet(ctx, 1, &g_edOv.rtv, 0);
                ctx->OMSetBlendState(0, 0, 0xffffffff);
                oPSSetShader(ctx, g_psEditorOv, 0, 0);
                Replay(ctx, g_air.dc);
                OmSet(ctx, 1, &g_sceneRtv, 0);
                ctx->OMSetBlendState(g_blendAir, 0, 0xffffffff);
                g_edOvReady = true;
            }
        }
        ProfMark(ctx, PR_EDITOR, 1);
    }
    ctx->PSSetShaderResources(91, 3, noSrv);
    ProfMark(ctx, PR_AIR, 1);
    GrassDbgStage(ctx, 5);   // 1.98c: the grass's debug (grass.inc)

    // restore
    ID3D11RenderTargetView* none = 0;
    OmSet(ctx, 1, &none, 0);
    ctx->VSSetShader(sVs, 0, 0); oPSSetShader(ctx, sPs, 0, 0);
    ctx->IASetInputLayout(sIl); ctx->IASetVertexBuffers(0, 2, sVb, sSt, sOf); ctx->IASetIndexBuffer(sIb, sIbF, sIbO);
    ctx->IASetPrimitiveTopology(sTop);
    ctx->VSSetConstantBuffers(0, 4, sVcb); ctx->PSSetConstantBuffers(0, 7, sPcb);
    ctx->PSSetShaderResources(0, 42, sSrv); PsSmp(ctx, 9, 5, sSmp);
    OmSet(ctx, 8, sRtv, sDsv); ctx->RSSetViewports(nVp, sVp);
    ctx->OMSetBlendState(sBl, sBf, sBm); ctx->OMSetDepthStencilState(sDs, sRef); ctx->RSSetState(sRs);
    IUnknown* rel[] = { sVs, sPs, sIl, sVb[0], sVb[1], sIb, sVcb[0], sVcb[1], sVcb[2], sVcb[3], sPcb[0], sPcb[1], sPcb[2], sPcb[3],
                        sPcb[4], sPcb[5], sPcb[6], sSmp[0], sSmp[1], sSmp[2], sSmp[3], sSmp[4], sDsv, sBl, sDs, sRs };
    for (int i = 0; i < (int)(sizeof(rel) / sizeof(rel[0])); ++i) if (rel[i]) rel[i]->Release();
    for (int i = 0; i < 8; ++i) if (sRtv[i]) sRtv[i]->Release();
    for (int i = 0; i < 42; ++i) if (sSrv[i]) sSrv[i]->Release();
    g_airDoneFrame = g_frame;
}

static void SunPassLocked(ID3D11DeviceContext* ctx, SunInfo* s, const DrawCall& dc)
{
    if (!EnsureResources(ctx)) return;
    CpuTimer cpu;
    ID3D11RenderTargetView* rtvs[8] = {};
    ID3D11DepthStencilView* dsv = 0;
    ctx->OMGetRenderTargets(8, rtvs, &dsv);
    ID3D11RenderTargetView* rtv = rtvs[0];
    ID3D11Resource* res = 0;
    ID3D11Texture2D* rt = 0;
    if (rtv) rtv->GetResource(&res);
    if (res) res->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&rt);
    bool go = false;
    if (rt) {
        D3D11_TEXTURE2D_DESC d;
        rt->GetDesc(&d);
        // only the main view (reflections and such are rendered smaller). 1.98a: and of the screen's shape: on some PCs
        // (an AMD player's, with a dxgi.dll proxy) the game lit a 4096x4096 view too, every frame: our passes ran twice
        // and our targets were made anew twice a frame (and the sun far too bright)
        bool odd = g_bbW && g_bbH && fabsf((float)d.Width * MainH() - (float)d.Height * MainW()) > 0.02f * (float)d.Height * MainW();
        if (g_bbW && (d.Width + 8 < MainW() || odd)) {
            ++g_skipSmall;
            static bool told;
            if (odd && !told) { told = true; Log("sun pass: a %ux%u view (not the screen's shape) left alone", d.Width, d.Height); }
        } else {
            g_rtW = d.Width; g_rtH = d.Height; g_rtFmt = d.Format;
            go = d.SampleDesc.Count == 1;
        }
    }
    bool imm = Immediate(ctx);
    // Fast: our result is blended onto the game's (dual-source blending), no copy of the frame.
    // The copy is still made for the views that show the game's own image and for captures.
    bool fast = g_p[P_FAST].v > 0.5f && g_blendDual && g_psSun[2] && !ViewNeedsCopy(g_viewR);
    bool needCopy = !fast || (g_captureReq && imm);
    if (go && needCopy && !EnsureCopy(rt, rtv)) {
        if (fast) needCopy = false;   // only the capture is lost
        else go = false;
    }
    if (go) {
        if (needCopy) {
            ProfMark(ctx, PR_COPY, 0);
            ctx->CopyResource(g_copy, rt);
            ProfMark(ctx, PR_COPY, 1);
        }
        ++g_frameSun;
        if (g_wantDump && g_dumpsLeft > 0 && imm) { g_wantDump = 0; --g_dumpsLeft; DumpPass(ctx, s); }

        // save what we touch
        ID3D11ShaderResourceView* savedSrv[15], *savedLampSrv[5];
        ID3D11SamplerState* savedSmp[5];
        ID3D11Buffer* savedCb = 0;
        ID3D11BlendState* savedBlend = 0;
        FLOAT savedFactor[4];
        UINT savedMask = 0;
        ctx->PSGetShaderResources(16, 15, savedSrv);
        ctx->PSGetShaderResources(31, 5, savedLampSrv);
        ctx->PSGetSamplers(9, 5, savedSmp);
        ctx->PSGetConstantBuffers(5, 1, &savedCb);
        ctx->OMGetBlendState(&savedBlend, savedFactor, &savedMask);

        // the game's inputs at our fixed slots
        ID3D11ShaderResourceView* in[9] = { needCopy ? g_copySrv : 0, 0, 0, 0, 0, 0, 0, 0, 0 };
        int slots[8] = { s->tDepth, s->tNormal, s->tDiffuse, s->tSpec, s->tAdd, s->tShadow, s->tCloud, s->tVfx };
        for (int k = 0; k < 8; ++k) if (slots[k] >= 0) ctx->PSGetShaderResources(slots[k], 1, &in[k + 1]);
        ID3D11SamplerState* cmp = 0;
        if (s->sCmp >= 0) ctx->PSGetSamplers(s->sCmp, 1, &cmp);
        bool cmpGreater = false;
        if (cmp) {
            D3D11_SAMPLER_DESC sdsc;
            cmp->GetDesc(&sdsc);
            cmpGreater = sdsc.ComparisonFunc == D3D11_COMPARISON_GREATER || sdsc.ComparisonFunc == D3D11_COMPARISON_GREATER_EQUAL;
        }
        float smW = 2048, smH = 6144;
        if (in[6]) {
            ID3D11Resource* sr = 0;
            in[6]->GetResource(&sr);
            g_sunShadowTex = sr;
            ID3D11Texture2D* st = 0;
            if (sr) { sr->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&st); sr->Release(); }
            if (st) { D3D11_TEXTURE2D_DESC sd; st->GetDesc(&sd); smW = (float)sd.Width; smH = (float)sd.Height; st->Release(); }
        }

        LightCB cb;
        memset(&cb, 0, sizeof(cb));
        cb.L0[0] = s->oKeyCol; cb.L0[1] = s->oKeyDir; cb.L0[2] = s->oC; cb.L0[3] = s->oC2;  // -1 = not in this variant
        cb.L1[0] = s->oArr4; cb.L1[1] = s->oScale < 0 ? 0 : s->oScale; cb.L1[2] = s->oW2L < 0 ? 0 : s->oW2L; cb.L1[3] = s->oView;
        int flags = 0;
        if (s->tShadow >= 0 && in[6] && cmp) flags |= 1;
        if (s->tSpec >= 0 && in[4]) flags |= 2;
        if (s->tAdd >= 0 && in[5]) flags |= 4;
        if (s->tCloud >= 0 && s->oMask >= 0 && in[7]) flags |= 8;
        if (cmpGreater) flags |= 16;
        if (s->lambert) flags |= 32;
        if (s->ashikhmin) flags |= 64;
        if (s->tVfx >= 0 && in[8]) flags |= 128;
        ID3D11ShaderResourceView* irr = 0;   // the game's sky-light cube at our t63 (modern lighting)
        if (s->tIrr >= 0) ctx->PSGetShaderResources(s->tIrr, 1, &irr);
        if (irr) { flags |= 512; ctx->PSSetShaderResources(63, 1, &irr); irr->Release(); }
        bool airLate = g_airWorks && imm;
        if (airLate) flags |= 256;
        cb.L2[0] = s->oCamDir;  // -1: no camera direction (no-shadow variant)
        cb.L2[1] = s->oMask < 0 ? 0 : s->oMask;
        cb.L2[2] = flags;
        cb.L2[3] = g_viewR;
        cb.P40[0] = g_enabled ? (float)(int)(g_p[471].v + 0.5f) : 0.0f;   // 2.2.0-dev.76: Thermal
        cb.P41[0] = g_p[480].v;   // 2.2.0-dev.95: CarOvercast
        cb.P42[0] = g_p[516].v; cb.P42[1] = g_p[517].v; cb.P42[2] = g_p[518].v; cb.P42[3] = g_p[607].v;   /* (dev.294: PaintDeckSides) */   // 2.2.0-dev.196
        cb.P43[0] = g_lampDayF; cb.P43[1] = g_p[548].v; cb.P43[2] = g_lampDayOurs ? 1.0f : 0.0f; cb.P43[3] = g_p[554].v;   // (dev.225: w CarNormalSmooth)
        cb.P44[0] = g_p[556].v; cb.P44[1] = g_p[557].v; cb.P44[2] = g_p[558].v; cb.P44[3] = g_p[560].v;
        cb.P45[0] = g_p[561].v; cb.P45[1] = g_p[586].v; cb.P45[2] = g_p[587].v; cb.P45[3] = g_p[588].v; cb.P46[0] = g_p[590].v; cb.P46[1] = g_p[597].v; cb.P46[2] = g_p[605].v; cb.P46[3] = g_p[606].v; cb.P47[0] = g_p[609].v; cb.P47[1] = g_p[610].v; cb.P48[0] = g_p[611].v; cb.P48[1] = g_p[612].v; cb.P48[2] = g_crWheelWet; cb.P48[3] = g_p[614].v; cb.P47[2] = g_lnSky; cb.P47[3] = g_p[703].v; cb.P50[0] = g_p[704].v; /* (2.2.0-dev.395) */ cb.P51[0] = g_p[706].v; /* (2.2.0-dev.398) */ cb.P51[1] = g_p[707].v; cb.P51[2] = (float)WET_DBG; cb.P51[3] = g_p[709].v; cb.P52[0] = g_secOff[S_AO] ? 0.0f : g_p[724].v; /* (2.2.0-dev.497: CarGroundAO) */ cb.P52[1] = g_p[734].v; /* (2.2.0-dev.507: WetSheen) */ /* (2.2.0-dev.404; dev.407: one part, WetDarken) */ /* (2.2.0-dev.399) */ /* (2.2.0-dev.393: WetStreaks) */ cb.P49[0] = g_lnScene; cb.P49[1] = g_lnDir[0] * g_lnDl; cb.P49[2] = g_lnDir[1] * g_lnDl; cb.P49[3] = g_lnDir[2] * g_lnDl; /* (2.2.0-dev.346: lightning) */ cb.P37[0] = g_paintSrv && g_paintFrame == g_frame + 1 ? (float)(int)(g_p[285].v + 0.5f) : 0.0f; cb.P37[3] = g_p[608].v;   /* (dev.295: the finish's kind, PaintPeelSize, in PS_Sun too) */   /* (2.2.0-dev.292: z PaintModel, w PaintPeel) */   /* (2.2.0-dev.283: y CarRivulets) */   // (dev.254: y z w the tyres)   // 2.2.0-dev.229   // 2.2.0-dev.226   // 2.2.0-dev.213
        cb.P41[1] = g_paintSrv && g_paintFrame == g_frame + 1 ? 1.0f : 0.0f;
        cb.P41[2] = g_p[482].v;   // 2.2.0-dev.102: CarDropsFar
        cb.P41[3] = g_p[483].v;   // 2.2.0-dev.104: CarDropsFarMax (dev.105: a radius in pixels)   // 2.2.0-dev.97: the cars' paint mask (t93) in the sun pass
        cb.P40[1] = g_crValid ? g_crFilm : 0.0f; cb.P40[2] = g_p[476].v; cb.P40[3] = g_p[477].v;   // 2.2.0-dev.91: the wet car: its film, CarMist, CarGlassFog
        cb.P39[3] = (g_p[P_SS_MASK_HALF].v > 0.5f ? 1.0f : 0.0f) + (g_p[P_REL_SKY2].v > 0.5f ? 2.0f : 0.0f) +
                    (g_p[P_SSR_EARLY_OUT].v > 0.5f ? 4.0f : 0.0f) + (g_p[P_SSR_GRAZE].v > 0.5f ? 8.0f : 0.0f) +   // (2.1.0)
                    (g_p[438].v >= 23.5f ? 32.0f : g_p[438].v >= 15.5f ? 16.0f : 0.0f);   // (2.2.0: BounceRays)
        cb.size[0] = (float)g_rtW; cb.size[1] = (float)g_rtH; cb.size[2] = smW; cb.size[3] = smH;
        cb.P0[0] = g_p[0].v; cb.P0[1] = g_p[1].v; cb.P0[2] = g_p[2].v; cb.P0[3] = g_p[3].v;
        cb.P1[0] = g_p[4].v; cb.P1[1] = g_p[5].v; cb.P1[2] = g_p[6].v; cb.P1[3] = g_p[7].v;
        cb.P2[0] = g_p[8].v; cb.P2[1] = g_p[9].v; cb.P2[2] = g_p[10].v; cb.P2[3] = (float)(g_frame % 64);
        cb.P3[0] = g_p[11].v * 0.01f;
        cb.P3[1] = g_p[12].v;
        cb.P3[2] = g_p[13].v;
        cb.P3[3] = g_p[14].v;
        cb.P4[0] = g_p[15].v;
        cb.P4[1] = g_p[16].v * g_hazeMul;
        cb.P4[2] = g_p[17].v;
        cb.P4[3] = g_p[18].v;
        cb.P5[0] = g_p[19].v;
        cb.P5[1] = g_p[20].v;
        cb.P5[2] = g_p[455].v;   // 2.2.0-dev.43: the lamps' halo size (m)
        cb.P38[2] = g_p[453].v; cb.P38[3] = g_p[454].v;   // 2.2.0-dev.45: the lamps' cone / halo in the air (this pass's constants: dev.43 set them only in the air's)
        cb.P6[0] = g_p[P_BOUNCE].v;
        cb.P6[1] = g_p[P_BOUNCE_R].v;
        cb.P7[0] = g_p[P_BOUNCE_ALL].v;
        cb.P7[1] = g_p[P_BOUNCE_HIST].v;
        if (PhotoStill() && cb.P7[1] > 0) cb.P7[1] = 0.985f;   // (2.2.0-dev.5: a still picture: the bounce light's noise averaged out over more frames)
        cb.P8[0] = g_p[P_LAMP].v;
        cb.P8[1] = g_p[P_LAMP_THR].v;
        cb.P8[2] = g_p[P_LAMP_RADIUS].v;
        cb.P7[2] = LampReachAll();   // (2.2.0-dev.432: was LampReach + LampRadius)
        cb.P8[3] = g_p[P_LAMP_DAY].v;
        cb.P9[0] = g_p[P_LAMP_SHADOW].v;
        cb.P9[1] = g_p[P_LAMP_SHADOW_T].v;
        cb.P9[2] = g_p[P_NIGHT_AMB].v;
        cb.P10[0] = g_p[P_SOFT_SUN].v;
        cb.P11[0] = g_p[P_SKY_OCC].v; cb.P11[1] = g_p[P_SKY_OCC + 1].v; cb.P11[2] = g_p[109].v; cb.P11[3] = g_p[112].v;   // car paint reflections, puddles
        cb.P12[0] = g_p[P_SSR].v; cb.P12[1] = g_p[P_SSR + 1].v; cb.P12[2] = g_p[P_SSR + 2].v;
        cb.P14[0] = g_p[P_GLOW].v; cb.P14[1] = g_p[P_GLOW + 1].v; cb.P14[2] = g_p[P_GLOW + 2].v;
        cb.P16[0] = g_p[P_PBR].v; cb.P16[1] = g_p[P_PBR + 1].v; cb.P16[2] = g_p[P_PBR + 2].v; cb.P16[3] = g_p[P_PBR + 3].v;
        cb.P17[0] = g_p[P_REL].v; cb.P17[1] = g_p[P_REL + 1].v; cb.P17[2] = g_p[P_REL + 2].v * 0.01f; cb.P17[3] = g_p[P_REL + 3].v;
        for (int j = 0; j < 3; ++j) { cb.P18[j] = g_sunOurs[j]; cb.P19[j] = g_sunCol[j]; }   // our sun (SunPath)
        cb.P18[3] = g_sunW; cb.P19[3] = g_sunActive ? 1.0f : 0.0f;
        cb.P20[0] = g_sunG; cb.P20[1] = g_sunMoonMaps ? 1.0f : 0.0f; cb.P20[2] = g_skyLum; cb.P20[3] = g_p[P_SSR_RAY].v;
        cb.P34[0] = g_p[266].v;   // 1.98f: PerfTest
        cb.P34[1] = g_p[269].v;   // 1.98v: SkyOvercastLight
        cb.P34[2] = g_p[270].v;   // 1.98c: CarTest
        cb.P34[3] = g_p[271].v;   // 1.98c: CarCare
        cb.P21[1] = g_p[P_WET_OTHER].v;
        cb.P21[3] = g_p[P_NOISE + 3].v;
        cb.P22[0] = g_p[P_NOISE + 5].v; cb.P22[1] = g_p[P_NOISE + 4].v; cb.P22[2] = g_p[P_NOISE + 1].v; cb.P22[3] = g_p[P_NOISE].v;
        cb.P23[0] = g_p[P_NOISE + 2].v; cb.P23[1] = g_p[P_NOISE + 7].v;
        cb.P24[0] = g_p[P_NOISE + 8].v;   // 1.46: the history's clip; the sky probe drawn of late (sky.inc)
        cb.P25[0] = g_p[188].v; cb.P25[1] = g_p[189].v; cb.P25[2] = g_p[190].v;   // 1.66: the AO options
        cb.P25[3] = g_p[257].v;   // 1.96g: SsrEdges
        cb.P23[3] = g_p[258].v; cb.P29[3] = g_p[259].v;   // 1.96j: LampTileDepth, LampShadowMin
        cb.P26[0] = g_p[191].v; cb.P26[1] = g_p[192].v; cb.P26[2] = g_p[193].v; cb.P26[3] = g_p[194].v;   // 1.67: the reflected sky
        cb.P27[0] = g_p[197].v; cb.P27[1] = g_p[198].v; cb.P27[2] = g_p[199].v;   // 1.70: car paint
        cb.P27[3] = g_p[200].v;   // 1.73: rain drops on the player's car
        RainFrame(ctx);   // 1.84: the player's car found this frame before its constants are written (t77, P29.y)
        cb.P28[0] = g_crValid ? 1.0f : 0.0f; cb.P28[1] = g_crBlown[0]; cb.P28[2] = g_crBlown[1]; cb.P28[3] = g_crBlown[2];   // 1.74
        {   // (2.2.0-dev.537: the shader clock by the game's time (g_timeMul): rain, ripples and drops stop with it)
            static LONGLONG last; static double clk;
            LARGE_INTEGER tq; QueryPerformanceCounter(&tq);
            double d = last && g_qpf.QuadPart ? (double)(tq.QuadPart - last) / g_qpf.QuadPart : 0.0;
            last = tq.QuadPart;
            if (d > 0.0 && d < 1.0) clk += d * g_timeMul;
            if (clk > 3600.0) clk -= 3600.0;
            cb.P29[0] = (float)clk;
        }
        cb.P29[1] = g_playerGpuFrame == g_frame + 1 ? 1.0f : 0.0f;   // 1.78: t77 holds the player's car's matrix of this frame
        cb.P29[2] = CarMapSrv() ? 1.0f : 0.0f;                         // 1.80: t78 its shape (view 37 checks it)
        {   // 1.83: rain falling (rainfall.inc; the weather's rain), the wind, the camera's velocity
            float R = WxRainFall();   // (2.2.0-dev.375: none in winter)
            cb.P30[0] = R * g_p[217].v; cb.P30[1] = g_p[218].v; cb.P30[2] = g_p[219].v; cb.P30[3] = g_p[220].v;
            cb.P31[0] = g_wind[0]; cb.P31[1] = HlOnNow() ? g_p[235].v : 0.0f; cb.P31[2] = g_wind[2]; cb.P31[3] = g_p[221].v;   // (1.88b: y: RainHeadlights, the game's lights on)
            cb.P32[0] = g_camVel[0]; cb.P32[1] = g_camVel[1]; cb.P32[2] = g_camVel[2]; cb.P32[3] = g_p[226].v;   // (1.84: RainSpeed)
            cb.P33[0] = g_p[233].v; cb.P33[1] = R; cb.P33[2] = g_p[227].v; cb.P33[3] = g_p[234].v;   // (1.88: RainBright, CarDropsVisible)                               // (1.84: UnderCarDark)
        }
        cb.P24[1] = g_probeSrv && g_probeFrame && g_frame + 1 - g_probeFrame < 120 ? 1.0f : 0.0f;
        {   // 1.41: the sky panorama's fading this frame (~8 s half)
            static LARGE_INTEGER lastQ; LARGE_INTEGER q; QueryPerformanceCounter(&q);
            float dt = lastQ.QuadPart && g_qpf.QuadPart ? (float)(q.QuadPart - lastQ.QuadPart) / g_qpf.QuadPart : 0.016f;
            lastQ = q;
            dt = dt < 0 ? 0 : dt > 0.25f ? 0.25f : dt;
            cb.P21[2] = expf(-dt * 0.1155f);    // (1.45: ~60 s half; 1.94: ~6 s: the weather moves on, the probe fills in)
            cb.P23[2] = g_sunActive ? 0.02f + g_skyLum : 1.0f;   // 1.45: the sky's level now (the panorama kept divided by it)
        }
        cb.P9[3] = g_p[P_LAMP_SHADOW_MAPS].v > 0.5f && g_lsSrv ? g_p[P_LAMP_SIZE].v : 0.0f;
        D3D11_MAPPED_SUBRESOURCE m;
        ID3D11SamplerState* smp[4] = { cmp, g_sPoint, g_sWrap, g_sText };
        ID3D11ShaderResourceView* none[6] = {};
        ctx->PSSetShaderResources(16, 9, in);
        CarRainBind(ctx);   // 1.74: the car's rain drops for PS_Sun (t73 .. t76)
        ctx->PSSetShaderResources(25, 6, none);
        PsSmp(ctx, 10, 4, smp);
        ctx->PSSetConstantBuffers(5, 1, &g_cb);
        SkyBindForSun(ctx);   // our clouds' cover: their shadows (sky.inc)
        RainBind(ctx);        // the rain map (rain.inc)
        ctx->PSSetShaderResources(120, 1, g_carMaskSrv && g_carMaskFrame == g_frame + 1 ? &g_carMaskSrv : none);   // 2.2.0-dev.68: the cars (LampCarShadows)
        { ID3D11ShaderResourceView* pm = g_paintSrv && g_paintFrame == g_frame + 1 ? g_paintSrv : 0; ctx->PSSetShaderResources(93, 1, &pm); }   // 2.2.0-dev.97: the cars' paint (CarOvercast)
        ctx->PSSetShaderResources(56, 1, &g_expoSrv);   // the game's exposure (the debug views)
        ctx->OMSetBlendState(0, 0, 0xffffffff);

        // 1) half resolution: AO, light shafts, contact shadows and bounce light (the screen-space parts)
        bool half = g_halfRes && g_psHalf && g_psGIBlur && EnsureHalf(g_rtW / 2, g_rtH / 2);
        if (half && imm) LampsReadBack(ctx, g_frame);
        if (imm) CamReadBack(ctx, g_frame);   // (dev.22f)
        bool lampsByDay = g_p[P_LAMP_DAY].v > 0 || g_viewR == 24 || g_weOn;   // (in full day the lamps are off: sunshadow.inc)
        // 2.2.0-dev.213: full day by our sun when the lamps go by it (LampOnBy); the always-on lamps (tunnels) still sent then
        bool lampFullDay = g_lampDayOurs ? g_lampDayF > 0.995f : g_ssFullDay;
        if (g_frame % 30 == 0) {
            bool a = false;
            for (int k = 0; k < g_presetCount && !a; ++k) a = g_presets[k].on > 1.5f;
            for (int k = 0; k < g_mapCount && !a; ++k) a = g_map[k].always != 0;
            g_lampAlwaysAny = a;
        }
        g_lampDayOff = lampFullDay && !lampsByDay;
        g_lampUse = half && imm && (g_p[P_LAMP].v > 0 || g_viewR == 24) && (!lampFullDay || lampsByDay || g_lampAlwaysAny) ? LampsUpload(ctx) : 0;
        bool bounce = half && g_p[P_BOUNCE].v > 0;
        cb.P7[3] = bounce ? 1.0f : 0.0f;
        ID3D11Buffer* savedCb6 = 0;
        ctx->PSGetConstantBuffers(6, 1, &savedCb6);
        if (g_cbLamp) ctx->PSSetConstantBuffers(6, 1, &g_cbLamp);
        if (!half) cb.P6[0] = 0;
        int cur = g_frame & 1, last = cur ^ 1;
        bool ssOk = false;
        if (half) {
            // what the previous frame left: its camera, its finished image and its bounce light
            bool prevCam = imm && g_psCam && g_camFrame[last] == g_frame;           // stored as frame + 1
            bool prevRad = prevCam && g_radFrame == g_frame;
            bool hist = prevCam && g_giFrame[last] == g_frame && g_p[P_BOUNCE_HIST].v > 0;
            LightCB hc = cb;
            hc.size[0] = (float)g_halfW; hc.size[1] = (float)g_halfH;
            hc.P5[3] = 0;
            hc.P6[2] = prevRad ? 1.0f : 0.0f;
            hc.P6[3] = hist ? 1.0f : 0.0f;
            if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &hc, sizeof(hc)); ctx->Unmap(g_cb, 0); }
            D3D11_VIEWPORT svp[16]; UINT nvp = 16;
            ctx->RSGetViewports(&nvp, svp);
            D3D11_VIEWPORT hv = { 0, 0, (float)g_halfW, (float)g_halfH, 0, 1 };
            ProfMark(ctx, PR_HALF, 0);
            ProfMark(ctx, PR_TILES, 0);   // (1.98b: timed apart)
            if (imm && g_psCam) {   // this frame's camera, for the next frame (bounce, lamps)
                D3D11_VIEWPORT cv = { 0, 0, 4, 2, 0, 1 };
                OmSet(ctx, 1, &g_camRec[cur].rtv, 0);
                ctx->RSSetViewports(1, &cv);
                oPSSetShader(ctx, g_psCam, 0, 0);
                Replay(ctx, dc);
                g_camFrame[cur] = g_frame + 1;
                SsNote(ctx, g_camRec[cur].t, s->oKeyDir, s->oKeyCol);   // our sun shadows' placement, day / night (sunshadow.inc)
                // the lamps' final buffer: the traffic cars' lights put on their cars as drawn this frame
                g_lampUseSrv = g_lampSrv;
                if (g_lampUse > 0 && g_psLampFix && g_lampSrv) {
                    if (!g_lampFixBuf) {
                        D3D11_BUFFER_DESC fb = {};
                        fb.ByteWidth = kLampsUp * 5 * 16; fb.Usage = D3D11_USAGE_DEFAULT; fb.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
                        D3D11_RENDER_TARGET_VIEW_DESC rv = {};
                        rv.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; rv.ViewDimension = D3D11_RTV_DIMENSION_BUFFER;
                        rv.Buffer.FirstElement = 0; rv.Buffer.NumElements = kLampsUp * 5;
                        D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
                        sv.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; sv.ViewDimension = D3D11_SRV_DIMENSION_BUFFER; sv.Buffer.NumElements = kLampsUp * 5;
                        if (FAILED(NlBuf(__FILE__, __LINE__, &fb, 0, &g_lampFixBuf)) || FAILED(g_dev->CreateRenderTargetView(g_lampFixBuf, &rv, &g_lampFixRtv)) ||
                            FAILED(g_dev->CreateShaderResourceView(g_lampFixBuf, &sv, &g_lampFixSrv))) {
                            Log("lamp fix buffer failed"); g_psLampFix = 0;
                        }
                    }
                    if (g_lampFixRtv && g_lampFixSrv) {
                        OmSet(ctx, 1, &g_lampFixRtv, 0);
                        D3D11_VIEWPORT fv = { 0, 0, (float)(kLampsUp * 5), 1, 0, 1 };
                        ctx->RSSetViewports(1, &fv);
                        ID3D11ShaderResourceView* fi[2] = { g_lampSrv, g_carMatSrv };
                        ctx->PSSetShaderResources(45, 2, fi);
                        oPSSetShader(ctx, g_psLampFix, 0, 0);
                        Replay(ctx, dc);
                        ID3D11RenderTargetView* nr = 0;
                        OmSet(ctx, 1, &nr, 0);
                        ID3D11ShaderResourceView* nz[2] = {};
                        ctx->PSSetShaderResources(45, 2, nz);
                        g_lampUseSrv = g_lampFixSrv;
                    }
                }
                // which lamps light which screen tile, with this frame's camera
                if (g_lampUse > 0 && g_psTiles && g_lampSrv && EnsureTiles(g_rtW, g_rtH)) {
                    ID3D11ShaderResourceView* nt[4] = {};
                    ctx->PSSetShaderResources(81, 4, nt);
                    ctx->PSSetShaderResources(90, 1, nt);
                    // 2.2.0-dev.526 (LampTilesCS, FL 11): both steps in one compute pass (CS_Tiles), the same targets
                    bool tcs = g_csTiles && g_tileUav[6] && g_p[788].v > 0.5f;
                    if (tcs) {
                        ID3D11RenderTargetView* nr = 0;
                        OmSet(ctx, 1, &nr, 0);
                        TilesCS(ctx, g_camRec[cur].srv, g_lampUseSrv ? g_lampUseSrv : g_lampSrv);
                        if (cb.P23[3] > 0.5f) TzCopy(ctx);
                    }
                    // 1.98f: the depth cut's ranges in 8 x 8 blocks first (PS_TileZ), then each tile reads 4 x 4 of them
                    if (!tcs && cb.P23[3] > 0.5f && g_psTileZ) {
                        OmSet(ctx, 1, &g_tileZ.rtv, 0);
                        D3D11_VIEWPORT zv = { 0, 0, (float)(g_tileW * 4), (float)(g_tileH * 4), 0, 1 };
                        ctx->RSSetViewports(1, &zv);
                        oPSSetShader(ctx, g_psTileZ, 0, 0);
                        Replay(ctx, dc);
                        TzCopy(ctx);   // 2.2.0-dev.179: to the CPU, for the hidden lamps
                    }
                    ID3D11RenderTargetView* tr[6] = { g_tileRT[0].rtv, g_tileRT[1].rtv, g_tileRT[2].rtv, g_tileRT[3].rtv,
                                                      g_tileRT[4].rtv, g_tileRT[5].rtv };   // (1.96j: + the depth-cut set, 1.96k: + the glow's)
                    if (!tcs) {
                    OmSet(ctx, 6, tr, 0);
                    D3D11_VIEWPORT tv = { 0, 0, (float)g_tileW, (float)g_tileH, 0, 1 };
                    ctx->RSSetViewports(1, &tv);
                    ctx->PSSetShaderResources(28, 1, &g_camRec[cur].srv);
                    ctx->PSSetShaderResources(33, 1, g_lampUseSrv ? &g_lampUseSrv : &g_lampSrv);
                    ctx->PSSetShaderResources(90, 1, &g_tileZ.srv);
                    oPSSetShader(ctx, g_psTiles, 0, 0);
                    Replay(ctx, dc);
                    ctx->PSSetShaderResources(90, 1, nt);
                    }
                    g_tileFrame = g_frame + 1;
                    if (g_viewR == 49) TileStats(ctx);   // (2.2.0-dev.275)
                }
            }
            ProfMark(ctx, PR_TILES, 1);
            ssOk = SsMaskPass(ctx, dc, prevCam ? g_camRec[last].srv : 0);   // our sun shadows' mask (sunshadow.inc)
            // 2.2.0-dev.397: the shafts marched in our maps (bound now) x the clouds' shadow (PS_Half, P50.w)
            g_shOurs = ssOk && cb.P5[0] > 0 && cb.P4[1] > 0;
            hc.P50[3] = cb.P50[3] = g_shOurs ? 1.0f : 0.0f;
            if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &hc, sizeof(hc)); ctx->Unmap(g_cb, 0); }
            ID3D11ShaderResourceView* prevIn[3] = { prevCam ? g_camRec[last].srv : 0, prevRad ? g_hrt[4].srv : 0,
                                                    hist ? g_hrt[2 + last].srv : 0 };
            ctx->PSSetShaderResources(28, 3, prevIn);
            ProfMark(ctx, PR_AO, 0);   // (1.98b: timed apart)
            ID3D11RenderTargetView* hr[2] = { g_hrt[0].rtv, g_hrt[1].rtv };
            // 2.1.0 (dev.2): its samples over 2 frames (sky occlusion's directions, bounce's samples: half a frame; the
            // blurs' history adds them up). dev.1 drew half its pixels: contact shadows and shafts (no history) crawled
            // 2.2.0-dev.116: only when something in it is on (AO, sky occlusion, contact shadows, light shafts, bounce, a
            // debug view); else its target is "open, lit" (1) and the pass is not drawn (~0.25 ms at 5120x1440 for nothing)
            bool halfPs = cb.P1[2] > 0 || cb.P11[0] > 0 || cb.P0[0] > 0 || ((cb.L2[2] & 1) && cb.P5[0] > 0 && cb.P4[1] > 0) || g_shOurs || bounce || g_viewR != 0;   // (dev.397: + g_shOurs)
            bool hcb = halfPs && g_p[P_HALF_CB].v > 0.5f;
            if (hcb) {
                LightCB nc = hc;
                nc.P39[2] = 1;
                if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &nc, sizeof(nc)); ctx->Unmap(g_cb, 0); }
            }
            ctx->RSSetViewports(1, &hv);
            if (halfPs) {
                OmSet(ctx, 2, hr, 0);
                oPSSetShader(ctx, g_psHalf, 0, 0);
                Replay(ctx, dc);
            } else {
                float one[4] = { 1, 1, 1, 6e4f };
                ctx->ClearRenderTargetView(g_hrt[0].rtv, one);
            }
            if (hcb && SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &hc, sizeof(hc)); ctx->Unmap(g_cb, 0); }
            // the occlusion smoothed (sky occlusion is noisy at 24 samples); 1.49: always (AO's 8 samples too), and over frames
            bool aSmooth = halfPs && g_psABlur && (g_p[P_SKY_OCC].v > 0 || g_p[6].v > 0);
            if (aSmooth) {
                bool aoHist = prevCam && g_aoFrame[last] == g_frame;   // last frame's, with its camera
                hc.P24[3] = aoHist ? 1.0f : 0.0f;
                if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &hc, sizeof(hc)); ctx->Unmap(g_cb, 0); }
                OmSet(ctx, 1, &g_hrt[9 + cur].rtv, 0);
                ctx->PSSetShaderResources(25, 1, &g_hrt[0].srv);
                ctx->PSSetShaderResources(71, 1, aoHist ? &g_hrt[9 + last].srv : none);
                oPSSetShader(ctx, g_psABlur, 0, 0);
                Replay(ctx, dc);
                ctx->PSSetShaderResources(25, 1, none);
                ctx->PSSetShaderResources(71, 1, none);
                g_aoFrame[cur] = g_frame + 1;
            }
            ProfMark(ctx, PR_AO, 1);
            ProfMark(ctx, PR_HALF, 1);
            if (bounce) {
                ProfMark(ctx, PR_BLUR, 0);
                OmSet(ctx, 1, &g_hrt[2 + cur].rtv, 0);
                ctx->PSSetShaderResources(27, 1, &g_hrt[1].srv);
                oPSSetShader(ctx, g_psGIBlur, 0, 0);
                Replay(ctx, dc);
                ctx->PSSetShaderResources(27, 4, none);
                if (imm) g_giFrame[cur] = g_frame + 1;
                ProfMark(ctx, PR_BLUR, 1);
            }
            ctx->PSSetShaderResources(28, 3, none);
            // lamp light alone, at the shown resolution (a game rendering wider for SSAA gets it at half the cost)
            if (g_lampUse > 0 && g_psLamps && g_tileFrame == g_frame + 1 && g_camFrame[cur] == g_frame + 1) {
                UINT lw = g_bbW && g_bbW < g_rtW ? g_bbW : g_rtW, lh = g_bbH && g_bbH < g_rtH ? g_bbH : g_rtH;
                int lres = (int)(g_p[P_LAMP_RES].v + 0.5f);
                bool split = lres >= 1;
                // 2.2.0-dev.114: 2 = a quarter of the screen each way (the pixel's strongest lamp is still drawn at full size by
                // the sun pass; the rest come up depth- and normal-aware): the lamps cost ~8 ms at 5120x1440, the user
                UINT ldiv = lres >= 2 ? 4u : split ? 2u : 1u;
                lw = (lw + ldiv - 1) / ldiv; lh = (lh + ldiv - 1) / ldiv;
                int glowD = (lres >= 2 ? 1 : 2) * (g_p[595].v > 0.5f ? 2 : 1);   // (2.2.0-dev.274: LampGlowQuarter)
                if (EnsureLampLT(lw, lh, glowD)) {
                    ProfMark(ctx, PR_LAMPS, 0);
                    LightCB lcb = cb;
                    lcb.size[0] = (float)lw; lcb.size[1] = (float)lh;
                    lcb.P9[3] = g_p[P_LAMP_SHADOW_MAPS].v > 0.5f && g_lsSrv ? g_p[P_LAMP_SIZE].v : 0.0f;
                    bool hl = HlReady();
                    lcb.P15[0] = hl ? g_p[P_HL_BEAM].v : 0.0f; lcb.P15[1] = hl && g_hlShadow ? 1.0f : 0.0f; lcb.P15[2] = g_p[P_HL_LEN].v;
                    lcb.P15[3] = split ? 1.0f : 0.0f;
                    g_lampSplit = split;
                    HlBind(ctx, hl);
                    // 2.2.0-dev.22: the glow in the air apart, at half this size (PS_LampGlow below): none here
                    float glowK = lcb.P14[0], beamK = lcb.P15[0];
                    bool glowApart = g_psLampGlow && g_lampGQ.rtv;
                    if (glowApart) { lcb.P14[0] = 0; lcb.P15[0] = 0; }
                    if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &lcb, sizeof(lcb)); ctx->Unmap(g_cb, 0); }
                    // 2.2.0-dev.80: the static lamps' shadow history: written as the 4th target, last frame's read
                    int hc = (int)(g_frame & 1);
                    const bool histOn = false;   // (2.2.0-dev.138: the static lamps' history removed)
                    ID3D11RenderTargetView* lt2[4] = { g_lampLT.rtv, g_lampGT.rtv, g_lampBT.rtv, histOn ? g_lsHist[hc].rtv : 0 };
                    OmSet(ctx, histOn ? 4 : 3, lt2, 0);
                    {
                        ID3D11ShaderResourceView* hs2[2] = { histOn && prevCam && g_lsHistFrame == g_frame ? g_lsHist[hc ^ 1].srv : 0,
                                                             histOn && prevCam ? g_camRec[last].srv : 0 };
                        ctx->PSSetShaderResources(102, 2, hs2);
                    }
                    D3D11_VIEWPORT lv = { 0, 0, (float)lw, (float)lh, 0, 1 };
                    ctx->RSSetViewports(1, &lv);
                    ctx->PSSetShaderResources(28, 1, &g_camRec[cur].srv);
                    ID3D11ShaderResourceView* li[4] = { g_tileRT[0].srv, g_tileRT[1].srv, g_lampUseSrv ? g_lampUseSrv : g_lampSrv, g_lsSrv };
                    ctx->PSSetShaderResources(31, 4, li);
                    LsBindCache(ctx);
                    ctx->PSSetShaderResources(120, 1, g_carMaskSrv && g_carMaskFrame == g_frame + 1 ? &g_carMaskSrv : none);   // 2.2.0-dev.68: the cars (LampCarShadows)
        { ID3D11ShaderResourceView* pm = g_paintSrv && g_paintFrame == g_frame + 1 ? g_paintSrv : 0; ctx->PSSetShaderResources(93, 1, &pm); }   // 2.2.0-dev.97: the cars' paint (CarOvercast)
                    TileCBind(ctx);
                    int pt = (int)(g_p[266].v + 0.5f);
                    ProfMark(ctx, PR_LPASS, 0);   // (2.2.0-dev.121: the lamps' parts timed apart)
                    // 2.2.0-dev.268: the bake's variants while it is read. dev.269: its gather in a pre-pass (PS_BakePre: 3
                    // targets, read at t107 .. t109); PerfTest 23 (or no targets): the gather in the lamp shader, as dev.268
                    bool bkOn = g_bkLive && g_psLampsBk && g_psLampsABk;
                    bool bkPre = bkOn && pt != 23 && g_psBakePre && EnsureBakePre(lw, lh);
                    bool bkOld = bkOn && !bkPre && g_psLampsBk0 && g_psLampsABk0;
                    ID3D11ShaderResourceView* bkSrv[3] = { g_bkPre[0].srv, g_bkPre[1].srv, g_bkPre[2].srv };
                    {
                        ID3D11ShaderResourceView* n3[3] = {};
                        ctx->PSSetShaderResources(107, 3, n3);
                    }
                    if (bkPre) {
                        ID3D11RenderTargetView* tp[3] = { g_bkPre[0].rtv, g_bkPre[1].rtv, g_bkPre[2].rtv };
                        OmSet(ctx, 3, tp, 0);
                        oPSSetShader(ctx, g_psBakePre, 0, 0);
                        Replay(ctx, dc);
                        OmSet(ctx, histOn ? 4 : 3, lt2, 0);
                        ctx->PSSetShaderResources(107, 3, bkSrv);
                    }
                    oPSSetShader(ctx, pt == 12 && g_psLampsLite ? g_psLampsLite : bkPre ? g_psLampsBk : bkOld ? g_psLampsBk0 : g_psLamps, 0, 0);   // (2.2.0-dev.83; dev.122: the lite one, a test)
                    // 2.2.0-dev.123: split sizes: in two (PS_LampsA: the light, the 4 strongest left; PS_LampsB: their soft
                    // shadows), unless PerfTest 13 / 12 (the one pass, the lite one: tests)
                    bool two = split && pt != 13 && pt != 12 && g_psLampsA && g_psLampsB && EnsureLampSplit(lw, lh);
                    if (two) {
                        ID3D11RenderTargetView* ta[7] = { g_lampLA.rtv, g_lampGT.rtv, g_lampBA.rtv, g_lampD[0].rtv, g_lampD[1].rtv, g_lampD[2].rtv, g_lampD[3].rtv };
                        OmSet(ctx, 7, ta, 0);
                        oPSSetShader(ctx, bkPre ? g_psLampsABk : bkOld ? g_psLampsABk0 : g_psLampsA, 0, 0);
                        ProfMark(ctx, PR_LPA, 0);
                        Replay(ctx, dc);
                        ProfMark(ctx, PR_LPA, 1);
                        ProfMark(ctx, PR_LPB, 0);
                        ID3D11RenderTargetView* tb[3] = { g_lampLT.rtv, g_lampBT.rtv, histOn ? g_lsHist[hc].rtv : 0 };
                        OmSet(ctx, histOn ? 3 : 2, tb, 0);
                        ID3D11ShaderResourceView* ins[6] = { g_lampLA.srv, g_lampBA.srv, g_lampD[0].srv, g_lampD[1].srv, g_lampD[2].srv, g_lampD[3].srv };
                        ctx->PSSetShaderResources(105, 6, ins);
                        // 2.2.0-dev.270 (LampPenTiles): PS_LampsBD (a 3rd target: the penumbra), its tiles added to the light.
                        // dev.271: 2 (or view 48): the screen rays' pixels; B split: B1 (the maps, everywhere), the stencil
                        // marked where a ray could change a shadow (PS_LampRayMark: the car rays' candidates by the car
                        // mask's blocks), B2 (the rays) there only; PerfTest 24: the one pass, as dev.270.
                        // dev.273: measured a wash (dev.272's pass profile, 3 spots: our passes -0.29 / +0.17 / +0.20 ms;
                        // its fixed costs: B1's RGBA32F out, the mark pass, B2 reading its inputs again, the car blocks =
                        // what the rays' registers cost the one pass): the one pass again by default; the split only for
                        // PerfTest 24 (a test now) and LampPenTiles 2 / view 48 (the rays shown: only the split knows them)
                        int penMode = g_viewR == 48 ? 2 : (int)(g_p[593].v + 0.5f);
                        bool bSplit = (pt == 24 || penMode >= 2) && g_psLampsB1 && g_psLampsB1D && g_psLampsB2 && g_psLampRayMark && EnsureRaySplit(lw, lh);
                        bool penDbg = penMode > 0 && g_psLampsBD && g_psLampPenTint && g_psLampRayTint && EnsurePen(lw, lh);
                        g_penSplit = bSplit;
                        ID3D11ShaderResourceView* no6[6] = {};
                        if (bSplit) {
                            ID3D11ShaderResourceView* sv4[4] = {};
                            ctx->PSGetShaderResources(111, 4, sv4);   // (kept: tLampFull, the glow's, PS_SSR's there)
                            ctx->PSSetShaderResources(111, 4, no6);
                            // the car mask's blocks (only with this frame's mask: else none, as LampVis has none)
                            bool carsOn = g_carMaskSrv && g_carMaskFrame == g_frame + 1 && g_psCarBlk16 && g_psCarBlk8;
                            UINT cw = 0, ch = 0;
                            if (carsOn) {
                                ID3D11Resource* r = 0; g_carMaskSrv->GetResource(&r);
                                ID3D11Texture2D* t2 = 0; if (r) { r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t2); r->Release(); }
                                if (t2) { D3D11_TEXTURE2D_DESC td; t2->GetDesc(&td); cw = td.Width; ch = td.Height; t2->Release(); }
                                carsOn = cw && EnsureCarBlk(cw, ch);
                            }
                            if (carsOn) {
                                const UINT sz[3] = { 16, 128, 1024 };
                                for (int k = 0; k < 3; ++k) {
                                    OmSet(ctx, 1, &g_carB[k].rtv, 0);
                                    D3D11_VIEWPORT cv = { 0, 0, (float)((cw + sz[k] - 1) / sz[k]), (float)((ch + sz[k] - 1) / sz[k]), 0, 1 };
                                    ctx->RSSetViewports(1, &cv);
                                    if (k > 0) ctx->PSSetShaderResources(112, 1, &g_carB[k - 1].srv);
                                    oPSSetShader(ctx, k == 0 ? g_psCarBlk16 : g_psCarBlk8, 0, 0);
                                    Replay(ctx, dc);
                                    ctx->PSSetShaderResources(112, 1, no6);
                                }
                                ctx->RSSetViewports(1, &lv);
                            }
                            // B1: the maps; + the debug's target
                            ID3D11RenderTargetView* t1[4] = { g_lampLT.rtv, g_lampBT.rtv, g_lampMv.rtv, penDbg ? g_penRT.rtv : 0 };
                            OmSet(ctx, penDbg ? 4 : 3, t1, 0);
                            ID3D11ShaderResourceView* cb3[3] = { carsOn ? g_carB[0].srv : 0, carsOn ? g_carB[1].srv : 0, carsOn ? g_carB[2].srv : 0 };
                            ctx->PSSetShaderResources(112, 3, cb3);   // (B1D's car test)
                            oPSSetShader(ctx, penDbg ? g_psLampsB1D : g_psLampsB1, 0, 0);
                            Replay(ctx, dc);
                            // the stencil: 1 where B1 left a ray
                            ID3D11DepthStencilState* sDs = 0; UINT sRef = 0;
                            ctx->OMGetDepthStencilState(&sDs, &sRef);
                            ctx->ClearDepthStencilView(g_rayDsv, D3D11_CLEAR_STENCIL, 1.0f, 0);
                            OmSet(ctx, 0, 0, g_rayDsv);
                            ctx->PSSetShaderResources(111, 1, &g_lampMv.srv);
                            ctx->OMSetDepthStencilState(g_dsMark, 1);
                            oPSSetShader(ctx, g_psLampRayMark, 0, 0);
                            Replay(ctx, dc);
                            // B2: the rays there
                            ID3D11RenderTargetView* t2r[2] = { g_lampLT.rtv, g_lampBT.rtv };
                            OmSet(ctx, 2, t2r, g_rayDsv);
                            ctx->OMSetDepthStencilState(g_dsRay, 1);
                            oPSSetShader(ctx, g_psLampsB2, 0, 0);
                            Replay(ctx, dc);
                            ctx->OMSetDepthStencilState(sDs, sRef);
                            if (sDs) sDs->Release();
                            OmSet(ctx, 2, t2r, 0);
                            ctx->PSSetShaderResources(111, 4, sv4);
                            for (int k = 0; k < 4; ++k) if (sv4[k]) sv4[k]->Release();
                        } else {
                            if (penDbg) {
                                ID3D11RenderTargetView* tb3[3] = { g_lampLT.rtv, g_lampBT.rtv, g_penRT.rtv };
                                OmSet(ctx, 3, tb3, 0);
                            }
                            oPSSetShader(ctx, penDbg ? g_psLampsBD : g_psLampsB, 0, 0);
                            Replay(ctx, dc);
                        }
                        ctx->PSSetShaderResources(105, 6, no6);
                        if (penDbg) {
                            OmSet(ctx, 1, &g_lampLT.rtv, 0);
                            ctx->GenerateMips(g_penRT.srv);
                            ctx->PSSetShaderResources(105, 1, &g_penRT.srv);
                            ID3D11BlendState* sBl = 0; float sBf[4]; UINT sBm;
                            ctx->OMGetBlendState(&sBl, sBf, &sBm);
                            ctx->OMSetBlendState(g_blendAir, 0, 0xffffffff);
                            oPSSetShader(ctx, penMode >= 2 ? g_psLampRayTint : g_psLampPenTint, 0, 0);
                            Replay(ctx, dc);
                            ctx->OMSetBlendState(sBl, sBf, sBm);
                            if (sBl) sBl->Release();
                            ctx->PSSetShaderResources(105, 1, no6);
                            PenRead(ctx);
                            PenCopy(ctx);
                        }
                        ProfMark(ctx, PR_LPB, 1);
                    } else
                    Replay(ctx, dc);
                    ProfMark(ctx, PR_LPASS, 1);
                    if (histOn) g_lsHistFrame = g_frame + 1;
                    { ID3D11ShaderResourceView* nh[2] = {}; ctx->PSSetShaderResources(102, 2, nh); }
                    ProfMark(ctx, PR_LFAR, 0);
                    if (bkPre) ctx->PSSetShaderResources(107, 3, bkSrv);   // (2.2.0-dev.269: PS_LampsB had t107 .. t109)
                    if (g_farN) FarDraw(ctx, g_lampLT.rtv, g_camRec[cur].srv);   // 2.2.0-dev.51: the far lamps, cheap
                    FarGlowDraw(ctx, g_lampLT.rtv, g_camRec[cur].srv);   // 2.2.0-dev.167: the far glow points
                    LampProbeDraw(ctx);   // 2.2.0-dev.167 (LampZones): is the game's lamp there?
                    SeenDraw(ctx);        // 2.2.0-dev.429 (LampSeenCull): does it light anything one sees?
                    ProfMark(ctx, PR_LFAR, 1);
                    if (bkPre) { ID3D11ShaderResourceView* n3[3] = {}; ctx->PSSetShaderResources(107, 3, n3); }
                    g_glowApart = false;
                    if (glowApart && (glowK > 0 || beamK > 0)) {
                        UINT gw = (lw + glowD - 1) / glowD, gh = (lh + glowD - 1) / glowD;   // (dev.114: at a quarter the glow stays a quarter; dev.274: LampGlowQuarter halves it)
                        lcb.P14[0] = glowK; lcb.P15[0] = beamK;
                        lcb.size[0] = (float)gw; lcb.size[1] = (float)gh;
                        if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &lcb, sizeof(lcb)); ctx->Unmap(g_cb, 0); }
                        D3D11_VIEWPORT gv = { 0, 0, (float)gw, (float)gh, 0, 1 };
                        ctx->RSSetViewports(1, &gv);
                        ProfMark(ctx, PR_LGLOW, 0);
                        // 2.2.0-dev.125 (LampGlowEvery): the map lamps' glow every N frames (kept, with its camera), carried
                        // to the view each frame with the headlights' beam added (PS_GlowWarp)
                        int gN = (int)(g_p[490].v + 0.5f);
                        if (gN > 1 && glowK > 0 && g_psGlowWarp && EnsureGlowKeep(gw, gh)) {
                            if (!g_glowKeepFrame || g_frame + 1 - g_glowKeepFrame >= (unsigned)gN) {
                                lcb.P15[0] = 0;
                                if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &lcb, sizeof(lcb)); ctx->Unmap(g_cb, 0); }
                                OmSet(ctx, 1, &g_glowKeep.rtv, 0);
                                oPSSetShader(ctx, g_psLampGlow, 0, 0);
                                Replay(ctx, dc);
                                ctx->CopyResource(g_glowCam.t, g_camRec[cur].t);
                                g_glowKeepFrame = g_frame + 1;
                                lcb.P15[0] = beamK;
                                if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &lcb, sizeof(lcb)); ctx->Unmap(g_cb, 0); }
                            }
                            OmSet(ctx, 1, &g_lampGQ.rtv, 0);
                            ID3D11ShaderResourceView* gk[2] = { g_glowKeep.srv, g_glowCam.srv };
                            ctx->PSSetShaderResources(112, 2, gk);
                            ctx->PSSetShaderResources(28, 1, &g_camRec[cur].srv);
                            oPSSetShader(ctx, g_psGlowWarp, 0, 0);
                            Replay(ctx, dc);
                            ID3D11ShaderResourceView* gk0[2] = {};
                            ctx->PSSetShaderResources(112, 2, gk0);
                        } else {
                            g_glowKeepFrame = 0;
                            OmSet(ctx, 1, &g_lampGQ.rtv, 0);
                            oPSSetShader(ctx, g_psLampGlow, 0, 0);
                            Replay(ctx, dc);
                        }
                        ProfMark(ctx, PR_LGLOW, 1);
                        g_glowApart = true;
                    }
                    ctx->PSSetShaderResources(28, 1, none);
                    if (hl) HlBind(ctx, false);
                    g_lampLFrame = g_frame + 1;
                    ProfMark(ctx, PR_LAMPS, 1);
                }
            }
            // 2.2.0-dev.264 (BakeScan): the surfaces seen, for NewLookBake.exe; by day too (the lamp pass is not drawn then)
            if (g_p[591].v > 0.5f ? g_camFrame[cur] == g_frame + 1 : g_scWasOn) {
                ID3D11ShaderResourceView* s120 = 0;
                ctx->PSGetShaderResources(120, 1, &s120);
                ctx->PSSetShaderResources(28, 1, &g_camRec[cur].srv);
                ctx->PSSetShaderResources(120, 1, g_carMaskSrv && g_carMaskFrame == g_frame + 1 ? &g_carMaskSrv : none);
                SurfScanDraw(ctx);
                ctx->PSSetShaderResources(28, 1, none);
                ctx->PSSetShaderResources(120, 1, &s120);
                if (s120) s120->Release();
            }
            OmSet(ctx, 8, rtvs, dsv);
            ctx->RSSetViewports(nvp, svp);
            ID3D11ShaderResourceView* hs[2] = { aSmooth ? g_hrt[9 + cur].srv : g_hrt[0].srv, bounce ? g_hrt[2 + cur].srv : 0 };
            ctx->PSSetShaderResources(25, 2, hs);
            cb.P5[3] = 1;
        }
        if (!bounce) cb.P6[0] = 0;
        cb.P14[3] = ssOk ? 1.0f : 0.0f;   // our sun shadows' mask bound (t58, t59) (1.98e: was P10[2], the lamps' width below)
        if (imm && g_pfStarted)   // 1.98d: the pass profile: the states that make the sun pass dearer
            g_pf[g_pfIdx].flags |= (ssOk ? 0u : 1u) | (half ? 0u : 2u) | (g_lampUse > 0 && g_tileFrame != g_frame + 1 ? 4u : 0u);
        // 2) full resolution: lighting, shadows (and the air when it cannot be drawn later)
        if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &cb, sizeof(cb)); ctx->Unmap(g_cb, 0); }
        if (fast) {
            OmSet(ctx, 1, &rtv, dsv);   // dual-source blending works on target 0 alone
            ctx->OMSetBlendState(g_blendDual, 0, 0xffffffff);
        }
        ProfMark(ctx, PR_SUN, 0);
        if (g_lampUse > 0 && g_tileFrame == g_frame + 1) {
            bool lt = g_lampLFrame == g_frame + 1;
            ID3D11ShaderResourceView* li[5] = { g_tileRT[0].srv, g_tileRT[1].srv, g_lampUseSrv ? g_lampUseSrv : g_lampSrv, g_lsSrv, lt ? g_lampLT.srv : 0 };
            ctx->PSSetShaderResources(31, 5, li);
            LsBindCache(ctx);
            TileCBind(ctx);
            cb.P10[1] = lt ? 1.0f : 0.0f;
            cb.P10[2] = (float)g_lampLW; cb.P10[3] = (float)g_lampLH;
            cb.P15[3] = lt && g_lampSplit ? 1.0f : 0.0f;
            ID3D11ShaderResourceView* gbt[2] = { lt ? GlowSrv() : 0, lt ? g_lampBT.srv : 0 };
            ctx->PSSetShaderResources(41, 2, gbt);
            if (SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &cb, sizeof(cb)); ctx->Unmap(g_cb, 0); }
        } else cb.P8[0] = 0, g_lampUse = 0;
        if (cb.P8[0] == 0 && SUCCEEDED(ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, &cb, sizeof(cb)); ctx->Unmap(g_cb, 0); }
        // 2.2.0-dev.125: the lamps at full size apart, before the sun pass (into g_lampFull, t111): PS_LampFull (the split's
        // rest + the strongest lamp whole), PS_LampFullAll (the pixels needing every lamp). PS_Sun's lamp code (with its
        // LampShade) made the whole sun shader 81 registers, its lean one without them 48: the sun pass ran few pixels at
        // once. PerfTest 14: in the sun pass, as before
        bool lampFullOk = false;
        if (cb.P8[0] != 0 && cb.P10[1] > 0.5f && g_viewR == 0 && g_p[P_SUN_LEAN].v > 0.5f && (int)(g_p[266].v + 0.5f) != 14 &&
            g_psLampFull && g_psLampFullAll && g_psSunLean[0][0] && EnsureLampFull(g_rtW, g_rtH)) {
            ID3D11RenderTargetView* oR[8] = {}; ID3D11DepthStencilView* oD = 0;
            ctx->OMGetRenderTargets(8, oR, &oD);
            ID3D11BlendState* oB = 0; FLOAT oF[4]; UINT oM;
            ctx->OMGetBlendState(&oB, oF, &oM);
            ProfMark(ctx, PR_LFULL, 0);
            { ID3D11RenderTargetView* fr[2] = { g_lampFull.rtv, g_lampFb.rtv }; OmSet(ctx, 2, fr, 0); }   // (dev.192: + the mark)
            ctx->OMSetBlendState(0, 0, 0xffffffff);
            oPSSetShader(ctx, g_psLampFull, 0, 0);
            Replay(ctx, dc);
            OmSet(ctx, 1, &g_lampFull.rtv, 0);
            ctx->PSSetShaderResources(47, 1, &g_lampFb.srv);
            oPSSetShader(ctx, g_psLampFullAll, 0, 0);
            Replay(ctx, dc);
            { ID3D11ShaderResourceView* n47 = 0; ctx->PSSetShaderResources(47, 1, &n47); }
            ProfMark(ctx, PR_LFULL, 1);
            OmSet(ctx, 8, oR, oD);
            ctx->OMSetBlendState(oB, oF, oM);
            for (int k = 0; k < 8; ++k) if (oR[k]) oR[k]->Release();
            if (oD) oD->Release();
            if (oB) oB->Release();
            ctx->PSSetShaderResources(111, 1, &g_lampFull.srv);
            lampFullOk = true;
        }
        {
            int sv = (fast ? 2 : 0) + (s->writesDepth ? 1 : 0);
            ID3D11PixelShader* sp = g_psSun[sv];
            // 2.1.0 (SunLean): no debug view: the lean variant (no lamp pass this frame: without the lamp code too)
            // (2.2.0-dev.125: [0] reads the full-size lamps: only when they were made just now; else the whole shader)
            if (g_viewR == 0 && g_p[P_SUN_LEAN].v > 0.5f && (cb.P8[0] == 0 || lampFullOk)) {
                ID3D11PixelShader* l = g_psSunLean[cb.P8[0] == 0 ? 1 : 0][sv];
                if (l) sp = l;
            }
            CarRivBind(ctx);   // 2.2.0-dev.283: the rivulets (t103: the lamp pass cleared it)
            oPSSetShader(ctx, sp, 0, 0);
        }
        // 2.2.0-dev.116: only STREET LAMPS on and none lit (by day): the game's picture is left as it is
        bool sunIdle = cb.P8[0] == 0 && g_viewR == 0 && !g_captureReq && SecSunOnlyLamps();
        if (!sunIdle) Replay(ctx, dc);
        ProfMark(ctx, PR_SUN, 1);
        ctx->PSSetShaderResources(25, 6, none);
        if (lampFullOk) ctx->PSSetShaderResources(111, 1, none);
        ctx->OMSetBlendState(0, 0, 0xffffffff);
        if (airLate) {
            D3D11_RENDER_TARGET_VIEW_DESC rv;
            rtv->GetDesc(&rv);
            SaveAir(ctx, dc, cb, in[1], in[3], in[4], in[2], in[6], cmp, rt, rv.Format);
        }
        if (g_captureReq && imm && needCopy) { g_captureReq = 0; Capture(ctx, s, dc, &cb, rtv, dsv); }

        // restore
        if (ssOk) SsUnbind(ctx);
        OmSet(ctx, 8, rtvs, dsv);
        oPSSetShader(ctx, s->ps, 0, 0);
        ctx->PSSetShaderResources(16, 15, savedSrv);
        ctx->PSSetShaderResources(31, 5, savedLampSrv);
        for (int k = 0; k < 5; ++k) if (savedLampSrv[k]) savedLampSrv[k]->Release();
        PsSmp(ctx, 9, 5, savedSmp);
        ctx->PSSetConstantBuffers(5, 1, &savedCb);
        ctx->PSSetConstantBuffers(6, 1, &savedCb6);
        if (savedCb6) savedCb6->Release();
        ctx->OMSetBlendState(savedBlend, savedFactor, savedMask);
        for (int k = 0; k < 15; ++k) if (savedSrv[k]) savedSrv[k]->Release();
        for (int k = 1; k < 9; ++k) if (in[k]) in[k]->Release();
        for (int k = 0; k < 5; ++k) if (savedSmp[k]) savedSmp[k]->Release();
        if (savedCb) savedCb->Release();
        if (savedBlend) savedBlend->Release();
        if (cmp) cmp->Release();
    }
    if (rt) rt->Release();
    if (res) res->Release();
    for (int k = 0; k < 8; ++k) if (rtvs[k]) rtvs[k]->Release();
    if (dsv) dsv->Release();
}

// Does a pixel shader's code discard pixels (alpha-tested cut-outs)? Its SHDR / SHEX chunk walked instruction by
// instruction (opcode in the low 11 bits, length in bits 24..30; custom data: length in the next token).
static bool PsDiscards(const void* code, SIZE_T size)
{
    const unsigned char* b = (const unsigned char*)code;
    if (size < 32 || memcmp(b, "DXBC", 4)) return true;   // unknown: keep it
    unsigned nch = *(const unsigned*)(b + 28);
    for (unsigned c = 0; c < nch && 32 + c * 4 + 4 <= size; ++c) {
        unsigned off = *(const unsigned*)(b + 32 + c * 4);
        if (off + 8 > size) continue;
        if (memcmp(b + off, "SHDR", 4) && memcmp(b + off, "SHEX", 4)) continue;
        unsigned len = *(const unsigned*)(b + off + 4);
        const unsigned* t = (const unsigned*)(b + off + 8);
        unsigned n = len / 4;
        if (off + 8 + len > size || n < 2) return true;
        for (unsigned i = 2; i < n;) {
            unsigned tok = t[i], op = tok & 0x7ff, l = op == 0x35 ? (i + 1 < n ? t[i + 1] : 0) : (tok >> 24) & 0x7f;
            if (op == 0x0d) return true;   // discard
            if (!l) return true;           // not understood: keep it
            i += l;
        }
        return false;
    }
    return true;
}
static ID3D11PixelShader* volatile g_psCut[4096];   // the game's pixel shaders that discard (open addressing)
static bool PsIsCut(ID3D11PixelShader* ps)
{
    unsigned h = ((unsigned)(size_t)ps >> 4) * 2654435761u;
    for (int k = 0; k < 64; ++k) { ID3D11PixelShader* p = g_psCut[(h + k) & 4095]; if (p == ps) return true; if (!p) return false; }
    return true;
}

static void TxNotePs(const void* code, SIZE_T size, ID3D11PixelShader* ps);   // texreplace.inc
static void MatNotePs(const void* code, SIZE_T size, ID3D11PixelShader* ps);  // matpom.inc
static ID3D11PixelShader* MatSubstitute(ID3D11DeviceContext* ctx, ID3D11PixelShader* ps);
static void BldNotePs(const void* code, SIZE_T size, ID3D11PixelShader* ps);  // matheight.inc
static void GrassNotePs(const void* code, SIZE_T size, ID3D11PixelShader* ps);  // grass.inc
static ID3D11PixelShader* BldSubstitute(ID3D11DeviceContext* ctx, ID3D11PixelShader* ps);
static void BrkNotePs(const void* code, SIZE_T size, ID3D11PixelShader* ps);  // matbrick.inc
static ID3D11PixelShader* BrkSubstitute(ID3D11DeviceContext* ctx, ID3D11PixelShader* ps);
#include "hitch.inc"   // 1.81d: where a long frame's time went
static HRESULT STDMETHODCALLTYPE HkCreatePS(ID3D11Device* dev, const void* code, SIZE_T size, ID3D11ClassLinkage* cl, ID3D11PixelShader** out)
{
    HtScope ht(HT_SH, HT_SHDRV, true);
    HRESULT hr;
    HT_CALL(ht, hr = oCreatePS(dev, code, size, cl, out));
    static bool tried;
    if (!tried) { tried = true; if (!LoadCompiler()) Log("no shader compiler: NewLook stays off"); }
    if (SUCCEEDED(hr) && out && *out && code && g_reflect) { ExamineShader(code, size, *out); NameShader(code, size, *out); TxNotePs(code, size, *out); CoronaNote(code, size, *out); SkyReflNote(code, size, *out); }
    if (SUCCEEDED(hr) && out && *out && code) FlareNote(code, size, *out, false);   // the game's sun flare (sunshadow.inc)
    if (SUCCEEDED(hr) && out && *out && code) { MatNotePs(code, size, *out); BldNotePs(code, size, *out); BrkNotePs(code, size, *out); GrassNotePs(code, size, *out); }
    if (SUCCEEDED(hr) && out && *out && code && PsDiscards(code, size)) {
        unsigned h = ((unsigned)(size_t)*out >> 4) * 2654435761u;
        for (int k = 0; k < 64; ++k) if (!InterlockedCompareExchangePointer((PVOID volatile*)&g_psCut[(h + k) & 4095], *out, 0)) break;
    }
    return hr;
}

static void STDMETHODCALLTYPE HkPSSetShader(ID3D11DeviceContext* ctx, ID3D11PixelShader* ps, ID3D11ClassInstance* const* ci, UINT n)
{
    HtScope ht(HT_PSSET, -1, false);
    SunInfo* s = FindSun(ps);
    if (ps && g_enabled && g_airWorks && g_air.frame == g_frame && g_airDoneFrame != g_frame && Immediate(ctx)) {
        for (int k = 0; k < 16 && g_postPS[k]; ++k)
            if (g_postPS[k] == ps) { EnterCriticalSection(&g_passLock); AirPass(ctx); LeaveCriticalSection(&g_passLock); break; }
    }
    *CurSlot(ctx) = s;
    if (Immediate(ctx)) g_lastPS = ps;
    InterlockedIncrement(&g_psCalls);
    if (s) InterlockedIncrement(ctx->GetType() == D3D11_DEVICE_CONTEXT_IMMEDIATE ? &g_sunBindsImm : &g_sunBindsDef);
    if (s && g_frame > 300) g_tracing = 1;
    if (g_tracing) Trace(s ? "PSSetShader SUN" : "PSSetShader", ctx, ps);
    ID3D11PixelShader* use = BrkSubstitute(ctx, BldSubstitute(ctx, MatSubstitute(ctx, ps)));   // game material shaders with parallax (matpom.inc, matheight.inc, matbrick.inc)
    ID3D11PixelShader* hs = g_lightPSN ? HlSubstitute(ctx, use) : use;   // the headlights: ours with a soft shadow
    ID3D11PixelShader* fin = SkySubstitute(ctx, hs);
    if (Immediate(ctx)) { g_skyOursBound = fin != hs; g_psFin = fin; }   // (1.98g: counted)
    oPSSetShader(ctx, fin, ci, n);
}

// 1.65: asked ~15 times a game draw: the game's immediate context known by its pointer (HookDevice), others asked
static ID3D11DeviceContext* volatile g_immCtx2;   // (1.96: another found to be immediate: a wrapper's)
static ID3D11DeviceContext* volatile g_defCtxLast;   // the last deferred one asked about
static bool Immediate(ID3D11DeviceContext* ctx)
{
    if (ctx == g_immCtx || ctx == g_immCtx2) return true;
    if (ctx == g_defCtxLast) return false;
    bool imm = ctx->GetType() == D3D11_DEVICE_CONTEXT_IMMEDIATE;   // (the device's immediate one lives as long as it)
    if (imm) g_immCtx2 = ctx; else g_defCtxLast = ctx;
    return imm;
}

// 1.65: per game draw (immediate context), the questions several parts ask about it answered once: its vertex shader's
// info, its depth target (and that one's texture). Not held: bound for the whole draw; our passes put them back.
static unsigned g_drawSeq;              // the immediate context's draw now going on (0: none)
// 2.2.0-dev.153: a number for what the immediate context has bound as targets: new at every OMSetRenderTargets (the
// game's and ours), ClearState, ExecuteCommandList and Present. DrawDsv / MainTarget / the grass's checks ask
// Direct3D once per number, not once a draw (dev.152's log: SsBeforeGameDraw 0.6 - 0.8 ms with the shadows off: its
// "is this the sun shadow map?" for each of ~10000 draws)
static volatile LONG g_drawGen;
// 2.2.0-dev.152: what each of our per-draw hooks costs (the "cpu:" line: our code round the game's draws 7.5 ms of a
// 17 ms frame, ~4 ms of it not timed apart): every 16th draw of the immediate context each hook is timed (x 16 in the
// log, "draw hooks:" every 10 s, the dearest first)
static bool g_hkOn;
static unsigned long long g_hkT[96];
static unsigned g_hkCalls;
#define HKT(i, ...) do { if (g_hkOn) { unsigned long long hk0_ = __rdtsc(); __VA_ARGS__; g_hkT[i] += __rdtsc() - hk0_; } else { __VA_ARGS__; } } while (0)
static DWORD g_drawTid; static unsigned g_drawTidF;   // 2.2.0-dev.436: the thread drawing (the first immediate draw of a frame; cpuprof.inc)
struct DrawScope {                      // in the draw hooks: a new number for the draw, the outer one back after it
    unsigned prev; bool on, hkPrev;
    DrawScope(ID3D11DeviceContext* ctx) : prev(g_drawSeq), on(ctx == g_immCtx), hkPrev(g_hkOn)
    { if (on) { g_drawSeq = (unsigned)InterlockedIncrement(&g_drawGen); g_hkOn = (g_drawSeq & 15) == 0; if (g_hkOn) ++g_hkCalls; if (g_drawTidF != g_frame) { g_drawTidF = g_frame; g_drawTid = GetCurrentThreadId(); } } }
    ~DrawScope() { if (on) { g_drawSeq = prev; g_hkOn = hkPrev; } }
};
static unsigned g_dvSeq, g_ddSeq;
static struct VsInfo* g_dvInfo;
static ID3D11DepthStencilView* g_ddDsv;
static ID3D11Resource* g_ddRes;
static VsInfo* VsFind(ID3D11VertexShader* vs, bool add);
static ID3D11VertexShader* g_dvVs;
static VsInfo* DrawVs(ID3D11DeviceContext* ctx)
{
    if (ctx == g_immCtx && g_drawSeq && g_dvSeq == g_drawSeq) return g_dvInfo;
    ID3D11VertexShader* vs = 0;
    if (ctx == g_immCtx && g_vsKnown && !g_vsTrackOff && (++g_vsCheckN & 255)) vs = g_curVs;   // (2.2.0-dev.437)
    else {
        ctx->VSGetShader(&vs, 0, 0);
        if (vs) vs->Release();   // (a name only)
        if (ctx == g_immCtx && g_vsKnown && !g_vsTrackOff && vs != g_curVs) {
            g_curVs = vs;
            if (++g_vsBad >= 4) { g_vsTrackOff = true; Log("vertex shader tracking: differs from Direct3D's %u times: off (asked every draw)", g_vsBad); }
        }
    }
    VsInfo* e = VsFind(vs, false);
    if (ctx == g_immCtx && g_drawSeq) { g_dvSeq = g_drawSeq; g_dvInfo = e; g_dvVs = vs; }
    return e;
}
// (2.2.0-dev.153: the bound vertex shader itself, asked once a draw with DrawVs: not held)
static ID3D11VertexShader* DrawVsPtr(ID3D11DeviceContext* ctx)
{
    if (ctx == g_immCtx && g_drawSeq) { DrawVs(ctx); return g_dvVs; }
    ID3D11VertexShader* vs = 0;
    ctx->VSGetShader(&vs, 0, 0);
    if (vs) vs->Release();
    return vs;
}
// the bound depth target's texture (and the view): not held
static ID3D11Resource* DrawDsv(ID3D11DeviceContext* ctx, ID3D11DepthStencilView** view)
{
    if (!(ctx == g_immCtx && g_ddSeq == g_rtGen)) {   // (2.2.0-dev.153: by the targets' number, not the draw's)
        ID3D11DepthStencilView* dsv = 0;
        ctx->OMGetRenderTargets(0, 0, &dsv);
        ID3D11Resource* res = 0;
        if (dsv) { dsv->GetResource(&res); if (res) res->Release(); dsv->Release(); }
        if (ctx != g_immCtx) { if (view) *view = dsv; return res; }
        g_ddSeq = g_rtGen; g_ddDsv = dsv; g_ddRes = res;
    }
    if (view) *view = g_ddDsv;
    return g_ddRes;
}

static void Replay(ID3D11DeviceContext* ctx, const DrawCall& d)
{
    switch (d.kind) {
    case DK_DRAW: oDraw(ctx, d.a, d.b); break;
    case DK_INDEXED: oDrawIndexed(ctx, d.a, d.b, d.base); break;
    case DK_INSTANCED: oDrawInstanced(ctx, d.a, d.b, d.c, d.e); break;
    case DK_INDEXED_INSTANCED: oDrawIndexedInstanced(ctx, d.a, d.b, d.c, d.base, d.e); break;
    }
}

// ---- 1.99: the split view (view 1): the left half the game's own picture. Since 1.98 more of ours went into the game's
// own draws (its sky, its constants under a deck, the exposure, the far mountains, the grass, the paint) and showed on
// the left too (the user: "the original is not quite the original"). A draw into the main view (the game's picture or
// the G-buffer, by its viewport) drawn with a scissor: ours on the right half, the game's on the left (SplitGameDraw)
struct SplitSave { ID3D11RasterizerState* rs; D3D11_RECT r[16]; UINT nr; bool on; };
static ID3D11RasterizerState* SplitRs(ID3D11RasterizerState* rs)
{
    static ID3D11RasterizerState *from[64], *to[64], *spare;
    static int n;
    for (int k = 0; k < n; ++k) if (from[k] == rs) return to[k];
    D3D11_RASTERIZER_DESC d = { D3D11_FILL_SOLID, D3D11_CULL_BACK, FALSE, 0, 0.0f, 0.0f, TRUE, FALSE, FALSE, FALSE };
    if (rs) rs->GetDesc(&d);
    d.ScissorEnable = TRUE;
    ID3D11RasterizerState* s = 0;
    if (FAILED(g_dev->CreateRasterizerState(&d, &s))) return 0;
    if (n < 64) { from[n] = rs; to[n] = s; if (rs) rs->AddRef(); ++n; }   // (the game's kept alive: its pointer not reused)
    else { if (spare) spare->Release(); spare = s; }
    return s;
}
static bool SplitBegin(ID3D11DeviceContext* ctx, SplitSave& s, bool left)
{
    s.on = false;
    if (g_viewR != 1 || !g_enabled || !Immediate(ctx)) return false;
    D3D11_VIEWPORT vp;
    UINT nv = 1;
    ctx->RSGetViewports(&nv, &vp);
    bool rt = g_rtW && fabsf(vp.Width - g_rtW) < 2.5f && fabsf(vp.Height - g_rtH) < 2.5f;
    bool bb = g_bbW && fabsf(vp.Width - g_bbW) < 2.5f && fabsf(vp.Height - g_bbH) < 2.5f;
    if (!nv || !(rt || bb)) return false;   // (a reflection's view, a shadow map, a smaller pass: as it is)
    s.rs = 0;
    ctx->RSGetState(&s.rs);
    ID3D11RasterizerState* c = SplitRs(s.rs);
    if (!c) { if (s.rs) s.rs->Release(); return false; }
    s.nr = 16;
    ctx->RSGetScissorRects(&s.nr, s.r);
    LONG x0 = (LONG)vp.TopLeftX, x1 = (LONG)(vp.TopLeftX + vp.Width), mid = (LONG)(vp.TopLeftX + vp.Width * 0.5f);
    D3D11_RECT r = { left ? x0 : mid, (LONG)vp.TopLeftY, left ? mid : x1, (LONG)(vp.TopLeftY + vp.Height) };
    D3D11_RASTERIZER_DESC d;
    if (s.rs) {   // (its own scissor: within it)
        s.rs->GetDesc(&d);
        if (d.ScissorEnable && s.nr) {
            r.left = r.left > s.r[0].left ? r.left : s.r[0].left; r.right = r.right < s.r[0].right ? r.right : s.r[0].right;
            r.top = r.top > s.r[0].top ? r.top : s.r[0].top; r.bottom = r.bottom < s.r[0].bottom ? r.bottom : s.r[0].bottom;
            if (r.right < r.left) r.right = r.left;
            if (r.bottom < r.top) r.bottom = r.top;
        }
    }
    ctx->RSSetState(c);
    ctx->RSSetScissorRects(1, &r);
    s.on = true;
    return true;
}
static void SplitEnd(ID3D11DeviceContext* ctx, SplitSave& s)
{
    if (!s.on) return;
    ctx->RSSetState(s.rs);
    if (s.rs) s.rs->Release();
    ctx->RSSetScissorRects(s.nr, s.nr ? s.r : 0);
    s.on = false;
}
// ours drawn into the game's picture or G-buffer: on the right half only in the split view
static void ReplaySplit(ID3D11DeviceContext* ctx, const DrawCall& d)
{
    SplitSave s;
    SplitBegin(ctx, s, false);
    Replay(ctx, d);
    SplitEnd(ctx, s);
}

static volatile LONG g_frameTrace;      // 1 = log every draw of the next frame (set by Shift+U)
static const unsigned char* VsSumOf(void* vs);   // shadowrecon.inc
static void TraceDraw(ID3D11DeviceContext* ctx, const DrawCall& d)
{
    static int lines;
    static ID3D11PixelShader* lastPs;
    static UINT lastW;
    if (lines > 2500) return;
    ID3D11RenderTargetView* rtv = 0;
    ctx->OMGetRenderTargets(1, &rtv, 0);
    UINT w = 0, h = 0;
    int fmt = 0;
    if (rtv) {
        ID3D11Resource* r = 0;
        rtv->GetResource(&r);
        ID3D11Texture2D* t = 0;
        if (r) { r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t); r->Release(); }
        if (t) { D3D11_TEXTURE2D_DESC td; t->GetDesc(&td); w = td.Width; h = td.Height; fmt = td.Format; t->Release(); }
        rtv->Release();
    }
    if (!w || (g_lastPS == lastPs && w == lastW)) return;   // depth-only (shadow maps) and repeats
    lastPs = g_lastPS; lastW = w;
    ++lines;
    ID3D11VertexShader* vs = 0;   // (1.36: and the VS: the first bytes of its checksum, as the dumps' DXBC)
    ctx->VSGetShader(&vs, 0, 0);
    const unsigned char* sum = VsSumOf(vs);
    if (vs) vs->Release();
    int bl = 0, dw = 0;   // (1.47: blending on (src / dest), depth written)
    {
        ID3D11BlendState* bs = 0; float bf[4]; UINT bm;
        ctx->OMGetBlendState(&bs, bf, &bm);
        if (bs) { D3D11_BLEND_DESC bd; bs->GetDesc(&bd); bs->Release(); if (bd.RenderTarget[0].BlendEnable) bl = bd.RenderTarget[0].SrcBlend * 100 + bd.RenderTarget[0].DestBlend; }
        ID3D11DepthStencilState* ds = 0; UINT ref;
        ctx->OMGetDepthStencilState(&ds, &ref);
        dw = 1;
        if (ds) { D3D11_DEPTH_STENCIL_DESC dd; ds->GetDesc(&dd); ds->Release(); dw = dd.DepthEnable && dd.DepthWriteMask == D3D11_DEPTH_WRITE_MASK_ALL; }
    }
    Log("frame: draw k%d n%u rt %ux%u f%d ps %p %s | vs %02x%02x%02x%02x | blend %d dw %d%s", (int)d.kind, d.a, w, h, fmt, g_lastPS, PsNameOf(g_lastPS),
        sum ? sum[0] : 0, sum ? sum[1] : 0, sum ? sum[2] : 0, sum ? sum[3] : 0, bl, dw, g_earlyFrame == g_frame + 1 ? " (after the reflections' copy)" : "");
}

// Is the bound render target the main view (not a reflection or another small target)?
static unsigned g_mtSeq;
static bool g_mtVal;
static bool MainTargetAsk(ID3D11DeviceContext* ctx);
// (2.2.0-dev.152: asked once a draw, as DrawVs / DrawDsv: up to 14 hooks asked, 4 calls into Direct3D each)
static bool MainTarget(ID3D11DeviceContext* ctx)
{
    if (ctx == g_immCtx) {   // (2.2.0-dev.153: by the targets' number)
        if (g_mtSeq != g_rtGen) { g_mtVal = MainTargetAsk(ctx); g_mtSeq = g_rtGen; }
        return g_mtVal;
    }
    return MainTargetAsk(ctx);
}
static bool MainTargetAsk(ID3D11DeviceContext* ctx)
{
    ID3D11RenderTargetView* v = 0;
    ctx->OMGetRenderTargets(1, &v, 0);
    if (!v) return false;
    ID3D11Resource* r = 0;
    v->GetResource(&r);
    v->Release();
    ID3D11Texture2D* t = 0;
    if (r) { r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t); r->Release(); }
    bool main = false;
    // 2.2.0-dev.17: and of the screen's shape (as the sun pass, 1.98a): an AMD player's game drew its G-buffer into a
    // 4096x4096 view too, every frame: the paint mask and the leaves' mask were made anew twice a frame (left uncleared:
    // garbage in the reflections on the paint) and the season pass could run in that view instead of the screen's
    if (t) {
        D3D11_TEXTURE2D_DESC d; t->GetDesc(&d);
        bool odd = g_bbW && g_bbH && fabsf((float)d.Width * MainH() - (float)d.Height * MainW()) > 0.02f * (float)d.Height * MainW();
        main = !(g_bbW && d.Width + 8 < MainW()) && !odd;
        t->Release();
    }
    return main;
}

#include "objtools.inc"
#include "proplink.inc"
#include "autolamps.inc"
#include "shadowrecon.inc"
#include "skyrecon.inc"
#include "lampshadow.inc"
// 2.2.0-dev.264: the map lamps for NewLookBake.exe (the lamps' light baked into the map from their shadow maps on disk,
// NewLook_lampshadows): each as the shaders get it (colour x power, light radius, cone, shape, on), its shadow files' name
// (LscName's hash of its place) and its maps' near plane. Written with every save of the lamp map or its groups
// (2.2.0-dev.267: apart: bake.inc checks the baked lamps against what they are now with it)
static void BakeLampParams(const MapLamp& M, float* col, float& R, float* d, float& hw, float& hh, int& on, unsigned& h)
{
    const Preset* G = M.group >= 0 && M.group < g_presetCount ? &g_presets[M.group] : 0;
    LampColour(M, col);
    R = LampRad(M); (void)G;   // (2.2.0-dev.447: its own too)
    d[0] = d[1] = d[2] = d[3] = 0; hw = hh = 0;
    if (M.cone > 0 || M.width > 0 || M.height > 0) {
        float y = M.aimYaw * 0.0174533f, pt = (M.aimPitch < -89.9f ? -89.9f : M.aimPitch > 89.9f ? 89.9f : M.aimPitch) * 0.0174533f;
        d[0] = sinf(y) * cosf(pt); d[1] = sinf(pt); d[2] = cosf(y) * cosf(pt);
        d[3] = M.cone > 0 ? cosf((M.cone < 89 ? M.cone : 89) * 0.0174533f) : 0.0f;
        hw = M.width * 0.5f; hh = M.height * 0.5f;
    }
    on = G && G->on < 0.5f ? 0 : (M.always || (G && G->on > 1.5f)) ? 2 : 1;
    if (M.cone > 0 && M.spill > 0) on = 0;
    if (M.blink) on = 0;   // 2.2.0-dev.450: a blinking lamp: not baked, always live   // 2.2.0-dev.413: a spot with light outside its cone: not baked (NewLookBake.exe knows only the cone), always live
    h = 2166136261u;   // (LscName's)
    for (int j = 0; j < 3; ++j) { int v = (int)floorf(M.p[j] * 20 + 0.5f); for (int b = 0; b < 4; ++b) { h ^= (v >> (b * 8)) & 255; h *= 16777619u; } }
}
// 2.2.0-dev.489: a lamp's line for NewLookBake.exe, worked out on the drawing thread (the groups, the settings), written
// by whichever thread writes the file
struct BkRow { float p[3], col[3], R, d[4], hw, hh, nr; int on, group; unsigned h; };
static void BakeRowOf(int i, BkRow& r)
{
    const MapLamp& M = g_map[i];
    BakeLampParams(M, r.col, r.R, r.d, r.hw, r.hh, r.on, r.h);
    memcpy(r.p, M.p, 12); r.group = M.group; r.nr = LsNearFor(i);
}
static void BakeWriteFile(const char* path, const BkRow* rows, int n)
{
    FILE* f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "# NewLook %s: the map lamps for NewLookBake.exe (written with the lamp map). v1\n"
               "# index  x y z  r g b (colour x power)  light radius (m)  aim x y z  cone cosine (0 all round)  half width  half height (m)\n"
               "# on (0 group off, 1 at night, 2 always)  group  shadow file (NewLook_lampshadows\\<it>_<face>.lsm)  shadow near (m)\n", NL_VERSION);
    for (int i = 0; i < n; ++i) {
        const BkRow& r = rows[i];
        fprintf(f, "%d %.4f %.4f %.4f %.5f %.5f %.5f %.2f %.5f %.5f %.5f %.5f %.3f %.3f %d %d %08x %.3f\n", i, r.p[0], r.p[1], r.p[2],
                r.col[0], r.col[1], r.col[2], r.R, r.d[0], r.d[1], r.d[2], r.d[3], r.hw, r.hh, r.on, r.group, r.h, r.nr);
    }
    fclose(f);
}
static void BakeExport()
{
    if (!g_dir[0] || !g_mapCount) return;
    char path[MAX_PATH];
    sprintf(path, "%sNewLook_bake_lamps.txt", g_dir);
    BkRow* rows = (BkRow*)malloc(sizeof(BkRow) * g_mapCount);
    if (!rows) return;
    for (int i = 0; i < g_mapCount; ++i) BakeRowOf(i, rows[i]);
    BakeWriteFile(path, rows, g_mapCount);
    free(rows);
}
// 2.2.0-dev.489 (the user: the free camera jerks, the game "pauses"): the lamp map (11k lamps, 1.3 MB) and the bake's
// lamp list were written on the drawing thread with every periodic save: ~150 ms a frame, every 10 s (the stats' tick)
// and every 3 s with lamps by sample open. Now the periodic saves copy the lamps (and work out the bake rows) there and
// a thread writes both files; a direct save (keys, menus, leaving) waits for it and writes as before
struct MapSaveJob { MapLamp* lamps; BkRow* rows; int n; char path[MAX_PATH], bpath[MAX_PATH]; };
static HANDLE g_mapSaveTh;
static DWORD WINAPI MapSaveThread(void* a)
{
    MapSaveJob* J = (MapSaveJob*)a;
    DWORD t0 = GetTickCount();
    // (a .tmp put in place when whole: the game closed mid-write leaves the old file, not half a map)
    char tp[MAX_PATH + 8];
    sprintf(tp, "%s.tmp", J->path);
    bool ok = MapWriteFile(tp, J->lamps, J->n) && MoveFileExA(tp, J->path, MOVEFILE_REPLACE_EXISTING);
    if (ok && J->rows) { sprintf(tp, "%s.tmp", J->bpath); BakeWriteFile(tp, J->rows, J->n); MoveFileExA(tp, J->bpath, MOVEFILE_REPLACE_EXISTING); }
    if (ok) Log("lamp map: %d lamps saved (in the background, %lu ms)", J->n, GetTickCount() - t0);
    free(J->lamps); free(J->rows); free(J);
    return 0;
}
static void MapSaveWait()
{
    if (!g_mapSaveTh) return;
    WaitForSingleObject(g_mapSaveTh, INFINITE);
    CloseHandle(g_mapSaveTh); g_mapSaveTh = 0;
}
static void MapSaveAsync()
{
    if (g_mapSaveTh) {
        if (WaitForSingleObject(g_mapSaveTh, 0) != WAIT_OBJECT_0) return;   // (still writing: the next tick; still dirty)
        CloseHandle(g_mapSaveTh); g_mapSaveTh = 0;
    }
    LampRadMaxCalc();
    MapSaveJob* J = (MapSaveJob*)calloc(1, sizeof(MapSaveJob));
    if (!J) { MapSave(); return; }
    J->n = g_mapCount;
    J->lamps = (MapLamp*)malloc(sizeof(MapLamp) * (g_mapCount + 1));
    if (g_dir[0] && g_mapCount) { J->rows = (BkRow*)malloc(sizeof(BkRow) * g_mapCount); sprintf(J->bpath, "%sNewLook_bake_lamps.txt", g_dir); }
    if (!J->lamps || (g_dir[0] && g_mapCount && !J->rows)) { free(J->lamps); free(J->rows); free(J); MapSave(); return; }
    memcpy(J->lamps, g_map, sizeof(MapLamp) * g_mapCount);
    if (J->rows) for (int i = 0; i < g_mapCount; ++i) BakeRowOf(i, J->rows[i]);
    strcpy(J->path, g_mapPath);
    g_mapDirty = false;
    g_mapSaveTh = CreateThread(0, 0, MapSaveThread, J, 0, 0);
    if (!g_mapSaveTh) { MapSaveThread(J); }
}
#include "bake.inc"   // 2.2.0-dev.267 (LampBaked): the baked lamp light read back
#include "grade.inc"
#include "huetone.inc"   // 2.2.0-dev.391: the tone map keeps the colour (HueTone)
#include "headlight.inc"
#include "carlights.inc"
#include "sky.inc"
#include "rain.inc"
#include "thunder.inc"   // 2.2.0-dev.351 (lightning.inc queues it)
#include "rainsound.inc"   // 2.2.0-dev.353 (WeatherTick)
#include "lightning.inc" // 2.2.0-dev.346 (WeatherTick calls it)
#include "weather.inc"   // 1.82
#include "rainfall.inc"  // 1.83
#include "trail.inc"     // dev.37: tail-light trails
#include "carrain.inc"
#include "maplink.inc"   // 2.2.0-dev.144: the lamp map page's link
#include "gamewet.inc"
#include "gametime.inc"   // 1.96b: the game's time of day (1.96d: our clock is it; the quick bench sets it)
#include "sunshadow.inc"
static unsigned g_glSkipped, g_aiPrDraws;   // (2.2.0-dev.31: GameLightSkip, below; dev.32 skyrefl.inc)
#include "skyrefl.inc"   // 1.94: the game's own reflections in our sky's colour
#include "texreplace.inc"
#include "dbgskip.inc"   // 2.2.0-dev.33: skip one shader's draws (a debug tool)
#include "wind.inc"   // 1.87 (preparation)
#include "matpom.inc"
#include "matheight.inc"
#include "matbrick.inc"   // 2.2.0-dev.500: brick paving parallax + close-up grain
#include "grass.inc"   // 1.97: grass on the lawns
#include "ground.inc"  // 2.2.0-dev.279: the ground's heights from above (PuddleLowGround)
#include "autoexpo.inc"   // 1.98c: our own eye adaptation
#include "water.inc"      // 1.98c: our reflections on the river; the far mountains by our sun
#include "season.inc"     // 2.1.0: autumn
#include "snowmesh.inc"   // 2.2.0-dev.376: real snow on the ground (a mesh)
#include "foliage.inc"    // 2.2.0-dev.212: matte foliage (the modern lighting made it glossy)
#include "smoke.inc"      // dev.54: tyre smoke (dev.56: after the sun's shadows, season.inc)
#include "plate.inc"      // dev.58: the nitro plate
#include "trafficviz.inc" // dev.58l: the traffic's paths
static void PhotoPass(ID3D11DeviceContext* ctx);   // 2.2.0 (photo.inc, after the menu)
static bool PhotoHudSkip(ID3D11DeviceContext* ctx);
// 2.2.0-dev.31: the game's own point lights (deferred_lightPositions / Colours, batches of 4: LightKindOf 1) skipped
// while BakedLamps < 0.5 (dev.30: the lamp pools on the roads stayed with every lightmap dimmed and ours off)
// 2.2.0-dev.47: one of the game's lamps drawn (its light volume: the VS's gObjectCB, slot 1: deferred_lightPosition at
// 16 of 96 bytes, at 32 of 112 with a direction; its world matrix after it): the map lamp within 4 m marked seen
static bool WeRead(const float* f, unsigned char* lay, float X[3][3], float T[3]);   // worldedit.inc
static void GlNote(ID3D11DeviceContext* ctx, int type)
{
    if (g_glFrame != g_frame) {
        g_glFrame = g_frame; g_glDrawsLast = g_glDraws; g_glDraws = 0;
        g_glNoDataLast = g_glNoDataNow; g_glNoDataNow = 0;
        for (int j = 0; j < 3; ++j) g_glCorr[j] = g_glAccN >= 3 ? g_glAcc[j] / g_glAccN : g_glCorr[j] * 0.5f;
        float cl = sqrtf(g_glCorr[0] * g_glCorr[0] + g_glCorr[1] * g_glCorr[1] + g_glCorr[2] * g_glCorr[2]);
        if (cl > 12) for (int j = 0; j < 3; ++j) g_glCorr[j] *= 12 / cl;
        g_glAcc[0] = g_glAcc[1] = g_glAcc[2] = 0; g_glAccN = 0;
    }
    ++g_glDraws;
    if (!g_mapCount || !g_camKnown || g_p[456].v < 0.5f) return;
    ID3D11Buffer* b = 0;
    ctx->VSGetConstantBuffers(1, 1, &b);
    if (!b) return;
    const unsigned char* data = 0;
    UINT size = 0;
    int got = WeCbNow(b, &data, &size, 0);
    b->Release();
    if (got != 1 || (size != 96 && size != 112)) { ++g_glNoData; ++g_glNoDataNow; return; }
    const float* lp = (const float*)(data + (size == 96 ? 16 : 32));
    float c[4][3], X[3][3];
    unsigned char lay;
    for (int j = 0; j < 3; ++j) { c[0][j] = lp[j]; c[1][j] = lp[j] + g_cam[3][j] + g_glCorr[j]; c[3][j] = lp[j] + g_cam[3][j]; }
    bool wok = WeRead((const float*)(data + (size == 96 ? 32 : 48)), &lay, X, c[2]);
    static const int order[4] = { 1, 3, 0, 2 };
    for (int mi = 0; mi < 4; ++mi) {
        int m = order[mi];
        if (m == 2 && !wok) continue;
        int i = MapNearestGrid(c[m], 3.0f);   // (2.2.0-dev.51: 3 m)
        if (i < 0 || i >= g_mapCount) continue;
        ++g_glVotes[m == 3 ? 1 : m];
        g_map[i].glType = (unsigned char)type;
        if (m == 1 || m == 3) { for (int j = 0; j < 3; ++j) g_glAcc[j] += g_map[i].p[j] - (lp[j] + g_cam[3][j]); ++g_glAccN; }
        MapLamp& L = g_map[i];
        L.glSeen = g_frame;
        if (L.glHits < 1000000) ++L.glHits;
        float d = sqrtf(Dist2(L.p, g_cam[3]));
        if (d > L.glFar) L.glFar = d;   // (2.2.0-dev.53)
        if (L.glNear <= 0 || d < L.glNear) L.glNear = d;   // (2.2.0-dev.141)
        if (d > g_glFar && d < 150) g_glFar = d;
        // 2.2.0-dev.55: a post with two lamps (or more): the game's one light matched one of them, now this, now that,
        // the other going out for a few frames (the double lamps blinked): all on the same post count as seen
        // (2.2.0-dev.338: from the post grid: only the cells within 0.1 m of the post, each bucket once; was every map lamp)
        unsigned seenC[8]; int seenN = 0;
        int x0 = (int)floorf((L.obj[0] - 0.1f) * 0.25f), x1 = (int)floorf((L.obj[0] + 0.1f) * 0.25f);
        int y0 = (int)floorf((L.obj[1] - 0.1f) * 0.25f), y1 = (int)floorf((L.obj[1] + 0.1f) * 0.25f);
        int z0 = (int)floorf((L.obj[2] - 0.1f) * 0.25f), z1 = (int)floorf((L.obj[2] + 0.1f) * 0.25f);
        if (L.hasObj && g_mapGridN >= 0)
            for (int cx = x0; cx <= x1; ++cx) for (int cy = y0; cy <= y1; ++cy) for (int cz = z0; cz <= z1; ++cz) {
            unsigned cell = MapCell(cx, cy, cz);
            bool dup = false;
            for (int q = 0; q < seenN; ++q) dup = dup || seenC[q] == cell;
            if (dup) continue;
            seenC[seenN++] = cell;
            for (int k = g_postGridHead[cell], guard = 0; k >= 0 && k < g_mapGridN && guard < 4096; k = g_postGridNext[k], ++guard) {
                if (k >= g_mapCount) continue;
                MapLamp& S = g_map[k];
                if (k == i || !S.hasObj || Dist2(S.obj, L.obj) > 0.01f) continue;
                S.glSeen = g_frame;
                if (S.glHits < 1000000) ++S.glHits;
                S.glType = (unsigned char)type;
                float d2 = sqrtf(Dist2(S.p, g_cam[3]));
                if (d2 > S.glFar) S.glFar = d2;
                if (S.glNear <= 0 || d2 < S.glNear) S.glNear = d2;
            }
            }
        break;
    }
}
// 2.2.0-dev.55: what turns on flying past a lamp: a pixel shader drawn additively (a light) again after 2 s not drawn
// (or for the first time) is logged with what we know of it ("light back:" lines, 600 at most)
struct PsBack { ID3D11PixelShader* ps; unsigned last; };
static PsBack g_psBack[2048];
static unsigned g_psBackLogged;
static void PsBackNote(ID3D11DeviceContext* ctx)
{
    ID3D11PixelShader* ps = g_lastPS;
    if (!ps || g_psBackLogged >= 600) return;
    {   // (2.2.0-dev.153: noted once a frame per run of the same shader)
        static ID3D11PixelShader* lastPs; static unsigned lastFrame;
        if (ps == lastPs && lastFrame == g_frame) return;
        lastPs = ps; lastFrame = g_frame;
    }
    unsigned h = (unsigned)(((size_t)ps >> 4) * 2654435761u) & 2047;
    for (int pr = 0; pr < 16; ++pr) {
        PsBack& e = g_psBack[(h + pr) & 2047];
        if (e.ps == ps) {
            bool back = g_frame - e.last > 120;
            e.last = g_frame;
            if (!back) return;
            break;
        }
        if (!e.ps) { e.ps = ps; e.last = g_frame; break; }
        if (pr == 15) return;
    }
    if (g_frame < 1800) return;   // (loading)
    ID3D11BlendState* bs = 0; float bf[4]; UINT mask = 0;
    ctx->OMGetBlendState(&bs, bf, &mask);
    D3D11_BLEND_DESC bd = {};
    if (bs) { bs->GetDesc(&bd); bs->Release(); }
    bool add = bd.RenderTarget[0].BlendEnable && bd.RenderTarget[0].DestBlend == D3D11_BLEND_ONE;
    int gl = g_gameLampN ? GameLampOf(ps) : 0, lk = LightKindOf(ps), ol = ObjLightOf(ps);
    if (!add && !gl && !lk && !ol) return;
    ++g_psBackLogged;
    Log("light back: ps %p %s | additive %d, game lamp %d, light kind %d, object light %d, cam %.0f %.0f %.0f", ps, PsNameOf(ps), (int)add, gl, lk, ol,
        g_cam[3][0], g_cam[3][1], g_cam[3][2]);
}
// 2.2.0-dev.60: GameNearLights 2: a near-light draw's constants copied with the colour of each of its lights that is at a
// map lamp (within 4 m; its position tried as world and as camera-relative) put to 0 (all of them out, no colour known:
// the draw skipped); the counts logged
static ID3D11Buffer* g_nlBuf; static UINT g_nlBufSize;
static ID3D11Buffer* g_nlSaved; static int g_nlSlot = -1;
static unsigned g_nlStat[6], g_nlLog;
static bool NlSwap(ID3D11DeviceContext* ctx, ID3D11PixelShader* ps)
{
    if (g_frame - g_nlLog > 900) {
        g_nlLog = g_frame;
        Log("the game's near lights (GameNearLights 2): draws %u, lights at our lamps: by world place %u, camera-relative %u; draws skipped %u, no constants %u, layout unknown %u",
            g_nlStat[0], g_nlStat[1], g_nlStat[2], g_nlStat[3], g_nlStat[4], g_nlStat[5]);
        memset(g_nlStat, 0, sizeof(g_nlStat));
    }
    int idx = -1;
    LONG n = g_nlN;
    for (LONG i = 0; i < n && i < 128; ++i) if (g_nl[i].ps == ps) { idx = i; break; }
    if (idx < 0) { ++g_nlStat[5]; return false; }
    const NlSh& s = g_nl[idx];
    ++g_nlStat[0];
    if (!g_mapCount) return false;
    ID3D11Buffer* b = 0;
    ctx->PSGetConstantBuffers(s.slot, 1, &b);
    if (!b) return false;
    const unsigned char* data = 0;
    UINT size = 0;
    if (WeCbNow(b, &data, &size, 0) != 1 || (UINT)s.posOff + 16u * s.posN > size || size > 4096) { b->Release(); ++g_nlStat[4]; return false; }
    static unsigned char tmp[4096];
    memcpy(tmp, data, size);
    int matched = 0;
    for (int j = 0; j < s.posN; ++j) {
        const float* p = (const float*)(data + s.posOff + 16 * j);
        float w[3] = { p[0], p[1], p[2] }, c[3] = { p[0] + g_cam[3][0], p[1] + g_cam[3][1], p[2] + g_cam[3][2] };
        int how = MapNearestGrid(w, 4.0f) >= 0 ? 1 : g_camKnown && MapNearestGrid(c, 4.0f) >= 0 ? 2 : 0;
        if (!how) continue;
        ++g_nlStat[how]; ++matched;
        if (s.colOff >= 0 && (UINT)s.colOff + 16u * (j + 1) <= size) { float* cc = (float*)(tmp + s.colOff + 16 * j); cc[0] = cc[1] = cc[2] = 0; }
    }
    if (!matched) { b->Release(); return false; }
    if (s.colOff < 0) { b->Release(); if (matched == s.posN) { ++g_nlStat[3]; return true; } return false; }
    UINT need = (size + 15) & ~15u;
    if (!g_nlBuf || g_nlBufSize < need) {
        if (g_nlBuf) g_nlBuf->Release();
        g_nlBuf = 0;
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = need < 256 ? 256 : need; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(NlBuf(__FILE__, __LINE__, &bd, 0, &g_nlBuf))) { g_nlBuf = 0; b->Release(); return false; }
        g_nlBufSize = bd.ByteWidth;
    }
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_nlBuf, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { b->Release(); return false; }
    memcpy(m.pData, tmp, size);
    ctx->Unmap(g_nlBuf, 0);
    ctx->PSSetConstantBuffers(s.slot, 1, &g_nlBuf);
    g_nlSaved = b; g_nlSlot = s.slot;
    return false;
}
static void NlAfter(ID3D11DeviceContext* ctx)
{
    ctx->PSSetConstantBuffers(g_nlSlot, 1, &g_nlSaved);
    g_nlSaved->Release();
    g_nlSlot = -1;
}
// 2.2.0-dev.215: the game's halo shader (b2dd1d22) draws its wheel spray, smoke and dust too: with GameLampHalos 0 they
// went as well (the user). Each texture it draws with is logged and saved once (scripts\NewLook_halo_tex\<hash>.dds); the
// ones listed in scripts\NewLook_halos.txt (hex hashes, # comments) are the lamps' halos (GameLampHalos), the rest the
// game's particles (GameParticles). Nothing listed: all of them go with GameLampHalos, as before.
// (dev.217: the beams' shader too (fx 2): NewLook_beams.txt, scripts\NewLook_beam_tex; dev.215-216 wrote the files beside
// the folder (a lost backslash: "NewLook_halo_tex<hash>.dds"))
struct FxTexList { const char* file; const char* dir; const char* what; unsigned long long list[64], seen[96]; int listN, seenN; DWORD next; };
static FxTexList g_fxTex[2] = { { "NewLook_halos.txt", "NewLook_halo_tex", "halo" }, { "NewLook_beams.txt", "NewLook_beam_tex", "beam" } };
static void FxListLoad(FxTexList& L)
{
    DWORD now = GetTickCount();
    if (L.next && (LONG)(now - L.next) < 0) return;
    L.next = now + 4000;
    char p[MAX_PATH]; sprintf(p, "%s%s", g_dir, L.file);
    FILE* f = fopen(p, "r");
    int n = 0;
    if (f) {
        char line[256];
        while (n < 64 && fgets(line, sizeof(line), f)) {
            char* q = line; while (*q == ' ' || *q == '\t') ++q;
            if (*q == '#' || *q < '0') continue;
            unsigned long long h = _strtoui64(q, 0, 16);
            if (h) L.list[n++] = h;
        }
        fclose(f);
    }
    if (n != L.listN) Log("halos: %d textures listed as the lamps' %ss (%s)", n, L.what, L.file);
    L.listN = n;
}
// fx 1 the halos' shader, 2 the beams': is this draw the lamps' (its texture listed; nothing listed: yes) or the game's
// particles; each texture it draws with logged and saved once
// dev.219: the draw's kind: 0 the lamps' (GameLampHalos / GameLampBeams), 1 the game's particles (GameParticles), 2 other
// glows (GameGlows: cranes, signs, beacons). The smoke drew with a listed soft glow texture too (halos off took the smoke
// away, the user): a lamp's or a glow's draw is additive (its blend adds: dest x ONE), the smoke is blended over
static int FxKind(ID3D11DeviceContext* ctx, int fx);
static unsigned long long g_fxLastHash;   // (the texture FxIsLamp found)
static bool FxIsLamp(ID3D11DeviceContext* ctx, int fx)
{
    FxTexList& L = g_fxTex[fx == 2 ? 1 : 0];
    FxListLoad(L);
    ID3D11ShaderResourceView* v[8] = {};
    ctx->PSGetShaderResources(0, 8, v);
    unsigned long long h = 0; int slot = -1;
    ID3D11Texture2D* tex = 0;
    D3D11_TEXTURE2D_DESC unk = {};
    ID3D11Texture2D* unkT[8] = {};   // (dev.218: the ones not known by a hash, to save: the game's particles draw with such)
    for (int k = 0; k < 8; ++k) {
        if (!v[k]) continue;
        ID3D11Resource* r = 0; v[k]->GetResource(&r);
        if (!r) continue;
        D3D11_RESOURCE_DIMENSION dim = D3D11_RESOURCE_DIMENSION_UNKNOWN; r->GetType(&dim);
        TxInfo* e = dim == D3D11_RESOURCE_DIMENSION_TEXTURE2D ? TxFind((ID3D11Texture2D*)r, false) : 0;
        unsigned long long hk = e ? e->hash : 0;
        if (hk && !h) { h = hk; slot = k; tex = (ID3D11Texture2D*)r; tex->AddRef(); }
        else if (!hk && k >= 2 && !unk.Width && dim == D3D11_RESOURCE_DIMENSION_TEXTURE2D) ((ID3D11Texture2D*)r)->GetDesc(&unk);
        if (!hk && dim == D3D11_RESOURCE_DIMENSION_TEXTURE2D) { unkT[k] = (ID3D11Texture2D*)r; unkT[k]->AddRef(); }
        r->Release();
    }
    if (!tex) {   // (dev.218: a draw with no known texture: each of its textures saved once per size, format and slot)
        static unsigned done[48]; static int doneN;
        for (int k = 0; k < 8; ++k) if (unkT[k]) {
            D3D11_TEXTURE2D_DESC td; unkT[k]->GetDesc(&td);
            unsigned key = td.Width * 131 + td.Height * 7 + td.Format * 3 + k + (td.ArraySize << 20) + (fx << 28);
            bool was = false; for (int j = 0; j < doneN; ++j) if (done[j] == key) was = true;
            if (!was && doneN < 48) {
                done[doneN++] = key;
                char dir[MAX_PATH], path[MAX_PATH];
                sprintf(dir, "%s%s", g_dir, L.dir); CreateDirectoryA(dir, 0);
                sprintf(path, "%s\\unknown_s%d_%ux%u_f%d_a%u.dds", dir, k, td.Width, td.Height, (int)td.Format, td.ArraySize);
                bool ok = td.ArraySize == 1 && !(td.BindFlags & D3D11_BIND_DEPTH_STENCIL) && TxSaveGpu(ctx, unkT[k], path);
                Log("halos: a %s draw with an unknown texture in slot %d: %ux%u format %d, array %u, bind %x%s", L.what, k, td.Width, td.Height, (int)td.Format, td.ArraySize, td.BindFlags, ok ? ", saved" : "");
            }
        }
    }
    for (int k = 0; k < 8; ++k) if (unkT[k]) unkT[k]->Release();
    for (int k = 0; k < 8; ++k) if (v[k]) v[k]->Release();
    if (!tex) {   // (a texture not known by a hash: logged once per size)
        static unsigned seenU[32]; static int seenUN;
        unsigned key = unk.Width * 131 + unk.Height * 7 + unk.Format + (fx << 28);
        bool s2 = false; for (int k = 0; k < seenUN; ++k) if (seenU[k] == key) s2 = true;
        if (!s2 && seenUN < 32) { seenU[seenUN++] = key; Log("halos: a %s draw with no known texture (an unknown one %ux%u format %d)", L.what, unk.Width, unk.Height, (int)unk.Format); }
    } else {
        bool seen = false;
        for (int k = 0; k < L.seenN; ++k) if (L.seen[k] == h) { seen = true; break; }
        if (!seen && L.seenN < 96) {
            L.seen[L.seenN++] = h;
            D3D11_TEXTURE2D_DESC td; tex->GetDesc(&td);
            char dir[MAX_PATH], path[MAX_PATH];
            sprintf(dir, "%s%s", g_dir, L.dir); CreateDirectoryA(dir, 0);
            sprintf(path, "%s\\%016llx.dds", dir, h);
            bool ok = TxSaveGpu(ctx, tex, path);
            Log("halos: the %s shader draws with texture %016llx (slot %d, %ux%u, format %d)%s", L.what, h, slot, td.Width, td.Height, (int)td.Format, ok ? ", saved" : ", not saved");
        }
        tex->Release();
    }
    g_fxLastHash = h;
    if (!L.listN) return true;
    for (int k = 0; k < L.listN; ++k) if (L.list[k] == h) return true;
    return false;
}   // (the texture FxIsLamp found: for the blend log)
static int FxKind(ID3D11DeviceContext* ctx, int fx)
{
    bool listed = FxIsLamp(ctx, fx);
    ID3D11BlendState* bs = 0; FLOAT bf[4]; UINT bm; ctx->OMGetBlendState(&bs, bf, &bm);
    bool add = false; int sb = 0, db = 0;
    if (bs) { D3D11_BLEND_DESC d; bs->GetDesc(&d); sb = d.RenderTarget[0].SrcBlend; db = d.RenderTarget[0].DestBlend; add = d.RenderTarget[0].BlendEnable && db == D3D11_BLEND_ONE; bs->Release(); }
    {   // (each shader / blend pair logged once)
        static unsigned seenB[64]; static int seenBN;
        unsigned key = (unsigned)fx * 1000 + sb * 30 + db;
        bool was = false; for (int k = 0; k < seenBN; ++k) if (seenB[k] == key) was = true;
        if (!was && seenBN < 64) { seenB[seenBN++] = key; Log("halos: the %s shader draws with blend src %d dest %d (%s)", fx == 2 ? "beam" : "halo", sb, db, add ? "adds: a glow" : "over: particles"); }
    }
    // (dev.220: the blend tells nothing: the halo shader always draws premultiplied (ONE, INV_SRC_ALPHA), the beam shader
    // always adds; dev.219 put every halo with the particles. By the list: listed the lamps', not listed other glows, no
    // known texture (its pass over the whole screen) the particles' setting)
    (void)add;
    int kind = listed ? 0 : g_fxLastHash ? 2 : 1;
    // 2.2.0-dev.223: a beam-shader draw is one object, its world matrix in VS b1 (112 bytes: its place at floats 24..26,
    // FxDiag): at one of our map lamps (4 m) the lamps' (GameLampBeams), elsewhere (cars, cranes, signs) GameGlows,
    // whatever its texture: they share the glow textures (the user: Glows took the lamps' halos too)
    static unsigned byPlaceLamp, byPlaceOther, byPlaceNone; static DWORD said;
    if (fx == 2 && g_mapCount && g_p[553].v > 0.5f) {
        ID3D11Buffer* b = 0; ctx->VSGetConstantBuffers(1, 1, &b);
        const unsigned char* data = 0; UINT size = 0;
        int got = b ? WeCbNow(b, &data, &size, 0) : 0;
        if (b) b->Release();
        if (got == 1 && size == 112) {
            const float* f = (const float*)data;
            float pos[3] = { f[24], f[25], f[26] };
            bool at = pos[0] == pos[0] && fabsf(pos[0]) < 1e5f && MapNearestGrid(pos, 4.0f) >= 0;
            kind = at ? 0 : 2;
            if (at) ++byPlaceLamp; else ++byPlaceOther;
        } else ++byPlaceNone;
    }
    if (GetTickCount() - said > 20000) { said = GetTickCount(); if (byPlaceLamp + byPlaceOther + byPlaceNone) Log("halos: beams by place the last 20 s: %u at our lamps, %u elsewhere, %u with no place (by the list)", byPlaceLamp, byPlaceOther, byPlaceNone); byPlaceLamp = byPlaceOther = byPlaceNone = 0; }
    {   // (each shader / vertex shader / texture once: the smoke and the halos share textures; their vertex shaders may differ)
        ID3D11VertexShader* vs = 0; ctx->VSGetShader(&vs, 0, 0);
        static unsigned long long seenV[128]; static int seenVN;
        unsigned long long key = ((unsigned long long)(uintptr_t)vs * 31) ^ g_fxLastHash ^ ((unsigned long long)fx << 60);
        bool was = false; for (int k = 0; k < seenVN; ++k) if (seenV[k] == key) was = true;
        if (!was && seenVN < 128) { seenV[seenVN++] = key; Log("halos: the %s shader, vertex shader %p, texture %016llx (kind %d)", fx == 2 ? "beam" : "halo", vs, g_fxLastHash, kind); }
        if (vs) vs->Release();
    }
    return kind;
}
static bool GameLightSkip(ID3D11DeviceContext* ctx)
{
    if (!g_enabled || !Immediate(ctx)) return false;   // (dev.37: Y off: the game's lamps as they are)
    PsBackNote(ctx);   // (2.2.0-dev.55)
    int t = g_gameLampN ? GameLampOf(g_lastPS) : 0;
    if (t) GlNote(ctx, t);   // 2.2.0-dev.47
    if ((t == 2 && g_p[448].v < 0.5f) || (t == 1 && g_p[449].v < 0.5f)) { ++g_glSkipped; return true; }   // 2.2.0-dev.34
    int fx = g_lampHaloN || g_lampBeamN ? LampFxOf(g_lastPS) : 0;
    if (fx == 1 || fx == 2) {   // (2.2.0-dev.215: the lamps' halos or the game's particles, by the texture; dev.217: the beams too)
        int kind = FxKind(ctx, fx);   // (dev.219: 0 the lamps', 1 particles, 2 other glows)
        float on = kind == 0 ? g_p[fx == 1 ? 451 : 452].v : kind == 1 ? g_p[551].v : g_p[552].v;
        if (on < 0.5f) { ++g_haloSkipped; return true; }
    }
    if (LightKindOf(g_lastPS) != 1 && !ObjLightOf(g_lastPS)) return false;
    if (g_p[444].v >= 0.5f && g_p[459].v >= 0.5f) return g_p[459].v > 1.5f ? NlSwap(ctx, g_lastPS) : false;   // (2.2.0-dev.60: 2: only those at our lamps)
    ++g_glSkipped;   // (2.2.0-dev.54: or GameNearLights 0)
    return true;
}

// before a draw: start the timer of the game's own main sun-pass draw
// the game's exposure: a tone-mapping shader reads a 1x1 texture (w = the exposure); copied into ours once a frame
// 1.98q: the game's eye adaptation weakened: its 1x1 exposure (all 4 channels) read back 2 frames late (never waiting),
// a slow average of it kept (log space, ~20 s), and before its tone mapping the texture set to avg x (game / avg)^s,
// s = EyeAdapt (1: the game's as it is). It brightened the street by a lot within 2 s when the sky left the view (the
// user: "a sunset", 2026-10-26)
static ID3D11Texture2D* g_eaStage[3];
static unsigned g_eaStageFrame[3];
static double g_eaRef[4];
static float g_eaGame[4];
// 1.98aa: the game's own value put back after its tone mapping: its adaptation goes on from its texture, so ours left in
// it was fed back (the game chased it: the brightness jerked at EyeAdapt 0.3, the user)
// (g_eaSave, g_eaRestore: autoexpo.inc)
// 1.98ab: the game's value as read: the median of the last 5 reads, then smoothed (~0.25 s, log space): some reads were
// off by up to 7 x for a frame (1.6, 11.5, 1.65: its own adaptation never moves so fast) and went straight into ours: the
// screen flickered dark / bright many times a second at EyeAdapt 0.3 (the user)
static float g_eaHist[4][5];
static int g_eaHistN;
static double g_eaSm[4];
static bool g_eaHave;
static DWORD g_eaT;
static void ExpoAdapt(ID3D11DeviceContext* ctx, ID3D11Texture2D* t, const D3D11_TEXTURE2D_DESC& td)
{
    // (1.98r: its texture is typeless (format 9): 1.98q took float formats only and did nothing)
    int fv = (int)td.Format;
    bool f32 = fv >= 1 && fv <= 2, f16 = fv >= 9 && fv <= 10;
    float s = g_p[P_EYE_ADAPT].v;
    static bool logged;
    if (!logged) { logged = true; Log("eye adaptation: the game's exposure texture format %d (%s)", fv, f32 || f16 ? "weakened by EyeAdapt" : "unknown: left alone"); }
    if ((!f32 && !f16) || !g_enabled || s >= 0.999f) { g_eaHave = false; return; }
    int k = g_frame % 3;
    // the oldest copy (2 frames ago): the game's value then
    if (g_eaStage[k] && g_eaStageFrame[k] && g_frame + 1 - g_eaStageFrame[k] >= 2) {
        D3D11_MAPPED_SUBRESOURCE m;
        if (ctx->Map(g_eaStage[k], 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m) == S_OK) {
            float v[4];
            for (int c = 0; c < 4; ++c) v[c] = f32 ? ((const float*)m.pData)[c] : HalfToFloat(((const unsigned short*)m.pData)[c]);
            ctx->Unmap(g_eaStage[k], 0);
            g_eaStageFrame[k] = 0;
            DWORD now = GetTickCount();
            float dt = g_eaHave ? (now - g_eaT) / 1000.0f : 0;
            g_eaT = now;
            float a = 1 - expf(-(dt > 0.5f ? 0.5f : dt) / 20.0f);
            float as = 1 - expf(-(dt > 0.5f ? 0.5f : dt) / 0.25f);
            int hn = g_eaHave ? (g_eaHistN < 5 ? g_eaHistN + 1 : 5) : 1;
            for (int c = 0; c < 4; ++c) {
                if (!(v[c] > 1e-6f && v[c] < 1e6f)) { if (!g_eaHave) g_eaGame[c] = 0; continue; }
                float* h = g_eaHist[c];
                if (!g_eaHave) for (int q = 0; q < 5; ++q) h[q] = v[c];
                for (int q = 4; q > 0; --q) h[q] = h[q - 1];
                h[0] = v[c];
                float srt[5];
                memcpy(srt, h, sizeof(srt));
                for (int p = 1; p < hn; ++p) for (int q = p; q > 0 && srt[q] < srt[q - 1]; --q) { float x = srt[q]; srt[q] = srt[q - 1]; srt[q - 1] = x; }
                double l = log(srt[hn / 2] > 1e-6f ? srt[hn / 2] : v[c]);
                g_eaSm[c] = g_eaHave ? g_eaSm[c] + (l - g_eaSm[c]) * as : l;
                g_eaGame[c] = (float)exp(g_eaSm[c]);
                g_eaRef[c] = g_eaHave ? g_eaRef[c] + (g_eaSm[c] - g_eaRef[c]) * a : g_eaSm[c];
            }
            g_eaHistN = hn;
            g_eaHave = true;
            if (g_frame % 600 < 3) Log("eye adaptation: the game's %.3f (read %.3f), the average %.3f, ours x %.2f", g_eaGame[3], v[3],
                                       exp(g_eaRef[3]), g_eaGame[3] > 0 ? powf((float)(g_eaGame[3] / exp(g_eaRef[3])), s - 1) : 1.0f);
            static unsigned odd;
            if (v[3] > 0 && g_eaGame[3] > 0 && (v[3] > g_eaGame[3] * 2 || v[3] < g_eaGame[3] * 0.5f) && odd++ < 20)
                Log("eye adaptation: an odd read %.3f (the median %.3f): left out", v[3], g_eaGame[3]);
        }
    }
    // this frame's game value copied (before it is changed), then ours put in
    if (!g_eaStage[k]) {
        D3D11_TEXTURE2D_DESC sd = td;
        sd.Usage = D3D11_USAGE_STAGING; sd.BindFlags = 0; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ; sd.MiscFlags = 0; sd.MipLevels = 1;
        if (FAILED(NlTex2D(__FILE__, __LINE__, &sd, 0, &g_eaStage[k]))) g_eaStage[k] = 0;
    }
    if (g_eaStage[k] && !g_eaStageFrame[k]) {
        ctx->CopySubresourceRegion(g_eaStage[k], 0, 0, 0, 0, t, 0, 0);
        g_eaStageFrame[k] = g_frame + 1;
    }
    if (!g_eaHave) return;
    // ours: avg x (game / avg)^s (the game's value: the latest read, 2 frames old: its adaptation takes ~2 s)
    float out[4];
    for (int c = 0; c < 4; ++c) {
        float avg = (float)exp(g_eaRef[c]);
        out[c] = g_eaGame[c] > 0 ? avg * powf(g_eaGame[c] / avg, s) : g_eaGame[c];   // (1.98s: its unused channels (0) left 0, not 1)
    }
    const void* data;
    unsigned short hv[4];
    if (f16) {
        for (int c = 0; c < 4; ++c) {   // (float -> half: normal range only)
            float x = out[c];
            unsigned u; memcpy(&u, &x, 4);
            int e = (int)((u >> 23) & 255) - 127 + 15;
            hv[c] = e <= 0 ? 0 : e >= 31 ? 0x7BFF : (unsigned short)(((u >> 16) & 0x8000) | (e << 10) | ((u >> 13) & 1023));
        }
        data = hv;
    } else data = out;
    if (!g_eaSave) {
        D3D11_TEXTURE2D_DESC sd = td;
        sd.Usage = D3D11_USAGE_DEFAULT; sd.BindFlags = 0; sd.CPUAccessFlags = 0; sd.MiscFlags = 0;
        if (FAILED(NlTex2D(__FILE__, __LINE__, &sd, 0, &g_eaSave))) g_eaSave = 0;
    }
    if (!g_eaSave) return;   // (without a place to keep the game's value: left alone rather than fed back)
    ctx->CopyResource(g_eaSave, t);
    g_eaRestore = t;
    if (oUpdSub) oUpdSub(ctx, t, 0, 0, data, 16, 16); else ctx->UpdateSubresource(t, 0, 0, data, 16, 16);
}
static void ExpoRestore(ID3D11DeviceContext* ctx)   // (after the tone-mapping draw)
{
    if (g_eaRestore && g_eaSave) ctx->CopyResource(g_eaRestore, g_eaSave);
    g_eaRestore = 0;
}
// 1.99: the split view: the game's own value kept before ours goes in, put back between the halves (SplitGameDraw)
static void ExpoKeep(ID3D11DeviceContext* ctx, ID3D11Texture2D* t, const D3D11_TEXTURE2D_DESC& td)
{
    if (g_eaSave) {
        D3D11_TEXTURE2D_DESC sd;
        g_eaSave->GetDesc(&sd);
        if (sd.Format != td.Format) { g_eaSave->Release(); g_eaSave = 0; }
    }
    if (!g_eaSave) {
        D3D11_TEXTURE2D_DESC sd = td;
        sd.Usage = D3D11_USAGE_DEFAULT; sd.BindFlags = 0; sd.CPUAccessFlags = 0; sd.MiscFlags = 0;
        if (FAILED(NlTex2D(__FILE__, __LINE__, &sd, 0, &g_eaSave))) g_eaSave = 0;
    }
    if (!g_eaSave) return;
    ctx->CopyResource(g_eaSave, t);
    g_eaRestore = t;
}
static void ExpoGrab(ID3D11DeviceContext* ctx)
{
    // 1.98c: ours (AeMode 1) before every draw that reads the exposure, the rest once a frame
    bool ours = g_enabled && g_p[272].v > 0.5f && (g_viewR == 0 || g_viewR == 1 || g_viewR == 24);
    if (!g_lastPS || (g_expoFrame == g_frame && !ours)) return;
    bool tone = false;
    for (int k = 0; k < 8 && g_tonePS[k]; ++k) if (g_tonePS[k] == g_lastPS) { tone = true; break; }
    if (!tone) return;
    ID3D11ShaderResourceView* v[4] = {};
    ctx->PSGetShaderResources(0, 4, v);
    for (int k = 0; k < 4; ++k) {
        if (!v[k]) continue;
        ID3D11Resource* r = 0;
        v[k]->GetResource(&r);
        ID3D11Texture2D* t = 0;
        if (r && SUCCEEDED(r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t))) {
            D3D11_TEXTURE2D_DESC td;
            t->GetDesc(&td);
            if (td.Width == 1 && td.Height == 1 && g_viewR == 1 && g_enabled && !g_eaRestore) ExpoKeep(ctx, t, td);   // (1.99: the split view)
            bool aeOk = td.Width == 1 && td.Height == 1 && ours && AeRun(ctx, t, v[k], td);
            if (td.Width == 1 && td.Height == 1 && td.ArraySize == 1 && td.SampleDesc.Count == 1 && g_expoFrame != g_frame) {
                // a debug view: the game's exposure held at 1 (1.13): its eye adaptation would chase the debug picture (it
                // brightened and dimmed by itself), and the picture is shown as its values are
                if (g_viewR == 0 || g_viewR == 1 || g_viewR == 24) {   // 1.98q; 1.98c: ours (AeMode 1)
                    if (!aeOk) ExpoAdapt(ctx, t, td);
                }
                if (g_viewR != 0 && g_viewR != 1 && g_viewR != 24) {
                    unsigned short h1[4] = { 0x3C00, 0x3C00, 0x3C00, 0x3C00 };
                    float f1[4] = { 1, 1, 1, 1 };
                    int fv = (int)td.Format;
                    const void* one = fv >= 9 && fv <= 14 ? (const void*)h1 : fv >= 1 && fv <= 4 ? (const void*)f1 : 0;
                    if (one) { if (oUpdSub) oUpdSub(ctx, t, 0, 0, one, 16, 16); else ctx->UpdateSubresource(t, 0, 0, one, 16, 16); }
                }
                if (g_expoTex) {   // a different format after a reset: make it again
                    D3D11_TEXTURE2D_DESC od; g_expoTex->GetDesc(&od);
                    if (od.Format != td.Format || od.MipLevels != td.MipLevels) {
                        g_expoSrv->Release(); g_expoTex->Release(); g_expoSrv = 0; g_expoTex = 0;
                        if (g_expoStage) { g_expoStage->Release(); g_expoStage = 0; }
                    }
                }
                if (!g_expoTex) {
                    D3D11_TEXTURE2D_DESC nd = td;
                    nd.Usage = D3D11_USAGE_DEFAULT; nd.BindFlags = D3D11_BIND_SHADER_RESOURCE; nd.CPUAccessFlags = 0; nd.MiscFlags = 0;
                    D3D11_SHADER_RESOURCE_VIEW_DESC sd;
                    v[k]->GetDesc(&sd);
                    if (SUCCEEDED(NlTex2D(__FILE__, __LINE__, &nd, 0, &g_expoTex)) && FAILED(g_dev->CreateShaderResourceView(g_expoTex, &sd, &g_expoSrv))) {
                        g_expoTex->Release(); g_expoTex = 0;
                    }
                    nd.Usage = D3D11_USAGE_STAGING; nd.BindFlags = 0; nd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                    if (g_expoTex) NlTex2D(__FILE__, __LINE__, &nd, 0, &g_expoStage);
                    Log("exposure texture: format %d, slot %d", td.Format, k);
                }
                if (g_expoTex) {
                    ctx->CopyResource(g_expoTex, t);
                    g_expoFrame = g_frame;
                    // a readback now and then (for the log, a frame late: no stall)
                    if (g_expoStage && g_viewR != 0 && g_frame % 600 == 1 && (td.Format == DXGI_FORMAT_R16G16B16A16_FLOAT || td.Format == DXGI_FORMAT_R32G32B32A32_FLOAT)) {
                        D3D11_MAPPED_SUBRESOURCE m;
                        if (SUCCEEDED(ctx->Map(g_expoStage, 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m))) {
                            float w;
                            if (td.Format == DXGI_FORMAT_R32G32B32A32_FLOAT) w = ((const float*)m.pData)[3];
                            else {
                                unsigned short h = ((const unsigned short*)m.pData)[3];
                                unsigned e = (h >> 10) & 31, f = h & 1023;
                                w = e == 0 ? f / 1024.0f / 16384.0f : (float)ldexp(1.0 + f / 1024.0, (int)e - 15);
                            }
                            ctx->Unmap(g_expoStage, 0);
                            Log("exposure: %.3f (debug views x %.3f)", w, w > 1e-4f ? 1 / w : 1.0f);
                        }
                        ctx->CopyResource(g_expoStage, g_expoTex);
                    }
                }
            }
            t->Release();
        }
        if (r) r->Release();
    }
    for (int k = 0; k < 4; ++k) if (v[k]) v[k]->Release();
}

// our sun shadow maps (sunshadow.inc): a shadow draw of the game's drawn into ours first; true: the game's own left out
// 2.2.0-dev.437: a draw into the sun's shadow map (the bound depth target's, cached by the targets' number)
static bool ShadowDrawNow(ID3D11DeviceContext* ctx)
{
    if (!g_sunShadowTex) return false;
    ID3D11DepthStencilView* dsv = 0;
    ID3D11Resource* res = DrawDsv(ctx, &dsv);
    return dsv && res == g_sunShadowTex;
}
static bool SsBeforeGameDraw(ID3D11DeviceContext* ctx, const DrawCall& d)
{
    if (!g_enabled || !Immediate(ctx)) return false;
    if (!g_ssPassOpen && g_ssStatFrame == g_frame + 1 && !ShadowDrawNow(ctx)) return false;   // (2.2.0-dev.437: not timed for nothing)
    HsScope hs(HS_SS);   // (1.98g: timed)
    return SsAfterDraw(ctx, d);
}

// 1.26: who else reads the game's sun shadow map (SkipGameShadows leaves it empty where ours are read): for 30 frames every
// 3600, each draw outside the game's sun pass looks at its pixel-shader textures; logged
static unsigned g_gsrFrame, g_gsrDraws, g_gsrN;
static ID3D11PixelShader* g_gsrPs[16];
static void GameShadowReaders(ID3D11DeviceContext* ctx)
{
    unsigned ph = g_frame % 3600;
    if (ph > 30 || !g_sunShadowTex) return;
    if (g_gsrFrame != g_frame) {
        g_gsrFrame = g_frame;
        if (ph == 0) { g_gsrDraws = 0; g_gsrN = 0; }
        if (ph == 30) Log("the game's sun shadow map: read by %.1f draws a frame outside its sun pass (%u pixel shaders)%s", g_gsrDraws / 30.0f, g_gsrN,
                          g_gsrDraws ? ": those lose their sun shadows near the camera with SkipGameShadows" : ": nothing else uses it");
    }
    if (ph == 30 || *CurSlot(ctx)) return;
    ID3D11ShaderResourceView* v[16] = {};
    ctx->PSGetShaderResources(0, 16, v);
    bool hit = false;
    for (int i = 0; i < 16; ++i) {
        if (!v[i]) continue;
        if (!hit) { ID3D11Resource* r = 0; v[i]->GetResource(&r); if (r) { hit = r == g_sunShadowTex; r->Release(); } }
        v[i]->Release();
    }
    if (!hit) return;
    ++g_gsrDraws;
    for (unsigned k = 0; k < g_gsrN; ++k) if (g_gsrPs[k] == g_lastPS) return;
    if (g_gsrN < 16) g_gsrPs[g_gsrN++] = g_lastPS;
}

// 1.47: the reflections' source taken before the game's effects: after our sun pass, at the first draw on the scene
// target that blends and writes no depth (car glass, light halos, sprites, particles; not the game's own lights) the
// scene is copied, and the reflections read the copy. The halos around headlights are drawn over the cars: oncoming
// cars reflected as pale blocks. (Lamps, signs and windows are emissive in the G-buffer: already in the copy.)
static void EarlyCopyCheck(ID3D11DeviceContext* ctx, const DrawCall& d)
{
    static unsigned seen;   // draws looked at since the sun pass, this frame
    static unsigned seenFrame;
    if (seenFrame != g_frame) { seenFrame = g_frame; seen = 0; }
    if (!g_enabled || g_p[P_SSR_EARLY].v < 0.5f || g_p[P_SSR].v <= 0 || g_earlyFrame == g_frame + 1 || !g_air.scene || g_air.frame != g_frame) return;
    ++seen;
    if (LightKindOf(g_lastPS)) return;   // the game's own lights (deferred)
    if (strstr(PsNameOf(g_lastPS), "deferred_")) return;   // (1.52: its other deferred lights: light volumes reading the G-buffer, additive)
    ID3D11RenderTargetView* rtv = 0;
    ID3D11DepthStencilView* dsv = 0;
    ctx->OMGetRenderTargets(1, &rtv, &dsv);
    ID3D11Resource* r = 0;
    if (rtv) { rtv->GetResource(&r); rtv->Release(); }
    bool scene = r && r == (ID3D11Resource*)g_air.scene;
    if (r) r->Release();
    if (!scene) { if (dsv) dsv->Release(); return; }
    ID3D11BlendState* bs = 0; float bf[4]; UINT bm;
    ctx->OMGetBlendState(&bs, bf, &bm);
    D3D11_BLEND_DESC bd = {};
    if (bs) { bs->GetDesc(&bd); bs->Release(); }
    bool write = false;
    if (dsv) {
        ID3D11DepthStencilState* ds = 0; UINT ref;
        ctx->OMGetDepthStencilState(&ds, &ref);
        write = true;   // (none bound: the default writes)
        if (ds) { D3D11_DEPTH_STENCIL_DESC dd; ds->GetDesc(&dd); ds->Release(); write = dd.DepthEnable && dd.DepthWriteMask == D3D11_DEPTH_WRITE_MASK_ALL; }
        dsv->Release();
    }
    if (!bd.RenderTarget[0].BlendEnable || write) return;
    D3D11_TEXTURE2D_DESC td;
    g_air.scene->GetDesc(&td);
    if (g_earlyTex) {
        D3D11_TEXTURE2D_DESC ed;
        g_earlyTex->GetDesc(&ed);
        if (ed.Width != td.Width || ed.Height != td.Height || ed.Format != td.Format || ed.MipLevels != td.MipLevels) {
            g_earlySrv->Release(); g_earlyTex->Release(); g_earlySrv = 0; g_earlyTex = 0;
        }
    }
    if (!g_earlyTex) {
        static bool failed;
        if (failed) return;
        D3D11_TEXTURE2D_DESC ed = td;
        ed.Usage = D3D11_USAGE_DEFAULT; ed.BindFlags = D3D11_BIND_SHADER_RESOURCE; ed.CPUAccessFlags = 0; ed.MiscFlags = 0;
        D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};   // (1.48: the scene is typeless here, R32G32B32A32: the view as the scene's own)
        sv.Format = g_air.rtvFmt; sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sv.Texture2D.MipLevels = 1;
        if (FAILED(NlTex2D(__FILE__, __LINE__, &ed, 0, &g_earlyTex)) || FAILED(g_dev->CreateShaderResourceView(g_earlyTex, &sv, &g_earlySrv))) {
            if (g_earlyTex) g_earlyTex->Release();
            g_earlyTex = 0; failed = true;
            Log("reflections' source before the effects: no copy (%ux%u format %d, view %d)", td.Width, td.Height, (int)td.Format, (int)g_air.rtvFmt);
            return;
        }
        Log("reflections' source before the effects: a %ux%u copy of the scene (format %d, view %d)", td.Width, td.Height, (int)td.Format, (int)g_air.rtvFmt);
    }
    ProfMark(ctx, PR_EARLY, 0);
    ctx->CopyResource(g_earlyTex, g_air.scene);
    ProfMark(ctx, PR_EARLY, 1);
    g_earlyFrame = g_frame + 1;
    static unsigned lastLog;
    static ID3D11PixelShader* lastPs;
    if (g_lastPS != lastPs || g_frame - lastLog > 3600) {   // where it happens (its shader), now and then
        lastLog = g_frame; lastPs = g_lastPS;
        ID3D11VertexShader* vs = 0;
        ctx->VSGetShader(&vs, 0, 0);
        const unsigned char* sum = VsSumOf(vs);
        if (vs) vs->Release();
        Log("reflections' source: the scene copied before draw %u after the sun pass (k%d n%u, ps %p %s | vs %02x%02x%02x%02x, blend %d/%d)",
            seen, (int)d.kind, d.a, g_lastPS, PsNameOf(g_lastPS), sum ? sum[0] : 0, sum ? sum[1] : 0, sum ? sum[2] : 0, sum ? sum[3] : 0,
            (int)bd.RenderTarget[0].SrcBlend, (int)bd.RenderTarget[0].DestBlend);
    }
}

static void MbBefore(ID3D11DeviceContext* ctx);   // 2.2.0-dev.529 (mblur.inc)
static void MbAfter(ID3D11DeviceContext* ctx);
static bool BeforeDraw(ID3D11DeviceContext* ctx, const DrawCall& d)
{
    // (2.2.0-dev.533: MbBefore no longer called: the photo mode's only, mblur.inc MbPhoto)   // 2.2.0-dev.529 (dev.531: + the alpha put back at the first draw after the MB passes): our motion blur into the scene right before the game's MB pass (mblur.inc)
    HKT(0, if (g_earlyArm == g_frame + 1 && g_earlyFrame != g_frame + 1 && Immediate(ctx)) EarlyCopyCheck(ctx, d));
    HKT(1, if (g_terrN && g_grassGbFrame == g_frame + 1 && Immediate(ctx)) GrassEarly(ctx));   // 1.98c: the blades at the G-buffer's end (grass.inc)
    HKT(2, if (g_grassDrawnFrame == g_frame + 1 && Immediate(ctx)) GrassDbgAfter(ctx));   // 1.98c: the grass's debug: draws after the blades
    HKT(3, if (g_coronaN && Immediate(ctx)) CoronaBefore(ctx));   // the game's sun corona at our sun (sunshadow.inc)
    HKT(4, if (g_srN && Immediate(ctx)) SkyReflBefore(ctx));      // 1.94: its materials' reflections in our sky's colour (skyrefl.inc)
    HKT(5, if (g_aiN && Immediate(ctx)) AiBefore(ctx));
    HKT(6, if (g_vgN && Immediate(ctx)) VgBefore(ctx));   // 2.2.0-dev.39: the roads' baked light x RoadBaked (skyrefl.inc)           // 2.2.0-dev.28: the lightmaps' baked light x BakedLamps (skyrefl.inc)
    HKT(7, if (g_klN && Immediate(ctx)) KlBefore(ctx));           // 1.98m: its glass's sun glint under our clouds (skyrefl.inc)
    HKT(8, if (g_crN && Immediate(ctx)) CrBefore(ctx));           // 1.98n: the cars' cube map: our sky probe (skyrefl.inc)
    HKT(9, if (g_gfN && Immediate(ctx)) GfBefore(ctx));           // 1.98t: its fog's gradient grey under a thick deck (skyrefl.inc)
    HKT(10, if (g_bdN && Immediate(ctx)) BdBefore(ctx));           // 1.98c: the far mountains by our sun (water.inc)
    HKT(11, if (g_enabled && Immediate(ctx)) WindBeforeDraw(ctx));   // 1.87: the wind in the leaves (wind.inc)
    HKT(12, if (g_flareN && Immediate(ctx)) FlareBefore(ctx));     // its flare too
    HKT(12, if (Immediate(ctx)) WeGlowBefore(ctx));     // 2.2.0-dev.417: an object's glow cut (worldedit.inc)
    HKT(13, HlScaleBegin(ctx));
    HKT(14, if (Immediate(ctx)) ExpoGrab(ctx));                            // the game's exposure, for the debug views
    if (g_enabled && Immediate(ctx)) HtBefore(ctx);                         // 2.2.0-dev.391: the tone map keeps the colour (huetone.inc)
    if (g_skyPending && Immediate(ctx)) { HsScope hs(HS_SKY); SkyBeforeDraw(ctx, d); }   // our clouds, before the sky draw (sky.inc)
    HKT(15, if (Immediate(ctx)) GameWetBefore(ctx));                       // the game's puddle map, scaled or none (gamewet.inc)
    HKT(16, if (g_bldBound && Immediate(ctx)) BldBeforeDraw(ctx));          // a building's height map (matheight.inc)
    HKT(16, if (g_brkBound && Immediate(ctx)) BrkBeforeDraw(ctx));          // 2.2.0-dev.500: the brick paving's height maps (matbrick.inc)
    HKT(17, if (g_terrN && g_grassMaskFrame == g_frame + 1 && g_grassSunFrame != g_frame + 1 && *CurSlot(ctx) && Immediate(ctx) && MainTarget(ctx)) GrassBeforeSun(ctx, d));   // (1.97e: the main sun draw: not a reflection's before the G-buffer is done)   // 1.97 (grass.inc)
    if (SeasonOn() && g_snFrame != g_frame + 1 && *CurSlot(ctx) && Immediate(ctx) && MainTarget(ctx)) { ProfMark(ctx, PR_SEASON, 0); SeasonPass(ctx, d, *CurSlot(ctx)); ProfMark(ctx, PR_SEASON, 1); }   // 2.1.0: autumn (season.inc)
    if (*CurSlot(ctx) && Immediate(ctx) && MainTarget(ctx)) WetAlbPass(ctx, d, *CurSlot(ctx));   // 2.2.0-dev.501: wet floors darker by material (gamewet.inc)
    if (!g_pfStarted || !*CurSlot(ctx) || !Immediate(ctx) || !MainTarget(ctx)) return false;
    FmMark(ctx, FM_LIGHT);   // (1.98h: the frame map)
    ProfMark(ctx, PR_GAMESUN, 0);
    return true;
}

static const char* kHkName[] = { "EarlyCopyCheck", "GrassEarly", "GrassDbgAfter", "CoronaBefore", "SkyReflBefore", "AiBefore", "VgBefore", "KlBefore", "CrBefore", "GfBefore", "BdBefore", "WindBeforeDraw", "FlareBefore", "HlScaleBegin", "ExpoGrab", "GameWetBefore", "BldBeforeDraw", "GrassBeforeSun", "SeasonLeafAfterDraw", "WindAfterDraw", "CoronaAfter", "OffNoteSwaps", "SkyReflAfter", "AiAfter", "NlAfter", "VgAfter", "KlAfter", "CrAfter", "GfAfter", "BdAfter", "WaterAfterDraw", "PaintAfterDraw", "CarMaskAfterDraw", "ExpoRestore", "FlareAfter", "GameWetAfter", "HlScaleEnd", "ProfMark", "TraceDraw", "ReconDraw", "TxPickAfterDraw", "GrassAfterDraw", "GameShadowReaders", "HlAfterDraw", "Immediate", "SkyAfterDraw", "ObAfterDraw", "AutoAfterDraw", "Immediate", "SsBeforeGameDraw", "SunSpriteSkip", "KlVfxSkip", "PhotoHudSkip", "GameLightSkip", "DbgSkip", "WeBefore", "WeEnd", "SplitGameDraw" };
static void HkLogTick()
{
    static unsigned f0;
    static DWORD next;
    DWORD now = GetTickCount();
    if (!next) { next = now + 10000; f0 = g_frame; return; }
    if ((LONG)(now - next) < 0) return;
    next = now + 10000;
    unsigned frames = g_frame - f0;
    f0 = g_frame;
    const int n = (int)(sizeof(kHkName) / sizeof(kHkName[0]));
    if (frames && g_htPerMs > 0) {
        int ord[96];
        double tot = 0;
        for (int i = 0; i < n; ++i) { ord[i] = i; tot += (double)g_hkT[i]; }
        std::sort(ord, ord + n, [](int a, int b) { return g_hkT[a] > g_hkT[b]; });
        char s[1500]; int k = 0;
        for (int q = 0; q < n && q < 22 && k < 1400; ++q) {
            double ms = (double)g_hkT[ord[q]] * 16 / g_htPerMs / frames;
            if (ms < 0.005) break;
            k += sprintf(s + k, " %s %.2f |", kHkName[ord[q]], ms);
        }
        s[k] = 0;
        Log("draw hooks (ms a frame, every 16th draw timed; %u draws a frame): all %.2f:%s", g_hkCalls * 16 / frames, tot * 16 / g_htPerMs / frames, s);
    }
    memset(g_hkT, 0, sizeof(g_hkT));
    g_hkCalls = 0;
}
static void OffNoteSwaps();   // (2.2.0-dev.138: below)
static void PhotoIdleFinal();   // (dev.333: photo.inc)
static void AfterDraw(ID3D11DeviceContext* ctx, const DrawCall& d, bool timed)
{
    // (2.2.0-dev.533: MbAfter no longer called)   // 2.2.0-dev.529: the scene's alpha back after it (mblur.inc)
    if (g_skyDrawTimed && Immediate(ctx)) { g_skyDrawTimed = false; ProfMark(ctx, PR_SKYDRAW, 1); }   // (1.96f: the sky draw)
    HKT(18, if (Immediate(ctx)) { SeasonLeafAfterDraw(ctx, d); FoliageAfterDraw(ctx, d); });   // (2.2.0-dev.212: + foliage.inc)   // 2.1.0: a leaves' draw into the autumn's mask (season.inc; with the wind's GS still on)
    HKT(19, WindAfterDraw(ctx));   // 1.87: our GS off after a leaves' draw (wind.inc)
    HKT(20, if (g_coronaPsSlot >= 0 || g_coronaVsSlot >= 0) CoronaAfter(ctx));
    HKT(21, OffNoteSwaps());   // (2.2.0-dev.138)
    HKT(22, if (g_srSlot >= 0 || g_lmSavedSlot >= 0) SkyReflAfter(ctx));   // (2.2.0-dev.138: the black lightmap put back on its own too)
    HKT(23, if (g_aiSlot >= 0 || g_aiSrvSlot >= 0) AiAfter(ctx));
    HKT(23, WeGlowAfter(ctx));   // 2.2.0-dev.417 (worldedit.inc)
    HKT(24, if (g_nlSlot >= 0) NlAfter(ctx));   // (2.2.0-dev.60)
    HKT(25, if (g_vgSlot >= 0) VgAfter(ctx));
    HKT(26, if (g_klSlot >= 0) KlAfter(ctx));
    HKT(27, if (g_crSlot >= 0) CrAfter(ctx));
    HKT(28, if (g_gfSlot >= 0) GfAfter(ctx));
    HKT(29, if (g_bdSwapped) BdAfter(ctx));
    HKT(30, if (g_waterPSN && Immediate(ctx)) WaterAfterDraw(ctx, d));   // 1.98c: the river into our water target (water.inc)
    HKT(31, if (g_paintPSN && Immediate(ctx)) PaintAfterDraw(ctx, d));   // 1.98c: the cars' paint into our mask (water.inc)
    HKT(32, if (Immediate(ctx)) { CarMaskAfterDraw(ctx, d); LateCutAfterDraw(ctx, d); });   // 2.2.0-dev.68: every car draw into the lamps' car mask (water.inc) (dev.251: + the late cut-outs: fences)
    HKT(33, if (g_eaRestore && Immediate(ctx)) ExpoRestore(ctx));   // 1.98aa
    if (g_htSlot >= 0) HtAfter(ctx);   // 2.2.0-dev.391 (huetone.inc)
    HKT(34, if (g_flareOn) FlareAfter(ctx));
    HKT(35, if (Immediate(ctx)) GameWetAfter(ctx));
    HKT(36, HlScaleEnd(ctx));
    HKT(37, if (timed) ProfMark(ctx, PR_GAMESUN, 1));
    HKT(38, if (g_frameTrace == 2 && Immediate(ctx)) TraceDraw(ctx, d));
    HKT(39, if (g_recon == 2 && Immediate(ctx)) ReconDraw(ctx, d));
    // (2.2.0-dev.437: the sections' timers (rdtsc pairs) only where their work can happen: a draw into the sun's shadow
    // map, a car's draw; the CPU profile: ~8 rdtsc a draw on ~12k draws)
    bool shDraw = g_enabled && Immediate(ctx) && ShadowDrawNow(ctx);
    if (shDraw && g_lampUse > 0) { HsScope hs(HS_LS); LsAfterDraw(ctx, d); }
    if (g_enabled && Immediate(ctx)) {   // the rain map, the player's car (rain.inc)
        if (shDraw) { HsScope hs(HS_RAIN); RainAfterDraw(ctx, d); }
        VsInfo* ce = DrawVs(ctx);
        if (ce && (ce->carBits & 4)) { HsScope hs(HS_RAIN); RainPlayerAfterDraw(ctx, d); }
    }
    HKT(40, if (g_pickReq == 2 && Immediate(ctx)) TxPickAfterDraw(ctx, d));   // the texture picker (texreplace.inc)
    HKT(41, if (g_terrN && Immediate(ctx)) GrassAfterDraw(ctx, d));   // 1.97: the lawns' grass mask (grass.inc)
    HKT(42, if (g_enabled && g_p[P_SS_SKIP].v > 0.5f && Immediate(ctx)) GameShadowReaders(ctx));
    {   // 2.2.0-dev.235: the final pass seen at all (the look did not run)
        static unsigned fin, finDef; static DWORD said; static unsigned saidF;
        if (IsFinalPS(g_lastPS)) { if (Immediate(ctx)) ++fin; else ++finDef; }
        if (g_frame != saidF && GetTickCount() - said > 10000) { saidF = g_frame; said = GetTickCount(); /* (2.2.0-dev.438: the clock once a frame, not every draw) */ if (!fin && !finDef && g_p[P_LOOK].v > 0.5f && g_frame > 3000) Log("look: the game's final pass drawn %u times (immediate), %u (deferred) the last 10 s", fin, finDef); fin = finDef = 0; }
    }
    if (Immediate(ctx) && IsFinalPS(g_lastPS)) {
        static unsigned fmFinal;   // (1.98h: the frame map, once a frame)
        if (fmFinal != g_frame + 1) { fmFinal = g_frame + 1; FmMark(ctx, FM_FINAL); }
        if (g_enabled) { HsScope hs(HS_GRADE); FolTaaPass(ctx); PhotoPass(ctx); GradePass(ctx); }   // (2.2.0-dev.498: + the leaves' edges over frames)   // (2.2.0: the photo mode's blur, depth of field)
        else if (g_userOn) PhotoIdleFinal();   // (dev.333: every section off: the photo mode's HUD still left out)
    }
    HKT(43, if (g_enabled && Immediate(ctx) && g_lightPSN) HlAfterDraw(ctx));
    if (g_enabled && Immediate(ctx)) { VsInfo* ce = DrawVs(ctx); if (ce && (ce->carBits & 2)) { HsScope hs(HS_CAR); CarAfterDraw(ctx, d); } }   // (2.2.0-dev.437: a car's draw only)
    HKT(44, if (g_skyOursBound && Immediate(ctx)) ++g_skyDrawN);   // (1.98g)
    HKT(45, if (g_skyDrawLog && Immediate(ctx)) SkyAfterDraw(ctx));
    HKT(46, if (g_obPhase == OB_QUERY || g_obPhase == OB_CB) ObAfterDraw(ctx, d));
    HKT(47, if (g_tplCount && g_p[P_AUTO_LAMPS].v > 0.5f) AutoAfterDraw(ctx, d));
    InterlockedIncrement(&g_drawCnt[d.kind]);
    InterlockedIncrement(&g_hsDraws);
    HKT(48, if (Immediate(ctx)) ++g_fmDraws);   // (1.98h: the frame map)
    if (g_tracing) { static const char* n[] = { "Draw", "DrawIndexed", "DrawInstanced", "DrawIndexedInstanced" }; Trace(n[d.kind], ctx, (void*)(size_t)d.a); }
    SunInfo* s = *CurSlot(ctx);
    if (!s) return;
    InterlockedIncrement(Immediate(ctx) ? &g_sunDrawsImm : &g_sunDrawsDef);
    if (Immediate(ctx)) { ++g_grassSunDraws; GrassDbgStage(ctx, 3); GrassDbgStage(ctx, 7); }   // 1.98c: the grass's debug (grass.inc)
    if (g_enabled && SecSunPass()) { HsScope hs(HS_SUN); SunPass(ctx, s, d); if (Immediate(ctx)) g_earlyArm = g_frame + 1; }   // (1.96b: a section in it on)
    if (Immediate(ctx)) GrassDbgStage(ctx, 4);
}

// 1.99: the split view: a game draw into the main view that we changed (its shader ours, its constants or textures
// swapped, the exposure, the wind's GS, the headlights' blend) or leave out: ours on the right half, then the game's
// state back (AfterDraw's restores, no-ops after) and its own on the left. true: drawn here
static bool SplitGameDraw(ID3D11DeviceContext* ctx, bool skip, const DrawCall& d)
{
    if (g_viewR != 1 || !g_enabled || !Immediate(ctx)) return false;
    bool sub = g_psFin && g_lastPS && g_psFin != g_lastPS;
    bool mod = sub || g_windSet || g_puddleSavedSlot >= 0 || g_hlScaled || g_eaRestore || g_flareOn || g_coronaPsSlot >= 0 ||
               g_coronaVsSlot >= 0 || g_srSlot >= 0 || g_klSlot >= 0 || g_crSlot >= 0 || g_gfSlot >= 0 || g_bdSwapped;
    if (!mod && !skip) return false;
    SplitSave s;
    if (!SplitBegin(ctx, s, false)) return false;
    if (!skip) Replay(ctx, d);
    SplitEnd(ctx, s);
    WindAfterDraw(ctx);
    if (g_coronaPsSlot >= 0 || g_coronaVsSlot >= 0) CoronaAfter(ctx);
    OffNoteSwaps();   // (2.2.0-dev.138)
    if (g_srSlot >= 0 || g_lmSavedSlot >= 0) SkyReflAfter(ctx);   // (2.2.0-dev.138: the black lightmap put back on its own too)
    if (g_aiSlot >= 0 || g_aiSrvSlot >= 0) AiAfter(ctx);
    if (g_nlSlot >= 0) NlAfter(ctx);   // (2.2.0-dev.60)
    if (g_vgSlot >= 0) VgAfter(ctx);
    if (g_klSlot >= 0) KlAfter(ctx);
    if (g_crSlot >= 0) CrAfter(ctx);
    if (g_gfSlot >= 0) GfAfter(ctx);
    if (g_bdSwapped) BdAfter(ctx);
    if (g_eaRestore) ExpoRestore(ctx);
    if (g_flareOn) FlareAfter(ctx);
    GameWetAfter(ctx);
    HlScaleEnd(ctx);
    if (sub) oPSSetShader(ctx, g_lastPS, 0, 0);
    if (SplitBegin(ctx, s, true)) { Replay(ctx, d); SplitEnd(ctx, s); }
    if (sub) oPSSetShader(ctx, g_psFin, 0, 0);
    return true;
}

// 2.2.0-dev.138: with the mod off (Y), what of ours still acts on the game's draws (the user: the game's baked light did
// not come back with the mod off): which skip, the world editor's hidden objects, our swapped constants / textures.
// Counted for 3 s after Y off, logged each second
static unsigned g_offN[16];
static DWORD g_offUntil;
// 2.2.0-dev.221: where the game's halo / beam sprites are: a few of their draws logged now and then (the draw's counts,
// the VS constant buffers' sizes and first floats, the vertex buffers' strides, the camera): to tell a street lamp's glow
// from a car's or a crane's by its place against our lamp map
static void FxDiag(ID3D11DeviceContext* ctx, const DrawCall& d, int fx)
{
    static unsigned nextF[3]; static int left[3];
    if (g_frame >= nextF[fx]) { nextF[fx] = g_frame + 900; left[fx] = 4; }
    if (left[fx] <= 0) return;
    --left[fx];
    char line[2048]; int n = 0;
    n += sprintf(line + n, "fx diag: %s draw kind %d a %u b %u c %u e %u base %d; cam %.1f %.1f %.1f;", fx == 2 ? "beam" : "halo", (int)d.kind, d.a, d.b, d.c, d.e, d.base, g_cam[3][0], g_cam[3][1], g_cam[3][2]);
    ID3D11Buffer* vb[2] = {}; UINT st[2] = {}, of[2] = {};
    ctx->IAGetVertexBuffers(0, 2, vb, st, of);
    for (int k = 0; k < 2; ++k) { if (vb[k]) { D3D11_BUFFER_DESC bd; vb[k]->GetDesc(&bd); n += sprintf(line + n, " vb%d stride %u size %u usage %d;", k, st[k], bd.ByteWidth, (int)bd.Usage); vb[k]->Release(); } }
    Log("%s", line);
    for (int s2 = 0; s2 < 4; ++s2) {
        ID3D11Buffer* b = 0; ctx->VSGetConstantBuffers(s2, 1, &b);
        if (!b) continue;
        D3D11_BUFFER_DESC bd; b->GetDesc(&bd);
        const unsigned char* data = 0; UINT size = 0;
        int got = WeCbNow(b, &data, &size, 0);
        b->Release();
        n = sprintf(line, "fx diag:   VS b%d size %u (copy %d)", s2, bd.ByteWidth, got);
        if (got == 1 && data && s2 > 0) {
            const float* f = (const float*)data; int m = (int)(size / 4); if (m > 40) m = 40;
            for (int k = 0; k < m; ++k) n += sprintf(line + n, "%s%.3g", k % 4 ? " " : " | ", f[k]);
        }
        Log("%s", line);
    }
}
static bool GameSkip(ID3D11DeviceContext* ctx, const DrawCall& d)
{
    int w = -1;   // (2.2.0-dev.152: each timed)
    HKT(49, if (SsBeforeGameDraw(ctx, d)) w = 0);
    if (w < 0) HKT(50, if (SunSpriteSkip(ctx)) w = 1);
    if (w < 0) HKT(51, if (KlVfxSkip(ctx)) w = 2);
    if (w < 0) HKT(52, if (PhotoHudSkip(ctx)) w = 3);
    if (w < 0 && g_enabled && Immediate(ctx) && (g_lampHaloN || g_lampBeamN)) { int fxd = LampFxOf(g_lastPS); if (fxd == 1 || fxd == 2) FxDiag(ctx, d, fxd); }   // (dev.221)
    if (w < 0) HKT(53, if (GameLightSkip(ctx)) w = 4);
    if (w < 0) HKT(54, if (DbgSkip(ctx)) w = 5);
    if (!g_enabled && g_offUntil && w >= 0) ++g_offN[w];
    return w >= 0;
}
static void OffNoteSwaps()
{
    if (g_enabled || !g_offUntil) return;
    ++g_offN[15];
    if (g_srSlot >= 0) ++g_offN[6];
    if (g_aiSlot >= 0 || g_aiSrvSlot >= 0) ++g_offN[7];
    if (g_vgSlot >= 0) ++g_offN[8];
    if (g_nlSlot >= 0) ++g_offN[9];
    if (g_lmSavedSlot >= 0) ++g_offN[10];
    if (g_klSlot >= 0 || g_crSlot >= 0 || g_gfSlot >= 0 || g_bdSwapped) ++g_offN[11];
}
static void OffWatchTick()
{
    static bool was = true;
    static DWORD next;
    DWORD now = GetTickCount();
    if (was && !g_enabled) { g_offUntil = now + 3100; next = now + 1000; memset(g_offN, 0, sizeof(g_offN)); }
    was = g_enabled;
    if (!g_offUntil) return;
    if (g_enabled || (LONG)(now - g_offUntil) > 0) { g_offUntil = 0; return; }
    if ((LONG)(now - next) < 0) return;
    next = now + 1000;
    Log("mod off: the last second's game draws %u: still skipped: sun-shadow %u, sun sprite %u, glass vfx %u, photo hud %u, game lamps %u, debug %u;"
        " hidden by the world editor %u; our constants in: sky refl / baked %u, baked x %u, roads %u, near lights %u; lightmap black %u; other swaps %u",
        g_offN[15], g_offN[0], g_offN[1], g_offN[2], g_offN[3], g_offN[4], g_offN[5], g_offN[12], g_offN[6], g_offN[7], g_offN[8], g_offN[9], g_offN[10], g_offN[11]);
    memset(g_offN, 0, sizeof(g_offN));
}

static void STDMETHODCALLTYPE HkDraw(ID3D11DeviceContext* ctx, UINT count, UINT start)
{
    REC_GUARD("HkDraw");
    DrawScope scope(ctx);   // (1.65: the draw's answers cached)
    HtScope ht(HT_DRAWOURS, HT_DRAW, false, ctx != g_immCtx ? 1u : g_hkOn ? 16u : 0u);   // (2.2.0-dev.438: every 16th draw timed)
    DrawCall d = { DK_DRAW, count, start, 0, 0, 0 };
    int we = WE_DRAW;
    if (g_cbsOn) HKT(55, we = WeBefore(ctx, d));   // the world editor: hidden / moved objects
    if (we == WE_SKIP) { if (!g_enabled && g_offUntil) ++g_offN[12]; if (g_weCopyFrom) WeCopiesDraw(ctx, d); return; }
    bool timed = BeforeDraw(ctx, d);
    bool skip = GameSkip(ctx, d);   // (2.2.0-dev.138: which, counted with the mod off)
    if (!SplitGameDraw(ctx, skip, d) && !skip) HT_CALL(ht, oDrawNext(ctx, count, start));   // (1.99: the split view: both halves)
    AfterDraw(ctx, d, timed);
    if (g_cbsOn) HKT(56, { unsigned long long cf = g_weCopyFrom; WeEnd(ctx, d, we); g_weCopyFrom = cf; if (cf) WeCopiesDraw(ctx, d); });
}

static void STDMETHODCALLTYPE HkDrawIndexed(ID3D11DeviceContext* ctx, UINT count, UINT start, INT base)
{
    REC_GUARD("IdxDraw");
    DrawScope scope(ctx);   // (1.65: the draw's answers cached)
    HtScope ht(HT_DRAWOURS, HT_DRAW, false, ctx != g_immCtx ? 1u : g_hkOn ? 16u : 0u);   // (2.2.0-dev.438: every 16th draw timed)
    DrawCall d = { DK_INDEXED, count, start, 0, 0, base };
    int we = WE_DRAW;
    if (g_cbsOn) HKT(55, we = WeBefore(ctx, d));   // the world editor: hidden / moved objects
    if (we == WE_SKIP) { if (!g_enabled && g_offUntil) ++g_offN[12]; if (g_weCopyFrom) WeCopiesDraw(ctx, d); return; }
    if (we == WE_SPLIT) { WeSplitDraw(ctx, d); return; }
    bool timed = BeforeDraw(ctx, d);
    bool skip = GameSkip(ctx, d);   // (2.2.0-dev.138: which, counted with the mod off)
    if (!SplitGameDraw(ctx, skip, d) && !skip) HT_CALL(ht, oDrawIndexedNext(ctx, count, start, base));   // (1.99: the split view: both halves)
    AfterDraw(ctx, d, timed);
    if (g_cbsOn) HKT(56, { unsigned long long cf = g_weCopyFrom; WeEnd(ctx, d, we); g_weCopyFrom = cf; if (cf) WeCopiesDraw(ctx, d); });
}

static void STDMETHODCALLTYPE HkDrawInstanced(ID3D11DeviceContext* ctx, UINT count, UINT inst, UINT start, UINT startInst)
{
    DrawScope scope(ctx);   // (1.65: the draw's answers cached)
    HtScope ht(HT_DRAWOURS, HT_DRAW, false, ctx != g_immCtx ? 1u : g_hkOn ? 16u : 0u);   // (2.2.0-dev.438: every 16th draw timed)
    DrawCall d = { DK_INSTANCED, count, inst, start, startInst, 0 };
    int we = WE_DRAW;
    if (g_cbsOn) HKT(55, we = WeBefore(ctx, d));   // the world editor: hidden / moved objects
    if (we == WE_SKIP) { if (!g_enabled && g_offUntil) ++g_offN[12]; if (g_weCopyFrom) WeCopiesDraw(ctx, d); return; }
    bool timed = BeforeDraw(ctx, d);
    bool skip = GameSkip(ctx, d);   // (2.2.0-dev.138: which, counted with the mod off)
    if (!SplitGameDraw(ctx, skip, d) && !skip) HT_CALL(ht, oDrawInstanced(ctx, count, inst, start, startInst));   // (1.99: the split view: both halves)
    AfterDraw(ctx, d, timed);
    if (g_cbsOn) HKT(56, { unsigned long long cf = g_weCopyFrom; WeEnd(ctx, d, we); g_weCopyFrom = cf; if (cf) WeCopiesDraw(ctx, d); });
}

static void STDMETHODCALLTYPE HkDrawIndexedInstanced(ID3D11DeviceContext* ctx, UINT count, UINT inst, UINT start, INT base, UINT startInst)
{
    DrawScope scope(ctx);   // (1.65: the draw's answers cached)
    HtScope ht(HT_DRAWOURS, HT_DRAW, false, ctx != g_immCtx ? 1u : g_hkOn ? 16u : 0u);   // (2.2.0-dev.438: every 16th draw timed)
    DrawCall d = { DK_INDEXED_INSTANCED, count, inst, start, startInst, base };
    int we = WE_DRAW;
    if (g_cbsOn) HKT(55, we = WeBefore(ctx, d));   // the world editor: hidden / moved objects
    if (we == WE_SKIP) { if (!g_enabled && g_offUntil) ++g_offN[12]; if (g_weCopyFrom) WeCopiesDraw(ctx, d); return; }
    bool timed = BeforeDraw(ctx, d);
    bool skip = GameSkip(ctx, d);   // (2.2.0-dev.138: which, counted with the mod off)
    if (!SplitGameDraw(ctx, skip, d) && !skip) HT_CALL(ht, oDrawIndexedInstanced(ctx, count, inst, start, base, startInst));   // (1.99: the split view: both halves)
    AfterDraw(ctx, d, timed);
    if (g_cbsOn) HKT(56, { unsigned long long cf = g_weCopyFrom; WeEnd(ctx, d, we); g_weCopyFrom = cf; if (cf) WeCopiesDraw(ctx, d); });
}

typedef void(STDMETHODCALLTYPE* DrawAutoFn)(ID3D11DeviceContext*);
typedef void(STDMETHODCALLTYPE* DrawIndirectFn)(ID3D11DeviceContext*, ID3D11Buffer*, UINT);
typedef void(STDMETHODCALLTYPE* ExecListFn)(ID3D11DeviceContext*, ID3D11CommandList*, BOOL);
static DrawAutoFn oDrawAuto;
static DrawIndirectFn oDrawIdxIndirect, oDrawInstIndirect;
static ExecListFn oExecList;
// 1.82b (hitch.inc): the game's asks for its queries' results and its flushes, timed
typedef HRESULT(STDMETHODCALLTYPE* GetDataFn)(ID3D11DeviceContext*, ID3D11Asynchronous*, void*, UINT, UINT);
typedef void(STDMETHODCALLTYPE* FlushFn)(ID3D11DeviceContext*);
static GetDataFn oGetData;
static FlushFn oFlush;
static HRESULT STDMETHODCALLTYPE HkGetData(ID3D11DeviceContext* ctx, ID3D11Asynchronous* a, void* d, UINT n, UINT f) { HtScope ht(HT_QUERY, -1, false); return oGetData(ctx, a, d, n, f); }
static void STDMETHODCALLTYPE HkFlush(ID3D11DeviceContext* ctx) { HtScope ht(HT_FLUSH, -1, false); oFlush(ctx); }
static void STDMETHODCALLTYPE HkDrawAuto(ID3D11DeviceContext* ctx) { InterlockedIncrement(&g_drawCnt[4]); if (g_tracing) Trace("DrawAuto", ctx, 0); oDrawAuto(ctx); }
static void STDMETHODCALLTYPE HkDrawIdxIndirect(ID3D11DeviceContext* ctx, ID3D11Buffer* b, UINT o) { InterlockedIncrement(&g_drawCnt[5]); if (g_tracing) Trace("DrawIndexedInstancedIndirect", ctx, b); oDrawIdxIndirect(ctx, b, o); }
static void STDMETHODCALLTYPE HkDrawInstIndirect(ID3D11DeviceContext* ctx, ID3D11Buffer* b, UINT o) { InterlockedIncrement(&g_drawCnt[6]); if (g_tracing) Trace("DrawInstancedIndirect", ctx, b); oDrawInstIndirect(ctx, b, o); }
static void STDMETHODCALLTYPE HkExecList(ID3D11DeviceContext* ctx, ID3D11CommandList* l, BOOL r) { InterlockedIncrement(&g_drawCnt[7]); oExecList(ctx, l, r); if (ctx == g_immCtx) { RtGenNew(); if (!r) g_curVs = 0; } }
static void STDMETHODCALLTYPE HkVSSetShader(ID3D11DeviceContext* ctx, ID3D11VertexShader* vs, ID3D11ClassInstance* const* ci, UINT n)   // 2.2.0-dev.437
{
    if (ctx == g_immCtx) { g_curVs = vs; g_vsKnown = true; }
    oVSSetShader(ctx, vs, ci, n);
}
// 2.2.0-dev.153: the targets' number (g_rtGen)
typedef void (STDMETHODCALLTYPE *OMSetRTFn)(ID3D11DeviceContext*, UINT, ID3D11RenderTargetView* const*, ID3D11DepthStencilView*);
typedef void (STDMETHODCALLTYPE *OMSetRTUAVFn)(ID3D11DeviceContext*, UINT, ID3D11RenderTargetView* const*, ID3D11DepthStencilView*, UINT, UINT, ID3D11UnorderedAccessView* const*, const UINT*);
typedef void (STDMETHODCALLTYPE *ClearStateFn)(ID3D11DeviceContext*);
static OMSetRTFn oOMSetRT;
static OMSetRTUAVFn oOMSetRTUAV;
static ClearStateFn oClearState;
static void ScnNote(ID3D11RenderTargetView* v)   // (2.2.0-dev.155: the G-buffer's size, NFS13Fix's scaled scene)
{
    static ID3D11RenderTargetView* last;
    static UINT lw, lh;
    if (v != last) {
        lw = lh = 0; last = v;
        ID3D11Resource* r = 0; v->GetResource(&r);
        ID3D11Texture2D* t = 0;
        if (r) { r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t); r->Release(); }
        if (t) { D3D11_TEXTURE2D_DESC td; t->GetDesc(&td); lw = td.Width; lh = td.Height; t->Release(); }
    }
    if (!lw || !lh || !g_bbW || !g_bbH || lw * 3 < g_bbW) return;
    // (2.2.0-dev.164: no aspect test: NFS13Fix's borderless back buffer is the monitor's (5120x1440 for a 2560x1440 game))
    if (lh * 3 < g_bbH) return;
    if (lw > g_scnFrameW) { g_scnFrameW = lw; g_scnFrameH = lh; }
}
static void STDMETHODCALLTYPE HkOMSetRT(ID3D11DeviceContext* ctx, UINT n, ID3D11RenderTargetView* const* v, ID3D11DepthStencilView* d)
{
    REC_GUARD("Targets");
    if (ctx == g_immCtx && !g_omOurs) RtNoteGame(n, v, d);   // (2.2.0-dev.434: remembered; was ++g_rtGen)
    if (g_fix13 && ctx == g_immCtx && n >= 3 && v && v[0] && v[1] && v[2] && d) ScnNote(v[0]);
    oOMSetRT(ctx, n, v, d);
}
static void STDMETHODCALLTYPE HkOMSetRTUAV(ID3D11DeviceContext* ctx, UINT n, ID3D11RenderTargetView* const* v, ID3D11DepthStencilView* d, UINT us, UINT un, ID3D11UnorderedAccessView* const* uv, const UINT* ui)
{
    if (ctx == g_immCtx) RtGenNew();
    oOMSetRTUAV(ctx, n, v, d, us, un, uv, ui);
}
static void STDMETHODCALLTYPE HkClearState(ID3D11DeviceContext* ctx)
{
    if (ctx == g_immCtx) { RtGenNew(); g_curVs = 0; }
    oClearState(ctx);
}

// ---------------------------------------------------------------- overlay

static ID3D11Texture2D* g_textTex;
static ID3D11ShaderResourceView* g_textSrv;
static ID3D11RenderTargetView* g_bbRtv;
static ID3D11Texture2D* g_bbTex;
static const int kTextW = 1400, kTextH = 960;   // (dev.35: wider, two columns)
static bool g_textDirty = true;
static bool g_textNew;   // (the text texture just made: drawn whatever the text)
static DWORD g_nextStats;

#include "worldedit.inc"
#include "bench.inc"
#include "lamptour.inc"   // 2.2.0-dev.512: the lamp shadow tour (Shift+F3)
#include "profiles.inc"   // 2.2.0-dev.468: settings profiles
#include "lang.inc"
#include "menu.inc"
#include "menuui.inc"   // 2.2.0-dev.335: the menu in windows
#include "lampgraph.inc"   // 2.2.0-dev.428: the lamp count graph (LampGraph 712)
#include "lampplace.inc"   // 2.2.0-dev.409: lamps by sample (Ctrl+M)
#include "photo.inc"    // 2.2.0: the photo mode (DroneCam's free camera)
#include "mblur.inc"    // 2.2.0-dev.529: our motion blur in the game's MB pass's place

// dev.35: the menu's height as UpdateText draws it (two columns side by side)
static int MenuTextHeight()
{
    int y = 6, yL = 0, yR = 0, cur = 0;
    for (int i = 0; i < g_mlN; ++i) {
        const MLine& L = g_ml[i];
        if (L.col != cur) {
            if (cur == 0) yL = yR = y; else if (cur == 1) yL = y; else yR = y;
            y = L.col == 0 ? (yL > yR ? yL : yR) : L.col == 1 ? yL : yR;
            cur = L.col;
        }
        y += L.bar ? 20 : L.n ? 19 : 9;
    }
    if (cur) { if (cur == 1) yL = y; else yR = y; y = yL > yR ? yL : yR; }
    return y;
}

static void UpdateText(ID3D11DeviceContext* ctx)
{
    if (!g_textTex) {
        D3D11_TEXTURE2D_DESC d = {};
        d.Width = kTextW; d.Height = kTextH; d.MipLevels = 1; d.ArraySize = 1;
        d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1;
        d.Usage = D3D11_USAGE_DYNAMIC; d.BindFlags = D3D11_BIND_SHADER_RESOURCE; d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_textTex))) return;
        g_dev->CreateShaderResourceView(g_textTex, 0, &g_textSrv);
        g_textNew = true;
    }
    if (g_menuStyle) { UiUpdate(ctx); return; }   // 2.2.0-dev.335 (menuui.inc)
    // dev.34: an open section's window shrinks until the menu (and the help under it) fits the text texture
    g_menuWin = 40;
    BuildMenu();
    for (int tries = 0; tries < 8 && g_menuWin > 6; ++tries) {
        int h = MenuTextHeight();
        if (h <= kTextH - 18) break;
        int less = (h - (kTextH - 18)) / 19 + 1;
        g_menuWin = g_menuWin - less > 6 ? g_menuWin - less : 6;
        BuildMenu();
    }
    {   // 1.65: drawn (GDI) and uploaded (3.7 MB) only when the text changed: it was every 500 ms while the menu shows
        unsigned h = 2166136261u ^ (unsigned)g_mlN;
        for (int i = 0; i < g_mlN; ++i)
            for (int k = 0; k < g_ml[i].n; ++k) {
                for (const char* c = g_ml[i].s[k].t; *c; ++c) h = (h ^ (unsigned char)*c) * 16777619u;
                h = (h ^ (unsigned)g_ml[i].s[k].c) * 16777619u;
            }
        if (g_p[285].v > 0.5f) for (int q = 287; q <= 289; ++q) { float v = g_p[q].v; unsigned u; memcpy(&u, &v, 4); h = (h ^ u) * 16777619u; }   // (the colour strips)
        static unsigned last;
        static bool had;
        if (had && h == last && !g_textNew) return;
        had = true; last = h; g_textNew = false;
    }
    HDC dc = CreateCompatibleDC(0);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = kTextW; bi.bmiHeader.biHeight = -kTextH; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void* bits = 0;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, 0, 0);
    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    HFONT font = CreateFontA(17, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, FIXED_PITCH, "Consolas");
    HFONT bold = CreateFontA(17, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, FIXED_PITCH, "Consolas");
    // dev.33: the icons and sliders (Consolas has none of them); each piece in it takes whole character cells
    HFONT sym = CreateFontW(17, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI Symbol");
    HGDIOBJ oldFont = SelectObject(dc, font);
    SIZE cellSz = { 9, 17 };
    GetTextExtentPoint32W(dc, L"0", 1, &cellSz);
    int cell = cellSz.cx > 0 ? cellSz.cx : 9;
    memset(bits, 0, kTextW * kTextH * 4);
    SetBkMode(dc, TRANSPARENT);
    int y = 6, used = 0;
    int colX = 10 + 66 * cell, yL = 0, yR = 0, cur = 0;   // dev.35: the right column's x; each column's own y
    for (int i = 0; i < g_mlN; ++i) {
        const MLine& L = g_ml[i];
        if (L.col != cur) {
            if (cur == 0) yL = yR = y; else if (cur == 1) yL = y; else yR = y;
            y = L.col == 0 ? (yL > yR ? yL : yR) : L.col == 1 ? yL : yR;
            cur = L.col;
        }
        if (y >= kTextH - 18) continue;
        int x = L.col == 2 ? colX : 10;
        if (L.bar) {   // 1.98c: the finish's colour strip (hue / brightness / saturation) and an arrow at the value
            GdiFlush();
            const int bx = x + 54, bw = 360, bh = 9;
            float hue = g_p[287].v, br = g_p[288].v * 0.01f, sa = g_p[289].v;
            auto hc = [](float t, float* c) { for (int j = 0; j < 3; ++j) { float f = t + (j == 0 ? 0.0f : j == 1 ? 2.0f / 3 : 1.0f / 3); f -= floorf(f);
                float v = fabsf(f * 6 - 3) - 1; c[j] = v < 0 ? 0 : v > 1 ? 1 : v; } };
            auto tint = [](float* c, float s, float b) { float l = 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2];
                for (int j = 0; j < 3; ++j) { c[j] = (l + (c[j] - l) * s) * b; c[j] = c[j] > 1 ? 1 : c[j]; } };
            const Param& P = g_p[L.bar];
            float at = (P.v - P.mn) / (P.mx - P.mn);
            for (int xx = 0; xx < bw; ++xx) {
                float t = (xx + 0.5f) / bw, c[3];
                if (L.bar == 287) { if (xx < 14) c[0] = c[1] = c[2] = 0.55f; else hc(t, c); }   // (its first piece: 0, the car's own)
                else {
                    if (hue > 0.001f) hc(hue, c); else c[0] = c[1] = c[2] = 1;
                    if (L.bar == 288) tint(c, sa, (P.mn + t * (P.mx - P.mn)) * 0.01f);
                    else tint(c, t, br);
                }
                unsigned px = ((unsigned)(c[0] * 255) << 16) | ((unsigned)(c[1] * 255) << 8) | (unsigned)(c[2] * 255) | 0x010101;
                for (int yy = 0; yy < bh; ++yy) ((unsigned*)bits)[(y + 3 + yy) * kTextW + bx + xx] = px;
            }
            int ax = bx + (int)(at * (bw - 1) + 0.5f);
            for (int r = 0; r < 5; ++r)   // the arrow: a white triangle under the strip pointing up at the value
                for (int dx = -r; dx <= r; ++dx) {
                    int xx = ax + dx, yy = y + 3 + bh + 1 + r;
                    if (xx >= 0 && xx < kTextW && yy < kTextH) ((unsigned*)bits)[yy * kTextW + xx] = 0xffffff;
                }
            if (bx + bw + 8 > used) used = bx + bw + 8;
            y += bh + 11;
            continue;
        }
        if (L.hl) {   // dev.33: the selected row's bar
            RECT r = { x - 6, y - 1, L.col == 1 ? colX - 12 : kTextW, y + 18 };
            HBRUSH br = CreateSolidBrush(C_HL);
            FillRect(dc, &r, br);
            DeleteObject(br);
        }
        for (int k = 0; k < L.n; ++k) {
            bool strong = L.s[k].f == 1 || L.s[k].c == C_GROUP || L.s[k].c == C_OBJ || L.s[k].c == C_ON || L.s[k].c == C_OFF || (i == 0 && k == 0);
            bool mark = L.s[k].f == 3;   // (2.2.0-dev.117: the settings' marks: one cell, centred)
            bool isSym = L.s[k].f == 2 || mark;
            SelectObject(dc, isSym ? sym : strong ? bold : font);
            SetTextColor(dc, L.s[k].c);
            wchar_t w[256];   // (dev.33: UTF-8 -> UTF-16: Cyrillic, symbols)
            int n = MultiByteToWideChar(CP_UTF8, 0, L.s[k].t, -1, w, 256) - 1;
            if (n < 0) n = 0;
            SIZE sz;
            GetTextExtentPoint32W(dc, w, n, &sz);
            TextOutW(dc, mark ? x + (cell - sz.cx) / 2 : x, isSym ? y - 1 : y, w, n);
            x += mark ? cell : isSym ? (sz.cx + cell - 1) / cell * cell : sz.cx;
            if (x > used) used = x;
        }
        y += L.n ? 19 : 9;   // empty lines are short gaps between the blocks
    }
    if (cur) { if (cur == 1) yL = y; else yR = y; y = yL > yR ? yL : yR; }
    if (y > kTextH) y = kTextH;
    GdiFlush();
    int panelW = used + 12 < kTextW ? used + 12 : kTextW, panelH = y + 6 < kTextH ? y + 6 : kTextH;
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(ctx->Map(g_textTex, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
        for (int yy = 0; yy < kTextH; ++yy) {
            unsigned* srcp = (unsigned*)bits + yy * kTextW;
            unsigned* dst = (unsigned*)((char*)m.pData + yy * m.RowPitch);
            for (int x = 0; x < kTextW; ++x) {
                if (x >= panelW || yy >= panelH) { dst[x] = 0; continue; }   // nothing outside the panel
                unsigned c = srcp[x] & 0xffffff;
                unsigned r = (c >> 16) & 255, g = (c >> 8) & 255, bl = c & 255;
                unsigned mx = r > g ? r : g; if (bl > mx) mx = bl;
                unsigned a = 165 + mx * 90 / 255;   // coloured text on a dark translucent panel
                dst[x] = (a << 24) | c;
            }
        }
        ctx->Unmap(g_textTex, 0);
    }
    SelectObject(dc, oldFont);
    SelectObject(dc, oldBmp);
    DeleteObject(font);
    DeleteObject(bold);
    DeleteObject(sym);
    DeleteObject(bmp);
    DeleteDC(dc);
}

static void DrawOverlay(IDXGISwapChain* sc, ID3D11DeviceContext* ctx)
{
    ID3D11Texture2D* bb = 0;
    if (FAILED(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&bb)) || !bb) {
        static bool said; if (!said) { said = true; Log("overlay: GetBuffer failed"); }
        return;
    }
    static bool first = true;
    if (first) { first = false; Log("overlay: first draw, back buffer %p", bb); }
    if (bb != g_bbTex || !g_bbRtv) {
        if (g_bbRtv) { g_bbRtv->Release(); g_bbRtv = 0; }
        g_dev->CreateRenderTargetView(bb, 0, &g_bbRtv);
        g_bbTex = bb;
    }
    if (g_textDirty) { UpdateText(ctx); g_textDirty = false; }
    if (!g_bbRtv || !g_textSrv || !g_vsText || !g_psText) {
        static bool said;
        if (!said) { said = true; Log("overlay: missing rtv %p text %p vs %p ps %p", g_bbRtv, g_textSrv, g_vsText, g_psText); }
        bb->Release();
        return;
    }

    // save
    ID3D11RenderTargetView* sRtv = 0; ID3D11DepthStencilView* sDsv = 0;
    ctx->OMGetRenderTargets(1, &sRtv, &sDsv);
    D3D11_VIEWPORT sVp[16]; UINT nVp = 16;
    ctx->RSGetViewports(&nVp, sVp);
    ID3D11VertexShader* sVs = 0; ID3D11PixelShader* sPs = 0;
    ctx->VSGetShader(&sVs, 0, 0); ctx->PSGetShader(&sPs, 0, 0);
    ID3D11InputLayout* sIl = 0; ctx->IAGetInputLayout(&sIl);
    D3D11_PRIMITIVE_TOPOLOGY sTop; ctx->IAGetPrimitiveTopology(&sTop);
    ID3D11BlendState* sBl = 0; FLOAT sBf[4]; UINT sBm; ctx->OMGetBlendState(&sBl, sBf, &sBm);
    ID3D11DepthStencilState* sDs = 0; UINT sRef; ctx->OMGetDepthStencilState(&sDs, &sRef);
    ID3D11RasterizerState* sRs = 0; ctx->RSGetState(&sRs);
    ID3D11ShaderResourceView* sSrv = 0; ctx->PSGetShaderResources(0, 1, &sSrv);
    ID3D11SamplerState* sSmp = 0; ctx->PSGetSamplers(0, 1, &sSmp);
    ID3D11Buffer* sCb = 0; ctx->VSGetConstantBuffers(13, 1, &sCb);

    D3D11_TEXTURE2D_DESC bd; bb->GetDesc(&bd);
    float rect[4] = { -1.0f + 24.0f * 2 / bd.Width, 1.0f - 24.0f * 2 / bd.Height, kTextW * 2.0f / bd.Width, kTextH * 2.0f / bd.Height };
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(ctx->Map(g_cbText, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, rect, 16); ctx->Unmap(g_cbText, 0); }
    D3D11_VIEWPORT vp = { 0, 0, (float)bd.Width, (float)bd.Height, 0, 1 };
    OmSet(ctx, 1, &g_bbRtv, 0);
    ctx->RSSetViewports(1, &vp);
    ctx->VSSetShader(g_vsText, 0, 0);
    oPSSetShader(ctx, g_psText, 0, 0);
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx->OMSetBlendState(g_blendAlpha, 0, 0xffffffff);
    ctx->OMSetDepthStencilState(0, 0);
    ctx->RSSetState(g_rsNoCull);
    ctx->PSSetShaderResources(0, 1, &g_textSrv);
    PsSmp(ctx, 0, 1, &g_sText);
    ctx->VSSetConstantBuffers(13, 1, &g_cbText);
    if (g_enabled && g_p[P_SUN_DEBUG].v > 0.5f) { SunDbgDraw(ctx, (float)bd.Width / bd.Height); ctx->PSSetShaderResources(0, 1, &g_textSrv); }   // the sun's paths (sunshadow.inc)
    if (g_edOvReady && g_viewR == 24 && g_edOv.srv) {   // 2.2.0-dev.418: the lamp editor's gizmo over everything (the bloom, the glare)
        const float full[4] = { -1, 1, 2, 2 };
        if (SUCCEEDED(ctx->Map(g_cbText, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, full, 16); ctx->Unmap(g_cbText, 0); }
        ctx->PSSetShaderResources(0, 1, &g_edOv.srv);
        oDraw(ctx, 4, 0);
        if (SUCCEEDED(ctx->Map(g_cbText, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, rect, 16); ctx->Unmap(g_cbText, 0); }
        ctx->PSSetShaderResources(0, 1, &g_textSrv);
    }
    g_edOvReady = false;
    if (g_overlay && g_menuStyle) { float ur[4]; UiMainRect(bd.Width, bd.Height, ur); UiCb(ctx, ur); oDraw(ctx, 4, 0); UiDrawBottom(ctx, bd.Width, bd.Height); }   // 2.2.0-dev.335
    else if (g_overlay) oDraw(ctx, 4, 0);
    PhotoPanelDraw(ctx, bd.Width, bd.Height);   // 2.2.0 (photo.inc)

    // restore
    OmSet(ctx, 1, &sRtv, sDsv);
    ctx->RSSetViewports(nVp, sVp);
    ctx->VSSetShader(sVs, 0, 0);
    oPSSetShader(ctx, sPs, 0, 0);
    ctx->IASetInputLayout(sIl);
    ctx->IASetPrimitiveTopology(sTop);
    ctx->OMSetBlendState(sBl, sBf, sBm);
    ctx->OMSetDepthStencilState(sDs, sRef);
    ctx->RSSetState(sRs);
    ctx->PSSetShaderResources(0, 1, &sSrv);
    PsSmp(ctx, 0, 1, &sSmp);
    ctx->VSSetConstantBuffers(13, 1, &sCb);
    ID3D11DeviceChild* rel[] = { sRtv, sDsv, sVs, sPs, sIl, sBl, sDs, sRs, sSrv, sSmp, sCb };
    for (int i = 0; i < (int)(sizeof(rel) / sizeof(rel[0])); ++i) if (rel[i]) rel[i]->Release();
    bb->Release();
}

// ---------------------------------------------------------------- keys

static bool g_down[256];
static DWORD g_repeatAt[256];
static int g_nameEdit = -1;   // 2.2.0-dev.47: a group's name being typed (its index): the keys go to it   // (g_gpOpen: menu.inc)

static bool Pressed(int vk, bool repeat)
{
    bool d = (GetAsyncKeyState(vk) & 0x8000) != 0;
    DWORD now = GetTickCount();
    bool fire = false;
    if (d && !g_down[vk]) { fire = true; g_repeatAt[vk] = now + 350; }
    else if (d && repeat && (LONG)(now - g_repeatAt[vk]) >= 0) { fire = true; g_repeatAt[vk] = now + 60; }
    g_down[vk] = d;
    return fire && g_nameEdit < 0 && !g_gpOpen && !g_tlOpen && !g_profTyping;
}

static bool OurWindowActive()
{
    HWND w = GetForegroundWindow();
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    return pid == GetCurrentProcessId();
}

// 2.2.0-dev.47: lamp groups made in the game: Ctrl+G a new group from the selected lamp, Ctrl+R its group's new name
// (typed: letters, digits, Space / - = _, Backspace, Enter done, Esc as it was)
static char g_nameBuf[32], g_nameWas[32];
static bool g_nameDown[256];
static bool g_nameTpl;   // 2.2.0-dev.54: the name typed is a template's (g_nameEdit its index)
static bool g_nameSmp;   // 2.2.0-dev.414: a lamp sample's (lampplace.inc)
static void NameMsg()
{
    sprintf(g_lampMsg, "%s NAME: %s_   (type; Enter done, Esc keeps \"%s\")", g_nameSmp ? "SAMPLE" : g_nameTpl ? "TEMPLATE" : "GROUP", g_nameBuf, g_nameWas);
}
static void NameEditStart(int gi)
{
    if (gi < 0 || gi >= g_presetCount) return;
    g_nameEdit = gi;
    g_nameTpl = false;
    strncpy(g_nameBuf, g_presets[gi].name, 31); g_nameBuf[31] = 0;   // (2.2.0-dev.150: its name to edit)
    strcpy(g_nameWas, g_presets[gi].name);
    for (int k = 0; k < 256; ++k) g_nameDown[k] = (GetAsyncKeyState(k) & 0x8000) != 0;   // (the keys held now do not type)
    NameMsg();
}
static void SmpNameStart(int s)   // 2.2.0-dev.414: a lamp sample's name (the placement window, Enter on "sample")
{
    if (s < 0 || s >= g_bsN) return;
    g_nameEdit = s; g_nameSmp = true; g_nameTpl = false;
    strncpy(g_nameBuf, g_bs[s].name, 31); g_nameBuf[31] = 0;
    strcpy(g_nameWas, g_bs[s].name);
    for (int k = 0; k < 256; ++k) g_nameDown[k] = (GetAsyncKeyState(k) & 0x8000) != 0;
    NameMsg();
}
static bool NameEditTick()
{
    if (g_nameEdit < 0) return false;
    if (g_nameEdit >= (g_nameSmp ? g_bsN : g_nameTpl ? g_tplCount : g_presetCount)) { g_nameEdit = -1; g_nameSmp = false; return false; }
    bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
    for (int vk = 8; vk < 256; ++vk) {
        bool d = (GetAsyncKeyState(vk) & 0x8000) != 0, fire = d && !g_nameDown[vk];
        g_nameDown[vk] = d;
        if (!fire) continue;
        size_t n = strlen(g_nameBuf);
        char ch = 0;
        if (vk >= 'A' && vk <= 'Z') ch = (char)(shift ? vk : vk - 'A' + 'a');
        else if (vk >= '0' && vk <= '9') ch = (char)vk;
        else if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) ch = (char)('0' + vk - VK_NUMPAD0);
        else if (vk == VK_SPACE || vk == VK_OEM_MINUS || vk == VK_SUBTRACT) ch = '_';
        if (ch && n < 31) { g_nameBuf[n] = ch; g_nameBuf[n + 1] = 0; }
        else if (vk == VK_BACK && n) g_nameBuf[n - 1] = 0;
        else if ((vk == VK_RETURN || vk == VK_ESCAPE) && g_nameSmp) {   // 2.2.0-dev.414: a sample's
            LpSample& S = g_bs[g_nameEdit];
            if (vk == VK_RETURN && g_nameBuf[0]) strcpy(S.name, g_nameBuf);
            LpSave();
            sprintf(g_lampMsg, "sample %d: \"%s\" (%d lamps)", g_nameEdit + 1, S.name, LpLampCount(g_nameEdit));
            Log("lamp samples: sample %d named %s", g_nameEdit + 1, S.name);
            g_nameEdit = -1; g_nameSmp = false;
            for (int k = 0; k < 256; ++k) g_down[k] = (GetAsyncKeyState(k) & 0x8000) != 0;
            return true;
        }
        else if ((vk == VK_RETURN || vk == VK_ESCAPE) && g_nameTpl) {   // 2.2.0-dev.54: a template's
            Template& T = g_tpl[g_nameEdit];
            if (vk == VK_RETURN && g_nameBuf[0]) { strcpy(T.name, g_nameBuf); strcpy(g_tplLastName, g_nameBuf); }
            TplSave();
            int mk, mn;
            TplMember(g_nameEdit, &mk, &mn);   // (2.2.0-dev.149: a name already used: one more of that set)
            if (mn > 1) sprintf(g_lampMsg, "template \"%s\" #%d of %d (%d lamps from it)", T.name, mk, mn, TplLampCount(g_nameEdit));
            else sprintf(g_lampMsg, "template %d: \"%s\" (%d lamps from it)", g_nameEdit + 1, T.name, TplLampCount(g_nameEdit));
            Log("lamp templates: template %d named %s", g_nameEdit + 1, T.name);
            g_nameEdit = -1; g_nameTpl = false;
            for (int k = 0; k < 256; ++k) g_down[k] = g_tlDown[k] = (GetAsyncKeyState(k) & 0x8000) != 0;
            return true;
        }
        else if (vk == VK_RETURN || vk == VK_ESCAPE) {
            Preset& P = g_presets[g_nameEdit];
            if (vk == VK_RETURN && g_nameBuf[0]) strcpy(P.name, g_nameBuf);
            PresetsSave();
            sprintf(g_lampMsg, "group %d: \"%s\" (%d lamps)", g_nameEdit + 1, P.name, GroupSize(g_nameEdit));
            Log("lamp groups: group %d named %s", g_nameEdit + 1, P.name);
            g_nameEdit = -1;
            for (int k = 0; k < 256; ++k) g_down[k] = (GetAsyncKeyState(k) & 0x8000) != 0;
            return true;
        }
        else continue;
        NameMsg();
    }
    return true;
}
static void GroupNew()
{
    if (g_lampSel < 0 || g_lampSel >= g_mapCount) { strcpy(g_lampMsg, "new group (Ctrl+G): select a lamp first"); return; }
    if (g_presetCount >= kMaxGroups) { sprintf(g_lampMsg, "new group: there are %d groups already (the most)", kMaxGroups); return; }
    UndoPush("new group");
    g_undoLastWhat[0] = 0;
    MapLamp& M = g_map[g_lampSel];
    Preset P;
    memset(&P, 0, sizeof(P));
    if (M.group >= 0 && M.group < g_presetCount) P = g_presets[M.group];   // its group's colour, power, radius
    else { SelLoad(); P.hue = g_selHue; P.sat = g_selSat; P.power = g_selPow; P.on = 1; P.radius = 0; P.reach = 0; P.glow = 1; P.prio = 2; }
    P.set = 0;
    int gi = g_presetCount;
    for (int k = gi + 1; ; ++k) {   // a free name
        sprintf(P.name, "group_%d", k);
        bool used = false;
        for (int q = 0; q < g_presetCount; ++q) used |= !strcmp(g_presets[q].name, P.name);
        if (!used) break;
    }
    g_presets[gi] = P;
    ++g_presetCount;
    M.group = gi;
    GroupPut(g_lampSel, GS_ALL & ~GS_BRK);   // (its cone, shape, glow, channel: the group's; 2.2.0-dev.365: breakable only once set in the window)
    for (int k = 0; k < g_mapCount; ++k)   // 2.2.0-dev.48: the other selected lamps in it too
        if (g_map[k].multi && k != g_lampSel) { if (g_map[k].group < 0) LampColour(g_map[k], g_map[k].c); g_map[k].group = gi; GroupTake(g_map[k]); }
    g_p[P_LG].v = (float)gi;
    g_presetReload = true;
    MapSave();
    SelLoad();
    LampColour(M, g_newLamp.c); g_newLamp.group = gi; g_newLamp.valid = 1;   // (the next new lamp: in it)
    Log("lamp groups: new group %d from lamp %d", gi + 1, g_lampSel + 1);
    NameEditStart(gi);
}

// 2.2.0-dev.48: the group list (Ctrl+G): all the groups at once, typed letters find them; Enter puts the selected
// lamp(s) in the one under the cursor, Ctrl+N a new group, Ctrl+R renames, Ctrl+D (twice) deletes, Esc closes
static bool g_gpDown[256];   // (g_gpOpen, g_gpCur, g_gpFilter: menu.inc)
static int g_gpDelAsk = -2;
static bool GpMatch(int g)
{
    if (!g_gpFilter[0]) return true;
    const char* n = g < 0 ? "custom" : g_presets[g].name;
    char a[40]; int k = 0;
    for (; n[k] && k < 39; ++k) a[k] = (char)tolower((unsigned char)n[k]);
    a[k] = 0;
    return strstr(a, g_gpFilter) != 0;
}
static int GpList(int* out)   // the groups shown, in order (-1 = custom)
{
    int n = 0;
    for (int g = -1; g < g_presetCount; ++g) if (GpMatch(g)) out[n++] = g;
    return n;
}
static void GpOpen(bool on)
{
    g_gpOpen = on;
    g_gpFilter[0] = 0;
    g_gpDelAsk = -2;
    if (on) {
        g_gpCur = g_lampSel >= 0 && g_lampSel < g_mapCount ? g_map[g_lampSel].group : (int)(g_p[P_LG].v + 0.5f);
        for (int k = 0; k < 256; ++k) g_gpDown[k] = (GetAsyncKeyState(k) & 0x8000) != 0;
        strcpy(g_lampMsg, "group list: type to find, arrows move, Enter puts the lamp(s) in, Esc closes");
    } else for (int k = 0; k < 256; ++k) g_down[k] = (GetAsyncKeyState(k) & 0x8000) != 0;
}
static void GroupDelete(int g)
{
    if (g < 0 || g >= g_presetCount) return;
    char name[32];
    strcpy(name, g_presets[g].name);
    int n = 0;
    for (int k = 0; k < g_mapCount; ++k) {
        MapLamp& M = g_map[k];
        if (M.group == g) { LampColour(M, M.c); M.group = -1; ++n; }   // (its lamps keep their colour, as custom)
        else if (M.group > g) --M.group;
    }
    memmove(&g_presets[g], &g_presets[g + 1], (g_presetCount - g - 1) * sizeof(Preset));
    --g_presetCount;
    if (g_newLamp.group == g) g_newLamp.group = -1; else if (g_newLamp.group > g) --g_newLamp.group;
    int lg = (int)(g_p[P_LG].v + 0.5f);
    g_p[P_LG].v = (float)(lg > g ? lg - 1 : lg >= g_presetCount ? g_presetCount - 1 : lg);
    for (int i = 0; i < g_undoN; ++i) SnapFree(g_undo[i]);   // (the undo steps knew the old group numbers)
    for (int i = 0; i < g_redoN; ++i) SnapFree(g_redo[i]);
    g_undoN = g_redoN = 0;
    g_presetReload = true;
    PresetsSave();
    MapSave();
    SelLoad();
    sprintf(g_lampMsg, "group \"%s\" deleted: its %d lamps are custom now (their colour kept; no undo)", name, n);
    Log("lamp groups: %s deleted", name);
}
static bool GroupPickTick()
{
    if (!g_gpOpen) return false;
    if (g_viewR != 24) { GpOpen(false); return false; }
    bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    int list[kMaxGroups + 2], n = GpList(list);
    int pos = 0;
    for (int i = 0; i < n; ++i) if (list[i] == g_gpCur) pos = i;
    for (int vk = 8; vk < 256; ++vk) {
        bool d = (GetAsyncKeyState(vk) & 0x8000) != 0, fire = d && !g_gpDown[vk];
        g_gpDown[vk] = d;
        if (!fire || vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL || vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT) continue;
        size_t fl = strlen(g_gpFilter);
        if (ctrl) {
            if (vk == 'G') { GpOpen(false); strcpy(g_lampMsg, "group list closed"); return true; }
            if (vk == 'N') { GroupNew(); g_gpCur = g_lampSel >= 0 ? g_map[g_lampSel].group : g_gpCur; g_gpFilter[0] = 0; return true; }
            if (vk == 'R' && g_gpCur >= 0) { NameEditStart(g_gpCur); return true; }
            if (vk == 'D' && g_gpCur >= 0) {
                if (g_gpDelAsk != g_gpCur) { g_gpDelAsk = g_gpCur; sprintf(g_lampMsg, "delete group \"%s\" (%d lamps)? Ctrl+D again", g_presets[g_gpCur].name, GroupSize(g_gpCur)); }
                else { GroupDelete(g_gpCur); g_gpDelAsk = -2; g_gpCur = -1; }
                return true;
            }
            continue;
        }
        if (vk == VK_ESCAPE) { if (fl) g_gpFilter[0] = 0; else { GpOpen(false); strcpy(g_lampMsg, "group list closed"); } return true; }
        if (vk == VK_RETURN) {
            if (g_lampSel < 0 || g_lampSel >= g_mapCount) { strcpy(g_lampMsg, "select a lamp first (click it; Ctrl+click: more)"); return true; }
            UndoPush("lamps to a group");
            g_undoLastWhat[0] = 0;
            int cnt = 0;
            for (int k = 0; k < g_mapCount; ++k) {
                if (k != g_lampSel && !g_map[k].multi) continue;
                MapLamp& M = g_map[k];
                if (g_gpCur < 0 && M.group >= 0) LampColour(M, M.c);   // (to custom: the colour it had)
                M.group = g_gpCur;
                GroupTake(M);
                ++cnt;
            }
            if (g_gpCur >= 0) g_p[P_LG].v = (float)g_gpCur;
            g_presetReload = true;
            MapSave();
            SelLoad();
            LampColour(g_map[g_lampSel], g_newLamp.c); g_newLamp.group = g_gpCur; g_newLamp.valid = 1;
            sprintf(g_lampMsg, "%d lamp(s) put in %s", cnt, g_gpCur < 0 ? "custom (own colour)" : g_presets[g_gpCur].name);
            GpOpen(false);
            return true;
        }
        int np = pos;
        if (vk == VK_LEFT) np = pos - 1;
        else if (vk == VK_RIGHT) np = pos + 1;
        else if (vk == VK_UP) np = pos - 3;
        else if (vk == VK_DOWN) np = pos + 3;
        else if (vk == VK_PRIOR) np = pos - 15;
        else if (vk == VK_NEXT) np = pos + 15;
        else if (vk == VK_HOME) np = 0;
        else if (vk == VK_END) np = n - 1;
        else {
            char ch = 0;
            if (vk >= 'A' && vk <= 'Z') ch = (char)(vk - 'A' + 'a');
            else if (vk >= '0' && vk <= '9') ch = (char)vk;
            else if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) ch = (char)('0' + vk - VK_NUMPAD0);
            else if (vk == VK_SPACE || vk == VK_OEM_MINUS || vk == VK_SUBTRACT) ch = '_';
            if (ch && fl < 30) { g_gpFilter[fl] = ch; g_gpFilter[fl + 1] = 0; }
            else if (vk == VK_BACK && fl) g_gpFilter[fl - 1] = 0;
            else continue;
            n = GpList(list);
            if (n) g_gpCur = list[0];
            pos = 0;
            continue;
        }
        if (n) { np = np < 0 ? 0 : np >= n ? n - 1 : np; pos = np; g_gpCur = list[np]; }
    }
    return true;
}

// 2.2.0-dev.54: the template list (Ctrl+H in the lamp editor): every post template, its lamps on the map; arrows move,
// Enter selects all its lamps, Ctrl+R renames, Ctrl+D (twice) deletes it keeping its lamps, Ctrl+X (twice) deletes it
// and its lamps, Esc closes
static int g_tlAsk = -2, g_tlAskKind;
static void TlOpen(bool on)
{
    g_tlOpen = on;
    g_tlAsk = -2;
    if (on) {
        if (g_gpOpen) GpOpen(false);
        g_tlCur = g_lampSel >= 0 && g_lampSel < g_mapCount && g_map[g_lampSel].tpl >= 0 ? g_map[g_lampSel].tpl : g_tlCur;
        if (g_tlCur < 0 || g_tlCur >= g_tplCount) g_tlCur = 0;
        for (int k = 0; k < 256; ++k) g_tlDown[k] = (GetAsyncKeyState(k) & 0x8000) != 0;
        strcpy(g_lampMsg, g_tplCount ? "template list: arrows move, Enter selects its lamps, Esc closes" : "template list: none yet (select a lamp tied to a post, Shift+H)");
    } else for (int k = 0; k < 256; ++k) g_down[k] = (GetAsyncKeyState(k) & 0x8000) != 0;
}
static void TplDelete(int t, bool lamps)
{
    if (t < 0 || t >= g_tplCount) return;
    char name[32];
    strcpy(name, g_tpl[t].name);
    int gone = 0, kept = 0, w = 0;
    for (int k = 0; k < g_mapCount; ++k) {
        MapLamp M = g_map[k];
        if (M.tpl == t) { if (lamps) { ++gone; continue; } M.tpl = -1; ++kept; }
        else if (M.tpl > t) --M.tpl;
        g_map[w++] = M;
    }
    g_mapCount = w;
    if (gone) { g_lampSel = -1; g_tgtDel = -1; MultiClear(); }
    memmove(&g_tpl[t], &g_tpl[t + 1], (g_tplCount - t - 1) * sizeof(Template));
    --g_tplCount;
    g_autoCopyN = 0; g_autoSeenN = 0;   // (their template numbers)
    for (int i = 0; i < g_undoN; ++i) SnapFree(g_undo[i]);   // (the undo steps knew the old lamps / template numbers)
    for (int i = 0; i < g_redoN; ++i) SnapFree(g_redo[i]);
    g_undoN = g_redoN = 0;
    TplSave();
    MapSave();
    if (lamps) sprintf(g_lampMsg, "template \"%s\" deleted with its %d lamps (no undo)", name, gone);
    else sprintf(g_lampMsg, "template \"%s\" deleted: its %d lamps stay (no new ones on its posts; no undo)", name, kept);
    Log("lamp templates: %s", g_lampMsg);
}
// 2.2.0-dev.150: to the first template of the set before / after (Ctrl or Shift + I/O)
static void TlSetStep(int dir)
{
    static int ord[kTplMax];
    int n = TplOrder(ord), at = 0;
    for (int q = 0; q < n; ++q) if (ord[q] == g_tlCur) at = q;
    int q = at;
    if (dir > 0) { while (q < n && TplSameSet(ord[q], g_tlCur)) ++q; if (q >= n) return; }
    else {
        while (q > 0 && TplSameSet(ord[q], g_tlCur)) --q;   // into the set before (or stays at 0)
        if (TplSameSet(ord[q], g_tlCur)) return;
        while (q > 0 && TplSameSet(ord[q - 1], ord[q])) --q;   // its first
    }
    g_tlCur = ord[q]; g_tlAsk = -2;
}
static bool TplListTick()
{
    if (!g_tlOpen) return false;
    if (g_viewR != 24) { TlOpen(false); return false; }
    bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    bool shiftL = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
    for (int vk = 8; vk < 256; ++vk) {
        bool d = (GetAsyncKeyState(vk) & 0x8000) != 0, fire = d && !g_tlDown[vk];
        g_tlDown[vk] = d;
        if (!fire || vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL || vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT) continue;
        bool has = g_tlCur >= 0 && g_tlCur < g_tplCount;
        if (ctrl) {
            if (vk == 'H') { TlOpen(false); strcpy(g_lampMsg, "template list closed"); return true; }
            if ((vk == 'I' || vk == 'O') && g_tplCount) { TlSetStep(vk == 'O' ? 1 : -1); return true; }   // (2.2.0-dev.150)
            if (vk == 'U' && has) {   // (2.2.0-dev.149) the selected lamp's settings into it
                if (g_lampSel >= 0 && g_lampSel < g_mapCount) TplTakeLamp(g_tlCur, g_map[g_lampSel]);
                else strcpy(g_lampMsg, "template: select a lamp first (its settings go into the template)");
                return true;
            }
            if (vk == 'R' && has) {
                g_nameEdit = g_tlCur; g_nameTpl = true; strcpy(g_nameWas, g_tpl[g_tlCur].name);
                strncpy(g_nameBuf, g_tpl[g_tlCur].name, 31); g_nameBuf[31] = 0;   // (2.2.0-dev.150)
                for (int k = 0; k < 256; ++k) g_nameDown[k] = (GetAsyncKeyState(k) & 0x8000) != 0;
                NameMsg();
                return true;
            }
            if ((vk == 'D' || vk == 'X') && has) {
                int kind = vk == 'X' ? 1 : 0, n = TplLampCount(g_tlCur);
                if (g_tlAsk != g_tlCur || g_tlAskKind != kind) {
                    g_tlAsk = g_tlCur; g_tlAskKind = kind;
                    if (kind) sprintf(g_lampMsg, "delete template \"%s\" AND its %d lamps? Ctrl+X again (no undo)", g_tpl[g_tlCur].name, n);
                    else sprintf(g_lampMsg, "delete template \"%s\", keeping its %d lamps? Ctrl+D again", g_tpl[g_tlCur].name, n);
                } else {
                    TplDelete(g_tlCur, kind == 1);
                    g_tlAsk = -2;
                    if (g_tlCur >= g_tplCount) g_tlCur = g_tplCount - 1;
                }
                return true;
            }
            continue;
        }
        if (vk == VK_ESCAPE) { TlOpen(false); strcpy(g_lampMsg, "template list closed"); return true; }
        if (vk == VK_RETURN && has) {   // all its lamps selected (the nearest one the main; dev.150: Shift: the set's)
            MultiClear();
            int n = 0, best = -1;
            float bd = 1e30f;
            for (int k = 0; k < g_mapCount; ++k) {
                if (g_map[k].tpl < 0 || g_map[k].tpl >= g_tplCount) continue;
                if (shiftL ? !TplSameSet(g_map[k].tpl, g_tlCur) : g_map[k].tpl != g_tlCur) continue;
                g_map[k].multi = 1; ++n;
                float dd = g_camKnown ? Dist2(g_map[k].p, g_cam[3]) : 0;
                if (dd < bd) { bd = dd; best = k; }
            }
            if (best >= 0) { g_lampSel = best; g_zoneSel = -1; SelLoad(); }
            sprintf(g_lampMsg, n ? "template \"%s\": its %d lamps selected (changes go to all of them)" : "template \"%s\": no lamps from it on the map yet", g_tpl[g_tlCur].name, n);
            TlOpen(false);
            return true;
        }
        if ((vk == VK_LEFT || vk == 'K' || vk == VK_RIGHT || vk == 'L') && has) {   // (2.2.0-dev.149) its lamps' group
            int g = g_tpl[g_tlCur].nb ? g_tpl[g_tlCur].b[0].group : -1;
            g += (vk == VK_RIGHT || vk == 'L') ? 1 : -1;
            if (g < -1) g = g_presetCount - 1;
            if (g >= g_presetCount) g = -1;
            if (shiftL) { for (int q = 0; q < g_tplCount; ++q) if (TplSameSet(q, g_tlCur)) TplSetGroup(q, g); }   // (2.2.0-dev.150: the set)
            else TplSetGroup(g_tlCur, g);
            continue;
        }
        // (2.2.0-dev.149: moved in the list's order: by name, a set's ones together)
        static int ord[kTplMax];
        int n = TplOrder(ord), at = 0;
        for (int q = 0; q < n; ++q) if (ord[q] == g_tlCur) at = q;
        if (shiftL && (vk == 'I' || vk == 'O')) { TlSetStep(vk == 'O' ? 1 : -1); continue; }   // (2.2.0-dev.150)
        int np = at;
        if (vk == VK_UP || vk == 'I') np = at - 1;   // (2.2.0-dev.55: I/O too)
        else if (vk == VK_DOWN || vk == 'O') np = at + 1;
        else if (vk == VK_HOME) np = 0;
        else if (vk == VK_END) np = n - 1;
        else continue;
        if (n) { np = np < 0 ? 0 : np >= n ? n - 1 : np; g_tlCur = ord[np]; g_tlAsk = -2; }
    }
    return true;
}

// 2.2.0-dev.332: every section off = the mod off (Y): the same path, nothing of ours per draw or per frame. Before it the
// per-draw hooks still ran with all off (constants swapped x 1.00 on ~2000 draws, the car / paint masks, the game's
// lamps skipped, the shadow casters): ~2 ms CPU, ~1-3 ms GPU more than Y. Kept on while a tool or view needs our code.
static bool FxIdle()
{
    for (int s = 0; s < kSecN; ++s) if (SecOn(s)) return false;
    if (g_teOn || g_weOn || g_viewR != 0 || g_p[P_SUN_DEBUG].v > 0.5f) return false;   // (dev.333: the photo mode out: its HUD skip and panel need only g_userOn; its blur / DOF need the air pass, off with all off anyway)
    return true;
}
static void FxRefresh()
{
    static bool idleWas;
    bool idle = g_userOn && FxIdle();
    if (idle != idleWas) { idleWas = idle; Log("every section off: %s", idle ? "our code idle (as Y off)" : "our code back on"); }
    g_enabled = g_userOn && !idle && (!g_weOn || g_p[710].v > 0.5f);   // (the world editor: the effects off while editing, as before; 2.2.0-dev.422: WeKeepFx 710 keeps them)
}
static void Keys()
{
    if (!OurWindowActive()) return;
    {   // 2.2.0-dev.50: DroneCam's free camera held (no keys, mouse, zoom) while a name is typed or the group list is open
        static bool held;
        bool want = g_nameEdit >= 0 || g_gpOpen || g_tlOpen || g_profTyping;
        if (want != held) { held = want; DcHoldFn h = DcHold(); if (h) h(want ? 1 : 0); }
    }
    {   // 2.2.0-dev.469: a profile's name typed (profiles.inc): no other key works till Enter / Esc
        char pm[200] = "";
        bool typing = ProfTypeTick(pm);
        if (pm[0]) strcpy(g_lampMsg, pm);
        if (typing) { for (int k = 0; k < 256; ++k) g_down[k] = (GetAsyncKeyState(k) & 0x8000) != 0; return; }
    }
    if (g_tplNameAsk >= 0 && g_tplNameAsk < g_tplCount && g_nameEdit < 0) {   // 2.2.0-dev.54: a template just made: its name
        g_nameEdit = g_tplNameAsk; g_nameTpl = true; strcpy(g_nameWas, g_tpl[g_nameEdit].name);
        // (2.2.0-dev.150: a new one starts with the name typed last: Enter puts it into that set)
        strncpy(g_nameBuf, g_tplLastName[0] ? g_tplLastName : g_tpl[g_nameEdit].name, 31); g_nameBuf[31] = 0;
        for (int k = 0; k < 256; ++k) g_nameDown[k] = (GetAsyncKeyState(k) & 0x8000) != 0;
        NameMsg();
    }
    g_tplNameAsk = -1;
    if (NameEditTick()) return;   // 2.2.0-dev.47: a group's name being typed
    if (GroupPickTick()) return;  // 2.2.0-dev.48: the group list
    if (TplListTick()) return;    // 2.2.0-dev.54: the template list
    if (LpTick()) return;         // 2.2.0-dev.409: the placement window (I/O/K/L/Enter while it is open)
    bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
    bool changed = false;
    // 2.2.0-dev.453: the author's aliases 2 = Y, 3 = Ctrl+J (top row): dev builds only (build with /DNL_DEV_KEYS);
    // 2.2.0-dev.513: out of the release
#ifdef NL_DEV_KEYS
    bool alias2 = Pressed('2', false), alias3 = Pressed('3', false);
#else
    const bool alias2 = false, alias3 = false;
#endif
    if (!(GetAsyncKeyState(VK_CONTROL) & 0x8000) && (Pressed('Y', false) || (alias2 && !shift))) { g_userOn = !g_userOn; changed = true; Log("NewLook %s", g_userOn ? "on" : "off"); }
    // 2.2.0-dev.335: F1 the keys panel, F3 the lamp editor (dev.336: was F2, DroneCam uses it) in / out (Esc out too, held back from the game then)
    if (Pressed(VK_F1, false) && g_overlay) { g_keysHelp = !g_keysHelp; changed = true; }
    if (shift && Pressed(VK_F3, false)) { if (g_ltOn) LtStop("by Shift+F3"); else LtStart(); changed = true; }   // 2.2.0-dev.512 (lamptour.inc)
    else if (Pressed(VK_F3, false)) { MenuLampMode(g_view != 24 || !g_overlay); changed = true; Log("menu: lamp editor %s (F3)", g_view == 24 ? "in" : "out"); }
    if (Pressed(VK_ESCAPE, false) && g_view == 24 && g_overlay && g_menuStyle) { MenuLampMode(false); changed = true; Log("menu: lamp editor out (Esc)"); }
    // bench (bench.inc): Ctrl+B the quick one (sections, day / night / rain); Shift+B the selected setting; Ctrl+Shift+B
    // the pass profile (1.98b); B (with or without them) stops a run. (1.96b: B alone left to the game; the old run over
    // every effect taken off the keys)
    {
        bool ctl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0, running = g_benchPhase >= 0 || g_qbPhase >= 0 || g_ppPhase >= 0;
        if ((running || ctl || shift) && !((shift || ctl) && g_viewR == 24) && Pressed('B', false)) {   // (2.2.0-dev.51: Ctrl+B in the lamp editor: breakable)
            if (g_benchPhase >= 0) BenchStop();
            else if (g_qbPhase >= 0) QbStop("stopped");
            else if (g_ppPhase >= 0) PpStop("stopped");
            else if (g_viewPicker || g_viewR == 24) {}
            else if (ctl && shift) PpStart();
            else if (ctl) QbStart();
            else BenchStart(false, SelIdx());
            changed = true;
        }
    }
    if (shift && (GetAsyncKeyState(VK_CONTROL) & 0x8000) && Pressed('W', false)) { InterlockedExchange(&g_wxNextReq, 1); changed = true; }   // 2.2.0-dev.371: the next weather now
    if (TvOn() && !shift && Pressed('N', false)) { InterlockedExchange(&g_tvReroute, 1); changed = true; }   // dev.58z5: the aimed car's turn changed
    {   // dev.58z7: the traffic editor
        bool c2 = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
        if (c2 && !shift && !g_phOn && Pressed('T', false)) {   // (2.2.0: T rolls the photo camera)
            g_teOn = !g_teOn;
            if (g_teOn && g_weOn) WeToggle();
            // dev.58z8: the mod's looks off while editing (every section; the paths and the camera record stay), back after
            static float secWas[kSecN]; static bool secKept;
            if (g_teOn) { for (int s = 0; s < kSecN; ++s) { secWas[s] = g_p[SecP(s)].v; if (s != S_TIME) g_p[SecP(s)].v = 0; } secKept = true; SecEnforce(); }   // (dev.58z9: the clock kept)
            else if (secKept) { for (int s = 0; s < kSecN; ++s) g_p[SecP(s)].v = secWas[s]; secKept = false; SecEnforce(); }
            strcpy(g_lampMsg, g_teOn ? "TRAFFIC EDITOR: LMB lane end, then lane start = a link; RMB/Del on a link: off; G car, G road: its way; N its turn; Ctrl+Z undo; Ctrl+T close"
                                     : "traffic editor closed");
            Log("traffic editor %s", g_teOn ? "open" : "closed");
            changed = true;
        }
        if (g_teOn && c2 && Pressed('Z', false)) { InterlockedExchange(&g_tcKey, 4); changed = true; }
    }
    if (TvOn() && !shift) {   // dev.58z6: G a car's way to a point, M a new link between lanes (Ctrl: let go / take off)
        bool c2 = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
        if (Pressed('G', false)) { InterlockedExchange(&g_tcKey, c2 ? 2 : 1); changed = true; }
        if (Pressed('M', false)) { InterlockedExchange(&g_tcKey, c2 ? 4 : 3); changed = true; }
        if (Pressed('F', false)) { InterlockedExchange(&g_tcMark, 1); changed = true; }   // dev.58z19: the aimed car's story to the log
        if (Pressed(VK_DELETE, false) && !g_weOn) { InterlockedExchange(&g_tcKey, 5); changed = true; }
    }
    if (!g_phOn && Pressed('X', false) && shift && !g_pickReq) { g_pickReq = 1; strcpy(g_lampMsg, "texture pick: the material at the screen centre..."); changed = true; }
    if (!g_phOn && Pressed('T', false) && shift) { g_recon = 1; strcpy(g_lampMsg, "shadow research: one frame logged (recon: lines)"); changed = true; }
    if (Pressed('U', false)) {
        if (shift) { g_captureReq = 1; g_frameTrace = 1; g_crDumpReq = 1; InterlockedExchange(&g_lampMapReq, 1); Log("capture requested"); }   // (2.2.0-dev.186: + the lamps' map)
        else { MenuTabNext(); changed = true; }   // (2.2.0-dev.304: the menu's tabs; the view list is one)
    }
    { bool was = g_viewPicker; int t = g_menuTab; MenuTabSync(); if (t != g_menuTab || was != g_viewPicker) changed = true; }
    if (g_viewPicker) {   // the view list takes I/O (the view changes at once)
        bool up = Pressed('I', true), down = Pressed('O', true);
        if (up || down) {
            int pos = (ViewListPos() + (down ? 1 : kViewListCount - 1)) % kViewListCount;
            g_view = kViewList[pos].view;
            changed = true;
        }
    }
    bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    if ((ctrl && !shift && Pressed('J', false)) || (alias3 && !ctrl && !shift)) { WeToggle(); changed = true; }   // the world editor (worldedit.inc); J below sees no new press
    if (g_weOn && g_viewR != 24 && WeKeys(shift, ctrl)) changed = true;
    if (g_viewR == 24 && ctrl) {
        if (Pressed('G', false)) { GpOpen(true); changed = true; }
        if (Pressed('M', false)) { LpOpen(!g_bsOpen); changed = true; }   // 2.2.0-dev.409: lamps by sample
        if (Pressed('B', false) && g_lampSel >= 0 && g_lampSel < g_mapCount) {   // 2.2.0-dev.51: breakable on / off (the selected lamps)
            UndoPush("breakable");
            g_undoLastWhat[0] = 0;
            const MapLamp& S0 = g_map[g_lampSel];
            bool isB = LampShownBreakable(S0);   // (2.2.0-dev.80: as shown)
            unsigned char to = isB ? 2 : 1;   // (2 = never out, its post or not, no check at all; dev.264: untied ones too: 0 left LampZones on them)
            int n = 0;
            for (int k = 0; k < g_mapCount; ++k) if (k == g_lampSel || g_map[k].multi) { g_map[k].breakable = to; ++n; }
            MapSave();
            sprintf(g_lampMsg, "%d lamp(s) %s", n, to == 1 ? "BREAKABLE: out when the game's lamp there is knocked down" : "NOT BREAKABLE: never out (no checks: posts, the game's lamps, LampZones)");
            changed = true;
        }   // 2.2.0-dev.48: the group list (dev.47: a new group: Ctrl+N in it)
        int gE = g_lampSel >= 0 && g_lampSel < g_mapCount ? g_map[g_lampSel].group : -1;
        if (Pressed('E', false) && !shift && gE >= 0 && gE < g_presetCount) {   // 2.2.0-dev.264: a group's lamp: the group's (all its lamps; the user)
            Preset& P = g_presets[gE];
            bool to = P.on < 1.5f;
            P.on = to ? 2.0f : 1.0f;
            int n = 0;
            if (!to) for (int k = 0; k < g_mapCount; ++k) if (g_map[k].group == gE && g_map[k].always) { g_map[k].always = 0; ++n; }   // (back to the night: its own marks too)
            g_presetReload = true;
            PresetsSave();
            if (n) MapSave();
            g_lampAlwaysAny = g_lampAlwaysAny || to;
            sprintf(g_lampMsg, "group %s: %s", P.name, to ? "ALWAYS ON (all its lamps, by day too)" : "on at night (all its lamps)");
            Log("lamp groups: %s always on %d", P.name, to ? 1 : 0);
            changed = true;
        }
        else if (Pressed('E', false) && g_lampSel >= 0 && g_lampSel < g_mapCount) {   // 2.2.0-dev.213: always on / at night (the selected lamps; dev.264: Ctrl+Shift+E in a group)
            UndoPush("always on");
            g_undoLastWhat[0] = 0;
            unsigned char to = g_map[g_lampSel].always ? 0 : 1;
            int n = 0;
            for (int k = 0; k < g_mapCount; ++k) if (k == g_lampSel || g_map[k].multi) { g_map[k].always = to; ++n; }
            MapSave();
            g_lampAlwaysAny = g_lampAlwaysAny || to;
            sprintf(g_lampMsg, "%d lamp(s) %s", n, to ? "ALWAYS ON (by day too: tunnels)" : "on at night only");
            changed = true;
        }
        if (Pressed('A', false) && g_lampSel >= 0 && g_lampSel < g_mapCount) {   // 2.2.0-dev.48: all lamps of its group (custom: within 30 m)
            int g = g_map[g_lampSel].group, n = 0;
            for (int k = 0; k < g_mapCount; ++k) {
                bool in = g >= 0 ? g_map[k].group == g : g_map[k].group < 0 && Dist2(g_map[k].p, g_map[g_lampSel].p) < 30.0f * 30.0f;
                g_map[k].multi = in; n += in;
            }
            sprintf(g_lampMsg, "%d lamps selected (%s)", n, g >= 0 ? g_presets[g].name : "custom ones within 30 m");
            changed = true;
        }
        if (Pressed('R', false)) {
            int gi = g_lampSel >= 0 && g_lampSel < g_mapCount ? g_map[g_lampSel].group : (int)(g_p[P_LG].v + 0.5f);
            if (gi >= 0 && gi < g_presetCount) NameEditStart(gi); else strcpy(g_lampMsg, "rename (Ctrl+R): the lamp is custom, not in a group");
            changed = true;
        }
        if (Pressed('Z', false)) { UndoStep(false); changed = true; }
        if (Pressed('Y', false)) { UndoStep(true); changed = true; }
        if (Pressed('C', false)) {
            if (g_lampSel >= 0 && g_lampSel < g_mapCount) {
                const MapLamp& L = g_map[g_lampSel];
                memcpy(g_clip.c, L.c, 12); g_clip.group = L.group; g_clip.channel = L.channel; g_clip.valid = 1;
                g_clip.cone = L.cone; g_clip.aimYaw = L.aimYaw; g_clip.aimPitch = L.aimPitch; g_clip.width = L.width; g_clip.height = L.height;
                g_clip.glowSet = L.glowSet; g_clip.glow = L.glow; g_clip.glowR = L.glowR; g_clip.beam = L.beam; g_clip.halo = L.halo;
                g_clip.breakable = LampShownBreakable(L) ? 1 : 2; g_clip.always = L.always; g_clip.spill = L.spill; g_clip.rad = L.rad; g_clip.fit = L.fit; g_clip.blink = L.blink; g_clip.bOn = L.bOn; g_clip.bOff = L.bOff; g_clip.bIn = L.bIn; g_clip.bOut = L.bOut; g_clip.bPh = L.bPh;   // 2.2.0-dev.365 (dev.447: + its own radius) (as shown: auto "yes" pasted as yes)
                sprintf(g_lampMsg, "copied the settings of lamp %d (breakable %s, always on %s)", g_lampSel + 1, g_clip.breakable == 1 ? "yes" : "no", g_clip.always ? "yes" : "no");
            } else strcpy(g_lampMsg, "copy: select a lamp first");
            changed = true;
        }
        if (Pressed('V', false)) {
            if (!g_clip.valid) strcpy(g_lampMsg, "paste: copy a lamp first (Ctrl+C)");
            else if (g_lampSel < 0 || g_lampSel >= g_mapCount) strcpy(g_lampMsg, "paste: select a lamp first");
            else {
                UndoPush("paste lamp settings");
                g_undoLastWhat[0] = 0;
                float centre[3];
                memcpy(centre, g_map[g_lampSel].p, 12);
                int n = 0;
                for (int i = 0; i < g_mapCount; ++i) {
                    if (shift ? Dist2(g_map[i].p, centre) > 30.0f * 30.0f : i != g_lampSel && !g_map[i].multi) continue;   // (2.2.0-dev.48: + the selected)
                    memcpy(g_map[i].c, g_clip.c, 12); g_map[i].group = g_clip.group; g_map[i].channel = g_clip.channel;
                    g_map[i].cone = g_clip.cone; g_map[i].aimYaw = g_clip.aimYaw; g_map[i].aimPitch = g_clip.aimPitch; g_map[i].width = g_clip.width; g_map[i].height = g_clip.height;
                    g_map[i].glowSet = g_clip.glowSet; g_map[i].glow = g_clip.glow; g_map[i].glowR = g_clip.glowR; g_map[i].beam = g_clip.beam; g_map[i].halo = g_clip.halo;
                    g_map[i].breakable = (unsigned char)g_clip.breakable; g_map[i].always = (unsigned char)g_clip.always; g_map[i].spill = g_clip.spill; g_map[i].rad = g_clip.rad; g_map[i].fit = g_clip.fit; g_map[i].blink = (unsigned char)g_clip.blink; g_map[i].bOn = g_clip.bOn; g_map[i].bOff = g_clip.bOff; g_map[i].bIn = g_clip.bIn; g_map[i].bOut = g_clip.bOut; g_map[i].bPh = g_clip.bPh;   // (2.2.0-dev.365; dev.447: + its own radius)
                    ++n;
                }
                g_mapDirty = true;
                SelLoad();
                sprintf(g_lampMsg, "pasted the settings onto %d lamp(s)", n);
            }
            changed = true;
        }
    }
    bool lampEdit = g_viewR == 24 && g_lampSel >= 0;
    bool zoneEdit = g_viewR == 24 && g_zoneSel >= 0 && g_zoneSel < g_zoneCount;
    if (g_viewR == 24 && shift && Pressed('B', false)) { ZoneAddAtAim(); changed = true; }
    if (zoneEdit) {
        Zone& Z = g_zone[g_zoneSel];
        bool zi = Pressed('I', true), zo = Pressed('O', true), zk = Pressed('K', true), zl = Pressed('L', true);
        if (zi) g_zoneProp = (g_zoneProp + 5) % 6;
        if (zo) g_zoneProp = (g_zoneProp + 1) % 6;
        if (zk || zl) {
            UndoPush("zone values");
            float dir = zl ? 1.0f : -1.0f;
            if (g_zoneProp == 5) Z.channel = (Z.channel + (zl ? 1 : 15)) % 16;
            else if (g_zoneProp == 4) { Z.soft += dir * 0.5f; Z.soft = Z.soft < 0.25f ? 0.25f : Z.soft > 30 ? 30 : Z.soft; }
            else if (g_zoneProp < 3) { Z.h[g_zoneProp] += dir * 0.5f; if (Z.h[g_zoneProp] < 0.5f) Z.h[g_zoneProp] = 0.5f; }
            else Z.yaw = fmodf(Z.yaw + dir * 5 + 360, 360);
            g_zoneDirty = true;
        }
        if (Pressed(VK_DELETE, false)) {
            UndoPush("delete zone");
            g_zone[g_zoneSel] = g_zone[--g_zoneCount];
            g_zoneSel = -1;
            ZoneSave();
            strcpy(g_lampMsg, "zone deleted");
        }
        if (zi || zo || zk || zl) changed = true;
        lampEdit = false;   // I/O/K/L/Del were taken by the zone (a second Pressed() of the same key sees nothing)
    }
    if (Pressed('I', !shift)) {
        if (shift && !lampEdit && g_orderCount) MenuGroupStep(-1);   // (2.2.0-dev.14: the post template moved to Shift+H)   // 1.40: the group before (its first item; dev.335: as shown)
        else if (!shift) { if (lampEdit) g_lampProp = LampPropStep(g_lampProp, -1); else g_sel = (g_sel + g_orderCount - 1) % g_orderCount; }
        changed = true;
    }
    if (Pressed('O', !shift)) {
        if (shift && !lampEdit && g_orderCount) MenuGroupStep(1);   // (2.2.0-dev.14: tying to an object moved to Shift+N)   // 1.40: the group after (dev.335: as shown)
        else if (!shift) { if (lampEdit) g_lampProp = LampPropStep(g_lampProp, 1); else g_sel = (g_sel + 1) % g_orderCount; }
        changed = true;
    }
    bool k = Pressed('K', !shift), l = Pressed('L', !shift), j = Pressed('J', false);
    if (lampEdit && !shift && (k || l)) {   // the selected lamp's colour / power
        UndoPush("lamp values");
        float dir = l ? 1.0f : -1.0f;
        unsigned gsBits = 0;   // 2.2.0-dev.47: what goes to its group's lamps too (Ctrl held: this lamp only)
        MapLamp before = g_map[g_lampSel];   // (2.2.0-dev.48: for the other selected lamps)
        if (g_lampProp == 0) {   // custom (-1), then the groups
            int n = g_presetCount + 1;
            int gidx = (g_map[g_lampSel].group + 1 + (l ? 1 : n - 1)) % n - 1;
            g_map[g_lampSel].group = gidx;
            GroupTake(g_map[g_lampSel]);   // 2.2.0-dev.47: takes the group's settings (its place and aim kept)
            g_mapDirty = true;
            SelLoad();
            sprintf(g_lampMsg, "lamp %d: %s", g_lampSel + 1, gidx < 0 ? "custom" : g_presets[gidx].name);
        } else if (g_lampProp == 4) {   // zone channel 0..15
            int& ch = g_map[g_lampSel].channel;
            ch = (ch + (l ? 1 : 15)) % 16;
            gsBits = GS_CHAN;
            g_mapDirty = true;
            sprintf(g_lampMsg, "lamp %d: zone channel %d", g_lampSel + 1, ch);
        } else if (g_lampProp == 17) {   // 2.2.0-dev.365: breakable yes / no (as Ctrl+B; a group's lamp: the group and all its lamps, Ctrl: this one)
            MapLamp& M = g_map[g_lampSel];
            M.breakable = LampShownBreakable(M) ? 2 : 1;
            gsBits = GS_BRK;
            g_mapDirty = true;
            sprintf(g_lampMsg, "lamp %d: %s", g_lampSel + 1, M.breakable == 1 ? "BREAKABLE: out when knocked down" : "NOT BREAKABLE: never out");
        } else if (g_lampProp == 18) {   // 2.2.0-dev.365: always on (as Ctrl+E: a group's lamp: its group's; Ctrl: the lamp's own)
            MapLamp& M = g_map[g_lampSel];
            bool ctl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
            bool inG = M.group >= 0 && M.group < g_presetCount;
            if (inG && !ctl) {   // the group (and the selected lamps' groups; custom selected lamps: their own)
                bool to = g_presets[M.group].on < 1.5f;
                int ng = 0, nl = 0;
                bool did[kMaxGroups] = {};
                for (int k2 = 0; k2 < g_mapCount; ++k2) {
                    if (k2 != g_lampSel && !g_map[k2].multi) continue;
                    int g = g_map[k2].group;
                    if (g < 0 || g >= g_presetCount) { g_map[k2].always = to ? 1 : 0; ++nl; continue; }
                    if (did[g]) continue;
                    did[g] = true; ++ng;
                    g_presets[g].on = to ? 2.0f : 1.0f;
                    if (!to) for (int k3 = 0; k3 < g_mapCount; ++k3) if (g_map[k3].group == g) g_map[k3].always = 0;   // (back to the night: their own marks too)
                }
                g_presetReload = true;
                PresetsSave();
                Log("lamp groups: %s always on %d (+%d groups)", g_presets[M.group].name, to ? 1 : 0, ng - 1);
                sprintf(g_lampMsg, "group %s (%d lamps): %s", g_presets[M.group].name, GroupSize(M.group), to ? "ALWAYS ON (by day too)" : "on at night");
                if (ng > 1 || nl) sprintf(g_lampMsg + strlen(g_lampMsg), "  (+%d groups, %d custom lamps)", ng - 1, nl);
                g_lampAlwaysAny = g_lampAlwaysAny || to;
            } else {   // the lamp's own (and the selected ones')
                unsigned char to = M.always ? 0 : 1;
                int nl = 0;
                for (int k2 = 0; k2 < g_mapCount; ++k2) if (k2 == g_lampSel || g_map[k2].multi) { g_map[k2].always = to; ++nl; }
                g_lampAlwaysAny = g_lampAlwaysAny || to;
                sprintf(g_lampMsg, "%d lamp(s), their own: %s", nl, to ? "ALWAYS ON (by day too)" : "on at night");
                if (inG && !to && g_presets[M.group].on > 1.5f) strcat(g_lampMsg, "  (its group is still always on: K/L without Ctrl)");
            }
            g_mapDirty = true;
        } else if (g_lampProp == 19) {   // 2.2.0-dev.413: a spot's light outside its cone, 5 % steps (a group's lamp: the group's; Ctrl: this one)
            MapLamp& M = g_map[g_lampSel];
            M.spill = SpillStep(M.spill, l);   // (2.2.0-dev.447: steps, fine near 0: 0.2 0.5 1 1.5 2 3 4 5 6 8 10 ..)
            gsBits = GS_SPILL;
            g_mapDirty = true;
            if (M.cone > 0) sprintf(g_lampMsg, "lamp %d: %g %% of its light outside the cone (0 = only the cone, 100 = all round)", g_lampSel + 1, M.spill);
            else sprintf(g_lampMsg, "lamp %d: %g %% outside the cone (no cone now: lights all round)", g_lampSel + 1, M.spill);
        } else if (g_lampProp >= 20 && g_lampProp <= 25) {   // 2.2.0-dev.450: blinking (this lamp and the selected ones)
            MapLamp& M = g_map[g_lampSel];
            if (g_lampProp == 20) {
                M.blink = l ? 1 : 0;
                if (M.blink && M.bOn <= 0 && M.bOff <= 0) { M.bOn = 0.5f; M.bOff = 0.5f; M.bIn = 0.1f; M.bOut = 0.1f; M.bPh = 0; }
            } else {
                if (!M.blink) { M.blink = 1; if (M.bOn <= 0 && M.bOff <= 0) { M.bOn = 0.5f; M.bOff = 0.5f; M.bIn = 0.1f; M.bOut = 0.1f; } }
                float& v = g_lampProp == 21 ? M.bOn : g_lampProp == 22 ? M.bOff : g_lampProp == 23 ? M.bIn : g_lampProp == 24 ? M.bOut : M.bPh;
                v = BlinkStep(v, l, g_lampProp >= 23 || g_lampProp == 22);
            }
            g_mapDirty = true;
            if (g_lampProp <= 24) gsBits = GS_BLINK;   // (2.2.0-dev.451: its group's lamps too, Ctrl: this one; the shift each lamp's own)
            if (M.blink) sprintf(g_lampMsg, "lamp %d: blinking: lit %g s, dark %g s, fade in %g s, fade out %g s, shift %g s", g_lampSel + 1, M.bOn, M.bOff, M.bIn, M.bOut, M.bPh);
            else sprintf(g_lampMsg, "lamp %d: blinking off", g_lampSel + 1);
        } else if (g_lampProp == 14) {   // 2.2.0-dev.65: its own shadow fitting (0 = LampShadowFitting)
            MapLamp& M = g_map[g_lampSel];
            float v = M.fit > 0 ? M.fit : g_p[464].v;
            v += dir * 0.05f;
            M.fit = v < 0.049f ? 0 : v > 3 ? 3 : floorf(v * 20 + 0.5f) / 20;   // (below 0.05: 0, LampShadowFitting again)
            gsBits = GS_FIT;   // 2.2.0-dev.67: its group's lamps too (Ctrl held: this lamp only)
            g_mapDirty = true;
            if (M.fit > 0) sprintf(g_lampMsg, "lamp %d: shadow fitting %.2f m (nothing nearer the lamp casts; K below 0.05: LampShadowFitting)", g_lampSel + 1, M.fit);
            else sprintf(g_lampMsg, "lamp %d: shadow fitting: LampShadowFitting (%.2f m)", g_lampSel + 1, g_p[464].v);
        } else if (g_lampProp == 16) {   // 2.2.0-dev.431: its group's light radius (LampGroupRadius; 0 = the Lamps' radius), 1 m steps
            MapLamp& M = g_map[g_lampSel];
            // 2.2.0-dev.447: the lamp's own radius (and the selected ones'): Ctrl, a custom lamp, or one with its own already;
            // below 1 m: none again (its group's / the Lamps')
            bool ctlR = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
            bool inGR = M.group >= 0 && M.group < g_presetCount;
            if (!inGR || ctlR || M.rad > 0) {
                float base = inGR && g_presets[M.group].radius > 0 ? g_presets[M.group].radius : g_p[P_LAMP_RADIUS].v;
                float v = (M.rad > 0 ? M.rad : base) + dir;
                float nr = v < 0.5f ? 0 : v < 1 ? 1 : v > 150 ? 150 : floorf(v + 0.5f);
                if (M.rad <= 0 && nr <= 0) nr = 1;
                int nl = 0;
                for (int k2 = 0; k2 < g_mapCount; ++k2) if (k2 == g_lampSel || g_map[k2].multi) { g_map[k2].rad = nr; ++nl; }
                LampRadMaxCalc();
                g_mapDirty = true;
                if (nr > 0) sprintf(g_lampMsg, "%d lamp(s): their own light radius %.0f m (K below 1 m: %s again)", nl, nr, inGR ? "the group's" : "the Lamps'");
                else sprintf(g_lampMsg, "%d lamp(s): light radius: %s (%.0f m)", nl, inGR ? "the group's" : "the Lamps'", base);
            } else if (M.group >= 0 && M.group < g_presetCount) {
                Preset& P = g_presets[M.group];
                float v = P.radius > 0 ? P.radius : g_p[P_LAMP_RADIUS].v;
                v += dir;
                bool lampsR = v <= 0.5f || (P.radius <= 0 && fabsf(v - g_p[P_LAMP_RADIUS].v) < 0.01f);
                P.radius = lampsR ? 0 : v < 1 ? 1 : v > 150 ? 150 : floorf(v + 0.5f);
                PresetsSave();
                g_presetReload = true;
                if (P.radius > 0) sprintf(g_lampMsg, "group %s (%d lamps): light radius %.0f m", P.name, GroupSize(M.group), P.radius);
                else sprintf(g_lampMsg, "group %s (%d lamps): light radius: the Lamps' (%.0f m)", P.name, GroupSize(M.group), g_p[P_LAMP_RADIUS].v);
            } else sprintf(g_lampMsg, "lamp %d: a custom lamp: the Lamps' radius (%.0f m); put it in a group for its own", g_lampSel + 1, g_p[P_LAMP_RADIUS].v);
        } else if (g_lampProp == 15) {   // 2.2.0-dev.87: priority (dev.431: static shadows out of the window)
            MapLamp& M = g_map[g_lampSel];
            bool pr = g_lampProp == 15;
            signed char& v = pr ? M.prio : M.stat;
            bool ctl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
            if (M.group >= 0 && M.group < g_presetCount && v < 0 && !ctl) {   // the group's (all its lamps; Ctrl: this lamp's own)
                Preset& P = g_presets[M.group];
                if (pr) { P.prio += dir; P.prio = P.prio < 0 ? 0 : P.prio > 5 ? 5 : P.prio; }
                else P.stat = P.stat > 0.5f ? 0.0f : 1.0f;
                PresetsSave();
                g_presetReload = true;
                sprintf(g_lampMsg, "group %s (%d lamps): priority %.0f, static shadows %s   (Ctrl+K/L: this lamp's own)", P.name, GroupSize(M.group), P.prio, P.stat > 0.5f ? "on" : "off");
            } else {
                int mx = pr ? 5 : 1, x = v + (int)dir;
                x = x < -1 ? mx : x > mx ? -1 : x;   // (-1: the group's again)
                v = (signed char)x;
                g_mapDirty = true;
                if (pr) sprintf(g_lampMsg, x < 0 ? "lamp %d: priority: the group's" : "lamp %d: priority %d (its own)", g_lampSel + 1, x);
                else sprintf(g_lampMsg, x < 0 ? "lamp %d: static shadows: the group's" : "lamp %d: static shadows %s (its own)", g_lampSel + 1, x > 0 ? "on" : "off");
            }
        } else if (g_lampProp >= 12) {   // 2.2.0-dev.44: its own cone / halo in the air
            MapLamp& M = g_map[g_lampSel];
            if (!M.glowSet) { M.glowSet = 1; M.glow = 1; M.glowR = 0; }
            float& v = g_lampProp == 12 ? M.beam : M.halo;
            v += dir * 0.1f;
            v = v < 0.05f ? 0 : v > 6.3f ? 6.3f : floorf(v * 10 + 0.5f) * 0.1f;
            gsBits = GS_FX;
            g_mapDirty = true;
            sprintf(g_lampMsg, "lamp %d: its cone in the air x%.1f, its halo x%.1f", g_lampSel + 1, M.beam, M.halo);
        } else if (g_lampProp >= 10) {   // 2.2.0-dev.16: its own glow in the air (strength, radius)
            MapLamp& M = g_map[g_lampSel];
            if (!M.glowSet) { M.glowSet = 1; M.glow = 1; M.glowR = 0; }
            if (g_lampProp == 10) {
                M.glow += dir * (M.glow + dir * 0.01f < 1 ? 0.1f : 0.5f);
                M.glow = M.glow < 0.05f ? 0 : M.glow > 20 ? 20 : M.glow;
            } else {
                M.glowR += dir * (M.glowR + dir * 0.01f < 5 ? 0.5f : 2.0f);
                M.glowR = M.glowR < 0.25f ? 0 : M.glowR > 100 ? 100 : M.glowR;
            }
            gsBits = GS_GLOW;
            g_mapDirty = true;
            if (M.glowR > 0) sprintf(g_lampMsg, "lamp %d: glow in the air x%.1f, %.1f m round it", g_lampSel + 1, M.glow, M.glowR);
            else sprintf(g_lampMsg, "lamp %d: glow in the air x%.1f, the Lamps' radius", g_lampSel + 1, M.glow);
        } else if (g_lampProp >= 5) {   // 2.2.0-dev.13: the cone, the aim, the shape (any lamp, a group's too)
            MapLamp& M = g_map[g_lampSel];
            bool wasPlain = M.cone <= 0 && M.width <= 0 && M.height <= 0;
            if (g_lampProp == 5) { M.cone += dir * 5; M.cone = M.cone < 0 ? 0 : M.cone > 85 ? 85 : M.cone; }
            else if (g_lampProp == 6) M.aimYaw = fmodf(M.aimYaw + dir * 5 + 360, 360);
            else if (g_lampProp == 7) { M.aimPitch += dir * 5; M.aimPitch = M.aimPitch < -90 ? -90 : M.aimPitch > 90 ? 90 : M.aimPitch; }
            else {
                float& s = g_lampProp == 8 ? M.width : M.height;
                s += dir * (s + dir * 0.01f < 1 ? 0.1f : 0.25f);
                s = s < 0.05f ? 0 : s > 30 ? 30 : s;
            }
            if (wasPlain && g_lampProp == 5 && M.cone > 0 && M.aimYaw == 0 && M.aimPitch == 0) M.aimPitch = -90;   // (a new spot points down)
            gsBits = g_lampProp == 5 ? GS_CONE : g_lampProp >= 8 ? GS_SHAPE : 0;   // (the aim is each lamp's own)
            g_mapDirty = true;
            sprintf(g_lampMsg, "lamp %d: cone %.0f, aim %.0f / %.0f, %.2f x %.2f m", g_lampSel + 1, M.cone, M.aimYaw, M.aimPitch, M.width, M.height);
        } else if (g_map[g_lampSel].group >= 0) {   // 2.2.0-dev.47: the group's colour / brightness: all its lamps at once
            Preset& P = g_presets[g_map[g_lampSel].group];
            if (g_lampProp == 1) P.hue = fmodf(P.hue + dir * 5 + 360, 360);
            else if (g_lampProp == 2) { P.sat += dir * 0.05f; P.sat = P.sat < 0 ? 0 : P.sat > 1 ? 1 : P.sat; }
            else { P.power *= l ? 1.1f : 1 / 1.1f; P.power = P.power < 0.01f ? 0.01f : P.power > 200 ? 200 : P.power; }
            PresetsSave();
            g_presetReload = true;
            SelLoad();
            sprintf(g_lampMsg, "group %s (%d lamps): hue %.0f, saturation %.2f, brightness %.2f", P.name, GroupSize(g_map[g_lampSel].group), P.hue, P.sat, P.power);
        } else if (g_lampProp == 1) g_selHue = fmodf(g_selHue + dir * 5 + 360, 360);
        else if (g_lampProp == 2) { g_selSat += dir * 0.05f; g_selSat = g_selSat < 0 ? 0 : g_selSat > 1 ? 1 : g_selSat; }
        else g_selPow *= l ? 1.1f : 1 / 1.1f;
        if (gsBits && !(GetAsyncKeyState(VK_CONTROL) & 0x8000)) {
            int n = GroupPut(g_lampSel, gsBits);
            if (n) sprintf(g_lampMsg + strlen(g_lampMsg), "  (and %d more lamps of %s)", n, g_presets[g_map[g_lampSel].group].name);
        }
        if (MultiCount() > 1) {   // 2.2.0-dev.48
            if (g_lampProp >= 1 && g_lampProp <= 3) SelApply();
            int n = MultiApply(g_lampSel, before, g_lampProp, (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0);
            if (strlen(g_lampMsg) < 200) sprintf(g_lampMsg + strlen(g_lampMsg), "  (+%d selected)", n);
        }
        if (g_lampProp < 4) SelApply();
        if (g_lampProp < 4) {   // remembered for the next new lamp
            LampColour(g_map[g_lampSel], g_newLamp.c);
            if (g_map[g_lampSel].group < 0) memcpy(g_newLamp.c, g_map[g_lampSel].c, 12);
            g_newLamp.group = g_map[g_lampSel].group;
            g_newLamp.valid = 1;
        }
        k = l = false;
        changed = true;
    }
    if (g_viewR == 24 && Pressed(VK_DELETE, false)) { MapDeleteAtAim(); changed = true; }
    if (shift) {   // lamp map
        if (j) { MapDeleteAtAim(); changed = true; }   // (1.92: Shift+K add, Shift+L learn the found ones: removed)
    } else {
        if (g_viewPicker || (g_menuStyle && g_menuTab == TAB_LAMPS)) k = l = j = false;   // (2.2.0-dev.304: the views tab: no setting changed unseen; dev.335: nor in the lamp window)
        if (MenuHeadKey(k, l, j)) { k = l = j = false; changed = true; }   // 2.2.0-dev.304: a sub-heading opened / closed
        int idx = SelIdx();
        // 1.96: a setting of a switched-off section changed: the section on again first (its values back)
        int gs = GroupOfParam(idx) - 1;
        if ((k || l || j) && gs >= 0 && gs < kSecN && SecOf(idx) < 0 && g_p[SecP(gs)].v < 0.5f) {
            g_p[SecP(gs)].v = 1;
            SecEnforce();
            sprintf(g_lampMsg, "%s: on again (a setting of it changed)", kSec[gs].name);
        }
        float before = SelParam().v;
        if (k) { Param& p = SelParam(); p.v -= p.step; if (p.v < p.mn) p.v = p.mn; changed = true; }
        if (l) { Param& p = SelParam(); p.v += p.step; if (p.v > p.mx) p.v = p.mx; changed = true; }
        if (j) { SelParam().v = SelParam().def; changed = true; }
        if (k || l || j) {
            // (2.2.0-dev.502: the custom memory first: leaving custom saved the PRESET's values, set a line earlier, so
            // custom came back as the preset (the user: colour custom lost); then the preset's values)
            if (const char* pm = PresetMemChanged(idx, before)) strcpy(g_lampMsg, pm);
            if (idx == P_LOOK_PRESET && g_p[idx].v > 0.5f) LookApplyPreset((int)(g_p[P_LOOK_PRESET].v + 0.5f));
            if (idx == P_SKY + 12 && g_p[idx].v > 0.5f) SkyApplyWeather((int)(g_p[P_SKY + 12].v + 0.5f));
            if (const char* qm = QualChanged(idx, before)) strcpy(g_lampMsg, qm);
            if (idx == P_QUALITY) MenuInit();   // (2.2.0-dev.468: the profile rows shown only while custom)
            if ((idx == P_PROF_LOAD || idx == P_PROF_SAVE) && g_p[idx].v > 0.5f) { strcpy(g_lampMsg, ProfDo(idx == P_PROF_LOAD ? 1 : 2)); MenuInit(); }
            if (idx == P_PROF_REN && g_p[idx].v > 0.5f) strcpy(g_lampMsg, ProfTypeStart());   // (2.2.0-dev.469)
            if (idx == P_PROF_LOAD || idx == P_PROF_SAVE || idx == P_PROF_REN) g_p[idx].v = 0;
            if (SecOf(idx) >= 0) SecEnforce();
            if (idx == P_MENU_ADV) MenuInit();
            if (DcIdx(idx) >= 0) { DcPush(idx); DcPull(); }   // (dev.24: to DroneCam, its ini, at once; dev.24c: back: a preset's values, or custom)
        }
    }
    if (Pressed('H', false)) {
        if ((GetAsyncKeyState(VK_CONTROL) & 0x8000) && g_viewR == 24) TlOpen(true);   // 2.2.0-dev.54: the template list
        else if (shift && g_viewR == 24) TplMake();   // 2.2.0-dev.14 (was Shift+I): the selected lamp's post becomes a template
        else { SaveIni(); MapSave(); ZoneSave(); strcpy(g_lampMsg, "saved: settings, lamp map, zones"); }
        changed = true;
    }
    if (g_viewR == 24 && shift && Pressed('N', false)) {   // 2.2.0-dev.14 (was Shift+O): tie the lamp to a game object
        g_obConnect = !g_obConnect;
        strcpy(g_lampMsg, g_obConnect ? "CONNECT: put the cross on the object (lamp post) and click LMB" : "connect cancelled");
        changed = true;
    }
    if (Pressed('P', false)) {
        if (shift) { LoadIni(); PresetsLoad(); SelLoad(); MenuInit(); g_bsUpdS = -1; LpLoad(); if (g_bsCur >= g_bsN) g_bsCur = g_bsN ? g_bsN - 1 : 0; memset(g_bsSeenK, 0, sizeof(g_bsSeenK)); if (g_dev) CompileShaders(g_dev); }   // (2.2.0-dev.416: + the lamp samples, their left-out places)
        else g_overlay = !g_overlay;
        changed = true;
    }
    if (changed) {
        g_textDirty = true;
        Log("key: enabled %d overlay %d view %d param %s = %.2f", g_enabled, g_overlay, g_view, SelParam().key, SelParam().v);
    }
}

#include "menukeys.inc"   // 2.2.0-dev.301: the menu's keys held back from the game while it shows

static DWORD g_renderTid, g_nextText;
#include "cpuprof.inc"     // 2.2.0-dev.434: the render thread sampled (CpuProfile 716)
#include "engtok.inc"      // 2.2.0-dev.454: the engine's command buffer logged (EngineTokens 717)
#include "gpupass.inc"     // 2.2.0-dev.460: the game's passes' GPU time (GamePassesGpu 718)
// 2.2.0-dev.156: the DXGI slots we patch (Present, ResizeBuffers, the factory's CreateSwapChain) are shared with the
// Steam overlay, which patches them again when it sees them changed and keeps the one there as its "original": with
// NFS13Fix (its throwaway swap chain at load: the overlay hooks first) each called the other until the stack ran out
// (the crash in Log, without ReShade). Entered again on the same thread: straight to DXGI's own function (the slot's
// value in the dll file on disk, rebased), as NFS13Fix itself does
static void* PristineSlot(void** slot)
{
    HMODULE mod = 0;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)slot, &mod))
        return 0;
    unsigned char* base = (unsigned char*)mod;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    DWORD rva = (DWORD)((unsigned char*)slot - base), off = 0;
    IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s)
        if (rva >= s->VirtualAddress && rva < s->VirtualAddress + s->SizeOfRawData) off = rva - s->VirtualAddress + s->PointerToRawData;
    if (!off) return 0;
    char path[MAX_PATH];
    GetModuleFileNameA(mod, path, MAX_PATH);
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    DWORD value = 0, pref = 0;
    bool ok = fseek(f, (long)off, SEEK_SET) == 0 && fread(&value, 4, 1, f) == 1 &&
              fseek(f, ((IMAGE_DOS_HEADER*)base)->e_lfanew + (long)offsetof(IMAGE_NT_HEADERS, OptionalHeader.ImageBase), SEEK_SET) == 0 &&
              fread(&pref, 4, 1, f) == 1;
    fclose(f);
    if (!ok) return 0;
    unsigned char* v = (unsigned char*)(size_t)(value - pref) + (size_t)base;
    return v >= base && v < base + nt->OptionalHeader.SizeOfImage ? v : 0;
}
static void* g_realPresent;
static void* g_realResize;
// 2.2.0-dev.162: the Steam overlay patches DXGI's Present / ResizeBuffers code itself (a jump in the hot-patch prologue) and
// calls the vtable's (ours) as its original: called again inside, DXGI's code is entered past that jump (its prologue as on disk)
static void* CleanEntry(void* fn)
{
    if (!fn) return 0;
    HMODULE mod = 0;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)fn, &mod)) return 0;
    unsigned char* base = (unsigned char*)mod;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    DWORD rva = (DWORD)((unsigned char*)fn - base), off = 0;
    IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s)
        if (rva >= s->VirtualAddress && rva < s->VirtualAddress + s->SizeOfRawData) off = rva - s->VirtualAddress + s->PointerToRawData;
    if (!off) return 0;
    char path[MAX_PATH];
    GetModuleFileNameA(mod, path, MAX_PATH);
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    unsigned char b[5] = {};
    bool ok = fseek(f, (long)off, SEEK_SET) == 0 && fread(b, 1, 5, f) == 5;
    fclose(f);
    if (!ok || !(b[0] == 0x8B && b[1] == 0xFF && b[2] == 0x55 && b[3] == 0x8B && b[4] == 0xEC)) return 0;
    unsigned char* tr = (unsigned char*)VirtualAlloc(0, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tr) return 0;
    memcpy(tr, b, 5);
    tr[5] = 0xE9;
    *(long*)(tr + 6) = (long)(((unsigned char*)fn + 5) - (tr + 10));
    FlushInstructionCache(GetCurrentProcess(), tr, 16);
    return tr;
}
static void* g_cleanPresent;
static void* g_cleanResize;
static void* g_realCreateSc;
struct ReGuard { int& r; ReGuard(int& x) : r(x) { ++r; } ~ReGuard() { --r; } };
static void ReNote(const char* what)
{
    static unsigned said;
    unsigned bit = what[0] == 'P' ? 1 : what[0] == 'R' ? 2 : 4;
    if (!(said & bit)) { said |= bit; Log("%s entered again through another hook (the Steam overlay's?): DXGI's own called", what); }
}
static void Fix13Frame();
// 2.2.0-dev.412 (the user: the game in a window): NewLook.ini [NewLook] WindowMode=1: the game's swap chain made
// windowed, its fullscreen switch swallowed, its window given a frame and a title, centred (put back if the game
// takes the frame off). Read once, at the swap chain's making (a change needs the game started again)
static int g_winMode = -1;
static bool WinMode() { if (g_winMode < 0) g_winMode = g_iniPath[0] ? GetPrivateProfileIntA("NewLook", "WindowMode", 0, g_iniPath) : 0; return g_winMode > 0; }
static HWND g_winHwnd;
static UINT g_winW, g_winH;
static void WinFrame()
{
    if (!g_winHwnd || !IsWindow(g_winHwnd) || !g_winW) return;
    LONG want = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_VISIBLE;
    LONG st = GetWindowLongA(g_winHwnd, GWL_STYLE);
    if ((st & WS_CAPTION) == WS_CAPTION && !(st & WS_POPUP)) return;
    SetWindowLongA(g_winHwnd, GWL_STYLE, want);
    SetWindowLongA(g_winHwnd, GWL_EXSTYLE, GetWindowLongA(g_winHwnd, GWL_EXSTYLE) & ~WS_EX_TOPMOST);
    RECT r = { 0, 0, (LONG)g_winW, (LONG)g_winH };
    AdjustWindowRect(&r, want, FALSE);
    int ww = r.right - r.left, wh = r.bottom - r.top;
    MONITORINFO mi = { sizeof(mi) };
    GetMonitorInfoA(MonitorFromWindow(g_winHwnd, MONITOR_DEFAULTTOPRIMARY), &mi);
    RECT a = mi.rcWork;
    int x = a.left + ((a.right - a.left) - ww) / 2, y = a.top + ((a.bottom - a.top) - wh) / 2;
    if (x < a.left) x = a.left;
    if (y < a.top) y = a.top;   // (taller than the screen: the title kept on it)
    SetWindowPos(g_winHwnd, HWND_NOTOPMOST, x, y, ww, wh, SWP_FRAMECHANGED | SWP_SHOWWINDOW | SWP_NOACTIVATE);
    Log("window mode: %ux%u in a window at %d %d (%dx%d with its frame)", g_winW, g_winH, x, y, ww, wh);
}
static void WinTake(const DXGI_SWAP_CHAIN_DESC* d)
{
    if (!d || !WinMode()) return;
    g_winHwnd = d->OutputWindow; g_winW = d->BufferDesc.Width; g_winH = d->BufferDesc.Height;
    WinFrame();
}
typedef HRESULT(STDMETHODCALLTYPE* SetFsFn)(IDXGISwapChain*, BOOL, IDXGIOutput*);
static SetFsFn oSetFs;
static HRESULT STDMETHODCALLTYPE HkSetFs(IDXGISwapChain* sc, BOOL fs, IDXGIOutput* o)
{
    if (WinMode() && fs) { Log("window mode: the game's fullscreen switch swallowed"); WinFrame(); return S_OK; }
    return oSetFs(sc, fs, o);
}

static HRESULT STDMETHODCALLTYPE HkPresent(IDXGISwapChain* sc, UINT sync, UINT flags)
{
    static __declspec(thread) int s_in;
    // (2.2.0-dev.161: DXGI's own Present went round through the Steam overlay again (NFS13Fix, no ReShade):
    // a Present inside a Present is skipped instead)
    if (s_in) { ReNote("Present"); return g_cleanPresent ? ((PresentFn)g_cleanPresent)(sc, sync, flags) : S_OK; }
    ReGuard reGuard(s_in);
    if (g_winMode > 0) { static DWORD at; DWORD now = GetTickCount(); if (now - at > 1000) { at = now; WinFrame(); } }   // (2.2.0-dev.412)
    HtFrameEnd(g_enabled);   // 1.81d: the frame that ended (logged if long); this one's Present counted from here
    HtScope ht(HT_PRES, HT_PRESDRV, false);
    g_renderTid = GetCurrentThreadId();
    if (g_airWorks && g_enabled && g_air.frame == g_frame && g_airDoneFrame != g_frame) {
        if (++g_airMisses > 30) { g_airWorks = false; Log("air: no post-processing pass found, the air stays in the sun pass"); }
    } else if (g_airDoneFrame == g_frame) g_airMisses = 0;
    ++g_frame;
    if (CarEditTick(g_order[g_sel % g_orderCount], g_overlay)) g_textDirty = true;
    if (g_orderCount) TrailPreviewTick(g_order[g_sel % g_orderCount], g_overlay);   // (dev.50)
    if (g_trCarChanged) { g_trCarChanged = false; g_textDirty = true; }   // (dev.51: another car, or its settings now its own)
    if (g_recon) ReconFrameEnd();
    if (g_frameTrace == 2) { g_frameTrace = 0; Log("frame: end"); }
    else if (g_frameTrace == 1) { g_frameTrace = 2; Log("frame: start"); }
    g_lastFrameSun = g_frameSun;
    g_frameSun = 0;
    PhotoRead();   // 2.2.0: DroneCam's photo camera on? (photo.inc)
    LtTick();      // 2.2.0-dev.512: the lamp shadow tour
    Keys();
    TxPickFrame();   // Shift+X: the material at the centre, its textures saved (texreplace.inc)
    BldTick();       // building height maps: read a normal map, integrate it on a worker (matheight.inc)
    if (g_txMsgDirty) { g_txMsgDirty = false; g_textDirty = true; }
    BenchTick();
    FxRefresh();   // 2.2.0-dev.332: g_enabled for this frame (Y, every section off)
    DXGI_SWAP_CHAIN_DESC d;
    if (SUCCEEDED(sc->GetDesc(&d))) { g_bbW = d.BufferDesc.Width; g_bbH = d.BufferDesc.Height; g_hwnd = d.OutputWindow; }
    MkTick();   // 2.2.0-dev.301: the menu's keys held back from the game (menukeys.inc)
    if (g_fix13) Fix13Frame();   // 2.2.0-dev.155: NFS13Fix's scaled scene, our code hooks after its own
    EditorUpdate(OurWindowActive());
    WeUpdate(OurWindowActive());   // the world editor (worldedit.inc)
    if (g_ssRecN && g_dev) {         // our shadow replays still recorded (sunshadow.inc): drawn now
        ID3D11DeviceContext* ic = 0;
        g_dev->GetImmediateContext(&ic);
        if (ic) { SsFlush(ic); ic->Release(); }
    }
    WeFrame();
    DWORD now = GetTickCount();
    if ((LONG)(now - g_nextStats) >= 0) {
        g_nextStats = now + 10000;
        if (g_mapDirty) MapSaveAsync();   // lamps learnt automatically (2.2.0-dev.489: in the background)
        TxStats();
        if (g_zoneDirty) ZoneSave();
        g_wantDump = 1;
        g_textDirty = true;
        Log("stats: sun passes/frame %d, sun shaders %ld, buffer %ux%u fmt %d, back buffer %ux%u, small skipped %d | "
            "PSSetShader %ld, sun binds imm/def %ld/%ld, sun draws imm/def %ld/%ld",
            g_lastFrameSun, g_sunCount, g_rtW, g_rtH, (int)g_rtFmt, g_bbW, g_bbH, g_skipSmall, g_psCalls,
            g_sunBindsImm, g_sunBindsDef, g_sunDrawsImm, g_sunDrawsDef);
        Log("stats: draws %ld/%ld/%ld/%ld auto %ld indirect %ld/%ld exec-lists %ld | overlay %d enabled %d view %d dev %p compiler %p sunPS %p textPS %p text %p err '%s'",
            g_drawCnt[0], g_drawCnt[1], g_drawCnt[2], g_drawCnt[3], g_drawCnt[4], g_drawCnt[5], g_drawCnt[6], g_drawCnt[7],
            g_overlay, g_enabled, g_view, g_dev, g_compile, g_psSun[0], g_psText, g_textSrv, g_compileError);
        char pt[2048];
        ProfText(pt, sizeof(pt));
        for (char* c = pt; *c; ++c) if (*c == '\n') *c = ' ';
        MemTick();   // 2.2.0-dev.167: our resources' memory, now and then
        MEMORYSTATUSEX ms;
        ms.dwLength = sizeof(ms);
        GlobalMemoryStatusEx(&ms);
        Log("timing: %s| lost %u | free address space %u of %u MB | render thread %lu | fast %d bounce %.2f | lamps %d found %d used (%d simplified, %d static)",
            pt, g_profLost, (unsigned)(ms.ullAvailVirtual >> 20), (unsigned)(ms.ullTotalVirtual >> 20), g_renderTid,
            g_p[P_FAST].v > 0.5f, g_p[P_BOUNCE].v, g_lampCount, g_lampUse, g_lampSimple, g_lampStatic);
        {   // 1.96: the CPU's frame in parts (hitch.inc); the GPU once
            static char cl[1024];
            HsText(cl, sizeof(cl));   // (1.98g: before HtAvgText: it uses the frame count)
            if (cl[0]) Log("cpu, %s", cl);
            FmText(cl, sizeof(cl));   // 1.98h
            if (cl[0]) Log("%s", cl);
            HtAvgText(cl, sizeof(cl));
            if (cl[0]) Log("cpu: %s", cl);
            static bool gpuLogged;
            if (!gpuLogged && g_dev) {
                gpuLogged = true;
                char gd[256];
                GpuDesc(gd, sizeof(gd));
                Log("gpu: %s | quality %s, the game's picture %ux%u for a %ux%u screen", gd, kQualNames[(int)(g_p[P_QUALITY].v + 0.5f)], g_rtW, g_rtH, g_bbW, g_bbH);
            }
        }
    }
    if (g_overlay && (LONG)(now - g_nextText) >= 0) { g_nextText = now + 500; g_textDirty = true; }
    ID3D11DeviceContext* ctx = 0;
    if (g_dev) g_dev->GetImmediateContext(&ctx);
    if (ctx) {
        if ((g_weOn || g_teOn || (TvOn() && (g_tlLinkA >= 0 || g_tcSel >= 0))) && EnsureResources(ctx)) WeOverlay(sc, ctx);   // the selection's outline, the gizmo (dev.58z9: the traffic editor's cross too)
        if ((TvOn() || LampDbgOn() || KnockDbgOn() || LpTestOn()) && EnsureResources(ctx)) TrPathPresent(sc, ctx);   // (2.2.0-dev.449: + the sample test's boxes)   // (2.2.0-dev.178: and the lamp debug dots)   // dev.58o: the traffic's paths over everything (trafficviz.inc)
        if (LampGraphOn()) LampGraphDraw(sc, ctx);   // (2.2.0-dev.428: bottom right)
        BenchPad(ctx);   // the bench's fixed GPU work when the frame is not GPU-bound (bench.inc)
        if (g_userOn && PrewarmRunning()) CompileStatusDraw(sc, ctx);   // (2.2.0-dev.101)
        if ((g_overlay || g_phOn || (g_enabled && g_p[P_SUN_DEBUG].v > 0.5f)) && EnsureResources(ctx)) {   // (1.33: the sun debug too; 2.2.0: the photo panel)
            ProfMark(ctx, PR_OVERLAY, 0);
            DrawOverlay(sc, ctx);
            ProfMark(ctx, PR_OVERLAY, 1);
        }
        OffWatchTick();   // (2.2.0-dev.138)
        HkLogTick();   // (2.2.0-dev.152)
        RtGenNew();    // (2.2.0-dev.153: a frame's end)
        CpuProfTick();   // 2.2.0-dev.434 (cpuprof.inc)
        EngTokTick();    // 2.2.0-dev.454 (engtok.inc)
        GamePassTick();  // 2.2.0-dev.460 (gpupass.inc)
        // 2.2.0-dev.435: lamps by sample (Ctrl+M) work only while the lamp editor (F3) is shown: its window stayed open
        // with F3 closed, and the world editor's machinery ran on every draw (the user: CPU load with the menu closed)
        g_bsOn = g_bsOpen && g_viewR == 24;
        MapLinkTick();    // (2.2.0-dev.144)
        ObHoverTick();   // (2.2.0-dev.137: connect mode: the mesh under the cross, every half second)
        if (g_obPhase != OB_IDLE) ObPresent(ctx);
        if (g_autoCopyN) AutoPresent(ctx);
        WindFrame(ctx);     // 1.87: the wind in the leaves (wind.inc)
        WeatherTick();      // 1.82: the weather's state, the settings it drives (weather.inc)
        SecEnforce();       // 1.96: switched-off sections stay off (the weather drives some of their settings)
        PpHold();           // 1.98b: the pass profile's setting held off (the weather drives some)
        CarRainTick(ctx);   // 1.74: the rain drops on the player's car (carrain.inc)
        ProfFrameEnd(ctx);
    }
    LARGE_INTEGER pq0, pq1;
    QueryPerformanceCounter(&pq0);
    HRESULT hr;
    HT_CALL(ht, hr = oPresent(sc, g_benchUncap ? 0 : sync, flags));   // (vsync off while benching)
    QueryPerformanceCounter(&pq1);
    if (g_qpf.QuadPart) g_benchWaitMs = (pq1.QuadPart - pq0.QuadPart) * 1000.0 / g_qpf.QuadPart;
    if (ctx) { ProfFrameBegin(ctx); ctx->Release(); }
    return hr;
}

// ---------------------------------------------------------------- install

static void Patch(void** vtbl, int idx, void* hook, void** orig)
{
    DWORD old;
    VirtualProtect(&vtbl[idx], sizeof(void*), PAGE_EXECUTE_READWRITE, &old);
    *orig = vtbl[idx];
    vtbl[idx] = hook;
    VirtualProtect(&vtbl[idx], sizeof(void*), old, &old);
}

// The hooks go on the game's own device: the D3D11 / DXGI creation functions are detoured
// (hot-patch prologue "mov edi,edi; push ebp; mov ebp,esp"), and when the game's device,
// context and swap chain come out, their vtables get patched on the game's own thread.
typedef HRESULT(WINAPI* CreateDeviceFn)(IDXGIAdapter*, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL*, UINT, UINT,
                                        ID3D11Device**, D3D_FEATURE_LEVEL*, ID3D11DeviceContext**);
typedef HRESULT(WINAPI* CreateDeviceSCFn)(IDXGIAdapter*, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL*, UINT, UINT,
                                          const DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**, ID3D11Device**, D3D_FEATURE_LEVEL*,
                                          ID3D11DeviceContext**);
typedef HRESULT(WINAPI* CreateFactoryFn)(REFIID, void**);
typedef HRESULT(STDMETHODCALLTYPE* CreateSwapChainFn)(IDXGIFactory*, IUnknown*, DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**);
static CreateDeviceFn oCreateDevice;
static CreateDeviceSCFn oCreateDeviceSC;
static CreateFactoryFn oCreateFactory, oCreateFactory1;
static CreateSwapChainFn oCreateSwapChain;
static volatile LONG g_devHooked, g_scHooked, g_factHooked;

static const char* ModuleOf(const void* p, char* buf, int n)
{
    HMODULE m = 0;
    buf[0] = 0;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)p, &m)) {
        char full[MAX_PATH];
        GetModuleFileNameA(m, full, MAX_PATH);
        const char* b = strrchr(full, 92);
        _snprintf(buf, n - 1, "%s+%lx", b ? b + 1 : full, (unsigned long)((const char*)p - (const char*)m));
        buf[n - 1] = 0;
    } else {
        _snprintf(buf, n - 1, "heap");
    }
    return buf;
}

// Puts a jump at the start of a function (the code itself, whoever calls it). Needs a prologue
// we can move: "mov edi,edi; push ebp; mov ebp,esp" or "push ebp; mov ebp,esp; ..." handled below.
static void* InlineHook(void* target, void* hook, const char* name)
{
    unsigned char* fn = (unsigned char*)target;
    char mod[160];
    Log("%s at %p (%s): %02x %02x %02x %02x %02x %02x %02x %02x", name, fn, ModuleOf(fn, mod, sizeof(mod)),
        fn[0], fn[1], fn[2], fn[3], fn[4], fn[5], fn[6], fn[7]);
    int len = 0;
    if (fn[0] == 0x8B && fn[1] == 0xFF && fn[2] == 0x55 && fn[3] == 0x8B && fn[4] == 0xEC) len = 5;      // mov edi,edi; push ebp; mov ebp,esp
    else if (fn[0] == 0x55 && fn[1] == 0x8B && fn[2] == 0xEC && fn[3] == 0x83 && fn[4] == 0xEC) len = 6; // push ebp; mov ebp,esp; sub esp,imm8
    else if (fn[0] == 0x55 && fn[1] == 0x8B && fn[2] == 0xEC && fn[3] >= 0x50 && fn[3] <= 0x57 && fn[4] >= 0x50 && fn[4] <= 0x57) len = 5; // push ebp; mov ebp,esp; push r; push r
    else if (fn[0] == 0xE9) {  // already a jump (someone else's hook): follow it is unsafe, hook the jump target
        void* t = fn + 5 + *(long*)(fn + 1);
        Log("%s starts with a jump to %p, hooking there", name, t);
        return InlineHook(t, hook, name);
    }
    if (!len) { Log("%s: unknown prologue, not hooked", name); return 0; }
    unsigned char* tr = (unsigned char*)VirtualAlloc(0, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tr) return 0;
    memcpy(tr, fn, len);
    tr[len] = 0xE9;
    *(long*)(tr + len + 1) = (long)((fn + len) - (tr + len + 5));
    DWORD old;
    VirtualProtect(fn, len, PAGE_EXECUTE_READWRITE, &old);
    fn[0] = 0xE9;
    *(long*)(fn + 1) = (long)((unsigned char*)hook - (fn + 5));
    for (int i = 5; i < len; ++i) fn[i] = 0x90;
    VirtualProtect(fn, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, len);
    Log("%s hooked in code", name);
    return tr;
}

// 2.2.0-dev.155: with NFS13Fix: Direct3D's function called past every hook (its hot-patch prologue copied, a jump
// after it), and our hook put in later (Fix13Frame): after NFS13Fix's (its jump there: ours in front of it), or, its
// upscaling off (a full-size scene drawn and no jump of its own), as before
struct CodeHookJob { unsigned char* fn; void* hook; void** next; const char* name; };
static CodeHookJob g_chJob[3];
static int g_chN;
static unsigned g_chFrom;
static bool CodeHookLater(void* target, void* hook, void** orig, void** next, const char* name)
{
    unsigned char* fn = (unsigned char*)target;
    if (g_chN >= 3 || !(fn[0] == 0x8B && fn[1] == 0xFF && fn[2] == 0x55 && fn[3] == 0x8B && fn[4] == 0xEC)) {
        Log("%s: not the hot-patch prologue, hooked now", name);
        return false;
    }
    unsigned char* tr = (unsigned char*)VirtualAlloc(0, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tr) return false;
    memcpy(tr, fn, 5);
    tr[5] = 0xE9;
    *(long*)(tr + 6) = (long)((fn + 5) - (tr + 10));
    FlushInstructionCache(GetCurrentProcess(), tr, 16);
    *orig = tr;
    *next = tr;
    CodeHookJob& j = g_chJob[g_chN++];
    j.fn = fn; j.hook = hook; j.next = next; j.name = name;
    g_chFrom = g_frame;
    return true;
}
// 2.2.0-dev.165: with NFS13Fix: our jump put past the hot-patch prologue (at +5, over "push -1; push imm32"), so its start stays
// "mov edi,edi; push ebp; mov ebp,esp" for NFS13Fix (it hooks only those, and only once DLSS / FSR is on in the menu: our
// jump at the start made it refuse Draw / DrawIndexed: the scene in a band, no upscaling). The game -> NFS13Fix -> ours -> D3D.
static bool MidHook(void* target, void* hook, void** orig, void** next, const char* name)
{
    unsigned char* fn = (unsigned char*)target;
    bool pro = (fn[0] == 0x8B && fn[1] == 0xFF && fn[2] == 0x55 && fn[3] == 0x8B && fn[4] == 0xEC) || fn[0] == 0xE9;
    if (!pro || fn[5] != 0x6A || fn[7] != 0x68) {
        Log("%s: %02x %02x %02x %02x %02x %02x %02x %02x: not past its prologue", name, fn[0], fn[1], fn[2], fn[3], fn[4], fn[5], fn[6], fn[7]);
        return false;
    }
    unsigned char* m = (unsigned char*)VirtualAlloc(0, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!m) return false;
    unsigned char* stub = m;        // pop ebp (the prologue's push undone: as at the call); jmp hook
    stub[0] = 0x5D; stub[1] = 0xE9; *(long*)(stub + 2) = (long)((unsigned char*)hook - (stub + 6));
    unsigned char* tr = m + 16;     // the prologue, the moved 7 bytes, jmp fn+12
    const unsigned char pr[5] = { 0x8B, 0xFF, 0x55, 0x8B, 0xEC };
    memcpy(tr, pr, 5);
    memcpy(tr + 5, fn + 5, 7);
    tr[12] = 0xE9; *(long*)(tr + 13) = (long)((fn + 12) - (tr + 17));
    FlushInstructionCache(GetCurrentProcess(), m, 64);
    *orig = tr; *next = tr;
    DWORD old;
    VirtualProtect(fn + 5, 7, PAGE_EXECUTE_READWRITE, &old);
    fn[5] = 0xE9; *(long*)(fn + 6) = (long)(stub - (fn + 10)); fn[10] = 0x90; fn[11] = 0x90;
    VirtualProtect(fn + 5, 7, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, 12);
    Log("%s hooked past its prologue (NFS13Fix's place kept)", name);
    return true;
}
static bool Fix13Hook(void* target, void* hook, void** orig, void** next, const char* name)
{
    return MidHook(target, hook, orig, next, name) || CodeHookLater(target, hook, orig, next, name);
}
static void Fix13Frame()
{
    if (g_omLaterVt) {   // 2.2.0-dev.157: its own hook there by now (it hooks after the device is made): ours in front of it
        void** vt = g_omLaterVt;
        g_omLaterVt = 0;
        char mod[160];
        Log("OMSetRenderTargets hooked at the first frame (was %s)", ModuleOf(vt[33], mod, sizeof(mod)));
        Patch(vt, 33, (void*)HkOMSetRT, (void**)&oOMSetRT);
    }
    if (g_scnFrameW) {
        if (g_scnFrameW != g_scnW || g_scnFrameH != g_scnH)
            Log("NFS13Fix: the scene %ux%u for a %ux%u screen%s", g_scnFrameW, g_scnFrameH, g_bbW, g_bbH,
                g_scnFrameW + 8 < g_bbW ? " (DLSS / FSR on)" : "");
        static bool warned;
        if (!warned && !g_chN && g_scnFrameW + 8 < g_bbW && g_scnW && g_scnW + 8 >= g_bbW) {
            warned = true;
            Log("NFS13Fix: DLSS / FSR turned on in the game: our draw hooks went in first, its own cannot: restart the game");
        }
        g_scnW = g_scnFrameW; g_scnH = g_scnFrameH;
    }
    g_scnFrameW = g_scnFrameH = 0;
    if (!g_chN) return;
    bool theirs = false;
    for (int i = 0; i < g_chN; ++i) theirs |= g_chJob[i].fn[0] == 0xE9;
    if (!theirs && !g_scnW && g_frame - g_chFrom < 3000) return;
    for (int i = 0; i < g_chN; ++i) {
        CodeHookJob& j = g_chJob[i];
        if (j.fn[0] == 0xE9) {
            void* t = j.fn + 5 + *(long*)(j.fn + 1);
            char mod[160];
            *j.next = t;
            DWORD old;
            VirtualProtect(j.fn, 5, PAGE_EXECUTE_READWRITE, &old);
            InterlockedExchange((volatile LONG*)(j.fn + 1), (LONG)((unsigned char*)j.hook - (j.fn + 5)));
            VirtualProtect(j.fn, 5, old, &old);
            FlushInstructionCache(GetCurrentProcess(), j.fn, 5);
            Log("%s hooked in front of NFS13Fix's (%p, %s)", j.name, t, ModuleOf(t, mod, sizeof(mod)));
        } else {
            void* tr = InlineHook(j.fn, j.hook, j.name);
            if (tr) *j.next = tr;
            else Log("%s: not hooked: our effects tied to its draws stay off", j.name);
        }
    }
    g_chN = 0;
}

static void HookDevice(ID3D11Device* dev, ID3D11DeviceContext* ctx)
{
    if (!dev || !ctx || InterlockedExchange(&g_devHooked, 1)) return;
    g_immCtx = ctx;   // (the context D3D11CreateDevice gives is the immediate one)
    TodInstall();     // 1.96b: the game's clock (gametime.inc)
    void** dv = *(void***)dev;
    void** cv = *(void***)ctx;
    Patch(dv, 15, (void*)HkCreatePS, (void**)&oCreatePS);
    TxScan();   // texture replacements (texreplace.inc)
    Patch(dv, 5, (void*)HkCreateTex2D, (void**)&oCreateTex2D);
    Patch(dv, 7, (void*)HkCreateSRV, (void**)&oCreateSRV);
    Patch(dv, 12, (void*)HkCreateVS, (void**)&oCreateVS);
    Patch(dv, 11, (void*)HkCreateIL, (void**)&oCreateIL);
    Patch(cv, 9, (void*)HkPSSetShader, (void**)&oPSSetShader);
    Patch(cv, 11, (void*)HkVSSetShader, (void**)&oVSSetShader);   // 2.2.0-dev.437 (DrawVs)
    // texture uploads (texreplace.inc): in the code where possible (the game may not call through this vtable)
    g_fix13 = GetModuleHandleA("NFS13Fix.asi") != 0;   // 2.2.0-dev.155
    if (g_fix13) {   // (2.2.0-dev.156: a test switch: NewLook_nofix13.txt by the asi = as if it were not there)
        char nf[MAX_PATH]; _snprintf(nf, MAX_PATH - 1, "%sNewLook_nofix13.txt", g_dir); nf[MAX_PATH - 1] = 0;
        if (GetFileAttributesA(nf) != INVALID_FILE_ATTRIBUTES) { g_fix13 = false; Log("NFS13Fix in the game, its handling off (NewLook_nofix13.txt)"); }
    }
    if (g_fix13) {
        // 2.2.0-dev.157: with ReShade the contexts share one vtable (in its dll) which NFS13Fix (libmem) changes in place,
        // already for the game's throwaway devices: Direct3D's own read from the dll on disk then
        g_rawOM = (RawOMSetRTFn)cv[33];
        g_rawSmp = (RawPSSmpFn)cv[10];
        if (IsFix13Code(cv[33])) { void* p = PristineSlot(cv + 33); g_rawOM = p ? (RawOMSetRTFn)p : 0; }
        if (IsFix13Code(cv[10])) { void* p = PristineSlot(cv + 10); g_rawSmp = p ? (RawPSSmpFn)p : 0; }
        {
            char m1[160], m2[160];
            Log("NFS13Fix: Direct3D's targets %s, samplers %s", g_rawOM ? ModuleOf((void*)g_rawOM, m1, 160) : "not found (through its hook)",
                g_rawSmp ? ModuleOf((void*)g_rawSmp, m2, 160) : "not found (through its hook)");
        }
        g_omLaterVt = cv;
        Log("NFS13Fix in the game: our binds past its hooks; our Draw / DrawIndexed / UpdateSubresource hooks after its own");
    }
    if (!(g_fix13 && Fix13Hook(cv[48], (void*)HkUpdSub, (void**)&oUpdSub, (void**)&oUpdSubNext, "UpdateSubresource"))) {
        oUpdSub = (UpdSubFn)InlineHook(cv[48], (void*)HkUpdSub, "UpdateSubresource");
        if (!oUpdSub) Patch(cv, 48, (void*)HkUpdSub, (void**)&oUpdSub);
        oUpdSubNext = oUpdSub;
    }
    oMap = (MapFn)InlineHook(cv[14], (void*)HkMap, "Map");
    if (!oMap) Patch(cv, 14, (void*)HkMap, (void**)&oMap);
    oUnmap = (UnmapFn)InlineHook(cv[15], (void*)HkUnmap, "Unmap");
    if (!oUnmap) Patch(cv, 15, (void*)HkUnmap, (void**)&oUnmap);
    oCopyRes = (CopyResFn)InlineHook(cv[47], (void*)HkCopyRes, "CopyResource");
    if (!oCopyRes) Patch(cv, 47, (void*)HkCopyRes, (void**)&oCopyRes);
    oCopySub = (CopySubFn)InlineHook(cv[46], (void*)HkCopySub, "CopySubresourceRegion");
    if (!oCopySub) Patch(cv, 46, (void*)HkCopySub, (void**)&oCopySub);
    oPSSetSRV = (PSSetSRVFn)InlineHook(cv[8], (void*)HkPSSetSRV, "PSSetShaderResources");
    if (!oPSSetSRV) Patch(cv, 8, (void*)HkPSSetSRV, (void**)&oPSSetSRV);
    oVSSetCB = (VSSetCBFn)InlineHook(cv[7], (void*)HkVSSetCB, "VSSetConstantBuffers");   // 2.2.0-dev.459 (engtok.inc: the binding mirrored)
    if (!oVSSetCB) Patch(cv, 7, (void*)HkVSSetCB, (void**)&oVSSetCB);
    {
        char m1[160], m2[160], m3[160];
        Log("vtable entries: PSSetShader %p (%s), Draw %p (%s), DrawIndexed %p (%s)", cv[9], ModuleOf(cv[9], m1, 160),
            cv[13], ModuleOf(cv[13], m2, 160), cv[12], ModuleOf(cv[12], m3, 160));
    }
    // draws: hook the code itself (the game may not call through this vtable); fall back to the vtable
    if (!(g_fix13 && Fix13Hook(cv[12], (void*)HkDrawIndexed, (void**)&oDrawIndexed, (void**)&oDrawIndexedNext, "DrawIndexed"))) {
        oDrawIndexed = (DrawIndexedFn)InlineHook(cv[12], (void*)HkDrawIndexed, "DrawIndexed");
        if (!oDrawIndexed) Patch(cv, 12, (void*)HkDrawIndexed, (void**)&oDrawIndexed);
        oDrawIndexedNext = oDrawIndexed;
    }
    if (!(g_fix13 && Fix13Hook(cv[13], (void*)HkDraw, (void**)&oDraw, (void**)&oDrawNext, "Draw"))) {
        oDraw = (DrawFn)InlineHook(cv[13], (void*)HkDraw, "Draw");
        if (!oDraw) Patch(cv, 13, (void*)HkDraw, (void**)&oDraw);
        oDrawNext = oDraw;
    }
    oDrawIndexedInstanced = (DrawIndexedInstancedFn)InlineHook(cv[20], (void*)HkDrawIndexedInstanced, "DrawIndexedInstanced");
    if (!oDrawIndexedInstanced) Patch(cv, 20, (void*)HkDrawIndexedInstanced, (void**)&oDrawIndexedInstanced);
    oDrawInstanced = (DrawInstancedFn)InlineHook(cv[21], (void*)HkDrawInstanced, "DrawInstanced");
    if (!oDrawInstanced) Patch(cv, 21, (void*)HkDrawInstanced, (void**)&oDrawInstanced);
    Patch(cv, 38, (void*)HkDrawAuto, (void**)&oDrawAuto);
    Patch(cv, 39, (void*)HkDrawIdxIndirect, (void**)&oDrawIdxIndirect);
    Patch(cv, 40, (void*)HkDrawInstIndirect, (void**)&oDrawInstIndirect);
    Patch(cv, 58, (void*)HkExecList, (void**)&oExecList);
    if (!g_omLaterVt) Patch(cv, 33, (void*)HkOMSetRT, (void**)&oOMSetRT);   // (2.2.0-dev.153: OMSetRenderTargets; with NFS13Fix at the first Present)
    Patch(cv, 34, (void*)HkOMSetRTUAV, (void**)&oOMSetRTUAV);   // (OMSetRenderTargetsAndUnorderedAccessViews)
    Patch(cv, 110, (void*)HkClearState, (void**)&oClearState);
    Patch(cv, 29, (void*)HkGetData, (void**)&oGetData);   // 1.82b (hitch.inc)
    Patch(cv, 111, (void*)HkFlush, (void**)&oFlush);
    Log("context %p vtable %p, device %p vtable %p", ctx, cv, dev, dv);
    if (!g_dev) { g_dev = dev; g_dev->AddRef(); }
    g_fl = g_dev->GetFeatureLevel();
    Log("hooked the game's D3D11 device (feature level %x)", (unsigned)g_fl);
    // 2.2.0-dev.260: noted for NewLookCC.exe (its targets: ps_4_1 + LS_CMP from 10.1 up, as ShWorker)
    if (g_cacheDir[0]) { char fp[MAX_PATH]; sprintf(fp, "%sfeaturelevel.txt", g_cacheDir); if (FILE* f = fopen(fp, "w")) { fprintf(f, "%x\n", (unsigned)g_fl); fclose(f); } }
}

// 1.65: the overlay's view of the back buffer (DrawOverlay, WeOverlay) was kept for good: DXGI refuses ResizeBuffers while
// anything holds a back buffer (a resolution change in the game's options, a full-screen switch). Let go first.
typedef HRESULT(STDMETHODCALLTYPE* ResizeBuffersFn)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
static ResizeBuffersFn oResizeBuffers;
static HRESULT STDMETHODCALLTYPE HkResizeBuffers(IDXGISwapChain* sc, UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT fl)
{
    static __declspec(thread) int s_in;   // (2.2.0-dev.156)
    if (s_in && (g_cleanResize || g_realResize)) { ReNote("ResizeBuffers"); return ((ResizeBuffersFn)(g_cleanResize ? g_cleanResize : g_realResize))(sc, n, w, h, f, fl); }
    ReGuard reGuard(s_in);
    if (g_bbRtv) { g_bbRtv->Release(); g_bbRtv = 0; }
    g_bbTex = 0;
    HRESULT hr = oResizeBuffers(sc, n, w, h, f, fl);
    Log("swap chain resized to %ux%u: %08lx", w, h, hr);
    return hr;
}

static void HookSwapChain(IDXGISwapChain* sc)
{
    if (!sc || InterlockedExchange(&g_scHooked, 1)) return;
    g_realPresent = PristineSlot(*(void***)sc + 8);   // (2.2.0-dev.156)
    g_realResize = PristineSlot(*(void***)sc + 13);
    g_cleanPresent = CleanEntry(g_realPresent);   // (2.2.0-dev.162)
    g_cleanResize = CleanEntry(g_realResize);
    Log("DXGI's own past others' code jumps: Present %s, ResizeBuffers %s", g_cleanPresent ? "yes" : "no", g_cleanResize ? "yes" : "no");
    Patch(*(void***)sc, 8, (void*)HkPresent, (void**)&oPresent);
    Patch(*(void***)sc, 13, (void*)HkResizeBuffers, (void**)&oResizeBuffers);
    if (WinMode()) Patch(*(void***)sc, 10, (void*)HkSetFs, (void**)&oSetFs);   // (2.2.0-dev.412: window mode)
    { char m1[160], m2[160]; Log("Present: was %s, DXGI's own %s", ModuleOf(oPresent, m1, 160), g_realPresent ? ModuleOf(g_realPresent, m2, 160) : "not found"); }
    Log("hooked the game's swap chain");
}

static HRESULT STDMETHODCALLTYPE HkCreateSwapChain(IDXGIFactory* f, IUnknown* dev, DXGI_SWAP_CHAIN_DESC* d, IDXGISwapChain** sc)
{
    static __declspec(thread) int s_in;   // (2.2.0-dev.156)
    if (s_in && g_realCreateSc) { ReNote("CreateSwapChain"); return ((CreateSwapChainFn)g_realCreateSc)(f, dev, d, sc); }
    ReGuard reGuard(s_in);
    if (d && WinMode() && !d->Windowed) { d->Windowed = TRUE; Log("window mode: the game's swap chain made windowed"); }   // (2.2.0-dev.412)
    HRESULT hr = oCreateSwapChain(f, dev, d, sc);
    if (SUCCEEDED(hr)) WinTake(d);
    // (2.2.0-dev.163: NFS13Fix makes a throwaway swap chain before the game's device: hooked then, ours went in before the
    // Steam overlay's (the other way round than without it: Present round and round); with it the game's own one only)
    if (SUCCEEDED(hr) && sc && GetModuleHandleA("NFS13Fix.asi") && !g_devHooked) { Log("(NFS13Fix: a throwaway swap chain, not hooked)"); return hr; }
    if (SUCCEEDED(hr) && sc) HookSwapChain(*sc);
    return hr;
}

static void HookFactory(void* f)
{
    if (!f || InterlockedExchange(&g_factHooked, 1)) return;
    g_realCreateSc = PristineSlot(*(void***)f + 10);   // (2.2.0-dev.156)
    Patch(*(void***)f, 10, (void*)HkCreateSwapChain, (void**)&oCreateSwapChain);
    Log("hooked the DXGI factory");
}

static HRESULT WINAPI HkCreateDevice(IDXGIAdapter* a, D3D_DRIVER_TYPE t, HMODULE m, UINT fl, const D3D_FEATURE_LEVEL* fls,
                                     UINT n, UINT sdk, ID3D11Device** dev, D3D_FEATURE_LEVEL* got, ID3D11DeviceContext** ctx)
{
    HRESULT hr = oCreateDevice(a, t, m, fl, fls, n, sdk, dev, got, ctx);
    Log("game called D3D11CreateDevice: %08lx", hr);
    // 2.2.0-dev.157: NFS13Fix asks for a context for the game's throwaway devices too (its hook always does): with it
    // there only the device made with the swap chain is the game's (ours were made on a dead one: black, a crash)
    if (GetModuleHandleA("NFS13Fix.asi")) { if (SUCCEEDED(hr) && dev && ctx) Log("(NFS13Fix: a throwaway device, not ours)"); return hr; }
    if (SUCCEEDED(hr) && dev && ctx) HookDevice(*dev, *ctx);
    return hr;
}

static HRESULT WINAPI HkCreateDeviceSC(IDXGIAdapter* a, D3D_DRIVER_TYPE t, HMODULE m, UINT fl, const D3D_FEATURE_LEVEL* fls,
                                       UINT n, UINT sdk, const DXGI_SWAP_CHAIN_DESC* sd, IDXGISwapChain** sc,
                                       ID3D11Device** dev, D3D_FEATURE_LEVEL* got, ID3D11DeviceContext** ctx)
{
    DXGI_SWAP_CHAIN_DESC wsd;   // (2.2.0-dev.412: window mode: the game's swap chain windowed)
    if (sd && sc && WinMode() && !sd->Windowed) { wsd = *sd; wsd.Windowed = TRUE; sd = &wsd; Log("window mode: the game's swap chain made windowed"); }
    // 2.2.0-dev.524: ini [NewLook] FeatureLevel = 0 (as the game asks: 10.0) / 100 / 101 / 110 / 111: the game's device
    // asked for from that level down to 10.0 (a test; not in the menu). Only the call that makes the swap chain (the
    // game's device; NFS13Fix's probes untouched); failing, the game's own list again.
    static const D3D_FEATURE_LEVEL kFlDown[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
    int flIni = sd && sc && g_iniPath[0] ? GetPrivateProfileIntA("NewLook", "FeatureLevel", 0, g_iniPath) : 0;
    int fl0 = flIni == 111 ? 0 : flIni == 110 ? 1 : flIni == 101 ? 2 : flIni == 100 ? 3 : -1;
    HRESULT hr = E_FAIL;
    if (fl0 >= 0) {
        hr = oCreateDeviceSC(a, t, m, fl, kFlDown + fl0, 4 - fl0, sdk, sd, sc, dev, got, ctx);
        Log("FeatureLevel=%d (ini): the game's device asked for %x down to a000: %08lx%s", flIni, (unsigned)kFlDown[fl0], hr,
            FAILED(hr) ? " (failed: the game's own list)" : "");
    }
    if (fl0 < 0 || FAILED(hr)) hr = oCreateDeviceSC(a, t, m, fl, fls, n, sdk, sd, sc, dev, got, ctx);
    if (SUCCEEDED(hr) && sd && sc) WinTake(sd);
    Log("game called D3D11CreateDeviceAndSwapChain: %08lx", hr);
    {   // 2.2.0-dev.159: what tells the game's probes from its device (NFS13Fix asks for a device in all of them)
        char mod[160];
        Log("  from %s: adapter %p type %d flags %x levels %u (%x) desc %ux%u fmt %d bufs %u window %p windowed %d swap %d | sc %d dev %d ctx %d",
            ModuleOf(_ReturnAddress(), mod, sizeof(mod)), a, (int)t, fl, n, n && fls ? (unsigned)fls[0] : 0,
            sd ? sd->BufferDesc.Width : 0, sd ? sd->BufferDesc.Height : 0, sd ? (int)sd->BufferDesc.Format : -1,
            sd ? sd->BufferCount : 0, sd ? (void*)sd->OutputWindow : 0, sd ? sd->Windowed : -1, sd ? (int)sd->SwapEffect : -1,
            sc != 0, dev != 0, ctx != 0);
    }
    if (SUCCEEDED(hr)) {
        // (2.2.0-dev.159: D3D11CreateDevice comes here too, from inside d3d11, with no swap chain: the game's probes,
        // given a context by NFS13Fix: with it only the call that makes a swap chain is the game's device)
        if (GetModuleHandleA("NFS13Fix.asi") && !(sd && sc)) { if (dev && ctx) Log("(NFS13Fix: a probe device, not ours)"); }
        else if (dev && ctx) HookDevice(*dev, *ctx);
        if (sc) HookSwapChain(*sc);
    }
    return hr;
}

static HRESULT WINAPI HkCreateFactory(REFIID id, void** f)
{
    HRESULT hr = oCreateFactory(id, f);
    if (SUCCEEDED(hr) && f) HookFactory(*f);
    return hr;
}

static HRESULT WINAPI HkCreateFactory1(REFIID id, void** f)
{
    HRESULT hr = oCreateFactory1(id, f);
    if (SUCCEEDED(hr) && f) HookFactory(*f);
    return hr;
}

// dev.47: the length of a few plain function-start instructions (no jumps, nothing relative to where they are), to move
// whole ones into a trampoline: DXVK's exports (gcc) start "sub esp, n" / "push ebp; mov ebp, esp", not the hot-patch one.
// 0: not one of those.
static int PrologueLen(const unsigned char* p)
{
    if (p[0] == 0x55 || p[0] == 0x53 || p[0] == 0x56 || p[0] == 0x57) return 1;   // push ebp / ebx / esi / edi
    if ((p[0] == 0x89 && p[1] == 0xE5) || (p[0] == 0x8B && p[1] == 0xEC) || (p[0] == 0x8B && p[1] == 0xFF)) return 2;   // mov ebp, esp; mov edi, edi
    if (p[0] == 0x83 && p[1] == 0xEC) return 3;   // sub esp, imm8
    if (p[0] == 0x81 && p[1] == 0xEC) return 6;   // sub esp, imm32
    if (p[0] == 0x8B && (p[1] & 0xC7) == 0x44 && p[2] == 0x24) return 4;   // mov r32, [esp + imm8]
    return 0;
}

static void* Detour(HMODULE mod, const char* name, void* hook)
{
    unsigned char* fn = (unsigned char*)GetProcAddress(mod, name);
    if (!fn) { Log("cannot hook %s (not found)", name); return 0; }
    static const unsigned char pro[5] = { 0x8B, 0xFF, 0x55, 0x8B, 0xEC };
    unsigned char* tr = (unsigned char*)VirtualAlloc(0, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tr) return 0;
    char m[160];
    if (!memcmp(fn, pro, 5)) {   // the hot-patch start: moved into the trampoline
        memcpy(tr, fn, 5);
        tr[5] = 0xE9;
        *(long*)(tr + 6) = (long)((fn + 5) - (tr + 10));
    } else if (fn[0] == 0xE9) {   // already hooked (ReShade and the like load first): ours goes in front, theirs runs next
        unsigned char* t = fn + 5 + *(long*)(fn + 1);
        Log("%s is hooked already (jump to %p, %s): chained", name, t, ModuleOf(t, m, sizeof(m)));
        tr[0] = 0xE9;
        *(long*)(tr + 1) = (long)(t - (tr + 5));
    } else if (fn[0] == 0xFF && fn[1] == 0x25) {   // jmp [address]
        void** at = *(void***)(fn + 2);
        Log("%s is hooked already (jump via %p to %p, %s): chained", name, at, *at, ModuleOf(*at, m, sizeof(m)));
        tr[0] = 0xFF; tr[1] = 0x25; *(void***)(tr + 2) = at;
    } else if (fn[0] == 0x68 && fn[5] == 0xC3) {   // push address; ret
        memcpy(tr, fn, 6);
        Log("%s is hooked already (push/ret to %p): chained", name, *(void**)(fn + 1));
    } else if (PrologueLen(fn)) {   // (dev.47) whole plain instructions moved, 5 bytes or more
        int len = 0;
        while (len < 5) { int k = PrologueLen(fn + len); if (!k) break; len += k; }
        if (len < 5) {
            Log("cannot hook %s (unexpected start %02x %02x %02x %02x %02x %02x)", name, fn[0], fn[1], fn[2], fn[3], fn[4], fn[5]);
            VirtualFree(tr, 0, MEM_RELEASE);
            return 0;
        }
        memcpy(tr, fn, len);
        tr[len] = 0xE9;
        *(long*)(tr + len + 1) = (long)((fn + len) - (tr + len + 5));
        Log("%s: its first %d bytes moved (a plain start)", name, len);
    } else {
        Log("cannot hook %s (unexpected start %02x %02x %02x %02x %02x %02x)", name, fn[0], fn[1], fn[2], fn[3], fn[4], fn[5]);
        VirtualFree(tr, 0, MEM_RELEASE);
        return 0;
    }
    DWORD old;
    VirtualProtect(fn, 5, PAGE_EXECUTE_READWRITE, &old);
    fn[0] = 0xE9;
    *(long*)(fn + 1) = (long)((unsigned char*)hook - (fn + 5));
    VirtualProtect(fn, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, 5);
    return tr;
}

// Logs crashes (with module and offset) so a failing start can be traced.
static volatile LONG g_crashLogs;
static LONG CALLBACK CrashLogger(EXCEPTION_POINTERS* e)
{
    DWORD code = e->ExceptionRecord->ExceptionCode;
    if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION && code != EXCEPTION_STACK_OVERFLOW &&
        code != EXCEPTION_INT_DIVIDE_BY_ZERO && code != EXCEPTION_PRIV_INSTRUCTION) return EXCEPTION_CONTINUE_SEARCH;
    if (InterlockedIncrement(&g_crashLogs) > 20) return EXCEPTION_CONTINUE_SEARCH;
    InterlockedExchange(&g_logSync, 1);   // (2.2.0-dev.222: from here the log written at once, the queue first)
    void* at = e->ExceptionRecord->ExceptionAddress;
    HMODULE m = 0;
    char name[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)at, &m))
        GetModuleFileNameA(m, name, MAX_PATH);
    const char* base = strrchr(name, 92);
    Log("exception %08lx at %p (%s+%lx), thread %lu%s, data %p", code, at, base ? base + 1 : name,
        (unsigned long)((char*)at - (char*)m), GetCurrentThreadId(), GetCurrentThreadId() == g_renderTid ? " (render thread)" : "",
        e->ExceptionRecord->NumberParameters > 1 ? (void*)e->ExceptionRecord->ExceptionInformation[1] : 0);
    // return addresses on the stack (values right after a call instruction inside a module)
    char chain[640] = "";
    int found = 0;
    DWORD* sp = (DWORD*)e->ContextRecord->Esp;
    DWORD* top = (DWORD*)((NT_TIB*)NtCurrentTeb())->StackBase;
    for (DWORD* q = sp; q < top && q < sp + 2048 && found < 12; ++q) {
        const unsigned char* v = (const unsigned char*)*q;
        HMODULE vm = 0;
        if ((size_t)v < 0x10000 || !GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)v, &vm))
            continue;
        if ((size_t)(v - (const unsigned char*)vm) < 0x1000) continue;
        if (v[-5] != 0xE8 && v[-6] != 0xFF && v[-2] != 0xFF && v[-3] != 0xFF) continue;   // not after a call
        char mn[MAX_PATH];
        GetModuleFileNameA(vm, mn, MAX_PATH);
        const char* b2 = strrchr(mn, 92);
        size_t l = strlen(chain);
        _snprintf(chain + l, sizeof(chain) - l - 1, " %s+%lx", b2 ? b2 + 1 : mn, (unsigned long)(v - (const unsigned char*)vm));
        ++found;
    }
    Log("exception stack:%s", chain);
    return EXCEPTION_CONTINUE_SEARCH;
}

// dev.46: DXVK (D3D11 on Vulkan) in the game folder is not a proxy over the system's d3d11: it is the D3D11 itself, the
// system's one is never called. Told apart by its own name inside the file.
static bool IsDxvk(const char* path)
{
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    static char buf[1 << 20];
    bool hit = false;
    size_t n;
    while (!hit && (n = fread(buf, 1, sizeof(buf), f)) > 0)
        for (size_t i = 0; i + 4 <= n && !hit; ++i) if (buf[i] == 'D' && buf[i + 1] == 'X' && buf[i + 2] == 'V' && buf[i + 3] == 'K') hit = true;
    fclose(f);
    return hit;
}

static void InstallHooks()
{
    // the system's d3d11 / dxgi, by full path: a ReShade (or other) proxy d3d11.dll / dxgi.dll in the game folder
    // wraps the device; hooking its exports would put our hooks into its code. The real device under it is hooked.
    char sys[MAX_PATH], path[MAX_PATH];
    GetSystemDirectoryA(sys, MAX_PATH);   // a 32-bit process: redirected to SysWOW64
    static const char* proxies[] = { "d3d11.dll", "dxgi.dll", "d3d9.dll", "opengl32.dll", "dinput8.dll", "version.dll", "winmm.dll" };
    for (int k = 0; k < 7; ++k) {
        // the game folder is the parent of scripts\ (or the folder itself)
        char game[MAX_PATH];
        strcpy(game, g_dir);
        size_t gl = strlen(game);
        if (gl > 8 && !_stricmp(game + gl - 8, "scripts\\")) game[gl - 8] = 0;
        sprintf(path, "%s%s", game, proxies[k]);
        if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) Log("in the game folder: %s (a proxy / loader: ReShade or an ASI loader)", proxies[k]);
    }
    char game[MAX_PATH];
    strcpy(game, g_dir);
    {
        size_t gl = strlen(game);
        if (gl > 8 && !_stricmp(game + gl - 8, "scripts\\")) game[gl - 8] = 0;
    }
    sprintf(path, "%sd3d11.dll", game);
    bool dxvk = GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES && IsDxvk(path);
    if (!dxvk) sprintf(path, "%s\\d3d11.dll", sys);
    HMODULE d3d = LoadLibraryA(path);
    sprintf(path, "%sdxgi.dll", game);
    if (!(dxvk && GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES && IsDxvk(path))) sprintf(path, "%s\\dxgi.dll", sys);
    HMODULE dxgi = LoadLibraryA(path);
    if (dxvk) Log("DXVK (D3D11 on Vulkan) in the game folder: its d3d11 / dxgi hooked, not the system's");
    {
        char m1[MAX_PATH] = "", m2[MAX_PATH] = "";
        if (d3d) GetModuleFileNameA(d3d, m1, MAX_PATH);
        if (dxgi) GetModuleFileNameA(dxgi, m2, MAX_PATH);
        Log("hooking the system's %s and %s", m1, m2);
    }
    if (d3d) {
        oCreateDevice = (CreateDeviceFn)Detour(d3d, "D3D11CreateDevice", (void*)HkCreateDevice);
        oCreateDeviceSC = (CreateDeviceSCFn)Detour(d3d, "D3D11CreateDeviceAndSwapChain", (void*)HkCreateDeviceSC);
    }
    if (dxgi) {
        oCreateFactory = (CreateFactoryFn)Detour(dxgi, "CreateDXGIFactory", (void*)HkCreateFactory);
        oCreateFactory1 = (CreateFactoryFn)Detour(dxgi, "CreateDXGIFactory1", (void*)HkCreateFactory1);
    }
    Log("waiting for the game to create its D3D11 device");
}

// 1.64: the mod was NFSLight before: its files in scripts\ (settings, lamp map, zones, world edits, cache ...) renamed
// NFSLight* -> NewLook* (not over a NewLook one already there), the ini's section [NFSLight] -> [NewLook]. An old
// NFSLight.asi still beside us would hook the same game twice: it is renamed .old and this start does nothing (the old
// one may already be running with those files); the next start is ours alone.
static bool MigrateOldNames()
{
    char p[MAX_PATH], q[MAX_PATH];
    sprintf(p, "%sNFSLight.asi", g_dir);
    if (GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES) {
        sprintf(q, "%sNFSLight.asi.old", g_dir);
        DeleteFileA(q);
        MoveFileA(p, q);
        return false;
    }
    sprintf(p, "%sNFSLight*", g_dir);
    WIN32_FIND_DATAA fd;
    HANDLE fh = FindFirstFileA(p, &fd);
    if (fh == INVALID_HANDLE_VALUE) return true;
    static char names[64][MAX_PATH];
    int n = 0;
    do if (n < 64 && strncmp(fd.cFileName, "NFSLight", 8) == 0) strcpy(names[n++], fd.cFileName); while (FindNextFileA(fh, &fd));
    FindClose(fh);
    for (int k = 0; k < n; ++k) {
        const char* rest = names[k] + 8;
        if (!_stricmp(rest, ".hlsl") || !_stricmp(rest, ".log") || !_stricmp(rest, "_cache") || !_stricmp(rest, ".asi.old")) continue;
        sprintf(p, "%s%s", g_dir, names[k]);
        sprintf(q, "%sNewLook%s", g_dir, rest);
        if (GetFileAttributesA(q) != INVALID_FILE_ATTRIBUTES || !MoveFileA(p, q)) continue;
        if (!_stricmp(rest, ".ini")) {   // its section
            FILE* f = fopen(q, "rb");
            if (!f) continue;
            fseek(f, 0, SEEK_END);
            long sz = ftell(f);
            fseek(f, 0, SEEK_SET);
            char* b = (char*)malloc(sz + 1);
            size_t got = fread(b, 1, sz, f);
            fclose(f);
            b[got] = 0;
            char* sec = strstr(b, "[NFSLight]");
            if (sec && (f = fopen(q, "wb")) != 0) {
                fwrite(b, 1, sec - b, f);
                fputs("[NewLook]", f);
                fputs(sec + 10, f);
                fclose(f);
            }
            free(b);
        }
    }
    return true;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logLock);
        InitializeCriticalSection(&g_ctxLock);
        InitializeCriticalSection(&g_passLock);
        GetModuleFileNameA(h, g_dir, MAX_PATH);
        char* s = strrchr(g_dir, '\\');
        if (s) s[1] = 0;
        sprintf(g_logPath, "%sNewLook.log", g_dir);
        if (!MigrateOldNames()) {   // an old NFSLight.asi was here (now .old): nothing this start
            DeleteFileA(g_logPath);
            Log("NewLook 1.71: an old NFSLight.asi was in scripts (renamed NFSLight.asi.old): restart the game");
            return TRUE;
        }
        sprintf(g_iniPath, "%sNewLook.ini", g_dir);
        sprintf(g_hlslPath, "%sNewLook.hlsl", g_dir);
        DeleteFileA(g_logPath);
        LoadIni();
        PresetMemLoad();
        MenuInit();
        sprintf(g_mapPath, "%sNewLook_lamps.txt", g_dir);
        sprintf(g_presetPath, "%sNewLook_lamp_presets.txt", g_dir);
        sprintf(g_tplPath, "%sNewLook_lamp_templates.txt", g_dir);
        sprintf(g_bsPath, "%sNewLook_lamp_samples.txt", g_dir);   // (2.2.0-dev.409)
        sprintf(g_zonePath, "%sNewLook_zones.txt", g_dir);
        sprintf(g_wePath, "%sNewLook_world.txt", g_dir);
        sprintf(g_bptPath, "%sNewLook_bench_points.txt", g_dir);
        PresetsLoad();
        MapLoad();
        TplLoad();
        LpLoad();   // (2.2.0-dev.409)
        ZoneLoad();
        WeLoad();
        BptLoad();
        Log("NewLook " NL_VERSION " loaded");
        AddVectoredExceptionHandler(0, CrashLogger);
        InstallHooks();
    }
    return TRUE;
}
