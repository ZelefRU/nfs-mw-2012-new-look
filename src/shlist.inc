// 2.2.0-dev.260: out of newlook.cpp: NewLook.hlsl's shaders, compiled by ShCompileAll and by NewLookCC.exe (nlcc.cpp)
// the game runs D3D11 at feature level 10.x: shader model 4.0
struct ShEntry { const char* entry; const char* target; bool depth, blend; int lean; };
static const int kShN = 123;   // (2.2.0-dev.529: + the motion blur: PS_MbVel, PS_MbTile, PS_MbNbr, PS_MbWheelA, PS_MbWheelB, PS_MbGather, PS_MbAlpha)   // (2.2.0-dev.526: + CS_Tiles, cs_5_0: FL 11 only)   // (2.2.0-dev.501: + PS_WetAlb)   // (2.2.0-dev.429: + PS_LampSeen)   // (2.2.0-dev.418: + PS_EditorOv)   // (2.2.0-dev.397: + PS_Rays)   // (2.2.0-dev.391: + PS_HueTone)   // (2.2.0-dev.377: + PS_MshKeepF, PS_MshSmooth)   // (2.2.0-dev.376: + the snow's mesh: VS_MshScatter, PS_MshScatter, VS_MshFull, PS_MshKeep, VS_MshMesh, PS_MshMesh)   // (2.2.0-dev.347: + VS_Bolt, PS_Bolt)   // (2.2.0-dev.271: + PS_LampsB1, PS_LampsB1D, PS_LampsB2, PS_LampRayMark, PS_LampRayTint, PS_CarBlk16, PS_CarBlk8)   // (2.2.0-dev.270: + PS_LampsBD, PS_LampPenTint)   // (2.2.0-dev.269: + PS_BakePre, PS_LampsBk0, PS_LampsABk0)   // (2.2.0-dev.268: + PS_LampsBk, PS_LampsABk)   // (2.2.0-dev.264: + VS_SurfScan, PS_SurfScan)   // (2.2.0-dev.263: + PS_StarWiden)   // (2.2.0-dev.247: + VS_StarMask, PS_StarMask)   // (2.2.0-dev.238: + 3 star filter shaders; dev.242: PS_StarBright, PS_StarStreak, PS_StarAdd)   // (2.2.0-dev.167: + VS_LampProbe, PS_LampProbe)   // (2.2.0-dev.138: PS_LampsH, PS_LampsBH out)   // (2.2.0-dev.22: + PS_LampGlow)
static const ShEntry kShList[kShN] = {
    { "PS_Sun", "ps_4_0", false, false }, { "PS_Sun", "ps_4_0", true, false },
    { "PS_Sun", "ps_4_0", false, true },  { "PS_Sun", "ps_4_0", true, true },
    { "PS_Half", "ps_4_0", false, false }, { "PS_GIBlur", "ps_4_0", false, false },
    { "PS_Air", "ps_4_0", false, false },  { "VS_Overlay", "vs_4_0", false, false },
    { "PS_Overlay", "ps_4_0", false, false }, { "PS_Snap", "ps_4_0", false, false },
    { "PS_Cam", "ps_4_0", false, false }, { "PS_Emit", "ps_4_0", false, false },
    { "PS_Editor", "ps_4_0", false, false }, { "PS_Tiles", "ps_4_0", false, false },
    { "PS_Lamps", "ps_4_0", false, false }, { "PS_Grade", "ps_4_0", false, false },
    { "PS_ABlur", "ps_4_0", false, false }, { "PS_SSR", "ps_4_0", false, false },
    { "PS_SSRApply", "ps_4_0", false, false }, { "PS_SSRBlur", "ps_4_0", false, false },
    { "PS_LampFix", "ps_4_0", false, false }, { "PS_WetGlossMul", "ps_4_0", false, false },
    { "PS_WetGlossAdd", "ps_4_0", false, false }, { "PS_SunMask", "ps_4_0", false, false },
    { "PS_SunTemporal", "ps_4_0", false, false }, { "PS_SunUp", "ps_4_0", false, false },
    { "PS_SkyPano", "ps_4_0", false, false }, { "PS_CityShadow", "ps_4_0", false, false },
    { "PS_CarGlass", "ps_4_0", false, false },   // (1.81)
    { "VS_Rain", "vs_4_0", false, false }, { "PS_Rain", "ps_4_0", false, false },   // (1.83)
    { "VS_Splash", "vs_4_0", false, false }, { "PS_Splash", "ps_4_0", false, false },
    { "VS_Lens", "vs_4_0", false, false }, { "PS_Lens", "ps_4_0", false, false },   // (1.84)
    { "PS_SSRSharp", "ps_4_0", false, false },   // (1.98)
    { "PS_TileZ", "ps_4_0", false, false },      // (1.98f)
    { "PS_CbFill", "ps_4_0", false, false },     // (2.1.0)
    // 2.1.0 (SunLean): PS_Sun without the debug views (SUN_LEAN 1), nor the lamps (2)
    { "PS_Sun", "ps_4_0", false, false, 1 }, { "PS_Sun", "ps_4_0", true, false, 1 },
    { "PS_Sun", "ps_4_0", false, true, 1 },  { "PS_Sun", "ps_4_0", true, true, 1 },
    { "PS_Sun", "ps_4_0", false, false, 2 }, { "PS_Sun", "ps_4_0", true, false, 2 },
    { "PS_Sun", "ps_4_0", false, true, 2 },  { "PS_Sun", "ps_4_0", true, true, 2 },
    { "PS_SSRAir", "ps_4_0", false, false },     // (2.1.0: AirMerge)
    { "PS_Season", "ps_4_0", false, false },     // (2.1.0: season.inc)
    { "VS_Leaf", "vs_4_0", false, false }, { "PS_Leaf", "ps_4_0", false, false },
    { "VS_Trail", "vs_4_0", false, false }, { "PS_Trail", "ps_4_0", false, false },
    { "VS_Smoke", "vs_4_0", false, false }, { "PS_Smoke", "ps_4_0", false, false },
    { "VS_SmokeUp", "vs_4_0", false, false }, { "PS_SmokeUp", "ps_4_0", false, false },   // (dev.57)
    { "VS_Plate", "vs_4_0", false, false }, { "PS_Plate", "ps_4_0", false, false },
    { "VS_TrPath", "vs_4_0", false, false }, { "PS_TrPath", "ps_4_0", false, false },
    { "PS_PhotoBlur", "ps_4_0", false, false }, { "PS_PhotoDof", "ps_4_0", false, false },
    { "PS_LampGlow", "ps_4_0", false, false },
    { "PS_StarBright", "ps_4_0", false, false }, { "PS_StarStreak", "ps_4_0", false, false }, { "PS_StarAdd", "ps_4_0", false, false },   // (2.2.0-dev.242)
    { "VS_StarMask", "vs_4_0", false, false }, { "PS_StarMask", "ps_4_0", false, false },   // (2.2.0-dev.247)
    { "PS_StarWiden", "ps_4_0", false, false },   // (2.2.0-dev.263)
    { "VS_FarLamps", "vs_4_0", false, false }, { "PS_FarLamps", "ps_4_0", false, false },
    { "PS_LampsLite", "ps_4_0", false, false },
    { "PS_LampsA", "ps_4_0", false, false }, { "PS_LampsB", "ps_4_0", false, false },
    { "PS_LampFull", "ps_4_0", false, false }, { "PS_LampFullAll", "ps_4_0", false, false }, { "PS_GlowWarp", "ps_4_0", false, false }, { "PS_SSRDbg", "ps_4_0", false, false },
    { "VS_LampProbe", "vs_4_0", false, false }, { "PS_LampProbe", "ps_4_0", false, false },
    { "VS_FarGlow", "vs_4_0", false, false }, { "PS_FarGlow", "ps_4_0", false, false },
    { "VS_FarCone", "vs_4_0", false, false }, { "PS_FarCone", "ps_4_0", false, false },
    { "VS_SurfScan", "vs_4_0", false, false }, { "PS_SurfScan", "ps_4_0", false, false },
    { "PS_LampsBk", "ps_4_0", false, false }, { "PS_LampsABk", "ps_4_0", false, false },   // (2.2.0-dev.268)
    { "PS_BakePre", "ps_4_0", false, false }, { "PS_LampsBk0", "ps_4_0", false, false }, { "PS_LampsABk0", "ps_4_0", false, false },   // (2.2.0-dev.269)
    { "PS_LampsBD", "ps_4_0", false, false }, { "PS_LampPenTint", "ps_4_0", false, false },   // (2.2.0-dev.270)
    { "PS_LampsB1", "ps_4_0", false, false }, { "PS_LampsB1D", "ps_4_0", false, false }, { "PS_LampsB2", "ps_4_0", false, false },
    { "PS_LampRayMark", "ps_4_0", false, false }, { "PS_LampRayTint", "ps_4_0", false, false },
    { "PS_CarBlk16", "ps_4_0", false, false }, { "PS_CarBlk8", "ps_4_0", false, false },
    { "VS_Bolt", "vs_4_0", false, false }, { "PS_Bolt", "ps_4_0", false, false },
    { "VS_MshScatter", "vs_4_0", false, false }, { "PS_MshScatter", "ps_4_0", false, false }, { "VS_MshFull", "vs_4_0", false, false },
    { "PS_MshKeep", "ps_4_0", false, false }, { "VS_MshMesh", "vs_4_0", false, false }, { "PS_MshMesh", "ps_4_0", false, false },
    { "PS_MshKeepF", "ps_4_0", false, false }, { "PS_MshSmooth", "ps_4_0", false, false },
    { "PS_HueTone", "ps_4_0", false, false }, { "PS_Rays", "ps_4_0", false, false },
    { "PS_EditorOv", "ps_4_0", false, false }, { "PS_LampSeen", "ps_4_0", false, false }, { "PS_WetAlb", "ps_4_0", false, false }, { "CS_Tiles", "cs_5_0", false, false },
    { "PS_MbVel", "ps_4_0", false, false }, { "PS_MbTile", "ps_4_0", false, false }, { "PS_MbNbr", "ps_4_0", false, false },
    { "PS_MbWheelA", "ps_4_0", false, false }, { "PS_MbWheelB", "ps_4_0", false, false }, { "PS_MbGather", "ps_4_0", false, false }, { "PS_MbAlpha", "ps_4_0", false, false } };   // (2.2.0-dev.529)   // (2.2.0-dev.429)   // (2.2.0-dev.397)   // (2.2.0-dev.391)   // (2.2.0-dev.377)   // (2.2.0-dev.376: snowmesh.inc)   // (2.2.0-dev.347: lightning.inc)   // (2.2.0-dev.271)   // (2.2.0-dev.264)   // (2.2.0-dev.167)   // (2.2.0-dev.125: the lamps at full size apart from PS_Sun)   // (2.2.0-dev.123: the split)   // (2.2.0-dev.122)   // (2.2.0-dev.83)   // (2.2.0-dev.51)   // (2.2.0-dev.22: the lamps' glow in the air at a quarter)   // (2.2.0: photo.inc)   // (dev.58l)   // (dev.58)   // (dev.54)   // (dev.37)   // (dev.20)
