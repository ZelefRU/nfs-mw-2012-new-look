# NFSLight — mod log

Game: Need for Speed: Most Wanted (2012), Steam 1262560, NFS13.exe 1.5.0.0 (x86, LAA), Criterion Chameleon.
`um scan`: no anti-cheat, ASI loader present (HD Effects' dinput8.dll), route = proxy DLL / native hooks.
Loader: Ultimate ASI Loader (dinput8.dll from NFSMW2012 HD Effects). Our plugin: `scripts\NFSLight.asi` + `.hlsl` + `.ini`.

## 2.2.0-dev.541 (2026-12-08) - stopped time at 0: 0.0001 while the camera moves, 0 when idle (DroneCam 1.1.1-dev.12)
- The author: at exactly 0 the camera jerks when moved; at 0.0001 the photo average is a little worse; wanted 0.0001 while
  moving, 0 after 0.7 s untouched, back at once on a move.
- DroneCam 1.1.1-dev.12 (dronecam.cpp; backup src/dronecam.cpp.v1.1.1-dev.11.bak2): with FreeCamFreeze 0, Photo_Watch
  (now every 20 ms; its old checks every 100 ms) watches the input (any key, the cursor, a pad) with the game in front:
  0.0001 written at once on input, 0 after 0.7 s without (not while the camera has stopped: a menu); Photo_Time writes
  the same; at its idle 0 the camera's stop is not taken for a menu, and dev.0's "0 stopped the camera: 1e-4 from now on"
  only for FreeCamFreeze above 0.
- NewLook: DC_FreeCamFreeze's text says so (lang_p2). Backups: scripts/NewLook.asi.bak_dev540, version.dll.bak_dc11.

## 2.2.0-dev.540 (2026-12-08) - photo motion blur: the still average works at DroneCam's 0.0001
- The author: at stop-time speed exactly 0 the camera jerks when moved (the game stops drawing new pictures: DroneCam's
  own note on DC_FreeCamFreeze), at 0.0001 the average worked worse: the car / a following camera creep ~0.1 mm a frame
  and dev.538/539 reset the average on any change (the car's position was in the key).
- Still now: the photo / blur settings as last frame, time stopped (under 0.001), a frame's step of the car and the
  camera under 2 mm, the camera's axes within 2e-4. The kept average reused (no passes) while the drift since the last
  pass is under 3 mm; past it, one pass blends in (the average stays full).

## 2.2.0-dev.539 (2026-12-08) - photo motion blur: the average's length a setting, the car over the blur, cheaper when still
- The author: a little grain left; the blur still on the bumper; the tyre's bottom pixel row stuck out; the fps fell.
- 798 MotionBlurAverage "Motion blur: still frames averaged" 1..255 (64; dev.538: 32), in the photo menu after taps.
- The car over the blur: the car's own pixels (X.w > 0.25) as they are, and no tap on the car streaked onto the world
  round it (dev.536: the road under the bumper, level in depth, smeared over it).
- The tyre's bottom: a car pixel in the disc spins down to its edge (dev.536's 0.97 R floor only for pixels not on the car).
- Cost: once the average is full and nothing changed, no pass runs again: the kept average (g_mbHist, file scope now)
  put on the picture (PS_MbAlpha) - one draw.

## 2.2.0-dev.538 (2026-12-08) - photo motion blur: no grain on a still photo
- The author: the blur's grain (each pixel's taps jittered by a fixed pattern, IgnStill) shows in the photo.
- A still photo (time stopped, the camera, the car and the photo / blur settings as last frame) averages its frames:
  the gather drawn into a history (W x H RGBA16F) blended by 1 / (n + 1) (n up to 31; anything changed: n 0), its
  jitter turned each frame (Mb[3].w, golden ratio); PS_MbAlpha (the dead driving path's) now puts the history on the
  picture with its alpha. Moving camera / running time: as before.

## 2.2.0-dev.537 (2026-12-08) - tyre smoke stops with the game's time; its settings back in the menu
- The author: with DroneCam's camera holding time (the photo mode, the free camera: stopped or slowed) our tyre smoke
  kept pouring out at real speed; its settings (411-415) were nowhere to be found.
- g_timeMul (newlook.cpp, set in PhotoRead): DroneCam_GetPhoto active and fresh: 0 when frozen (and under 0.001: its
  1e-4 "stopped"), else its timeScale (slow motion), at most 1; else 1. The smoke / spray sim's step x it (stopped:
  nothing born, nothing moves, the cloud held as it is), the lens drops' LensTick x it, and the shaders' clock P29.x now
  a game clock (real dt x it): the falling rain, ripples and the drops' beads stop with time too.
- Menu: the tyre smoke (411 on, 412 amount, 413 size, 415 brightness, 414 lasts) out of DroneCam's list (only shown
  with its advanced rows) into CARS, under "tyre smoke" after tyres; 411 marked changed (kParamVer { 411, 537, 1 }).
- The hlsl not changed (no NewLookCC). Backups: src/*_pre537.bak.*; scripts/NewLook.asi.bak_dev536.

## 2.2.0-dev.536 (2026-12-08) - photo motion blur: the bumper kept, the wheels' ghost and glow gone, their discs held
- The author on dev.535: part of the front bumper smeared; the rims' blur laid over a ghost of the spokes; the disc
  reached the road; a tyre's glint spread round the whole tyre (it glowed); the wheel discs slid off with the camera close;
  the glass not the car.
- Bumper: PhOnCar drops low up-facing surfaces (the road) - a lip's top too; now a car-mask pixel at its own depth inside
  the car's box is the car.
- Wheels: taps kept unless nearer than the wheel (the arch) or 45 cm behind it (dev.535 kept only taps at the very depth:
  the spokes, never the gaps: the ghost); the disc only across 0.45..1.15 m and above the ground; mixed as shown (not
  linear) with each tap held under 1.6x the pixel's brightness (no glow); WheelB keeps last frame's wheel (WB / WB2
  swapped, t15) while the new one is cut by the screen's edge or not found; forgotten after 3 frames without.
- Glass: not changed (the world seen through it streaks, as it would).

## 2.2.0-dev.535 (2026-12-08) - photo motion blur: the rims spin too, no tile squares
- dev.534 worked; the author: the wheels found without their rims (the car mask marks the tyre and what is behind the
  spokes only), and a long streak (434) showed big unconnected squares (each K x K tile's own direction and length).
- The wheels: any pixel inside a found wheel's disc (centre / radius from PS_MbWheelB), on the car's outer side
  (|x| > 0.45 m), spins; its taps kept by depth (the rotated point seen at its own distance) instead of the mask.
  Debug view 4 shows that disc.
- The tiles: the neighbourhood's tile read at a jittered point (+-half a tile, McGuire 2013) and every other tap along
  the pixel's own streak (Guertin 2014).

## 2.2.0-dev.534 (2026-12-08) - motion blur: the passes read each other at last; 6 debug views
- dev.533 in the photo mode: the debug view all black (no streak, no wheel mark anywhere) while its log said it ran
  (travel 0.78 m). The cause, there since dev.529: each pass's target was bound as the next one's input while still bound
  as its output; D3D11 nulls such an input, so the tiles, neighbours, wheels and the gather all read zeros. MbDraw now
  unbinds its target right after the draw.
- 797 MotionBlurDebug 0-6: 1 the streak (red across, green up / down, blue wheels), 2 the tiles' longest with the grid,
  3 distance in 20 m bands, 4 the car (red) and wheels (blue), 5 the picture as read, 6 green moving / red still.

## 2.2.0-dev.533 (2026-12-08) - motion blur: the photo mode's only, the game's left alone
- dev.532's counts: the two known game MB shaders were never drawn (game MB draws 0) while other post shaders were, every
  frame; dev.531 ran on the first frame only: HD Effects (MotionBlurStrength 5) swaps the game's MB shader after it. The
  author then: the blur is wanted in the photo mode only, as its own feature, the game's not replaced.
- MbBefore / MbAfter no longer called (the game's MB pass untouched; HD Effects' ini put back as it was: 5.0). MbPhoto
  (mblur.inc), from PhotoPass on the finished picture in PS_PhotoBlur's place: the same passes (velocity from the car's
  travel over the photo's shutter, tiles, neighbours, wheels), PS_MbGather mixing linear (ToLin / ToDisp, Mb[2].w) and
  writing the picture. 789 now "Motion blur: new method" (off: the old PS_PhotoBlur). The photo menu's motion blur:
  432-434, 789, 792 taps, 793 / 796 wheels, 795 soft depth, 797 the streaks shown (790 / 791 / 794 out of the menu).

## 2.2.0-dev.532 (2026-12-08) - motion blur: why it stops, in the log
- dev.531 in the game: "ours" ran one frame (21:48:20, its MB draws 1) and then never again, with no reason logged; the
  author saw only the game's blur. Now MbBefore counts, every 10 s: the game's MB draws seen, ours drawn, and each skip
  (done this frame, off, shaders, not ready, no source, no fit, other); no line at all = MbBefore not called.

## 2.2.0-dev.531 (2026-12-08) - motion blur: no game streak over ours, the settings in the photo mode, a streak view
- dev.530 ran (log "ours ... driving / photo") but the author saw it hardly, the photo mode hatched (the game's streak)
  and blur only with the camera moving. dev.529/530 put the source's alpha back right after the first game MB draw: a
  further MB pass in the frame drew the game's own streak over ours again. Now the alpha goes back at the first game
  draw that is not an MB pass (MbFlush), into the source and every MB pass's target noted (MbAfter); the log says how
  many MB draws a frame ("the game's MB draws this frame N").
- The settings moved from COLOUR to the photo mode's "motion blur" (the author: wanted there): 789 on (driving + photo),
  790 / 791 driving's shutter / longest streak (791 default 10 %, up to 25), the rest shared. In the photo mode the
  shutter is the photo's (1/s) and the longest streak the photo's own (434, capped at 25 %).
- 797 MotionBlurDebug: each pixel's streak as colour (red across, green up / down, blue the player's wheels).

## 2.2.0-dev.530 (2026-12-08) - our motion blur now runs: the live game's MB shaders known
- dev.529 drew nothing (the author: no blur in driving nor in the photo mode): its log, "motion blur: the game's shader
  4EA49B38 / 4EE88E78 of unknown code". dev.529 knew only the DbgSkipPS dumps' kind (the light accumulation at t1, 2
  taps, tone mapping in it); the live game's two (NewLook_mb.txt) are another: GenericSamplerB (t0) the HDR scene, 6
  taps along the camera streak each weighted by its alpha, the streak x the pixel's alpha, GenericSamplerA (an overlay)
  laid over, alpha out = the source's. The same trick holds: the source's alpha 0 = no streak, the taps' weights 0 (the
  centre's 0.1 alone).
- MbNote: a MotionBlurPixe shader is known by either kind; for the new one its GenericSamplerB texture slot is read from
  the code's bindings and checked (sampled at the pixel into r0, the streak x r0.w, alpha out r0.w). The slot kept per
  shader (log: "known (ours in its place), source tN").
- MbBefore: the source is whatever the game binds at that slot (a 2D float target the depth's size, single sample), our
  own render view on it (dev.529 wanted the air's scene and its view); the alpha put back there after the game's draw.
- The author's blurred "brick" in the sky (shot 71): not ours (dev.529's path never ran); the game's object under the
  game's streak.
- The photo mode: PS_PhotoBlur is skipped only on frames ours ran (unchanged); ours covers the photo mode itself.

## 2.2.0-dev.529 (2026-12-08) - our motion blur (McGuire 2012 reconstruction) in the game's MB pass's place
- The hub's frame 69 (hatched, stepped streaks, ragged trees, the road hardly blurred) was the game's own MotionBlurPixel
  in driving (not the photo mode). Its code (the DbgSkipPS dumps, NewLook_mb.txt now): the tone mapping with 2 taps of a
  camera streak (1/42 of it, one tap jittered by a fixed pattern), the streak x the HDR scene's alpha; HD Effects'
  MotionBlurStrength = 5 (scripts/NFSMW2012HDEffects.ini) stretches it into the steps.
- mblur.inc + NewLook.hlsl PS_Mb*: right before that draw (BeforeDraw, the game's MB shader known by its code at
  creation: MbNote; an unknown one left alone), our passes on a copy of the linear HDR scene (before the tone mapping):
  PS_MbVel each pixel's streak over the shutter (its world point by the depth + camera records, where it was last frame:
  the player's car by its own motion (PlayerPrev), the traffic by NewLook's car list (velocity x frame time, 12 nearest
  boxes), the sky by the camera's turn; the photo mode: the camera riding with the car, its shutter), PS_MbTile the
  longest per K x K tile (K = half the longest streak), PS_MbNbr per 3 x 3 tiles, PS_MbGather 8..32 taps along it,
  jittered per pixel (interleaved gradient noise: no steps), McGuire's cone / cylinder weights with a soft depth test
  (the sharp car not smeared over the world, the world behind its outline smeared). Written into the scene with alpha 0:
  the game's draw then tones ours with its own streak x 0; after it (AfterDraw) PS_MbAlpha puts the alpha back in the
  scene and in its output (alpha-only blend).
- The player's wheels: the car mask's wheel pixels (negative, carBits 1), each checked against this pixel's depth
  (1 cm + 2 %); PS_MbWheelA / B find each wheel's centre and radius in the car's frame (8 x 8 tiles, then 4 x 1), the
  gather spins its pixels round the axle by the turn over the shutter (travel / radius), taps on the wheel's own pixels.
- The photo mode: our blur in HDR replaces PS_PhotoBlur (skipped the frames ours ran).
- Settings 789-795 (COLOUR, "motion blur"): MotionBlur (on), MotionBlurShutter (270 deg), MotionBlurMax (6 % of the
  height), MotionBlurTaps (16), MotionBlurWheels, MotionBlurCars, MotionBlurSoftZ (5 %), MotionBlurWheelK 796 (the discs'
  radial blur x the real turn, up to a full turn). Profile: "motion blur" (PR_MBLUR).
- Not seen in the game yet: whether the live MB shader matches the known code (log: "motion blur: the game's shader ...
  known"); the cost (the bench profile before / after).

## 2.2.0-dev.528 (2026-12-08) - trees no longer show through walls (the leaf mask by depth)
- The author's shot: tree crowns as grainy blotches on a wall. dev.499's leaf mask (foliage.inc, written by the leaves'
  redraw, depth equal) held only "a leaf" (R8G8): a tree drawn before the wall left its mask behind the wall, and
  FolTaaPass (725, the 3 x 3 grown mask: history blend / blur) and FolTransPass (726, sun through the leaves) worked on
  the wall there. The same kind of fault as CarSeparation (dev.515) and 1.98c's paint mask.
- Now the mask is R32G32_FLOAT, x = the leaf's depth (pos.z), y = FoliageTranslucency; LeafAt: a leaf only where the
  mask's depth is this pixel's surface (1 % + 3 cm, by the view ray record), in PsTaa for each of the 3 x 3 taps and in
  PsTrans. Both shaders checked with fxc (ps_4_0).
- The other masks checked: the cars' / paint (t120, t76) go through CarHere / PaintAt / PaintNewHere / WheelHere /
  TyreHere / CarMaskAt / GradeCarVis; the snow's leaves / paving (t125) test the depth; the bricks have no mask. Left
  without a depth test (not a show-through: neighbours of a pixel already tested, or exclusions only): NSmooth's and
  PS_Sun's neighbour taps, the SSR's car exclusion, PS_CarBlk16 tiles, StarBright's car glints, Thermal's car heat
  (Thermal only), the surface scan and the grass scatter's "not a car".

## 2.2.0-dev.527 (2026-12-08) - the compute tiles' bench item runs with it on too (lamp-opt worker)
- The author's pass profile (03:55, night, ProfileOnly lamps) had LampTilesCS on (set at 03:52:24 in the log): dev.526's
  item (alt 1) was then "off" = as set and PpOn left it out. Now alt -1 (the other value): it runs either way, renamed
  "lamps: tiles by the other way (compute / pixel)": + = the other way is cheaper.
- Read from the log's 10 s timing lines meanwhile: "tiles (in half)" 0.23 ms with the pixel passes (03:52:04) against
  0.17 / 0.14 / 0.14 with CS_Tiles; the profile's "half-res: camera record, lamp tiles" 0.13 ms with it on. So ~0.06 -
  0.09 ms saved: small, as expected (the tiles were never a big part). Lamps at night in that profile: full size before
  the sun 2.09 ms, A 1.16, B 0.38, glow 0.21; "lamps (all)" 3.26 ms.
- Files: bench.inc, newlook.cpp (NL_VERSION). Installed (asi only). Backup NewLook_v526_installed.asi.bak.

## 2.2.0-dev.526 (2026-12-08) - lamp tiles by compute at feature level 11 (LampTilesCS 788, off by default) (lamp-opt worker)
- Task from the idle-cost session (the author's ask): lamp culling (and later maybe lighting) in compute at D3D 11.0.
  Step 1 only: CS_Tiles (cs_5_0, NewLook.hlsl after PS_Tiles) does PS_TileZ + PS_Tiles in one dispatch, a 16 x 16 group
  per 32 x 32 tile: each thread 2 x 2 depth pixels into its 8 x 8 block (groupshared InterlockedMin / Max on the float
  bits, Or for bins / sky), the blocks written to g_tileZ as PS_TileZ did (TzCopy, the hidden lamps, unchanged); then one
  lamp a thread with PS_Tiles' tests copied as they are (sphere vs 4 planes, LampCutoff reach, depth range, bins test 11,
  LampTileCone, glow set), bits ORed into 24 groupshared words, thread 0 writes the 6 tile textures. View rays from the
  camera record t28 (A + B u + C v, u = (pixel + 0.5) / (32 x tiles): PS_TileZ's own rays). shstat: CS_Tiles 13 temps /
  620 slots (PS_Tiles 42 / 1371 looping 256 lamps in one pixel, PS_TileZ 56 / 1778).
- C++: g_csTiles; Fl11(); EnsureTiles makes the 7 targets with BIND_UNORDERED_ACCESS at FL 11 (MakeRT's g_mkBind) +
  g_tileUav[7]; TilesCS() binds PS's b5 / b6 / t17 as they are + t28 / t33 to the CS, u0..u6, Dispatch(tileW, tileH),
  unbinds all. The tiles pass: tcs = g_csTiles && UAVs && LampTilesCS; else PS_TileZ + PS_Tiles as before (FL 10 path
  untouched). Log once "lamp tiles: by compute".
- Shaders: shlist.inc kShN 116 + { "CS_Tiles", "cs_5_0" }; ShWorker skips 'c' targets below FL 11 (code 0); CompileShaders
  makes compute shaders with CreateComputeShader and never fails the set over one. nlcc.cpp: g_fl11 (featurelevel.txt
  >= b000) compiles cs_5_0, else skips it. NewLookCC run with featurelevel.txt = b000 (the author's ini FeatureLevel=110):
  116 compiled (CS_Tiles 0.4 s).
- Setting LampTilesCS (788, STREET LAMPS, Quality, after LampTileCone; kParamVer 526; lang_p2), bench item "lamps: tiles
  by compute (FL 11; + = it saves)" (alt 1: as set 0 vs on). Not yet seen in game: check the picture (no lamps gone, no
  tile seams; view 49 lamps per tile on / off the same) and the profile's "tiles (in half)".
- Files: NewLook.hlsl, newlook.cpp, shlist.inc, nlcc.cpp, bench.inc, sections.inc, menu.inc, lang_p2.inc. Backups
  *.dev525L.bak, NewLook_v525_installed.asi/.hlsl.bak. Installed with the game closed.

## 2.2.0-dev.525 (2026-12-08) - FL 11 start crash: ShWorker's macro list had no end
- dev.524 with FeatureLevel=110: the device came up at b000, then the game closed 0.7 s later (event log: NewLook.asi
  +0x1fe90, c0000005, twice). Relinked build\newlook.obj with /MAP: CachedCompile's strlen(m->Name) in the macro loop.
  ShWorker's D3D_SHADER_MACRO mac[4]: PS_Sun's depth + blend + lean + LS_CMP (10.1 and up) filled all 4: no {0,0}
  end, D3DCompile / the cache key read past it. Never hit at 10.0 (3 at most). mac[5] now (nlcc.cpp had 5 already).
- Files: newlook.cpp. Installed with the game closed.
- The author (one spot, one look each): FeatureLevel=110 starts and runs (no crash): 54.1 FPS, GPU frame 18.68, mod GPU
  10.22, mod CPU 2.40; FeatureLevel=0: 56.9 / 17.70 / 9.52 / 2.23. Within noise: no gain from 11.0 by itself (our
  shaders are SM4 either way). ini back at 0. 11.0 matters only if we write SM5 / compute passes later.

## 2.2.0-dev.524 (2026-12-08) - a test: the game's device at feature level 11.0 (ini FeatureLevel)
- The author: try the game on D3D feature level 11.0 (it asks for 10.0 only: "levels 1 (a000)", from NFS13.exe+99bbba).
- ini [NewLook] FeatureLevel = 0 (default, release: the game's own list) / 100 / 101 / 110 / 111: HkCreateDeviceSC
  passes that level down to 10.0 instead, only for the call that makes the swap chain (NFS13Fix's probe devices
  untouched); if it fails, the game's own list again. Log: "FeatureLevel=110 (ini): ... asked for b000 down to a000",
  then "hooked the game's D3D11 device (feature level b000)". Not in the menu.
- Ours on 11.0: g_fl >= 10.1, so the pixel shaders compile as ps_4_1 + LS_CMP (dev.86 path, as on a 10.1 device);
  the cache key has the target + macros, not the level: NewLookCC warmed for both (featurelevel.txt b000 by hand).
  Runtime compiles (water.inc ps_4_0, vs/gs 4_0) are valid on 11.0.
- The author's NewLook.ini: FeatureLevel=110 (backup scripts\NewLook.ini.before_fl110.bak). Back: FeatureLevel=0.
- The install also brought the source hlsl (dev.519's near-miss edge flash, Gr10.y) that the installed one lacked.
- Files: newlook.cpp. Installed with the game closed. Backup newlook.cpp.dev523.bak. Not verified in game.

## 2.2.0-dev.523 + DroneCam 1.1.1-dev.11 (2026-12-08) - near miss: the side from NewLook's car list
- The user: the camera always went the same way. Log: NearMissSide's object-table search ([0x10EDB68], matrix +0xE0)
  found no car at all, ever; oncoming fell back to "left" (so always right), others to no shift.
- NewLook exports NewLook_GetCars(out, max): the cars it follows from their draws (carlights.inc g_car), 6 floats
  each (place extrapolated by velocity x age, age < 0.6 s; velocity). It follows them while asked (g_dcCarsAsk,
  3 s) even with car lights / traffic paths / spray off; DroneCam pings it each second at > 8 m/s (NearMissPing).
- The passed car: 1..10 m across, 30 m behind .. 15 m ahead, |dy| < 4, score |across| + 0.3 |along|. Log "near miss:
  the car on the left/right (x m across, y along; n cars from NewLook)".

## 2.2.0-dev.522 + DroneCam 1.1.1-dev.10 (2026-12-08) - near miss: a smooth swing with settings
- The user: the spring still a poke (its impulse starts at full speed). Now each near miss is a bell: smootherstep
  (zero speed and acceleration at both ends) up over NearMissIn (0.35 s), held NearMissHold (0.1), down over
  NearMissOut (0.8); up to 4 overlapping added (sideways signed), then a low-pass NearMissSoft (0.08 s). Shift, lean
  and FOV ride on it. NearMissTime no longer used (out of the menu).
- Menu: 784 NearMissIn, 785 NearMissHold, 786 NearMissOut, 787 NearMissSoft.
- (a patch script truncated dronecam.cpp on a non-latin-1 comment: restored from dronecam.cpp.v1.1.1-dev.9.bak first)

## 2.2.0-dev.521 + DroneCam 1.1.1-dev.9 (2026-12-08) - near miss: a smooth push
- The user: the dodge was jerky (0.06 s in, then straight back). Now two critically damped springs (w = 1 /
  NearMissTime): each near miss kicks the sideways one (signed: away from the car, so two quick ones blend) and the
  punch-in one; x = v0 t e^-wt, the kick sized so the peak = 1 (x NearMissOncoming) at t = NearMissTime, settled in
  ~5x. The shift, lean and FOV ride on them.
- NearMissTime (777) now = the time to the push's peak (0.3 s default, 0.08..1.5), marked changed.

## 2.2.0-dev.520 + DroneCam 1.1.1-dev.8 (2026-12-08) - near miss: the camera dodges and leans; idle kept away for real
- The user: the game's AFK screen still came. Log: the camera went off after 30 s without input ("kept away"), but
  "idle camera: end" 2 s later: the game's idle scene moves the camera object's look-at point (T), our speed from T
  read it as the car moving = input. Now the idle input uses the car's own place (PlayerCarFrame) and, while the
  game's scene is kept away, T = the car's place + the offset T had before (no message 0x15 was seen this time).
- Near miss (dev.7 counts confirmed: 0 -> 1 per event, back to 0 ~0.5 s later): the camera dodges NearMissShift
  (0.4 m) along the car's right, away from the passed car, and leans NearMissRoll (3 deg, sign settable). The side:
  NearMissSide() searches the object table [0x10EDB68 + i*4] (i < 2048, matrix at +0xE0) for the closest car-like
  object beside us (|lateral| 1..9 m, |along| < 14 m); none + oncoming = left. Logged "near miss: the car on the
  right/left (object i ...)". The edge flash off (NearMissFlash 0, out of the menu; the user: distracting).
- Menu: 782 NearMissShift, 783 NearMissRoll (778 NearMissFlash removed from the list).

## 2.2.0-dev.519 + DroneCam 1.1.1-dev.7 (2026-12-08) - near miss, finish scene, the game's idle screen kept away
- Near miss: the nitrous block (world + 0x264E0, per player 0xC8) +0x9C near misses, +0xB4 oncoming ones (ints; the
  HUD's NitrousViewModel 0x6634F0 adds them at 0x663801 / 0x663852). A rise = the effect: FOV NearMissFov (-4) in
  0.06 s and back over NearMissTime (0.35 s), the frame's edges flash (DroneCam_GetEdgeFlash -> grade Gr10.y,
  NewLook.hlsl after the hit's flash); oncoming x NearMissOncoming. Log "near miss: count a -> b" (first 60 changes):
  the counts' meaning (per race / per chain) not seen in game yet.
- Finish: the player's race car (rc + 0xA5D0[pidx]) +0x5C8 / +0x5CC = the finish time, (0, 0x80000000) before
  (HasFinishedRace 0x6B8060, set 0x6D0CE0, cleared 0x6D3500). Its change = our scene on the crash replay's machinery
  (CrashPhoto kind 1): time down to FinishScale over FinishSlowIn, a shot from beside the road ahead (the car goes
  by, FinishPass), a wide one riding with the car and pulling back / up (FinishWide), time back over FinishOut; the
  gameplay camera bit forced; the game's finish screen hidden meanwhile (FinishHideHud, via DroneCam_GetCrashPhoto).
  No crash replay for 5 s after the finish (its outro turns the camera off at speed).
- Idle: the user's ini had IdleCam=0, so nothing kept the game's idle scene (message 0x15, ~60 s) away.
  IdleBlockGame (1): drops it and keeps the gameplay camera on with our idle shots off too; IdleHideHud (1): the
  game's screen / HUD left out while idle (same export). InactiveCountdown (+0x460, 0x6C1680) is the online kick
  timer, not this.
- Menu: 766-774 "race finish scene", 775-779 "near miss", 780-781 under the idle camera.

## DroneCam 1.1.1-dev.6 (2026-12-08) - billboard scene on every billboard (from the game's TriggerData)
- dev.5 never fired: the count stayed 76 (every smash was of a billboard found before: the game counts only new ones).
- HAWAII/TRIGGERS.BNDL = one TriggerData resource (type 0x202, v8): header 0x38 (version, first offset, count/offset
  pairs, grid origin -4794.6 / -4303.2, 250 m cells, 45 x 39), 6404 boxes x 0x30 (centre, id, type, word, X axis,
  size), 53 x 0x18 (points, radius), 2585 x 0x20 (points + quaternion). Type 50 = billboards: 216 boxes, all
  10.5 x 5.5 x 2 (one model), 3-4 m up (one 30 m from the author's billboard shot); 48 = security gates (2.8 high,
  road-wide); 5 / 18 / 25 = 18 m planes (checkpoints?).
- _DroneCam/tools/billboards_gen.py writes src/billboards.inc (216 boxes). Each update the car's move (look-at target,
  prev -> now) is tested against every board: the plane crossed within its width + 1.5 m and height + 1.5 m = the
  scene (speed > 8 m/s; the count trigger kept). Log "billboard: through #N (id ...)" and, at each jump start,
  "billboard: a jump D m from #N" (< 80 m) for tuning.

## 2.2.0-dev.518 + DroneCam 1.1.1-dev.5 (2026-12-08) - billboard scene from the game's own count
- dev.4 missed the author's smash: through a billboard at ~36 m/s the car lost < 2 m/s, the same as a landing.
- Found (image dump _DroneCam/research/NFS13_image_00400000.bin; the exe on disk is encrypted): CollectablesManager =
  [[0x1177868] + 0x14E40]; its properties registered at 0x6FD2F0 (TotalBillboardsHitAllPacks getter 0x719C10 = hit
  counts of types 3, 7, 10, 16, 19 via 0x718C30; LastCollectableID getter 0x70E040 reads +0x2C28). Per type a 0x90-byte
  bit set of the ones hit at +0x420 + type * 0x94; +0x10D8 = type count. Is-it-hit checks: 0x6FD0A0, 0x6FA600.
  0x759410 = the nearest collectable of kind 3 (list +0xC4, stride 0xA0, count +0x73F0; position via 0x573420): a
  way to also catch billboards smashed before (not done).
- DroneCam polls the popcount each update; one up (within 0.5 s of the last read, speed > 8 m/s) = the scene. Only
  billboards not smashed before in the save count (the game's rule). The speed-lost guess is now BillboardPhysics=0
  (menu 765, "Billboard: also by speed lost"). Log: "billboard: the game's count N smashed so far" / "N -> N+1".

## 2.2.0-dev.517 + DroneCam 1.1.1-dev.4 (2026-12-08) - billboard jump scene
- The author: smashing a billboard in a jump should look like a scene: 0.4 s time down to 40 % (stronger toward the
  end), over ~0.6 s from the smash the view widens and the camera eases back and up a little still on the car, then
  0.2 s quickly but smoothly back. Plus our own touches, short and not annoying.
- The game gives no billboard event outside Smash and Grab (JustHitBillboard / LastItemBillboard are that DLC's HSM
  properties; the stat strings have no code refs: hashed names). So it is seen in the car's motion: in flight (jump
  falling, or climbed > 3 m/s in the last 0.6 s: just off a ramp) the horizontal speed drops at once by more than
  BillboardMinDrop (2.5 m/s) and 7 %, above BillboardMinSpeed (15), the car flying on (> 50 % kept), no brake, no
  crash answer in the last 1 s, cooldown 3 s. Log "billboard probe:" lists every in-air drop > 1.5 m/s for tuning.
- The scene (DroneCam, as the cop scene: the clock scale written every update, restored when done or cut off):
  scale 1 - 0.6 u^Ease over SlowIn, Hold, smooth back over Out; envelope w over FovTime: eye + (up Up + back Back) w,
  look kept on the car, FOV + Fov w, tilt Roll w (sides alternate). Our touches: the landing jolt (Shake 0.4), a short
  flash (0.25, 80 ms), a light photo look (0.25) through DroneCam_GetState. s.time runs in game time while slowed
  (the car's speed true: the speed FOV does not sag). The cop scene waits while it runs.
- Menu DRONE CAM: new sub-headings "crash replay (Crash: 2)" (735-747 moved under it) and "billboard jump" 748-764
  (P_DC5_N 30). Not yet seen in game.

## 2.2.0-dev.516 + DroneCam 1.1.1-dev.3 (2026-12-08) - crash replay: no x6, shots 0.31 s, the crash frame hidden, menu settings
- The author: after a crash the camera "went mad" and came off the car; the game's crash frame (16:9 bevel, black sides
  in 32:9, the CRASH text) wanted gone; shots 0.31 s, not 0.25; every replay value in the NewLook menu.
- The camera off the car was dev.2's x6 for the rest of the game's crash: it did not shorten it (still ~5.9 s) and left
  the game's camera 65-71 m from the car (DroneCam.log). CrashPhotoSkip now 1 (off) by default; after our replay the
  game's crash camera runs at normal speed (cutting the game's crash short still needs RE: race car +0x23F crashed flag).
- CrashPhotoShotMin 0.31. New CrashPhotoHideHud=1 and export DroneCam_GetCrashPhoto (version.def: stdcall) = 1 while the
  replay, its hold, or the game's crash camera after it runs (cleared when the gameplay camera is back).
- NewLook photo.inc: g_cpHud from it; PhotoHudSkip leaves out the blended draws after the game's last post pass then
  (as the photo mode's HUD). Opaque bars, if any, would stay: check in 32:9.
- Menu DRONE CAM, Crash sub-heading: DC_CrashMode 0..2 (343, changed), new 735-747 (P_DC5, DcIdx / kR 5 ranges):
  SlowIn, Scale, Shots, ShotMin, ShotMax, Last, Out, Ease, Flash, Look, HideHud, Skip (1..6, warned), HoldMax.

## 2.2.0-dev.515 (2026-12-07) - cars no longer show through walls (CarSeparation by depth); release rebuilt
- The author's shot: a car's outline, a dark vertical band and hatching on a wall. dev.504's CarSeparation (732) read the
  cars' mask (t120) in PS_Grade with no depth test (its own MODLOG note: "The mask has no occlusion test"): a car behind
  the wall lifted its clarity / the wheels' darks there, and the 16 taps round it held the wall's tones back.
- Now GradeCarVis: a mask texel counts only where its depth is this pixel's surface (1 % + 3 cm, as CarMaskAt), from the
  scene's depth (t17 = g_air.depth) and this frame's view ray record (t79 = g_camRec[cur]), bound for the grade draw
  (and restored); the 16 background taps too. Without depth / record that frame: no separation (was: the mask alone).
  tCamNow's declaration moved above PS_Grade.
- Verified in game by the author (dev.515 loaded 22:06): the car no longer shows through the wall. (The first report
  "still there" was on dev.514: the game restarted before the install.)
- dev.505-510's paint parts (the soft box, the paint's SSR gloss / Fresnel, PaintDeckSides, the wet ground in the paint)
  checked: all go through PaintAt / PaintHere / PaintNewHere, which test the depth already. Left as they were: the car
  glints' burst (StarBright, t120 != 0) and a few old t120 reads in other passes.

## DroneCam 1.1.0 (2026-12-07) - packaged
- The hub (for the author): release DroneCam as 1.1.0 (dev.8's code; only the log line's version changed). Defaults as
  1.0.0 (CrashMode / CrashCutscenes 0, probes 0, ResearchDump only with DC_RESEARCH) plus FreeCamStream 1 and
  FreeCamMouseEven 1. Installed when the game closed.
- Zip _DroneCam/publish/release/DroneCam_1.1.0.zip (version.dll, READMEs, LICENSE). Texts: README / README.ru (photo
  mode section, NewLook 2.2.0-dev.514+), CHANGELOG, publish/github/release_1.1.0.md, nexus/update_1.1.0.txt,
  description_en/ru.bbcode, summary.txt. Pushed (7a668db), GitHub release v1.1.0 (the author said yes).

## 2.2.0-dev.514 (2026-12-07) - release amendments: weather and the clear coat on by default; packaged
- The hub (for the author): WEATHER on (SecWeather 244 default 1) and shown as a full feature in the texts; the new
  clear coat of dev.505-510 on (PaintModel 605 default 1) over the car's own colour: PaintFinish 0 stays, nothing
  recolours the car. Seasons section on, Season 0 (summer).
- Packaged: publish/release/NewLook_2.2.0-dev.514(.zip), same contents as dev.513 with the new asi and release ini
  (SecWeather 1, PaintModel 1). Texts: github/release_2.2.0-dev.514.md, nexus/update_2.2.0-dev.514.txt, both
  descriptions, README / README.ru, CHANGELOG. Installed with the game closed, NewLookCC run.
- The rain and thunder recordings added to the zip (NewLook_rain 16 + NewLook_thunder 16 wav, CREDITS: all CC0, the
  author confirmed): 56 files, 42 MB; the "no sounds" note dropped from the texts, credits lines added.
- Nexus quarantined the zip (the new NewLookCC.exe: executables are flagged). The author: ship it without the exe
  (it only sped up his own loading): zip rebuilt, 55 files; the texts no longer mention NewLookCC (the first start
  compiles in game, as 2.1.0). GitHub release asset and notes replaced.

## 2.2.0-dev.513 (2026-12-07) - the release build: key aliases out, PaintModel 0 by default; packaged
- The hub (for the author): package the current build as a development release (2.2.0-dev.N, not 2.2.0).
- The key aliases 2 = Y, 3 = Ctrl+J (dev.453) only with /DNL_DEV_KEYS (build.bat does not set it): this build and the
  next ones have no aliases unless the define is added.
- PaintModel (605, "Car paint: new model (your car)") default 0: it turned dev.505-510's coat on the player's car
  whatever PaintFinish said (PaintNewHere needs only P46.z and PaintFinish < 6).
- Packaged: publish/release/NewLook_2.2.0-dev.513(.zip), 22 files, 4.2 MB: asi, hlsl, the release ini (the author's
  ini with every section back on as the code's defaults but WEATHER, Grass / PaintFinish / PaintModel / Season /
  BakeScan 0, tests and debug at their defaults (ProfileOnly, ProfileScenes, LampGraph, ThunderTestClip, WeKeepFx),
  TimeOfDay / NewLamp / SeenDev dropped), the lamp map files, puddles, weather kinds, halo / beam lists, NewLook_grass
  (CC0), NewLookCC.exe (rebuilt). Not in it: the rain and thunder recordings (licences unchecked), the game's captured
  halo / beam textures, the bake data, the lamp shadow pack (a separate add-on: publish/lampshadows).
- Texts: publish/github/release_2.2.0-dev.513.md, publish/nexus/update_2.2.0-dev.513.txt, description_en/ru.bbcode
  (2.1.0's kept as *_2.1.0.bbcode.bak), README / CHANGELOG / TODO / docs/DEVLOG / src / worldtools / tools in the repo
  copy, committed locally (76413fa), NOT pushed. um publish check: PASS (22 files).
- Not installed for the author (the game was running, and this build has no 2 / 3 aliases).

## 2.2.0-dev.512 (2026-12-07) - the lamp shadow tour (Shift+F3) and the pack for players (tools/lscpack.py)
- The user: make a ready-made cache for players. Count (lscpack --report-only): 9345 lamps lit at night, all 6 faces
  for now's settings (flags 17 = small objects on + dev.494's +16, far 100 m) only 1053; 64k faces made before dev.494
  (flags 1) and 14.6k with far 80 (before a lamp / group radius went to 100) no longer load.
- lamptour.inc: Shift+F3 starts / stops. The list: lit lamps (BakeRowOf on) without 6 valid faces (LtFacesOk: header
  pos 0.02, near, flags, far = LtFar as the lamp pass). DroneCam_SetFreeCam puts the free camera 9 m off the nearest
  missing lamp, 3 m up, looking at it (held: DroneCam_HoldFreeCam); after 1.5 s (streaming) the disk is polled every
  0.4 s till its 6 faces are there (13.5 s at most: "failed"), lamps that got theirs on the way are skipped. Stops by
  itself when done, or after a minute with no face written (day: lamps off). Log: "lamp tour: ..." every 50 lamps, the
  failed ones at the end. F3 alone: the lamp editor as before.
- tools/lscpack.py: keeps per lit lamp only the faces valid for --flags (17) and --far (auto: the newest faces'),
  writes _NFSLight/publish/lampshadows/NewLook_lampshadows_<date>.zip (NewLook_lampshadows/ for the scripts folder) and
  scripts/NewLook_lampshadows_missing.txt. Zip deflate: ~40 % of the raw faces (~1.4 GB for all 9345 lamps).
- Note: the faces depend on the far plane = max(LampRadius, groups' and lamps' own radius): raising any of them later
  makes every face old again. Freeze them before the tour.

## 2.2.0-dev.511 (2026-12-07) - far cones: a lamp with its own "glow in air" 0 (or "glow: cone" 0) has none
- The user: lamps with "glow in air" 0 still show cones from afar. GlowBuild (the far glow list, FarCones 501-503) gave
  every lamp with a cone its far beam; only a group without glow was left out. The near glow already skipped them
  (upX: glowSet && glow <= 0).
- Now the far beam needs !(glowSet && (glow <= 0.01 || beam <= 0.01)). The far glowing point stays.

## 2.2.0-dev.510 (2026-12-07) - car paint: the coat a near mirror in the screen reflections, at full strength; the soft box off the sides (paint worker)
- The user against DLSS 5 (64/65): ours blurred and dull, no contrast; DLSS near-mirror (the wall and the post dark in
  the door, sky bands light, narrow sharp glints on the bonnet). View 54 (63): green on the doors too.
- Causes: PS_SSR / SSRApply set the paint's gloss to 0.93: the hit's mip (1 - gloss) x 7 ~0.5, half of it from the
  blurred half-size copy; and the paint's reflection x Reflections (0.8 in the user's ini).
- The new paint (PaintNewHere): gloss 0.985 in both (mip ~0.1: the full-size frame), its reflection x max(Reflections, 1)
  at the coat's Fresnel. The PS_Sun soft box only from R.y 0.25 (full at 0.7: roof, bonnet), so the sides keep what
  the rays found (the city, dark) instead of a sky sheen.

## 2.2.0-dev.509 (2026-12-07) - car paint under clouds: no veil on the sides (the soft box took the horizon as open sky); view 54 (paint worker)
- The user (shots 59-62, red car, overcast): at "sky in the clear coat" 0.5 a pink-milky veil over the whole side, at 0
  the deepest red; DLSS 5: dark ground and buildings in the sides, narrow light bands on the bends, no veil.
- Found by the numbers: a side faces the horizon (R.y ~ 0); dev.505/508's soft box gave it 0.43 of the zenith (CIE at
  the horizon) x Fresnel 4-6 % = ~0.07 x the roof's light, colourless, against a red's green / blue diffuse of ~0.04:
  the veil. In a city the horizon is buildings.
- Soft box: the sky only from R.y 0.08, full at 0.5 (roof, bonnet, the shoulder's bend), below that 3 % (dark ground /
  buildings). The rest unchanged (Fresnel 4 %, colourless, ao^2, CarCoatSky x 2).
- New view 54 (cars): the new paint's parts: red = its colour (the frame x K), green = the soft box x4, blue = the rest
  added in PS_Sun (sun, lamps, coat lobes). The SSR reflection comes later (views 28-30).
- Checked, not a veil: "volume (sky from above)" 1.7 only shades by facing (top 1.08, side 0.75, down 0.42); "keep
  their sky light under a thick deck" keeps the paint's probe light (already the deck's).

## 2.2.0-dev.508 (2026-12-07) - car paint under clouds: the sky a colourless glint by the coat's Fresnel; volume and niches (paint worker)
- The user against DLSS 5 (white 47-50, red 51-56): dev.505's "sky in the clear coat" bleached the colour (red went
  pink at higher values); DLSS keeps the base deep, a clear glint over it, strong only at grazing and on the roof /
  bonnet; the bodies shaded by facing (bottoms dark), the ground mirrored dark low on the sides, denser niches.
- PS_Sun soft box: the dome's luminance only (colourless), Fresnel 0.04 + 0.96 (1 - n.v)^5 (was at least 6 % x 2),
  below the horizon 3 % of it (the dark wet ground; was 15 %), x ao^2; CarCoatSky x 2 (0.5 = 1) as before. It is
  added (the colour is never lerped towards the sky).
- Volume under the deck: dev.498's floor min(volume, 0.4) -> min(volume, lerp(0.4, 0.25, deck)); the paint's K x
  lerp(1, ao, 0.5 deck) (niches denser). PaintDeckSides (607) marked changed.
- PS_SSR: a paint ray going down that misses: the ground floor PanoSky(horizon) x 0.07 (was 0.15).

## 2.2.0-dev.507 (2026-12-07) - wet asphalt: the sky's sheen at a glancing angle (WetSheen 734)
- The user (shots 43-46, overcast and rain): the wet asphalt dark grey, no sky in it, no bright band far off; at a clear
  dusk (38, 41) the puddles fine.
- Cause: SsrApplyAt's wet Fresnel rose at a glancing angle only up to the gloss (1.42, against glare): with WetSharp 0.4
  (the user's, its minimum) a wet road reflected at most 0.02 + 0.38 f5 (x Reflections 0.8): ~0.15 at 80 deg against
  water's ~0.45. The misses' sky is not it: CarCubeGroundDeck is paint-only, PanoSky under the deck only goes grey,
  the log's probe match x 1.0-2.2 (the seen sky 0.04-0.11).
- Now (WetSheen, P52.y, def 0.7, WET ROADS after WetDarken): the film's Fresnel climbs to lerp(gloss, 0.98, WetSheen);
  the roughness still blurs. Face on unchanged (0.02); far off a light band of the sky. 0: as before.
(2026-12-07) - overcast: not one grey (OvercastDepth 733)
- The user (dev.504, preset "DLSS 5 (uplift)"): under clouds everything grey. Pairs 43/44, 45/46 (44, 46 DLSS 5).
- Measured: the histograms nearly the same (no more contrast overall, even 5 % less), the fine high-pass a little
  lower; their mid-bright tones darker (display 0.45 -> 0.35 / 0.41, 0.65 -> 0.59 / 0.62: 0.3 .. 0.8 EV) with the darks
  the same; their dark parts neutral (blue / red 1.07 and 1.02 against our 1.13 and 1.08) and less saturated (0.18 /
  0.14 against 0.24 / 0.22). The log: the scene's range (p97 over the metered level) 1.5 EV under clouds, ~3.5 in sun.
- New 733 OvercastDepth (0.6; COLOUR, after TodWhiteBalance; Gr10.x = it x flat x (1 - night); grade cb 176 B,
  gc[44]): flat = smoothstep of (3.2 - range) / 1.4 from our metering's read-back (autoexpo.inc g_flatF, eased);
  PS_Grade: log2 lum down by 0.6 x it over -4 .. -1 (mid grey -2.47: the middle and bright tones, the darks kept) and
  the dark and middle tones' cast taken 0.7 x it towards the picture's own grey (grey world, 0.85 .. 1.15).
  Needs our eye adaptation (AeMode 1) for the range; nothing in sun.
- The DLSS 5 preset is the same: this works under it and under custom alike.
- Untested in game.

## 2.2.0-dev.506 (2026-12-07) - overcast: not one grey (OvercastDepth 733)
- The user (dev.504, preset "DLSS 5 (uplift)"): under clouds everything grey. Pairs 43/44, 45/46 (44, 46 DLSS 5).
- Measured: the histograms nearly the same (no more contrast overall, even 5 % less), the fine high-pass a little
  lower; their mid-bright tones darker (display 0.45 -> 0.35 / 0.41, 0.65 -> 0.59 / 0.62: 0.3 .. 0.8 EV) with the darks
  the same; their dark parts neutral (blue / red 1.07 and 1.02 against our 1.13 and 1.08) and less saturated (0.18 /
  0.14 against 0.24 / 0.22). The log: the scene's range (p97 over the metered level) 1.5 EV under clouds, ~3.5 in sun.
- New 733 OvercastDepth (0.6; COLOUR, after TodWhiteBalance; Gr10.x = it x flat x (1 - night); grade cb 176 B,
  gc[44]): flat = smoothstep of (3.2 - range) / 1.4 from our metering's read-back (autoexpo.inc g_flatF, eased);
  PS_Grade: log2 lum down by 0.6 x it over -4 .. -1 (mid grey -2.47: the middle and bright tones, the darks kept) and
  the dark and middle tones' cast taken 0.7 x it towards the picture's own grey (grey world, 0.85 .. 1.15).
  Needs our eye adaptation (AeMode 1) for the range; nothing in sun.
- Built and installed as part of dev.507 (the wet-road worker built over it a minute later); this entry re-added
  after it was lost in a concurrent MODLOG write.
- Untested in game.

## 2.2.0-dev.505 (2026-12-07) - car paint under clouds: the sky as a soft box in the coat, niches kept dark (paint worker)
- The user against DLSS 5 (shots 43/44, 45/46, overcast rain): ours grey and flat, no gloss, no sky gradient on the
  bonnet and roof, the shade under the lips and in the niches lost; DLSS: brighter lacquer, the dome's gradient.
- The coat's sky (CarCoatSky 558) ran only for the old paint (!pNew); the new paint had the SSR alone, whose misses
  under the deck read the darkened cube / a flat sky.
- PS_Sun: the new paint under the deck adds the dome as a big soft box on the peeled normal: ovUp x 0.43 (1 + 2 R.y)
  overhead, the road 0.15, 60 % grey, x Fresnel (min 6 %) x ao^2 (niches keep their shade) x deck x CarCoatSky x 2
  (0.5 = 1), the night's sky-light factor. CarCoatSky marked changed.

## 2.2.0-dev.504 (2026-12-07) - the DLSS 5 look: a Colour preset by the numbers, the cars stand out (CarSeparation 732)
- The user: DLSS 5 (ReShade dlss5-feed, a neural "uplift") gives a more real picture: its colour grading, stronger
  wheels, deeper shade on the buildings, the car apart from the scene. Pairs 32/33 and 36/37: 33 and 37 are DLSS 5
  (its smeared, painted patches on the bumper, 35).
- Measured (Python, display values): its dark parts neutral (blue / red 1.18 against our 1.39: our split toning and
  cool shadows), 35 % less saturation in the dark parts and 25 % in the middle, the highlights rolled off (99th
  percentile 0.99 -> 0.86), blacks lifted (25th percentile x 2.8 in the dusk pair), more mid-scale local contrast
  (blur 16..64 px high-pass +7..9 %), less fine sharpening (1 px -13 %).
- grade.inc: preset 5 "DLSS 5 (uplift)" (LookPreset max 5, kParamVer {61, 504, 1}): exposure 0, contrast 1, shadows
  +0.45, highlights -0.3, saturation 0.8, vibrance 0, temperature +0.05, clarity 0.35, dehaze 0.1, sharpen 0.05,
  vignette 0.12, split toning 0, bloom 0.12; film curve 0.5, reds 0.85, highlights to white 0.35.
- New 732 CarSeparation (0.5; COLOUR, after clarity; Gr7.w): PS_Grade reads the cars' mask (t120, bound for the
  grade draw, put back after): on a car its clarity + 0.4 x it, on a wheel + 0.8 x it and its dark parts (log2 under
  -7 .. -3.5) lifted up to 0.6 EV x it; the background round a car (16 taps, 1 % and 2.5 % of the height) down by up
  to 0.35 EV x it. The mask has no occlusion test (a post in front of the car counts as the car).
- PS_Grade 605 -> 756 instruction slots. Glow in the air not touched.
- Untested in game.

## 2.2.0-dev.503 (2026-12-07) - fix: the picture flickered with the wet ground on (dev.501's WetAlbPass) (wet-material worker)
- The user: with the wet roads on and WetGround over 0 the picture blinks nearly every frame.
- Cause: WetAlbPass runs at the game's sun draw, when the game has already bound the G-buffer albedo as a texture for
  it. Making that albedo our render target makes D3D11 unbind it from every texture slot; only t122-124 were put back,
  so the game's sun light (and what reads the albedo after it) ran without it.
- Fix: all 128 pixel shader texture slots saved and put back after the targets. Asi only. Not seen in game yet; if it
  still blinks, WetDarkStone / WetDarkConcrete / WetDarkAsphalt all 0 turn the pass off (a test). Backups *.pre503.bak.

## 2.2.0-dev.502 (2026-12-07) - colour (and sky weather) "custom" kept when going to a preset and back
- The user: COLOUR's Look preset: custom -> a ready preset -> custom lost the custom values.
- Cause: the custom memory (PresetMemory, ini LookCustom / SkyCustom, since 1.x) was right, but the key handler set
  the preset's values (LookApplyPreset / SkyApplyWeather) BEFORE PresetMemChanged, so leaving custom stored the preset's
  values as "custom". Now PresetMemChanged runs first, then the preset is applied. Same fix for the sky's weather preset.
- The user's LookCustom in the ini and the profiles is their own set (no preset's), so nothing to restore.

## 2.2.0-dev.501 (2026-12-07) - wet floors darker by material: brick / stone, concrete / kerbs, asphalt (wet-material worker)
- The user (screens 23-25): on a wet day the asphalt wet, the brick strip and the kerb dry, bright, oversaturated; in the
  rain the brick near black. Asked: wetness by porosity, brick / stone ~x0.6-0.75 and less shine than asphalt, concrete
  a step of its own, one state for the scene.
- Found: the user's ini has WetDarken 0 and GameWetness 0: nothing darkened a wet floor; the wet look was reflections
  and the raised gloss only. A smooth asphalt reads wet from them; a rough brick hardly reflects: it stayed "dry" and
  its colour full. The old WetDarken darkened the finished pixel (the game's fog in it too: why it was turned off).
  In the rain the brick got the wet gloss (GlossFix, DryGloss 0.75 in the ini) and puddle mirrors of the dark
  surroundings like asphalt (road = dark albedo): the likely cause of the near black. (Not proven in game.)
- New PS_WetAlb (gamewet.inc WetAlbPass, right before the main sun draw with the season's pass): the albedo copied, a
  wet floor's albedo x (1 - k x wet) before the game's light (lit, shadowed, fogged as any surface). wet = the ground's
  one wetness (WetGround as the weather sets it, RN2.x / P12.y) x facing up x open to the sky x not in a cabin / under
  the player's car / foliage (the depth's bend) / paint / green. Material from the G-buffer albedo (sqrt stored):
  WetStone = saturation 0.16..0.3 (brick, ochre stone, coloured paving), WetConcrete = not stone, Lum 0.4..0.52 (light
  grey), asphalt the rest. Settings (WET ROADS, after WetDarken): WetDarkStone 729 (0.3: x0.7), WetDarkConcrete 730
  (0.2), WetDarkAsphalt 731 (0.1).
- Less shine on brick / stone: Wetness (SsrApplyAt) mat x (1 - 0.35 stone), puddles x (1 - 0.6 stone); GlossFix the
  same puddle cut and the wet gloss target x (1 - 0.3 stone).
- Cost: PS_WetAlb 1001 slots (13 temps), a full-screen pass + one albedo copy a frame, only while the ground is wet.
  shlist.inc + PS_WetAlb (kShN 115): NewLookCC.exe rebuilt and installed with it. Installed by a background wait for
  the other installs' NewLookCC and NFS13 closed. Backups *.pre501.bak. Untested in game.

## 2.2.0-dev.500 (2026-12-07) - brick paving: parallax in the joints + a close-up grain (matbrick.inc, surface worker)
- The user (screens 23 / 24): the red brick strip and the kerb look flat, a repeating texture; the kerb blurred and
  stretched close up. Asked for parallax (SPOM or simpler) and detail from the same textures.
- Choice (SPOM_PLAN.md): POM without depth writing. True silhouettes (prism GS) cost 1.5-4 ms for 1-2 cm; SV_Depth would
  put every joint in our sun maps' shadow (they hold the flat surface) and drop early-Z.
- The bricks = the game's 3-layer tiled shader f0aaf6ee2b3884dc (the pick of 2026-11-02: Tiling1..3 brick colour /
  normal, a per-brick Mask choosing the layer, Decal, AO, LightMap, puddles, planar reflection). New matbrick.inc: the
  shader rewritten from its disassembly (bytecode taken from SHADERS1.BNDL) + POM: the three layers' heights (made from
  their normal maps by matheight.inc's Frankot-Chellappa worker / height_auto cache; t14..t16, read with the layers'
  own normal samplers s4..s6) weighted by the mask, up to 16 steps, fades out by ParallaxFadeM. Joints: sky light (AO)
  x 0.65 at full depth.
- Close-up grain (SurfDetail): where a texel covers over ~2 pixels, within 12 m: 3 octaves of periodic value noise
  (2048 / 4096 / 8192 cells per uv, so it tiles with the texture) bend the normal (0.12 slope) and the colour / AO a
  little. No new textures.
- Settings: BrickDepthCm 727 (2 cm, 0..6), SurfDetail 728 (1, 0..2), MATERIALS under the parallax ones; both off with
  Parallax (129) / the section.
- Harness (scratchpad harness.cpp, RTX 3080, FL10): with both at 0 ours = the game's in all 4 targets (max diff 0);
  on: no NaN. Full screen 5120x1440: game 0.26 ms, ours off 0.36, POM 1.31, grain only 0.40, both 1.48 (the game
  running beside it; worst case: every pixel bricks, 3 layers mixed). In game the strips cover a few % of the screen,
  one layer per brick: ~0.05-0.2 ms expected.
- Not done: the kerb. Its shader is not among the picks (not the road/pavement 55f2f243 nor the bricks): Shift+X on
  the kerb needed, then the same treatment.

## 2.2.0-dev.499 (2026-12-07) - leaves: their edges smoothed over frames, sunlight through them (foliage worker)
- The user: the trees' leaves shimmer and grain at their edges (the game's alpha test; its G-buffer has no MSAA, so no
  alpha-to-coverage), no light through the leaves.
- foliage.inc: FoliageAfterDraw's replay (the matte one) also writes our leaf mask (G-buffer size, R8G8: x leaf, y
  FoliageTranslucency) as its 3rd target (FolBlend3), cleared at the frame's first leaf draw; it runs when either new
  setting is on (FoliageMatte 0 then changes nothing: its blend factor 0).
- FolTaaPass (725 FoliageTaa, 1; before PhotoPass / GradePass, the final picture): on the mask grown a pixel, blended
  with last frame's result at its place (reprojected by the depth and the camera records, kept within this frame's
  3 x 3 colours + 10 %), weight 0.85 x the setting; no history there: a light 3 x 3 blur. Cost: two copies of the
  picture a frame + one full-screen pass that discards off the leaves.
- FolTransPass (726 FoliageTranslucency, 0.5; SunPass, right after our sun draw, added to its target): a leaf our sun
  maps see lit (g_ssUp) gets sun colour x SunStrength / pi x 2 x its albedo deepened, x (0.15 + 0.85 back-light^4) x
  (0.35 + 0.65 its shade side), faded out by 250 m. Needs our sun shadows (SunShadows) and the day's sun.
- Own runtime shaders (kFolPostSrc), no NewLook.hlsl change. Built in the same tree as dev.500 (bricks); untested in game.

## 2.2.0-dev.498 (2026-12-07) - car paint: the city in the paint again, no black sills, sparks only round the highlight (paint worker)
- The user's shots (white GT3: day, dusk rain, night): by day nearly matte, no sky or houses in it; at dusk bluish-grey
  sides, the bumper's bottom and the sills pure black; the flakes noisy everywhere ("in sand").
- Causes: (1) CarCubeGroundDeck at 0.1 (the user's ini): under the deck every off-screen paint ray met the cube's city
  x 0.1, so the paint mirrored only sky and black; with the coat's o.k = 1 - F the grazing sides went darker, not
  lighter. (2) PS_Sun's paint volume (sills 0.42) x PaintDeckSides (0.12 under a full deck): 5 % left. (3) The flake
  sparkle (count / expected, squared, cap 80) over the whole broad af 0.3 lobe: a grain on every panel.
- skyrefl.inc CcMake: the factor max(CarCubeGroundDeck, 0.3); the setting's range 0.3..1 (default 0.5), marked changed.
- PS_SSR: a paint ray going down that misses: at least the horizon's PanoSky x 0.15 (never black).
- PS_Sun: the paint's K = max(volume x deck sides, min(volume, 0.4)).
- PaintNewLobes: the sparks' swing x sqrt(GGX a 0.15 share at the half vector) (only within ~10 deg of the mirror
  way), cap 24, and x 0.35 at pixels over 7.5 mm (1.5 mm -> 7.5 mm); the mean light the same. PaintFlakes (199) marked
  changed.
- Not changed: the coat's Fresnel (4 % face on, physical; CarPaintReflections over 1 makes it a mirror, up to 30 %).

## 2.2.0-dev.497 (2026-12-07) - shade under the cars: they no longer hang over the road (car-shadow worker)
- The hub (the user's shots by day, at dusk in rain, at night): no darkening under the cars or at the wheels.
- Why: ContactStrength (0) is forced off since dev.465 (it ghosted behind the car) and only follows the sun anyway;
  the screen AO's 8 samples at half size barely reach under a body; SkyVis (sky occlusion) counts a sample hidden
  by a nearer thing (the car's own bumper / side, dev.111) as unseen and gives it the open directions' mean: the road
  under a car got the open sky. Only the reflections had a fix (RayCars / UnderPlayer, the player's car only).
- New CarGroundAO (724, AO section, default 0.85; P52.x, 0 with the section off): CarGroundOcc in PS_Sun, for each
  car box in RC (the player + up to 15 nearest traffic): a box 1.9 x 4.4 m, 0.2 .. 0.8 m over the point, and four
  wheel boxes (0.24 x 0.66 m, 0.03 .. 0.62 m, at +-0.8 / +-1.35 m), each face turned to the point counted by Lambert's
  polygon form factor (its exact share of the cosine-weighted sky): analytic, no noise, no history, so no trails.
  Into ao (the sky light, the game's ambient / baked light, the reflected sky), and the lamps x (1 - 0.8 x it).
  Only on what faces up (n.y 0.4 .. 0.73 faded in), not on the cars (paint / car mask / tyres), within 150 m.
- Check: view 3 (AO mask) shows it; the setting at 0 to compare.
- Untested in game. Built while NFS13 ran: install on its exit (tools/install_on_close2.ps1). Backups *.dev496.bak.

## 2.2.0-dev.496 (2026-12-07) - clouds: thin ones in shade no longer darker than the sky (sky worker)
- The user's day shot: a dark vertical smudge in the sky "like dirt"; night shot: green vertical stripes over the city.
- The smudge is one of our clouds: a small thin one (a column: base 800 m, layer 6000 m) in shade. Its light there is
  the sky's (ambient) x SK0.z (cloud brightness 0.25): 1/4 of the sky behind it, so a thin one read as a dark smear.
  Cloud rig (day: sun 35 deg, the game's day colours from NewLook.log): powder is not it (no change without it).
- Fix (clouds() Li): the ambient x lerp(clamp(1 / SK0.z, 1, 4), 1, powder): a thin part lit by the sky as bright as the
  sky, dense parts as before. Rig: pixels darker than 0.8 x sky 2.8 -> 1.15 % and 3.1 -> 0.76 %; dense bellies keep
  their shape; sunset mean +0.015.
- The green stripes: our northern lights (SkyAurora 519 = 2.3 in the ini, default 1; SkyAuroraSpeed 6 = max), meant.
  At night with cover under ~0.6 they show; the rain does not hide them (only a thick deck does). Not touched.
- Built while NFS13 ran: tools/install_on_close2.ps1 waits for its exit (PID 69116). Backup sky.inc.dev494.bak.

## 2.2.0-dev.495 (2026-12-07) - exposure and look: the dusk and the night brighter, shadows not crushed, finer clarity
- The user (shots by day, at dusk in rain, at night in rain): flat by day, too cold and dark on the car and in the
  shade at dusk, dark and murky at night with shadows black. Glow in the air not touched (the user's wish).
- The log: at dusk metered 4.5 EV under a clear day while ours stood at AeMaxUp's +1 EV cap (g_nightF still ~0 over
  the horizon); at night AeStrength 0.6 + AeNightEV left the night ~2.6 EV under the day.
- autoexpo.inc: the dusk's share tw (our sun 20 deg .. -8 deg, smooth; the game's night share without our sun): the
  cap + 4 EV x tw, the strength at least 0.8 x tw (lerp from AeStrength), the anchor not learned while tw > 0.05.
- grade.inc TodWhiteBalance: the blue hour's cool 0.3 (was 0.6), tint 0.08 (was 0.15), none at night (was 0.4 of it).
- PS_Grade: dehaze none on a dark picture (average lum 0.01 .. 0.06) and only a share of the veil off pixels darker
  than 4 x it (was: the full veil, floor x 0.4: night shadows went black); clarity adds a 4 x finer level (x 0.6,
  +-0.75 EV) to the big one; NightPurkinje x 0.5 (was 0.75) and its rod light held at 0.85 .. 1.15 of the pixel's
  luminance (was 0.5 .. 1.6: warm dark places got darker by half).
- Untested in game.

## 2.2.0-dev.494 (2026-12-07) - phantom casters: the shadow-only far meshes are the phantom, not the dropped LODs
- The user (2026-12-07): checked in game, the spillway phantom is gone ("всё отлично").
- The user (dev.493, from downtown to the spillway): the same shadow. Log: 7.6-8.7k big casters, 73-200k shadow draws
  left out per 1800 frames (the old rule took real terrain), yet the phantom stayed; the "never drawn in the picture"
  suspects around the camera: 28 45 4547 R 366, -254 17 4668 R 361 / 641, 93.9 73.1 4953.5 R 381 (all at the spillway).
- BigPhantom: a big caster (R > 20 m) known for 300 frames, never drawn in the G-buffer, the camera within R + 100 m:
  left out of our sun maps, the caster list and the lamp faces. A caster the picture draws is always kept now.
- LscFlags + 16 (was + 8): the lamp faces made by dev.491-493 drawn again.
- (The log's "exception ... NewLook.asi+8f791" = PropScan in PropThread: inside its __try, harmless.)

## 2.2.0-dev.493 (2026-12-07) - phantom casters: the table a hash (it thrashed), suspects logged
- The user (dev.492): the spillway's phantom still there after flying away and back. Log: 512 entries full, 41306
  "new" in 1800 frames (big casters evicting each other: an evicted one lost its picture sighting), 14-29k shadow draws
  left out per 1800 frames.
- Big* table: 16384 entries by key hash (8 probes); an entry is reused only when not touched for 1800 frames; full:
  not tracked (counted). Log "(1800 frames)" line gains "not kept: full".
- New log (300 lines max): "big caster around the camera never drawn in the picture (kept)": a shadow-only mesh whose
  sphere holds the camera: the phantom's suspects when the rule does not take it.

## 2.2.0-dev.492 (2026-12-07) - crash fix: a phantom caster left the caster list in the middle of the shadow pass
- dev.491 crashed 70 s in (NewLook.asi+b62ee = SsFlush + 0xb6e, from SsAfterDraw): SsAfterDraw's ScRemove freed the
  entry's SsRec while the pass's g_scList still held its slot; SsFlush drew from freed buffers.
- Now the phantom's key goes into g_scDrop (256) and ScTick (frame start, the list empty) removes it.
- dev.491's log (02:22): 28 phantoms left out, most at one placement (-45 21 4629, R 110-275 m, many meshes: the
  terrain's chunks), "drawn by the picture 61 frames ago". To be checked by the user that real shadows stay.

## 2.2.0-dev.491 (2026-12-07) - phantom casters: far LOD pieces the picture dropped leave our sun and lamp shadows
- The user (dev.490): the spillway's phantom shadow still there by day (sun shadows on) and at night (lamps), also with
  the lamp maps' disk off. So the game draws the far LOD piece (7A_C2_8A_10) in its widest shadow cascade every frame:
  dev.490's "unseen" rule never fires; the lamp faces are made from that cascade too (dev.381-383's spillway case).
- sunshadow.inc Big*: every placed shadow caster with R > 20 m is noted (key = WeInstKey, as in every pass; up to 512,
  their index counts in a bit set). WeBefore: a draw with such a count, into the G-buffer (normal target bound, or 3+
  targets), marks its sighting. A big caster the picture drew before but not for 60 frames, its sphere holding the
  camera or within 60 deg of the view (and R + 150 m), is a phantom: left out of our sun maps (and the caster list) and
  of the lamp faces (LsAfterDraw). Never drawn in the picture (a shadow-only mesh): kept.
- LscFlags + 8: lamp faces on the disk made before are old, drawn again.
- Log: "phantom caster left out: at x y z, radius R, N indices" once per caster; "phantom casters: ..." every 30 s.
- Limits: start the game right at the spot and the LOD was never seen in the picture: kept till you go away and back.

## 2.2.0-dev.490 (2026-12-06) - sun shadows: a far LOD piece of terrain no longer casts a phantom shadow up close
- The user (Blender, unit 68): 7A_C2_8A_10 is a far LOD of the hillside lying over the near terrain; the game drops it
  as the player comes near, but its shadow stays. Cause: the caster list (dev.318) keeps every still caster the game
  drew for its shadows; the "gone" rule (unseen > 60 frames, closer than 40 m in front, camera outside R + 2) never held
  for a mesh hundreds of metres wide.
- ScTick: a caster with R > 20 m, unseen by the game's shadow draws for > 120 frames, the camera inside its sphere or the
  sphere in front (horizontal fw > 0.7 l - R) within R + 100 m, leaves the list (counted as "gone"). It comes back if
  the game draws it again (far away). Likely also the "phantom sharp shadows in the mountains" of the TODO.
- Check: ShadowCasterCache (616) off should also remove it (not tested); now with it on the phantom should go within ~2 s.

## 2.2.0-dev.489 (2026-12-06) - the lamp map saved in the background: no 150 ms stall every 3-10 s
- The user (via the hub): the free camera jerks far from the car, the game seems to pause there. The log: a frame of
  145-205 ms right after every "lamp map: 11331 lamps saved": every 10 s (the stats' tick, g_mapDirty) and every 3 s
  with lamps by sample open (F3 + Ctrl+M), the effects on or off. MapSave wrote NewLook_lamps.txt (1.3 MB) and
  BakeExport NewLook_bake_lamps.txt on the drawing thread.
- Why so often: lampplace.inc's copies following their fitting counted a move of 1 mm / 0.2 deg (the passes'
  matrices differ by that): dirty every pass. Now 1 cm / 0.5 deg.
- MapSaveAsync (the periodic saves: the stats' tick, lamps by sample's 3 s): the lamps copied and the bake rows
  worked out on the drawing thread (BakeRowOf), a thread writes both files (.tmp, then MoveFileEx: closing the game
  mid-write keeps the old file); one at a time (busy: the next tick). MapSave (keys, menus, closing) waits for it, then
  writes as before. Log: "lamp map: N lamps saved (in the background, X ms)".
- Not changed: the baked light follows the camera (bake.inc, g_cam[3]); in the lamp editor (F3) it is off by design
  (every lamp live).

## 2.2.0-dev.488 (2026-12-06) - follow mode 4: lamps not drawn now blink in the game's step
- Trace (dev.487): the selected lamp follows the glare exactly (0.73 s on, 0.73 s off, glare 3 cm from the lamp); the
  ones out of step were lamps whose fitting is not drawn now (their group's blinking) and a re-learn after the mode was
  cycled (dev.486 cleared the learnt glare).
- Each sample times the game's blinking from its seen lamps (on / off lengths, last rise); its lamps not drawn now
  blink with that timing (2 min after the last seen rise; then their group's). The learnt glare kept when cycling the
  mode; learnt again only where it is drawn in under 5 % of the frames.

## 2.2.0-dev.487 (2026-12-06) - follow mode 4: a frame-by-frame trace
- The user: mode 4 learnt the glare (432, 1024 wide) but the lamp blinks out of step and smoothly, as its group's.
  Trace of the selected lamp (mode 4, window open): 300 log lines "lamp trace": the fitting seen or not, every draw of
  a glare key within 6 m (sample, distance, height to the lamp, texture width), game / OWN blinking, value, own value.
  Glare draws of another texture width kept in the list (marked), not counted as lit.

## 2.2.0-dev.486 (2026-12-06) - follow the game's light: mode 4, the game's glare
- Probe (dev.485) at a blinking signal: the head and its passes drawn every frame, no constant changes; one more draw
  (432 indices, 1024-wide texture, its own pixel shader) in ~50 % of the frames: the game blinks by drawing a glare.
- Follow mode 4 "lit = the game's glare": the glare draw learnt by the probe (select a lamp of the sample, stand by it
  5 s): a textured draw within 4 m in 15..85 % of the frames, not the fitting's own (widest texture of several);
  saved "Z a b base tw". Its lamps lit while that draw (same texture width) is within 2.5 m (last 2 frames), dark while
  the fitting is drawn without it, the group's blinking when the fitting is not drawn. Choosing mode 4 learns again.

## 2.2.0-dev.485 (2026-12-06) - follow the game's light: a probe round the selected lamp
- The user: mode 3 never lit, "the game's light here drawn 1657 frames ago": the game draws no light volume there.
  Probe (the samples window open, a followed sample's lamp selected): every world draw within 4 m of it (key, pixel
  shader, texture width, share of frames drawn) and the floats that change in its world constants (from its offset)
  and pixel shader constants 0..3; logged as "lamp probe" every 5 s, 4 times (again for another lamp).

## 2.2.0-dev.484 (2026-12-06) - follow the game's light: mode 3, the game's own light drawn there
- The user: the yellow stays lit, the red's blinking looks like a glare on top. dev.483's log: the red head drawn with
  the same texture all the time (#5adf8337, every sampled frame), the yellow's never with its own: the blinking is not
  in these draws' textures. New mode "lit = the game's light here": while the fitting is drawn (within 15 m), the lamp
  is lit when the game drew its own light volume at it (GlNote: MapLamp.glSeen, within 3 m) in the last 3 frames.

## 2.2.0-dev.483 (2026-12-06) - follow the game's light: every sample at a draw key
- The user's window: "no fitting of its sample drawn within 15 m (24 seen)" for a sample_5 lamp. The red and the yellow
  samples share one draw key (201 0 0, one model); LpFollowDraw took the first sample at the key only, so every head
  went to sample_4. Now each sample at the key judges the draw (LpFollowOne): its own texture size / format / pixels.
  The log showed the red head drawn untextured (dark) and with sample_5's pixels #5adf8337 (lit): mode 1 fits both.

## 2.2.0-dev.482 (2026-12-06) - follow the game's light: diagnostics
- The user: still not lit. dev.481's log only had the first (untextured) pass of each object. Now every followed draw
  within 40 m of the camera is logged every 60th frame (150 lines), and the samples window shows for the selected lamp
  (one of the sample's) its fitting's distance, lit / dark and how many objects (lit) were seen last frame.

## 2.2.0-dev.481 (2026-12-06) - follow the game's light: other models at the same draw key left out
- The user: dev.480's follow did nothing. Log: the sample's draw key (201 indices from 0, base 0) is shared by other
  models (256x256, 1024x256, 512x512 textures), all "dark", and the lamp took the nearest. Now a textured draw of
  another texture size / format is skipped; passes merged within 0.3 m (was 5 cm); a lamp is lit if any seen object
  of its sample within 0.5 m of the nearest one is lit.

## 2.2.0-dev.480 (2026-12-06) - lamps by sample: "follow the game's light"
- The user: tie the blinking of these lights to the game's texture showing; when the game draws none, the group's own.
- Per sample (new row, under "compare vertex data"): off / lit = this texture / lit = another texture (made dark;
  a sample made with no texture: lit = any texture). The game's draws followed: index count + start + base of the
  sample's own draw and of every draw it was found in (kept as "W" lines). worldedit.inc WeBefore calls LpFollowDraw
  for every world draw (also with the editor closed) when such draws exist (a hash table, g_folN): the object's place
  and lit / dark (any pass lit = lit; the pixels' hash when the sample has one), per frame. LampBlink (newlook.cpp)
  -> LpGameBlink for a sample's lamp: the nearest seen object of its sample within 15 m (last frame) sets lit / dark,
  0.08 s fade; not seen for 0.5 s: its group's blinking (LampBlinkOwn). Log: "lamp follow:" lines (60).

## 2.2.0-dev.479 (2026-12-06) - lamps by sample: texture pixels read without waiting; rarer checks
- The user: dev.478 works but FPS fell a lot. LpTexHash copied a mip out and read it at once (the CPU waited for the
  GPU) for every new texture seen. Now: the copy queued (8 at a time), read 2+ frames later with DO_NOT_WAIT
  (LpTexTick); meanwhile the draw is looked at again in 5 frames. Hashed only when a sample compares pixels and has the
  draw's texture size / format (LpTexWanted). Placement looks at each object every 60th frame (was 20).

## 2.2.0-dev.478 (2026-12-06) - lamps by sample: "compare texture pixels"
- The user: red lights still put on yellow ones: one texture size and format (64x64, 70), other colours.
- LpTexHash: the pixel shader's slot-0 texture, a mip of at most 64 x 64 copied to a staging texture and read at once
  (BC blocks / rows hashed), kept by pointer + description (4096). A new sample keeps it (thash; "H use hash" line) and
  compares it by default (new row "compare texture pixels", under "ignore texture"); placement hashes only if a sample
  asks. The test table shows both hashes. Samples made before: make them again.

## 2.2.0-dev.477 (2026-12-06) - lamps by sample: the look from the textured pass; each sample's own look
- The user: samples made with texture 0x0 (a sign: 256x256 fmt 70 in the test). An object is drawn in several passes,
  its shadow / depth ones with no texture; the sample took whichever draw came first. Now it waits (30 frames after
  the mesh is read) for a draw with a texture; none: untextured as before (traffic light heads unlit).
- Placement: the per-object "seen" key holds its textured and untextured passes apart (the first seen held the other
  off 20 frames: the test flipped blue / green as you looked around), and each hit is placed only if its own sample's
  look fits the draw (before: any sample's look let all shape-fitting samples in). Test: an untextured pass of a
  textured sample is not judged. Samples made before with 0x0: make them again.

## 2.2.0-dev.476 (2026-12-06) - lamps by sample: "compare vertex data"
- The user: red heads still fit the yellow sample (dev.475's neighbours: none within 2 m; the gantry's 4 heads are
  the same pieces in one mesh, no texture in slot 0 while unlit; a texture when lit: blue/green flips in the test).
- WeMesh.gsig (worldedit.inc): each piece's vertex bytes but the place, hashed per corner and summed (any order).
  A new sample keeps its anchor's and neighbours' (asig, esig; "G use anchor e..." line). New row "compare vertex
  data" (under "ignore texture"): the anchor's and neighbours' must match too (matching and test: blue if not).
  Samples made before: "make the sample again". The test log and the creation log show the signatures (#xxxxxxxx).

## 2.2.0-dev.475 (2026-12-06) - lamps by sample: a new sample's neighbours (red / yellow traffic light heads)
- The user: a traffic light's red and yellow heads are the same piece (35v 52t + its lens), no texture in slot 0
  (look 0x0), so both samples fit every head and the lamps went on one or the other. New row "its neighbours, m"
  (under "new sample"; for the next sample made): touching only (as before) or + the object's pieces within 0.5 / 1 /
  1.5 / 2 / 3 / 5 m (nearest first, not over 2 x that size), kept as more "E" pieces: a place fits only with them where
  they were (the red head: two heads below it; the yellow: one above, one below). kLpExtra 8 -> 16.
- Making a sample now logs all the object's pieces (vertices, triangles, size, distance from the anchor).

## 2.2.0-dev.474 (2026-12-06) - lamps by sample: shape tolerance per sample
- The user: a sign 4 cm smaller than the sample (5.64 x 4.85 vs 4.89) failed the shape fit. New row "shape tolerance,
  cm" (under "ignore texture", K/L: auto, 1, 2, 3, 5, 7, 10, 15, 20, 30, 50, 75, 100). Auto = as before (1 % of its
  size, at least 1 cm). LpTol(S) everywhere the tolerance was used (matching, touching pieces, test, its table); the
  any-order search's early stop (64 x tol^2) grows with it. Saved as "D <cm>" after the sample's S line.

## 2.2.0-dev.473 (2026-12-06) - lamps by sample: "ignore texture" per sample
- The user: road signs are the same fitting with another texture (other text, 2048x2048 fmt 70 vs the sample's 1024x512
  fmt 76): the test showed them blue (other look). New row "ignore texture" (under "sample", K/L or Enter): the
  sample's texture size / format no longer compared, only the vertex stride (LpLookOk: auto placing, the draw's
  pre-check and the test). Saved as a "T 1" line after the sample's S line (older builds skip it). g_bsVer bumped.

## 2.2.0-dev.472 (2026-12-06) - lamps by sample: room for 256 samples (was 48)
- The user asked for 128 or more. kLpMax 256 (lampplace.inc); the "full" message now gives the number.
  Per-draw sample loops stay linear (256 cheap compares); NewLook_lamp_samples.txt format unchanged.

## 2.2.0-dev.471 (2026-12-06) - world editor: room for 4096 model kinds (was 256)
- The user: Ctrl+, (a model's baked light, every object of it) stopped working, "not below 100". Their
  NewLook_world.txt had 256 kind lines: the list was full, a new model got no entry ("baked light 100%" in the log).
- Now kWeKinds 4096. WeKindFind by an open-addressing hash of the sig (was a loop over all); the draw's test
  (WeBefore) by a 65536-bit set + a hash of the kinds' index counts (WeKindCnt; dev.457's 4096-bit set + loop).
  Both made again when the list changes (g_weKindVer: load, add, remove). A full list now says so.

## 2.2.0-dev.470 (2026-12-06) - Low also turns off WET ROADS and car paint reflections; your values back after Low
- The user: Low turns off the whole WET ROADS section (SecWet 249) and the cars' screen reflections (CarPaintReflections
  109, "Отражения на краске машин", in CARS).
- "Low only" rows (a value on Low, QK on the rest): 249, 109, and STREET LAMPS' switch 251 (was {0,1,1,1,1}: High
  turned the lamps on even if the player had them off); the game-light rows of dev.468 are such rows too.
  Going to Low stores every preset row's value (g_qualLowKeep; ini QualityLowKeep, written only while Low); leaving
  Low for another preset puts those rows back as they were, then SecEnforce. Custom keeps its own memory as before.
- Checked: REFLECTIONS lost nothing. dev.464 moved its car paint rows (CarPaintReflections, clear coat, flakes, paint
  finish, sky probe, the new paint model...) to the new CARS section; the rest sit under collapsed sub-headings in Fine
  (the Graphics tab shows the three main rows + "27 more in Fine").

## 2.2.0-dev.469 (2026-12-06) - settings profiles can be renamed in the menu
- The user: profiles renamed in game. New row "Profile: rename" (param 723 ProfileRename, an action: L) under the
  other profile rows (Quality group, quality custom). L starts typing the chosen slot's name: the row of the slot shows
  "N: name_"; letters of the keyboard layout now (ToUnicodeEx with the window thread's HKL, Russian too), Backspace,
  Enter keeps (trimmed; empty = no name), Esc leaves it. Max ~60 bytes UTF-8.
- Names now in scripts/NewLook_profiles/profileN.txt (UTF-8, one line), not [Profile] Name= in the ini (the ini API
  would mangle UTF-8 through the ANSI code page). profile1.txt / profile2.txt written for the two existing slots.
- While typing: Keys() returns at once (no other key works; DroneCam held), and g_profBlock holds EVERY key back from
  the game (menukeys.inc: DirectInput state / events, window messages incl. WM_CHAR, the exe's GetAsyncKeyState),
  kept till all keys are up after Enter / Esc, so neither reaches the game.

## 2.2.0-dev.468 (2026-12-06) - presets: lighting kept, Low = game light; settings profiles; no section marks
- The user: no marks by the sections' names in the left rail (the settings inside keep theirs). menuui.inc UiSettings.
- Presets (sections.inc kQual): a keep value QK (-12345) - the preset neither sets nor checks that setting.
  - Medium: no star filter / smear / car ray burst (562, 570, 578 = 0 on Low and Medium; as set above); bounce
    light 0 (was already); "Stars / smear / burst: full res" (577) only Ultra / Extreme.
  - The lighting is never changed by a preset: the LampShadowMaps row (39) gone.
  - Low: STREET LAMPS off (SecLamps 251 = 0, 1 on the rest) and the game's own light on in full (448 road lamps,
    449 park & wall lamps, 451 halos, 452 beams, 459 near lights, 552 glows, 444 baked lamps, 450 road's baked
    light = 1 on Low, kept above). QualApply calls SecEnforce now.
  - Grass (261) only on Ultra / Extreme.
  - QualityCustom from older builds (other row count) is ignored, as before.
- Settings profiles (new profiles.inc, params 720 ProfileSlot 1..5, 721 ProfileLoad, 722 ProfileSave): in the
  Quality group, shown while the quality is custom. Files scripts\NewLook_profiles\profileN.ini ([NewLook] as the
  main ini, [Profile] Name= optional, shown as the slot's text). L on "load": LoadIni from the slot + PresetMemLoad,
  then the main ini saved. L on "save here": SaveIni into the slot. Changing the quality rebuilds the menu (rows).
- The user's settings before the check restored (snapshot 5 Dec ~23:30): scripts\NewLook.ini; the 01:06 file kept
  as NewLook.ini.bak_0106; profile 1 = before the check, profile 2 = 6 Dec 01:06. WetDebug left 0 (was 2: a debug).

## 2.2.0-dev.467 (2026-12-06) - menu marks: red dot new, violet dot changed (since 2.1.0); no experimental marks
- The user: no experimental marks; a small red dot on settings new since NewLook 2.1.0, a violet dot on changed ones,
  and the same said in the setting's description.
- MarkOf: kParamVer only (all its entries are 2.2.0 builds, after 2.1.0): c 0 red MK_DOT, c 1 violet. No stars, no
  age colours, no squares (kExpParams no longer read; WEATHER's orange square and "(experimental)" in its hint gone).
  Sections: red if any new setting, else violet. The view list's new views: a red dot.
- The description window: "Новое после NewLook 2.1.0 (в 2.2.0-dev.N)" / "Обновлено после NewLook 2.1.0 (...)".

## 2.2.0-dev.466 (2026-12-06) - quality presets redone; a fifth level EXTREME
- The user: Low / Medium / High / Ultra brought up to today's settings, plus EXTREME (everything at its best, whatever
  it costs); the user fine-tunes the values after.
- sections.inc kQual: 26 -> 52 rows, v[5]. High = today's defaults exactly (a fresh ini reads "High"). New in it: the
  kept casters (617), the far maps' sun step (185), the over-2-frames tricks (292, 294, 293, 297), the cloud reach (495),
  SkyFast (256), the reflections' sky speed (283), the moon mask (513), the reflections' reach (66), SsrRay (165),
  ReliefSky2 (298), the grass (262, 291), the lamps' full-quality count (473), screen / soft shadows' and full detail's
  reach (458, 515, 468), the glow (490, 595), LampBestHalf (596), LampCarFull (589), FarCones (501), the seasons'
  distances (319, 324, 694), StarFullRes (577). LensDropsOn (230) out: a look, not a cost.
- Ultra: more reach, budgets and resolution (clouds 80 %, lamps at full size, lamp shadow maps 39 and the city's height
  map 186 on), the over-2-frames tricks kept. EXTREME: those off too, clouds 100 % and quality 1, every reach and
  budget at its top (lamp shadow objects 2000, kept casters 2500, snow 200 m). Shadow maps stay 4096 x 4 (each 64 MB:
  D3D11's ~128 MB a texture).
- kQualTop = 5 (P_QUALITY 0..5; menu.inc / menuui.inc clamps; bench: EXTREME measured too, under the same address-space
  guard as Ultra). Russian: Низкие / Средние / Высокие / Ультра / ЗАПРЕДЕЛЬНЫЕ. kParamVer { 240, 466, 1 }.
- QualityCustom's ini buffers 512 -> 1024 (52 values). A saved QualityCustom of 26 values is not read (custom memory
  starts again).

## 2.2.0-dev.465 (2026-12-06) - menu: no duplicates, capitals, no preview pictures, contact shadows gone
- The user (dev.464 screenshots): main settings showed again inside their sub-headings (with a second MORE divider):
  OrderGroup leaves a group's main settings out of its sub-headings (a sub-heading left empty is not shown).
- No "MORE" caption: a thin line under the main settings only. Every name starts with a capital (UiCap: labels,
  sub-headings; Latin and Cyrillic, after a child row's indent). A main row with no simple name ("Sun path") uses its
  own translated label.
- Preview pictures off (kUiPictures false; the user adds pictures in a later update): the window is "ОПИСАНИЕ".
- Contact shadows (ContactStrength 0 .. ContactBias 10, H_CONTACT) out of the menu and forced off in SecEnforce: they
  do not work (they ghost behind the car; off by default since then, see "Screen-space contact shadows ghost").
- Renamed: "screen reflections" -> "экранные отражения", "the river" -> "water" / "вода".
- Quality presets (Low .. Ultra + a new EXTREME): handed to a separate session (nl-quality).

## 2.2.0-dev.464 (2026-12-05) - menu regrouped; a new section CARS
- The user approved the regrouping (MENU_GROUPS.md) and chose a new section "Cars".
- sections.inc: S_CARS (switch SecCars, param 719: not in the 242.. row, so SecP(s) gives a section's switch; every
  P_SEC0 + s now SecP(s)). CARS: the paint finish (285-289, with the colour strips), the new paint model and its
  parts, reflections on the car, light and shade on the car (from SKY), tyres. Its kill list: 605, 285, 586 (285 out
  of REFLECTIONS' list). Main rows: finish, new paint model, paint reflections. In the sun pass lists.
- Every section regrouped by what the player sees: main rows, then sub-headings by topic (34 new: far mountains,
  clouds, night sky, haze, spray, grass, glow, where lamps shine, the game's lamps and effects, car rain in 5, spring /
  autumn / winter, star filter / smear / bursts, ...), then performance ("quality (what it costs)" now reads
  "производительность"), debug last (dim). The lamps' 40-row flat list is in sub-headings now. adv[] 96 -> 112.
- Debug stays at each section's end (not one shared group: simpler; the user can ask). 551/552 (the game's glows,
  spray) under Lamps > the game's lamps and effects. 621-623 (car shadow) stay in SHADOWS (its switch kills them).
- ProfileOnly (491) up to 16 (15 is CARS now, 16 the grass). Bench: g_qbCost has CARS' entry.

## 2.2.0-dev.463 (2026-12-05) - menu: On / Off rows, the paint colour strips back, all Russian, main settings apart
- The user: every 0/1 setting should read ON / OFF; the paint finish's colour strips (old menu, 1.98c) back; translate
  everything; the main settings set apart from the rest even in the Fine tab.
- menuui.inc: UiIsBin / UiChoice: a setting of only 0 and 1 (step 1) with no own words reads On / Off (green / red),
  in both row kinds and the preview's file name (a value picture). UC_STRIP: the hue / brightness / saturation strip
  under PaintFinishHue / Bright / Sat when PaintFinish is set, with a marker at the value (rastered per pixel).
- Fine tab: a group's main settings (the Graphics tab's rows) drawn larger with an accent bar, then a MORE divider,
  then the rest; debug / test / noise sub-headings drawn dim. UiSmallRow returns its height.
- Russian: 24 settings had no Russian (FarDeck*, SkyCloudBase/Thick/Dist, LampFarGlow*, FarCones*, LampSoft*, the
  lamp priority rows, LampZones, LampHidden*, LampDebug, MoonMaskQuarter): labels + help in both languages
  (lang_p2.inc). ~90 choice words (kUi in lang.inc); the built strings in ChoiceText (the clock, "now ...", units,
  eye adaptation, lamp groups) in Russian when Ru(). The Language row's English label was mojibake: fixed.
- NewLook_MenuDump(path): every group's rows as text (Russian missing marked) for checks without the game.
- Still to do (the user's): the 2 / 3 key aliases (dev.453) out before the release (TODO.md); the regrouping of the
  sections (a proposal first).

## 2.2.0-dev.462 (2026-12-05) - traffic headlights fade in
- The user (dev.461: better): a car coming out from behind the camera visibly switches its headlights on. Why: the
  cars are known only from their main-view draws (carlights.inc); one behind the camera is not drawn, so it is new
  when it shows, then lit after 0.25 s seen driving, at full strength at once.
- Now: Car.litT; CarLights fades the light in over 0.4 s (smoothstep) from then. A car clearly driving (smoothed
  speed over 6 m/s, steady, forward) is lit after 0.1 s (parked ones still 2.5 s, others 0.25). Re-found lit cars keep
  their litT: no fade again.
- The real fix would be the cars from the engine (the traffic manager's slots, dev.58z3): every car, seen or not.

## 2.2.0-dev.461 (2026-12-05) - soft headlight shadows: no taps where the light gives nothing
- The user: CAR LIGHTS heavy at night, COLOUR costly. Their night log (2560x1440): with CAR LIGHTS on the game's own
  part of the frame grew ~3.9 ms (19.1 -> 25.8 ms GPU frame; the mod's passes +2.8: far lamps +0.8, refl. apply +0.5,
  tiles, rain/trails). The game's headlight light is our copy (headlight.inc kHlSrc, HeadlightShadowSoftness 12):
  16 shadow taps on every pixel of each light's volume, inside the cone or not.
- Now: the light's reach first (in the cone, attenuation, n.l, the pattern, the colour); none: 0 without the taps (the
  result was 0 there anyway). Then 4 outer disc taps; all lit / all shadowed: that, else the 16 (edges only).
  One exit (fxc X4000 on an early return). fxc ps_4_0 both variants: clean.
- COLOUR: the look pass 0.8 ms by day, to 1.25 at night (the smear LensStreaks 2.1 + StarFilter 2.05 at full res,
  StarFullRes 1: ~12 full-size passes). Not changed: StarFullRes 0 puts them at half size (a setting).

## 2.2.0-dev.460 (2026-12-05) - Debug: the game's passes' GPU time (GamePassesGpu 718, gpupass.inc)
- The user: what of the GPU can go (the game's work the mod covers anyway). For the run the engine's token 27
  (OMSetRenderTargets) handler is wrapped: a timestamp query before each target change, a disjoint query per frame (a
  frame: the playback's buffer or read pointer going back), a ring of 6 frames read back without flushing. Segments
  named by their targets (RT0 size / format / count, DS size) and the n-th time this frame; draws counted in the
  permanent draw wrappers. 10 s as the mod is, 10 s with g_userOn off. NewLook_gamepasses.txt: per segment and by targets.

## 2.2.0-dev.459 (2026-12-05) - the VS constant buffer binding: mirrored from Direct3D's own calls
- dev.458 in game: after 10497 checks (~28 s) slot 1 differed from the engine's commands (another binder on the
  immediate context), and the fast path stopped for good. Now VSSetConstantBuffers is hooked in code (HkVSSetCB, ~1k
  calls a frame) and mirrors every binding on the immediate context (the engine's handler 1 no longer wrapped); the
  engine's draw handlers (6, 14) still mark its draws. A mismatch forgets the slots till bound again; 50: off for good.

## 2.2.0-dev.458 (2026-12-05) - into the engine: the VS constant buffer binding read from its commands
- engtok.inc TkPermInstall (frame 300): handlers 1 (VSSetConstantBuffers), 6 (DrawIndexed), 14 (DrawIndexedInstanced)
  of the engine's token table wrapped for good. 1 keeps the binding per slot (start, count, the pointers at the handler's
  16-byte aligned place); 6 / 14 set g_tkDrawCtx while the engine's draw runs. TkVsCb: inside an engine draw, the slot's
  buffer without VSGetConstantBuffers + Release (WeBefore, WeInstKey). Checked against Direct3D on the first 3000 and
  then every 64th; one mismatch: not used again, logged. "engine: the last 30 s" lines in the log. TkCheck shared with
  the command log (which now saves / puts back these wrappers as the table's entries).

## 2.2.0-dev.457 (2026-12-05) - draws: the world editor's per-draw kind loop gone
- The engine command log (dev.456): with the mod on a game draw costs 0.74 us in the engine's handler, off 0.41 (+5.2 ms a
  frame on ~12.6k draws); the hooks' log: SsBeforeGameDraw ~2.1 (the sun shadow pass's real work) and WeBefore ~2.1 ms.
  WeBefore looked through every model kind (the user's file: 256, 64 bytes each) on every draw for one with the draw's
  index count (dev.433). Now the counts are a 4096-bit set made once a frame; only a draw whose bit is set looks through.

## 2.2.0-dev.456 (2026-12-05) - engine command log: + 10 s with the mod off
- The user: "first a measurement without the mod". EngineTokens 717 now takes two windows (TkMeasure): A 10 s as the
  mod is (the one-pass record in it), B 10 s with g_userOn off (as Y; skipped if the mod was off, the lamp placement
  or a bench runs), then on again. NewLook_engtok.txt: both tables and A - B per token (the mod's part under each).

## 2.2.0-dev.455 (2026-12-05) - engine command log: works with MW2012FpsUnlock
- dev.454 in game: "the interpreter is not as expected (05 90 90 ..): not touched". MW2012FpsUnlock's "command replay
  guards" put a jmp at 0xd9abe3 to its stub (test / je / cmp edx, 0x45 / ja / mov eax, [edx*4 + 0x10e6c50] / jmp back):
  the same table, a range check first. The check now accepts that (the jmp's stub loads from the table).

## 2.2.0-dev.454 (2026-12-05) - Debug: engine command log (EngineTokens 717, engtok.inc)
- ENGINE_RECON.md 1.4, the first step into the engine: for 10 s the 69 handlers of the engine's token table (0x10e6c50,
  .data) point at TkWrap (one wrapper: the token is the dword before the read pointer, its argument length how far
  the handler moved it; __thiscall, no stack arguments: called back as __fastcall), then are put back. The
  interpreter's load (0xd9abe7) is checked first; nothing changes if it differs. NewLook_engtok.txt: per token a
  frame's count, argument bytes, time; one whole playback pass (from the interpreter's start of a buffer to the next)
  with its first 8 argument dwords, PSSetShader's shader named by PsNameOf.

## 2.2.0-dev.453 (2026-12-03) - key aliases: 2 = Y, 3 = Ctrl+J
- The user: "aliases: Ctrl+J on 3, Y on 2". Top-row 2 toggles the mod as Y does (not with Ctrl / Shift); top-row 3
  opens / closes the world editor as Ctrl+J does (not with Ctrl / Shift). Y and Ctrl+J still work. Both digits are
  read every frame (Pressed keeps its state). Free before: the mod uses 9 / 0 only in the photo mode, DroneCam only
  F keys (its TrafficKey is F3, as the lamp editor since dev.336: noted, not changed).
- Like every key of ours: nothing while the game is not in front (Keys: OurWindowActive), nothing while a name is
  typed (digits go into it). 2 / 3 are not in MenuBlockKeys: the game still sees them with the menu open
  (NFS13 has no default action on them that we know of; add 23 to MenuBlockKeys to hold them back).
- Files: newlook.cpp (Keys, NL_VERSION). Asi only; installed by a background wait for the game's exit.

## 2.2.0-dev.452 (2026-12-03) - the lamp map: 32768 lamps (was 8192)
- The user: "add: the lamp map is full" (8192). kMaxMap 32768; the far glow's list (kGlowMax) and LampProbePick's
  candidates with it. The undo (whole-map snapshots, 24 steps) kept under ~48 MB (oldest dropped, at least 4).

## 2.2.0-dev.451 (2026-12-03) - lamps: blinking for a group; Ctrl+C takes the shadow fitting
- GS_BLINK (256, GS_ALL 511): a group's lamps share the blinking (on / off, lit, dark, fade in, fade out; the shift
  stays each lamp's own); Preset lBlink, lBOn .. lBOut saved as " B<on>:<lit>:<dark>:<in>:<out>" at the line's end.
  In the window a group's blinking rows show the diamond; Ctrl+K/L: this lamp only.
- LampClip + fit: Ctrl+C / V copies the shadow fitting too.

## 2.2.0-dev.450 (2026-12-03) - lamps: blinking
- MapLamp blink, bOn, bOff, bIn, bOut, bPh (saved " B<lit>:<dark>:<in>:<out>:<shift>"): a cycle fade in, lit, fade out,
  dark (smooth ramps), shifted by bPh. LampBlink x the light: the near list (kept in it when dark: its slot and shadow
  map stay), the far lamps, the far glow (rebuilt every 15 frames: steps far off). A blinking lamp is never baked.
- The lamp window: a part "blinking" (props 20..25: on / off, lit, dark, fade in, fade out, shift, s; steps 0.03 ..
  60 s); onto the selected lamps (MultiApply), Ctrl+C / V. Not a group setting.

## 2.2.0-dev.449 (2026-12-03) - lamps by sample: any vertex order; the test drawn, a comparison
- dev.448's test in the tunnel: the other lamps in the same mesh had the sample's counts (20 / 34) but 40..68 cm off:
  their vertices listed in another order (LpFit pairs them by order). lpmath.inc LpFitAny: the order first, then
  (pieces up to 256 vertices) both pieces' main axes, the 48 ways (axes' order, signs, mirrored too) with every vertex
  to its nearest, the best refined twice by Horn on the nearest pairs. Used by the auto placing and the test.
- The test's boxes were not drawn: TrPathPresent ran only for the traffic / lamp debug: + LpTestOn.
- The box nearest the screen's middle drawn white and compared with the sample in the window: vertices, triangles,
  size, texture size / format, vertex size, the shape's error against the tolerance, touching pieces, the verdict.
  The log lines: + size and look.

## 2.2.0-dev.448 (2026-12-03) - lamps by sample: "test sample"
- The user: a tunnel's lamps never got the sample's lamps, no way to see why. A row "test sample" (Enter): nothing put
  while it is on; every drawn object in the radius read, its pieces as boxes (trafficviz TvSeg, LampDbgFill):
  green found, yellow same counts but the shape's error over the tolerance (the best error in the window), orange
  touching pieces missing, grey about the sample's size with its look but other counts (split differently), blue
  same counts, another look (texture size / format, vertex stride). Counts in the window, the first 80 in the log.

## 2.2.0-dev.447 (2026-12-03) - lamps: their own light radius; the light outside the cone in fine steps
- MapLamp.rad (saved " R<m>"): a lamp's own light radius over its group's / the Lamps' (LampRad). The window's
  "light radius" row: Ctrl+K/L (or a custom lamp, or one with its own already) steps the lamp's own (+ the selected),
  1 m steps, below 1 m back to the group's; without Ctrl on a group's lamp: the group's as before. Used by the near
  list (upX.y), the far lamps, the air glow, the cone handle, the bake; g_lampRadMax widens the shadow maps' reach
  and LampReachAll. Copied / pasted with Ctrl+C / V.
- spill (outside the cone) float %: SpillStep 0 0.2 0.5 1 1.5 2 3 4 5 6 8 10 12 15 20 25 30 40 .. 100 (was 5 %
  steps: the user: 5 % of a strong spot far too much). Saved with fractions (map, groups, templates, samples).
  The far lamps' F[11]: 2 x spill in 0.1 % (PS_FarLamps fs * 0.001, was x 0.05).

## 2.2.0-dev.446 (2026-12-03) - clouds: the march no longer runs out on a near cloud's edge (sky worker)
- New: an offline cloud rig. src/nlcloudrig.cpp (build_cloudrig.bat -> build/NewLookCloudRig.exe) runs sky.inc's real
  clouds + resolve + the sky draw's SampleCR upsampling on a fixed sunset view with the player's settings (NewLook.ini:
  cover 0.4-0.5, quality 0.5, res 0.8, base 800, thickness 6000, reach 20 km, SkyFast 0/1), the same noises, N frames.
  tools/cloudrig.py: `run <name> [sky.inc variant] k=v`, `ref name=..` (march 4x finer, no step budget, 64 visits),
  `cmp <names> ref=..` (holes / darks vs the reference, grain, flicker, sharpness) + PNGs in rig/. Also GPU ms of the march.
- Found on it: the light dots in a far cloud seen past a near one's thin edge are the march's step budget (maxIt) used
  up: with no budget they all go. Where it went (diagnostic): 46 % empty in-cloud steps (the cheap shape says cloud,
  the eroded density none), ~20 % going back a big step at each re-entry, 4 % lit. The ray zig-zagged along the edge.
- Fix (clouds()): never back past where it last went out (tOut); the budget counts a step's cost (lit 1, cheap big
  0.25, empty in-cloud 0.35; at most 4 x maxIt steps). Rig (5 views x SkyFast 0/1): holes as with no budget at all
  (e.g. 3.4 -> 1.2 %, 9.2 -> 3.7 %), grain and flicker a little down, no blur, darks unchanged. Cost at 1280x720 x 0.8:
  SkyFast 1 -0.08 .. +0.2 ms, SkyFast 0 +0.1 .. +0.5 ms (rays now reach the far clouds and light them).
- Rejected on the rig: in-cloud empty steps growing (x1.5, x2 ..): grain doubled.
- Installed (the game closed). Backup sky.inc.dev445.bak.
- The user (in game): the grain is gone. Cloud-edge grain topic closed.

## 2.2.0-dev.445 (2026-12-03) - clouds: dev.443 / dev.444 taken back (sky worker)
- The user (dev.444): the clouds' quality much worse at any settings (mushy, smeared, coarse). sky.inc = dev.442's
  (sky.inc.dev442.bak: dev.439 anti-ringing + dev.440 outlier easing). Lessons: the long history (0.06) blurs the
  clouds; stretching the in-cloud step from the start ((t1 - t) / (maxIt - k), 30 km / 160 = 190 m) coarsens every long
  ray, not only those that would run out.
- Still open: the grain on edges / in the gaps. Known: SkyFast hides the gap grain (budget running out is involved);
  SkyCloudHalf 1 worse. Next: an offline harness (the cloud shader on a test view, compared frame by frame) before any
  more in-game rounds; a stretch only once the remaining budget is short; or a larger maxIt for long rays.
- Installed (the game closed). Backups *.dev444 none: sky.inc.dev443.bak holds dev.443.

## 2.2.0-dev.444 (2026-12-03) - clouds: the in-cloud step stretched to finish the layer (sky worker)
- The user (before testing dev.443): with SkyFast the grain in the gaps (one cloud seen through another) goes, an even
  grain over the clouds comes. SkyFast grows the in-cloud step with distance: so the gaps' grain IS the budget
  (maxIt) running out mid-layer (dev.441's guess), not the jitter; dev.441's fill of the rest was wrong (grainy).
- clouds(): in cloud, grow = max(grow, (t1 - t) / (maxIt - k) / small): the steps left always reach the layer's end;
  a smooth length (no per-pixel jumps). Its coarser steps' grain is for dev.443's longer history to average.
- Built over dev.443 (same pending install: the waiter copies the build at NFS13's exit). Backups *.dev443.bak.

## 2.2.0-dev.443 (2026-12-03) - clouds: the 2x2 turn accumulates over many frames (sky worker)
- The user (dev.442): SkyCloudHalf 1 is worse (blockier, grain stronger), so a history alone at 0.5 is not it either.
  The grain is the march's: a per-pixel, per-visit jittered start over sharp detail-eroded edges.
- resolve() (the 2x2 turn, SkyCloudHalf 0): the history on again for the main view (`cs->hist = cHalf || mainV`;
  1.98j had it off): new = lerp(history, this frame, 0.2 on the pixel marched now, 0.06 elsewhere); the history
  clamped to the 3x3 march's weighted mean +- 1.5 sd (+ a small pad; was min / max + 25 %); next to the city (a marked
  march pixel round it) this frame's alone (1.98j's smear). dev.440's outlier easing removed (in its place).
- Risk to check: ghosting while turning fast / the clouds shaking (1.98j). sky.inc + NL_VERSION; sky shaders compiled
  offline. Background install on NFS13's exit. Backups *.dev442.bak.

## 2.2.0-dev.442 (2026-12-03) - clouds: dev.441 taken back; the grain's real cause found (sky worker)
- The user (dev.441): the grain much stronger (the extrapolated rest's mean light dark / grainy); at layer 3500 m the
  grain too. sky.inc back to dev.440 (sky.inc.dev440.bak).
- Real cause: the cloud history is used ONLY with SkyCloudHalf 1 (sky.inc `cs->hist = cHalf`, 1.98j turned the 2x2
  turn's history off: shaking clouds, the city smeared up). The user's ini has SkyCloudHalf 0: the screen shows the raw
  march, its start jittered anew each visit (up to a 300 m big step): thin parts and clouds seen through gaps hit / miss
  pixel by pixel. Why dev.439 / dev.440 (history-side fixes) did nothing.
- Next (waiting for the user's test with SkyCloudHalf 1): either recommend 1 (default) or a fix for 0 (no per-visit
  jitter without a history, or the 2x2 turn with resolveHalf's history).

## 2.2.0-dev.441 (2026-12-03) - clouds: a ray whose steps run out finishes the layer (sky worker)
- The user (dev.440): no change; speckle where one cloud is seen through another. So not the history (dev.439 / 440
  stay, harmless). Their ini: cloud base 800 m, layer 6000 m (default 3500).
- Cause: the march's budget (maxIt = lerp(72, 160, quality)) vs a low ray through a thick layer (up to 30 km, 40 .. 80 m
  a step in cloud): the steps ran out mid-layer and the rest was dropped: the sky through the cloud, where it ran out
  differing pixel to pixel (quality changes the steps with the budget: no help from it).
- clouds(): the samples' mean density (x CloudReach) and light are kept; after the loop, if t < t1 and T >= tEnd, the
  rest of the layer (t1 - t) x 0.5 at that mean density adds its light and transmittance. No setting.
- sky.inc + NL_VERSION; sky shaders compiled offline. Backups *.dev440.bak.

## 2.2.0-dev.440 (2026-12-03) - clouds: no grain where one cloud is seen through another (sky worker)
- The user (dev.439): the edges fine where clouds do not overlap; grain / speckle stays where one cloud is seen through
  a gap in another (4 shots). Their ini: SkyCloudHalf 0 (the 2x2 turn: each pixel marched every 4th frame, x0.25 into
  the history), SkyFast 0.
- Cause: the march's big empty steps (300 m, jittered each visit) after leaving the near cloud hit the far cloud's thin
  edge on one visit and miss it on the next: a binary per-pixel flicker the 4-frame x 0.25 average could not hide.
- resolve(): the 3x3 march mean (2-1 weights, the city's marked pixels out); an outlier (its distance from the mean
  over the neighbourhood's range, alpha + light) nz: m eased toward the mean x0.7 nz and blended into the history at
  lerp(0.25, 0.1, nz). A smooth gradient (near the mean) as before. resolveHalf (SkyCloudHalf 1) unchanged.
- sky.inc + NL_VERSION; sky shaders compiled offline. Installed (the game closed). Backups *.dev439.bak.

## 2.2.0-dev.439 (2026-12-03) - clouds: no islands of dark / light dots on their edges (sky worker)
- The user's shot (sunset, pink clouds): patches of fine dark and light dots on the clouds' edges, like dithering, the
  density "subtracted and added"; the same at any quality / SkyFast.
- Cause (from the code): SampleCR (sky.inc, Catmull-Rom from 9 bilinear taps) has negative lobes; it resamples the
  cloud history every frame (resolve / resolveHalf) and upsamples the quarter-size clouds in the sky draw. At a sharp,
  grainy edge (the jittered march) it over- / undershoots; the history fed the overshoot back into itself frame after
  frame (the neighbourhood clamp's pad let it stay): stable speckled islands.
- Fix: SampleCR's result held within the min / max of its 4 nearest texels (anti-ringing, as bicubic TAA does);
  sharpness kept elsewhere. +4 loads per call. No setting.
- sky.inc + NL_VERSION; sky shaders compiled offline (main x3, resolve, clouds; ps_4_0). The sky is compiled by the
  asi at start (not in NewLookCC). Background install on NFS13's exit. Backups *.dev438.bak (sky.inc, newlook.cpp).
- If dots stay: the march's jitter itself at low density (the resolve's pad 0.25 / 0.1 of the range) is next.

## 2.2.0-dev.438 (2026-12-03) - CPU: statistics only on sampled draws, small caches, /GS-
- dev.437 measured: 74 -> 82 FPS. The user: faster after loading, slower later: the game's draws grow as the city
  streams in (2.5k -> 12.7k a frame), ours a draw times that.
- HtScope (the log's "ours round the game's draws") timed every 16th draw x16 (k), none of the others; HT_CALL too.
- PsRecOf: the last shader's record kept (asked 4-5 times a draw). LampInMap: a found lamp near a map lamp cached
  8 frames (MapNearestGrid twice a frame each). The "final pass seen" log check: GetTickCount once a frame.
- build.bat /GS- (the stack cookie checks: 1 % of the drawing thread).

## 2.2.0-dev.437 (2026-12-03) - CPU: from the drawing thread's profile
- The profile (dev.436, 74 FPS): the drawing thread busy, ours 57 % + Direct3D from ours ~24 %, the game ~8 %.
- VSSetShader hooked (cv 11): the immediate context's VS kept (g_curVs; ClearState / ExecuteCommandList(false) -> 0);
  DrawVs uses it, Direct3D asked every 256th draw to check (4 differences: tracking off, logged).
- The sections' timers (HsScope: LS, RAIN, CAR, SS) only on draws their work can happen on (ShadowDrawNow: the sun
  shadow map's depth bound, cached by the targets' number; a car's VS by carBits).
- IlFind: a 512-slot cache by layout (cleared when one is added). ScBufWritten: resources not VB/IB remembered
  (the constant buffers' UpdateSubresource asked GetType + GetDesc each time).

## 2.2.0-dev.436 (2026-12-03) - CPU profile: the drawing thread
- dev.435's profile sampled the thread calling Present: 74 % waiting in ntdll, ours 1.5 %, d3d11 0.3 %: the game draws
  from another thread. g_drawTid (the first immediate draw of a frame, DrawScope); CpuProfile samples both:
  NewLook_cpuprof.txt (draws), NewLook_cpuprof_present.txt (Present); the log line names each thread.

## 2.2.0-dev.435 (2026-12-03) - CPU: lamps by sample only in F3; the hidden-lamp test faster
- The user: Lamps by sample's auto placing loaded the CPU with the menu closed: g_bsOn (= its window, Ctrl+M) kept the
  world editor's machinery (constant copies, keys, LpOnDraw) on for every draw. Now g_bsOn = window open AND view 24.
- LampHiddenYield: TzRead's fmodf per pixel -> x - 2 trunc(x / 2); a 4 x 4 coarse grid (furthest, any sky): a lamp
  over > 16 tiles told hidden from it; else the tiles scanned out at the first not hiding it (was: all, then compared).
  The same answers.

## 2.2.0-dev.434 (2026-12-03) - CPU: targets' number kept when the game's are put back; CPU profile (716)
- The user: ~56 FPS, GPU ~56 % busy, F3 (view 24) faster: CPU-bound, ours round the game's draws ~11 ms (passes 3,
  the rest the draw hooks over 12.8k draws). The hooks' own timing is mostly its rdtsc pairs (~0.1 ms a hook).
- g_rtGen from a counter that never repeats (g_rtGenNext); HkOMSetRT remembers the game's binding (RtNoteGame); OmSet
  putting exactly those views back gives the game's number again: MainTarget / DrawDsv / GrassEarly's answers kept.
  Before, every car-mask / late cut-out / paint / grass replay inside the G-buffer made them ask Direct3D again.
- CpuProfile (716, STREET LAMPS debug): cpuprof.inc samples the render thread ~1 kHz for 10 s -> NewLook_cpuprof.txt
  (our offsets; others by module + our caller); tools/cpuprof.py maps them with the build's PDB.
- build.bat: /Zi + /DEBUG /OPT:REF /OPT:ICF /PDBALTPATH:NewLook.pdb (no local path in the asi), the PDB kept per version.

## 2.2.0-dev.433 (2026-12-03) - CPU: the model kinds' draw signature ~7 ms -> near 0
- The user: FPS held at ~60 with FpsUnlock, the mod on or off. The log: CPU-bound, draw hooks 12.8 ms a frame, WeBefore
  7.06 of it: with model kinds saved (NewLook_world.txt "kind" lines) every draw's sig was worked out, PsNameOf walking
  all the shaders' names each time. Now: the PS name's hash cached by the shader pointer (256 slots, cleared when names
  are added), and with the editor closed the sig is made only for draws whose index count some kind has.

## 2.2.0-dev.432 (2026-12-03) - the yellow tier lights the ground; cut-off at full size too; graph: all lamps' GPU ms
- The user: the yellow lamps lit nothing (a band between green and red). The shaders skip pixels past P7.z = LampReach
  + LampRadius. LampReachAll(): max(LampReach, 714, the groups' reach + radius) + the biggest radius; P7.z and the
  zones' upload use it (the groups' own reach past LampReach had the same cut before).
- The user: LampCutoffSoft softened the inside, the circle stayed sharp: LampOne (the strongest lamp at full size in
  the sun pass) had no cut-off: its light ran to the tiles' edge (the cut-off's radius). Now the same fade there.
- LampGraph: "all" = PR_LAMPS + PR_LFULL first on the GPU line; the panel 440 wide.

## 2.2.0-dev.431 (2026-12-03) - the list's yellow tier; soft cut-off; F3: group light radius instead of static
- The user: 162 green, 0 cut and 597 red with LampsMax 256: the room left was not used; yellow should follow green
  outwards, the nearest first, then red. LampCutFarReach (714, now "yellow (list's rest) up to", def 0, step 10):
  map lamps past their green reach up to it are candidates, ranked after every green one (sc = -dist) unless priority
  0; in the list: yellow dot (upYel); the list's far crossfade at the yellow reach (near and far loops). A candidate
  with no room: state 7 (red when the far pass lights it, else a dim brown dot); was 3. Graph: "cut" -> "mid".
- LampCutoffSoft (715, def 1 = as before): LampCutoff's fade cf = saturate((L/c - 1) / it), smoothstep; LampMisc5.z.
- F3 lamp window: prop 16 "static" -> "light radius, m": its group's (LampGroupRadius), 1 m steps, 0 = the Lamps';
  in the colour part under the power. The static shadows stay in the files, out of the window.

## 2.2.0-dev.430 (2026-12-03) - lamp reaches by colour, group radius to 150, priority 0 never out, seen test off
- STREET LAMPS top: LampReach (28, green), LampFarReach (457, now "red (cheap light) up to") under it, + LampCutFarReach
  (714, def 1000): a cut lamp (in reach, no room in the list, yellow) gets the far pass's cheap light only this near.
- LampGroupRadius (161) 60 -> 150 m; the lamp shadow maps' far (lsFar) cap 80 -> 150.
- Priority 0 (a lamp's own or its group's): never out: no hidden test (LampHiddenYield), no seen test; was: only never
  cut by LampsMax.
- LampSeenCull (713) def 0, dark looks 3 -> 6 (the user: among trees the lamps blinked like fairy lights).
- LampGraph: the CPU ms on a third line (did not fit).

## 2.2.0-dev.429 (2026-12-02) - LampSeenCull: lamps lighting nothing seen left out; graph modes, lamp costs
- The user: from above the ground the lamps under it (tunnels) were all in the list (256 green) and cost, though none
  of their light reached the picture. LampHiddenYield needs the whole sphere (up to LampHiddenR) behind the scene;
  a buried lamp's sphere pokes through the ground (which faces away from it: n.l < 0, no light, still worked out).
- LampSeenCull (713, def 1, STREET LAMPS / posts after 505): PS_LampSeen, one pixel a lamp (VS_LampProbe's 256 x 1),
  8 x 8 points (shifted each frame) of the light sphere's screen rectangle on the frame's depth + normals: in reach,
  facing it (slack 0.15), not in its shadow map's shadow (its slot; none when t34 is not bound): lit count. Read back
  2+ frames later (3 stages). 3 dark looks in a row: left out (blue dot, also out of the far pass), still looked at
  (the dark ones first, up to 128, then the rest in turn); lit again: back, col x a fade 0 -> 1 in ~6 frames. Eye
  within its reach + 5 m or its centre behind the eye: lit (not looked at). Off in the lamp editor.
- LampGraph 712: 0..2, 2 = without white (the four on their own scale); a second line: GPU ms of the lamp light pass
  (list), full size, glow, far; CPU ms of the near and far loops (g_lcpuNear / g_lcpuFar, smoothed).
- "lamp debug" log line: + lighting nothing seen, looked at, came back, CPU ms.
- Pass profile (Ctrl+Shift+B), night items: far ones (457 -> 0), hidden give way (505), lighting nothing seen (713),
  list of 128 / 32 (164).

## 2.2.0-dev.428 (2026-12-02) - lamp debug rows in their own sub-heading; LampGraph: lamp count graph
- STREET LAMPS: the debug rows (504 LampDebug, 712, 624 LampKnockDebug, 593 LampPenTiles, 446/447 DbgSkipPS/VS) moved
  to a "debug" sub-heading (H_DEBUG) at the section's end.
- LampGraph (712, def 0): lampgraph.inc, bottom right, a GDI graph copied over the back buffer (as CompileStatusDraw):
  lamps by dot state, a sample every 4 frames, 170 kept: white all with a dot, green list, yellow cut, red far, blue
  hidden; the numbers now on top, the scale (rounded up to 10) top right. LampsUpload makes the states when it is on
  (dbg = LampDebug || LampGraph) and counts them before the Shift+U block (g_lgNow, g_lgFrame).

## 2.2.0-dev.427 (2026-12-02) - road lamps with a zone channel get the cheap far light outside their zones
- dev.426's log (Shift+U at ~200 m): 20 street_lamps on the deck over the tunnel (471-522), channel 1, tied, fade 1,
  not knocked: "cheap light: zone channel". The far pass left every channel lamp out (dev.51: "tunnels, left to the
  near pass"), so past the near reach they had no light at all and no dot (park lamps, channel 0, turned red).
- Now a channel lamp is left out of the far pass only when it stands inside a zone acting on it (channel 0 or its own).
  (The far shader has no zones: such a lamp's cheap light is not cut at a tunnel's mouth.)

## 2.2.0-dev.426 (2026-12-02) - Shift+U logs why cut lamps (yellow dots) got no cheap light
- The user: a road lamp green -> yellow (cut) has no light on the ground at all (park lamps go yellow -> red, lit).
  g_lampFarWhy per lamp from the far pass (zone channel, group off, beyond reach, under 30 m, out of view, knocked,
  nothing to light, hidden); at Shift+U "lamp map: cut (yellow) / no dot lamp ..." lines (60 at most: the far pass's reason, group, tied, fade,
  game lamp gone, orphan) and the counts; "no dot" = road lamps going green -> yellow -> gone (the user), not red.
- The light under the road deck (tunnel at 2242 12 2321): the parked under-bridge leak (TODO "Fixes to come back to"):
  the deck is not a sun caster, so not in the lamp faces; LampHiddenYield only decides when the lamp above is listed.
  dev.425's LampMapWait did not touch it.

## 2.2.0-dev.425 (2026-12-02) - LampMapWait: a lamp's light held back till its shadow map is drawn
- The user: a street lamp over a road deck lit the tunnel under it for a moment. LampMapVis gave a face with no map yet
  full light (st 0 -> 1), and LsSlotOf gave a lamp with a slot but no face drawn "no map" (-1): all of its light,
  through decks and walls, for the frames its 6 faces took (lampshadow.inc said so since dev.52: "its light leaks").
- LampMapWait (711, STREET LAMPS / shadows after LampShadowMaps, def 1) -> LampMisc5.y: such a face gives 0; LsSlotOf
  gives the slot alone (every face dark) when none is drawn. 0 = as before.

## 2.2.0-dev.424 (2026-12-02) - Ctrl+, Ctrl+.: baked light for every object of the selected one's model
- worldedit.inc WeKind: a draw's kind = index count + vertex size + its PS's name (WeSigOf, per draw in WeBefore when
  kinds exist or the editor is open). The selected object's draws' kinds noted (up to 16); Ctrl+, Ctrl+. step their
  baked light -/+25 %; WeBakedK: a piece's / the object's own dim first, else its kind's. Saved as "kind <sig> baked k
  indices n vertex n ps name" lines in NewLook_world.txt. No undo for kinds (Ctrl+. back). Copies on with kinds alone.
- A piece (MMB) cannot be told apart by kind: the whole model's draws.

## 2.2.0-dev.423 (2026-12-02) - WeKeepFx really keeps the effects; in the top group by Quality
- dev.422 did nothing: WeToggle itself turned the mod off (g_userOn = false, back on close). With WeKeepFx 1 it no
  longer touches g_userOn (a static notes whether it did, so closing puts back only what it changed).
- The row moved from STREET LAMPS to the menu's first group (language, Quality), main tab too.

## 2.2.0-dev.422 (2026-12-02) - setting: the effects stay on in the world editor (Ctrl+J)
- WeKeepFx (710, STREET LAMPS under the posts, def 0): FxRefresh's g_enabled no longer off with g_weOn when it is 1.
  0 = as before (the game's own picture while editing).

## 2.2.0-dev.421 (2026-12-02) - an object's own baked light on props lit by InstanceAdditiveAndAO (fans, doors, lamp fittings)
- The props the user tried (Ctrl+J dump we_c9d605f4f0b90ea4_3) have no AdditiveIntensities: o3 = albedo x
  gObjectCB.InstanceAdditiveAndAO.xyz (cb1). skyrefl.inc AiNote also notes that variable (AiSh.inst); AiBefore scales
  its .xyz (.w the AO kept) by the object's own factor only (Ctrl+J , .), never by the global BakedLight.
- RoadKeep-style check (the lightMapIntensity shaders) leaves inst out.

## 2.2.0-dev.420 (2026-12-02) - dev.419's immutable read-back no longer waits (dev.419 hung the game in Shift+U)
- skyrefl.inc AiReadImm (a blocking staging Map inside a draw) gone; worldedit.inc WeCbImm: the buffer joins the
  constant-buffer copies and the read-back at Present (dev.53's), WeCbNow gives 1 a few frames later.

## 2.2.0-dev.419 (2026-12-02) - an object's own baked light (Ctrl+J , .) works on props with immutable materials
- skyrefl.inc AiBefore: a material constant buffer made IMMUTABLE (fans, doors, the subway's lamp fittings) has no CPU copy
  (WeCbNow != 1): the swap of AdditiveIntensities was skipped, "baked 0" did nothing on them. Now, for an object with its
  own factor, the buffer gets a copy of ours (WeCbImm), filled by the existing read-back at Present (never waiting),
  then swapped as usual. (A first try read it back at once in the draw: the game hung in Shift+U: gone.)
- AiBefore also ran only with g_enabled, which Ctrl+J turns off: an object's own factor was never seen while editing.
  Now with Ctrl+J open only the object's own factor is applied (the global BakedLight not).
- Lamp fittings: the metal pieces (MMB) to baked 0, the glass piece kept.

## 2.2.0-dev.418 (2026-12-02) - glow cut works in Ctrl+J, keys Shift+, Shift+.; the lamp gizmo over the glare
- dev.417's glow cut was never seen: it ran only with the effects on, and Ctrl+J turns them off (g_userOn too). Now
  it runs while Ctrl+J is open or the mod is on. Keys: Shift+, (less glow: the cut + 0.1) and Shift+. (more); ; ' freed
  (' is DroneCam's free camera). Plain , . stay the baked light.
- The lamp editor's gizmo, dots and pointer: PS_Editor drawn a second time (PS_EditorOv, the same code: EditorMain(i, ov))
  into a target of our own (RGBA8, the scene's size: hit = its colour, alpha 1), laid over the back buffer in
  DrawOverlay before the menu: above the game's bloom and our lamps' glow / lens (the user's shot: a lamp's glare hid
  the gizmo). The HDR pass draws it as before (the scene dimmed 0.7 outside it).
- Files: NewLook.hlsl (EditorMain, PS_EditorOv), shlist.inc (113), newlook.cpp (g_edOv, AirPass, DrawOverlay, NL_VERSION),
  worldedit.inc (keys, WeGlowBefore). NewLookCC rebuilt (shader list).

## 2.2.0-dev.417 (2026-12-02) - world editor: an object's glow cut (; ') - the glass glows, the metal not
- dev.415's dump of the subway lamp fitting (object 7185865a5c4b21ce, 7 PSs): its additive (emissive) target =
  albedo x IlluminanceTexture.y x AdditiveIntensities.x x LightmapColour (no lightmap): the whole fitting glows by its
  glow mask, which covers the metal too (less than the glass). , . (baked light) scales AdditiveIntensities.x: the glass too.
- New: Ctrl+J, ; / ' on the selected object or piece (MMB): its glow cut 0..0.9 (step 0.1; ; = less glow). Its draws bind
  a copy of their IlluminanceTexture remapped saturate((m - cut) / (1 - cut)): weak glow (the metal) goes, the strong
  (the glass) stays. The copy: read back once, BC1/BC3/RGBA8 decoded on the CPU, mips by 2x2 means, R8G8B8A8; at most
  64 (mask, cut) pairs. The log: "world editor: glow cut": the mask's .y in 5 bands (to see whether glass and metal differ).
- Saved in NewLook_world.txt as " glowcut 0.5".
- Files: worldedit.inc (WeEdit.glow, WeGlowSrv, WeGlowBefore/After, keys), newlook.cpp (hooks, NL_VERSION).

## 2.2.0-dev.416 (2026-12-02) - lamps by sample: the lamp turns with its fitting; Shift+P reloads samples
- The user (subway box fittings, a rectangular lamp aiming down): the copies' rectangles did not turn with the fittings.
  A lamp's turn has no roll (LampAimAxes: its width axis level), and a copy's turn came from its aim alone, which for a
  lamp aiming straight down says nothing about the turn. Now a sample lamp keeps its width axis in the fitting's units
  too ("U k x y z" lines in NewLook_lamp_samples.txt; new samples and "update from lamp" write it); a copy's turn is
  taken from it (LpAim: yaw from the width axis while it is not steep, pitch from the aim along that yaw).
- Copies follow their fitting while the window is open (as template lamps do): a copy within 15 cm of its place is put
  on it, with the aim and turn (samples with a width axis); not the selected lamp(s). Untie a copy to keep it as it is.
- Shift+P reloads NewLook_lamp_samples.txt too (the user deleted X lines by hand; the left-out places stayed in memory).
- Samples made before: select the original lamp, "update from lamp" once (Enter, its fitting in view) to record the axis.
- Files: lampplace.inc (LpAim, LpPlace, LpSave/LpLoad U, LpMakeFinish), newlook.cpp (Shift+P, NL_VERSION).

## 2.2.0-dev.415 (2026-12-02) - world editor: the selected object's pixel shaders logged (research)
- The user: a subway lamp fitting's metal glows with the glass; Ctrl+J , . (its baked light) does nothing on it, and the
  Shift+U capture has the whole fitting in the additive G-buffer target. To see how it is lit: while Ctrl+J is open, the
  selected object's every pixel shader is logged once ("world editor: object ... drawn with ps": its name, the textures
  bound, whether it has the baked-light constant we scale) and disassembled to NewLook_textures\picked\we_<key>_<n>.txt.
- Files: worldedit.inc (WeDumpPs), newlook.cpp (NL_VERSION).

## 2.2.0-dev.414 (2026-12-02) - lamps by sample: "update from lamp" row, sample names
- New row "update from lamp" (after "new sample"): select a sample's lamp (original or a copy), move / aim / set it up, Enter
  while its fitting is in view. For 45 frames the drawn places are scanned; the nearest one within 3 m gives the lamp's
  place and aim in the piece's units. They become the sample lamp's (the old place kept, up to 4: "O" lines in
  NewLook_lamp_samples.txt), settings go onto every copy at once; copies at an old place move to the new one as their
  fitting is drawn (window open; works with auto placing off too). A copy within 1 m of its place (moved by hand) is left.
- Enter on the "sample" row: type its name (as groups: letters, digits, Space/- = _, Enter done, Esc keeps).
- Files: lampplace.inc, newlook.cpp (SmpNameStart, NameEditTick g_nameSmp).

## 2.2.0-dev.413 (2026-12-02) - lamp editor: "outside cone, %" (a spot's light outside its cone)
- The user: two lamps in one place (a cone down + an all-round one) cost double: light per pixel, 2 of the 64 shadow map
  slots, 2 of the 4 soft-shadow places. Now one spot keeps a share of its light outside the cone.
- MapLamp.spill (0..100 %, 5 % steps; lamp map token " O<n>"; group GS_SPILL = 128, presets' 22nd field lSpill;
  Ctrl+C / V; templates "$" per lamp before the name; samples' L line 28th field). Editor row 19 "outside cone, %"
  ("вне конуса, %") in SHAPE under the cone; K/L 5 %; a group's lamp: the group's (Ctrl: this lamp).
- Shaders: LC.w = the zone mask + spill x 0.5 (LampSpill = frac(LC.w) x 2); LampWindow f *= lerp(sp, 1, c^2) (LampShade
  incl. PS_LampsA/B, LampOne / PS_LampFull); LampTileCone skips such spots; the air glow's cone = lerp(sp, 1, cone);
  far lamps F[11] = cos + 2 x round(spill / 5). 0 = exactly as before.
- Not done: the far glow dots (FarCones' "dimmer from behind") ignore it; spots with spill > 0 are not baked (exported
  with on 0, always live): NewLookBake.exe knows only the cone (TODO).

## 2.2.0-dev.412 (2026-12-02) - window mode (NewLook.ini [NewLook] WindowMode=1)
- The user: the game in a window. NFS13Fix / FpsUnlock (which had Borderless) are off. HkCreateDeviceSC /
  HkCreateSwapChain make the game's swap chain Windowed, SetFullscreenState(TRUE) (slot 10) is swallowed, the game's
  window gets WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX sized to the game's resolution plus its frame,
  centred on the work area (the top kept on screen); put back once a second if the game takes the frame off.
  Read once at start ("window mode:" log lines). 0 / no key = as before.

## 2.2.0-dev.411 (2026-12-02) - lamps by sample: a piece's vertices counted by place (dev.409: 1 a piece)
- The user: "the piece there has 1 vertices". WeMeshBuild's kept vertices were told apart by the union-find root
  after the triangles had joined the piece: one root a piece. Now by the same-place root taken before (pr[]).

## 2.2.0-dev.410 (2026-12-02) - lamps by sample: the piece at the cross = the smallest box holding the aim point
- The user: "too small or too big" on a ceiling lamp panel. The nearest box was taken: a big piece's box (the ceiling)
  holds the aim point too. Now the smallest piece whose box (+5 cm) holds it, else the nearest; anchors from 3 vertices;
  the log says the object, the aim in its units, the piece and the pieces round it ("lamp samples:" lines).

## 2.2.0-dev.409 (2026-12-02) - lamps by sample (Ctrl+M in the lamp editor, lampplace.inc + lpmath.inc)
- The user: hundreds of subway fittings set by hand; they are pieces of one big model (Ctrl+J: one object, MMB a piece),
  turned every way. A sample = the selected lamps + the piece under the cross (the nearest piece box to the aim point,
  the anchor = the piece with the most vertices among it and the pieces touching it, boxes within 5 cm, not over 2x its
  size) + up to 8 touching pieces (triangles, vertices, centre). Its look: the draw's first texture size / format and
  vertex stride.
- Window open: every keyed draw with a sample's look (each object every 20th frame) has its mesh read with the pieces'
  vertices kept (WeMesh gv/gc/gvo/gnt, first used first; g_bsKeepGeo, freed on close). A piece with the same counts
  whose vertices fit after a turn (Horn quaternion, LpFit, RMS < max(1 cm, 1 %)) and the touching pieces in place = a
  match (LpHit, per mesh, again when the samples change). Within the radius (80, 20..300) its lamps go there: left out
  places (Shift+J on a sample lamp, LpExclude) skipped, a sample lamp within 15 cm = done, a hand lamp within 1 m =
  fitted (or left: row 3), else a new lamp. Lamps keep " M<s>:<k>" in the map file.
- Rows: auto, sample, radius, hand lamp near, new sample (Enter), take the lamp's settings onto its copies (aim kept),
  untie, remove in radius (Enter x2, auto off), delete sample (Enter x2). Sample lamps: magenta ring (bit 17).
- Samples: NewLook_lamp_samples.txt. Math checked offline (2000 random turns exact; a shuffled order rejected).
- Not yet: outline of the matched pieces, pieces whose vertex order differs (log: "pieces tried / not fitting").

## 2.2.0-dev.408 (2026-12-02) - lamp editor: arrows along a turned cone lamp; middle button 2 cm off the surface
- The user: a lamp turned with its rings kept the world's x/y/z arrows. Now any lamp with an aim (a cone too, not only a
  width / height, dev.151) has them along its own axes: red = its side (from the turn), green = its back (-aim),
  blue = the third (EditorUpdate's axes and PS_Editor's `own`). A point lamp (no cone, no shape) keeps the world's.
- The middle button's new lamp: 2 cm toward the camera from the surface in the cross (was 30 cm: put far off the object
  looked at, the user). Start of the template rework (PLAN_lamp_templates2.md).

## 2.2.0-dev.407 (2026-12-01) - WetDarken (709, 0 by default): the wet darkening off; WetDebug a list
- The user (dev.406): no change (the haze fade by our air's transmittance did nothing: the haze there is the game's
  fog, not ours); everything right with WetDebug 2 (the wet darkening off): keep it so.
- WetDarken (709, WET ROADS, P51.w): scales SsrApplyAt's darkening (0.35 wet, 0.1 puddle); 0 by default: the wet look
  from the reflections and the raised gloss alone. (dev.405's lone-pixel cut and dev.406's fade stay under it.)
- WetDebug (708): a list 0..12 (none, then one part each: 1 GlossFix .. 2048 haze fade) instead of 0..4095;
  WET_DBG turns it into the bit for the shader (P51.z) and C++.
- Untested in game.

## 2.2.0-dev.406 (2026-11-30) - the wet darkening fades into the haze (a wet road stood out dark through it)
- The user (dev.405): no dots on the trees now; but a wet road looks drawn over the haze: the whole road darker,
  standing out; gone with WetDebug 2 (darkening off) and 256; view 52 with 2: pink -> blue (the darkening).
- Cause: the darkening k multiplies the finished pixel, the game's own fog in it too (we don't model it).
- PS_SSRAir (WetDbgEnd, merged only): k = lerp(1, k, a^2), a = our air's transmittance at the pixel: near full, deep
  in the haze none. WetDebug 2048: as before. AirMerge 0 (PS_SSRApply): unchanged.
- Note: WetDebug 512 (wetness 0, the full path) shows the dry gloss reflections everywhere: a debug artefact.
- Untested in game.

## 2.2.0-dev.405 (2026-11-30) - the wet darkening only where the wetness holds together (the foliage's dots)
- Found with dev.404's WetDebug: the dots go with every value holding bit 2 (the wet darkening, o.k) and with no other
  part; view 51: no bad numbers; view 52: pink speckles (darkening + wet) over the trees: lone leaf pixels facing up
  pass every wetness test and were darkened 35 %.
- SsrApplyAt: the darkening x (the least of PS_SSR's shared wetness of the 4 neighbours / this pixel's): a road keeps
  it, a lone wet leaf pixel loses it (needs the share at 100 %: P39.w & 64 and P39.x). k never below 0.5.
- WetDebug 1024: the cut off (compare). View 51 yellow: k or c out of range; view 53 blue: the cut.
- Untested in game.

## 2.2.0-dev.404 (2026-11-30) - WetDebug: the wet road's parts off one by one + views 51-53
- The user: the dark dots in the foliage through the haze still there after dev.400-403; they go with the wet ground
  off, not with the reflections; asked for all the debugging at once.
- New hypothesis: a bad number (NaN / Inf) in SsrApplyAt's full path (taken only where wetness is possible: with the
  wet ground 0 SsrNone sends those pixels out early): in PS_SSRAir o.c = air + c a: NaN = a black pixel over the haze.
- WetDebug (708, WET ROADS, P51.z), bits added up: 1 GlossFix (C++ WetGlossPass), 2 wet darkening (o.k), 4 wet
  reflection (o.c x (1 - wetVis)), 8 streaks, 16 PS_SSR's shared wetness, 32 rain map (RainMapWanted), 64 ground map
  (GroundOn), 128 bad numbers out (SsrApplyAt's c / k, the air's), 256 SsrApplyAt off, 512 wetness 0 in SsrApplyAt
  (the full path still runs).
- Views (reflections group): 51 red = bad number in the reflections' output, green = in the air's, blue dim = the full
  wet path ran; 52 red = wet darkening x3, green = reflection added x4, blue = wetVis; 53 red = foliage cut (dev.401),
  green = up-facing cut (dev.402), blue = shared from PS_SSR. Magenta in 52/53: a bad number. WetDbgEnd in
  PS_SSRAir / PS_SSRApply; PS_Air: 51 and 128 too. The bad-number test by the exponent bits (asuint), not isnan.
- shstat: PS_SSRAir 6197, PS_SSRApply 5455, PS_Air 761. Shift+U replays only the sun pass: these views by screenshot.
  Untested in game.

## 2.2.0-dev.403 (2026-11-30) - no wetness on leaves anywhere (GlossFix, PS_SSR, the debug view)
- The user (dev.402): the dots stay; they go with the wet roads off, not with the reflections. Shift+U (21, dev.402):
  the wetness still speckled over the trees: leaves' normal maps face up and so does their depth's normal now and
  then; dev.401 / 402 tested only SsrApplyAt.
- A pixel whose distance bends from its 4 neighbours' by over 8 % of it (full at 25 %) gets no wetness: GlossFix (the
  game's gloss raised before its light: tGDepth, each neighbour's ray from the dome's interpolant), PS_SSR's Wetness
  (WetBendK: RelAtPx; also the share SsrApplyAt reads) and the rain debug view (27).
- shstat: PS_SSR 3941, PS_WetGlossMul 2736. Untested in game.

## 2.2.0-dev.402 (2026-11-30) - wet only where the pixel itself faces up (dots and dashes in the haze)
- The user (dev.401): the dots stay; asked if the reflections are drawn over the haze. No: with AirMerge the air goes
  over the reflections in one pass (dest k a + c a + air).
- Likely cause: SsrApplyAt takes the wetness shared from PS_SSR (P39.w & 64: half as wide), read by this pixel's
  place: a wet floor's texel spilt onto the leaves, railings and ledges beside it: the 35 % wet darkening and a
  reflection as dots and 2-pixel dashes. Now after the wetness (shared or not): x saturate((min(WetUp, n.y + 0.25) -
  0.65) x 5): the depth's normal and the G-buffer's must both face up (far off the depth's is noise); tyres as before.
- Untested in game.

## 2.2.0-dev.401 (2026-11-30) - reflections: no wet dots on the trees' leaves
- The user found the dark dots in foliage / along railings were the reflections (gone with them off); Shift+U: the
  wetness view speckled over the trees: leaf pixels facing up count as wet floors (a reflection and the 35 % wet
  darkening on single leaves).
- SsrApplyAt: the rims' depth test (neighbours' distances) now always runs (its edge still by P25.w); a pixel whose
  distance bends from its neighbours' by over 8 % of it (full at 25 %: a leaf; a floor, even a far road, a few %)
  gets no reflection and no wet darkening (paint, the river left alone). dev.400's shafts blend stays.
- shstat: PS_SSRApply 5369 slots, PS_SSRAir 6092. Untested in game.

## 2.2.0-dev.400 (2026-11-30) - shafts: no dark dots in foliage and on railings
- The user (dev.399): shafts fine, dark dots stay in the trees and along railings / cars in the haze.
- Cause: a leaf's short ray lies in the buildings' shade (dark haze since ShaftsContrast), the wall's long one behind
  it goes through lit air: right, but sparse leaves make it a crawl of dark dots.
- ShaftFetch: where the 4 half-size texels' distances spread (far / near > 1.15, full at 1.65) their plain bilinear
  value (sky texels left out) is mixed in, up to 70 %. No cost to speak of (PS_Air 745 slots). Untested in game.

## 2.2.0-dev.399 (2026-11-30) - shafts: no dark rim on foliage; seen at a light haze too (ShaftsAir)
- The user (dev.398): shafts there, but only in thick haze; a dark pixel rim / speckle through the haze round trees.
- Rim: AirAt took the half-size shafts by HalfFetch: on foliage the tree's texel (a short ray, often in the camera's
  shade) gave the wall between the leaves its value. ShaftFetch: only texels within 3 % of the pixel's distance;
  none of the 4: the nearest in distance of the 4 x 4 around.
- ShaftsAir (707, AIR, 0..4, default 1; P51.y): ShaftAir: an air of the shafts' own over the first 600 m (density
  0.0006 x it by the haze's height), lit only by the sun x the shafts (wide HG 0.45 x 0.5 + the glow's HG 0.75 x 0.12
  x SunGlow): AirAt returns insc (1 - hT) a + its light, alpha hT a. Not under a deck, faded with the sun below 2 deg.
- shstat: PS_Air 710 slots, PS_SSRAir 6045. Untested in game.

## 2.2.0-dev.398 (2026-11-30) - SunRays reach the air (t123); shafts stand out in the haze (ShaftsContrast)
- The user (dev.397, sunset behind clouds): no rays; SunRays changed nothing; wants shafts in the air from buildings.
- SunRays: with AirMerge the air is drawn in PS_SSRAir after CarRainBind, which binds the scene (g_hrt[6]) to t80:
  the rays' result was replaced. Now t123 (free in PS_Air / PS_SSRAir; the season binds it later), t80 cleared.
  Behind a cloud the sun's own sky is masked (transmittance), so in that shot only far gaps counted: little anyway.
- ShaftsContrast (706, AIR, 0..1, default 1; P51.x, a new cb row): AirLight's shadowed air keeps lerp(60 %, 15 %) of
  the sky's light (not under a deck), and the lit air gets the sun's light by a wide forward lobe (HG 0.45) x 0.35:
  shafts seen away from the sun too, building shadows dark in the haze. 0 = dev.397.
- Untested in game.

## 2.2.0-dev.397 (2026-11-30) - sun shafts that work (our maps + clouds) and rays through the sky's gaps (SunRays)
- The user (via the hub): "rays from the sun through clouds and so on": the shafts were hardly ever seen.
- Why: MarchShafts read only the game's sun map (t22), and SkipGameShadows (on by default) leaves it empty inside our
  cascades: near the camera everything was "lit", no shafts. The clouds counted only at the camera (the glow's cs).
  PS_Half skips the sky and anything past 3 km: no rays on the sky at all.
- Shafts (19): with our maps bound (SsMaskPass ok) PS_Half marches 16 steps to 600 m (u^2: denser near), each lit by
  our cascades (ShaftVisOurs: one SsCmp in the finest that holds it, past them the game's map) x CloudShadow there,
  weighted by the haze's density at its height; P50.w. PS_ABlur smooths the shafts (y) too (5x5 on one surface,
  then 70 % history held in the 3x3's range); the air pass reads the smoothed target (t25: hrt[9 + cur]).
  AirLight: the camera's cloud factor dropped when the shafts hold the clouds; under a deck the sky light no longer
  dimmed by the shafts (lerp(0.6, 1) -> lerp(lerp(0.6, 1, deck), 1)). halfPs also on for g_shOurs.
- SunRays (705, AIR, 0..3, default 1): PS_Rays at a quarter of the frame (R16F), in AirPass before the reflections'
  apply: 32 taps along the screen towards the sun (Project of the sun's direction; none when it is behind or over
  57 deg away); a tap counts where it sees the sky (scenery in the way: the dark gaps between rays), x our clouds'
  picture's transmittance (SkyCloudNow, sky.inc: the main view's, drawn this frame; t80 here), x exp2(-14 a) + 0.2
  exp2(-3.5 a) by its angle a from the sun. PS_Air / PS_SSRAir (t80, P50.y): + SunLc x warm x rays x 0.3 x strength
  x sun up (smoothstep -2 .. 0.6 deg: the held low sun of dev.394 keeps them to the horizon) x (1 - 0.85 deck) x
  (0.35 + 0.65 haze / 3); over scenery x (1 - exp(-d / 300)). Not at night (g_nightF >= 0.98) or with AIR off.
- shlist 112 (+ PS_Rays): NewLookCC rebuilt and installed. shstat: PS_Rays 114 slots, PS_Half 4001, PS_ABlur 525.
- Untested in game. Cost to measure (aim: shafts ~+0.1, rays ~0.15 ms at 5120x1440).

## 2.2.0-dev.396 (2026-11-30) - grass clumps: no waves on lawns seen at a slant (a few pixels)
- The user: a raised lawn seen from the road, a couple of pixels of it: "grass / no grass" twitching in waves.
- psClump: the screen's lawn-mask cut only where the eye looks down on the ground point steeper than ~9 deg (sin 0.15);
  flatter or from below the lawn is a sliver whose pixel the point lands on flipped with the least move: the map's cut.
- Untested in game. (dev.390 was this session's number; others took 390-395 meanwhile.)

## 2.2.0-dev.395 (2026-11-30) - wet streaks keep the tiles' relief (WetStreakRelief)
- The user (dev.393 shots, rain at night on paving): the streaks look good in places but on the tiles they "kill the
  volume and relief": each pixel's own reflection (a tile's bevel, a joint) was averaged into the streak and the sharp
  detail (tSsrDet) faded under it.
- SsrApplyAt: the streak shorter where the G-buffer normal turns fast (nVr = |ddx n|^2 + |ddy n|^2, x 40: down to 0.35);
  the streak S multiplied by this pixel's reflection against its +-2 px neighbours along it (luminance ratio, 0.25..3);
  tSsrDet kept in full. All by WetStreakRelief.
- Setting 704 WetStreakRelief (1, 0..1), LightCB new row P50 (x; yzw free), WET ROADS & PUDDLES count 33.
- dev.394 was another session's; this one includes it. Built while the game ran: installs on its close. Untested.

## 2.2.0-dev.394 (2026-11-30) - the low sun lights the scene until its disc sets (shafts, long shadows)
- The user (seafront at sunrise / sunset): the sun's disc well above the sea, but no sunlight on anything, no shafts.
  Log at that moment: our sun 2.3 deg up, its light (0.17 0.03 0.00) x its share 0.20: ~0.5 % of noon.
- Two causes in sunshadow.inc (SunColour on): the strength ~ (sin height / sin noon)^SunLowDim (1.35, like the game's
  key light) on top of the shader's own N.L: the low sun was taken twice (2.3 deg: 2 % of noon even on a wall facing
  it); and the light's share smoothstep(0, SunRiseDeg 8, height): 0.2 at 2.3 deg.
- Now: under 15 deg the strength is held at 15 deg's and dimmed only by the air mass, exp(-0.06 (air(h) - air(15)))
  (2.3 deg: 0.43 of it, 0 deg: 0.14); the colour as before (red to orange). The share: new setting key SunEdgeDeg
  (index 136 kept, was SunRiseDeg 8; the old ini value is ignored), default 0.5 deg: the light goes as the disc's
  centre reaches the horizon (our sun's height is 0 at SunsetHour / SunriseHour, the disc on the same direction).
  Light at 2.3 deg about 25x before, at 5 deg ~4x, from 15 deg up unchanged. Shafts, haze glow, the sky's disc and the
  shadows follow (they all take P19 x P18.w).
- No hlsl change. Untested in game.

## 2.2.0-dev.393 (2026-11-30) - wet roads: lights' reflections drawn out into vertical streaks (WetStreaks)
- The user picked QUICKWINS.md #5 (after dev.391's tone map).
- SsrApplyAt (PS_SSRApply / PS_SSRAir): on wet ground (wetVis > 0.05, n.y > 0.7, not paint / the river / debug views)
  the reflection gathered along the screen's vertical: 8 taps below to L, 4 above to 0.4 L (tSsr bilinear), weights
  exp2(-2.5 |t|) with the centre 1; a tap left out on a car (tCarMask) or another surface (its distance off by 2.8 x).
  L = WetStreaks x screen height x 0.15 x smoothstep(0.03, 0.4, 1 - gloss) x sqrt(0.1 / N.V) (to 1) x wetVis: puddles
  (gloss ~0.95) stay mirrors, wet asphalt (WetSharp ~0.6) streaks, longest at a grazing view. The sharp detail
  (tSsrDet) faded under a streak (1 - L / 24 px).
- Setting 703 WetStreaks (0.7, 0..2), LightCB P47.w (the last free part), WET ROADS & PUDDLES (count 32).
- Cost (estimate): 12 bilinear + 12 mask reads on wet pixels only, ~0.1-0.2 ms at 5120x1440 in rain; dry ~0.
- dev.392 was another session's (tunnel lamps); this one includes it. Installed (the game closed). Untested in game.

## 2.2.0-dev.392 (2026-11-30) - a tunnel's lamps no longer light a car on the ground above
- The user (Shift+U at 2070 23 2034): now and then a lamp's light on the car through the ground. The lamps there:
  group 29/30 in a tunnel at y 13-14.6, their maps closed above (the ceiling 0.07-0.9 m over each: all six faces
  checked). Only the pixel's 4 strongest lamps get the soft map shadow; the rest got the hard one only when over 3 % of
  the strongest's light: by a street lamp on the grass, every tunnel lamp was under it, unshadowed, and they added up.
- NewLook.hlsl LampShadeX (the rest): a lamp over 1 m below the pixel always gets the hard map shadow; one with no
  map there and that weak gives nothing (not the strongest).

## 2.2.0-dev.391 (2026-11-30) - the tone map keeps bright colours (HueTone); night Purkinje shift; white balance by the sun
- The user picked QUICKWINS.md #2 + #4 (the audit of the same day).
- huetone.inc + PS_HueTone (new shader, shlist kShN 111; NewLookCC rebuilt and copied): right before the game's tone
  mapping draw (a g_tonePS draw whose target is its float source's size: not the HDR downsample) its source is drawn
  into our copy so that after the game's per channel 1 - exp(-c w) the brightest channel is as the game's and the
  others keep their share (sky.inc SkyKeepHue for the whole frame), near white towards white (HueToneWhite); our copy
  bound in the source's slot for that draw only (HtAfter in AfterDraw). Exposure: the 1x1 the draw itself reads (after
  ExpoGrab / AeRun). 0 = the game's exactly. Behind g_enabled and Look. The split view: left half untouched (Hu0.z).
- sky.inc: SkyKeepColour (SK13.x) left to it while it runs (HtRanLately), not twice on the sky.
- PS_Grade: NightPurkinje (Gr7.z = it x g_nightF): dark pixels (display-linear lum 0.004..0.12) towards the rods'
  light (scotopic weights), tinted cool, x 0.75. grade.inc: TodWhiteBalance adds to the temperature / tint by
  g_lampSunEl: warm 0.6 at 2..4 deg fading by 22 (x (1 - 0.7) under a cloud deck, WxCloudNow), cool 0.6 + tint 0.15 in
  the blue hour (0..-5 deg), 0.4 of it at night.
- Settings 699 HueTone (0.6), 700 HueToneWhite (0.35), 701 NightPurkinje (0.5), 702 TodWhiteBalance (0.5); COLOUR
  (look), its count 64.
- Cost (estimate): one full-size read + write before the tone map, ~0.15-0.2 ms at 5120x1440; the grade ~0.
- Built while the game ran: installs on its close (install_on_close2.ps1). Untested in game: check NewLook.log
  "tone map colour: the game's tone draw ... used 1" (else the slots / sizes are not as expected).

## 2.2.0-dev.390 (2026-11-30) - our eye adaptation: histogram metering, a bounded highlight guard, a steady anchor
- The user: some scenes overexposed (a shaded alley with a bright hazy sky: milky far scenery and sky with COLOUR on,
  fine with it off), others too dark.
- autoexpo.inc (AeMode 1): one pass, a weighted histogram of log2 luminance (48 bins of 0.5 EV, -14..+10, the same
  32 x 18 centre-weighted points). Level = the mean of the weighted 30..90 % (was: the mean with every point held within
  1.5 EV of it): deep shade and the sky both out.
- Highlight guard (AeHighlights 426): the 97th percentile at 2^0.5 at most, at any share (dev.58w only acted when > 5 %
  of the points were 2 EV over the mean: the hazy sky in the alley was not, so nothing held it), and it pulls the
  exposure down by 1.5 EV at most (no limit before: a bright sky over dark ground made it far too dark).
- The clear day's level (AeAnchor) learned over 5 min from scenes within 1 EV of it, 30 min otherwise (was 60 s from
  anything by day: a minute of shade became the new normal, then too bright; a minute of open road, too dark).
- Diagnostics: the state's free channels hold p97 and the game's log2 exposure (the menu's "x of the game's" read 0
  there); the log line every ~2 s with p97 and the game's value.
- Also seen: the user's LensStreaks = 3 (max), width 4, threshold 0.6: every sky pixel over 0.6 smeared into a veil;
  part of the milky look. Not changed (theirs); asked to compare with it 0.
- Untested in game.

## 2.2.0-dev.389 (2026-11-30) - grass clumps: no flicker in small beds, less over the kerbs
- The user (dev.388): tops over the kerbs; in small beds part of the grass comes and goes ~4 times a second.
- vsClump: the map's scatter moves on a 4-frame cycle, values at a threshold flipped. Existence looser (map
  fraction 0.1), the share from the map's level max(Lh, 2) (bilinear, 4 x 4 texels), its hash x 0.6; bushes' roomy 0.9.
- psClump: the tested ground point 0.2 x bend to the foot (was 0.5); a surface seen nearer but 0.1 under .. 0.5 m over
  the point (a kerb) tested by its mask too (was the map); the "hangs in the air" cut only when seen past it.
- Untested in game.

## 2.2.0-dev.388 (2026-11-30) - grass clumps: no cards hanging in the air over a raised lawn's wall
- The user (dev.387 shot, looking down at a raised lawn by the paving): cards still over the paving below.
- psClump: the ground point's seen surface past it and lower by > 0.2 m (dh from the depth along the eye's ray): the
  point hangs in the air -> no lawn (cut). Farther, not lower: the mask as before; nearer: hidden, the map.
- Untested in game.

## 2.2.0-dev.387 (2026-11-30) - grass clumps: the lawn's edge cut by the screen's mask, no twitch
- The user (dev.386 shots): the cut at the paving in steps (the map's ~0.4 m texels), still over it, a little twitch.
- psClump: a pixel tested at its ground point (under it; a card's top half way to its foot): the screen's lawn mask
  (maskB, t4) where that point is seen (feet depth t5, +-0.25 m + 1 %), else the map; cut under 0.5. PS t0/t4/t5 bound
  for the clump draws, cleared after each.
- vsClump: existence looser (map fraction 0.25 / 0.6: the pixel cut does the edge); no size from the share (it moved
  with the map: the twitch).
- Untested in game.

## 2.2.0-dev.386 (2026-11-30) - grass clumps: steady places, bushes on a world grid, cut at the lawn's edge
- The user (dev.385 shots): clumps flicker at the lawn's edges, hang over paving, bushes too bright, everything comes
  and goes with the distance; "a constant grid of places".
- vsClump: where a clump stands from the lawn's map only (L <= 1, share from tD): the blades' screen foot test is gone
  (it changed frame to frame at the edges). One hash for every ring (lk 8): GrassClumps 2 ring l a cell of sC x 2^l
  whose clump is the first ring's at the cell's corner (a subset of the nearer ring's), inner and outer handover the
  same key (lk + 41): a clump passes to the next ring unchanged. Cards wider by the distance (LB.x = 0.5 R0, x1..6).
- Bushes: a layer of their own (LB.z 1): a 3 m world grid to min(R, 120 m), GrassBushes of its cells where the lawn
  is wide (level 2 all lawn, share 1); none among the grass rings any more. Their albedo x 0.7, hue to the ground 0.45.
- psClump: pixels over no lawn cut by the lawn's map (t0 level 0, its fraction under 0.45 at the foot .. 0.15 at the
  top). PS t0 / s0 bound for the clump draws (s0 saved and restored).
- Untested in game.

## 2.2.0-dev.385 (2026-11-30) - grass: clumps everywhere (mode 2), the shade side's light
- The user (dev.384 shots): "nice"; wants all the grass as clumps (modes blades / cards / mixed) and the clumps' side
  away from the sun was dark on the sunlit ground.
- GrassClumps (695) 0..2: 0 blades, 1 mixed (as dev.384), 2 every ring clumps: ring l a cell of sC x 1.41^l, the grass
  cards x 1.41^l wide (LB.x), each ring its own hash (lk 8 + l) and the blades' inner handover (LV.x). Bushes stay
  their size (rarer far: a share of the bigger cells).
- New 698 GrassClumpLight (0.5): psClump draws the normal to up by it (LB.y -> o.r.y); 1 = lit as the ground.
- Untested in game.

## 2.2.0-dev.384 (2026-11-30) - grass clumps near the camera (GrassClumps 695-697)
- The user: fewer grass, but real tufts, weeds and small bushes. Plan and asset pipeline: GRASS_PLAN.md.
- Assets: Poly Haven CC0 scans (assets_src/polyhaven, 2K .blend) composed into 5 patches of 0.8 m (grass short / mid /
  tall, weedy, bush), each baked from 3 angles (tools/grass_bake.py, Blender 3.6) -> 3 crossed cards (6 triangles a
  clump; tools/grass_export.py) -> scripts/NewLook_grass/: grass.bin (NLGR v1), grass_c.dds (BC3 albedo + alpha, mips
  keep the alpha coverage), grass_n.dds (BC3 card normal + AO), LICENSES.txt.
- grass.inc: ClEnsure (once, from GrassDraw: the files, an immutable cb of the corners + kinds, its own vsClump /
  psClump compiled from kGrassDrawSrc + kGrassClumpSrc, anisotropic sampler) and the first ring (to GrassNear) drawn
  as clumps instead of blades: a cell of 0.35 m / sqrt(GrassClumpDensity), the blades' lawn map, screen foot test,
  ground colours, wind, car push and tyre trail, once a corner (12 a clump). Type: bushes where the lawn's level 2 is
  all lawn (GrassBushes x 6 % of the cells), weedy in noise patches (to 30 %), else grass short / mid / tall by the
  blades' patch noise. psClump: atlas hue drawn to the ground's (k 0.45 grass, 0.2 others), cards seen edge-on faded
  (|N.V| < ~0.35), G-buffer as psBlade + the mask (o4). Rings 1+ stay blades; winter none (as before).
- Settings: 695 GrassClumps (1; 0 = blades), 696 GrassClumpDensity (1), 697 GrassBushes (0.3); MATERIALS, grass group.
- No files / a failure: logged "grass clumps: ...", the blades as before. tools/grasstest.py compiles the grass HLSL
  (vs/ps_4_0) offline. Untested in game: check NewLook.log "grass clumps: ready" and ProfileOnly 15.

## 2.2.0-dev.383 (2026-11-30) - LampShadowSmall 2: a test without the widest sun cascade
- dev.382's log: the user toggled LampShadowSmall off for ~1 s only; and off = the widest cascade alone, so it could
  not show whether the coarse surface 0.5-1.5 m over the spillway's floor (LsProbe, lamp 7694) comes from there.
- LampShadowSmall (461) 0..2: 2 = the lamp faces take only the nearer cascades' draws (posts, poles; the widest left
  out). LscFlags + 4 for it (the faces drawn again on the change, dev.382). Menu value text for 461.

## 2.2.0-dev.382 (2026-11-30) - lamp maps drawn again when their casters' settings change
- The user: LampShadowSmall off "changed nothing" (the spillway's shadows out of thin air). The faces already made
  stayed (only a moved lamp or a new slot drew them again; the disk's check only for loads). LscTick: LscFlags()
  (LampShadowSmall, LampShadowCutouts) changed: every slot's faces invalid and drawn again, the copies out dropped.
- LsProbe: a face on the disk made with other flags / near / far is reported old, not read.

## 2.2.0-dev.381 (2026-11-30) - lamp editor: what the selected lamp's map has toward the cross (debug)
- The user: lamp shadows "out of thin air" on the spillway (from LampShadowMaps: off = gone); not the gantries
  (LampShadowCutouts changes nothing), not the masts (fitting changes nothing). Offline (lamp 7679's six faces, its
  neighbours' as receivers) no lid over the channel was found: the visible floor's real place is needed.
- lampshadow.inc LsProbe: the selected lamp's slot, the face toward the cross (g_aim), its file from the disk (read
  again every 2 s), the nearest depth in 3 x 3 texels on that ray: "BLOCKED d m from the lamp at x y z" or "open".
  The lamp window shows it (red when blocked); NewLook.log "lamp N map toward the cross: ..." at most once a second
  when it changes, with the lamp's and the cross's points.

## 2.2.0-dev.380 (2026-11-30) - car mask: the car's ground shade left out (the bare rectangle on slopes)

- The user (via the hub, shot + Shift+U capture 04:46): a rectangle of bare road behind / in front of the car on slopes
  and near buildings: no snow, no wetness, no other overlays there. The capture's 12_albedo has it (PS_Season left it
  alone): a flat quad wider than the car, out of the road where it falls away.
- Cause (read, not measured): CarMaskAfterDraw (water.inc) replays every car draw into the car mask t120; the car's ground
  shade (a flat quad drawn with the car) went in too; PS_Season, the wetness, the snow map etc. skip mask pixels.
- water.inc CarMaskAfterDraw: a car draw is left out when its mesh is flat (bounds: thinner than 6 cm, wider than 1.5 m;
  MeshOf read-back, a few frames to know) or it blends by multiplying (Src ZERO / DEST_COLOR / DEST_ALPHA) without
  writing depth. Logs once per pixel shader: "car mask: left out a car draw (ps ...): flat, multiplied, depth written".
- Built while the game ran: installed on its close. Not seen in game yet.

## 2.2.0-dev.379 (2026-11-30) - snow mesh: no running onto the road up close, no flowing after cars

- The user on dev.378 (2 shots, one place near / far): better, still moves; up close the snow "runs onto" the road
  (near: the road all snow; far: road with patches); driving, it "flows after me like a liquid", after the traffic too.
- Causes (read, not measured): close up the asphalt's bright grains read per pixel as not road (a share ~0.7, 30 % of the
  snow left) and close samples now weigh most; cars' roofs / bonnets where the car mask lags read as not-road ground; the
  ruts regrew in 2 minutes (the leaves' kSnRegrow): the snow crept back in behind the car.
- VS_MshScatter: a sample above the level's ground by 15 cm+ is dropped (VS t4: near ground.inc's map, far its own kept;
  snowmesh.inc binds it, saves VS t4); the road from the albedo of 5 taps 3 px apart. PS_MshKeep: at most 4 full samples a
  frame, the mean over up to 512 (was 96). MshDepthK: road as smoothstep(0.3, 0.7). New MshBack: ruts back over 20 min.
- Not seen in game yet.

## 2.2.0-dev.378 (2026-11-30) - snow mesh: no sheets up poles / trees; the map settles, same near or far

- The user on dev.377 (3 shots): better, but it still moves a little, "pulls itself over everything" (tall white
  sheets up flagpoles, tree crowns, a fence; straight-cut mounds on a lawn), and changes as the camera comes near / goes
  away (road patches change shape).
- NewLook.hlsl VS_MshScatter: only ground facing up by 0.85 (was 0.6); not the trees' leaves (t125 depth > 0); each sample
  weighted by how finely the pixel sees the texel (its footprint along the ground / the view's cosine; 0.02..1): a far or
  grazing view barely counts. PS_MshScatter: heights weighted. PS_MshKeep: a weighted running mean (up to 96 full
  samples; was a tenth a frame): the map settles and stops moving. PS_MshKeepF: weights.
- VS_MshMesh: a vertex standing out of its 4 neighbours by > 0.3 m + 0.6 texel (a pole, a fence's top, a crown seen as
  ground) is not drawn (its triangles go; was: stretched sheets); the ground known but the map not: valid with no snow
  (the edge tapers; was: cut straight along triangles).
- Not seen in game yet.

## 2.2.0-dev.377 (2026-11-30) - snow mesh: no flicker / spikes / crawl; out to 200 m

- The user on dev.376 (2 shots): "it flickers, sharp corners, it moves as if noisy"; white blocky squares and spikes on
  the asphalt; "make the distance limit up to 200 m".
- Causes: the road share in the snow map raw per texel (white markings = not road; the mean jumping as other screen
  pixels fell in it, kept at a quarter a frame); whole triangles killed at 1.5 cm (jagged square edges); the drift's
  finest octave faded by the distance to the camera (the heights crawled as it moved).
- NewLook.hlsl: PS_MshKeep a tenth a frame (was 0.25); new PS_MshSmooth (5 x 5; road = max(mean, 0.6 max): markings
  are road); VS_MshMesh reads the smoothed map, the drift octave fixed per level (MshS2.y), fade width MshS2.w, a tile
  inside the ring's hole skipped; roads 0.95 less snow (was 0.85); PS_MshMesh cuts per pixel (interpolated depth < 2 cm,
  outside inner..outer). Scatter writes the world height (3rd target); new PS_MshKeepF (the far level's heights: ground.inc's
  keep rule). SeasonCB + SN10; MshMapAt falls back to the far map (t50).
- snowmesh.inc rewritten as two levels (MshLevel g_msl[2]): near = the ground map's place (0.25 m) to min(R, 56 m); far
  = own 512^2 of 1 m (corner in 16 m steps round the camera, own heights RG32F, made only if blendable) from 56 m to R.
  Far maps kept only when SnowMeshDist > 57. Fade width max(6, R/10). Log: "snow mesh: N + M tiles".
- SnowMeshDist max 60 -> 200 (menu mark 377). shlist 108 -> 110 (NewLookCC rebuilt, copied). season.inc ByteWidth 116 rows,
  PS t50.
- Not seen in game yet. Cost unknown: far ring at 200 m = ~13 x 13 tiles of 32 m (hole skipped in the VS).

## 2.2.0-dev.376 (2026-11-30) - snow, step 2: real snow on the ground (a mesh)

- The user: "yes, make v1" (real drifts as geometry, after the study in dev.375).
- New snowmesh.inc + NewLook.hlsl VS/PS_Msh* (shlist 102 -> 108; NewLookCC rebuilt). In winter, from GrassDraw (like
  the blades, into the game's G-buffer + depth before its sun draw):
  - the snow map (SnowMapDraw): 512^2 of 0.25 m, the ground map's place; every 4th pixel of the ground facing up (not
    a car), before the mesh: x road (PS_Season's albedo test, lawn, paving), y lawn, z weight, w G1 alpha; b: G3;
    ADD sums, then kept (a quarter of the way to what is seen; unseen kept). RGBA16F, 6 targets (12 MB).
  - the mesh (SnowMeshDraw): 8 m tiles (33 x 33 vertices at the texels' centres) within SnowMeshDist; height = the
    ground (ground.inc kept map) + 1 cm + depth; depth = PS_Season's snow amount (amount, roads x SN7.x, lawns, up-facing,
    RainOpen, near trees, drift noise) ^2 x SnowMeshDepth x (0.4..1 drift) x (0.12 in a fresh rut .. 1: SnBack) x
    (1 - 0.85 road), faded over the last 6 m; normal from the neighbours (ground + depth). A triangle with a corner of
    no snow (< 1.5 cm) or not known is discarded (PS). Writes the G-buffer (snow albedo, matte, the ground's G1 alpha and
    G3), the grass mask x = 2 + depth: the blades' depth pass and the picture's clearing run for it too (nRing -1).
  - PS_Season: a mesh pixel (mask x 2, depth equal) takes road / lawn from the snow map (SeasonCB SN9 + t49), S = 1,
    keeps the mesh's normal.
- grass.inc GrassAfterDraw: in winter with the mesh any terrain draw notes the G-buffer (no lawn needed: GrassDraw ran
  only with a lawn in view). ground.inc: the ground map made also for the mesh (wet ground off).
- Settings (WIND & SEASON, after the snowfall): 692 SnowMesh (1), 693 SnowMeshDepth (0.25 m), 694 SnowMeshDist (40 m).
- Not verified in game. Known limits: ground never seen from the camera = no mesh there (holes fill as you look);
  the mesh casts no sun shadow (receives); a 2.5 cm step where the mesh ends; only the player's car makes ruts.

## 2.2.0-dev.375 (2026-11-30) - snow, step 1: the weather snows in winter; no flakes under roofs

- The user (snow study, items 1 + 2): fix the flakes under bridges and the snow under roofs with WET off; the weather
  should snow in winter, not rain.
- newlook.cpp: SnowWinter() (Season 2), WxRainFall() (the weather's rain, 0 in winter), g_wxSnow / WxSnowK(). In winter
  g_wxRain stays the weather's fall (clouds, haze, timing as before) but nothing rains: streaks / splashes (P30, P33.y),
  the lens, the car's drops (carrain.inc: none landing in winter, also with the weather off), the rain sound, lightning.
- weather.inc: in winter the ground wets to 0.6 x the kind's wetMax (slush), puddles do not fill (they drain).
- season.inc: the snowfall SN7.z = WinterSnowfall x WxSnowK (the weather's fall x 2, max 2; 1 with the weather off): no
  flakes in clear weather, more in a downpour / storm kind.
- PS_Leaf: a flake under the rain map's top (- 0.3 m) is discarded (was only darker): no snow under bridges / roofs /
  in tunnels.
- rain.inc RainMapWanted(): the rain map (and RainCeil) also built in winter with the wet ground at 0 (PS_Season's
  RainOpen had no map: snow lay under bridges).
- Not verified in game.

## 2.2.0-dev.374 (2026-11-30) - weather: it keeps a direction (worse / clearing), repeats rarer

- The user: "storm, rain, drizzle, drizzle, rain, now drizzle again": wants some order, repeats allowed but rarer.
- weather.inc WxNextKind: g_wxTrend (+1 worse, -1 clearing; a kind's badness = clouds + 2 x rain): ways on in it
  x (1 + 5 t), back x (1 - 0.9 t), the kind just left x (1 - 0.8 t), staying 0.25 x (1 - 0.6 t) of the rest and never
  twice running; it turns where no way goes on, and by chance 4 % + 25 % x (1 - t). WxMoved keeps the memory at each
  switch (Ctrl+Shift+W too); picking a kind by hand clears it. WeatherTrend (691) = t, default 0.75; 0 = as before
  (but no double stays). The "Weather now" row shows "(getting worse / clearing up)".

## 2.2.0-dev.373 (2026-11-30) - weather: what comes next and when, shown

- The user: storm -> drizzle went fast, then nothing for a long time: show the time left and the next kind. The log
  showed it working: rain 2.7 min, drizzle 4.1 min, then drizzle again (a kind stays a phase more ~1 time in 5) at
  WeatherPhase 2.5 min x the kind's length x 0.6-1.4.
- weather.inc: g_wxNextK, the kind after this one, picked when this one starts (at the switch: taken unless it was
  turned off since); WxNextText: "in 3:12: rain" / "in 3:12: the same one more phase" / in our clock's hours with
  WeatherHours. Shown after the "Weather now" row's value (with "by itself"), in the SOUND window's weather line;
  logged at each switch ("after it: ...").

## 2.2.0-dev.372 (2026-11-30) - weather kinds: the ground (wetness, puddles)

- The user: "add the ground's wetness, the puddles' size and the rest to the weather editor".
- weather.inc: each kind + 13 values (kWxF 26 -> 39; the menu rows 678..690 under "the kinds", WxPi maps a value to its
  row; old NewLook_weather.txt lines keep the defaults for them): the ground damp anyway (wetMin: dew in fog / mist),
  wets up to (wetMax), soak / dry x, the puddles fill up to (pudMax) / fill x, small / big puddle size x, how many big
  ones x, the water in them x, pavements / roofs wet x, the soaked rims x, wet reflections' sharpness x.
- Owned by the weather too: 182 PuddleSize, 178 PuddleBigSize, 177 PuddleBig, 167 WetOther, 306 PuddleRim, 175 WetSharp
  (the kind's x on the values set by hand). g_wxK 16 -> 29 (flowing over WeatherChange).
- Defaults: fog / misty dawn / grey mist damp (0.15-0.3) and slow to dry; drizzle and light rain wet the ground to
  0.75-0.8 with puddles to 0.3-0.35, smaller; downpour / storm / showers fill faster, bigger puddles, wider rims; a
  clear or golden evening dries faster.
- rainsound.inc (the user: dripping still heard in clear weather): the "drops after rain" layer only right after the rain,
  fading over ~3 min from its end (was: as long as the ground stayed wet).

## 2.2.0-dev.371 (2026-11-30) - weather kinds editable, 5 new kinds, next weather now, phases by the game's clock

- The user: "item 3 with every possible setting" (TODO.md 6: the weather's own tab).
- weather.inc: kWxDef (17 kinds, 26 values each) -> g_wxKinds (+ scripts\NewLook_weather.txt: id + values a line,
  loaded at the first WeatherTick, saved a second after a change). The WEATHER section's new sub-heading "the kinds":
  WxEdit (648) picks one, 649..674 its values (comes by itself, clouds, rain, showers' share and cycle, drop size, fall,
  wind, gusts, haze, dawn haze, fog, cirrus, cloud type (<0 by the cloudiness), rain bellies, cloud speed, sun warmth +,
  haze blue, cloud brightness, lightning, how common, how long, its hours from / until / in x / out x: these replace
  WxTod's fixed hours), 675 this kind back to defaults, 676 go to it now, 677 all back. As the lamp groups.
- New kinds (12-16): showers (cumulus; rain on an uneven cycle, darker clouds in it, some lightning), light rain under
  broken cloud, golden evening (17-22 h only), pink dawn haze (4-9 h only), grey mist (night / morning). Linked into
  the walk from clear / misty dawn / fair / cloudy / overcast / fog / drizzle / after the rain (next[] 5 -> 6).
- Rain from the kind's own cloudiness (c0 = min(0.84, its cloud) - 0.14 .. c0): light rain and showers under broken
  cloud; by hand and the rainy kinds as before (0.84).
- Owned by the weather now too: SunWarmth (14), HazeBlue (20), SkyCloudBrightness (94), SkyCloudSpeed (96): the kind's
  x / + on the values set by hand (put back when the weather goes off). g_wxK 8 -> 16 (+ bellies, speed, warmth, haze
  blue, brightness, lightning, type weight / value), all flowing over WeatherChange.
- WeatherNext (646) / Ctrl+Shift+W: the next kind now (one of its ways, never itself). WeatherHours (647): a phase lasts
  that many of our clock's hours (x the kind's), waiting while the clock stops; 0 = real minutes as before.
- lightning.inc: g_wxLnK (the kind's lightning) x the strike rate. WeatherKind (237) max 12 -> 17.

## 2.2.0-dev.370 (2026-11-30) - cars passing by: dropped

- The user (after dev.369): "works crooked, drop it fully". rainsound.inc: PassByTick no longer called (the code kept
  as a record), the menu rows RainLayerPass (644) / RainPassTest (645) out of the WEATHER sound list (35 -> 33); the
  rain_pass_NN clips out of scripts\NewLook_rain (kept in _NFSLight/rain_pass_removed_dev370). The rain's dip under a
  pass (g_pbDuck) stays 0. tools/rain_prep2.py still makes them: delete rain_clips/rain_pass_* after a re-run.

## 2.2.0-dev.369 (2026-11-30) - passing cars 3-5x louder; the rain dips under a near one

- dev.368's log: the pass voices really play (samples run, speakers 0.7), but at 0.2-0.4 (the test at 0.2 = RainSound)
  against the rain's 4 voices a layer at ~0.15-0.2 each: the pass's wet hiss is the rain's own sound, so it drowned.
  The user heard neither the test nor the cars.
- PassByTick gets 5 x RainSound x RainLayerPass (the test: 1.0 at the default 0.2); a car's gain 1.5 / (1 + (miss-4)/6)
  (was 3.0 at x1): ~+10 dB for the cars, +14 dB for the test. The master limiter catches the peaks.
- g_pbDuck: a pass voice within 6-30 m (by its volume) dips every rain layer but the car roof's by up to 40 %.

## 2.2.0-dev.368 (2026-11-30) - passing cars: what the voice really plays; a test button

- The user still hears no passing cars, though the log has 31 passes (3-9 m off) in one run.
- rainsound.inc PassByTick: each pass voice logs twice (at its start and a second in): the volume set (gain x road
  wetness x volumes), the speakers' matrix length, how far off, the samples played, the master volume.
- A voice whose car index is the test (-1) sits 6 m in front; NaN positions fall back to 5 m off.
- RainPassTest (645): plays the next rain_pass clip in front at RainSound x RainLayerPass, any weather; back to 0 at
  once. To tell "the clip / the voice is silent" from "it fires at the wrong moment / masked".

## 2.2.0-dev.367 (2026-11-30) - passing cars louder
- dev.366's "none heard" was my misreading: the dev.365 run's log has 50+ "a car passes" (6-9 m off, 40-210 km/h):
  they fired but drowned (one voice at x0.45 against the rain's layers of 4 voices each). Gain now
  3 / (1 + max(0, miss - 4) / 6) (was 0.9 / (1 + (miss - 3) / 5)): ~x4.

## 2.2.0-dev.366 (2026-11-30) - passing cars: the debug (none heard)
- The user (dev.364): splashes stay put now; no pass-bys heard. The log: the clips loaded, not one pass started.
- rainsound.inc PassByTick: goes over g_carN (not all kCars slots); the nearest traffic car's numbers (distance, speed
  relative, the nearest point in s / at m) and why it gets no sound (dry road, slow, going away, not yet, too far, had
  one lately) in the SOUND window ("traffic: ...") and the log every 10 s ("rain sound: passing cars: ...").
  (dev.365 is another session's lamp-editor build.)

## 2.2.0-dev.365 (2026-11-30) - lamp editor: "breakable" and "always on" as rows (K/L), for the group, in Ctrl+C
- The user: Breakable and Always ON in the new menu's lamp editor as settings, not only key combinations; for the
  group; carried by Ctrl+C / Ctrl+V.
- Lamp props 17 "breakable" and 18 "always on" (kLampPropN 19), shown under "group" (kLampOrder; menuui.inc and the
  old menu.inc). The text lines with them under the rows in the window are gone.
- breakable, K/L: yes <-> no (never out), as Ctrl+B. A group's lamp: the group and all its lamps (new GS_BRK = 64,
  Preset.lBrk, saved after prio / stat in NewLook_lampgroups; a lamp put in the group later takes it); Ctrl+K/L:
  this lamp only; the other selected lamps too (MultiApply). GroupNew does not take it from the lamp (GS_ALL & ~GS_BRK).
- always on, K/L: a group's lamp: the group's on 1 <-> 2 (as Ctrl+E; the selected lamps' groups too, custom ones
  their own); Ctrl+K/L: the lamp's own mark (as Ctrl+Shift+E), the selected ones too.
- Ctrl+C takes both (breakable as shown: an auto "yes" pasted as yes), Ctrl+V puts them.

## 2.2.0-dev.364 (2026-11-30) - more wet tyres, cars passing by; splashes stay on the ground
- The user: the sound better now (tuned by them); new recordings in rain_src/new; the splashes on the ground ride along
  with the camera while driving.
- rain_prep2.py: three more driving videos -> tyres (4 now); "Машины проездают мимо по мокрой дороге" (7 freesound
  luukasr one-shots) -> rain_pass_NN.wav (mono 32 kHz, levelled by the loudest 0.3 s). 29 MB of clips.
- rainsound.inc PassByTick: a traffic car (carlights.inc g_car; not the player's: 4 m round g_playerMat) passing
  within 9 m at 8+ m/s relative gets a pass-by clip started so its loudest point (found at load) meets the nearest
  approach; it follows the car (X3DAudio, as the thunder), gain by the miss distance, pitch by the speed, x the road's
  wetness; up to 6, a car once in 6 s. RainLayerPass (644). The SOUND window counts them; the log too.
- NewLook.hlsl VS_Splash: placed in the world (a random spot in a 16 m tile for half, 50 m for the rest, the tile's
  copy nearest the camera; kept within 0.6-25 m) instead of cam + an offset (which moved with the camera for its
  0.14 s: ~4 m at 100 km/h).

## 2.2.0-dev.363 (2026-11-30) - roof / window rain only from the car; each rain layer's volume
- The user (the SOUND window): what is the background? medium = "Rain on roofs", amb had "Rain against window":
  use them only for the car's sound (camera close), or give a switch to try.
- rain_prep2.py: both -> carroof (5 files now: two car roofs, glass drops, Rain on roofs, Rain against window); amb
  = Raining Ambience only; medium has no files of its own: rainsound.inc plays the heavy ones there. RnStart picks 4
  of a layer's files at random.
- RainRoofAround (635, off): on = the car-roof layer also all round (x0.6) as before. RainLayer* (636-643): each
  layer's own volume 0..3 (light, medium, heavy, town, after, tunnel, tyres, car roof). WEATHER > sound.

## 2.2.0-dev.362 (2026-11-29) - SoundDebug window; the camera-on-car test stricter
- The user: the background rain sounds like the roof one; can't see what plays (RnStatus lived only in the
  MenuDebugInfo=1 window).
- SoundDebug (634, WEATHER > sound): a SOUND window under the menu (menuui.inc UiDebugWindow): thunder status, the
  rain layers playing and their levels, speed, roof, camera on the car, rain / wetness. The log: "rain sound: + layer
  (its files)" / "- layer", "the camera on / off the car (m from its middle, m up)".
- The camera on the car: within 2.2-2.7 m of the car's middle AND under 1.1-1.5 m above it (was any camera within
  ~2.4-3.2 m: the close chase camera may have played the car-roof layer all the time).

## 2.2.0-dev.361 (2026-11-29) - the rain's sound: the user's recordings, eight layers
- The user downloaded and named 14 recordings in _NFSLight/rain_src/new (one name over MAX_PATH: read through \?\).
  tools/rain_prep2.py: kind by name, MONO 16-bit seamless loops <= 30 s (the steadiest window, 2 s crossfade),
  32 kHz (24 for amb / tunnel), levelled to rms 0.125: light 2, medium 1, heavy 2, amb 2, after 1, tunnel 1,
  tyres 1 (the user's video, 16-76 s, 250 Hz highpass: no engine), carroof 3 (two roofs, the glass): 22 MB.
  "Raining on roofs" was in twice (the same file): used once, as medium. Old loops -> rain_clips_old_dev360.
- rainsound.inc: 8 layers, each on 4 mono voices (front L/R, rear L/R) from different points / files. Light, medium,
  heavy crossfade by the rain (+ speed: louder, brighter, heavy); amb under all (muffled under a roof); after: the rain
  gone, the ground wet (g_wxWet: RainSoundTick takes it); tunnel: by the roof probe; tyres: speed x road wetness, pitch
  0.75-1.15, lowpass 4-18 kHz; carroof: the camera within ~2.4 m of the player's car (g_playerMat), the open rain
  halved then. RnStatus lists the layers playing. RainSound help text updated.
- Licences of the user's recordings: unknown / mixed (freesound, BigSoundBank): check before a public release.

## 2.2.0-dev.360 (2026-11-29) - the rain's sound follows speed, wind and roofs
- The user: driving, the rain never changes: plainly laid on top. Steps 1 + 2 agreed; no made-up sound (the user
  finds more recordings: street rain light / medium / downpour, wet tyres at 30-50 and 80-120 km/h, pass-bys; maybe
  rain heard under a bridge, drops on a car's roof, puddle splashes -> _NFSLight/rain_src/new).
- rainsound.inc: the loops steered only: speed (g_camVel, 45 m/s = full): x1.45 louder, the lowpass 9 -> 20 kHz,
  pitch +5 %, the heavy layer + 0.35, the front x1.25 / the rear x0.8; the weather's gust x0.9-1.1; a slow random
  breath per layer +-12 %; voices start anywhere in their loop; a roof: x0.2, lowpass down to ~1.4 kHz.
  RnStatus: a menu status line (levels, speed, roof, breath); "rain sound: under a roof / in the open again" logged.
- rain.inc RainSndProbe (air pass, after RainCeil, every 4th frame, only while the rain sound plays): one pixel reads
  the rain map round the camera (7 x 7 spots 1.5 m apart, near ones weigh more): the share with something 0.3-80 m over
  the camera, the lowest such; a 1x1 R32G32 target copied to 4 staging textures, read back without waiting.
  g_rnCover -1 without the rain map (wetness off): no roof then.

## 2.2.0-dev.359 (2026-11-29) - far thunder: its own highs back
- The user: all fine, but far thunder too much bass, the highs cut. thunder.inc: far ones' lowpass at least
  11 kHz - 300 Hz a km (was 15000 / (1 + 0.5 km) + 1000: 3-4 kHz at 7-8 km), pitch >= 0.99, the sub share by part
  (ThPart.lfe: far 0.2, the cloud's rumble 0.3, the rest 0.45 as before).

## 2.2.0-dev.358 (2026-11-29) - thunder: the user's own recordings, a rare very strong one
- The user (headphones): the Commons clips unfit (a dog barking, rain under them, parts eaten); downloaded and named
  16 recordings in _NFSLight/thunder_src/new, each to be used whole; the old ones not used any more.
- tools/thunder_prep2.py: kind by the user's file name (near 4, mid 5, far 6, rare 1: "very strong, sharp, close: use
  very seldom"), mono (3D), the file's own rate, 25 Hz highpass, the silence before the onset trimmed, 0.5 s fade at
  the end, levelled by the loudest second above 120 Hz. The old clips moved to _NFSLight/thunder_clips_old_dev357.
  Sources/licences of the new ones unknown (the user's choice): check before a public release.
- thunder.inc: kind 3 rare_: a near strike under 1.2 km, 1 in 8, at most once in 2 minutes, pitch 1; the cloud's
  rumble only under near ones (x0.35); pitch 1.03 - 0.01 km, x0.97-1.03 (was 1.1 - 0.035 km). ThunderTestClip max 15.

## 2.2.0-dev.357 (2026-11-29) - four bad thunder clips out; thunder x3.5 louder with a master limiter
- The user's listening test (menu numbers, 0-based): 9 mid_04 only bass, 11 mid_06 cut / no highs, 17 far_02 very bad,
  21 far_06 odd: removed (scripts/NewLook_thunder, thunder_clips, CREDITS; thunder_prep.py DROP keeps them out):
  20 clips (near 6, mid 8, far 6). Past the last number the test wraps to 0 (meant so; ThunderTestClip max now 19).
- "Quiet overall, 3-5 times louder": kThGain 3.5 on every thunder voice (and the test), the level by distance
  1 / (1 + 0.15 (km - 0.4)) (was 0.25), LightningThunder max 3; XAudio2's FXMasteringLimiter (CreateFX from
  xaudio2_9.dll, release 4, loudness 1000) on the master voice so the peaks don't clip ("sound: the master limiter on").

## 2.2.0-dev.356 (2026-11-29) - thunder test: every recording one by one
- The user (dev.355): thunder heard more often, the last two tests none; wants every variant played to check each.
  (Their log: both started at normal levels: #13 mid_09 -20 dB, #14 near_06 -11 dB; near_01's first second is
  -31 dB: its 0.4 s pre-roll before the clap.)
- ThunderTestClip (632, the recording's number, order near_, mid_, far_) and ThunderTestPlay (633, a switch back to
  off at once): plays it as it is (no distance filter, pitch 1, front L/R/C 0.6 + LFE 0.45, at the thunder volume),
  logs "thunder test: N of M: name, length, loudest second dB", steps to the next. In WEATHER > sound; the menu's
  thunder status line shows the played and the next one (also with the weather off).

## 2.2.0-dev.355 (2026-11-29) - thunder clips fixed (the far ones were infrasound); rain only in the world
- The user (dev.354): only one test thunder of many sounded right, the rest "low frequencies far off, like noise"; the
  rain heard on the loading screen already.
- dev.354's log: every part started, levels fine. The clips: the far_ versions of mid ones were ~100 % under 20 Hz
  (thunder_prep.py "smeared" the onset by convolving with a 0.35 s window: a ~3 Hz lowpass) - and a far one is the
  cloud's rumble of every near / mid strike; the mid ones 60-90 % under 150 Hz, levelled by their rumble.
  thunder_prep.py: a 30 Hz zero-phase highpass on load and after the far versions, the loudness measured above 120 Hz
  (rms 0.2, the gain capped so the limiter squashes little), the far versions' onset softened by the gain (not a
  filter), their lowpass 900 Hz (was 600). 24 clips again (far_01..08, the bad far_03 / far_06 now good).
- thunder.inc: the clap's lowpass 15000 / (1 + 0.5 km) + 1000 (was 9000 / (1 + 0.8 km) + 600: 3-5 kHz at 1-3 km), the
  rumble's 4000 / (1 + 0.3 km) + 500 (was 2500 / (1 + 0.5 km) + 300).
- rainsound.inc: silent unless the world was drawn (g_lastFrameSun) in the last 0.5 s; fades in / out.

## 2.2.0-dev.354 (2026-11-29) - thunder debug; the recordings re-levelled
- The user (dev.353): rain sounds; thunder still not always, "cut badly?"; wants a debug to see what happens.
- The recordings: dev.352 levelled each by its peak: the loudness 20 dB apart, some all but silent, and some cut on the
  clap itself. tools/thunder_prep.py now levels by the loudest 1 s (rms -> 0.25, peaks over 0.9 softly limited) and
  starts 0.4 s before the onset; far_03 / far_06 (bad cuts) removed: 22 clips (near 6, mid 10, far 6) in
  scripts/NewLook_thunder.
- thunder.inc debug: each strike numbered (#N); the log tells each part's start (clip, from where in it, its own level
  in the first second, the volume and the speakers' share, the estimated heard level, "<- QUIET" under -40 dB), "left
  out: late", "ended", "dropped" (slots full / lightning or effects off / volume 0 / camera unknown), "none for this
  strike" (why), and the foreground mute's changes. ThStatus: a menu status line (menu.inc / menuui.inc, while
  lightning and weather are on): volume, delay, device, each strike waiting (in s) / playing / silent, the last event.

## 2.2.0-dev.353 (2026-11-29) - thunder: delay setting, no synthesis, no lost thunders; the rain's sound
- The user (dev.352): thunder not always; wants 1 s a km or a setting; the synthesis out entirely; and a rain sound
  (the game has none in rain).
- Not always: the log showed every strike queued; with 6 slots a new strike threw out the oldest made one, and the
  recordings' jobs were made at once: rapid test strikes threw out ones still waiting. Now 12 slots, a waiting one goes
  last. Louder by distance (1 / (1 + 0.25 (km - 0.4)); was 0.9 / (1 + 0.45 ..): mid ones at x0.3-0.5).
- LightningThunderDelay (630, 1 s a km, 0..3; real ~2.9): the clap after km x it, the cloud's rumble after its extra
  distance x it x 0.6 + 0.3-0.8 s.
- The synthesis gone: thunder_synth.h deleted (a copy in the session scratchpad th/), the worker thread too; thunder.inc
  keeps ThPt / ThRand, 2 parts a strike (the clap, the cloud's rumble). No recordings: no thunder (logged).
- The rain's sound: rainsound.inc (RainSound 631, 1, 0..2): stereo loops scripts/NewLook_rain/rain_light_*.wav,
  rain_heavy_*.wav (tools/rain_prep.py from _NFSLight/rain_src: the steadiest 36 s, 2 s equal-power crossfade loop, rms
  levelled, 32 kHz), the light layer smoothstep(R / 0.25) x (1 - 0.45 smoothstep((R - 0.5) / 0.5)), the heavy one
  smoothstep((R - 0.35) / 0.65), R = the weather's rain; each layer a front voice and a rear one (another file of the
  kind, or the same from its middle), stereo devices: the rear one on the front at 0.6; levels glide (1.5 / s); voices
  dropped when silent. Menu: WEATHER, a "sound" sub-heading (631, 629, 630; WEATHER count 21).
- The loops for now from 2 recordings already here (no new downloads): rain_light_01 from Light Rain Distant Thunder
  (CC0, 34-72 s), rain_heavy_01 from Thunderstorm after hot summer day 01 (PD, 73-111 s); rain_prep.py also highpasses
  them (2 poles, 120 Hz: far rumble out). More: put the linked recordings into rain_src and run it again.
- Not done: no muffling under a roof / in a tunnel (the rain map is GPU-only); no game-volume link.

## 2.2.0-dev.352 (2026-11-29) - thunder from real recordings
- The user (dev.351): the thunder too synthetic; asked for free recordings with variations. 11 recordings from
  Wikimedia Commons (PD, CC0, CC BY, CC BY-SA; 4 downloaded by the user into _NFSLight/thunder_src: Commons rate-limited
  curl), cut by tools/thunder_prep.py (events over the floor, the rain between rumbles expanded down to -18 dB, faded,
  peak 0.89; mid ones also as far versions: 3-pole 600 Hz + 0.35 s smear; Light Rain Distant Thunder by hand 22.5-34 s,
  900 Hz): 6 near, 10 mid, 8 far, 24 kHz mono 16-bit, 17 MB, CREDITS.txt (authors, licences, changes). Kept in
  _NFSLight/thunder_clips, installed to scripts/NewLook_thunder (copied by hand: install_on_close2.ps1 does not).
- thunder.inc: loads them at XAudio2's start (log "thunder: N recordings"); a strike picks by its nearest point's
  distance (near < ~1.5 km, mid < ~5, far; borders +-0.4 km random; in-cloud never near), not the last one of its kind;
  pitch 1.1 - 0.035 km (x 0.96-1.04), XAudio2 lowpass 9 kHz / (1 + 0.8 km) + 600 Hz; from the nearest point at d / 343;
  near / mid ones + a far clip from the cloud part (x0.45 / 0.6, pitch 0.88-1, lowpass by its distance, later by 0.6 x
  the extra distance + 0.3-0.8 s). Per-part start, voices made as their parts start. No files: dev.351's synthesis.
- Release: the NewLook_thunder folder with CREDITS.txt must go into the package (CC BY / BY-SA attribution).

## 2.2.0-dev.351 (2026-11-29) - thunder: made from the strike's channel, placed in 3D
- The user: the sky lights up now, all good; wants thunder from the strike's place, surround.
- No thunder in the game's files to borrow (no weather in MW 2012): synthesised. thunder_synth.h (no game code; a
  standalone test in the session scratchpad th/thtest.cpp writes WAVs): every ~4 m of the channel an N-wave 3-20 ms
  (longer x (1 + d / 2.5 km)), strongest at right angles to the channel, arriving at d / 343 m/s, again for each return
  stroke; + a low growl after the pulses' loudness, the air's 2-pole lowpass by distance, the ground's reflection, 2
  echoes, a comb/allpass reverb tail; level by the nearest point (0.9 at 0.4 km .. ~0.15 at 10 km) x the strike's
  strength; tanh soft clip; 24 kHz 16-bit, 3 mono parts (the channel's thirds along its longest extent), each placed.
- The channel for the sound: the bolt (its cloud part at full strength) + 2-3 never-drawn strands 2-6 km through the
  cloud from the top (in-cloud strikes: 3 from a point at the cloud base): the long rumble.
- thunder.inc: XAudio2 2.9 + X3DAudio from xaudio2_9.dll (GetProcAddress, nothing linked), mastering voice on the
  default device (its channels: stereo .. 7.1), 3 source voices a strike, X3DAudio matrix in the camera's frame each
  frame (turns with the view), LFE 0.45; the synthesis on a worker thread (~0.1-1 s), the start at the sound's arrival
  (late: the start skipped); up to 6 strikes; silent while the game is not the foreground window.
- LightningThunder (629, 1, 0..2; 0 off) under "lightning". Log: "thunder: XAudio2 2.9 on ..", "thunder: made in ..".
- Not checked in the game; untuned by ear. Backups *.dev350T.bak.

## 2.2.0-dev.350 (2026-11-29) - lightning: the sky lit at last (the deck's fog over the dome)
- The user (dev.349): the haze lights up, the sky still not. Cause: the game's sky dome has depth: it comes to PS_Sun's
  far-scenery branch (> 3 km), and under a thick deck (a storm) FarDeckFog (517) lays the deck's grey fog over it
  (f = FarDeckFog x SunDeck, 0.6): that hid sky.inc's SK18 glow; dev.349's add in AirAt was for no-depth sky only.
  Now that fog takes the flash: S += FlashAirSky(view) x f (FlashAirSky moved before PS_Sun). Far mountains too.

## 2.2.0-dev.349 (2026-11-29) - lightning: the sky lit in the air pass; softer flash shadows
- The user (dev.348): shadows there but very coarse; the sky still not lit; strikes all different (good).
- The sky: sky.inc's glow (SK18) and the haze's (AirLight) did not show in the game (cause not found: something after
  the sky draw covers it, or that sky is not sky.inc's main). Now AirAt adds FlashAirSky (P47.z, P49.yzw) to the sky's
  pixels (no depth or > 60 km) itself: the air pass comes after the sky. If it now glows twice as bright, sky.inc's
  term is live too and one of them goes.
- FlashShadow: the rain map filtered (sLin), the penumbra 1.5 + 0.2 x distance (was 0.6 + 0.08); the part from one spot
  0.65 x dl (was 0.8: shadows too black).

## 2.2.0-dev.348 (2026-11-29) - lightning v3: the sky lit through the haze, flash shadows, two kinds of strike
- The user (dev.347): the bolts are great, but a strike just washes the whole world white, every time the same, and the
  sky is not lit. Cause of the sky: the storm's haze (AirLight in PS_Air / PS_Sun's far branch) covers the dome and the
  far scenery, and it had no flash: sky.inc's glow was under it. Now AirLight adds the flash (P47.z) to the air's light,
  most towards the strike (0.3 + 0.7 side^3 + 1.2 dl side^16): the rain haze and the dome light up.
- Shadows: PS_Sun FlashShadow marches the rain map's heights towards the flash (20 taps, ~130 m, soft by distance, as
  PS_CityShadow); FlashLight: the part from one spot (dl = P49.yzw's length) shadowed, the rest from the lit deck above.
- Two kinds (lightning.inc): in the cloud (45 %: no bolt, 3-7 softer pulses over up to 1.2 s, each from another spot of
  the deck ~25 deg round, light mostly from above: dl 0.3, ground x0.4, sky x1.3) and to the ground (the bolt, dl 0.9);
  each strike its own strength x0.45-1.25 (tests 0.75-1.25). The test strike picks a kind too (log: "cloud"/"ground").
- The bolt: its top 150-400 m into the cloud base (SkyCloudBase 496, at least 500 m over the camera; was 900-1500 m over
  the camera, under the clouds), its part in the cloud faded (to 3 %), half the strikes 1-2 crawlers 1.5-4 km along the
  base; kBoMax 256 -> 384 (branches were left out), BoltCB BoP[384].
- sky.inc / FlashSky: the tight spot x dl (in-cloud ones broad). SK18.yzw / P49.yzw = g_lnDir x g_lnDl (newlook.cpp).
- Checks: shstat PS_Sun 99 temps (19730 slots), PS_Air 13, PS_SSRAir 27, PS_Bolt; sky entries compile; NewLookCC 102.

## 2.2.0-dev.347 (2026-11-29) - lightning v2: the bolt, the glow spot, the far scenery; rain drops no longer keep the flash
- The user (dev.346): the flash works, the settings too; but with the rain shown the falling drops get lighter at a
  strike and fade slowly, as if from a brightness that fades smoothly. Cause: the drops (PS_Rain, the car's drops,
  puddles) light from PanoSky, i.e. the sky panorama (PS_SkyPano: lerp 0.35 a frame of the seen sky) and the sky probe
  (faces blended over frames): both took the flash in and let it go over many frames. Now the panorama is not written
  while a flash is on and 0.25 s after (newlook.cpp, g_lnSky / g_lnQuiet), the probe gets SK18.x = 0 (sky.inc), and
  PanoSky adds the flash itself (FlashSky: LightCB P47.z = g_lnSky, P49.yzw), so it comes and goes with the strokes.
- The bolt (LightningBolt 628, 1, 0..3; 0 none): lightning.inc BoMake at the strike: from the cloud base (900-1500 m
  over the camera) at the strike's distance down to 60 m under the camera, midpoint displacement (128 segments, 0.22 x
  a segment sideways), 2-4 branches (32 segments, dimmer, fading); world points in BoltCB b9 (as TrailCB, another pass);
  NewLook.hlsl VS_Bolt / PS_Bolt (shlist + 2, kShN 102): ribbons facing the eye, core 1.2 px, glow 7 px, hidden behind
  the scene (RfSceneDist, 60 m soft), added in the air pass after the trails (the game's bloom after); lit by the
  strokes' envelope, a 0.12 glow between strokes until 0.15 s after the last, x exp(-km / 9) (through the rain).
- The light's way (P49.yzw, SK18.yzw) now points at the bolt's top (at least 7 deg up); sky.inc: + a tight spot round
  it (5 x side^400, ~4 deg) over the 15 deg halo, x our clouds' cover. The far scenery (> 3 km, PS_Sun's early branch)
  gets the flash too (its albedo x 0.5 x the air's transmittance).
- Not done: the game's own exposure (AeMode 0, the user's) still sees the flash; holding it needs a test of when the game
  writes its 1x1 (later, if the user sees the picture dim after a strike).
- Files: lightning.inc, newlook.cpp, NewLook.hlsl, sky.inc, shlist.inc, sections.inc (adv 17), menu.inc, lang_p2.inc.
  PS_Bolt; VS_Bolt vs_4_0 and the sky offline. Installed (game closed); NewLookCC 102 compiled, 0 failed.

## 2.2.0-dev.346 (2026-11-29) - lightning v1 (FX_PLAN.md item 1)
- The user picked lightning first from FX_PLAN.md. New lightning.inc (LightningTick, called by WeatherTick after
  LensTick): strikes by chance with WEATHER on and rain > 0.5 (rate = LightningRate a minute x ((rain-0.5)/0.5)^2 x
  (0.3 + 0.7 x the kind's gust - 1): a full storm all of it, a downpour ~0.3); a strike = 2-5 strokes over 0.2-0.7 s
  (each 0.75 exp(-t/50 ms) + 0.25 exp(-t/150 ms)), 0.4-15 km off (near ones 70 deg up, far ones 10 deg), log
  "lightning: ... strike". LightningTest (627) = one near strike now, any weather, back to 0 at once.
- Scene: LightCB P49 (new last row: x the flash now = env x strength x 0.6 x nearness, yzw towards it); PS_Sun
  FlashLight before carM: albedo x (1 - F0) x wrap (60 % its side, 40 % the upper dome) + a broad GGX-like gleam (power
  <= 300), x FlashOpen (rain map at one point 0.6 m off the surface: none under roofs / bridges / tunnels; 1 without
  the map) x AO. Sky: SkyCB SK18 (new row, buffers 288 -> 304 B, k[76]; x = env x strength x 0.3 x (0.4 + 0.6 near)):
  sky.inc main adds the glow towards the strike + the whole deck by our clouds' cover (1 - clA). The probe gets it as
  its faces redraw. autoexpo.inc: our exposure holds still during a flash and 1.5 s after (g_lnQuiet).
- Settings 625 Lightning (1, 0..3), 626 LightningRate (3, 0..20), 627 LightningTest; WEATHER section, new sub-heading
  H_LIGHTNING "lightning" / «молния» (adv 16), 625 in the section's kill list; experimental mark (kExpParams).
- Not in v1: the bolt, the 3D glow spot in the clouds, the far scenery (> 3 km) and the game's own exposure (AeMode 0).
- Files: lightning.inc (new), newlook.cpp, NewLook.hlsl, sky.inc, cloudcommon.inc, weather.inc, autoexpo.inc,
  sections.inc, menu.inc, lang.inc, lang_p2.inc. Backups *.dev345L.bak. Checks: shstat PS_Sun OK (99 temps), the sky's
  4 entries x 2 compiled ps_4_0 offline, nlmap check clean for 625-627. NewLookCC.exe rebuilt (cloudcommon.inc is in its
  keys) and copied to scripts\. Installed (game closed); NewLookCC 100 compiled, 0 failed.

## 2.2.0-dev.345 (2026-11-29) - the player's car by DroneCam's car (photo mode); knocked posts not found go out slowly
- The user (dev.344, debug view): the car boxes jumped to a police car; a lamp the boxes had put out came back, and the
  post then knocked down for real kept its lamp lit (cyan: post not found). Log 17:08:32.6 "photo mode off", 17:08:33.8
  "player car: found again (by its place in the view)" = the police car, held after by its mesh.
- rain.inc RainFrame: while DroneCam's free camera is on and 5 s after, the player's car is the car group nearest
  DroneCam's own car (DcPhoto carPos + carVel x age; 4 m + 3 m/s of age), its mesh first; the "another car at its
  place in the view" re-pick is off then. photo.inc PhotoRead fills g_dcCarP/V/At (also with PhotoOn off). Log
  "player car: picked by / no longer picked by DroneCam's car".
- GlKnockStep: a tied lamp with its post not found goes out by the game-lamp path again, but only after 120 frames in
  a row in view, near, not drawn (MapLamp.glMiss; dev.340 had it off: driving past, lamps leave the view sooner). Its
  "out" log says "in view 120 frames in a row". KnockDbgFill's white bar shows that count too (2 m at 120).
- Files: rain.inc, photo.inc, trafficviz.inc, newlook.cpp (MapLamp.glMiss, GlKnockStep, NL_VERSION). No hlsl change.
  Installed (game closed). Backups *.dev344p.bak (trafficviz.inc: .dev343r.bak).

## 2.2.0-dev.344 (2026-11-29) - the car's knock shape: shorter at the nose, rounded corners
- The user, with dev.343's debug view: the red box stuck out well ahead of the Porsche's nose (a post there went out);
  round its corners a little, more like a car.
- rain.inc InCarShape (kCarHX 1.05, kCarHZ 2.3, kCarRound 0.5 + margin): a rounded rectangle; "into the post"
  (glCarDeep) margin 0.05 all round (was 2.4 + 0.25 at nose / tail), "touch" (glCarHit) margin 0.6 (was the box
  1.65 x 3.0). trafficviz.inc KnockDbgFill draws the same rounded shapes.
- Files: rain.inc, trafficviz.inc, newlook.cpp (NL_VERSION). No hlsl change. Installed on the game's close (background
  wait). Backups *.dev343r.bak.

## 2.2.0-dev.343 (2026-11-29) - LampKnockDebug (624): a debug view of the lamp knocks
- The user asked for a debug view of the knock logic (dev.340-342). New setting 624 "Debug: lamp knocks (car boxes)"
  (RU «Отладка: удары по фонарям»), in the lamps section after LampDebug. trafficviz.inc KnockDbgFill, drawn with the
  traffic paths' lines at Present (TrPathPresent; LampDbgFill calls it, also with LampDebug off).
- The player's car: the touch box (glCarHit, +0.6 m) yellow, the into-the-post box (glCarDeep, +0.05 sides / +0.25
  nose, tail) red. Each tied or shown-breakable lamp within 80 m: post -> lamp line, colour = what decides it: green post
  found standing, orange post found + game's hit flag (lit), cyan post not found (car only), blue untied (game-lamp
  path), grey never out, red + big ring out now. Ring on the post magenta = car touched it (120 frames). White bar over
  the lamp = glKnock counting (out at 0.5). Log every 5 s: "lamp knock debug (80 m): ..." counts.
- Files: newlook.cpp (g_p 624, KnockDbgOn, Present gate, NL_VERSION), trafficviz.inc, menu.inc (kParamVer), sections.inc
  (lamps adv list, 87), lang_p2.inc. No hlsl change. Installed (game closed). Backups *.dev342d.bak.

## 2.2.0-dev.342 (2026-11-29) - "the car went into its post": tighter at the sides; the hit flag needs that too
- The user: much better, but lamps still go out driving up very close without a hit. dev.341's log: lamp 2425 16:24:59
  flagged with the car 2.8 m off "touching it" (GlCarHitTick's box + 0.6 m) -> knocked, hit for real 16:25:06;
  "went into" lines at 1.08 .. 1.29 m off the car's middle (half width 1.05).
- rain.inc GlCarHitTick: glCarDeep's box + 0.05 m at the sides (was 0.25); nose/tail still + 0.25 (a frame's travel).
- proplink.inc: the post's hit flag knocks only with glCarDeep (was glCarHit) within 120 frames (carOn and propFlagCar).
  A real hit missed by the tighter box: the touched path (glCarHit + the game no longer drawing its lamp) and PropHit
  (post moved/tipped) still put it out.
- Files: rain.inc, proplink.inc, newlook.cpp (NL_VERSION). No hlsl change. Installed (game closed). Backups *.dev341t.bak.

## 2.2.0-dev.341 (2026-11-29) - a post's hit flag with the car near is a hit only with the car touching it
- The user: a lamp went out by itself, then they hit it. dev.340's log: lamp 2425 16:05:27.854 "its post flagged hit,
  the player's car 4.2 m away: knocked" (moved 0.00, up 1.000, flags 01010c00, 0 words changed in 2 s); the car went
  into it at 16:05:33.77. Lamp 2386 the same at 5.7 m, never hit. The game sets 0x800 on posts the car passes near.
- proplink.inc PropTick: dev.147's "flag with the car within 8 m = knocked" (propFlagCar) now also needs the car
  touching the post (glCarHit, GlCarHitTick's box + 0.6 m, within 120 frames). A flag with the car touching still
  knocks it (carOn, as before), and so does the car going into its post (glCarDeep). The log line says ", touching it".
- Files: proplink.inc, newlook.cpp (NL_VERSION). No hlsl change. Installed (game closed). Backups *.dev340f.bak.

## 2.2.0-dev.340 (2026-11-29) - tied lamps with their post not found: out only by the player's car
- The user: lamps at the road's sides go out driving past, not hit (old, not all lamps). dev.338's log 15:53:40-47:
  lamps 1769 1770 2423 2424 2426 (group 0, T3 template, tied) "out (the game's lamp there not drawn 9 frames, in view),
  15 m from the camera ... tied, its post not found". Along that road (x 1100..1350, z 2570..2600) 12 of 13 posts were
  never found in the game's memory ("props:" lines), so GlKnockStep's game-lamp path decided, which dev.141 already saw
  fail near (the game not drawing some lamps' lights near, as we read them).
- GlKnockStep: a tied lamp with no post found (hasObj, propAddr 0) no longer goes out by "not drawn in view"; the
  player's car paths (glCarHit "the car touched its post", glCarDeep "went into its post") still put it out. Lamps with
  their post found: as before (the post decides). Untied breakable lamps: as before. Cost: traffic knocking such a
  lamp leaves it lit.
- Files: newlook.cpp (GlKnockStep, NL_VERSION). No hlsl change. Installed (game closed). Backup newlook.cpp.dev339k.bak.
  Not touched: why those posts are not found (proplink.inc), and LampZones (lamp 1771 out 15:51:45, custom, tied).

## 2.2.0-dev.339 (2026-11-29) - lamp groups: 256 (were 32)
- The user: 32 lamp groups are too few. kMaxGroups = 256 (newlook.cpp): g_presets, PresetsLoad's cap, GroupNew's
  check (message with the number), g_groupLamps, MultiApply's done[], the group lists (GpList buffers), the "groups
  within 60 m" counts (menu.inc, menuui.inc: groups 32+ were counted as custom), LampGroup (156) range 0..255.
- No bit masks or shader data by group (checked: LampCB, NewLook.hlsl, bake export, maplink /presets, lampmap.html
  take the group as a plain number). Files unchanged in format: NewLook_lamp_presets.txt (a line a group, order =
  number), NewLook_lamps.txt (7th number); old files load as before.
- Ctrl+G list: 20 rows (60 groups) round the cursor, "... N more above / below"; typing filters as before.
- Files: newlook.cpp, menu.inc, menuui.inc. No hlsl change. Backups *.dev338g.bak.

## 2.2.0-dev.338 (2026-11-28) - lamps: two lossless savings (CPU post loop, bake pre-pass where nothing is baked) (lamp-opt worker)
- Review of the lamp path for cost with no picture change (the user's ask). dev.337's log 20:30 (night, half lamp res,
  ~85 FPS): CPU frame 10-11 ms vs GPU 11.5 (near CPU-bound); "draw hooks": GameLightSkip 0.99 ms a frame, the dearest.
  Cause: GlNote (each of the game's ~170 lamp draws a frame) marked "the other lamps on this post" by walking all
  ~6300 map lamps (~1 M tests a frame). Now a post grid (g_postGrid*, by obj in 4 m cells) built in MapGridBuild (each
  upload) and walked only over the cells within 0.1 m of the post (each bucket once): the same lamps marked.
- bake.inc BakeTick: g_bkLive also needs cells in the table round the camera (g_bkCells > 0). The user's ini has
  LampBaked 1 and only area_light.nlb (1265 1103 +-150) is version 3: elsewhere the pre-pass + PS_Lamps(A)Bk ran for
  nothing (dev.269 measured +0.27 .. +0.49 ms in the light pass). With no cells BakeGather finds none: every lamp was
  live already, so the plain shaders give the same picture.
- Files: newlook.cpp (MapGridBuild, GlNote, NL_VERSION), bake.inc. No hlsl change. Installed with the game closed.
  "cpu:" ours round them; Shift+B lamps away from the baked square.

## 2.2.0-dev.337 (2026-11-28) - "breakable: no" lamps never go out (LampZones too)
- The user again: lamps showing "breakable: no" in the lamp editor go dark. Log 14:24:50-53: lamps 6884, 6885, 6886
  (untied, group -1, breakable 0) "lamp zones: nothing of the game's round it (10 looks): out", camera 20-40 m above
  them (DroneCam). The knock paths (GlCanKnock, glCarDeep, PropLight) already spare such lamps; LampZones did not:
  dev.264's OrphanExempt spared only breakable 2 ("never"), while the editor shows 0 untied as "no" too.
- OrphanExempt: any lamp LampShownBreakable says "no" is exempt (its orphan flag cleared by OrphanStep). LampZones now
  acts only on lamps shown "breakable: yes" (tied to a post, Ctrl+B, or LampGameKnock 2 at a game road lamp). A lamp
  floating where the game has nothing: delete it, or Ctrl+B it to "yes".
- Files: newlook.cpp (OrphanExempt, NL_VERSION), menu.inc (old menu's zone line text). No hlsl change. Installed on
  the game's close (background wait). Backups *.dev336L.bak.

## 2.2.0-dev.336 (2026-11-28) - lamp editor on F3; I held back from the game's GetAsyncKeyState
- The user: DroneCam uses F2; the lamp editor (menu in windows) is now F3 (Esc still leaves it).
- The user: I (the engine on / off) still reached the game with the menu open. dev.335's log: DirectInput 0 held,
  window messages 87 held: the game polls the keys with GetAsyncKeyState, taken with GetProcAddress (NFS13.exe has
  no import of it; checked its import table). menukeys.inc MkInstallGaks: user32!GetAsyncKeyState hot-patched (here:
  cc x5 + 8b ff); MkGaks returns 0 for the held keys (MenuBlockKeys, Esc in the lamp editor) only when the caller's
  return address is inside NFS13.exe while the menu shows; our own calls and DroneCam's pass. The log line on closing
  the menu now has "GetAsyncKeyState N (the game asked M times)".
- Files: menukeys.inc, menuui.inc, menu.inc, newlook.cpp (F3, NL_VERSION). Installed (asi only) with the game closed.

## 2.2.0-dev.335 (2026-11-28) - the menu in windows (the approved mockup 3)
- New src/menuui.inc, ini [NewLook] MenuStyle=1 (default; 0 = the old text menu, kept as it was). Separate windows,
  built as a command list (panels, fills, text runs, pictures) and drawn with GDI into the text texture only when
  the list's hash changes; a second texture (1400 x 420) for the bottom. Fonts: Segoe UI / Bahnschrift / Consolas,
  symbols in Segoe UI Symbol by run. Panels alpha 235, rounded, 1 px border.
- Settings window (P): tabs Graphics (TAB_MAIN, new: each section's switch + main settings, large rows "< value >" or
  10 pips, a bolt for "(costs)", a cyan dot when changed, "N more in Fine") / Camera (DroneCam + photo) / Fine (the
  dev.304 order, compact rows, sub-headings) / Views. Sections on the left (icon, mark, off). U cycles the tabs.
- Preview window: scripts\NewLook_preview\<ini key>_<value>.png (choices), else <ini key>.png (.jpg too), read with
  WIC (ole32), scaled into 356 x 200 keeping its shape; a section shows its switch's key (SecShadows.png...). Without
  a file it shows the name it looks for. Then the label, version mark, help, default, range, bench / profile cost.
- Lamp editor: F2 in / out (Esc out too; Esc is held back from the game while it shows: menukeys g_mkEsc). Its own
  window at the top-right: the lamp's group + colour rows always, the other parts collapsed into one row each unless
  the selected property is in them; object / template / breakable / zone lines, the cross, the last message, the
  groups within 60 m. Ctrl+G / Ctrl+H lists drawn in it from the old lines (mono). Settings keys K/L/J do nothing
  there (nothing hidden changes).
- F1: keys panel at the bottom (three columns by mode: menu / tools+bench or world editor / lamps). Otherwise one
  line: F1, the mode's keys, the FPS line. Debug window under the settings only with MenuDebugInfo=1; world /
  traffic editor window under the settings.
- Shift+I/O now steps through the groups in the order shown (MenuGroupStep), not by number.
- NewLook_MenuSnapshot(path, tab, keys, lamp, sel, ru) export: draws the windows into a 2560x1440 .bmp without the
  game (a scratch snaptest.exe; Graphics / Fine / lamp / F1 checked in English and Russian). Not yet seen in game.
- Files: menuui.inc (new), menu.inc (TAB_MAIN, MenuLampMode, MenuGroupStep), menukeys.inc (Esc), newlook.cpp
  (MenuStyle, UpdateText -> UiUpdate, DrawOverlay, Keys F1/F2/Esc). Installed (asi only) with the game closed.

## 2.2.0-dev.334 (2026-11-27) - the lamp editor's dots by screen cell (idle-cost worker)
- dev.333 log (night, STREET LAMPS only, half lamp res): 80-90 FPS, in the lamp editor 60-70. The editor's extra GPU
  is in "air": 2.8-3.3 ms against 0.42 = PS_Editor ~2.5 ms. Every pixel looped over every lamp whose LIGHT reached its
  tile (t31/t32 light tiles: tens of lamps), calling ScreenOffset for dots of at most ~16 px.
- EdDotBins (newlook.cpp, after LampsUpload's buffer write, view 24 only): the CPU projects the uploaded lamps
  (ProjectUV) into 64 x 36 screen cells (dot radius 20 px of 2560 + the 2x taller render on v), 256 bits a cell in two
  R32G32B32A32_UINT textures, bound at t31/t32 instead of the light tiles. A lamp the CPU cannot place (upMap -2:
  the fix pass's) goes into every cell. PS_Editor takes the cell grid from the texture's own size (was LampN.yz).
- Still in the editor by design: LampBaked off (every lamp live), LampHiddenYield off, lamps by day; the selected
  lamp's gizmo loops (only while one is selected). The PR_EDITOR item ("lamp editor marks (in air)") shows the rest.
- Files: newlook.cpp, NewLook.hlsl (PS_Editor). Installed with the game closed, NewLookCC 100 compiled. Backups
  newlook.cpp.dev333b.bak, NewLook.hlsl.dev333.bak.

## 2.2.0-dev.333 (2026-11-27) - the idle mode also in the photo mode; the lamp editor's pass timed (idle-cost worker)
- dev.332 in game (the user): Y 150-160 FPS, every section off 90-100. Log: idle went on at 23:19:25.70 and off again
  0.4 s later at "photo mode on": the user stands in DroneCam's free camera (= our photo mode), and FxIdle kept our
  code on for it. Now the photo mode does not block idle: its HUD skip and panel test g_userOn (PhotoIdleFinal marks
  the final pass when g_enabled is 0); its blur / DOF need the air pass, which does not run with all off anyway.
- The user: STREET LAMPS alone 60 FPS, in the lamp editor 30-40. Known editor extras: LampBaked off there (bake.inc:
  every lamp live), LampHiddenYield off, every lamp by day, PS_Editor's full-screen pass. New profile item
  "lamp editor marks (in air)" (PR_EDITOR) to tell them apart; waiting for a log with the editor on / off.
- Files: newlook.cpp, photo.inc. Installed with the game closed. Backups *.dev332.bak.

## 2.2.0-dev.332 (2026-11-27) - every section off = the mod off (Y): no cost (idle-cost worker)
- The user: every setting off and the FPS still below Y. Log 23:07-23:08 (same spot): all off ~95-107 FPS, CPU frame
  9.6-9.9 ms, ours round the game's draws 4.9 ms, frame map GPU ~9.6 ms; Y: ~110 FPS, CPU 7.5 ms, ours 2.9, GPU ~6.7.
  With all off the draw hooks still worked as "on": constants swapped x 1.00 (baked light 467 draws a frame, road VSs
  ~1400), the car mask (43 car draws again) and paint mask, GameLightSkip 0.8-0.9 ms (and the game's lamps / halos
  skipped: not the game's picture either), SsBeforeGameDraw, AiBefore, Vg, grass / puddle mask binds, auto lamps.
  Regressed since dev.152-154 (the same fight by hook timers) as features were added outside the section kill lists.
- Fix by construction: g_userOn = the player's switch (Y, ini Enabled, the world editor, the bench); g_enabled is now
  worked out each frame in FxRefresh (Present, after Keys / BenchTick): g_userOn and not FxIdle(). FxIdle = all 14
  sections off and no tool or view needing our code (traffic editor, world editor, photo mode, debug view g_viewR,
  SunPathDebug). So all off takes exactly Y's path. Log "every section off: our code idle (as Y off)" on change; the
  "mod off:" lines (dev.138) then list what of ours still acts.
- Menu header: "[ ON - every section off: no cost ]" (lang.inc).
- Files: newlook.cpp, bench.inc, worldedit.inc, menu.inc, lang.inc (no hlsl change). Backups *.dev331.bak.
- Still costs with Y (and so with all off): ~2.9 ms CPU round the draws (WeBefore 0.8: the world edits stay on with Y;
  the hook scaffolding). Next if the user wants it: compare Y with the asi removed.
- Background install on NFS13's exit. Not verified in game yet.

## 2.2.0-dev.331 (2026-11-27) - sun shadows: the player's car's own shadow map (car-shadow worker)
- The user: "now the car is found well: give it its own high-quality shadows".
- sunshadow.inc CsFrame: a 2048^2 D32 map along the sun over 7.2 m round the player's part (g_playerNowT, moved on by
  g_crVel when it is older), texels 3.5 mm fixed along the sun, depth 100 m either side; cleared every frame; pack 9
  (kSsPacks 10), SsRec target bit 18. SsAfterDraw: a car draw (gc <= 1, placed) within 3.2 m of that spot goes there
  and not into map 0 (still into the moving-things maps 1-2). Globals g_cm* (g_cs* are sky.inc's cloud shadow).
- NewLook.hlsl: SunShadowCB + CR[3] (its rows) + CS (on, texel, depth per metre, 1 / half) = g_ssCbData[116..131] (the
  CB 4 x 33 floats); tSunCar t48. SunMaskAt is now a wrapper: SunMaskAt0 (the cascades) then min with CarMapVis (PCSS in
  the car's map: casters searched over 6 m's penumbra at ShadowCarSunSize, compared over theirs; normal offset 2-5 texels).
- New 623 ShadowCarMap (1; 0 = as before). Log (every 900 frames, the caster-list line): the car's map frames and its
  draws a frame (0 draws: the car's parts not found in the shadow pass: nothing changes).
- PS_SunMask 1402 slots, PS_SunUp 1637. +16 MB. Installed directly. Backups *.dev330.bak.

## 2.2.0-dev.330 (2026-11-27) - sun shadows: the car's own parts' shadows on it clean (car-shadow worker)
- Confirmed by the user ("работает в целом как нужно").
- The user: no leaves over the car; the blotchy shadow on the deck is the wing's; it is clean with Sun size for shadows 0;
  none of the car settings (621, 622) changed it. Cause: SunMaskAt's blocker search is as wide as the widest penumbra
  (SP.z: x the sun size: metres); its 16 sparse taps missed the thin wing mostly (lit) and hit it now and then (shadow).
  On the car the search is now scaled by the car's sun size over the global one (ShadowCarSunSize 0: 2 texels).
- Installed directly. Backups *.dev329.bak.

## 2.2.0-dev.329 (2026-11-27) - sun shadows: the car's shadow smoothed on its own surface (car-shadow worker)
- The user's view 50: the paint is found (green: the body), the wing, wheels, diffuser, cabin are "car without paint"
  (yellow). So dev.327/328 did work where the grain was; the grain is the leaves' fine pattern the 16 taps do not average.
- PS_SunUp: on the car (paint or tCarMask) the mask is a Gaussian over (2r+2)^2 half-size texels around, r = new 622
  ShadowCarSmooth (2, 0..4; SunShadowCB SX2.y = g_ssCbData[113]), each weighted by being the same surface (its plane
  within 2 x tol, its N.L within 0.5). PS_SunUp 1517 slots.
- Installed directly. Backups *.dev328.bak.

## 2.2.0-dev.328 (2026-11-27) - sun shadows: the car's own sun size setting; view 50 (car-shadow worker)
- The user: dev.327's car exception made no difference; asked for a setting and a debug view at once.
- New 621 ShadowCarSunSize (1, 0..4; SunShadowCB SX2.x = g_ssCbData[112], the CB now 4 x 29 floats): the penumbra on the
  car's paint = blocker distance x 0.00925 x it (Sun size for shadows stays for the rest). In SOFTNESS after 619.
- New view 50 "sun shadow on the car": green = the paint found (where SunMaskAt's car care works), yellow = a car without
  the paint found, grey = other; brightness = this frame's mask. If the grainy car parts are yellow / grey, the paint
  test (tPaintMask) is the cause, not the penumbra.
- Installed directly. Backups *.dev327.bak.

## 2.2.0-dev.327 (2026-11-27) - sun shadows: clean shadows on the car (car-shadow worker)
- The user: the green cascade's triangles stay (hardly seen); the shadows on the car (trees) grainy: the car must be the
  best thing on screen. On the car (SunMaskAt car > 0): all 16 taps every frame (not 8 + 8 over two frames) and the
  penumbra of the real sun (min(SP.x, 0.00925): Sun size for shadows widens it only off the car).
- Installed directly. Backups *.dev326.bak.

## 2.2.0-dev.326 (2026-11-27) - sun shadows: the near cascade's edge moves smoothly (car-shadow worker)
- The user on dev.325: the car's shadow fine with Sun size 2; no lit cuts between buildings; triangles only in the green
  cascade (hardly seen). But the near cascade's edge moved in jumps: map 0 is kept since dev.322, placed in 0.25 x half
  steps. Now where map 0 is chosen is a square of 0.78 of it around the camera's spot now (SunShadowCB SX.yz = that spot
  in map 0, clamped to stay inside; SX.w = 0.78, 0 when kept 0 is off), moving every frame; kept 0 redrawn every 0.2 x
  half (~8 m, was 0.25). The near cascade is 22 % narrower (half ~31.6 m instead of 40.5).
- Installed directly. Backups *.dev325.bak.

## 2.2.0-dev.325 (2026-11-27) - sun shadows: the car's shadow sharp with a big sun size; triangles again (car-shadow worker)
- The user: the car's pixelated shadow comes from "Sun size for shadows" (2.0; needed for buildings). Cause: the widest
  penumbra searched grew past 24 map-0 texels, so SunMaskAt searched blockers in cascade 1 (coarse) and its "covered all
  around" early-out returned full shadow from that coarse search. Now no coarse search on the car (car > 0), and the
  full-cover early-out only when the search was in the same map.
- The user: the saw-tooth triangles back on a wall in all three far colours (view 18). dev.324's presence test was too
  tight. Now: inside map 0 (kept, full: SX.x) the dev.323 rule (skip); in kept 1-3 the presence test wider (2 k2 texels,
  depth tolerance max(2 m, 10 k2 texels) + 5 % of the distance).
- PS_SunMask 1281 slots. Installed directly. Backups *.dev324.bak.

## 2.2.0-dev.324 (2026-11-27) - sun shadows: lit cuts between overlapping buildings' shadows (car-shadow worker)
- The user on dev.323: buildings no longer pop by cascade, but the lit cut between two overlapping buildings' shadows is
  back; the car's shadow looks pixelated in views 4 / 33 (asked: compare ShadowNearKept 620 on / off).
- SsFarCheck: instead of dev.322/323's "caster inside map k: skip", a presence test: map k sampled at the caster's spot
  (5 taps over 1.5 k2 texels); something there within max(1 m, 4 k2 texels) + 2 % of its distance of the caster's depth
  -> map k has it, skip (no coarse staircase = no saw teeth); else k2's caster counts (missing buildings, any cascade).
  The second call's minimum distance 4 m (was max(4, 2 x blockerM): a farther building behind a nearer one was missed).
  PS_SunMask 1254 slots (was 994). Installed directly (game closed). Backups *.dev323.bak.

## 2.2.0-dev.323 (2026-11-27) - sun shadows: no blocky acne on the car; far buildings' shadows back (car-shadow worker)
- The user on dev.322: saw teeth gone; but blocky / streaky self-shadow on the car in places, and buildings' shadows on
  the road appearing cascade by cascade as the camera comes closer.
- Car: map 0 is kept since dev.322, so SD[0] is no longer 0; SunMaskAt's blocker search moved by SD x 100 m (kSsShiftReach
  / 2) = many 2 cm texels, onto the car's own curved surface (false blockers). Now for cascade 0 the search shift reaches
  20 m, none on the car; kept 0's sun step capped at 0.3 deg (was 1).
- Buildings: dev.322's SX skip in SsFarCheck applied to every cascade, but kept 1-3 lack buildings the caster list does
  not hold (not placed instances: R < 0); the far check had been finding them in the coarser maps. Now map 0 only.
- Background install on NFS13's exit. Backups *.dev322.bak.

## 2.2.0-dev.322 (2026-11-27) - sun shadows: cascade 0 kept too (no saw teeth from the far check, no lit cuts) (car-shadow worker)
- The user: saw-tooth triangles still there after dev.321; yellow in view 18 (SsFarCheck taking cascade 3); and lit cuts
  between overlapping shadows that come and go. Cause: map 0 was still drawn only from the game's own (camera-culled)
  draws of the frame. A caster it lacked was found by the far check in a coarse kept map (its 40 cm staircase past the
  true edge = the teeth), or not looked for (another caster closer than the check's minimum = a lit cut).
- Now kept 0 (g_ssK0, 2 more 4096^2 maps, +128 MB): the still casters with a known reach (game draws + caster list,
  ScFill f 3), drawn again into the spare when the camera has gone 0.25 x half (~10 m), the sun has moved (0.1-1 deg x
  ShadowSunStep), a moving thing was seen (60 frames) or after 1800 frames. Map 0 = a copy of it each frame (fullscreen
  depth pass, SV_Depth from t0; SsFrameStart flushes it at once) + the moving things / unknown-reach casters; its
  placement and SD[0] are kept 0's. A still caster new to kept 0 is drawn into map 0 that frame too.
- SunShadowCB float4 SX (g_ssCbData[108]): x = kept 0 on and the caster list on: SsFarCheck skips a caster whose spot is
  inside map k (it is in map k already).
- SsRec / ScItem tgts unsigned (bits 16 / 17, packs 7 / 8; kSsPacks 9); SsFlush loops 18 targets.
- New 620 ShadowNearKept (1; 0 = map 0 from the frame's draws only, as before), in the Shadows test sub-heading.
- Log every 900 frames: "kept 0: on, drawn again N times" at the end of the caster-list line.
- Background install on NFS13's exit. Backups *.dev321.bak.

## 2.2.0-dev.321 (2026-11-27) - sun shadows: history read bilinear (no drag with the camera); saw teeth on grazed walls (car-shadow worker)
- The user: the moving with the camera is gone with ShadowSmoothing 0 (so dev.320's world noise was not it, kept anyway).
  Cause: PS_SunTemporal read the history from the nearest half-size texel (up to half a texel off every frame, the same
  way while moving: the shadow dragged along). Now its 4 texels bilinear, each only if its distance agrees, and the frames
  kept capped lerp(32, 4) by how far the point moved (0..2 mask texels). PS_SunTemporal 272 slots.
- The user's shots: saw-tooth triangles along shadow edges (a roof edge on a wall / pavement), dotted triangles on a
  facade at a low sun. The map's texel staircase drawn out on a surface the sun grazes; the compare disk was at least
  0.75 texel. New 619 ShadowEdgeMinTexels (1.5, 0.5..4; SunShadowCB SD[3].z = g_ssCbData[106]): that minimum.
- Background install on NFS13's exit (asi + hlsl + NewLookCC). Backups *.dev320.bak.

## 2.2.0-dev.320 (2026-11-27) - sun shadows: the soft edges' noise fixed in the world (ShadowNoiseInWorld) (car-shadow worker)
- dev.318 / 319 confirmed by the user: "всё отлично, с тенями всё супер". Left: the shadows move a little as the camera
  moves. The maps are world-snapped (no shimmer from placement); what was screen-fixed: SunMaskAt's taps' rotation and
  the cascade band's dither came from Ign(pixel) (a screen pattern sliding over the world while the smoothing's history
  is partly lost in motion: the soft edges crept).
- New 618 ShadowNoiseInWorld (1; SunShadowCB SD[2].z = g_ssCbData[102]): WNoise = IGN of the point's map texel (in the
  chosen cascade; in the band test, cascade q's) + P2.w x 0.618 (still averaged over frames). 0 = as before.
- PS_SunMask 956 slots, PS_SunUp 1087. Installed (game closed), NewLookCC 100 compiled.
- If edges still move: test ShadowMaskHalf 0 (the half-size mask's upsample crawl) and ShadowSmoothing 0.

## 2.2.0-dev.319 (2026-11-27) - caster list: no giant phantom caster (rewritten buffers) (car-shadow worker)
- The user (dev.318, evening, high view): now and then the whole world goes into shadow, "as if something past the map
  blocks the sun". Capture 07 (another camera, as before) shows a huge flat black rectangle. Likely cause: the game
  rewrites some vertex / index buffers it keeps (streaming pools, per-frame instance data); a kept list entry then drew
  whatever lies there now with its old offsets / constants: a giant caster. Also: WeCbNow's "unchanged" (st 2) constant
  buffers were kept as the game's own, though not immutable.
- Fix: the hooks (UpdateSubresource, Map for writing, CopyResource / CopySubresourceRegion) note writes into vertex /
  index buffers (ScBufWritten: 8192 pointers, last write frame; only while the list has entries). An entry whose buffer
  was written after it was kept leaves (ScTick, and before each ScFill draw); a buffer written in the last 600 frames is
  not kept. A st-2 constant buffer is kept as the game's only if IMMUTABLE (else not kept).
- Log: "... buffer rewritten N ... vertex / index buffers written M".
- Test if it comes back: ShadowCasterCache 0 (616) should clear it at once (the list emptied).
- asi only. Background install on NFS13's exit. Backups *.dev318.bak (sunshadow.inc, newlook.cpp, texreplace.inc).

## 2.2.0-dev.318 (2026-11-27) - sun shadows: our own list of the still casters (step 1: the kept maps 1-3 from it) (car-shadow worker)
- The user (dev.317, a low morning sun, views 4 / 18): shadows broken, missing, changing as the camera turned; near the
  camera big yellow (far map) and blue patches with stepped edges. Cause: our maps were filled only from what the game
  draws for its own shadows in that frame (culled to its view). Map 0 every frame; the kept maps 1-3 were drawn again from
  nothing at every sun step (0.1-0.35 deg): log 18:03-18:04 38-49 rebuilds / 900 frames, all "the sun", and each got only
  the casters the game drew in the next frames. A missing caster: SsFarCheck took a coarser kept map (view 18's yellow /
  blue near the camera = the far check's cascade, not the selection; 40 cm texels: the steps) or nothing. The cascade
  placement itself (square, world-snapped, picked by its bounds) is fine.
- New: sunshadow.inc caster list (Sc*): every still caster the game draws for its shadows (placed, radius known, not a
  car, not a mover) kept with its draw state (an SsRec; constants in immutable buffers of ours shared by content, FNV-64;
  up to 12288 entries). A kept map drawn again is filled from it by our reach test (ScFill, ShadowCacheBudget a frame;
  drawn in SsFlush after the recorded replays), the game's draws on top as before; the swap waits until the list is
  looked through (90 frames at most with it). Entries leave: out of reach of our widest map + 50 m, at a mover's spot, or
  not drawn by the game for 60 frames while within 40 m straight in front of the camera (gone).
- Settings 616 ShadowCasterCache (1; 0 = as before), 617 ShadowCacheBudget (600, 100..4000), SHADOWS / maps.
- Log every 900 frames: "sun shadows: caster list N (of 12288), added, left: out of reach / gone / at a mover; drawn a
  frame; could not keep; our constant buffers".
- Next steps: 2) map 0's still part from the list (kept, redrawn when the camera moves ~10 m), moving things per frame;
  3) view 18 marking the far check's pixels.
- asi only. Installed (game closed). Backups *.dev317.bak (sunshadow.inc, newlook.cpp, menu.inc, sections.inc, lang_p2.inc).

## 2.2.0-dev.317 (2026-11-27) - the reflected sky's haze only for rays going up (sky worker)
- The user (dev.316: the puddles' colour matches the sky now): with AIR on (haze 0.2) the car's lower sides glowed white,
  as lit from below. Their reflected rays go down; dev.316's AirLight over 30 km DOWN was all haze. Now only Rv.y > 0,
  faded in over the first ~2 deg (saturate(Rv.y x 30)); rays going down as before dev.316.
- PS_SSR 3839 slots. Background install on NFS13's exit (asi + hlsl + NewLookCC). Backups *.dev316.bak.
- Confirmed by the user in game (2026-11-27): the sky, the puddles' sky and the car all fine.

## 2.2.0-dev.316 (2026-11-27) - puddles: the reflected sky hazed as the seen one (sky worker)
- The user's 3 shots (haze 3.3, dusk, the bridge): all on = a white sky; AIR off = a clear pink sunset; SKY off = white.
  So the seen sky's veil is OUR haze: the dome reaches the air pass as far scenery (not the dd == 0 sky test), hazed
  as if very far. The reflections' sky (probe t68 / panorama t67, both before the air) had none: pink puddles.
  (dev.315's glare cut did not change it; kept, harmless.)
- PS_SSR (SsrRay, after wpos): sky = sky x hT + AirLight(Rv x 30 km, from the puddle) x (1 - hT) (up: bounded by the
  haze height; at the horizon: full). With dev.314 the hits too. No setting (Haze 0: off). PS_SSR 3735 -> 3834 slots.
- Open: why the dome is not caught as sky by `abs(dd) < 1e-9` (its depth vs the ray's w); the seen sky's exact haze
  distance unknown (30 km assumed).
- Background install on NFS13's exit (asi + hlsl + NewLookCC). Backups *.dev315.bak (NewLook.hlsl, newlook.cpp).

## 2.2.0-dev.315 (2026-11-27) - facing a hazy sun: the game's sun glare weaker (SkyHighlight) (sky worker)
- The user (dev.314): facing the sun in a haze the sky and the bridge milky white, the puddles reflect a clear sky.
  Shift+U at the place (17:03): 01 / 02 (before the post chain) show a clean orange-blue sky and a clear bridge: the
  veil comes later. Our haze never touches sky pixels (PS_Sun / AirAt return there). The likely veil: the game's sun
  glare (sunshadow.inc VS_Glare1/2, our VS since 1.31: screen quads over the whole frame after the bloom, light
  (cos to the sun)^3 x 4) - strongest round the sun, the lower frame (the puddles) less.
- SkyHighlight (615) now also scales it: FlareCB c[20] (FL5.x) x (1 - 0.65 x it) (0.6: x0.61). Its meaning changed:
  kParamVer { 615, 315, 1 }; lang text updated. Untested in game; if the veil stays, it is the game's bloom (next:
  DbgSkipPS on the glare PS 2445 / 3094 to confirm).
- asi only (no hlsl change). Background install on NFS13's exit. Backups *.dev314.bak (sunshadow, newlook.cpp, lang_p2, menu).

## 2.2.0-dev.314 (2026-11-27) - drops: no falls above the belt line or under the roof (drops worker)
- dev.311 seen: short falling streaks still inside behind the side window. With no glass in the baked shape the drops land
  on the dash, the wheel, the seats seen through it and fall off their edges. ps_sim's falling branch now also drops it
  above the car's belt line (2/3 of its roof height: RoofH, the top face's highest along x = 0, |z| < 1.2 m, each car its
  own) and under a high cover (the top face's surface over it 5 cm+ and over 85 cm: the roof). Arch / skirt drips stay.
- carrain.inc + NL_VERSION; crtest OK. Background install on NFS13's exit. Backups *.dev311.bak.

## 2.2.0-dev.314 (2026-11-27) - puddles: the haze along the reflected way (sky worker)
- The user (dev.313: the sky better): in a haze the reflections do not change. Cause: PS_SSR takes a hit's colour from
  the frame before the air (tScene / tRefl), and PS_Air hazes the puddle pixel only for the camera -> puddle distance:
  the puddle -> hit part (tHit m) had none, far things stayed clear in puddles.
- PS_SSR (SsrRay, at a hit): col = col x hT + AirLight(Rv x tHit, tHit, from the puddle) x (1 - hT), as PS_Air does
  (HazeDepth by height, the sun's glow, no shafts). Misses (the sky) unchanged (the seen sky has no haze of ours).
  No setting (P4.y Haze 0: off as before). PS_SSR 42 temps, 3634 -> 3735 slots.
- Not done: the sharp detail at full size (PS_SSRSharp, tSsrDet) is added unhazed: a far hit's fine detail may stay
  crisp in a thick haze; if seen, scale it there too.
- Background install on NFS13's exit (asi + hlsl + NewLookCC). Backups *.dev313.bak (NewLook.hlsl, newlook.cpp).

## 2.2.0-dev.313 (2026-11-27) - the sky: its brightest parts no longer white (SkyHighlight) (sky worker)
- The user's shot (bridge, dawn / haze): the sky near-white pink, the wet road reflecting a darker, richer sky. Cause:
  the game's tone mapping 1 - exp(-c w) per channel; the seen sky (the game's glow pow(v.L, SunColour.w) + gradient,
  our clouds) sits on its shoulder (brightest channel shown ~0.95+), the puddles show the same sky x their Fresnel
  (~0.2 .. 0.4) on the curve's straight part. SkyKeepColour (2.1.0) kept the hue only, not the brightness.
- New 615 SkyHighlight (0.6, 0..1, SKY & CLOUDS / look, after SkyKeepColour): sky.inc SkyKeepHue eases the brightest
  channel's shown value t under a shoulder from 0.6 cap to cap = 1 - 0.25 x (0.6: 0.85; t 0.98 -> ~0.77), the colour
  scaled as one; then the hue step as before. SK14.w (k[59]), main view only (as SkyKeepColour, t120 = the exposure);
  the probe / the game's other views as they were; the sun's disc still added after it (white). 0 = as before.
- Not done: the reflections are untouched; if the sky still reads too pale (the colour itself, not the curve), next look
  at the game's glow exponent / the grade's haze. Sky shader compiled offline (3 variants, ps_4_0); asi only (no hlsl
  change: no NewLookCC). Installed with NFS13 closed. Backups *.dev312.bak (sky, newlook.cpp, menu, sections, lang_p2).

## 2.2.0-dev.312 (2026-11-27) - the car's sun shadow at sunrise / sunset: blocks and dot grids (PS_SunUp on the paint) (car-shadow worker)
- The user's shots (yellow GT3 VEH_1085007, low sun): screen-sized blocks lit / shaded on the door and bumpers, halftone dot
  grids at their edges; the Shift+U capture's 02 had an orange block patch the game's 01 lacks (ours). The debug views
  06+ of that capture were of another camera (not usable).
- Cause: PS_SunUp (the half-size mask -> full size) knew nothing of the car. Its N.L test used the facet normal (screen
  derivatives) against the mask's smooth-normal N.L (dev.228): at a low sun they differ by > 0.33 on the modded body's
  big facets -> rejected; also at every shadow edge (vmax - vmin > SP4.x). Its fallback SunMaskAt(..., car = 0): the
  facet normal, no car lift / bias (dev.228 / 251) -> whole facets lit or self-shaded (the blocks), and IgnStill's static
  16-tap rotation without the temporal smoothing (the fixed dot grid). CarShadowSoft then averaged that.
- Fix: PS_SunUp tests the paint (t93, depth-matched as PS_SunMask); on it the G-buffer normal, the smoothed texels used even
  at an edge, and the fallback with car = 1. PS_SunUp 17 temps 1062 slots. Cost ~0 (one t93 read).
- Installed (game closed): the hlsl + NewLookCC (100 compiled); the asi in scripts is dev.313 (the sky worker built it
  meanwhile on top of this source: both changes in it). Backups *.dev311.bak (NewLook.hlsl, newlook.cpp).

## 2.2.0-dev.311 (2026-11-27) - drops: no falling off the roof into the cabin (drops worker)
- The user's shot: falling streaks seen inside the cabin behind the windscreen / side window. The glass is not in the baked
  shape, so the roof's edge by a window was the body's end: drops went over it and fell inside (onto the dash). ps_sim's
  falling branch: over 85 cm high, with the top face's surface under it 8 .. 60 cm lower (the dash, the seats, a sill, a
  boot under a wing), it is gone (a real one lands on the glass / the body there). Lower drips (arches, skirts) unchanged.
- carrain.inc only (+ NL_VERSION); crtest OK. Background install on NFS13's exit. Backups *.dev310.bak (carrain, newlook.cpp).

## 2.2.0-dev.310 (2026-11-27) - the shader status line: NewLookCC's warm-up shown (it stood at 0 / 100) (menu worker)
- The user's shot: "compiling shaders 0 / 100 (52 s ...)". The game was started while the install's NewLookCC.exe
  still warmed the cache (~3.5 min): the game's own NewLookCC waits on its mutex, ShPrewarm waits for that, and the
  line counted only the prewarm's own compiles (0 until then).
- nlcc.cpp: the run holding the mutex publishes its progress in a shared page "Local\NewLookCCProgress" (NlccShared:
  running, total, done, t0, pid, expect); a full run writes its time to NewLook_cache\cc_last_ms.txt, the next run's
  estimate (a share by count lies: the light shaders finish first, the PS_Sun ~65 s each last). Tested offline: the
  page read back while it ran (done climbing, expect 204360).
- CompileStatusDraw: while the prewarm has done nothing and the page says running: "warming the shader cache after an
  update N / 100, ~M:SS left (in the background) - the effects switch on by themselves" (the prewarm then loads the
  full cache: no restart needed); else "loading shaders N / 100". kStW 980 -> 1100.
- NewLookCC.exe rebuilt and installed with the asi (no hlsl change); cc_last_ms.txt seeded 204360.

## 2.2.0-dev.309 (2026-11-27) - lamps brighter at half / a quarter size: the pixel's strongest lamp added twice (dev.274 regression)
- The user (2 shots, the same spot, LampResolution 0 vs 1): at half (and a quarter) every lamp's pool brighter: road,
  wall, pavement. Cause: dev.274 (LampBestHalf) put a line between PS_LampsB's `if (best) o.b.z = vis;` and its
  `else add += c3 * vis;`, so the else went to the new if: with LampBestHalf off (default) B added the strongest lamp's
  shadowed light into the half-size target, and LampSurfAt (sun pass / PS_LampFull) added it again at full size
  (LampOne x zone x vis). Only the split (A + B: LampResolution 1 / 2) had it; full size uses one-pass PS_Lamps (mode 0).
  Likely also TODO c2 (dev.275 note: "the half-res light of a full lamp brighter than a simplified one").
- Fix: the best's two lines in one block, the else back on `best`. PS_LampsB 49 temps 1575 slots (as before). Cost: none
  (one add less). Compared term by term otherwise: LampOne vs LampShadeX the same maths (zone factor, window, BRDF,
  spec); LampOne lacks LampCutoff's fade (only the dim tail, never the strongest): left.
- Installed by the background wait for NFS13's exit (asi + hlsl + NewLookCC). Backups *.dev308.bak.

## 2.2.0-dev.308 (2026-11-27) - drops: CarDropsSparkle, the tiny droplets' sun sparkle its own setting
- dev.307b seen: the sparkling grain still there (gone with the sun glint 0). New setting 614 CarDropsSparkle (0.2, 0..1;
  LightCB P48.w, RAIN EFFECTS car group): the film's fine beads' sun glint (was a fixed 0.12) and the sparkle of drops
  under a pixel (PS_Sun aAdd, not the wheels'; PS_CarGlass aC). PS_Sun 19439 slots, CarGlass 1755. Installed by the
  background wait for NFS13's exit (asi + hlsl + NewLookCC). Backups *.dev307b.bak.

## 2.2.0-dev.307b (2026-11-27) - drops: the film's fine beads glint x0.12 (shader only)
- The user (screenshot, sun): the sparkling grid is gone with CarDropsSunGlint 0; it looked like the asphalt's splashes on
  the car. It was the damp film's fine beads (CarBeadAt: mist 1.1 / 2.4 mm, old track 3 mm), each with a drop's full sun
  glint (up to 16). PS_Sun: their sunLit x0.12 (not the wheels'). PS_Sun 19433 slots. hlsl installed, NewLookCC run.

## 2.2.0-dev.307 (2026-11-27) - drops: sun glint settings (car / wheels), fits strength, wheel droplets gather and fly off (drops worker)
- dev.306 seen: in the sun the drops glint far too much, a sparkling noise grid (body and wheels); trail fine; fits hardly seen.
- New settings (RAIN EFFECTS, car group): 611 CarDropsSunGlint (0.5; LightCB P48.x: the sun's glint and sparkle of body /
  glass drops, PS_Sun + the glass / SSR glint), 612 CarDropsWheelGlint (0.35; P48.y: wheel droplets), 613 CarDropsFits
  (1.0, 0..3; carrain DropCB D11.w). 1 = dev.306's glint. The sub-pixel sparkle cap 8 (was 12).
- Fits: the speed noise in 1.5 cm cells (5 mm ones averaged out), slow x0.25..1.15, rush x3.2; x = max(1 + (fit-1) k, 0.06):
  over 1 near stops the drop creeps out of.
- Wheels: their droplets now gathered on the CPU (g_crWheelWet, carrain.inc CarRainTick -> LightCB P48.z): over 1 m/s
  flung off in ~0.3 s, under 0.3 m/s in the rain they gather over ~50 s (heavy rain sooner), dry with the film; the bead
  density x it (they appear one by one). Was this frame's speed (back at once on stopping). Tyre beads fewer (0.45 / 0.3,
  were 0.6 / 0.5).
- LightCB gained row P48 (z/w: z used, w free). PS_Sun 99 temps 19429 slots; crtest OK; nlmap check no new errors.
  Installed (the game closed), NewLookCC run. Backups *.dev306.bak (newlook.cpp, carrain.inc, NewLook.hlsl, menu.inc,
  sections.inc, lang_p2.inc).

## 2.2.0-dev.306 (2026-11-27) - drops: the tail a rope behind the drop; runs in fits; small drops' paths seen; rims' droplets glint (drops worker)
- dev.305b seen: the teardrop good, the squares gone (no complaint). But the tail swung round with every turn of the drop
  ("the drop flails"); the rims' droplets grey and too clear; the small drops' paths hardly seen (beads after them are);
  the user asked for random slowing / speeding / sudden rushes.
- Tail: V.zw (was the place a frame ago) is now the tail's end, a rope dragged along the drop's way: at most its length
  behind (0.1 s of its run, 2.5 cm), drawn in when it slows (x dt x 4), reset on a new face or a jump over 5 cm. The shading
  (PS_Sun, CarDropAt, CarGlass) and vs_drop's runlet take tl = V.zw - S.xy (was -velocity's way). The merge sweep and the
  trail / channel maps (they used V.zw as "a frame ago") now take the rope's segment: a little more merging along the tail.
- Fits: in the wander branch the run's speed x lerp(0.4, 1.15, VN(5 mm of the way, per drop)) x (1 + 1.6 rush) where a
  second noise > 0.72..0.9.
- Paths: the line's half width at least 0.3 mm (0.2); between the beads x0.85 (dev.305: x0.65 hid the thin ones).
- Rims: the wheels' droplets a small sharp sky glint (a 0.012 lobe, up to 25, x max(Fresnel, 0.05) x 0.8) and their body
  darker (0.2 + 0.35 edge).
- PS_Sun 99 temps, 19438 slots; carrain pieces <= 11.9 KB, crtest OK. Built + installed (game closed). Backups
  *.dev306pre.bak (carrain, hlsl), newlook.cpp.dev305.bak.

## 2.2.0-dev.305b (2026-11-27) - drops: no saw-teeth on the shape's edges, teardrops, more and rounder wheel droplets (drops worker, shader only)
- dev.305 seen: rims' droplets hard to see and too few; the tyres' few and lit as bumps; the running drops' shape odd
  (a round head on a thin stick: tadpoles); saw-tooth squares along the skirt in view 37.
- Teeth: the surface test read the 1 cm shape map point-sampled; on a surface leaning away from its face the depth steps
  per texel crossed the 4 cm threshold. New CarMapDS (2 x 2 bilinear over the body's texels) + CarMapTol (0.04 + 0.8 cm x
  the slope's tangent, up to 8) in PS_Sun and SSRApply. No map change (cost: 3 more loads a pixel on the car).
- Teardrop: the radius tapers straight from the head's centre to 0.3 r at 2.4 r behind it (was a pinch at 0.5..1.8 r).
- Beads (body and wheels) round on the surface (DropMetric on the bead's offset).
- Wheels: two layers (rims 6 mm x 0.95 + 3.5 mm x 0.8; tyres 5 x 0.6 + 3 x 0.5), wetness x2 (RN2.x); their droplets' sky
  spot x2.5 and the dark rim 0.25 (0.62): on black rubber the dark ring read as a bump.
- PS_Sun 99 temps, 19365 slots (+106). Installed (hlsl + NewLookCC, the asi unchanged dev.305). Backup NewLook.hlsl.dev305.bak.

## 2.2.0-dev.305 (2026-11-27) - drops: a round head with a thin trail, beads along the trail; bigger wheel droplets; falling drops less blown (drops worker)
- dev.303 seen: fine; the falling drops blown away far too much (the user: 70-80 % less); the rims violet but no droplets
  seen, red holes left (behind the spokes, faces facing down). The user asked whether the wheels could be simulated whole:
  not cheap (no wheel angle known, its own projections), so for now static droplets, bigger.
- Falling: the air's drag 0.35 /s (was 1.5).
- Wheels: low non-paint pixels whose normal faces down are wheel too, their face picked by the normal's sides; droplets
  rims 7 mm cells x 0.75 (were 4.2 mm x 0.5), tyre sidewalls 5 mm x 0.32 (3.2 x 0.22).
- Step 3, the look (the user's reference: a round head, a thin trail, beads along it): a running drop's runlet was the drop
  stretched back (radius 1 -> 0.6 over its tail): a blob. Now the radius stays the head's for ~0.5 r behind its centre, then
  narrows to 0.32 r by ~1.8 r (PS_Sun, CarDropAt, PS_CarGlass). RivuletAt: the line swells into a bead every 6 mm on half
  the spots (x0.65 between, up to x1.65), so a run's path reads as a thin trail with beads.
- Cost: PS_Sun 99 temps, 19259 slots (+171); SSRApply 5044; CarGlass 1809. crtest OK. Built on dev.304; the game was
  running: installed on its exit (asi + hlsl + NewLookCC). Backups *.dev304.bak (carrain, NewLook.hlsl, newlook.cpp).

## 2.2.0-dev.304 (2026-11-27) - the menu in tabs; one view with sub-headings that open; the lamp editor's own tab (menu worker)
- The user agreed the mockup (U for tabs, one view; favourites / recent changes: later, TODO; the mouse: a toggle,
  Shift+' or so, not grabbed (the free camera uses it): next build; the font as it is; Photo + DroneCam = one addon tab).
- Tabs (menu.inc g_menuTab, a bar under the title, U the next one): Settings (the 14 sections + QUALITY & MENU last),
  Lamps (the lamp editor: entering sets view 24, leaving puts the view before back; the STREET LAMPS section when no lamp
  is selected, the lamp's own rows when one is), DroneCam (DroneCam + PHOTO; skipped without DroneCam), Views (the old
  U list). MenuTabSync: view 24 from the ini or the view list opens / closes the Lamps tab. Each tab keeps its selection.
- One view (MenuAdv() always true, P_MENU_ADV not shown): a section = its switch, its main settings (the old simple
  list), the settings before its first sub-heading, then its sub-headings closed: one row "▸ name (n)". L opens one
  (its settings go into g_order), K closes, J toggles (MenuHeadKey; g_orderHead / g_orderHeadN per row, g_subOpen).
- Lamps tab top: the lamp groups within 60 m of the camera (colour, name, count; the selected lamp's in yellow).
- Keys hints per tab; the views tab no longer lets K/L change an unseen setting.
- lang.inc LangOf's cache was 512: settings 512+ never got their Russian label / help. Now 1024.

## 2.2.0-dev.303 (2026-11-27) - drops: let go on the lips and edges, fall (drawn), no crowding on thin strips; rims the wheel mask misses (drops worker)
- dev.302b seen (view 37): good. Tyres violet (the wheel mask) but the rims' faces red / blue (not in the mask): those still had
  no droplets or drops along the ray.
- The arch strip (drops sitting in a row on its lip): on a surface that faces down the sim took off the weight's normal
  part, so almost no push was left and the drop held. ps_sim now:
  - gAway = (gravity + inertia) . n: over 3x the hold (~2.4 mm under a flat underside) it lets go and falls;
  - the hold is less within 2.5 cm of the body's end or a step in the shape ahead (x(1 - 0.6 edge)), and less where it faces
    down (x(1 - 0.5 gAway/g)): drops run off the strip;
  - a move across a step in the shape (the lip onto the arch liner: 3D jump > 3x the move + 4 mm) counts as the edge;
  - no new drops where the body is not smooth 2.5 cm round (thin strips).
- Falling (the user's item 4): a drop leaving the body (over the edge, or letting go) stays in its slot ~0.7 s as a falling
  one: S.z = -r, S.xy / V.x its car-local place, V.yzw its velocity, S.w its age; it falls by gravity + inertia + air drag
  (D3, k 1.5/s) in the car's frame, gone on the road (y < 3 cm). Every pass that treats S.z <= 0 as empty skips it.
  Drawn by CarDripDraw (carrain.inc; called at RainfallDraw's top, so also when the rain stops) with vs_drip / ps_drip
  (compiled with the carrain shaders, optional): a streak over 1/60 s, a drop wide (a pixel at least, fainter), the scene
  above it bent through it (last frame's mips), a glint on 15 %; hidden behind the scene. Drops under 0.5 mm just vanish.
- PS_Sun: low (car-local y < 0.75), non-paint pixels out of or inside the shape count as a wheel (static droplets): the rim
  faces the mask misses, intakes; no glass is that low.
- Cost: PS_Sun 99 temps, 19088 slots (+19); the drip draw is 32768 instances of 4 vertices, nearly all leave at once
  (not timed yet); ps_sim +2 Surface probes a drop. carrain pieces 10.3 / 8.2 / 10.8 / 4.2 / 4.2 KB. crtest OK incl.
  vs_drip / ps_drip. NewLookCC 100 compiled 0 failed. Installed (the game closed). Backups *.dev302.bak (carrain,
  rainfall, NewLook.hlsl, newlook.cpp: NL_VERSION only).

## 2.2.0-dev.302b (2026-11-27) - drops: no stretched drops on the deck under the wing or on the rims; round on slopes; wheels apart (drops worker, shader only)
- The user's shots in view 37 (a Porsche GT3): long streaks on the deck under the rear wing (blue there), drops on the rim
  running inward (green circle), and drops sitting in a row on a thin strip of the arch above the wheel.
- Cause 1 (the streaks, the rims): the drops live on five projections of the car (top, sides, front, back). The deck
  under the wing is under the wing in the top view, and a rim is recessed in the side view, so PS_Sun took them for the cabin
  seen through glass: it drew the drops where the view ray leaves the shape (the wing's, the arch side's). That point moves
  fast along the ray, so the drops came out as long streaks. Now: painted pixels (PaintHere) under another part get
  `occl`: their own surface, beads/mist only, no atlas drops, rivulets, trail or far density (view 37: brown). The same in
  SsrApplyAt (CarDropAt has a new `occl` argument). Real glass (non-paint) is unchanged.
- Cause 2 (slopes): a circle on the projection plane becomes an ellipse on a surface leaning away from it (up to ~55 deg:
  x1.7). New DropMetricSet / DropMetric: the drop offset measured on the surface (o + g (g.o) (1/cos - 1)) in PS_Sun,
  CarDropAt and RivuletAt; the cap's tilt direction is projected onto the surface (it was in the face's plane).
- Wheels (WheelHere: the car mask's negative part, this surface): no simulated drops. WheelBeadAt: static procedural
  droplets fixed on the wheel (Bead): rims (metal by the specular) 4.2 mm cells, density 0.5; tyres only on the sidewalls,
  3.2 mm, 0.22; none on the tread. x the ground wetness (RN2.x) x CarRainDrops / 0.7. They fade out when the car moves
  (still = 1 - smoothstep(3 .. 15 mm per frame), from RC[0] - RP[0]). View 37: wheels violet.
- Not done yet (next): the arch strip (the sim: drops on a surface facing down stand still), detaching and falling at the
  edge, the running drop's look.
- Cost: PS_Sun 99 temps (as before), 18873 -> 19069 slots (+1 %); SSRApply 4703 -> 4883. NewLook.asi unchanged; installed
  together with dev.302 (the menu's background install copies src\NewLook.hlsl and runs NewLookCC). Backup
  NewLook.hlsl.dev301.bak.

## 2.2.0-dev.302 (2026-11-27) - the menu's bottom: only FPS / GPU frame / mod GPU / mod CPU (menu worker)
- The user: no debug info at the bottom. Kept: ProfText's first line (FPS, GPU frame, mod GPU, mod CPU) and an HLSL
  compile error. Hidden unless ini [NewLook] MenuDebugInfo=1 (read by LoadIni, Shift+P reloads): the passes' GPU times,
  the lamps / bench / lamp shadow maps / weather / hitches / "skipped" lines, and the quick bench's summary (shown while
  a bench runs). Nothing deleted.
- dev.301 was built but never installed (the game ran): this build carries it. Backups newlook.cpp / menu.inc .dev301.bak.

## 2.2.0-dev.301 (2026-11-27) - the menu's keys held back from the game; PHOTO opens again (menu worker)
- The user: with the menu open, I (menu up) also started / stopped the car's engine (NFS13 has no rebind for it). New
  menukeys.inc: while the menu shows (g_overlay, our window in front) the keys in ini [NewLook] MenuBlockKeys (default
  IOKLJUH) do not reach the game. dinput8's keyboard vtable (A and W, patched at the first frame: GetDeviceState zeroes
  them, GetDeviceData drops their presses, releases kept) plus the game window's procedure (WM_KEYDOWN / WM_CHAR of
  them). Our keys come from GetAsyncKeyState, not touched. Log: "menu keys: DirectInput keyboard A/W hooked", "window
  .. procedure wrapped", and at each menu close how many presses were held back by which path (tells which the game
  reads; if all stay 0 and I still reaches the game, the game reads it another way).
- PHOTO "won't open": menu.inc g_order[512] (the menu's list of rows): the advanced view has 6 + 470 section rows + 100
  DroneCam ones = 576, so DroneCam's tail and the whole PHOTO group were cut off (its header drawn, no rows: Shift+O
  stayed on DC_Enabled in the log). Now kOrderMax 1024.

## 2.2.0-dev.300 (2026-11-25) - a traffic car seen through a pole at night: the car masks only where they are the surface
- The user's shot (evening, lamp-lit street): a traffic car's faint outline and darker body through a concrete pole, and
  in the wet road's reflection of it. The car mask (t120) and the paint mask (t93) keep a car drawn before what later
  covered it; several readers took the mask alone: BakeModeAt (a car pixel: no bake, every lamp live: the pole lit
  otherwise in the car's shape), LampRestAt's meCar / kindK (half-size lamps: the pole's pixels upsampled as the car's
  kind: its edges), LampCarFull's lampAll, LampVis' carHit, and PS_SunMask's paint (dev.228, every car's paint).
- New CarMaskAt(uv): the mask only where its depth is that uv's surface (1 % + 3 cm, as CarHere), by the view ray
  (MaskViewSet at the top of PS_Sun, LampFullMain, LampsMain, PS_BakePre: t1 affine in uv); other passes as before.
  PS_SunMask checks the paint's depth against the ray. Left alone: StarCar glints, PS_SurfScan, CarBlk tiles, NSmooth.
- PS_Sun 95 -> 99 temps (+12 KB). Backups *.dev299.bak.
- Also in this build (the carlights worker): no traffic lights on the player's own (modded) car. The user: "Car light"
  goes crazy on custom models (the modded Porsche: VEHICLES\VEH_1085007_HI/LO.BNDL, 2024-12-18, 8.6 MB vs ~4 MB stock:
  Porsche_911CarreraS_2012 with a Targa 4S body, roll cage, own coronas; the user's car in the 02:34 capture).
  carlights.inc takes every main-view draw with the damage VS and no bones for a traffic car (2 head + 2 tail lamps);
  the player's car is told apart only by its bones VS. A modded car drawing some parts with the traffic's shader got a
  "traffic car" on top of it (lamps on / round it, jumping with animated parts and at speed: the read-back is 2+ frames
  late), and its matrices went to the lamp-fix list (real traffic lights nearby could snap to it). Now CarAfterDraw
  reads the draw's matrix (WeCbNow) and skips it if it sits inside the player's car (rain.inc CarOnPlayer: g_playerMat
  carried on to now, |x| < 1.3, |z| < 2.8, |dy| < 2 m). Log: the first skip ("traffic lights: a traffic-shader draw on
  the player's own car ...") and in "car meshes:" "traffic draws on the player's car skipped N of M checked (K not
  checkable)". Backups carlights.inc / rain.inc .dev299.bak.
- Seen, open: every car "with bounds 0" in the 15:xx log; many "car mesh" bounds read +-10 m (garbage), so all traffic
  uses the default light places and NewLook_carlights.txt's per-model fixes never match.

## 2.2.0-dev.299 (2026-11-25) - paint: the flakes by the colour's brightness (a dark finish was lit beige); paint log line
- The open "paint / finish / PaintModel change nothing, sparks with any colour": the code path is intact (cb P46/P47 the
  same in both structs, 605-610 wired, water.inc's shaders compile (offline D3DCompile), NewLookCC 100/100, dev.298 was
  installed (03:07); the only later log is a 13:43 start that died in RTSSHooks.dll, no paint lines). The cause is in the
  look: the user's 02:34 capture (black finish): 12_albedo black, 02_with_mod a beige car full of sparks, black only in
  shadow. PaintNewLobes' flake F0 = albedo / max(albedo) x lerp(0.5, 0.9, ..): the hue only, at least 0.5, so black,
  grey and white paint all wore the same bright metal sheen in the sun (only the hue showed): "the colour does nothing",
  "sparks whatever the colour". Now x lerp(0.08, 1, saturate(max(albedo) x 3)): colours from ~0.33 linear as before,
  dark ones dark flakes, a few sparks (lamps too: LampSpecK uses it).
- water.inc: the 900-frame "paint mask" log line now also gives the player's paint draws, the finish-colour draws,
  PaintModel, PaintFinish and the paint shaders found (if PaintModel still seems dead, this says whether the player's
  car was found at all).
- Closed (the user): the paint "not changing" was the car's mapping being reset in game, not the mod. The flakes'
  brightness change stays.
- PaintSoft (198, "Car paint: metallic sheen") marked changed (ring, dev.299). sections.inc STREET LAMPS 86 (dev.298's
  pending fix) is in this build. Backups *.dev298.bak.

## 2.2.0-dev.298 (2026-11-25) - new paint: no broad PBR sun highlight on it; tools: ARCHITECTURE.md, tools/nlmap.py
- The user: with a colour finish the sparks gone. PS_Sun's broad PBR sun specular (by the specular target: the game's
  red F0, with a finish the new colour's) lay over the new paint too (the glow). Now off where PaintNewHere (pNewS),
  its diffuse under F0 0.04. Relief (relStr) never on paint.
- Open: the user says the paint and finish stopped changing (since dev.296?): not found in code or log; asked for checks.
- Not built yet (next build): sections.inc STREET LAMPS count 82 -> 86 (4 settings were hidden: found by nlmap check).
- New: _NFSLight/ARCHITECTURE.md (the stable map), tools/nlmap.py (param/slots/func/tex/check/next), and shstat.py,
  crtest.py and install_on_close2.ps1 copied into tools/.

## 2.2.0-dev.297 (2026-11-25) - paint: the metallic glow apart from the sparks; dev.296's sparse sparks a choice
- dev.296 seen: sparse sparks worse (along the car), the problem is the glow: the flakes' even sheen swamps the sparks in
  the light (the user's reference: dense bright sparks on a darker base, a small highlight).
- PaintNewLobes' flake lobe x (lerp(1, PaintGlow, z) + z x spk): the even part x PaintGlow (610, 0.3), the sparks on top.
- FlakeSparkle dense (PaintFlakeSparse 609 = 0, default): (k/lam)^2 / (1 + 1/lam) (mean 1, more contrast); 1: dev.296's
  exp2(-6 z) density. New cb row P47 (x 609, y 610), both structs.
- The user: the "negative" was the car's shadow on a matching texture, not a bug.

## 2.2.0-dev.296 (2026-11-25) - paint: the finish's specular colour, sparks in a bright highlight, no peel at grazing in rays
- The user's Shift+U (02:21, black finish): 20_specular red on the body (the game's metallic paint keeps its colour in the
  specular target): the game's sun pass lit a red highlight (03), the finish only set the albedo. Now PS_PaintColour(N)
  writes the specular too (max(linear new colour x 0.35, 0.04), the same a); its slot found as FolSlot(rt, 4, g_air.spec)
  (logged "paint finish: the specular target is slot N"), a blend per slot (g_paintSpecBl).
- 02_with_mod: black stepped patches along the door's top: PS_SSR's peeled normal at a grazing view sent rays under the
  surface (the car hit itself). The peel there x saturate((n.v - 0.2) x 4).
- Sparks unseen in a blown highlight (~3 flakes a pixel: an even sheen): dens x exp2(-6 PaintFlakes) (sparser, brighter;
  the same mean).

## 2.2.0-dev.295 (2026-11-25) - paint: peel size, not through things in front, night reflections under the deck
- dev.294 seen: sides and lamps right. Peel too coarse; at night under a storm the paint's reflections nearly gone; the
  car seen through a board in front (flakes + darkening); black finish shows some red; very bright parts "negative";
  the sun's flakes seemed gone (one shot, a blown-out highlight).
- PaintNewHere(uv, t1, dist): the mask's depth must be this pixel's surface (as PaintAt): the see-through.
- PaintPeelSize (608, P37.w, mm, 3): PeelN's base wavelength; PeelFade at half of it. P37 now filled in the main cb too.
- CcMake: the deck's darkening x g_lampDayF (by day only; the night city in the cube is lamp-lit).
- Open: black finish's red (RT1 alpha by the paint's diffuse texture? or the specular target's tint); the "negative".

## 2.2.0-dev.294 (2026-11-25) - new paint: the lamps' coat and flakes, a visible orange peel, darker sides under the deck
- dev.293 seen: the paint works, sparkle right by day. But: under a street lamp a flat matte film, no flakes (the lamps
  used the game's broad PBR highlight); orange peel unseen (2.5 mm waves faded at > 1-2 mm a pixel, 0.1 deg slopes);
  the sides still lit under the deck (PaintVolume up helps a little).
- PaintNewSet (PS_Sun before the lamps; LampFullMain) keeps the pixel's state in statics (gPN, local pos, axes, peeled
  normal, coat a); PaintNewLobes(n, V, l, albedo) = coat + flakes per unit irradiance; LampSpecK replaces the PBR lamp
  highlight in LampOne, LampShadeX, BakeShade (the half-size rest pass keeps the game's: gPN 0 there). The sun uses it too.
- PeelN: 6 mm base (4.4, 8.2, 3.1 mm), slope 0.008 x amt, fade at 3 mm a pixel; also in PS_SSR's normal (wavy reflections).
- PaintDeckSides (607, P42.w, 0.7): K x lerp(1, 0.12 + 0.88 up^1.5, deck x it) on all paint (side 0.43, sills 0.12).

## 2.2.0-dev.293 (2026-11-25) - PaintModel: the paint mask drawn for it
- dev.292 seen: no change at all. The user's ini: CarPaintReflections 0, CarOvercast 0, PaintFinish 0: PaintAfterDraw
  (water.inc) returned at once, no paint mask (the log had no "paint mask" line): PaintNewHere never true, the game's
  reflection never taken out. Now PaintModel > 0.5 also draws it.

## 2.2.0-dev.292 (2026-11-25) - car paint: a two-layer model (clear coat + metallic flakes)
- Why: the sides' sheen under overcast was the game's RT3 reflection plus ours on top (two reflections), and the matte
  look in the sun was the broad 0.22 coat lobe. The user asked for paint as in Unbound: flakes, a grainy highlight edge.
- PaintModel (605, P46.z, default 1, the player's car only, P37.x < 5.5): water.inc zeroes the game's reflection (RT3 rgb,
  blend factor 0, the matte blend; gloss RT0.a kept); PaintAt returns 1 for it (our SSR at the coat's full Fresnel);
  SsrApply: o.k *= 1 - F*vis (the colour under the coat). PS_Sun: one sharp coat glint (GGX a = lerp(0.12, 0.02,
  PaintClearCoat), widened by the normal's ddx/ddy) on an orange-peel normal (PaintPeel 606, P46.w: 4 plane waves ~2.5 mm
  in car-local space, faded when a pixel > 1-2 mm), no broad sheen, no CarCoatSky; flakes: GGX a 0.3 tinted by the colour
  x PaintSoft (now "metallic sheen") x sparkle (PaintFlakes): a Poisson count of flakes (2.8e8 /m^2 x D(h) x the bucket
  0.03 rad^2) per car-local footprint cell (two LODs), half vector in buckets: count / expected, cap 80.
- Params 197-199 relabelled and moved into the reflections section (kParamVer 292, changed); 605, 606 new. Section 46.
- Not seen yet in game. Revert: PaintModel 0. Backups *.dev291.bak.

## 2.2.0-dev.291 (2026-11-25) - the car's cube: all but its sky darker under the deck
- dev.290 seen: the glass drops fine now; the sides still lit even at CarCubeGroundDeck 0.1. The log: our cube made and
  bound (one game cube, kept). The user's Shift+U (00:53): mod/game door 0.63, wheel 0.63, ground 0.38; the additive
  buffer shows a grey sheen on the doors: our paint reflection (SsrApply), whose off-screen misses read the car cube
  (CarCubeMiss 1): the sides mirror the cube's buildings, lit by the game as on a clear day (only its sky is ours).
- CcMake's shader: geometry = below the horizon, or (with our sky probe, t1, its mip as big as the cube's: m + log2(64 /
  512)) where the cube differs from the probe by > 0.15..0.4 of the probe's brightness; geometry x the factor, sky kept.
  Without the probe: up to a little above the horizon. cb 32 bytes.
- If still lit: CarCubeMiss 0 tells whether it is the cube at all.

## 2.2.0-dev.290 (2026-11-25) - the car's cube under the deck; glass glints through the clouds
- dev.289 seen: with CarOvercast off the car is darker, but its sides still lit; the glass drops still white.
- The user's Shift+U cube (carcube_0..5): the game draws the car's cube with its clear day's light: the ground (bricks,
  face 3 -Y) mean ~107 vs its grey sky (face 2 +Y) ~60. The doors mirror it at a grazing view: lit from below, bricks in
  them. New skyrefl.inc CcMake: while the deck is on (SkyDeck > 0.01), once a frame at the first car draw (CrBefore, the
  game's cube kept), our R16G16B16A16 cube copy, each mip of each face sampled from the game's own mip, below the horizon
  (smoothstep -0.1 .. 0.03 of y) x lerp(1, CarCubeGroundDeck (604, 0.4), deck); bound in its slot (CrAfter restores) and
  as g_carCubeSrv (our reflections' misses, t92). Full state saved/restored. Logs "car cube under the deck: ours ...".
- PS_CarGlass: the sun's colour x CloudShadow x lerp(1, SK12.x, SunDeck()): it glinted on every drop under an overcast
  sky (no cloud factor there, unlike PS_Sun's Fc).
- Not seen in game yet.

## 2.2.0-dev.289 (2026-11-25) - glass drops dimmer; the car bright under an overcast sky
- dev.288 seen: better. On the glass the drops lit up under an overcast sky. PS_CarGlass: unresolved sky 0.05 at any
  angle (was 0.08 + 0.2 grazing), the light round it x 0.04 (was 0.12), skyS 0.4.
- "Dark wheels, bright paint" (the user's Shift+U, 00:36): mod/game brightness ground 0.40, wheel 0.40, door 0.57
  (and paler). Cause: CarOvercast = 1 (dev.95/109: the paint keeps its sky light under the deck, by the paint mask;
  wheels, tyres, trim get the deck ratio as the world). Not changed in code: asked the user to try CarOvercast ~0.4-0.6.

## 2.2.0-dev.288 (2026-11-25) - drops: dimmer, seen in reflections
- dev.287 seen: much better; still too bright; in a strong reflection / at a grazing view / in a bright highlight the drops
  were gone.
- Cause: the drop added the sky x (0.1 + 0.18 grazing) in PS_Sun and in SSRApply mirrored the paint's own reflection
  (r x (0.15 + 1.4 Fresnel)): both rose with the paint's reflection, the same picture, no contrast.
- PS_Sun: unresolved sky 0.06 + up 0.03 at any angle; skyS 0.4 (was 0.6); the lens' ambient 0.15 (was 0.35).
- SSRApply: the drop mirrors its own normal's way (sky above, dark below, the paint's reflection only on its flat top
  x < 0.15..0.5) x its Fresnel; under a pixel ~4 % sky + 3 % of the reflection: darker specks in a bright reflection.
  CarDropAt's rivulet ridge 0.6 (as PS_Sun).
- Not seen in game yet.

## 2.2.0-dev.287 (2026-11-25) - drops and rivulets: the look, pass 1
- dev.286 seen: the paths good; the look not: paths too strong, drops and paths glowing, paths straight sticks with fir-tree
  spurs, a stick through a running drop. The model's render had no bright line at all: a path there is a lane cleared of
  drops plus a faint film.
- RivuletAt: each texel's line ran +-2.5 texels (1 cm) from its nearest point (spurs at kinks, a stick ahead of the drop).
  Now +-0.8 texel, and one-sided where the texel centre lies past the path's end (nearest point not perpendicular: |along|
  > 0.15 texel): round ends. True width (DropFarR made far rivulets thick white sticks).
- Shading (PS_Sun, PS_CarGlass): a rivulet's ridge 0.6 (~37 deg, was 0.78); its unresolved average a film (sky x 0.25,
  paint x 0.88). The sun's glint: resolved cap 16 (was 40); unresolved only on 1 drop in 8 (WetHash of its centre), the
  rest x 0.04; cap 12. Drops' sky average 0.1 / 0.05 (was 0.12 / 0.06). The glow was the bloom of 40x-sun pixels on
  every drop.
- Not seen in game yet.

## 2.2.0-dev.286 (2026-11-25) - drops: a course of their own (side steps)
- dev.285 seen: on the car the paths' turns were too fine, the runs looked straight; the user asked for a larger "grid".
- Model, 300 x 450 mm plate: scaling the paint's pin field x3 / x5 (f1-f3) changed nothing visible. A per-drop slowly
  changing heading did: by time (g1-g3) gave long diagonals crossing in X; by the way come (h1-h3: a new choice every N mm,
  noise^3, so mostly straight down with now and then a jog) gave staircase runs. Picked h1 (0.8 rad, 8 mm, ^3).
- Shader (carrain.inc ps_sim wander, after the pull): fd rotated by 0.8 rad x CarDropsCourse x clamp((VN(p/step + per-drop
  offset) x2 - 1) x 1.6)^3; moving drops only. A 2-D value noise over the face, its own per drop (stateless).
- New params 602 CarDropsCourse (1, 0..2, D11.y), 603 CarDropsCourseStep (10 mm, 2..30, D11.z). The prepared
  CarDropsPathScale (pin field scale) was dropped: the model showed no effect.
- Not seen in game yet.

## 2.2.0-dev.285 (2026-11-24) - drop paths from an offline model
- dev.284 seen: still a dense web of straight vertical lines; the user sketched how drops should run (pairs pulled
  together within ~3 cm and running on as one, random side steps, anchors with jumps between) and asked for a model on a
  vertical plate first, compared with their window photos.
- Model: scratchpad rivsim/sim.py (numba; 150 x 250 mm, 0.25 mm wet map, 1/60 s). Found: (a) a flutter that also starts
  drops makes a web; a small start kick (0.25) + a larger direction flutter (0.6) gives wavy, kinked, merging (Y) rivulets
  like the photos, ~20 per 15 cm; (b) the pull to near drops (12 mm, x0.8) + "front in another drop: hold x 0.1" give the
  joins; (c) a wide wet map (0.45 r) makes everything run: the wet path must be narrow (0.25 r).
- Port (carrain.inc ps_sim wander branch): the pull from the grid's 3 x 3 cells; a 9-bit mask of probe ways whose front
  lies in another drop (angle interval per neighbour); 9 ways (+-20 deg steps x CarDropsWander); start kick / direction
  flutter (triangular noise from Rnd); held when no way wins with the kick. FrontWet: the channel map only (the 4 mm trail
  map dropped), its edge 0.3 r; the channel half width 0.3 r (was 0.5) x CarRivuletWidth; pinning spots x3 (was 1.4).
- Compile OK (carrain pieces split: MSVC literal limit), build OK, installed. Untested in game.

## 2.2.0-dev.284 (2026-11-24) - drops: jerks, no grid, sun glints
- dev.283 seen (7 screens): drops still slide down at a steady speed ("oil on a pan"), a steady grid in the fine drops on
  the hood, in the sun the drops unseen (and the paint looks matte in the sun, glossy in the shade: not looked at yet).
- Oil: ps_sim's water balance gained more on a fresh path (swept fine droplets, 1.2e-5 x rain) than it lost (4e-6): a
  running drop grew. Now a run on a dry path loses 2.5e-5 x CarDropsLeave (601, D11.x; x (1 - 0.85 wet)); the sweep-up
  less on a recent old track. A drop just over its hold shrinks within a few cm, stops, the rain fills it, it goes again.
- Grid: (1) the atlas kept one drop per 4 mm texel (the nearest): the fine drops sat on a jittered grid. Now R16G16
  (g_crAtlasRG at t73): the nearest (MRT with the R16 copy) + the next nearest (ps_atlas2: depth again, not the texel's
  nearest; reads the R16 at t10); PS_Sun / CarDropAt / CarGlass loop 8 (2 x 2 texels x 2). (2) Pin(): its noises axis-
  aligned and the spots on the value noise's lattice: lattices rotated, spots = jittered points (3 mm cells), + 3 cm patches.
- Sun: the sub-pixel drops' sun glint in PS_Sun's aAdd had been inside a comment since dev.94 (mid-line comment #4). And
  the resolved glint (a = 0.04) was ~0.1 px: point-sampled, missed. Now a = 0.028 widened by the normal's turn across the
  pixel at its peak brightness (a pixel-wide sparkle); the sub-pixel one: the peak x (1.5 / fw)^2. Same in PS_CarGlass.
- Compile: PS_Sun / SSRApply / CarGlass OK, carrain incl. ps_atlas2 OK, NewLookCC 100 compiled 0 failed. Untested in game.

## 2.2.0-dev.283 (2026-11-24) - rain on the car: rivulets and drops that find their way
- The user (a photo of a windscreen in today's rain): a drop holds, is pulled by its weight and the car's acceleration,
  breaks loose sideways, a little down, finds where it holds less, stops, breaks loose again; the channels stay and later
  drops run in them, but not all (no web). Unbound studied first (learning only): texture/normal-map drops and streaks.
- Sim (carrain.inc ps_sim, CarDropsWander 599 = D10.z; 0 = the old code): the contact line's weakest way. 7 ways round
  the push (0, +-25, +-50, +-75 deg x it), each judged a radius ahead: push along it less the hold there (Pin x (1 - 0.75
  x FrontWet)); a running drop keeps its way a little; held while none wins; the running hold 0.55..0.85 (hysteresis).
- Channel map g_crChan (RGBA8 2000x2250, 18 MB, atlas texels): nearest path point (offset/5+0.5), way (angle/pi), half
  width (texels; MAX). Written by vs_drop mode 2 + ps_chan (depth: the nearest path); dried by ps_dry (alpha REV_SUBTRACT
  by blend factor; CarRivuletLife 598 s per 1 mm half width). ps_sim reads it at t9 (FrontWet: drops follow rivulets).
- Shading: NewLook.hlsl RivuletAt (t103, shared with tCamOld: all 128 slots taken; bound by CarRivBind right before
  PS_Sun, the lamp pass clears t103) in PS_Sun (after drops, before beads), CarDropAt (SSRApply) and PS_CarGlass: a water
  ridge with the drop's shading, edge slope ~50 deg (caK 0.78 vs 0.985). CarRivulets 597 (P46.y), CarRivuletWidth 600
  (D10.w, x half the drop's radius).
- sections.inc RAIN EFFECTS: na was 28 of 31 entries (207, 476, 477 hidden): now 35.
- Compile: PS_Sun / SSRApply / CarGlass ps_4_1 OK, carrain ps_4_0/vs_4_0 OK, NewLookCC 100 compiled 0 failed. Untested
  in game.

## 2.2.0-dev.282 (2026-11-24) - the ground map settles (the low-ground puddles no longer breathe)
- dev.281 seen (2 screens, view 27: no red): the low-ground puddles "breathe" in the same places, wetter then drier
  (not pixel noise). Not RainOpen: the ground map (dev.279). Its scatter kept each frame's LOWEST point a texel got,
  and the keep went a quarter of the way to it: every frame another quarter of the pixels (the corner turning) fell
  in a texel, its lowest one moved with the depth's noise (a cm or two; at a kerb's edge road or kerb), and the mean
  round it with it: lg = dh / 8 cm moved by 0.1-0.25.
- Now: the scatter adds (h, 1) (ADD blend, R32G32F: the texel's mean this frame); the keep holds (height, weight):
  the weighted mean of all its points so far, the weight up to 64 (it settles, then holds); lower by 12 cm+ (was 8)
  taken anew, higher by 15 cm+ kept as before.

## 2.2.0-dev.281 (2026-11-24) - wet / dry under roofs: soft edges, no false dry slivers
- The user (view 27, 3 screens): small false "dry under a roof" spots (a red band across an open road, slivers along
  walls) and the wet / dry edge in coarse squares; wanted a gradient.
- Causes (RainOpen, dev.215): every one of its 19 samples point-sampled the 0.5 m rain map (the centre's weight 2.5 of
  7.6: its texel's square showed); and one mean of all: an open point beside a wall or under a thin thing filling a
  texel (a wire, a cable, a sign's arm) took the high ground round it as its roof.
- Now: RainOpenPt tests a point as the bilinear filter would (its 4 texels each tested, the results blended: 4 Loads;
  Gather first: the gloss shaders are ps_4_0: 21 failed in NewLookCC, fixed before the game ran); c = the point's own
  cover (it + 4 points 0.35 m round, ~0.7 m soft edge), o = the blown-in rain (rings 0.9 / 2 / 3.5 m as before);
  open = max(c, o): an open point stays wet beside walls and under thin things, a roofed one still gets wet near its
  edge. The rings turned by a smooth noise of the place (was a hash per point: grain). 23 points x 4 loads.
- Trees still keep the ground under their crowns dry (a roof in the rain map).

## 2.2.0-dev.280 (2026-11-24) - the grass back with the ground map on
- dev.279 seen: the puddles fine ("всё супер"), but no grass with the map on. GroundMapDraw (inside GrassDraw, before
  the blades) bound its constants at VS / PS b0 and left them: the blades read ours as GrassF. Now b0 (VS and PS) is
  saved and put back. No shader change.

## 2.2.0-dev.279 (2026-11-24) - PuddleLowGround from a ground height map (ground.inc)
- dev.278 seen: the bands curved; the puddles went when traffic passed beside them (the screen's way knows only the
  ground seen this frame; a sample hidden by a car is dropped). The user: "why not as the ordinary puddles?" - asked
  for a map with memory.
- ground.inc (new, included after grass.inc; GroundMapDraw called from GrassDraw after the lawns' map, its state put
  back by GrassDraw):
  1) scatter (vs_4_0 points, every 4th pixel each way, the corner over 16 frames): ground seen facing up (G-buffer
     normal y > 0.8), not a car (the car mask t120: water.inc's CarMaskAfterDraw now also runs for GroundOn()), its
     height into g_ghCur 512^2 R32F (0.25 m, 128 m round the camera, corner snapped to 4 m), MIN blend (fallback: the
     last point if R32F is not blendable; logged);
  2) keep (g_gh[2] R32G32F, swapped, moved with the corner): seen now lower by 8 cm+ -> taken, higher by 15 cm+ ->
     kept (a thing on it), else 1/4 of the way; not seen -> kept;
  3) basin map g_gbMap 257 x 256 RGBA32F (0.5 m): x the mean ground within 2.5 m (48 golden-angle samples, even over
     the disc, a sample 8-25 cm off its texel's own ground fading), y the share known, z its own ground, w 1; the last
     column's (256, 0) = its place (corner x, z, 1/extent, 1): self-describing, so the gloss pass (before the map is
     made: the last frame's) and the sun pass read each map right.
- Shaders: LowGroundMap(world, dist, out lg) (t44, the headlights' shadow slot in their own pass; t47-49 were taken by
  SkyBindForSun): lg = (M - pixel y) / 8 cm, x the known share, 0 past 30-50 cm off (a car roof, a deck); used by
  LowGround (Wetness) and GlossFix; the screen's way (dev.277/278) only where no map is bound. Bound in GrassSoftBind.
- GroundOn: on, PuddleLowGround > 0, wetness > 0. Memory ~6 MB. Not timed apart yet (after PR_GRASSMAP's mark).
  PS_WetGlossMul 22 / 1533, PS_Sun 90 / 15195. Untested in game.

## 2.2.0-dev.278 (2026-11-24) - PuddleLowGround: the directions turned by a noise of the place
- dev.277 seen (2 screens): better, still straight bands along a kerb: each of the 12 pairs crosses its straight edge
  at its own fixed distance (r |cos a|): 12 steps, each a straight line parallel to it.
- LgJit(world): the set turned 0-60 deg and its radii x0.8-1.2 by WetNoise of the place (1.7 m / 2.3 m, smooth, fixed
  in the world: no flicker): the steps' distances wander, the bands' edges curve. PS_WetGlossMul 22 temps / 1438.
  LowGround takes world (Wetness's). Untested in game.

## 2.2.0-dev.277 (2026-11-24) - PuddleLowGround: samples in world directions, weighted (no ghost copies, no layers)
- The user (5 screens): the low-ground puddles made shifted copies of a car's / a bag's silhouette round it, changed
  with the camera, and at a kerb lay in layers of rectangles.
- Cause (dev.14-15): 4 sample pairs along the screen's axes and diagonals, the radius in pixels from the pixel's
  WIDTH (2.5 m): on ground seen at a slant the screen's up-down reached much further (camera-dependent); anything up
  to 0.5 m high counted as ground (a car's sills, a bag): its silhouette a "rim" 4 ways = the copies; a kerb's step
  crossed by 4 pairs at 4 distances, and a pair dropping out made the mean jump = the layers.
- Now (LowGround for our passes, GlossFix for the game's gloss: the same maths, LgDir / LgW / LgPair / LgOf): 12
  pairs in fixed world directions on the point's level, every 15 deg, 2.5 m and 1.25 m in turn; each place projected
  (our pass: the view ray's affine form solved by Cramer's rule; the dome pass: its view-projection rows) and the
  depth read there. A sample's weight: height 8-25 cm fading (a kerb ~0.7, a car / wall 0), and 0 where the screen
  shows something else in front (its place off the asked one by 35-60 % of the radius); a pair = both; the result
  fades with fewer than 3 pairs' weight. The 12 directions a [loop] (unrolled: PS_Sun +1000 slots); PS_WetGlossMul
  21 temps / 1372 slots (was 16 / 1475). 24 depth reads a pixel where it runs (was 8): cost to be seen.
- Untested in game.

## 2.2.0-dev.276 (2026-11-24) - the loop-cap tests out again; the lamp cost study's end
- dev.275 measured (downtown; NB the user's LampResolution was 0 = FULL: one pass PS_Lamps 5.5 ms, glow 1280x720 1.38 ms,
  lamps 7.5 ms in all; "at half res" saves 4.1-4.3): no lamp loop +0.93, at most 2 lamps +0.42, at most 8 +0.08: the
  lamps' count is not the cost (the loop ~0.9 of 5.5); the rest is per pixel (the 4 strongest's shadows; shadow maps
  +2.56). Lamps per tile (view 49): 13-17 on average, the most ~50-99; cones off vs on ~13.6 vs 13.1 (log one copy
  behind then: fixed). Glow at a quarter +0.96 at full res. So: tiles 16x16, more cones, the bake for the count: dropped.
- PerfTest 25-27 and their profile items removed (PS_LampsA back to 57 temps); view 49 kept; TileStats logs the cones'
  state of its copy.
- dev.275 at HALF (the user's second bench): lamps 2.88 ms ours (A 1.10, full size 0.72, glow 0.38, B 0.12, pre-pass
  0.12, tiles 0.16). The 4 strongest's soft shadows + rays ~0 at half (test 7 -0.15, no ray -0.09, B 0.12 ms): no
  longer a target. Shadow maps +0.47 (A +0.53, glow +0.10; the faces' drawing ~0, the shadow pass timer unmoved).
- dev.276, the user's own A/B of LampShadowMaps: full res 1.86 ms, half 0.25 ms. The maps' cost scales with the lamp
  pixels: per-pixel map reads, NOT a write->read depth transition (a hypothesis of mine, which would not scale) - no
  dev.277 tests. dev.275's +0.47 at half likely grew with the PerfTest 25-27 code in A's loop. At half 0.25 ms: left as is.

## 2.2.0-dev.275 (2026-11-24) - what the lamp loop costs: view 49 (lamps per tile), PerfTest 25-27
- dev.274's profile (downtown): no gain anywhere: cones +0.53 (+-0.25) but pass A unchanged (the sky draw's noise);
  cars at full size +0.35 (full size -0.26); the strongest's shadow at half -0.01 (full size -0.17, A / B +0.15);
  glow at a quarter: its pass 0.43 -> 0.20, lost in the frame's noise (and light through thin objects: the user keeps
  half). Pass A at full res 3.3 ms against 1.9 at half (4x the pixels): most of A is not per pixel / per lamp?
- The user: the plaza dimming when walking away = LampFullCount 16 (simplified lamps: hard map shadow, not in B); they
  note the half-res lamp light comes out brighter than the simplified one, so the switch shows (TODO).
- View 49 (U, light): lamps per screen tile (C / D, LampShade's set), blue 1 .. red 63+, the tile grid; NewLook.log
  every 2 s while on: "lamps per tile (cones on/off): ... average, the most, a histogram" (TileStats: staging copy).
- PerfTest 25 / 26 / 27 (profile items "test: lamps: at most 8 / 2 lamps a pixel", "no lamp loop"; picture wrong):
  LampShadeX's loop capped after the range check. Costs PS_LampsA 1 temp (57 -> 58): take it out after the measures.

## 2.2.0-dev.274 (2026-11-24) - lamp tiles cut by spot cones; glow at a quarter; the strongest's shadow from half size
- dev.273's profile, downtown (lamps 4.5 ms): A 1.93, full size before the sun 1.44 (the strongest ~0.35, the fallback
  ~0.27, the rest ~0.8: likely the cars' every lamp at full size, LampCarFull), B 0.57, glow 0.41, tiles ~0.18.
- LampTileCone (594, on): PS_Tiles drops a spot from a tile's C / D set (the surfaces' lamps) when the sphere round the
  tile's surfaces (corner rays x nearest / furthest) lies outside its cone (axis LampD.xyz / |d|, cosine w / |d|, as
  LampWindow; a sign's cone tip set back by half diagonal / tan); the dot (A / B) and the glow (E / F) untouched. Exact.
  PS_Tiles 974 -> 1347 slots (LampD, LampA loaded 8 at a time).
- LampGlowQuarter (595, off): the glow target (g_lampGQ) 1 / gd of the lamp light, gd 2 -> 4 (EnsureLampLT(w, h, gd)).
  Note: the user's LampGlowEvery is 1 (default 2: half its cost).
- LampBestHalf (596, off; 1 not on glossy (gloss exponent > 256 keeps full size), 2 everywhere): PS_LampsB works the
  strongest's shadow out whole (bestWhole off) and flags B.x + 0.25; LampRestAt averages B.z over the lamp's texels
  (gRestVis) and LampSurfAt takes it when all are flagged (gRestHalf): no LampShadowAt at full size. The light stays
  full size. LampMisc5.x (a new float4 at the LampCB's end).
- Profile items (lamps): "cars at full size" (589), "tiles cut by spot cones", "glow at a quarter (now half)", "strongest's
  shadow at half size" (alt 1: + = saves).
- NewLookCC 100 compiled, 0 failed. Not yet seen in game.

## 2.2.0-dev.273 (2026-11-24) - the one lamp B pass again by default; the light pass's A and B timed apart
- dev.271's split (B1 maps / stencil mark / B2 rays) measured a wash (dev.272, below): PS_LampsB in one pass by default
  again, as dev.270. All the split's code kept (HLSL entries, EnsureRaySplit, EnsureCarBlk, the mark, the tint): it runs
  for PerfTest 24 (the bench test is now "test: lamps: shadow maps / rays apart (the dev.271 split)": a + = the split
  costs that much more) and for LampPenTiles 2 / view 48 (only the split knows which pixels cast which ray).
- GPU timers PR_LPA, PR_LPB (newlook.cpp, kProfNames): the light pass's A (every lamp's light, PS_LampsA) and B (the 4
  strongest's shadows) apart; the pass profile's leaves: "lamps: light pass A", "... B", "... the rest (bake pre-pass)"
  (kPpLeafMod 35, kPpLeafN_ 37). In the timing line every 10 s too.
- Installed (the game closed); the shaders unchanged (no NewLookCC).

## 2.2.0-dev.272 (2026-11-24) - the split's bench test found by ProfileOnly; PerfTest to 30
- The user's pass profile (ProfileOnly = lamps) had no dev.271 test: its name "lamp shadows: ..." did not start with
  "lamps" (PpSec maps PerfTest's items by that prefix): now "test: lamps: shadow maps and rays in one pass, as dev.270".
- PerfTest's max 10 -> 30 (hidden; the ini + Shift+P can set 23 / 24 for a by-eye A/B).
- That profile (one spot, night): test 23 (dev.268's gather) +0.67 ms (+-0.24); screen-space shadows off -0.34 (+-0.25);
  test 8 (no screen ray) -0.50 (+-0.31); lamps (all) 4.0 ms of the frame.
- dev.272 measured (user, pass profile, lamps only, 3 spots; as set = the split, off = one pass): our passes downtown
  -0.29 (+-0.17), tunnel +0.17 (+-0.11), street +0.20 (+-0.11: the light pass +0.18); frame +0.05 / +0.32 / +0.07.
  The split is a wash: its fixed costs (B1's RGBA32F out, the mark pass, B2's inputs read again, the car blocks) ~ what
  the rays' registers cost B. The rays themselves: 0.2-0.7 ms in all (screen-space shadows off). Picture: no change (user).

## 2.2.0-dev.271 (2026-11-24) - the lamp shader B split: maps everywhere, screen rays under a stencil
- Why: LampPenTiles (dev.270) by the user: penumbra tiles 0-5 % open roads, 10-20 % streets, 30-55 % downtown, up to
  78 % in a tunnel. shstat: PS_LampsB's size is the screen rays (1556 slots / 49 temps; no rays 569 / 36), and the car
  ray (LampCarShadows) runs nearly everywhere within 2 x LampDetailDist.
- HLSL: LampShadowAtC = map vis + LampShadowRay (the ray part, same code); LampRayKind (0 none, 1 car, 2 long, 3 a car
  candidate); CarOnPath: the 8 m segment's screen box against the car mask's blocks (16/128/1024 px, R8; conservative).
  - PS_LampsB1 (39 temps / 607 slots): maps, the result where no ray; tLampMv RGBA32F per lamp: v >= 0 done, -v a ray,
    -v-2 a car candidate, 2 none.
  - PS_LampRayMark (15 / 192): stencil 1 where any ray (candidates tested with CarOnPath), else discard.
  - PS_LampsB2 (37 / 1095): stencil EQUAL 1, depth off; the rays with B1's vis (same picture, mv's -v-2 loses ~2e-7).
  - PS_CarBlk16 / PS_CarBlk8: the blocks from g_carMaskTex (only when the mask is this frame's; else no car rays,
    as LampVis with no mask).
  - PS_LampsB1D (debug: + RGBA16F pen, has, car, long), PS_LampRayTint (red long, yellow car, blue maps only).
- C++: EnsureRaySplit (tLampMv, D24S8, g_dsMark / g_dsRay), EnsureCarBlk; t111-114 saved and restored round the split.
  PerfTest 24 = the one pass (dev.270), bench test "lamp shadows: maps and rays in one pass, as dev.270".
- LampPenTiles (593) 0..2 ("Debug: lamp penumbra / rays"): 2 = the rays tint; view 48 (U, shadows) the same with the
  lamp light x4; the shares of car / long rays in the menu line and NewLook.log ("lamp screen rays (B2):").
- NewLookCC: 100 compiled, 0 failed (120 s). Not yet seen in game.

## 2.2.0-dev.270 (2026-11-24) - the lamp shader's register diet; LampPenTiles (the penumbra's tiles, a debug)
- dev.269 measured by the user (Shift+B x 4 at the area): LampBaked +0.27 .. +0.49 ms in the light pass (~2.1 ms), no
  picture change. area_light.nlb: rest light in 0.9 % of the cells, 1.31 lamps listed a cell: the bake there gives only
  shadow states, the listed lamps stay live; a per-pixel skip pays only for whole 32-pixel groups: no win here (TODO 3.j).
  The bench's FPS drop (74 -> 48 in one spot): its GPU padding (5.7 ms) where the frame was not GPU-bound: as meant.
- Register diet (lossless): the 4 strongest lamps' places (bl0 .. bl3, 12 floats held through the lamp loop) read
  again by index (LampP(k).xyz - camPos, the same value): PS_LampsA 61 -> 57 temps, 1430 -> 1410 slots; PS_LampsABk 63
  -> 59; PS_Lamps 67 -> 62; PS_LampsLite 58. (bst from bk: no change, fxc had it.)
- LampPenTiles (593, "Debug: lamp penumbra tiles", off): PS_LampsBD = PS_LampsB + a 3rd target (R16G16F with mips,
  g_penRT / EnsurePen: x a pixel where the soft code mattered: a soft map shadow between 0.002 and 0.998 or the long
  screen ray; y lamps for B), GenerateMips, PS_LampPenTint adds it to the lamp light (yellow pixel, red its tile, dim
  green a tile without; tile = 32 x 32 screen px = mip log2(lamp width / tiles)); the tile mip read back every 30 frames
  (PenCopy / PenRead): the shares in the menu line and NewLook.log every 2 s. For the next step (the soft code only in
  the red tiles). kShN 93; g_frame's declaration moved up. Not yet seen in game.

## 2.2.0-dev.269 (2026-11-24) - the bake's gather in a pre-pass; flat edges; lit baked lamps keep their place
- The user: FPS lower with dev.268's bake (+0.71 / +0.91 ms in the light pass). Measured apart (TODO 3.j): the gather
  0.19 ms (NewLookGBench), the rest the shader's size (PS_LampsABk 61 -> 67 temps, 1430 -> 1989 slots).
- PS_BakePre (29 temps, 847 slots): before the lamp pass, at its size (PR_LPASS times both), BakeModeAt for every pixel
  into 3 targets (g_bkPre, EnsureBakePre: 2 x RGBA32 uint, RGBA16F; 40 bytes a pixel, ~35 MB at 1280 x 720): up to 8
  listed lamps (mode 1 << 31 | file index << 15 | edge << 14 | share 14 bits; mode 2 share whole), the rest's light
  (BakeShade x the day scale, the LampBaked 2 tint in it), w the mode. Bound at t107 .. t109 (the split's PS_LampsB
  inputs: B rebinds them; the far pass gets them again). PS_LampsBk / PS_LampsABk (bake 1) start the sum with the rest,
  per baked lamp BakeListed (address + (k >> 30): else fxc hoists the 2 reads out of the loop: +4 registers): PS_LampsABk
  63 temps / 1513 slots, PS_LampsBk 69 / 2977 (dev.268: 67 / 2029, 73 / 3514). PS_FarLamps reads them too.
- A baked lamp lit in the cells keeps its place among the 4 strongest (its shadow slot -2: no shadow worked out, as
  in A's left-out path and the q3 loop): live-equal for the others (dev.268 took it out: a weaker lamp got a soft one).
- PerfTest 23 / bench "test: lamps baked: the gather in the lamp shader, as dev.268": PS_LampsBk0 / PS_LampsABk0 (bake 2),
  no pre-pass, the far lamps' gather; also the fallback when the targets fail. kShN 91.
- NewLookBake.exe: FlatTest (dev.269): an edge whose shadow in the game's own filter (VisLive, 16 turns) is one value
  over all the pixels that take the cell (+- 1 cell round its middle, 17 x 17 on its plane + 5 x 5 off it by the
  surfaces' spread) within 0.004 is lit / dark (dark: left out, the next lamp tested). Area 1265 1103: 24.6 % of the
  edges (10.7 lit, 13.9 dark); cells with a live edge 76.5 -> 65.6 %. --noflat: as dev.268. The area bake 6 -> 29 s.
  area_light.nlb baked again with it (the scan had grown: 1001904 cells). Over the cell alone it was 34.5 % (--stats).
- Experiments (no change): edges as a finer grid over the cell (SubGridTest): within 0.004 at 6 cm 47 %: dropped.
- Not yet seen in game. To check: LampBaked 2 colours as dev.268 (the tint now from the pre-pass); the bench's test 23
  and "lamps baked" A / B at night in the area.

## 2.2.0-dev.268 (2026-11-24)
- LampBaked redesigned: "baked shadows" (the user: the dev.267 baked light looked half resolution, highlights gone in the
  puddles; it should be the best quality, light and shadows). The bench (Shift+B): dev.267 saved 0.48 ms only (the lamp
  pass 0.21, its full size 0.24): the pass's cost is its shader's size (dev.122), not the lamps skipped.
- NewLookBake.exe: version 3. Cells apart by the side their normal faces (1..6: +y -y +x -x +z -z; a board's two faces, a
  corner's). Per cell: its 4 strongest lamps that light it (by light x n.l eased; up to 12 tested) with their shadow over
  the cell (State: 1 lit, 2 an edge; one dark over all of it is left out, the next taken), the rest summed as before
  (irradiance, main direction, share) + the always-on lamps' share of it. State works as the game's soft shadow
  (LampMapVis: bias 0.03 + 1 % d + 1.5 texels, receiver 4 cm off, a pixel's filter reach = its penumbra (1 .. blur) +
  1.5 texels, blur and lamp size from NewLook.ini, written in the header): the cell +- 0.5 m (its 5 points: face,
  near/far), then texel by texel against the cell's plane there +- its slope over the reach + its surfaces' spread
  (2.5 sigma along N); lit only if no texel could shadow any of its pixels (then the live shadow is 1 there), dark only if
  every one does. Lamps always on are baked now. Cells 32 B (key, 2 x 2 ids, states | N | always-on share, rest 3 halves
  + direction, k | source | count). Area 1265 1103: 101 lamps, 955 k cells, 29.1 MB, 8 s; of the 2.64 M lamp x cell
  tests 1.22 M dark (left out), 205 k lit, 1.22 M edges (86 % of those kept: mostly "mixed texels", the plane at a
  slant and things near: worked out live; the speed side later).
- bake.inc: reads version 3 only (2 → "bake again with 2.2.0-dev.268"); the table 2^19 cells x 32 B (16 MB; two GPU
  buffers, two uint4 a cell, 2 MB a frame); key x | z << 10 | y << 20 | side << 29 (y: 9 bits, 512 cells from 128 m
  under the camera). Map lamps matched also when always on (on 1 or 2, compared), their file index kept (MapLamp bkIdx);
  LampCB bakeI[64] (float4): every slot's file index (-1 none); the far lamps' F[7] = index + 1.
- NewLook.hlsl: BakeGather (8 cells round the point in the side the normal faces, else the next side: a normal map's
  tilt; trilinear x normal match): the lamps they list, up to 8 (file index; their share of the cells, negative if an
  edge in any) + the rest's light. LampShadeX (bake: a literal; PS_LampsBk, PS_LampsABk; the plain shaders carry none
  of it): a listed baked lamp is worked out as a live one (its own light, normal, highlights) x its share; lit in all
  its cells: added without a shadow (not one of the 4 strongest soft ones); an edge: the live shadow (the 4 strongest as
  before). Not listed: in the rest (or dark). The rest x lerp(day scale, 1, always-on share). A zone or a live sphere:
  the listed ones only, no rest, every other lamp live; the cars and round them: all live. The strongest lamp (gBest)
  can be a baked one now: the sun pass redraws its light / highlight at full size as before (puddle highlights back).
  PS_FarLamps: a baked far lamp x its share (0: left out). LampBaked 2: green baked, yellow an edge (live shadow), blue
  a zone / sphere, red live. kShN 88.
- Not checked in game yet. light.nlb (the whole map) is still version 2 (dev.267): only area_light.nlb is read now.

## 2.2.0-dev.267 (2026-11-23)
- LampBaked (592, "Lamps: baked light", lamps section; off by default; 1 on, 2 on + where: green baked, red live): the
  baked lamp light read back. bake.inc: a thread reads NewLook_bake\light.nlb or area_light.nlb (the newer; checked every
  2 s, replaced files picked up: FILE_SHARE_DELETE), the tiles within 96 m of the camera into a hash table (2^19 cells x
  16 B = 8 MB, linear probing, <= 60 % full, key = the cell from the table's corner x | z << 10 | y << 20 | 1 << 31,
  Fibonacci hash), rebuilt every 16 m; two GPU buffers (t116, Buffer<uint4>), the new one uploaded 2 MB a frame then
  swapped (8 MB at once would be a 1-2 ms hitch). Map lamps matched to the file's baked lamps by their shadow hash +
  colour, radius, aim, cone, shape, place, on (256 a frame; all at once for a new file): bit 19 of their flags; the file's
  unmatched lamps (changed, moved, group off, always on since) and the baked lamps dimmed now (knocked, game lamp gone,
  orphan: k < 0.98) give "live spheres" (BakeK, the 16 nearest that reach the table): no bake inside them.
- NewLook.hlsl: BakeAt (8 cells round the point, trilinear x normal match (dot x 1.5 - 0.5), each cell's light turned to
  the pixel's normal by its main direction and share; covered when the weights sum > 0.1), BakeShade (diffuse; the
  highlight as one lamp from the main direction x its share), BakeHere (not a car pixel, not within 6 m of one of the 16
  nearest cars while LampCarShadows is on, not in a light zone, not in a live sphere, within the table). LampShadeX: the
  bake's light added (x the day scale), baked lamps skipped in the tile loop where it is there (+ its light counted in
  allW); PS_FarLamps: a baked far lamp leaves a texel with the bake. The lamp pass's texels hold the bake, so the full
  size pass, PS_Snap and the leaves get it through t35 as before; full-size pixels that work out every lamp (no texel of
  their surface) decide for themselves. ps_4: the halves unpacked by their bits (no f16tof32).
- NewLookBake.exe dev.267: light.nlb version 2 (header 32 B; the baked lamps 56 B each; a tile index 24 B each; per
  tile its cells 16 B as the game's table holds them; written to .tmp then replaced). Baked = lit at night (not always
  on) with all 6 faces; every receiver cell within a baked lamp's radius is written, lit or not (the game takes the
  bake there). Test area 1265 1103 +- 150 m: 96 lamps baked of 102 reaching in, 493 k cells (201 k lit), 7.5 MB, 1.2 s.
- The car mask is made with LampBaked on (water.inc). Off in the lamp editor (every lamp live there).
- Not checked in game yet. Known limits: lamp edits need a bake again (live round them meanwhile, 16 spheres at most);
  0.5 m cells (soft post shadows); the highlight approximated; beyond 96 m and unscanned places live.

## 2.2.0-dev.266 (2026-11-23)
- The lamp map page (tools\lampmap.html): "Карты теней ламп (для запекания)": each lamp by its shadow faces on the disk (red none, yellow some, green all 6, grey group off), "only those lacking", "to the nearest lacking one" (from the car), counts (and within 300 m of the car); the tooltip says N of 6 faces. Data: the game's new GET /lscache (maplink.inc: the folder NewLook_lampshadows listed, "<hash> <face bits>" lines) every 5 s; the page hashes each lamp as LscName (FNV-1a of floor(p * 20 + 0.5) in float maths: checked on 5 lamps against the export); without the game: NewLook_bake\missing.txt dropped on the page. Presets' "on" read (group off = not needed).
- NewLookBake.exe: --area x z [--r 150] bakes only that square (its receivers; the lamps whose radius reaches in; area_light.nlb, no top.png); --here takes the car's place from the running game (GET /pos). Logs the area's lamps without all faces (1-based numbers). at_src.png: the receivers' source (blue scan only, orange faces only, white both); at.png's lamp crosses by faces (magenta all, yellow some, red none, grey off).
- The user's first BakeScan drive (dev.265, 22:19-22:22, ~3 min): 6 blocks of ~0.6 M cells (a block every 30 s, one "table full" at 27 s), 125 M points, scan.bin 61 MB (~20 MB a minute of driving).
- First area bake (1265 1103 +- 150 m, 1.1 s): 72 lamps in it (61 with all faces, 2 some, 9 none: 191 211 646 812 829 5594-5599), 102 reaching in; 450 k cells from the faces, 43 k more from the scan; 203 k lit (2.3 MB). The pools along both roads look right, the posts' shadows as thin rays. The roads there are elevated (decks): they ARE in the lamps' faces (sun casters); ground-level roads are not (lamp 171's down face).

## 2.2.0-dev.265 (2026-11-23)
- BakeScan out of the lamp pass (drawn only at night / near always-on lamps): after it, in the half-size block, with its own t28 (this frame's camera record) and t120 (car mask; now built while BakeScan is on too: CarMaskAfterDraw). By day too.
- Menu: BakeScan selected -> "kept: N cells in B blocks, scan.bin X MB; P points; W waiting" (EN/RU, lang.inc kUi).
- sections.inc: SecDef.adv 80 -> 96 (the lamps' row is 81: C2078 "too many initializers").
- Not saved at exit: up to 30 s of the scan (no shutdown hook); the menu line shows what waits.

## 2.2.0-dev.264 (2026-11-23)
- Lamps going out on approach again (user): LampZones (500) false orphans (tunnel roof lamps: the probe found nothing where the game's lamp is). OrphanExempt: breakable 2 ("no"), the lamp's or its group's always-on, a tied prop seen lit. probeSeen: one "something there" (r 2) makes the lamp sure until it is 300 m away; "empty" looks count only beyond 12 m. OrphanStep clears an exempt lamp's orphan flag.
- Ctrl+B cycles auto / yes / no; "no" (2) = never goes out (LampShownBreakable). Ctrl+E on a grouped lamp: the whole group always on (P.on 2 <-> 1; turning off clears the group's own A flags); Ctrl+Shift+E: this lamp alone. Menu: "(ALWAYS ON)" on the group line, "yes (its group)", the zone check's state per lamp (exempt / OUT / seen / N empty looks).
- BakeExport(): scripts\NewLook_bake_lamps.txt (index, p, colour x power, R, dir, cone cos, half w/h, on 0/1/2, group, face hash, near) with every lamp map / groups save and once at load.
- NewLookBake.exe (nlbake.cpp, build_bake.bat, x64): reads the export + NewLook_lampshadows\*.lsm + NewLook_bake\scan.bin; receivers = the faces' casters (normals from neighbour texels) + the scan's cells; per 0.5 m cell every lamp within R: the shaders' maths (window, cone, rectangle, n.l) x the cube face test (2x2, bias 0.06 + 0.015 d). Writes NewLook_bake\: bake.log, missing.txt (lamps without 6 faces), light.nlb (tiles of 64 cells; 12 B a lit cell: key, half RGB, oct dir), top.png, cover.png, at.png (--at x z --r m).
- Found: the lamps' cube faces are drawn with the game's sun shadow casters, which have no roads / terrain: a street lamp's down face is ~94 % empty -> roads got no light. BakeScan (591, off): PS_SurfScan writes 256 x 128 world points + oct normal (car mask and sky left out, 1..120 m, R2 jitter) every 2nd frame; read back 2+ frames later (3 staging copies, DO_NOT_WAIT) into a 1 M-cell table (16 B a cell), appended to NewLook_bake\scan.bin ("NLSC" blocks) at 70 % full / every 30 s / when turned off.
- First runs (test export from the lamp files, no scan yet): 6506 lamps, 6288 lit; shadow faces: 4091 all 6, 297 some, 1900 none, 8 stale. 3.2 GB of faces in RAM, 922 M caster points -> 33.8 M cells, 17.0 M lit (195 MB at 0.5 m; 55 MB at 1 m, 16 MB at 2 m); 14.5 s on 24 threads.
- Shaders 86 (VS_SurfScan, PS_SurfScan). Not tested in the game yet.

## 2.2.0-dev.263 (2026-11-23)
- Star filter cost (user: too heavy): with the user's settings ~22 half-size passes of 7 taps and the smeared lens's last passes at 7 x 5 taps. (1) PS_StarStreak returns 0 at once where nothing bright lies within its reach (4 x step - 1 texels): one bilinear tap of the bright light's level whose texel is twice that (levels <= 7: the first 3 passes of each line); the bright light now has all its levels, mipped in every run. (2) The smeared lens's width across: PS_StarWiden (x then y, 5 taps, the old weights) on the bright light once a run, not in each streak's last pass (now isotropic: along the streak it is lost in its length). (3) The spectrum only where a tap has light. Shaders 84.

## 2.2.0-dev.262 (2026-11-23)
- The user's dev.261 start compiled in the game (and the game crashed 2 min later: MW2012FpsUnlock.asi's exception handler inside the NVIDIA driver's shader compile; NewLook's HkUpdSub in the chain): (1) CacheTidy emptied the whole cache at 632 files (NewLookCC's warm one with it): now the oldest only, the newest 300 kept; (2) NewLookCC.exe got "...scripts\" as its argument: the \" read as a quote, exit 3: now "...scripts\.".

## 2.2.0-dev.261 (2026-11-23)
- TyreBlack (590, 0, -1..1, P46.x: a new constant at the cb's end): the tyres' rubber x (1 - 0.9 b) / x (1 + 2 |b|): their albedo in PS_Sun and LampFullMain, and K (the game's sky light, its albedo in it) on a tyre.
- First build with NewLookCC.exe warming the cache from the source before the install.

## 2.2.0-dev.260 (2026-11-23)
- NewLookCC.exe (nlcc.cpp, build_cc.bat, x64): the TODO's "compile out of the game's process". NewLook.hlsl's 83 shaders on all cores (PS_Sun first), below-normal priority, into NewLook_cache with CachedCompile's keys (FNV-1a 64: source = kCloudCommon + NewLook.hlsl, entry, target, defines, flags O3). Args: [scripts folder] [NewLook.hlsl path] (the 2nd: warm the cache from the build's source before installing). One at a time (mutex Local\NewLookCC). Log: NewLook_cache\NewLookCC.log.
- Shared with the ASI: kCloudCommon -> cloudcommon.inc (sky.inc includes it), kShList -> shlist.inc. The ASI writes NewLook_cache\featurelevel.txt (the game asks for 10.0: a000 -> ps_4_0; the helper's default too) and starts NewLookCC.exe from StartShaderPrewarm if it is there; ShPrewarm waits for it (15 min at most), then reads the cache.
- Checked: the dev.259 source: the helper found all 83 of the game's own cache files (keys match). One PS_Sun alone takes ~1-2 min, so the helper's gain in the game is small (155 s -> ~120 s with the game loading); the real gain: run it right after the build (the game closed or not), the user's start then reads the cache.
- Release: ship NewLookCC.exe beside NewLook.asi.

## 2.2.0-dev.259 (2026-11-23)
- dev.258 undone (user: confusing, always wet); TyreWet's slider turned round: TyreWetNow x (1 - P45.w) (1 = none, 0 = dev.257's full wet).

## 2.2.0-dev.258 (2026-11-23)
- TyreWet the other way (user: 0 looked the wettest): wet = a broader sheen (gloss -> dry x 0.3), F0 x (1 + 0.8 w) kept, albedo x (1 - 0.15 w) (was 0.5: dusty), the sky 0.3..0.45.

## 2.2.0-dev.257 (2026-11-23)
- Tyres: at night never wet (user): the lamps had the game's material: TyreMat (Sp.rgb = TyreF0, power from TyreGloss) for the lamps in PS_Sun and LampFullMain (+ the wet albedo there). Wet at 1 grey by day (user): the sky (a blurred cube) on a tyre x 1.6 smoothstep(-0.1, 0.6, R.y) (the parts turned up), 0.3..0.4; wet gloss 0.84, albedo x (1 - 0.5 w).
- LampCarFull (589, 1, LampMisc4.z): with the split half-size lamps a car's pixel (t120) is worked out whole (lampAll).

## 2.2.0-dev.256 (2026-11-23)
- Wet tyres white and flat (user): the tyres out of PS_SSR / apply again (tyreK 0 there); wet only in PS_Sun: albedo x (1 - 0.35 w), gloss -> max(dry, 0.72), F0 x (1 + 0.8 w), sky x 0.3..0.55 (grey); the tread's normal and the glints kept.
- Halos round the cars with LampResolution half (user): LampRestAt weighs the 4 texels by the car mask (t120): a texel of the other kind (car / not) W 0 and Cf 0; none of this kind -> conf 0 -> worked out whole.

## 2.2.0-dev.255 (2026-11-23)
- Tyres (user: the tyre glowed with the sky; square shadows with high dry gloss): envS on a tyre grey and x 0.3 (wet 0.7); the sun mask on tyres averaged like the paint's (CarShadowSoft rings over the wheel pixels, tCarMask < 0); SSR wetness on a tyre x 0.6; wet gloss 0.78 (was 0.86). FastBoot: scripts\FastBoot\491012.BNDL.off (the patched boot screen hung on a black screen).

## 2.2.0-dev.254 (2026-11-23)
- Tyres (user: a wet look for tyres, stronger PBR on them): the car mask writes the wheel draws (VS with g_wheelConstants, carBits 1) negative (PS_PaintMaskP). TyreHere: wheel mask + this surface + dark albedo (< 0.04..0.10 linear) + not metal. PS_Sun: rubber roughness TyreDryGloss (587, 0.40) -> 0.86 wet, F0 4.5 % x TyrePBR (586, 1); wet (TyreWet 588 x RN2.x x the open sky 0.35..1): albedo x (1 - 0.45 w). PS_SSR / apply: on a wet tyre wet = its wetness, no puddle, its gloss, no flattening (the tread's normal kept), SsrNone not taken.

## 2.2.0-dev.253 (2026-11-23)
- Reflections missing in places (user, view 29): dev.251's late cut-outs took the G-buffer decals (2 targets, no depth write: road marks, skid marks) and particles (gDepthFade / vfx, no depth write): marked "something in front". Now only one target and writing depth (fences: materialDiffus, the glass).

## 2.2.0-dev.252 (2026-11-23)
- WetSlope (550) gone (user: the wet maps broken, dry patches with straight edges): RN6 0 0 (no limit), out of the menu.
- A tyre's lower half different (user): the wet ground's car test was OnCarWet's box (from 0.3 m up): the tyres below it got the wet darkening. PS_SSR / PS_SSRApply: + CarHere (the car mask, t120 now bound in AirPass).

## 2.2.0-dev.251 (2026-11-22)
- Fences (user: reflections and leaves drawn over a railing): the cut-out draws in the main view that are not the G-buffer's (one target, or not writing depth) replayed into the water target (LateCutAfterDraw, water.inc) with the game's PS (holes kept), blend: alpha = blend factor 0.005, rgb kept; PS_SSR / PS_SSRApply skip pixels with 0.002 < w < 0.01. WaterEnsure factored out of WaterAfterDraw; the water target bound (P35.x) without RiverReflections too. Log: "late cut-out ..." once a shader.
- Dots on the cars at sunrise / sunset (user): SunMaskAt on paint, graze = saturate((0.45 - ndl) / 0.4): lift + 10 cm x graze, the receiver plane x (1 - graze / 2), bias + 8 cm (search) / 6 cm (the penumbra's taps).

## 2.2.0-dev.250 (2026-11-22)
- Star rainbow (user: still too green along the rays): StarSpectrum's means were r 0.36, g 0.69, b 0.42 (x1.9: green twice red). The hue warped (green middle passes faster: h - 0.5 sin(2 pi h)/2 pi) and per-channel gains (2.40, 1.79, 2.24) so each channel averages 1.

## 2.2.0-dev.249 (2026-11-22)
- CarBurst (user, dev.248: the whole car glowed under a lamp, the headlights still nothing): the burst only inside the headlights' discs (~0.4 m, by facing the camera): traffic from CarLights (lit), the player's at night from g_playerMat (0.7 out, 0.65 up, 2.05 forward); StarHeadlights in rain.inc (after g_playerMat), StarCB + 32 discs (StHl). No discs: no burst run. CarBurstDebug (585) draws the discs. Threshold default 0.4.

## 2.2.0-dev.248 (2026-11-22)
- CarBurst barely visible even at 3 (user): the game's headlights are ~0.6 of white, not burnt out like the sun's glints: in the burst run (St3.y) a car's pixel over the threshold counts as a hot light (its own hue, brightness 4, smoothstep over 0.2), no contrast falloff; long rays made up (sqrt of length / 100 px) as the smear's; threshold default 0.5.

## 2.2.0-dev.247 (2026-11-22)
- StarWhere (584): the star filter from 0 everything, 1 the cars only (StarRun carOnly), 2 all but the street lamps: the on-screen map lamps (up to 512 nearest, within 600 m, lit groups) projected on the CPU (ProjectUV), discs ~1.2 m round each (at least 6 px) drawn black into the bright light before the streaks (VS_StarMask / PS_StarMask, instanced, cb at VS b2). Lit windows and signs are not map lamps: they keep their stars.

## 2.2.0-dev.246 (2026-11-22)
- LensStreakThreshold down to 0.05 (user). StarFullRes (577, default on): the streak textures at full size (were half). CarBurst (578..583; the user's reference: a headlight's burst of many rays): a third StarRun over the cars' pixels only (tCarMask; St3.y), 12 rays each its own length (40..100 %), its own glow (CarBurstGlow; the glow mips from the last run), rainbow. StarCB 64 bytes (St3: pixels a texel, cars only). 6 passes over 800 texels.

## 2.2.0-dev.245 (2026-11-22)
- Smeared lens (LensStreaks 570..576; the user's reference: long soft crossing streaks from every light, an unwiped lens / astigmatism): a second run of the star streaks (StarRun, grade.inc) with its own threshold, rays (4 = a cross), angle, length (60 % default; 5 passes over 200 texels), rainbow (0.15), no cars' factor, the last pass widened across (St2.zw, LensStreakWidth). Each run's strength now in its last pass (St0.w); StarCB 48 bytes (St2: threshold, cars' factor, widening). StarGlow only with the star filter on.

## 2.2.0-dev.244 (2026-11-22)
- Star filter (user, dev.243: only violet and green; wanted a glow): the rainbow now along the whole ray: each streak pass carries in alpha brightness x signed distance travelled (adds up over the passes), the last pass colours each tap by its distance from its light (alpha / luminance + its offset): spectrum blue to red repeating every 0.42 of the ray (grating orders), core white. StarGlow (569, 0.5): the bright light's mips 1..5 added round the glints (PS_StarAdd). StarRainbow marked changed.

## 2.2.0-dev.243 (2026-11-22)
- Star filter (user, dev.242: too violet, soapy): computed at half size (was a quarter): rays half as thick; the rainbow tints divided by their falloff-weighted mean (the near, strongest tap was violet: the whole ray violet): the ray stays white overall, its colour moving along it.

## 2.2.0-dev.242 (2026-11-22)
- Star filter remade again (user, dev.241: the sprite stars sharp but flat, "a 2D texture"; also dev.238-240 drew nothing: StarCar was put before StarThreshold in the table, the threshold read 5, fixed in dev.241). Now light streaks (Kawase): PS_StarBright (quarter size: light over the threshold, half sum half brightest of 4x4, only where brighter than round it (mip 5), cars x StarCar), PS_StarStreak per ray line, 4 passes of 7 taps both ways, taps 4^pass apart, exponential falloff to 3% at StarLength; the pass whose taps span the ray tints its taps by the spectrum, outward (StarRainbow); the last pass added into the sum; PS_StarAdd adds it over the picture. StarCB at b2.

## 2.2.0-dev.238 (2026-11-22)
- Star filter remade (user, dev.237: the gathered rays were dotted, coloured only green and violet; wanted x5 on cars): PS_StarBlk finds bright cells (16x16 px of the finished picture: light over StarThreshold, brighter than its surroundings (mip 6), colour, centroid; the car mask x StarCar); VS_Star draws one thin quad a ray from each cell brighter than its 8 neighbours (Draw cells x rays x 6, empty elsewhere); PS_Star: thin tapering ray, the spectrum outward from violet to red, each hue evened in brightness. Added (ONE, ONE) after PS_Grade. New StarCar (568, default 5).

## 2.2.0-dev.235 .. 237 (2026-11-22)
- The look (COLOUR) and so the star filter never ran in dev.234 (user: no stars, colour not working). dev.235/236 diagnostics: the final pass seen, GradeEnsure failing: its constant buffer E_INVALIDARG. Cause: dev.234's edit put "bd.BindFlags = ...; bd.CPUAccessFlags = ..." after the new comment on the same line. Fixed (dev.237). While it failed the 78 MB copy texture was made again every frame.
- Diagnostics kept: why the look did not run (every 10 s), the final pass's count, GradeEnsure's failures.

## 2.2.0-dev.234 (2026-11-22)
- CarNormalSmooth (554) off by default: the user found it made the dark blue streaks on the bonnet (marked changed).
- CarCoatSky: a soft horizon (smoothstep in R.y) instead of the step at 0: a sharp line along the curves (user).
- Star filter (562..567, LENSFX in COLOUR; the user's reference photos: star rays with a rainbow from glints): in PS_Grade, each pixel gathers bright spots (over StarThreshold, the half-size mip of the finished picture) along StarRays directions (turned by StarAngle), 16 jittered steps each over StarLength % of the screen, falling off, coloured by a spectrum outward (StarRainbow). GradeCB 160 bytes (Gr8, Gr9). Off (0) by default.

## 2.2.0-dev.233 (2026-11-22)
- The player's paint colour (PaintFinish) did nothing (user): PaintAfterDraw drew the finish only with refl (CarPaintReflections > 0 and SSR on); the user has CarPaintReflections 0. The finish and the matte finishes now by PaintFinish alone (and the early return lets them through).
- Petrol blue on the cars' strong curves (wheel arches; user): since dev.229 PbrMatteK = 1 on cars let the sky reflection (envS: the game's cube, blue) in at full, Fresnel near 1 at the grazing curves. On the paint envS off (CarCoatSky does the coat), on other car pixels 70 % by brightness; CarCoatSky's colour 85 % brightness.

## 2.2.0-dev.232 (2026-11-22)
- A band along the car's lowest 30 cm in the AO view (user: Relief): Relief was kept off cars by OnCar, whose box starts 0.3 m over the car's place. Now by the car mask too (gCarPix).
- Car F0 floor: the full 4 % on car pixels (not SurfaceReflectance x 4 %): the paint's G-buffer specular is darker than that.

## 2.2.0-dev.231 (2026-11-22)
- AO dots on the car's lowest ~30 cm (tyres, sills, rims: the road in the AO's reach; user): CarAO (560) applied to every car pixel (gCarPix: the paint or the car mask), not the paint only.

## 2.2.0-dev.230 (2026-11-22)
- View 35 (user): the body fine, but the rims, tyres, seats, the driver still "matte": dev.229's gCarPix asked tCarMask, which was made only for the lamps' car shadows at night (or Thermal), and of a car's big parts only. Now made with modern lighting too, and for the player's car all its parts (traffic: big parts, the CPU).

## 2.2.0-dev.229 (2026-11-22)
- Dots / ripple in our sun shadow on the cars (user): CarShadowSoft (561, 1): on paint the mask averaged over paint pixels around (3 rings of 6 at 2 / 4.5 / 8 px, same cascade). Replaces the CarCare 5-tap there.
- "The PBR gone from the player's car" (user): dev.213's PbrMatteK (no specular colour = matte) caught the cars: the white 918's G-buffer specular is that dark, so its GGX highlights and 4 % floor fell to MatteSheen. PbrMatteK = 1 on any car pixel now (gCarPix: the paint mask or tCarMask, this surface).

## 2.2.0-dev.228 (2026-11-22)
- The car body in a net of triangles in the shadow and reflection debug views (user): the sun mask took the surface's normal from the depth's derivatives, i.e. each flat triangle of the body, so near the terminator triangles turned away from the sun one by one (hard 0) and the receiver plane was the facet's. On paint (t93 now bound for PS_SunMask) the G-buffer's smooth normal, + 6 cm normal offset, + 5 cm bias. The reflection ray and its apply: on paint gN = the smoothed normal, NSmooth by the mask itself.
- The player's spray gone above ~180 km/h (user): the place-derived speed reset to 0 when one frame's move passed 80 m/s; the game's steps now and then moved it twice in one of our frames at 50 m/s. A reset only for a jump of over 25 m now.

## 2.2.0-dev.227 (2026-11-22)
- Petrol-blue streaks on grey paint (user screenshots): CarCoatSky took the game's cube's blue sky x a Fresnel near 1 where the 8-bit normals graze the view. Now its colour 70 % its brightness and the Fresnel from max(N.V, 0.3).
- The body's triangles / corners: the screen AO (user found it). CarAO (560, 0.3): the screen AO and contact shadows on the paint (the mask) at that strength, CarCare or not.
- The spray: SprayTrafficCarry back to 1 (the user); SprayPlayerCarry (559, 1.4): the player's spray keeps more of the car's speed (it was left too far behind at speed to be seen).

## 2.2.0-dev.226 (2026-11-22)
- dev.225's NSmooth asked PaintAt, which is CarPaintReflections x the mask: the user has that at 0, so it never ran. PaintHere: the mask alone (P36.z or P41.y), used by PS_Sun's NSmooth and the new paint look.
- The car paint (user: more volume, alive), PS_Sun on paint pixels with modern lighting: CarVolume (556, 1): the sky light (K) by the panel's facing (0.42 on the sills facing the road .. 1.08 on the roof); CarGlint (557, 1): the clear coat's sun glint (GGX F0 4 %, a 0.06, + 0.35 x a 0.22) x the sun's shadow / contact / clouds; CarCoatSky (558, 0.5): the game's sky cube in the coat by Fresnel (rough 0.08; below the horizon x 0.35), only with CarPaintReflections 0. LightCB P44.
- The traffic's spray off for now (the user): SprayTraffic=0 in their ini.

## 2.2.0-dev.225 (2026-11-22)
- Car paint in hard-edged light / dark patches (the user's Shift+U: N.L in terraces on the bonnet): the game's G-buffer normals are 8 bits, and the paint's sharp reflection (gloss 0.93) and the sun's highlight showed every step. NSmooth: the normal averaged with paint neighbours facing nearly the same way (rings of 6 at 3 / 8 / 18 px), in the sun pass, the reflection ray and its apply. CarNormalSmooth (554, Look: 1; 0 off, 2 wider).
- The traffic's wheel spray followed its car (each puff kept 30-65 % of the car's speed): SprayTrafficCarry (555, 0.1): it comes up at the wheels and stays behind. The player's car unchanged.

## 2.2.0-dev.224 (2026-11-22)
- The game hung at the load: dev.223 asked the lamp grid (MapNearestGrid: the beams by place) before its first build. The heads were all 0 and lamp 0's next was 0, so the loop never ended. Now: not built -> -1, plus a count and an iteration guard.

## 2.2.0-dev.223 (2026-11-22)
- FxDiag found: each beam-shader draw is one object with its world matrix in VS b1 (112 bytes, place at floats 24..26). The halo shader draws ALL halos in one instanced draw (DrawInstanced 4 x ~1350; per-instance data in a dynamic VB, stride 20); b1 is zero.
- GameBeamsByPlace (553, default on): a beam draw within 4 m of a map lamp = GameLampBeams, elsewhere = GameGlows, whatever the texture. Logged every 20 s: how many at lamps, elsewhere, with no place.
- Halos: splitting the instanced batch needs per-instance work (a GS on the game's VS output or a read of its VB); not done yet.

## 2.2.0-dev.222 (2026-11-22)
- Freezes of 0.3-1.5 s while the game streams ("ours round them" 300-400 ms in the hitch lines): Log opened and closed the file for every line on the calling thread (the render thread too), and that waited on the busy disk during the props' log bursts. The log is now queued and written by its own thread every 0.25 s. After CrashLogger it writes straight to the file again (g_logSync).
## 2.2.0-dev.221 (2026-11-22)
- tools/fxgallery.py writes scripts/NewLook_fx_gallery.html: every saved halo and beam texture with previews, a "lamp" tick each, and the two lists built for copying.
- FxDiag: 4 halo and 4 beam draws every 900 frames are logged (draw counts, vertex buffers' strides, the VS constant buffers' sizes and first 40 floats, the camera). The aim is to find each sprite's place so the lamp glows can be split from cars and cranes using the lamp map.

## 2.2.0-dev.220 (2026-11-22)
- dev.219's blend split was wrong. The halo shader always draws premultiplied (ONE, INV_SRC_ALPHA); the beam shader always adds (ONE, ONE). So every halo fell into GameParticles, and GameGlows took the beam shader's glows on lamps, cars and cranes alike (the user).
- Now by list only: listed = the lamps' (451 / 452); a texture not listed = GameGlows; no known texture (the full-screen pass) = GameParticles.
- Logs each (shader, vertex shader, texture) combination once, to see whether the smoke and the lamp halos (same soft texture) differ by vertex shader.
- Known limit: lamps, cars and cranes share the same glow textures, so a texture alone cannot split them; that needs the sprite's position against the lamp map.

## 2.2.0-dev.219 (2026-11-22)
- The "unknown" halo-shader draws were the screen (5120x1440) and the 1x1 exposure: a composite, not a smoke texture. With the lists in place, GameLampHalos off still hid the smoke, so the smoke uses a listed soft-glow texture.
- FxKind: additive blend (dest ONE) + a listed texture = the lamps' (451 / 452); additive and not listed = GameGlows (552, new: cranes, signs, beacons); blended over = GameParticles (551). Each shader / blend pair is logged once.
- Lists: halos without the red beacon 396302cc and the row of lights 02af3420; beams = the cone 6a758d5f and the warm oval 44a9bb26 only.
- Open: the game's wheel spray is drawn by yet another shader (it stays with GameParticles off).

## 2.2.0-dev.218 (2026-11-22)
- Captured 7 halo and 7 beam textures. All are glows, flares and stars; 396302cc is the red beacon on cranes and buildings, 6a758d5f is the beam cone. None is smoke or spray. Lists written to scripts/NewLook_halos.txt and NewLook_beams.txt: listed = the lamps' (GameLampHalos / GameLampBeams), the rest = GameParticles.
- The halo shader's draws without a hashed texture (slots 0 and 1 only: likely the particles) now save every texture once per size, format and slot as <dir>/unknown_s<slot>_<w>x<h>_f<fmt>_a<array>.dds.

## 2.2.0-dev.217 (2026-11-22)
- dev.216 did capture halo textures, but a lost backslash wrote them beside the folder (scripts/NewLook_halo_tex<hash>.dds); they are moved into the folder now. The 5 found (29add9f37b307ebf, 64c5259862bd12e0, df5adaa44b2f5f06, f4c5d0eeb1d01b19, f6821a3f899568ae) are all glows and flares; none is spray or smoke.
- FxIsLamp: the same capture and split for the beam shader (fx 2: NewLook_beams.txt, scripts/NewLook_beam_tex/). Draws with no hashed texture are logged once per size and format.

## 2.2.0-dev.216 (2026-11-22)
- Halo texture capture: dev.215 read slot 0 only and found nothing (no log, no files, the user). HaloIsLamp now takes the first known game texture in PS slots 0..7, and logs the slots of its first 3 draws.

## 2.2.0-dev.215 (2026-11-22)
- Rain cover (RainOpen): the ring samples (up to 3.5 m off) met the slope's own ground uphill and counted it as a roof. Each sample now allows the surface plane's rise toward it (gRainUpN, set by Wetness, GlossFix, PS_Season) + 0.15 m per metre. View 27: red only under a cover, dim yellow = dry for another reason (colour, WetGround off-road, slope).
- WetSlope (550, default 15 deg): wet ground and puddles fully up to it, none 7 deg steeper (RainCB RN6, buffer 912 -> 928 bytes). Hill sides showed mirror patches of the sky.
- The game's halo shader b2dd1d22 also draws its wheel spray, smoke and dust. Each texture it uses is logged and saved once to scripts/NewLook_halo_tex/<hash>.dds. Hashes in scripts/NewLook_halos.txt = lamp halos (GameLampHalos 451); the rest = GameParticles (551). An empty list keeps the old behaviour (all hidden with the halos).

## 2.2.0-dev.214 (2026-11-22)
- The trees still shone at night (the user; view 34 showed the sky reflection already dark on them): the GGX highlights of the sun, the moon and the lamps go to full Fresnel at grazing angles whatever F0. PbrMatteK now scales those highlights too (PS_Sun, LampShade, LampOne).
- View 35 (roughness): blue tint = treated as matte (MatteSheen applies there).

## 2.2.0-dev.213 (2026-11-22)
- Modern lighting (GGX): surfaces the game gave no specular colour (leaves, tree sprites, grass, earth) keep only MatteSheen (548, default 0.25) of the 4 % F0 floor and of the sky reflection (PbrMatteK). At night they turned grey and glassy; Blinn-Phong had them dark (user screenshots). foliage.inc (dev.212) matched 0 draws, so this covers it from the G-buffer.
- Map lamps switch on by our sun's height: LampOnBy (546: 1 ours, 0 the game's key light), LampOnSun (547, default 2 deg: fully on below, off 5 deg above). P43.x/z in LightCB; LampDayF() replaces the 6 key-light day factors in the shaders; the full-day upload gate follows it.
- Always on: group "its lamps" = 2 (ALWAYS ON), or per lamp Ctrl+E in the lamp editor (saved " A1" in NewLook_lamps.txt). Bit 23 of the lamp's w (LampFades); in full day only such lamps are sent. Far lamps/glows of them are not lit by day (near pass only).
- Our eye adaptation: AeMaxUp (549, default 1 EV): by day the exposure goes at most this many EV over a clear day's (+1.5 EV x deck, +10 at night). Metering already took the sky in (top third x0.4, points clamped to +-1.5 EV of the mean).

## Renderer facts (verified)
- D3D11 API, device at feature level **10.x** → shaders must be SM 4.0 (ps_5_0 creation fails with E_INVALIDARG 80070057);
  texture size limit 8192 → shadow atlas N×3N caps N at 2730.
- The game creates 4 devices at start (3 probes); the 4th `D3D11CreateDeviceAndSwapChain` is the real one.
- The immediate context's vtable lives inside the object (`ctx+4`); draws do NOT go through it →
  hook Draw/DrawIndexed/DrawInstanced/DrawIndexedInstanced **in code** (prologue `8B FF 55 8B EC`), PSSetShader via vtable works.
- Sun pass draws with DrawIndexed, once per frame on the main view (RT 5120x2880 at SSAA 1x2, R32G32B32A32 typeless),
  more draws at small sizes (reflections) — skipped by size.
- Sun-pass shaders: 24 in SHADERS1.BNDL (21 usable; 3 single-cascade reflection variants, 1 thermal, 1 grey debug).
  Identified by reflection names; texture and sampler share names (match by type).
- View ray: rel = TEXCOORD1.xyz / (depth - TEXCOORD1.w); depth - w is NEGATIVE in game (projection must keep sign).
- Shadow map: R24G8 (view R24_UNORM_X8), comparison LESS, linear filter; cascades stacked vertically,
  ShadowMap_ConstantsArray[4].zw = texel size, ScaleOffset[0..2] = cascade B/C transforms.
- Lighting replica (sun term) GPU-verified exact against the game's own shaders on 18 variants (ltest/gpu.cpp).

## Gotchas hit
1. Comment swallowed `cb.L2[...]` assignments → flags/view always 0 → only AmbientScale worked. Harness built its own cb, missed it.
2. Shadow blur in atlas texels → same blur everywhere (cascade texel 0.7–4 cm) → use metres.
3. Blocker search in the coarse cascade → small objects lost shadows; now fine cascade + coarse only for pancaked (depth ≈ 0) samples.
4. Screen-space contact shadows ghost behind the car (no data behind it on screen) → off by default.
5. ini ShowOverlay=0 persisted by H after P → overlay "missing".
6. d3dcompiler_47 internal error X8000 ("relative index temp register ... uninitialized") on the SV_Depth variant once
   the half-res branch was added; fixed by compiling that branch out of the depth variant (#ifndef WRITE_DEPTH).
7. Frame trace: the first ~600 draws of a frame are depth-only shadow-map draws (no RTV) → skip them in traces.
8. Haze in the sun pass misses transparents (car glass) drawn later → needs a pass right before post-processing.
   Done in 0.18: the air pass runs when the first MotionBlurPixe / HDRToneMapping pixel shader is bound,
   replaying the sun pass's saved VS/IA/draw. User confirmed: haze now covers car glass.
9. 0.18 had two full-frame copies of a 5120x2880 RGBA32F target (236 MB each, ~470 MB of traffic per copy).
   0.19 removes both: the sun pass writes `result = dest*K + S` with dual-source blending (SRC1_COLOR), the air pass
   `dest*hazeT + inscatter` with SRC_ALPHA. Harness: blended output == copy-path output.
   Copy kept only for views 6/8/9/13 (they show the game's own image) and captures.
10. 2026-10-12 crash on 0.18: AV at NFS13.exe+151c29 (reads [null+0x28], an object table at 0x10EDB68 indexed by a
    short), 0.4 s after toggling the mod off. Game-side code, not D3D. Cause unknown; 0.19 logs the thread
    (render or not), stack return addresses and free address space to tell next time.

11. Street lamps are mostly baked: shader names show `LightmappedLights{Red,Green,Blue,Alpha}ChannelColour` and
    `LightmapLightsTextureSampler`; dynamic lights are `deferred_lightPositions/Colours` + `lightAccumulationBufferSampler`,
    headlights `gPlayerHeadlight`. So "bounce from every light" = bounce of the finished image, not of a light list.

## Bounce light (0.20)
- Source: the previous frame's finished scene (snapshot at half res in the air pass, before the haze; mips give its
  average for a soft limit on glints), found by reprojection. Fallback per sample: sun-only radiance computed now.
- Reprojection: PS_Cam records the affine view ray t1 = A + B*u + C*v (4x2 target) + camera position each frame;
  `Reproject` solves A + Bu + Cv = s*rel. Harness: a point reprojected with its own frame's record lands on its own
  pixel (error 0). Distance check (3% + 0.15 m) rejects disocclusions.
- History: blurred bounce of the last frame (ping-pong) blended in with weight BounceSmoothing (0.75), sample pattern
  shifted every frame. Reflectance capped at 0.8 (`min(albedo*strength, 0.8)`) so the frame-to-frame feedback settles.
- Measured on 0.19 (user's PC, 5120x2880): mod 3.5-8 ms GPU; half-res 1.5-4 ms (BounceRadius 8 is the costly part),
  sun 1-2.6 ms, air 0.8-1.7 ms. With the mod off: game sun pass ~0.7 ms, frame ~17-22 ms.

## 0.21: no feedback cap, lamps
- 0.20's cap `min(albedo*strength, 0.8)` made BounceLight 4 ~3x weaker on bright paint (user: "the effect is gone").
  0.21 takes our own bounce/lamp light out of the snapshot instead (PS_Snap subtracts albedo*(1-spec)*GI, G-buffer
  diffuse/spec SRVs kept from the sun pass), so no feedback and no cap.
- The additive G-buffer (AdditiveSampler) holds environment reflections, not emissive: lamps cannot be read from it.
- Lamp finder: PS_Emit, one pixel per 32x32 tile of the snapshot: pixels brighter than LampThreshold x average
  (top mip) within 300 m -> centroid (world, via this frame's camera record + depth) and intensity = radiance x area.
  Staging read-back ring of 4, Map DO_NOT_WAIT >= 2 frames later. CPU clusters (1.5 m), matches to a world list
  (2 m, EMA), drops lamps not re-found 4 times while on screen, or unseen 8 s. Used after 3 sightings, 32 best
  (intensity / distance^2) go to cbuffer b6; PS_Half adds them (wrapped Lambert, smooth range) to the bounce target.
- Harness 'e': a 4x4 bright spot -> exactly one light at the spot's world position.
- Views: 21 bounce + lamps x4, 22 bounce source (green = last frame, red = sun-only fallback), 23 lamps alone x4.

## 0.22: lamp map
- User: found lamps "float" (screen-space detection). Fix: a persistent world lamp map `scripts\NFSLight_lamps.txt`
  (x y z r g b per line). LampSource 0 found / 1 map + found (found within 2.5 m of a map lamp skipped) / 2 map only.
- Editing: Shift+K add at the screen centre (snaps to a found lamp within 3 m, else ManualLampPower warm white 30 cm
  off the surface), Shift+J delete the map lamp within 4 m of the aim, Shift+L learn found lamps seen >= 6 times
  (merge within 2 m). LampAutoLearn adds lamps seen >= 60 times (no merging, so map lamps do not drift).
- Aim point = second row of the camera record (PS_Cam reads depth at uv 0.5).
- Map lamps fade by day: key light luminance ~6 by day here (cb0[2] = 7.7 5.8 3.5); fade from 0.5 to 2.5, level LampMapByDay.
- View 24 = editor: map lamps green dots, found yellow, red cross at the centre (copy path).

## 0.23: editor targets + free camera (DroneCam)
- Targets picked by direction from the screen centre (within 3 deg, < 250 m), not by distance to the surface under
  the cross (lamps hang in the air, the cross hits the wall behind). Red ring = map lamp Shift+J deletes, white ring =
  found lamp Shift+K adds; LampCB.tgt[2]. Rings drawn through walls.
- Free camera lives in DroneCam (it owns the camera matrix, Cam_Post): FreeCamKey = VK_OEM_7 ('), WASD, R/F or
  PgUp/PgDn, arrows / mouse (cursor re-centred), Shift x4, Ctrl x0.25; car controls suspended (crash-scene switch).
  Yaw sign follows the game's handedness (det of R,U,F).

## 0.25
- Gotcha 12: the late pass (air / editor, at the first post-processing shader) replayed with the game's constant
  buffer *objects* saved at the sun pass; the game maps new contents into them later in the frame, so the camera /
  light seen there could be another pass's. Symptom: editor markers not where the lamps are. Fix: CopyResource the
  VS cb0-3 and PS cb0-1 into our own DEFAULT buffers at the sun pass (KeepCopy) and bind those late.
- Editor pointer = screen centre (free camera turns with the mouse all the time); while an arrow is held the mouse
  moves a pointer of its own and DroneCam stops turning (export `NFSLight_MouseCaptured`).
- DroneCam: in free camera the game's idle scene (~60 s without input, `gameplay camera hidden`) is overridden by
  setting the active bit obj[-0x4C] |= 8 (FreeCamKeepActive=1). Unverified whether the renderer follows it.

## 0.27
- Gotcha 13 (d3dcompiler_47 bug): in PS_Editor `G[L1.w]` (camera) inside a [loop] compiled to `cb0[r0.w]` with r0.w
  still holding another value (dist + 0.5); `mov r0.w, cb5[1].w` came only later. Camera read as 0 -> every lamp
  dot clustered far off the map. Found with harness test 'd' (lamp at a known point -> known pixel).
  Fix: take the camera from this frame's camera record texture (t28). Checked the disassembly of the other shaders:
  their cb0 indices are loaded before use. Lesson: when a shader result looks "camera at origin", read the asm.
- Editor targets now picked in screen space like the click (24 px).

## 0.29: lamp shading
- User: next to a lamp the car looks like plasticine (no gloss). Causes: lamp light was diffuse only, half res
  (normals lost in the depth-only upsample), with 15% wrap. Now LampShade in the full-res sun pass with the game's
  own BRDF (diffuse x (1-spec) / pi + normalised Blinn-Phong with Fresnel, gloss from N.w), no wrap, 1/(r^2+0.25).
- The game's V = normalize(t1.xyz) points to the camera (t1 = (depth - w) * rel, depth - w < 0).
- PS_Snap takes the lamps' diffuse light out of the snapshot (no feedback into bounce / the lamp finder).
- Groups (0.28): NFSLight_lamp_presets.txt (name hue sat power), map lamp's 7th number = group (-1 custom).

## 0.30: lamps follow their posts (image based)
- Probe pass (PS_Probe, 64x1, b7 list): for up to 64 on-screen map lamps within 150 m, brightest snapshot texel in a
  5x5 around the projected lamp, visibility (scene distance there >= lamp distance - 1 m), frame average, day factor.
  CPU (read back like the lamp finder): at night and visible: base = brightest seen; dark (< 30 % of base and below
  LampThreshold x average) for 6 checks -> out (fades over a few frames); glowing again -> back. Not saved.
- Works for lamps sitting on a bulb (found ones, Shift+K on a ring). Hand-placed lamps with no glow never go out.
- Alternative not done: the game's breakable-prop state in memory (needs RE with the user knocking a post down).

## 0.31: object research tools (image-based lamp breaking dropped at the user's request; 0.30 reverted)
- Game names found in the exe: PropInstanceList / PropObject resource types, ResetProps, "prop impact".
- objtools.inc: Shift+O in the lamp editor, then LMB on an object:
  1 pick = every main-view geometry draw before the lighting (RT of screen size + DSV, g_frameSun == 0) replayed into
    the pixel under the cross (scissor clone of its RS state, depth EQUAL, no writes) inside an occlusion query;
    the last one with samples is the visible object. Logs it and how widely each VS cb pointer is shared.
  2 next frame: draws of the same mesh (kind/counts/IB/offset/VS) copy VS cb0-7 (+ instance VB slice) to staging,
    query again; nearest float triplet (rows or 4x4 columns, camera position excluded) = object position.
  3 worker thread scans committed memory for that triplet (tol 0.01), 4 watches 1 KB around 48 hits for 3 min
    (first change of each dword, bursts, summary); once a second a check frame logs the mesh draws' positions.
- Synthetic test (ltest/objtest.cpp): 3 quads, near one wins, position found in cb1 +48, scan finds it. Gotcha: the
  default rasterizer culls the test quads (CULL_BACK) -> nothing drawn; the test needs CULL_NONE.
- Lamp map lines may carry an object position (columns 8-10); the editor draws a cyan line lamp -> object.
- Checklist for the user: OBJECT_RESEARCH.md.

## 0.32: lamps tied to breakable props (from the research log, kept as _NFSLight/research_objects_2026-10-12.log)
- Render side: lamp posts are one mesh (DrawIndexed 1731 indices) drawn per instance; the world matrix is in VS cb1
  (rows, translation at +48). Pointers of VS/IB change between sessions; positions are stable.
- Memory (two posts, same layout, both in one heap block 0x2B9Bxxxx = the prop instance pool):
  A-48/-32/-16 axes (rows, w=1), A+0 position, A+12 = 1, A+16..+44 velocity/spin (0 standing, e.g. -10.7 -2.3 9.9
  when hit; +28 = 447.04 and +44 = 1490.13 appear on hit, same for both), A+140 flags 0x01010400 standing ->
  0x01010C00 hit -> 0x00000C00 later, A+156 radius 2.51 (grows when moving), A+172 0x00FF0003 -> 0x00FF0103.
  Never changing copies (0x0E43..., 0x3E6E5D.., 0x40A1AD..) = placement data; 0x2BF0/0x2BF1.. = a render list
  re-sorted every frame (not state).
- proplink.inc: worker thread finds the standing instance by exact position + that pattern (known blocks first, full
  private memory at most every 15 s); every frame PropAlive/PropHit; KnockedLamp 0 = flicker + out, 1 = the light
  falls with the post (lamp kept in the post's local axes). GONE until found standing again.
- proptest.cpp: fake instance -> LIT, knocked -> out / falls (position follows the tipped axes), gone, standing at a
  new address -> found again in the learnt block.
- Object tools: tying a lamp skips the research scan; up to 128 draws of the mesh compared (32 was too few).

## 0.33: lamps on every post (templates)
- Shift+I on a lamp tied to a post (picked this session): template = mesh (index count, start, base vertex, stride),
  VS cb slot / offset of its matrix (cb1 +48, rows before it), all lamps tied to that post in its local axes.
  NFSLight_lamp_templates.txt.
- Every 8th frame the draws of template meshes copy that cb (max 96), read back >= 3 frames later (DO_NOT_WAIT):
  every upright post (row 1 y >= 0.995) with no lamps tied gets the template's lamps, tied; an untied hand lamp within
  2 m of a bulb is tied instead of adding one. autotest.cpp: rotated post, repeat, lying post, hand lamp - all right.
- Gotcha: `near` is a Windows macro (windef.h) - not a usable variable name.

## 0.34-0.35
- 0.34: templates take the post's axes from the pick-time constants (g_obM) - a second kind of post was never "found
  standing" because the memory pattern used the exact flags of the first kind; standing = bit 0x800 clear + 0x400 set.
- 0.35 light zones (NFSLight_zones.txt: centre, half sizes, yaw deg): light from outside a zone does not get in,
  from inside not out. 16 nearest zones in LampCB; per lamp a bit mask of the zones it is in (LampCol.w, CPU);
  per pixel ZoneIn (1 m soft edge), factor = prod(1 - |pixel - lamp|). Shift+B adds one at the aim, LMB on its
  centre square selects, arrows move, I/O/K/L size and turn, Del deletes.
- Gotcha 13 again: in PS_Sun the far-air branch read G[L1.w].y with an index register holding V.x. Even with camPos
  read at the top, the compiler re-read it lazily there. Fix: read it in a 1-iteration [loop] at the top.
  tools/idxcheck.py now checks every dynamic cb0 read in the disassembly (the index must come from cb5 or iadd).

## 0.36-0.38
- 0.36 zone handles (side squares stretch one side, ring turns, arrows move), soft edge per zone; new zones at the aim
  only if it is nearer than 60 m (the cross on the sky put them far away).
- 0.37 zone channels: zone channel 0 = all lamps, N = only lamps with channel N; per lamp an "acts on it" mask in
  LampPos.w (bit 0 = map lamp, bits 1.. = zones). Lamp file: 11 numbers when a channel or object is set.
- 0.38 menu (menu.inc): coloured GDI pieces per line, groups as an accordion (only the selected one open), choices shown
  as words / ON-OFF, U = view list (I/O choose, view changes at once), blocks: title, groups, selected lamp/zone,
  keys, load in grey. menutest.cpp renders the menu to PNG offline. New lamps take the colour/group of the last lamp
  edited by hand (ini key NewLamp).

## 0.39
- Auto lamps stayed "searching": the strict standing pattern (flags of the first post kind) rejected other kinds, and
  the request queue (64) overflowed. Now pools are learnt by AllocationBase (one heap ~11 MB, not 11 sub-regions);
  inside a pool a "loose" match = exact position + w 1 + zero velocity + orthonormal rows (render copies / placement
  data have pointers at +16); loose props are hit when moved > 0.3 m or tipped (row 1 y < 0.97). Queue 256, dedup.
- WaitQuery waited 2000 tries, not time: a busy GPU made picks fail ("nothing under the cross"). Now up to 250 ms.
- Undo/redo (Ctrl+Z / Ctrl+Y, 24 snapshots of lamps + zones, K/L repeats coalesced), Ctrl+C / Ctrl+V lamp settings
  (Ctrl+Shift+V: every lamp within 30 m). LampReach max 300 m.
- Gotcha again: a comment added by sed swallowed the rest of a line (`... // note g_map[i].propNext = 0; }`).

## 0.40 (2026-10-13)
- Templates made a new lamp for a knocked post: it slides away upright for a moment, and the auto placer saw a
  "new standing post without lamps" (it only matched an existing tie within 5 cm). Now a post gets lamps only if
  no tied post is within 2.5 m (horizontal, 3 m vertical) and it was seen at bit-identical position twice >= 1 s
  apart. autotest covers sliding, at rest 2 m away, moved between sightings.
- User reset: lamps and templates emptied (backups `NFSLight_lamps_before_reset_*.txt.bak`,
  `NFSLight_lamp_templates_before_reset_*.txt.bak`), templates being remade.

## 0.41 (2026-10-13): 256 lamps, screen tiles
- LampReach is now the draw distance (20..1000 m, default 200); new LampRadius (param 35, 5..150, default 40) is the
  light sphere of a lamp (shader P8.z); P7.z = reach + radius is the pixel distance limit (was a fixed 400 m).
- Lamps moved from LampCB (32) to a dynamic Buffer<float4> at t33 (256 lamps, [2k] pos, [2k+1] colour). CPU sends
  the 256 best by Lum/d^2 among those whose light sphere can be in view (cone from the camera record + 20 deg margin).
- PS_Tiles: one pixel per ~32x32 screen tile, two R32G32B32A32_UINT targets = 256-bit lamp mask (t31, t32), made in
  the sun pass right after PS_Cam with this frame's camera (t28 = current record) and rays; sphere vs the 4 side planes
  of the tile pyramid. Forward = t1 x sign(depth - w) (sky: -1), so it works with either sign convention.
  LampShade walks the set bits (lowest bit via asuint((float)b) >> 23, SM4 has no firstbitlow).
- gpu.cpp modes t / T (positive / game sign): 0 pixel-lamp pairs missing from their tile, shading with tiles equal to
  all-lamps-everywhere to the bit. Late pass saves / restores SRVs 0..33 now.

## 0.42 (2026-10-13): screen-space lamp shadows
- LampVis: 12-step march (quadratic spacing, IGN-jittered) from the pixel to the lamp through the depth buffer; occluded
  when a sample is 0.04..thickness behind the surface, or steps from behind (within thickness + half the step) to in
  front. Only the 4 strongest lamps of a pixel (by luminance of their contribution) get it, pixels < 120 m.
  Params 36 LampShadows (strength), 37 LampShadowThickness (m); cb P9. PS_Snap subtracts unshadowed lamp light.
- gpu.cpp mode s (wall, box, lamp): 82% of the expected shadow dark, misses only at its outer 1-2 px, 0 false.
  Limits: off-screen casters cast nothing; thin objects in front of far walls can give a halo (thickness).

## 0.43-0.44 (2026-10-13): night ambient, shadow research, lamp shadow maps
- NightAmbient (param 38, P9.z): K *= lerp(NightAmbient, 1, day) (day from the key light as for map lamps).
- Research (Shift+T, shadowrecon.inc; CreateVertexShader hooked at device vtable 12 and reflected): the sun shadow
  map is one atlas 2730x8190 (HD Effects ShadowRes 2730), D24 (f44), 3 cascades as viewports at y 0 / 2730 / 5460,
  depth only, every frame. Widest cascade: ~500-1500 draws, no car shaders; near ones 23-321 (some cars). The VS view is
  ViewProjectionModified (gGlobalCB, offset 0/16/32/48/112/128 by variant): rows x, y, depth (world, column vector),
  row 3 = (z scale, z bias, w scale, w bias): sun cascades (0.001, 0, 0, 1) = ortho; main camera (1.0005, -0.2, 1, 0)
  = perspective, near 0.2. world (gObjectCB) is row-vector, translation in row 3. Other targets: 2048^2 depth-only
  (623 draws, a 90-degree view straight along +y from the camera), 1024^2 cube-ish envmaps, G-buffer 5120x1440 (= the back buffer: the user has a 32:9 monitor, NOT SSAA).
- Lamp shadow maps (lampshadow.inc): 32 slots x 5 faces (+x -x +z -z -y) of 256^2 D32 in one array (t34). In the widest
  cascade every draw with a known non-car VS is replayed once more into this frame's face (one face a frame, never-
  drawn first, then oldest) with our constants (zeros + the face view at the VS's offset), own CULL_NONE rasterizer,
  viewport, then the game's cb / DSV / viewport / RS restored. Faces 1.08 x 90 degrees, near 0.1, far = light radius.
  Slots go to the strongest map lamps sent (score order), kept per lamp, redrawn when it moves.
- Shader: LsFace (same axes table), linear depth d = n*a/(a - z); soft (4 strongest lamps): 8-tap blocker search,
  penumbra = LampSize * (dr - db) / db, 12-tap filter; the other lamps 4 taps. Lamp buffer is 3 entries a lamp now.
- gpu.cpp mode m: game-style VS + imitated widest cascade through the real LsAfterDraw; a box not in the depth buffer
  shades the wall: 100% of the inside dark, 0 outside, soft edge.

## 0.45-0.49 (2026-10-13): optimisation with the bench
- Bench (bench.inc): B = selected setting, Ctrl+B = list; on/off/on/off, 30 settle + 90 measured frames each, raw
  GPU frame / passes / CPU frame; results next to the settings and as a sorted table in the log (bench:).
- Night 1 (0.47, 5120x1440; correction 0.61: a 5120x1440 32:9 screen, not SSAA): whole mod +16 ms GPU frame (10 -> 26). Lamp light +7.4, lamp maps +6.1
  (the replays: objects a frame 50 -> 250 = +3.5 ms, ~14 us a draw), light radius 5 -> 40 m +5.0, contact +1.1.
- 0.48: SoftSunShadows switch (P10.x); lamp map faces drawn once (redrawn only if the lamp moves or the camera gets
  2x closer than when drawn: the cascade's casters are around the camera); zones skipped for lamps and points
  outside every zone; budget default 100. Night 2: whole mod +9.2 ms; soft sun +0.85, maps +0.86, lamp light +3.2
  (sun pass +3.5), radius +3.9, contact +1.35, bounce +1.3.
- Gotcha 14: HLSL ?: evaluates BOTH sides. `useHalf ? halfContact : ScreenContact(...)` ran the full-resolution
  march every pixel anyway (contact +1.25 ms in the sun pass, AO too). Real [branch] ifs now.
- Gotcha 15: snap is nested in the air pass's timer: "mod passes" counted it twice. Fixed (air = with snap).
- 0.49: PS_Lamps: lamp light alone into an RGBA16F target at the shown size (backbuffer, or half with LampResolution)
  right after the half-res passes (t28 = this frame's camera); the sun pass and the snapshot read it at t35 (P10.y).
  Harness: identical to the in-pass result (max difference 0).

## 0.50-0.53 (2026-10-13): the look, sky occlusion
- 0.50: lamp light texture read back depth-aware (4 texels, weight by surface distance in its alpha): half size
  then differs from full by 0.00006 mean on a plain material (gpu m: random albedo cannot be compared between sizes).
- Post chain (exe shaders): exposure = 1x1 HDRToneMapping texture (w), downsample to RGBM /128; final pass =
  SamplerSource (+ distort, DOF) + SamplerSplatter (screen dirt) -> 3D colour cube (ColourCubeScalesOffsets); then HUD.
  No real tone curve: clip at 1 then the LUT.
- 0.51-0.52 grade.inc: after the final pass (found by "SamplerSplatter" in its resources) the target is copied (with
  mips) and PS_Grade (b12, VS_Overlay full screen) draws over it. Exposure, contrast around mid grey, shadows /
  highlights, soft shoulder, clarity (vs a blurred mip), dehaze (veil = share of the average, max 60% of a pixel),
  WB, saturation / vibrance, split toning, CAS-like sharpen, vignette, bloom (mist: lerp to blurred mips + glow of
  the bright ones), grain. Presets (LookPreset): overcast photo (matched to the user's DLSS-5 reference shots:
  sat 0.17, rgb 0.339/0.344/0.317 vs refs 0.34/0.35/0.31), clear and punchy, warm film. gradetest.cpp runs
  GradePass on a screenshot. Bloom / grain first versions were too weak (threshold 0.45 linear; grain 0.12).
- 0.53: SkyVis in PS_Half: 4 tangent directions x 6 steps out to SkyOcclusionRadius, horizon sine with distance
  fall-off, into the AO channel; PS_ABlur smooths that channel 4x4 depth-aware into hrt[5], which the sun pass reads.
  gpu k: open wall 1.0, wall next to a 1 m step 0.77-0.81, step face 1.0.

## 0.54 (2026-10-13): screen-space reflections, wet ground
- Late pass: PS_Snap writes 2 targets: [0] the snapshot minus our own light (bounce source), [1] the whole scene
  (hrt[6], mips) = the reflection source. PS_SSR (half, into hrt[5], reused after the sun pass read the smoothed AO):
  24 quadratic steps out to min(ReflectionDistance, 40 m + dist), hit = 0..0.3+0.08t behind, 4 halvings; a ray that
  ends on sky takes the sky; mip by roughness and ray length; screen-edge fade. PS_SSRApply (full, dual-source
  blend before the air): the game's Fresnel (Sp.rgb + (1-Sp.rgb) Sp.w f5), a water film's on wet up-facing
  ground (gloss -> 0.9, x0.65 darker). Params 64 Reflections, 65 WetGround, 66 ReflectionDistance; cb P12.
- gpu w: floor + wall with the screen position as the "scene": every reflection hit within 5% of the true mirror
  point (mean 1.1%).

## 0.55-0.59 (2026-10-14): reflections fixed up, atmosphere
- 0.55: menu g_order[64] overflowed at 67 settings (skipped items, dead groups) -> 256. SSR: wet ground flattens the
  normal for the ray (bump maps scattered it: noise), 4x4 depth-aware smoothing, 28 jittered steps.
- 0.56: temporal SSR (history ping-pong, reprojected with the previous camera record at t28 + this frame's at t40),
  walls reflect only at glass gloss (facades shimmered), sharp reflections from the full-size scene (t39).
  gpu w ... x: frame-to-frame flicker 0.31 -> 0.026.
- 0.57: variance clipping (mean +- 1.25 sigma), history weight by the neighbourhood's noise (0.3 smooth car paint ..
  0.9 rough wet asphalt): no trails on the moving car; distance check 1.5%. 0.58: ReflectionScale (% of the screen).
- 0.59: LampGlow in PS_Lamps: closed-form in-scattering of each tile lamp along the view ray (atan form), within the
  light radius; also on sky pixels (the lamp texture's alpha = 6e4 there; the sun pass adds it to sky and far
  scenery). AirLight: HazeBrightness factor, warm city glow at night (NightHazeGlow). Params 68-70, cb P14.

## 0.61 (2026-10-14): lamp light hybrid
- Correction: the back buffer is 5120x1440 (32:9 monitor); "the screen's" sizes = full size, half = 2560x720 (1/4).
- PS_Lamps writes a 3rd target: the pixel's strongest lamp (index + 1, shadow x zone factor) and leaves its highlight
  out; the sun pass redraws that one highlight at full size (LampSpecOne). Same-size harness: identical to in-pass.
- Bench night 3 (screen-size lamps, reflections 0.2 at 70%): whole mod +15.9 ms; lamps pass 7.0 (half: -5.0),
  radius 5->40 +4.8, reach 20->100 +3.1, reflections +2.3 (+1.0 for 30->70%), sky occlusion +1.2, look +1.0.

## 0.62-0.63 (2026-10-14): headlight beams
- Light shaders found by reflection (NameShader): kind 1 = batches of 4 lights (deferred_lightPositions/Colours/
  Directions arrays in cb1, positions camera-relative), kind 2 = projected spot (deferred_lightProjectionMatrix).
  Recon at night in traffic: NO batch draws (traffic lights are sprites/emissive, not lights); the player's headlights
  = 1 spot draw in the main view (and 1 in the 1024^2 road reflection view), in the sun pass's run.
- Spot cb1 (112 B): attenuation (0, 0.25, 10) -> 1 / (x d^2 + y d + z); colour 11.5; position camera-relative
  (~(-2.5, -0.97, 7.65) at the chase camera); rows M0..M3: clip = P.x M0 + P.y M1 + P.z M2 + M3 (P camera-relative,
  from inverseViewProj in cb0); inside if |xyz| < w; pattern t2 at (u, v), shadow t15 sample_c at (u, 1 - v), z.
- headlight.inc: after that draw on the main target: CopyResource of cb1 into our CB (b8), keep t2 / t15 / s15.
  PS_Lamps: 20 jittered samples along the view ray (to 70 m) inside the spot's frustum, pattern x attenuation x
  shadow, into the glow target (added by the late air pass, over transparents). gpu m: inside the cone 0.13, outside 0.

## 0.64-0.65 (2026-10-14): headlights tuned, soft headlight shadows
- Beam: x0.0005 (was 20x too bright), its own fall-off in the air 1 / (1 + d^2 / L^2), L = HeadlightBeamLength (20 m).
- GameHeadlights: the game's spot draw gets its blend state with SrcBlend ONE -> BLEND_FACTOR (factor = setting) in
  BeforeDraw, restored in AfterDraw (hlblendtest: 0.5 + 1.0 x 0.3 = 0.800, state restored).
- Soft headlight shadows: the game's spot shader with shadowMap0 comes in 2 variants (A: position from gGlobalCB
  inverseViewProj and TEXCOORD0.xyz; B: from the view ray TEXCOORD1). A copy of each (embedded source in
  headlight.inc, compiled at first use) with a 16-tap Poisson PCF (radius HeadlightShadowSoftness texels, b9) is bound
  in PSSetShader instead (g_lastPS stays the game's). hltest: copy == game to the bit (both variants, soft off);
  a straight shadow edge's transition 28 -> 44-47 columns at 3 texels.

## 0.66-0.67 (2026-10-14): traffic lights from the image
- Lamp buffer 4 entries a lamp: + x (slot / -2 = car light, own radius, car flag) and d (spot direction, cone cos).
  LampWindow: own radius window x spot cone; tiles use each lamp's radius; no glow for car lights.
- Car lights = lamp-finder clusters at road level (camera y -3 .. +0.5), not within 3 m of a map lamp, red (tail) or
  near white (head: cone 63 deg towards the camera, flat). Map-only lamp source only.
- 0.66 in game: they blinked all over the wet road: the finder caught glints / reflections (and our own light's
  highlights, a feedback loop). 0.67: PS_Emit writes the bright pixels' mean normal y (o.p.w = 2 + ny); clusters
  facing up (ny > 0.6) are glints; tracked round to round (same colour class, within 3 m, position lerp 0.6), used
  from 3 rounds seen, faded in over 4 and out over 4 misses. cartest: a moving red light used, a glint never, a
  one-round white spot not.

## 0.68-0.69 (2026-10-14): traffic lights tied to the cars
- Image-based car lights dropped (unreliable: glints, flicker). Recon of car draws (VS reflection carBits: 1 wheel,
  2 damage, 4 bones): traffic = VS with g_damageConstants + gvDamageVolumeParam (no bones); every part of a car has
  the same gObjectCB.world (rows x, y, z axes, row 3 position on the road). The player's car: bones VS. Its
  headlight spot (camera-relative) in the car's axes: (0.04, 0.73, 2.21): z forward, y up.
- carlights.inc: per traffic draw on the main target CopySubresourceRegion of the 64 world bytes from the VS cb
  into a staging buffer (ring of 4, 256 draws); read 2+ frames later without waiting, equal matrices merged,
  cars followed (nearest within 4 m of the predicted place), speed smoothed, lights placed at position + speed x
  frames since read. 2 headlights (+-0.65, 0.65, 2.1, cone cos 0.55 forward, slightly down) and 2 tail lights
  (+-0.6, 0.85, -2.2, red, wide backwards) as lamps (map-lamp day fade, own reach, no glow, no shadow maps).
  cbcopy: CB -> staging region copy works. carfollow: 3 parts -> 1 car, headlight error 3 cm -> 0 at 0.5 m/frame.

## Traffic lights on the car, same frame (0.70)
- User: lights jitter and lag behind the cars; parked cars glow too.
- The world matrices of this frame's traffic draws also go to a GPU buffer (t46). Lamp-fix pass (PS_LampFix, 1024x1
  RT over the lamp buffer, before the tile pass): each car light (X.w = light index + 1) finds the matrix nearest to
  the CPU's predicted car place and is rebuilt from it (position + spot direction/cone); no matrix -> colour 0.
  The CPU only chooses the cars (stage times in QPC seconds, speed per second, every ready capture read).
- Parked cars: lights only after the car was seen faster than 1.5 m/s. lampfixtest: turned car hit to 1 mm.

## Truck lights from mesh bounds, stricter "driving" test (0.71)
- User (0.70 test): much better; trucks need other light places; parked cars sometimes lit, and knocked ones light up.
- Mesh bounds: CreateInputLayout hooked (device vtable 11) -> POSITION format/offset/slot per layout. Each traffic
  draw's mesh (IB + start/count/base, VB + offset/stride) is read back once: index range to staging, then the used
  vertex range; decoded (float3/float4/half4/snorm16x4) to local bounds; 3 new meshes a frame, never waits.
  Logged as `car mesh N: fmt .. -> x .. y .. z ..` (first 200). A car's bounds = union of its parts (all known),
  kept if sane (L 2.8-18, W 1.2-3.4, H 0.8-5 m, bottom near 0). Lights: heads (cx +- (W/2-0.3), min(0.47H,1.15),
  front-0.2), tails (cx +- (W/2-0.25), min(0.6H,1.2), back+0.15); else the 0.70 car defaults.
  The local place goes in the upload's P.xyz (the fix pass turns it into world); D.w = heading.
- Following: pairs (car, track) within 3 m and heading dot > 0.7, closest pairs first (greedy-per-draw let a
  passing car's track jump onto a parked car and keep its "moved" flag). GPU match: 2.5 m and heading cos > 0.7.
- Lit only after 2.5 s seen driving: speed > 2 m/s, velocity along its own forward axis (cos > 0.94), speed change
  < 6 m/s2; a sideways slide / hard stop before that resets it. Stays lit once lit.
- Tests: lampfixtest (truck light on a turned car exact; wrong heading -> dark), meshtest (half4 at offset 8 of a
  24-byte vertex, 16-bit indices, start 6 base 4 -> exact bounds and light places). Not yet seen in game:
  the real traffic vertex formats (check the `car mesh` log lines), trailers (own matrix: would get headlights).

## Timing (0.19)
- GPU: D3D11 timestamp queries per pass (game sun draw, copy, half-res, GI blur, sun, air, overlay) + whole frame,
  read 5 frames later with DONOTFLUSH (never stalls). CPU: QPC between Presents, and time spent in our hooks.
- Overlay line 3-4; log line `timing:` every 10 s.

## Tools
- In-game capture: Shift+U → `scripts\NFSLight_capture\*.png` (1280x720 debug buffers), read with an image viewer.
- `um win shot/drive` available for screenshots/input — ask the user first (game has online modes).

## Traffic lights back, front/rear settings, lamp editor air (0.72)
- User (0.71): traffic lights gone; wants separate headlight / tail light settings; lamp editor view darker.
- Cause 1: the "driving" test compared the per-read speed with the previous read (acc < 6 m/s2 over ~30 ms):
  frame-time jitter in the stage timestamps made that fail nearly always -> drive reset -> never lit.
  Now: speed vs its own 0.5 s average, jolt = |diff| > 3 m/s; lit after 2 s forward (cos > 0.9), reset only by a
  jolt or a sideways slide before it is lit.
- 0.71 log: 1 mesh read in 4 min, fmt 13 (R16G16B16A16_SNORM, stride 44) with tiny bounds -> traffic positions are
  packed (scale elsewhere); the sanity check falls back to the car defaults. 0.72 logs why meshes fail
  (`car meshes:` every 1800 frames) and dumps the traffic VS disassembly to scripts\NFSLight_carvs.txt (3 shaders)
  to find the unpacking.
- Lamp editor (view 24) did not draw the air pass (drawAir list) -> no haze / glow -> darker. Added 24.
- Params 77-84: TrafficHeadBrightness/Warmth/Saturation/Cone, TrafficTailBrightness/Saturation/Reach/Cone
  (76 TrafficLightReach = headlights). Cone cosine goes in the upload's X.z as 1 + cos (still > 0.5 = car light).

## Far traffic, faster switch-on, mesh bounds working (0.73)
- User (0.72): parked cars fine; traffic lights come on ~2.5 s late and only near; far cars never lit.
- Delay: a new track started with v = 0 and ramped (0.35/read) -> the jolt test (speed vs 0.5 s average) fired for
  ~1 s. Now the 2nd read sets v directly and the average to it; lit after 0.6 s driving.
- Range: cut at 100 m -> 300 m; car-light score x3 (tails ranked as their car's heads) against the 256 places.
  kCarDraws 256 -> 1024 (a car is 10-20 draws: 256 held ~15 cars), cars 64 -> 128.
- 0.72 log: every mesh failed on "vertex range 0 + 65536": strip-cut indices 0xffff. Skipped now.
  NFSLight_carvs.txt (3 traffic VS): POSITION is R16G16B16A16_SNORM x 10 (`mul r0.xyz, v0.xyzx, l(10,10,10,0)`),
  world rows at cb1[24..27]. Decoder scales snorm by 10. meshtest: snorm x10 + strip cuts -> exact bounds.

## Lights out of view, parked guard, per-model light places (0.74)
- User (0.73): trucks fine; lights vanish when looking away and appear 0.5-1 s after a car enters the frame
  (only cars drawn are known); some models' lights a bit off; a hit parked car lights up for good.
- 0.73 log: meshes now read (115 done, no failures), most lit cars have bounds.
- Out of view: tracks kept 4 s after the last draw; lights placed at the predicted pose (speed for up to 1.5 s,
  then held; dropped after 3.5 s). Fix pass: no matrix -> axes from the heading (D.w) at the CPU place.
  lampfixtest: car not drawn -> lit at the expected place.
- Switch-on: 0.25 s of steady forward driving (0.6 before). Parked guard: standing > 1 s before ever being lit
  -> needs 4 s of driving (a knocked car rolls shorter).
- Per-model corrections: params 85-90 (AimedCarHeadOut/Up/Forward, AimedCarTailOut/Up/Back). While one is selected
  in the shown menu, the lit car nearest the screen centre (within 150 m) blinks and is edited; its model is known
  by bounds L/W/H within 12 cm; saved at once to scripts\NFSLight_carlights.txt. meshtest: offsets applied exactly.

## Lit cars remembered for a minute (0.75)
- User (0.74): light places tuned for all models (4 in NFSLight_carlights.txt, backup _NFSLight\*_2026-10-14.txt.bak);
  cars standing long at crossings lose their lights. No parked cars in traffic: a car that drove lately stays lit.
- Cause: a car out of view (houses, behind the camera) > 4 s was dropped; seen again standing -> new track ->
  "parked" -> dark.
- Now: lit tracks kept 60 s after the last draw (unlit 4 s; when full, the longest unseen makes room).
  Matching prediction capped at 1.5 s. An unmatched car takes a lit track out of view (> 0.3 s) within 15 m on the
  same heading (it drove on and stopped): keeps its lights, speed restarts. Out-of-view lights: moving 3.5 s,
  standing 20 s. A car first seen standing needs 2.5 s of gentle driving (was 4).
- cartrack test (30 reads/s, jitter): A lit at 0.3 s and kept after 10 s out of view, reappearing standing 25 m on;
  B knocked from rest never lit; C first seen standing, drives off at 1.5 m/s2 -> lit at 5.9 s.

## Ghost lights, crash, parked truck (0.76)
- User (0.75, lamp-editor shot): lights left hanging where a car was; a crashed car's lights off it; a truck lit.
- Lights of a car not drawn for > 6 frames whose place is on screen (> 4 m away) -> dark (it is not there);
  the out-of-view keep now only works out of view.
- GPU match 3.5 m, heading cos > 0.4 (a car spun in a crash; the CPU's heading is frames old).
- Track takeover out of view: only ahead along its heading (-2..40 m), within 1.8 m sideways (its lane), same
  size (L/W within 0.3 m when both known). The 0.75 rule (15 m any direction) let a parked truck take a lit track.
- lampfixtest, cartrack still pass.

## Sky research (0.77)
- User: the sky is plain, no clouds. 0.76 Shift+T: the lighting run (5120x1440 f1, 48 draws) starts with a pixel
  shader reading BaseCloudSampler..4 and BaseCloudColour: the game has a cloud sky shader, drawn first.
- skyrecon.inc: sky-like PS (cloud/sky/moon/star/atmos in names) disassembled at creation -> scripts\NFSLight_sky.txt;
  Shift+T: main-view draws listed by PS (`sky: draw ...`, blend state), first draw of each sky PS dumps every used
  constant (name = values from the bound buffers) and its textures (size/format/cube).

## Our sky (0.78)
- 0.77 sky research (NFSLight_sky.txt + Shift+T at night): main sky PS 784FFAB8, Draw(1080) dome, first in the
  lighting run. cb1 gObjectCB: BaseCloudColour, CloudParamsPS, CloudParamsPS2, KeyLightDirAndXZLength, SunColour.
  sky = pow(sat(dot(v, KeyLight)), SunColour.w) * SunColour.rgb + lerp(GradB, GradA by v4.w)(v4.z) * BaseCloudColour.w,
  then 4 layers: lerp(sky, tex.rgb * BaseCloudColour.rgb, sat((tex.a - CloudParamsPS[i]) * CloudParamsPS2.y)).
  Night values: colour 0.0187/0.0175/0.0167 w 0.25, thresholds 0.455 1 1 1 (3 layers off), sharp 0.956,
  key light (-0.70 0.38 0.60), SunColour 0.0068/0.0097/0.0121 pow 32. Cloud textures 256x64 (fmt 9), gradients 1D.
  Variants with SecondaryCloudSampler (512x512 BC1) render the reflection cube (not replaced).
- sky.inc: PSSetShader swaps the main sky PS (BaseCloudSampler4, no SecondaryCloudSampler, GradientTextureA at t5,
  5 inputs) for ours (same inputs, + b11 SkyCB): the game's sky, its layers with thresholds - 0.6 x SkyGameClouds,
  coloured + city light; our cloud layer: 5-octave value-noise fbm on d.xz / (y + 0.06), wind, self-shadow toward the
  key light; day = sat((Lum(SunColour) - 0.03) / 0.3) (guess: day values not seen yet); by day sun-lit, at night city
  glow from below; city glow at the horizon; stars (0.4% of cells, twinkle) high up at night.
  The game's sky constants logged every 30 s (`sky: game cloud colour ...`) to calibrate day/night.
- Params 91-98 (menu SKY): Sky, SkyGameClouds, SkyClouds, SkyCloudBrightness, SkyCloudScale, SkyCloudSpeed,
  SkyCityGlow, SkyStars. skytest: offline renders (_NFSLight\skytest_night/day.png, day constants guessed).

## Volumetric clouds, cloud shadows (0.79)
- User (0.78 shots, day/sunset/night): good, but clouds flat; at full cover the day should go overcast.
- 0.78 never logged the game's sky constants: the game binds cb1 AFTER PSSetShader -> logged now at the draw
  (AfterDraw, every 30 s).
- Clouds now in the world: slab 1200..2300 m; cover = tiling 2D fbm texture (256^2, 6 octaves, at t8) over
  5000 m x SkyCloudScale, wind 9/3.5 m/s x SkyCloudSpeed; density = cover x height gate (flat bottoms, tall where
  thick) eroded by a tiling 3D billowy noise (32^3 inverted Worley + value noise, t9, 900 m). 20 steps over
  <= 4500 m of the slab, white-noise jitter per frame; light: 2 samples toward the key light (100/400 m), Beer +
  0.55 x exp(-0.2 od) multiple scattering, phase 0.55 + 1.8 pow(cos, 8); ambient sky above, city below at night.
  Fade with distance exp(-t0/40 km) and at the horizon line. Sampler: our linear-wrap at s7.
- Sun pass: F *= CloudShadow(world, -Ld) (cover where the ray to the light crosses 1650 m; NFSLight.hlsl, t47 + b11
  bound by SkyBindForSun). Param 99 SkyCloudShadows (0.85): at cover 1 the direct light is 15% -> overcast.
- skytest: _NFSLight\skytest_volume_day.png. Not yet measured: the GPU cost at 5120x1440 (bench B on Sky).

## Clouds after Horizon Zero Dawn (Nubis), quarter-res cloud pass (0.80)
- User (0.79 shot): clouds smeared into vertical columns; wants real clouds (cumulus, rain clouds, cirrus) like
  Minecraft shader packs / known solutions.
- Cause of the columns: the sky's TEXCOORD0 is a dome POINT, not a view direction (0.79 normalised it): elevation
  barely changed down the screen. Now d = normalize(v1 - camera) when |v1| > 50, else v1. The sky VS is dumped once
  into NFSLight_sky.txt (VsDumpCode, all VS bytecode kept at creation) to confirm.
- Model (Schneider, "The Real-Time Volumetric Cloudscapes of Horizon Zero Dawn", SIGGRAPH 2015; Nubis 2017):
  weather map 512^2 (r coverage, g type, b cirrus, a fine; tiling Perlin fbm) over 22 km; layer 1500..5000 m;
  height profiles stratus / cumulus / cumulonimbus by type; shape 64^3 (Perlin-Worley remapped by Worley fbm,
  spread x3 around 0.55) at 2.4 km; remap(shape*profile, 1-cov, 1, 0, 1)*cov; detail 32^3 Worley fbm at 520 m
  erodes (wispy low, billowy high); density x5. Light: 5 samples toward the key light (40 j^2 m), Beer + 0.6 Beer/4
  multiple scattering, powder (not toward the sun), two-lobe HG (0.75 / -0.25), ambient sky / city by height;
  rain absorbs more and darkens the base. Cirrus 2D at 8 km, stretched fbm. Shared HLSL kCloudCommon is prepended
  to NFSLight.hlsl at compile (sun pass CloudShadow: 4 cheap density samples along the ray to the light).
- Cost: full-res march = 26 ms for a whole 5120x1440 sky (skytest2). Now a cloud pass: the game's sky draw is
  replayed (BeforeDraw now gets the DrawCall) into a quarter-size RGBA16F target with the "clouds" entry, then the
  sky draw composites it (5 bilinear taps). Whole-screen sky 3.0 ms; in game the sky is a part of the frame.
- Params 100-104: SkyCloudType, SkyCirrus, SkyRainClouds, SkyWeather (custom/clear/fair/cloudy/overcast/storm/
  cirrus: sets cover, type, cirrus, rain, shadows), SkyQuality (steps). Previews: _NFSLight\sky_presets_080.png
  (fair, cloudy, overcast, storm, cirrus; the test view's top is distorted).

## Cloud shadows really applied, less cotton wool, exact view direction (0.81)
- User (0.80 shots): much better but cotton-wool look; no cloud shadows, the sun still lights the city.
- Shadows: CloudShadow multiplied F, which scales BOTH sunOrig (the game's sun, subtracted from dest to get the
  rest of the light) and sunNew: the light just moved from sun to "ambient". Now only sunNew gets it (Fc).
- Sky VS (dumped): o1.xyz = POSITION = the dome vertex in dome space; dome world at gObjectCB cb1[11..14] (+176).
  The view direction is now R*v + (dome translation - camera): the dome matrix is read (ReadVsConst, a small sync
  copy) every 30 frames with the camera at that time; logged once (`sky: dome world ...`).
- Look: multiple scattering in 3 octaves (a=b=c=0.5, Hillaire 2016) instead of one Beer + a floor; ambient
  occluded by the cloud 280 m above (0.6..1); clouds taller where cover is dense, small and low where thin
  (profile on h / (0.35 + 0.65 cov)); detail at 330 m, pushed by the shape noise (swirl, 140 m, less higher up),
  erosion 0.38; sky under heavy cover goes grey. skytest2 whole-screen 3.2 ms.

## No stall, clouds fixed in the world, checkerboard march, cloud-shadow map (0.82)
- User (0.81): clouds better, but a hitch about once a second; clouds move with the camera, light jitters.
- 0.81 log: dome world = uniform scale 400, translation = the camera; read while g_cam was still 0 -> the kept
  "offset" was the whole camera position: directions nearly constant (clouds glued to the view), re-read every 30
  frames (a sync GPU read: the hitch, and a jump). Removed: d = normalize(v1) (exact for a camera-centred sphere).
- The sky VS constants cb1[7..14] (viewProjection rows + dome world, row 3 = camera) are copied on the GPU each
  frame into a Buffer<float4> (2, ping-pong): the march origin is the exact camera now; last frame's VP reprojects.
- Checkerboard (Nubis-style): a per-pixel branch gained nothing (warps of 32 wait for the marching pixel). Now the
  march renders at 1/8 size (W/8 x H/8) for this frame's pixel of each quarter-size 2x2 (the dome point shifted by
  ddx/ddy: fractional viewports are not available at feature level 10), then a resolve pass at 1/4: own pixel from
  the march, the others from last frame's quarter picture reprojected (bilinear), else the march stretched.
- Cloud-shadow map: 256^2 R16F, 25 m texels around the camera (snapped), transmittance at the camera's height,
  made by replaying the dome draw; the sun pass samples it where its ray to the light meets that height.
- skytest2 with a real pinhole camera (its VS must output un-normalised directions: per-vertex normalising a
  full-screen triangle bends them, which looked like a reprojection bug): whole 5120x1440 sky 2.2 ms (quality
  0.5), 1.7 (0), 3.0 (1); base sky shader ~0.8. Preview: _NFSLight\sky_presets_082.png (fair, cloudy, storm).

## Cloud history: accumulate, clamp, sharp resampling (0.83)
- User (0.82 shot): performance good, but blurrier clouds that flicker strongly in the distance.
- Causes: history replaced (not accumulated) with a fixed jitter per pixel -> neighbours disagree near the horizon
  (long steps) and flicker as they refresh in turn; bilinear history resampling every frame + 5-tap composite blur.
- Now: the march start jitter changes each visit (golden-ratio sequence on g_frame/4); resolve mixes the own new
  march 35% into the history, others keep the history; history clamped to this frame's march 3x3 min/max (+25%
  pad); history and the full-size composite resampled with Catmull-Rom (9 bilinear taps). skytest3 cost unchanged.

## ReShade-safe hooking, release folder (0.84)
- User: on another PC with ReShade (DLSS5 via ReShade) the mod stopped working; asked for a separate,
  ReShade-compatible package.
- This PC: dinput8.dll = Ultimate ASI Loader (loads scripts\*.asi), version.dll = DroneCam. ReShade proxies take
  dxgi.dll or d3d11.dll in the game folder; InstallHooks used LoadLibrary("d3d11.dll") by name -> with a proxy
  d3d11.dll it detoured ReShade's exports (inline hooks into its code). Now the system d3d11/dxgi are loaded by full
  path (GetSystemDirectory -> SysWOW64 for x86) and the real device/context under the proxy are hooked; the log
  lists the proxy/loader DLLs found in the game folder and the hooked module paths.
- Not verified with ReShade here (the other PC's log is needed if it still fails).
- Release: _NFSLight\release\NFSLight_0.84\ (+ .zip): dinput8.dll (Ultimate ASI Loader, MIT), scripts\ NFSLight.asi,
  .hlsl, .ini (current settings), lamp map / zones / presets / templates, carlights; README_RU.txt.

## Clouds: detail fades with distance, half-size option, skip what the city hides (0.85)
- User (0.83): clouds still flicker far away, too low-res (pixelated at distance), and 0.83 felt heavier.
- Far sparkle: the 330 m detail noise (32^3, no mips) sampled at 10-30 km -> a pixel spans hundreds of metres of it.
  Now the erosion weight CLD = sat(1.6 - t0/9000) (full to ~5 km, none past ~14 km; also skips the detail fetch).
- Param 105 SkyCloudRes: 1 = the cloud picture at half size (march at a quarter, checkerboard), 0 = a quarter (0.84).
  skytest3 whole 5120x1440 sky: half 3.5 ms (q 0.5), quarter 1.9 ms (was 2.3 before the detail fade).
- Hidden pixels: the march reads the game's depth (g_air.depth, t15, bound after our RT replaces the game's DSV) at
  5 points of its footprint; all < 0.99999 (the sky VS writes z = w -> 1) -> no march (transparent). Not testable in
  skytest (no depth); if the clouds vanish in game this assumption is wrong.

## 80% / 100% clouds, full backup, installer (0.86)
- User (0.85): half-size clouds much better; wants 80% and 100% too. ReShade + DLSS5 on the other PC: still not
  working (its NFSLight.log is needed). Asked for a full backup and an installer in the F: backup folder.
- SkyCloudRes 0..3: 25 / 50 / 80 / 100% (cloud picture W*s, march W*s/2 with the 2x2 checkerboard).
  skytest3 whole 5120x1440 sky: 80% 6.9 ms, 100% 9.6 ms (in game less: partial sky, hidden pixels skipped).
- Full backup: F:\DroneCam_backup_2026-10-12\9_full_backup_2026-10-15\ (game_folder: _NFSLight, _DroneCam, scripts,
  dinput8.dll, version.dll, DroneCam.ini; test_tools; game_saves). NFSLight_v071.asi.bak never existed.
- Installer: F:\DroneCam_backup_2026-10-12\Installer_2026-10-15\install.bat [game folder] [/settings]: finds the
  game (F:/C: Steam paths or asks), refuses while NFS13.exe runs (System32 tasklist/find: Git's find shadows it),
  saves replaced files to _backup_before_NFSLight_<date>_<n>, keeps existing settings unless /settings. Tested on
  a fake game folder.

## Start behind ReShade's hooks (0.87)
- User installed DLSS5 (ReShade 6.8 dxgi.dll + dlss5-feed.addon32 + d3d9.dll) here: no menu, nothing.
- 0.86 log: "cannot hook D3D11CreateDevice / ...AndSwapChain / CreateDXGIFactory(1) (unexpected start)": ReShade
  loads first (dxgi.dll in the game folder) and hooks the system exports itself; Detour only accepted the
  hot-patch start (8B FF 55 8B EC) -> no device, no hooks at all.
- Detour now chains: E9 rel32 / FF 25 [m32] / push+ret starts get a trampoline to the existing hook (ours runs
  first, ReShade's next, then the original); unknown starts are logged with their bytes. The device we then see
  is ReShade's wrapper (its vtables patched; inline hooks fall back to vtable patches on unknown prologues).

## Photo look (DLSS-like) preset, CAS (0.88)
- User: works with ReShade/DLSS5 now; asked to get closer to a DLSS5 shot (pair: 32 ours, 33 DLSS5).
- Measured (no HUD region): DLSS5 shot vs ours: mean lum 0.208 vs 0.249, p10 0.038 vs 0.028, p90 0.475 vs 0.567,
  saturation 0.173 vs 0.220, car red (0.505 0.249 0.231) vs (0.610 0.196 0.181).
- PS_Grade: AMD FidelityFX CAS (3x3) replaces the 4-tap sharpen; film curve (Gr5.x: back towards scene light, then
  extended Reinhard W=6 + lifted toe); red saturation (Gr5.y: also darkens reds, crimson not pink); highlights to
  white (Gr5.z). Params 106-108 LookFilmCurve / LookRedSaturation / LookHighlightDesat; GradeCB 96 bytes.
- Preset 4 "photo (DLSS-like)" tuned with gradetest on the user's (already graded) shot to the DLSS5 one:
  mean 0.215 / p50 0.155 / p90 0.481 / p99 0.608, car (0.522 0.250 0.238). Comparison: _NFSLight\grade_photo_preset_088.png.
- Left for later: reflections on car paint / glass, sharper wet-road reflections (the rest of the gap).

## Custom keeps your values; rain wetness by sky / material / puddles (0.89)
- User (0.88): photo preset not quite it, but keeps the new controls; going to a preset and back to custom lost the
  own values. Reflections: wet everywhere facing up (the driver's seat, roads in tunnels, grass); wants car-paint
  reflections next.
- PresetMemory (Look preset 61 -> 18 params; SkyWeather 103 -> 5): leaving custom saves the values, coming back
  restores them; changing a member under a preset switches to custom; saved in the ini (LookCustom, SkyCustom).
- Wetness(): up-facing x open to the sky (a vertical ray 0.35..35 m marched through the depth in the picture; a
  surface just in front of it = a roof / ceiling -> dry; off-picture = open) x material from the albedo (green ~0,
  colourful porous 0.45, grey 1) ; puddles: value noise over x/z (3.2 m + 0.9 m) on grey ones -> gloss 0.97, flat.
  Used by PS_SSR and PS_SSRApply (albedo now bound at t19 in both; it was null in the SSR passes). Wet darkening
  0.35 + 0.1 in puddles.
- Debug views 25 gloss (G-buffer N.w), 26 specular colour, 27 rain (blue wet, white puddles, red dry under a roof);
  captures 19_gloss, 20_specular, 21_rain_wetness (Shift+U). Needed to see whether car paint is in the G-buffer.

## Rain map from above (0.90)
- User (0.89 shots, tunnel + gas station): a hard dry patch only under a lamp (the tunnel roof did not count), dry
  patches under moving cars, a dry band from the screen edge that moves with the view: 0.89's "open to the sky" was a
  march up in the picture (anything off screen = open; anything seen above = roof).
- rain.inc: while the game draws its widest sun cascade (every building / bridge / tunnel / post, no cars), each draw
  is replayed with our orthographic top-down view (the game's packed VS view: rows x, y, depth, then z/w scale+bias;
  w = 1) into a 1024^2 D32 map, 256 m around the camera (25 cm texels), 700 draws a frame, then swapped (double
  buffer), rebuilt continuously. The game's PS stays bound (cut-outs keep holes). Shader RainOpen: 3x3 samples,
  open where height > top - 0.35 m. b13 RainCB (+ t51).
- Cabins: InCabin() tests the player's car (bones VS world matrix, read back via a 4-stage ring) and the 15 nearest
  traffic cars (carlights tracks): |x| < 0.75, -1.3 < z < 0.8, 0.25 < y < 1.2 m = dry. The road under a car stays wet.
- Not verified in game yet (no offline test possible: needs the game's caster draws).

## Rain map kept and moved, dry floors under roofs, ceilings (0.91)
- User (0.90 rain views): the gas-station canopy in the dry zone only from some angles; not far enough in the
  tunnel; the tunnel ceiling looks wet; the tunnel road still shiny inside the red (dry) zone.
- The widest cascade only has casters whose shadows reach the present view: a rebuilt map loses what is behind
  you. Now one map is never cleared (depth LESS keeps the highest of all ever drawn), 512 m (0.5 m texels), 900
  draws a frame in turn; when the camera is 96 m off (or 120 m in height) it is shifted onto the new centre by a
  pass (SV_Depth from the old map at a texel offset, depth + top change / range; depth cannot be copied at an
  offset). raintest: shift values / edges right.
- SsrVis: ceilings (n.y < -0.5) need gloss 0.85 (as walls), not the floor's 0.55.
- Floors under a roof (covered): gloss limited to 0.45 (also the game's own sheen) when wetness is on.

## Rain map kept and moved, dry floors under roofs, ceilings (0.91) + car paint reflections (0.92)
- 0.91 (user, 0.90 rain views: canopy dry only from some angles, tunnel not far enough, ceiling wet, tunnel road
  shiny inside the dry zone): the widest cascade only has casters whose shadows reach the present view, so the map
  is now never cleared (depth LESS keeps the highest ever drawn), 512 m at 0.5 m, 900 draws a frame in turn, shifted
  by a pass when the camera is 96 m off (SV_Depth from the old map at a texel offset; depth cannot be copied at an
  offset; raintest checks it). SsrVis: ceilings need 0.85 (as walls). Covered floors: gloss <= 0.45 (no game sheen).
- Capture (user, tunnel): G-buffer gloss N.w ~0.9+ on nearly everything (concrete, asphalt); the specular colour is
  near black on roads/walls and bright on cars; car gloss ~0.7 (sides missed the 0.78 wall threshold).
- 0.92: PaintOf(Sp) = CarPaintReflections (param 109, P11.z) x sat((lum(spec) - 0.1) x 5): gloss -> 0.93, always
  reflected, Fresnel of a clear coat (0.04 + 0.96 f5). Menu REFLECTIONS.

## Soft dry edges, no sky in dry walls, the game's wetness found (0.93)
- User (0.92): better; hard wet/dry edge (0.5 m stair steps), clouds reflected where nothing is wet, wants the
  game's own (vanilla) wetness off: it is everywhere.
- RainOpen: 13 samples (centre + rings 0.9 m / 2 m, turned by a hash of the place), soft height test
  sat((y - top + 0.6) / 0.5), smoothstep: ~2 m soft edges, rain blowing a little under roofs.
- Dry surfaces reflect only with a real specular colour: dryOk = sat((lum(spec) - 0.04) x 25) (the game's gloss is
  ~0.9 on concrete and brick too): no clouds in dry walls; paint / wet as before.
- Research: WetNote (skyrecon.inc) disassembles every PS with a constant named wet/rain/puddle/driveable/damp into
  scripts\NFSLight_wet.txt (40 max), to find the game's road wetness switch.

## The game's wetness as a setting; wetness fades under roofs (0.94)
- User (0.93): still clouds in dry places, edge still too hard (wants a gradient inward), the game's own puddles /
  wetness still everywhere: make it a setting (off / strength; later tied to rain).
- NFSLight_wet.txt: 31 shaders with WetScaleParams (gGlobalCB +16: 0.055, 0.35, 5, 0 = planar reflection offset /
  mip, not an amount). Road PS: puddleMapSampler (t10 there; t5 in others) sampled at v5.xy: alpha x v5.z = wet
  amount: albedo darkened (lerp to rgb), normal flattened, gloss raised, planarReflectionSampler x the same amount.
- gamewet.inc: shaders with a puddleMapSampler noted at creation (slot by reflection). GameWetness (param 110,
  menu REFLECTIONS): 1 = the game's; 0 = a 1x1 (1,1,1,0) map bound for the draw; between: a copy with alpha x k
  (RGBA8 + mips, a pass, cached per map and value). Swapped in BeforeDraw, put back in AfterDraw. puddletest: copy
  alpha 200 -> 100, rgb kept, cached.
- RainOpen: 19 samples (0.9 / 2 / 3.5 m rings): wetness fades ~3.5 m inward from a roof's edge.
- The "clouds in dry places" in the user's shot are most likely the game's planar reflection through its puddle
  map (GameWetness 0 should remove them).

## The game's gloss before its lighting; reflections follow the wetness (0.95)
- User (0.94, gloss view): the cloud-like blotches are in the G-buffer gloss itself (the asphalt's gloss texture):
  the game's own lighting reflects the sky in them (also with our reflections at 0.05 and its wetness at 0).
  The wet/dry edge still looks cut: SsrVis is a threshold on the gloss.
- PS_WetGloss (NFSLight.hlsl) drawn with the sky dome right after the clouds (SkyBeforeDraw -> WetGlossPass), into
  the normal target (our RTV on the game's normal texture), alpha only, blend dest.a x src.a: dry floors / walls
  keep DryGloss (param 111, 0.55), wet floors (rain map, cabins) keep 1, bright specular (paint, metal) keeps 1.
  Place: P = cam + t d, d = normalize(dome point), t solved from depth = (A.z + t B.z) / (A.w + t B.w) with the sky
  VS's viewProjection rows (tDomeVP, t52); facing from ddx/ddy of P. The game's PS SRVs 0..15 saved / restored
  around it (the normal texture bound as a target unbinds it as a texture). Needs our sky on (it rides its draw).
- Reflections follow the wetness: smoothstep(0, 0.8, wet / WetGround) instead of sat(wet x 4).
- RainCB gets RN2 (wetness, dry gloss); cars at RC (after it), 816 bytes.

## Gloss fix really on (0.96)
- User (0.95): nothing changed, DryGloss no effect. Log: "gloss fix: no target view on the normal buffer": the
  normal texture is typeless, CreateRenderTargetView(r, 0) fails. Now the RTV takes the SRV's format (logged:
  "gloss fix: on the normal buffer (format N, WxH)" or the failure with hr / formats / bind flags).

## Gloss fix: on (0.96) and replacing the game's blotchy gloss (0.97)
- 0.95: "gloss fix: no target view on the normal buffer": the normal texture is typeless; 0.96 makes the RTV with
  the SRV's format (format 28, 1920x1080 in game).
- User (0.96 gloss view): the blotches stay on the open street: 0.96 kept the game's gloss where wet (open sky).
- 0.97: two passes over the normal target's alpha with the sky dome: x a (blend dest x src.a), then + b (blend add):
  wet floors: a = 0, b = an even gloss 0.82 (0.96 in our puddles); dry: a = DryGloss; paint / metal: a = 1, b = 0;
  in between by the wetness w = smoothstep(0, 0.8, open x (1 - cabin) x up x material x WetGround) (rain map
  gradient, albedo: grass ~0). glosstest (512x256 plane, 0.60/0.95 checker): wet -> 0.82..0.96, dry (DryGloss 0.5)
  -> 0.30..0.47, sky untouched.

## The "clouds" were our puddles; reflections follow the wetness (0.98)
- User (0.97): the cloud-like reflections only come with WetGround (ours); the wetness gradient (rain view) does not
  reach that effect.
- The "clouds": our puddle noise (3.2 m + 0.9 m patches, big white blobs in the rain view): mirror gloss 0.97 in
  them, 0.8 around -> sharp sky (with our clouds) in blotches. And the wet edge: visibility went through SsrVis's
  gloss threshold, so a partly wet floor was either nothing or nearly full.
- Now: wet visibility = smoothstep(0, 0.8, wet / WetGround) directly (SsrVis only for dry surfaces x dryOk); wet
  asphalt gloss 0.62 (a blurred sky), puddles 0.95 scaled by Puddles (param 112, 0.3; P11.w, RainCB RN2.z); the
  gloss pass's wet target 0.7 .. 0.95 (puddles). glosstest: wet 0.70..0.78, dry 0.30..0.47.

## Reflection debug views; wet floors reflect as nearly flat (0.99)
- User (0.98): still the "clouds"; asked for a proper debug tool and, if needed, a rewrite of WetGround.
- Views 28-32 (U list, "reflections"), drawn by PS_SSRApply with k = 0 (only what they show): 28 what our
  reflections add (x2); 29 by source (red wet, green dry gloss x dryOk, blue paint); 30 what the ray found (raw);
  31 wetness (white) / puddles (blue); 32 the normal used.
- Suspect: the wet path kept ~45% of the asphalt's normal map: its large-scale bumps scatter the reflected sky into
  blotches. Now the wet normal is up by wetVis x 0.9 (puddles 1.0), the same in PS_SSR and the Fresnel of the apply.

## 1.00 (2026-10-15): wet-ground blotches, debug views by exposure
- Debug view 29 (source) showed the "clouds" as red + green = orange patches on paving, not asphalt. Causes found:
  (1) the dry-gloss path (SsrVis(gloss) x dryOk) used the WET gloss, so in puddles (gloss 0.95) it fired as well:
  the sharp sky in puddle-shaped patches; (2) Wetness() took `up` from the G-buffer normal = normal-mapped (tiles /
  cobbles tilt it per texel); (3) mat varied with the albedo's colour (reddish slabs drier).
- Fixes: dryVis = SsrVis(glossDry) x dryOk x (1 - wetVis) (glossDry = before the wet lerp); GeoN(): the normal from
  the depth (cross(ddy(rel), ddx(rel)), computed before any return), up from max(n.y, geo.y); mat = 1 - green x 0.95
  only (green: smoothstep 0.08..0.25); puddles only on dark asphalt (Lum(albedo) < 0.16..0.3); Puddles default 0
  (user ini set 0, backup NFSLight_ini_before_100.bak). GlossFix gets the same material rule.
- Debug views glowed at night: the game multiplies the HDR image by the w of the 1x1 HDRToneMapping texture (exe
  shaders: downsample = sum4 x w / 128 -> RGBM; bloom divides by it). ExpoGrab (BeforeDraw): when a shader named
  with HDRToneMapping draws, its 1x1 SRV (slots 0..3) is copied into g_expoTex (t56); PS_Sun (all views but 8 and
  13), PS_Air 19/20 and PS_SSRApply 28..32 multiply by 1 / w. Logged every 600 frames while a view is on.

## Plan (2026-10-15, not started): our own sun shadows instead of the game's
User: shadows poor and glitchy vs modern games; wants them replaced: near the caster sharp, far from it soft (sun far).
1. Own shadow atlas: replay the game's caster draws (its 3 cascades: widest = statics, near = cars too) into our own
   4 stable cascades (texel-snapped: no shimmer; blend band between cascades), sun direction smooth every frame
   (the game steps it: jbe at VA 0x8A8FA7).
2. Physical penumbra (PCSS): width = (receiver - blocker distance) x sun angular diameter (0.53 deg, ~0.93 cm per m),
   in metres; blocker search radius from the max penumbra; rotated Vogel disk + temporal accumulation.
3. Bias: normal offset + receiver-plane slope bias (no acne / peter-panning).
4. Past the last cascade: far building shadows from a top-down height map (like the rain map).
5. Contact shadows for the last cm..m, with a thickness test (the old car ghosting).
Waiting for the user's screenshots of the current glitches.

## 1.01 (2026-10-15): our own sun shadow maps (sunshadow.inc)
- User (screens): shadows ripple (stripes on facades = acne), grainy dithered penumbras, sharpness tied to the camera
  (the game's cascades are fitted to the view), blotchy wide penumbra on a wall, diagonal cut lines.
- Research: SHADERS1.BNDL scanned (cbscan.py: disassembly, cbuffer layouts): every shader has its own packed gGlobalCB
  (ViewProjectionModified at 0 / 16 / 112 / 128...); the shadow pass is the first thing in a frame (before the main
  camera is uploaded): our cascades are placed from the camera record read back 1-2 frames late + its speed.
- Design: 4 square cascades (half 10/30/90/270 m by default = ShadowDistance / 27, 9, 3, 1) around the camera (+0.3 x
  half ahead), basis right = cross(up, L), up = cross(L, right); centre snapped to the texel grid; depth +-2000 m along
  the sun, depth clip off (casters beyond: flattened). Sun = KeyLightDirection read back from the sun pass's cb0.
  Atlas 2x2 (Texture2D, 2N x 2N D32): shader model 4.0 cannot SampleCmp a Texture2DArray (compile error X4532);
  the GS picks the quarter with SV_ViewportArrayIndex (4 viewports).
- Drawing: after each game draw into its shadow atlas (cascade = round(TopLeftY / Height)): cascade 2 (widest) non-car
  draws and cascades 0/1 car draws are replayed once: VS cbuffer at vpSlot -> an immutable buffer with an identity
  packed view (rows x, y, depth = world; (1, 0, 0, 1)), GS emits each triangle into every cascade its bbox touches.
  Game PS bound (cut-outs) -> a GS generated from the VS's output signature (captured in VsExamine), checked by
  reflection (same registers / masks in and out), else drawn solid without the PS.
- Mask (sun pass, after the camera record): PS_SunMask (full res, RGBA16F: vis, caster distance m, penumbra m,
  cascade): cascade = finest holding point + search reach (stochastic 15% band -> next; past the last -> the game's
  1-tap map, z = 3 in the band, 4 outside); geometric normal (GeoN, else G-buffer at edges); lift by 1.5-3.5 texels;
  receiver-plane depth per tap (grad = (n.R, n.U) / N.L, clamped 8); 16 Vogel taps blocker search (radius =
  CasterReach x 0.00925 x SunAngle / 2; in the next cascade above 24 texels), penumbra = caster distance x 0.00925 x
  SunAngle (min ShadowSharpestCm), 16 bilinear SampleCmp taps over its disk. PS_SunTemporal: reprojected history (its
  distance must agree), clamped to the 3x3 of this frame, alpha max(1/n, 1 - smoothing). PS_Sun: gNew = mask (linear,
  not squared) where z <= 3, else the old path.
- Harness ltest/shadowtest.cpp (FL10.0 hardware, includes nfslight.cpp): game-style caster VS through SsAfterDraw,
  CPU ray-cast G-buffer, 16 frames. Atlas depth vs expected: tower top +2 cm, ground +1 cm, box +0.5 cm, 180 m +9 cm.
  Lit ground / lit wall / front faces at N.L 0.15 and 0.05: 1.000 (no acne). Penumbra 10-90% (sun x1): tower edge
  (8.5 m) 8.0 cm vs 7.6 expected (0.69 x 7.8 / sin 45), box edge (2 m) 1.8 vs 1.8; sun x4: 34 vs 31, 9.6 vs 7.2.
- Params 113-119: SunShadowMaps, SunAngle (1 = real sun), ShadowResolution (2048/3072/4096 per cascade; default 3072
  = 144 MB), ShadowDistance (270), ShadowSmoothing (0.8), ShadowSharpestCm (0.3), ShadowCasterReach (80 m). View 33 =
  our shadow, one frame; 16/17/18 show ours. Log: counts every 900 frames, CPU ms, the game's widest cascade size.

## 1.02 (2026-10-15): casters from all of the game's cascades
- User (1.01 in game): "very cool", but at some camera angles a building's shadow on the street is gone; heavy lag.
- Log 1.01: the game's cascades 31 / 288 / 1017 draws a frame; we took cascade 2 (non-car) + 0/1 (cars) and skipped
  ~300 ("not ours"). The game's widest cascade is 450 x 450 m (half 225) fitted to the FAR part of the view: casters
  near the camera are at some angles only in cascades 0/1. Every game shadow draw had a PS (all through the generated
  pass-through GS, 0 dropped). Our draws: CPU 0.6 ms, mask 0.5-0.9 ms GPU; GPU frame 50-63 ms (mod passes 17-21, lamps
  7-9 of it).
- Now every draw of every cascade, a draw already seen this frame (hash of VS, VB0/1 + offsets, IB + offset, draw
  args, the object constant buffer at wSlot) skipped. Only while the object buffers look per-object (last frame:
  distinct >= 30% of keyed draws), else everything is drawn (logged on change). Harness: the 4 casters drawn again
  "in cascade 1": 4 skipped, results unchanged.
- New timing "shadow pass (game + ours)": GPU from the first draw into the game's shadow atlas to the first draw after.

## 1.03 (2026-10-15): our shadow maps depth-only unless the game's PS cuts out
- User (1.02): shadows fine at every angle now; FPS 10.9 with our maps vs 50.5 without (4096 x 4 chosen in the menu).
- Log 1.02: shadow pass (game + ours) 78 ms vs 13 ms without ours; 54 / 369 / 1844 game draws, all ~2250 ours, every one
  through the pass-through GS with the game's PS; only 13 object constant buffers a frame (the game shares them: the
  "drawn once" check switched itself off as designed).
- Cause: every caster drawn with the game's pixel shader into 4 x 4096^2: full pixel shading, no early depth.
- Fix: PsDiscards (HkCreatePS): the SHDR/SHEX chunk walked by instruction (opcode & 0x7ff, length bits 24..30, custom
  data 0x35 length in the next token), opcode 0x0d = discard. Checked against the disassembly on all 680 SHADERS1
  pixel shaders: 680 agree, 144 discard. In SsAfterDraw a PS that does not discard is dropped: depth only through the
  position-only GS. Log line now has "depth only N".

## 1.04 (2026-10-15): no geometry shader; near cascades every frame, far ones kept
- 1.03 in game: depth only 3088 of 3699 draws, still shadow pass 60-79 ms vs 10-13 without ours, CPU 50+ ms (waiting
  on the GPU): the geometry shader itself (3700 draws through a GS) is the cost, not pixel shading.
- Now plain replays with the VS view constants replaced per cascade (zeros + our view packed as the game packs it,
  remade when the cascade moves; one buffer per view offset per cascade). Membership: car or game cascade 0 -> ours
  0, 1; game 1 -> 0, 1, 2 (it has the near casters the widest misses); game 2 -> 2, 3. Far 2, 3: still things only,
  never cleared but when placed anew (camera moved a quarter of the cascade, sun 0.35 deg, or 3600 frames; one a
  frame); between, ShadowFarBudget (param 120, 400) draws a frame by an index cursor (like the rain map). Near 0, 1:
  cleared and drawn every frame. Cascades: ShadowDistance / 20, 6, 3, 1 (13.5 / 45 / 90 / 270): cars cast to 45 m.
- Textures: near 2N x N (0, 1 side by side, t57), far N x N each (t61, t62); SsDepth / SsCmp pick by cascade.
- Harness: same depths (+1..8 cm), penumbra 8.0 / 1.8 cm, no acne.

## 1.05 (2026-10-15): far cascades no longer rebuilt every frame; built over frames, swapped
- 1.04 in game: shadow pass 75.6 ms vs 12.4 without; log: far placed anew 1085 times in 900 frames, far draws 3077 a
  frame. Bug: the far centre is the camera + 0.3 x half ahead, but "moved" compared the camera itself with it: always
  0.3 > 0.25 of the half -> a full rebuild (all ~2800 far draws) every frame.
- Fix: compared with where it would be placed now. And no full rebuild in one frame any more: each far cascade has a
  spare texture; a new placement is built there by the same budgeted cursor (ShadowFarBudget a frame) while the old one
  is used, then swapped (rows and sizes copied into the shader constants at the swap). Not building: the budget goes
  into the one in use (casters seen from new directions are added). Memory: 6 x N^2 x 4 B (216 MB at 3072).
- Harness: 4 static frames -> each far placed once (2), depths and penumbras unchanged.

## 1.06 (2026-10-15): fewer draws into our cascades
- 1.05 in game: far placed anew 8-10 times / 900 frames (fixed); shadow pass 30.2 ms vs 12.8 without ours (FPS 24.6 vs
  44.4); ours near 890, far 701 draws a frame (game 64 / 387 / 1805).
- The game's middle cascade (big buildings) went into our nearest (13.5 m half) too: now only while the game's nearest is
  smaller than 2.5 x ours (its size read back every 300 frames for all three cascades and logged when it changes).
- Far: ShadowFarBudget 400 -> 200 while building; a quarter of it while a cascade is only kept up.

## 1.07 (2026-10-15): far cascades rebuilt continuously (moving things left trails)
- User (1.06): shadows of moving things (a construction lift going up and down, crane parts) smear into a trail that
  builds up for ~10 steps and then vanishes. Cause: the far cascades added draws into the one in use (rain-map style:
  whatever was drawn stays) - right for buildings, wrong for anything that moves without a car shader.
- Now each far cascade is always being built anew in its spare texture (ShadowFarBudget draws a frame by the cursor)
  and swapped in when every draw went in (~10 frames): every object once, where it was. Placed at the camera (+0.3 x
  half ahead) each time; the sun direction kept until it moved 0.35 deg. Far moving things step every ~10 frames;
  within 45 m (near cascades) every frame as before. Harness: far depths right after swaps.

## 1.08 (2026-10-15): modern lighting model (GGX / PBR)
- The game's sun pass (SHADERS1 disassembly): normalised Blinn-Phong, power = 2^(11 (1 - normal.a)), Fresnel
  F = spec + (1 - spec) x spec.a x (1 - v.h)^5 with a specular colour near black on roads / walls / stone (no highlight,
  no grazing sheen); ambient = 4 x albedo^2 x (1 - spec) x cubeIrradiance(n)^2 x albedo.a (+ the additive buffer x
  HDRConstants.y / tonemap.w). Some variants have a second cube (cubeIrradianceSampler2).
- New (Lighting = 1, param 121): GGX D, Smith height-correlated V, Schlick F with F0 = max(spec, 0.04 x
  SurfaceReflectance); alpha = sqrt(2 / (power + 2)) x Roughness (peak of the old lobe kept: paint 8.4 vs 8.3); Burley
  diffuse; lamps (LampShade, LampSpecOne) the same. Sky reflections: 4 x cubeIrradiance(R)^2 x albedo.a x split-sum
  (Karis' fit) x AO x ambient scale (x night dimming), not on paint / metal / glass. The cube SRV (by name) copied to
  t63 in the sun pass (flag 512). LightCB gets P16 (model, reflectance, sky reflections, roughness).
- Menu group MATERIALS (LIGHTING MODEL): 121-124. Views 34 (sky reflected x4), 35 (roughness).

## 1.09 (2026-10-15): texture replacement, material picker (texreplace.inc)
- Device vtable 5 (CreateTexture2D) and 7 (CreateShaderResourceView) hooked. A texture with initial data (2D, one
  slice, not a cube, shader-readable, known format) gets a 64-bit hash of its top level rows (+ size, format); a file
  scripts\NFSLight_textures\replace\<16 hex>*.dds is created instead (DDS: DXT1/3/5, ATI1/2, 32-bit RGBA / BGRA masks,
  DX10 header; one 2D texture; levels as in the file; sRGB from the game's format); views of it get its format and all
  its levels.
- Shift+X: the next frame every G-buffer draw (one of its targets = the G-buffer normal texture) is replayed with a
  pixel shader writing its number into an R32F target (depth LESS_EQUAL, no write); the centre texel read back; that
  draw's textures (slots 0..15, named by reflection of its pixel shader) saved from the GPU to
  NFSLight_textures\picked\<hash>_<pick>_<sampler>.dds and logged ("texture pick N: slot ...").
- Harness ltest/textest.cpp: BC1 sRGB 256x128 x9 levels: hash stable, saved and read back byte-equal; a 512x256 RGBA8
  replacement created instead (fmt 29 = RGBA8 sRGB), the game's BC1-sRGB 9-level view made as fmt 29, 1 level.
  The picker is not tested outside the game.

## 1.10 (2026-10-15): textures filled after creation
- 1.09 in game: the picker works (pick 3: a tiled ground material: MaskTexture 256 BC1, Tiling1..3 1024 BC1, Decal 1024,
  Tiling1..3Normal 2048 BC3, AOMap 512 BC3, LightMap 16), but "made with data" counted 2: the game makes its textures
  empty (formats 70 / 76: BC1 / BC3 typeless) and fills them later.
- Now tracked from creation (also staging ones); the fingerprint taken when the top level arrives: UpdateSubresource of
  level 0 (no box), or a write Map / Unmap of level 0 (staging / dynamic) then CopyResource / CopySubresourceRegion
  (0 -> 0, no box) into the texture. UpdateSubresource, Map, Unmap, CopyResource, CopySubresourceRegion and
  PSSetShaderResources hooked in code (vtable fallback). A replacement of the same size and kind is written in place
  (every level; the game's later uploads to it dropped); another size / format: an immutable typeless texture of ours,
  its view (sRGB as each game view asks) put in place of the game's view in PSSetShaderResources (views noted at
  creation -> their texture). Counters per path in the 10 s "textures:" line.
- Harness ltest/textest2.cpp: update path -> hash, in-place replacement, every level ours; staging -> copy path -> hash,
  a 512x256 RGBA8 replacement bound instead (fmt 27 texture, fmt 29 view for the game's BC1-sRGB view).

## 1.11 (2026-10-15): relief from normal maps (small sun shadows, cavities)
- Picked textures (Shift+X on grass / ground, 1.10): Tiling1..3Texture BC1 1024 (colour; all three the same here),
  Tiling1..3Normal BC3 2048: RGB a plain tangent normal map, ALPHA = roughness-like (white rough, pebbles darker: it
  feeds the G-buffer alpha), Mask BC1 256 (RGB = the three layers' weights), Decal BC1 1024 (G, B: dirt / worn patches),
  AOMap BC3 512 (grey), LightMap 16 (night light, empty here).
- Relief() in PS_Sun: the surface's plane = GeoN (depth derivatives; the G-buffer normal at edges). Along a direction d
  the height changes by -n.d / n.g per metre (clamped +-3); walking on screen (Project + the scene distance must match:
  an edge stops it) and summing gives the height: towards the sun (12 steps of ~1.3 px, ReliefReachCm 12) a rise above
  the sun's ray shades (soft); 4 rotated directions x 5 steps: the rise around darkens the sky light. Fades out once a
  pixel covers > 6..16 mm. contact *= sun part, ao *= sky part. Params 125-127 (Relief, ReliefDepth, ReliefReachCm),
  LightCB P17; view 36.
- Harness ltest/reltest.cpp: ground whose normal map holds ridges 1 cm peak-to-trough every 20 cm (slopes 9 deg):
  sun 20 deg up -> no sun shadow (right: the slopes are lower than the sun), troughs 0.94; sun 6 deg -> shadow bands
  behind each ridge (mean sun 0.935), picture relief.png.

## 1.12 (2026-10-15): relief tuned (user: walls want 2.1-2.5, cars 1.0-1.1; edges too sharp, "charcoal")
- Strength = Relief x lerp(1, ReliefWalls (param 128, 2.3), verticality) x (no paint / metal: spec luminance > 0.06)
  x (only where GeoN agrees with the G-buffer normal, dot > 0.75: the red outlines along cars and pillars in view 36
  were the depth slope across an outline taken for the surface).
- Softer sun part: (h - s tanE) / (3 mm + 0.12 s); never below 0.15 (sun) / 0.25 (sky): micro shadows are sky-lit.
- Harness reltest: ridges under a 6 deg sun 0.967 mean (was 0.935, softer edge), troughs unchanged.

## 1.13 (2026-10-15): stutter fixed, debug views at a fixed exposure, the picker saves the shader
- User: a short freeze twice a second, even with NFSLight off (Y). Cause: 1.10's Map / Unmap hook hashed every write map
  of a texture's top level at Unmap; the game rewrites a dynamic texture twice a second ("by map" +20 per 10 s) and the
  hash read it back from mapped GPU memory. Now only staging textures (the copy-in path: 3 in a session), and a sampled
  fingerprint (64 rows, 4 KB each) for them.
- User: view 36 (and others) too bright, brightness creeping after switching. Cause: the game's eye adaptation chases
  the debug picture while DbgScale divides by its exposure: a loop. Now in a debug view (not 0, 1, 24) the game's 1x1
  exposure texture is set to 1 (UpdateSubresource before the tone-mapping draw, every frame): the picture shows its
  values; the game adapts back after.
- Shift+X also writes the picked draw's pixel shader disassembly (picked\NNN_shader_<fnv64 of its code>.txt): material
  shaders to rewrite with parallax.
- Harness textest / textest2 pass (staging path with the sampled hash).

## 1.14 (2026-10-15): parallax on roads / pavements (matpom.inc)
- Picks (Shift+X, 1.13): pavement and road -> pixel shader 55f2f243af1bf610 (ColourMap 2048x4096 BC1, DetailMap
  diffuse 512 + normal 512, SpecColour (G), Normal 1024x2048 BC3 (alpha = gloss), RoadDepth (G: white surface, dark
  cracks / joints / holes; times the puddle map = where puddles stand), puddle map, planar reflection, a 3D Fresnel LUT,
  Tonemap); red paving -> the 3-layer tiled shader f0aaf6ee2b3884dc; a building -> ec3734a655430424 (Diffuse,
  Specular, AO, LightMap 128 RGBA8, Normal BC1, Reflection).
- The road shader rewritten in HLSL from its disassembly (inputs: uv TEXCOORD0 / detail uv TEXCOORD6 packed in v1,
  v2 = the geometric normal, v3 = tangent + handedness, v4 = clip position (planar reflection), v5 = puddle uv + wetness,
  v6 = eye - point, v7 = baked light rgb, .w -> albedo alpha) + parallax occlusion mapping: cotangent frame from the
  derivatives of -v6 and the uvs -> texture units per metre; up to 24 steps (fewer face on) + a linear refinement;
  depth = (1 - RoadDepth.g) x ParallaxDepthCm; every texture read with SampleGrad at the shifted uv (detail uv by its own
  gradients); fades out towards ParallaxFadeM. Swapped in at PSSetShader (b10 constants) when the game binds its shader;
  used only if its input signature matches the game's register for register.
- Harness ltest/pomtest.cpp (the game's bytecode taken from SHADERS1.BNDL by its fingerprint): parallax off, ours vs
  the game's on random inputs: outputs 0-2 identical, 3 within 0.000035; on: changes, no NaN.
- Params 129-131 (Parallax, ParallaxDepthCm 3, ParallaxFadeM 30) in MATERIALS.

## 1.15 (2026-10-15): parallax: no grooves at the texture's repeats
- User: parallax looks great, but straight grooves cross the slabs in a regular grid. The pavement's RoadDepth (512^2)
  has a black frame: columns / rows 0 and last fully black (mean 0.10-0.14), the next ones half (0.42-0.54); the 1024x
  2048 road one has none. Each repeat of the texture became a groove.
- In the march, h is pulled to 1 (the surface) within 3 texels of the texture's edge (frac(uv), GetDimensions); the
  game's own reads (puddles) unchanged. Harness pomtest: off = the game's (unchanged), on: no NaN.

## 1.16 (2026-10-15): parallax on buildings, heights made from normal maps (matheight.inc)
- The building shader ec3734a655430424 rewritten from its disassembly (Diffuse x v3 x material colour, Specular x/y,
  AO and LightMap on uv2, Normal BC1 with T = v4 / B = v5 / N = v2, reflection cube at gloss x 5.5, the 3D LUT) +
  parallax by a height map at t10 (s10 wrap, b10 constants: on / off per draw).
- Heights: for each normal map drawn with it (by its texture hash): replace\<hash>_height.dds, else
  height_auto\<hash>.dds from an earlier run, else made: the normal map read back at Present (largest level <= 512,
  BC1 / BC3 / RGBA8 decoded on the CPU), Frankot-Chellappa on a worker thread (radix-2 FFT, p = -nx/nz, q = -ny/nz,
  H = -i (wu P + wv Q) / (wu^2 + wv^2), 2nd..98th percentile -> 0..1), two channels (R: green = +slope along v, G: -v),
  R8G8 with box mips, saved as DDS. The shader takes R when the game's bitangent v5 points the way v grows on the
  surface (cotangent frame), else G. One normal map at a time; parallax off for a draw until its map is ready.
- Param 132 ParallaxWallsCm (1.5). Harness ltest/bldtest.cpp: staggered bricks -> normal map -> heights: correlation
  0.998 (the right channel), -0.497 (the other); shader off = the game's (0, 0, 1e-6, 3e-4).

## 1.17 (2026-10-16): world editor, phase 1: hide / move / turn / scale the game's own objects (worldedit.inc)
- Plan for the whole decor work: DECOR_PLAN.md. This step: visual only (collision stays where it was).
- Object identity: the world matrix of the draw ("world" in the vertex shader's constants: VsInfo wSlot / wOff, now
  with its type and a previous-frame world beside it, logged as "world editor: object constants ..."). Key = position
  rounded to 1 cm + a tag of the axes (1/256), FNV-64. Identity at the origin = the baked city: not editable.
- Reading it: the game refills shared dynamic constant buffers with Map(WRITE_DISCARD) per draw. While the editor is
  open or an edit exists, a buffer seen bound at a world slot is held (AddRef) and its Maps are redirected to a CPU copy
  of ours, memcpy'd into the driver's memory at Unmap (UpdateSubresource copied too). Orphans (only our reference left)
  dropped every 10 s. Off: no cost but a pointer test.
- Hidden: the draw is skipped before BeforeDraw (every pass: picture, the game's shadow map, our shadow replays,
  reflections). Moved: drawn with a pooled constant buffer of ours (the game's data with world and previous world
  changed: scaled, turned about the vertical through its origin, moved), also at pixel-shader slots holding the same
  buffer; the game's put back after AfterDraw (so our shadow replays draw it moved too).
- Editor (Shift+E): the cross at the centre; LMB = pick (one frame: every G-buffer draw with a key writes its number
  into an R32F ID target, depth LESS_EQUAL, the centre read back 2 frames later); the selected object's G-buffer draws
  replayed into a mask (R seen, G x-ray, B hidden ones while shown) -> outline over the picture at Present, with the
  gizmo (arrows X/Y/Z + ring, dragged like the lamp editor; NFSLight_MouseCaptured covers it). Del hide/show, +/- scale,
  [ ] turn 15 deg (Shift 1), Backspace reset, Ins show hidden, Home edits on/off, Ctrl+Z/Y. NFSLight_world.txt saved at
  every change ("obj x y z tag hide | move dx dy dz turn deg scale s").
- The camera record is read back while the editor is open (lamps condition), g_lampMsg 128 -> 256.
- Harness ltest/wetest.cpp (a shared dynamic CB like the game's, through the hooked Map / Unmap / DrawIndexed /
  CreateVertexShader): 20 checks pass (keys, identity left out, picture unchanged with copies on, hide, move + turn
  45 deg, pick at the centre, mask, buffer put back, save / load, undo / redo, edits off, game-moved object = new key,
  copies off with no edits).
- Not verified yet: the cost in game (per-draw state reads at ~5600 draws a frame, logged as "world editor (per
  frame ...) CPU x ms"), which props have a world matrix of their own, the matrix layout in game (logged).

## 1.17b / 1.17c (2026-10-16): matrices with a used w column; effects off while editing
- In game ~4400 of ~4900 object matrices failed the (w = 0 0 0 1) test: the game keeps other data in the w column.
  Now rows 0-2 = axes and row 3 = position whatever w holds (w left as it is). User: picking works, buildings too.
- Shift+E switches NFSLight's effects off (restored on leaving; Y turns them on). The camera then comes from the main
  pass's ViewProjectionModified (copied like the object constants; rows x, y, depth + z/w scale and bias): eye where
  w = 0, the view rays from depth where w = 1. G-buffer recognised without our sun pass: 3+ targets of full size.

## 1.18 (2026-10-16): pieces of one model (the developers merged several props into one mesh)
- MMB picks one piece. The model's index / vertex ranges are read back once (3 a frame, never waiting), split into
  islands (union-find on indices + vertices at the same place: equal position bytes), each with a box (the model's own
  units: float3/4, half4, snorm16x4 x 10 as the car shaders) and runs of triangles in a row.
- Part edit: key = the model's key + its box (mm); applies to every piece of the model (all its draws) whose box centre
  is in the part's box (+2 % +1 cm). A model with part edits is drawn as groups of runs, each through the whole draw
  path (BeforeDraw / AfterDraw: our shadow replays too) with its own matrix: the model's edit, then the part's about
  the part's centre. Saved as "obj x y z tag part minx miny minz maxx maxy maxz ...".
- Harness wetest: + two-piece mesh: MMB pick -> the piece, hide one piece, move + turn one piece, mask of the piece only,
  gizmo at its centre, save / load, undo: all pass (29 checks).

## 1.18b (2026-10-16): pieces of triangle-strip models; the piece pick stays on its object
- In game every prop mesh was a triangle strip (topology 5, R16 indices, R32G32B32 positions): 1.18 only split lists,
  so MMB fell back to the whole model. Now strips too: the triangle at index k uses k..k+2, stitch (degenerate) and
  cut triangles left out; a run of a piece starts on the same parity since the last cut (one index earlier if needed:
  that triangle is a stitch). Harness: a 2-piece stitched strip, the second piece starting on an odd index, back faces
  culled: moved and hidden pieces draw right (31 checks pass). (Harness note: the mesh read-backs need the GPU to
  finish frames: an event query per frame stands in for Present.)
- While a model's pieces are being read, the pick is repeated only for that model: if the cross is on another object
  then, it stops ("the cross left the object") instead of selecting whatever is under the cross. A model that cannot
  be split says so at once.

## 1.19 (2026-10-16): several selected; the editor on Ctrl+J
- Ctrl+LMB / Ctrl+MMB add an object / a piece to the selection or take it out (like a file manager); plain LMB / MMB
  select one. The set (up to 64) is outlined; the gizmo sits at its centre (pivots averaged). Move: the same offset for
  all; ring and [ ]: every one turned by the same angle, its pivot carried round the centre; +/-: scaled about the
  centre; Del hides all (or shows all if the last picked was hidden); Backspace resets all.
- Undo by action: every step of one action (all objects) has one group number; Ctrl+Z / Ctrl+Y take a whole group.
- The editor toggles with Ctrl+J (was Shift+E). J alone still resets the menu's parameter (the Ctrl+J press is taken
  first, so J's own handler sees no new press).
- Harness: + two selected turned 180 deg about their centre swap places, both hidden, one undo per action (39 checks).

## 1.20 (2026-10-16): a bench that sees GPU load under a frame cap; viewpoints through DroneCam (BENCH_PLAN.md)
- Found (ltest/busytest.cpp, RTX 3080, 32-bit): the kernel's per-process GPU running time (D3DKMTQueryStatistics
  PROCESS_NODE, node 0 = 3D) = PDH GPU Engine utilisation = Task Manager, but it under-reports timestamped work
  (24-60 % at full load, depends on the shader). Kept as a relative column only.
- The old bench compared the GPU frame span: in a CPU-limited / capped game the draws arrive over the whole frame,
  the GPU idles in between, the span stays ~ the frame (harness: 16.60 vs 16.60 ms for a 0.4 ms effect).
- New (bench.inc rewritten): vsync off while benching (Present sync 0); GPU-bound = the CPU waits in Present (median
  of the last 16 frames > 1 ms); if not, a padding pass (fixed GPU work: N draws of a sin/cos loop over 1024^2, own
  timestamp bracket PR_PAD) grows until it is, + 15 %. GPU frame per frame = span - the padding's own time. Windows
  on/off/off/on/on/off (20 settle + 60 measured frames), medians; noise = spread between windows; a window whose game
  draw count strays > 4 % from the effect's first is redone (2x). Registry of 41 effects; CSV per run
  (NFSLight_bench_<date>.csv); the cost (or "under the noise") next to the setting in the menu.
- Harness ltest/bench2test.cpp: a CPU-limited 60 FPS "game" (4 bursts of draws per frame) with a known effect:
  old measure -0.00 ms; new bench +0.60 / +0.59 / +0.31 ms against the effect's own timestamps 0.43 / 0.37 / 0.27
  (noise 0.08 / 0.01 / 0.16): PASS within 0.25 ms.
- Viewpoints: Ctrl+Shift+B stores DroneCam's free-camera pose (NFSLight_bench_points.txt); Ctrl+B runs every effect
  at every viewpoint, DroneCam holding the camera (input ignored), 150 frames to stream in at each.
- DroneCam (version.dll): exports DroneCam_GetFreeCam / DroneCam_SetFreeCam (queued, done on the game's camera update)
  / DroneCam_HoldFreeCam. Backups: _DroneCam/dronecam_v22.cpp.bak, version_v22_installed.dll.bak.
- Not yet: per-hook CPU timers, VRAM / address space per effect, repeat mode for our passes, the HTML report.

## 1.21 (2026-10-16): cached sun shadows; the rain map no longer rebuilt all the time
- Bench (2 viewpoints, 5120x1440, RTX 3080): the whole mod +38..44 ms of GPU over the game's ~9 ms; our sun maps
  +20..22 ms (of them the far cascades at ShadowFarBudget 400: +13 ms); "wet ground" +7 ms (6 of them the rain map:
  900 replays a frame all the time, with the game's pixel shaders); lamps +5..10; our sky +3.6..4.4; reflections
  +1.3..2.2; relief +0.1..1.3; AO, contact, haze, shafts, parallax, puddles, PBR: under the noise.
- Sun shadows (sunshadow.inc): static caching. Cascade 0 (13.5 m) every frame. 1, 2, 3 keep their still part: drawn
  again only when the camera has gone a quarter of the cascade, the sun has moved 0.35 deg, or every 90 / 240 / 480
  frames; into a spare map, a share of the draws a frame (the build spread over ~6 / 12 / 20 frames, at most
  ShadowFarBudget a frame), then swapped. Cascade 1 also has a cars map, cleared and drawn every frame (the cars of the
  game's two near cascades); the shader takes the nearer of kept / cars (t64 / t65, NFSLight.hlsl SsDepth / SsCmp).
  Cascade 0 is now its own N x N map (was half of a 2N x N atlas). Packs: 5 views (0..3 + 4 = cascade 1 in use).
- Found: on the user's NVIDIA driver, CopyResource from one depth texture (R32_TYPELESS, DSV + SRV) into another
  gives zeros (into a staging texture it works): the "copy kept + draw cars on it" plan replaced by two maps.
- Rain map (rain.inc): after it is made or moved, 900 draws a frame only until every draw went in once; then 40 a
  frame. Draws whose pixel shader cuts nothing out go in depth only.
- Labels: LampResolution = "at half resolution (faster)" (1 = half: the bench showed it saves 2.9..5.7 ms);
  ShadowFarBudget = the most objects a frame while a kept map is redrawn.
- Harness shadowtest: depths in all cascades within 1-22 cm, penumbra 8.0 / 1.8 cm (sun x1), no acne: the same as 1.20
  (the 1.20 sources built side by side: identical numbers). wetest all passed.
- To check in game: the bench again (expect the shadow pass and wet ground far lower), shadows while driving (a kept
  map redrawn every ~11 m at 45 m half size: does anything pop?), knocked props near the camera.

## 1.22 (2026-10-16): kept shadow maps that know their objects
- Bench of 1.21: the whole mod 44 -> 24 ms (point 1), 38 -> 20 (point 2); our sun maps 20-22 -> 5-7 ms; wet ground
  7 -> 1.3-2.3 ms. But (user): moving things in the city updated "once in five years", shadows came in late when the
  camera turned, the shadows should follow the sun. Cause: 1.21 drew the kept maps again only on a camera move, a sun
  step or every 3-16 s, from the game's view-fitted cascades (what came into view waited for the next rebuild).
- Now every shadow draw is an instance: its mesh (index / vertex buffer, range) + its world matrix from our copy of
  the game's constants (WeInstKey, worldedit.inc; the copies are on whenever our sun maps are: g_cbsCopy, separate
  from the editor's per-draw work g_cbsOn). An instance seen in two frames running is still: drawn once into each
  kept map it reaches (a set of instance keys per map), the frame it is first still. Not still (new, or moving: a new
  matrix every frame): drawn every frame into a moving-things map (cascades 1 and 2, t65 / t66; the cars there too),
  never into the kept maps. Instances first seen and not seen again the next frame = moving things: the kept maps
  built before that are drawn again (at most every 90 / 90 / 240 frames) so the old image of something that started
  moving goes. Kept maps are also drawn again when the camera has gone a quarter of the cascade, the sun has moved
  0.1 / 0.2 / 0.35 deg (cascade 1 / 2 / 3: steps too small to see), or every 1800 frames: into the spare map, the
  still instances as they come, swapped when a frame added nothing (or after 45 frames). At most ShadowFarBudget
  kept-map draws a frame.
- Harness ltest/shadowtest2.cpp (each caster with its own world matrix through the hooked UpdateSubresource): still
  box in kept 1; a box moving 0.3 m a frame not in kept 1 but in the moving-things map at its place of this frame
  (not where it was); a box appearing at frame 10 in kept 1 by frame 15 with no rebuild; the mover in kept 1 once
  it stands (and gone from the moving map); the box that left at frames 41-60: old image gone after the rebuild, in
  kept 1 and 2 where it stands: all 12 checks pass. shadowtest: depths, penumbra 8.0 / 1.8 cm, no acne as before.

## 1.23 / 1.24 (2026-10-16): day / night switch; caster culling by mesh radius
- User: shadow trails and pop-in still seen (deferred: TODO); asks for 45-50 FPS from ~30. Log at night (1.22): GPU
  frame 50 ms; shadow pass (game + ours) 10.6-12.9 ms (ours: near 251 draws, far ~35 a frame), lamps 6.3, snap 4.2
  (half-res copy of the scene + removing our lamp light from it + reflections 1.4 + the lamp finder), half-res 4.3,
  mask 1.4, look 1.0. Game cascades: 18 / 100 / 450 m across.
- 1.23: the key light's colour is read back with its direction (SsNote / SsReadBack): day = saturate((lum - 0.5) / 2)
  as in the shaders. NIGHT (day < 0.05 for 60 frames, leaves at > 0.15): our sun maps not drawn (the game's moon
  shadows; SsMaskPass falls back), the constant-buffer copies off, kept maps invalidated on leaving the night. FULL
  DAY (> 0.97 for 60 frames, leaves at < 0.9): the lamps off (g_lampUse 0: lamp pass, the snapshot's lamp removal,
  glow, lamp shadow maps; the lamp finder too) unless "Map lamps by day" / the editor / view 24. Logged:
  "day / night: key light ...".
- 1.24: caster culling. Each mesh's radius around its origin read back once (indices, then the vertices used;
  float3/4, half4, snorm16x4 x10; 4 a frame, never waiting); a placed instance (world matrix: its position and largest
  axis) whose projection across the sun misses a cascade's square by more than its radius x 1.05 + 0.5 m is not drawn
  into it (exact for a shadow map: unbounded along the sun). The game's middle cascade (100 m) had all its ~200 draws
  drawn into our 27 m cascade 0 every frame. Stats line: "out of reach N; meshes known M".
- Harness shadowtest2 + a box 160 m off: radii known by frame 20, culled from the cascades it cannot reach, the
  still boxes still drawn; all 15 checks pass. shadowtest unchanged (depths, penumbra 8.0 / 1.8 cm, no acne).

## 1.24b (2026-10-16): the day / night state no longer sticks in "night"
- User: by day the sun light was gone with the mod (screenshots), night fine; FPS a little better. Log: day detected
  (key light 6.38, FULL DAY), F8 (HD Effects time) to night: key light 0.01 -> NIGHT; then never back: the key light was
  read back only in our shadow pass (SsFrameStart), which does not run at night. Now SsNote (the sun pass, every frame,
  also with SunShadowMaps off) reads back too.
- Same log, by day before it stuck: FPS 43.1, GPU frame 22.1 ms, mod 9.6 ms (lamps 0, shadow pass small, culled 1143
  draws a frame). At night: FPS 28-29, GPU 33 ms: lamps 4.1, snap 3.0-3.3, half-res 2.6, look 1.1, reflections 1.3.
- The missing sun may also be our clouds: with "cloud shadows (overcast at full cover)" 1.0 a cloud over the sun takes
  the direct light away (the user had asked for that); to check with "Sky: ours" off.

## 1.25 (2026-10-17): the sun shadow mask at half resolution
- The game's device is feature level 10.x (shader model 4.0): no compute shaders; everything stays pixel passes.
- Log of 1.24b by day (mod toggled on / off, so rough): mask 0.93-1.33 ms, shadow pass (game + ours) 1.7-3.5, half-res
  2.8-4.0, sun 2.1-3.5, snap 1.3-2.2, reflections 1.0-1.7. At night: lamps 9-14.7 ms, half-res 2.1, snap 2.3-2.8.
- PS_SunMask and PS_SunTemporal now run at half the frame's resolution: texel p stands for the frame's pixel 2p (its
  depth and normal; the view ray moved there along its derivatives: SsPix). New PS_SunUp at the frame's resolution:
  averages the texels around that lie on the pixel's own surface (their point within 2 cm + 0.4% of the distance of
  its plane; N.L within 0.33: no blending across a lit / shaded corner). Pixels none of them shares a surface with
  (thinner than 2 px) and pixels between texels differing by more than 0.35 (sharp edges; SP4.x) get the full
  computation there (SunMaskAt, noise fixed in time). The sun pass reads one R16G16 target (visibility, cascade)
  instead of two RGBA16F ones. Layouts: raw = vis, caster distance, N.L, cascade; smoothed = vis, frames + 64 x
  (cascade + 1), N.L, distance (view 17 recomputes the penumbra from the distance).
- Mask targets at 5120 x 1440: 177 MB -> 74 MB.
- ShadowMaskHalf (index 133, menu SUN & SHADOWS, bench registry): 0 = the mask at full resolution (PS_SunUp copies).
- Harness ltest/shadowtest3.cpp (b37; the scene has a 1.5 cm wire and a 2 cm post): 5120 x 1440, sun x1: full mask
  2.07 + smoothing 0.36 ms -> 0.38 + 0.06 + frame-size pass 0.34 ms (0.78 total, was ~2.4). 1024 x 512: mask x N.L
  differs by > 0.1 on 0.010% of the pixels, > 0.25 on 0.004%; full computation in PS_SunUp on 0.25%; no acne; the
  penumbra widths identical; the wire's and post's lit faces 1.0. The wire's shadow on the ground (sub-pixel) is dashed
  at full resolution and a little sparser at half. Without the full-computation branch the frame-size pass is about
  as fast (0.25 vs 0.29 ms): no reason to split it. shadowtest2 (kept maps): all passed.
- Plan corrections: reflections already skip pixels with no gloss, wetness or paint (PS_SSR returns early): no cheap
  saving there. Relief already fades by pixel size (gone at 16 mm a pixel, ~40 m): limiting it more was among the
  options the user rejected as visible.
- CPU: with world edits applied (119) the editor's per-draw work runs all the time; its stat "CPU 2.1-2.6 ms" times 1
  call in 8 and divides by 600 frames where ~1000 passed: ~1.6 ms a frame on the render thread. Look at it once the
  bench shows whether frames are CPU-bound.

## 1.26 (2026-10-17): kept shadows follow the sun; the game's own shadow maps optional
- User (1.25): left ShadowMaskHalf at full (no felt difference: ~1 ms of ~30); asked whether shadows can be baked.
  Answer: not as a whole-city bake (moving sun; ~13 GB a sun position at 5 cm in a 32-bit process; cars; the soft
  filtering is per pixel and frame anyway); the kept maps already are the runtime cache. Log 1.25 (18:52): the game's
  own cascades 27 / 281 / 1042 draws a frame against our ~110; shadow pass 2.7-4.1 ms, mask 1.45 ms (full).
- User: building shadows move in jumps every few seconds, at sunset they jerk. Cause: a kept map holds the sun of when
  it was drawn and is drawn again only every 0.1 / 0.2 / 0.35 deg; at a low sun a 0.1 deg step moves a 15 m building's
  shadow tip by ~1.3 m (h x step / sin^2 elevation).
- Fix (no extra taps): SD[k] (b7) = per cascade, (its map's sun - the sun now) along that map's right and up; the mask
  reads the map off by SD x the caster distance it found (the shadow of a caster t m away moves by that). The caster
  search is centred halfway along the shift for casters up to 200 m (kSsShiftReach, SP4.z) and wider by half of it; the
  distance used is from the taps within the usual disk around the point if any (the wider disk reaches deeper into a
  roof: too far), each tap's distance from the receiver's plane under it. Cascade 0 (drawn every frame): SD 0.
- Harness ltest/shadowtest4.cpp (b38; a 15 m building, its shadow tip in kept 1 or 2; modes: sun A, sun B, A then B
  corrected / not, moving every frame corrected / not):
  - kept 1, 25 deg, +0.3 deg: corrected = the new sun's tip exactly from the first frame, no change at the swap;
    uncorrected stays put, then jumps 0.42 m at the swap.
  - kept 2, 25 deg, +0.3: corrected overshoots 0.17 m until the swap (the old and new maps rasterise the roof edge
    differently by < 1 map texel); uncorrected jumps 0.35 m.
  - 8 deg (sunset), sun moving 0.02 deg a frame: corrected tip moves 0.17-0.43 m a frame (geometry: 0.27) with its error
    steady through 4 rebuilds (kept 1) / within +-0.2 m with one held frame at a swap (kept 2); uncorrected holds then
    jumps 1.7 m (kept 1) / 5.7 m (kept 2).
- Side effect of the per-tap receiver plane: the box edge penumbra in shadowtest3 (sun x4) 9.3 -> 7.2 cm (the real-sun
  rule says 5.1); everything else in shadowtest3 unchanged; no acne.
- The game's sun motion is now logged every 10 s while it moves ("sun motion: N deg in K steps, largest ..."): if the
  game's sun itself steps, the shading steps too and the sun direction would need smoothing.
- SkipGameShadows (index 134, OFF by default, menu SUN & SHADOWS, bench registry): the game's own shadow map is read on
  screen only past our widest cascade's inner part (its outer 15% blends to it). A game shadow draw whose caster's whole
  light-space disk lies inside 80% of that (SsInsideWidest, both placements while one is drawn again; radius known) is
  drawn into ours only: the original draw is not made. Our replay (SsAfterDraw) now runs before the game's draw (hooks
  and WeSplitDraw: SsBeforeGameDraw) and returns whether to leave it out. Stats line: "the game's own draws left out".
  While it is on, every 3600 frames 30 frames look for other draws that bind the game's shadow map (outside its sun
  pass): logged "the game's sun shadow map: read by N draws a frame ..." (those would lose sun shadows near the camera).
- shadowtest2 + SkipGameShadows: the still box and a box 160 m off left out, the ground (800 m) and a box 400 m off not;
  all 17 checks pass.

## 1.27 (2026-10-17): our shadow replays recorded and drawn by map; kept maps redrawn by the sun's height
- User (1.26): better; at x5 day speed still some jerks; FPS still low; asks about modern-game levels, DLSS / FSR /
  frame generation. Log (x5 day): FPS 24, GPU 38-40 ms, shadow pass (game + ours) 11-13 ms with ours 166 near + 247-282
  far replays a frame and the kept maps drawn again 383-470 times per 900 frames; the game's sun moves ~1.1 deg/s
  smoothly ("sun motion": 230-261 steps per 10 s, largest 0.03-0.12 deg). At night the game draws no sun shadows
  (shadow pass 0.2-0.3 ms). Also found: ReShade (dxgi.dll) with the dlss5-feed32 add-on (a 64-bit host, "DLSS 5"
  NeuralUplift, upscaling off) and Lumenite_Kernel motion vectors: their GPU time is not in our profile.
- ltest/rtswitch.cpp (FL 10.0, the user's RTX 3080): every change of the bound depth target costs ~9 us of GPU time
  (pairs game -> ours -> game ~19-22 us), the same for D32 / D16, with or without SRV binding, array slices; a viewport
  change or binding the same target again costs nothing; grouped draws 0.02-0.08 us. A constant buffer copied on the GPU
  between draws costs ~4-5 us; Map(WRITE_DISCARD) per draw costs nothing. So our replays (2 switches each) were most of
  our shadow pass: ~25 us each in the game.
- Recorded replays (SsRecord / SsFlush): at the game's shadow draw the state is kept (IA, VS + the constant buffers its
  reflection says it reads: VsInfo::cbMask / srvMask from VsExamine, PS + SRVs / samplers / CBs 0-3 for cut-outs); the
  constants come from our CPU copies of the game's buffers (WeCbNow: 1 = copy, 2 = immutable or never written in two
  frames: the buffer itself) into DYNAMIC buffers of ours (pool by size). Drawn at the pass's end (the first draw not
  into the game's shadow map; also before a new frame's maps, the mask pass, Present), map after map (9 at most), the
  game's state saved and put back. Drawn at once as before: a geometry shader, a dynamic vertex / index buffer,
  constants not known yet. Stats line: "recorded R, drawn at once I, flushes F".
- Kept maps drawn again when the sun moved 2.9 deg x sin(height) (x1.25 / x1.5 for 2 / 3), within 0.1-1.5 / 0.2-2 /
  0.35-3 deg. shadowtest4 with no redraw: kept 1 at 25 deg: 0.5 deg exact, 1 deg 7 cm, 2 deg 15 cm off (uncorrected
  0.7 / 1.4 / 2.7 m); at 8 deg: 0.5 deg 0.39 m (uncorrected 6.3 m), 1 deg 1.1 m, 2 deg lost; kept 2 at 25 deg: 0.5 exact,
  1 deg 0.18 m, 2 deg 0.18 m; at 8 deg: 0.5 deg 0.56 m, 1 deg 1.39 m. A 0.3 m post's shadow kept at 2 deg (25 deg up).
- Harness: shadowtest2 (SsFlush after each frame's draws): all 17 pass, 741 replays recorded, 1 at once; shadowtest4
  (300 replays + the game's draws a frame): our pass 4.77 -> 1.93 ms (the rest: fill of the 800 m ground in the near
  map), tips identical to 1.26; shadowtest3 unchanged.
- Next: the rain map (RainAfterDraw: 40 draws a frame, 900 while filling) and lamp shadow maps (LsAfterDraw: up to
  LampShadowBudget 100 replays a frame) switch targets the same way: the same recorder for them.

## 1.28 (2026-10-18): slow movers, the sun renewed at every redraw
- User (1.27, screenshots): a turning crane leaves a smeared trail on a facade that goes at a redraw; building shadows
  still jump every 20-30 s; asks whether to replace the game's sun. Log 1.27 (x1): the game's sun moves smoothly
  (0.04 deg/s, a step every frame, largest 0.006 deg): no need to replace it. Kept maps drawn again 21-24 times per 900
  frames, nearly all for "a moving thing seen" (the 90 / 240-frame rule; the traffic's keys change every frame), and
  those redraws kept the map's old sun (only a 1.5-3 deg step renewed it: every 35-70 s, where what SD leaves showed).
  Recorded replays 88-98 a frame, at once 29-32 (= the cut-outs: their small pixel-shader constant buffers, < 64 bytes,
  were not copied). Shadow pass 2.1-2.7 ms (1.26 at x5: 11-13). Copies OK in game ("no copy yet 0").
- (1) Every kept-map redraw takes the sun of now (bSun = g_ssSun). (2) Cars' new keys no longer count as moving things
  (SsInstOf watch flag). (3) Slow movers: the key's rotation tag is 1/256 per axis entry (~0.2 deg), so a crane turning
  slowly gets a new key every few frames, each still for 2+ frames: kept every time = the trail. SsMoverCheck: when an
  instance of a mesh first becomes still, if the mesh's previous still instance lies within 1.5 x its radius + 1 m and
  was not drawn for 2 frames (the same object, moved), that spot (mesh, place, radius) becomes a mover (g_ssMover, 64 at
  most, logged "a slow mover"): its instances there are moving things (moving maps 1 / 2 every frame; none past 90 m)
  and the kept maps are drawn again. (4) CbShadow copies buffers from 16 bytes (was 64): cut-outs can be recorded.
  (5) Log: kept maps drawn again for: a start / the camera / the sun / a moving thing / age; slow movers N.
- Harness shadowtest2 + a 10 m jib turning 3 deg every 5 frames from frame 70, standing from 135: found as a slow mover,
  in the moving-things map at its angle now, no trail in kept 1 (its 0 and 18 deg images gone), none after it stands;
  no false mover among the other boxes; all 21 checks pass. (Harness gotcha: at frame 100 the D3D runtime gave the
  immediate context another method table, so the harness's vtable hook of UpdateSubresource fell off and the copies froze:
  every object read the jib's matrix. The mod hooks the function itself (inline), the game log shows copies fine; the
  harness now feeds the copy itself when its vtable hook is gone.) shadowtest4 unchanged.

## 1.29 (2026-10-18): our sun's path (an arc) and a soft sunrise / sunset
- User: the sun moves strangely, "like a figure eight", not rising on one side and setting on the other; in the morning
  there is no sunlight, then it comes on at once: wants a setting for that.
- Logs: the game's key light (hourly keyframes, LightRig) rises and sets on the same side: towards the light at azimuth
  -72 at sunrise, -55 at 19 deg up, -36 near noon, then back (-47 at 32 deg up after noon): a loop. The sky's glow has
  its own direction (KeyLightDir of the sky draw), ~15 deg lower than the light's (16:42: sky 34.8 deg, light 50 deg).
  The key light switches between the moon (~0.4) and the sun (~6) at once.
- SunPath (P_SUN_PATH 135, default on; sunshadow.inc SunPathStep, from each readback of the game's key light): ours
  keeps the game's height and puts it on an arc: theta from sin(theta) sin(M) = sin(height), before / after noon by the
  height's trend; towards the sun = cos(theta) E + sin(theta) (sin M up + cos M H). Noon (M, azimuth A) and the side it
  rises on are learned from the game each day (NFSLight_sun.txt; defaults 50 deg at -40, rising on the - side); the noon
  in use moves to a newly learned one at 3 deg/s, theta at 4x the game's motion + 2 deg/s (no jumps). Our maps follow
  ours (g_ssSun = ours while w > 0); the sun pass adds our light (P18 / P19: direction, share w, colour) and the game's
  key light for the rest (U x gOrig x F x (1 - w)), the game's term still removed exactly; the air, bounce light,
  half-res contact shadows, relief, cloud shadows use ours (SunLd / SunLc when w >= 0.5); the sky's glow and clouds:
  our side at the game's sky height (SK10); the cloud-shadow map: our light's direction. Past our maps no shadow with
  our sun (SP4.w; the game's map points elsewhere).
- SunFadeDeg (136, default 3): after the moon->sun switch our light comes in over that many degrees of the sun's travel
  (x1 time: ~75 s), and after the sun->moon switch it goes out over as many (going on along its arc with the day's last
  colour); a switch above 15 deg up (an F8 time jump) or the game's start: at once; time standing: 1.5 s. Our maps stay
  on while our sun shines (night = the game's night and w 0).
- Log every 10 s: "sun path: the game's .. up, azimuth ..; ours .. up, azimuth .. (theta, rising / setting, share)";
  "the game's noon learned".
- Harness ltest/suntest.cpp (b40): every shader compiles (main + sky); a simulated game sun (height 50 sin, a loop of
  azimuths -72 -> -36 -> -80, the moon at once below 4 deg): ours rises at -127, noon 50 deg at -40, sets at +48; height
  = the game's within 0.04 deg; azimuth step a frame <= 0.07 deg; light in over 1.7 s (3 deg at the sim's speed). With a
  wrong prior noon (game 38 deg at -20): day 1 no jump (<= 0.14 deg a frame) but up to 4 deg off in height around noon,
  day 2 exact (learned). shadowtest2 / 3 unchanged.

## 1.30 (2026-10-18): the time of day from the game's sun's azimuth; moon shadows ours; the corona follows
- User (1.29, screenshots): still a loop; our shadows froze; the game's shadows came back at times and in the evening; a
  "hole" of light in a building; asks to move the sun's halo and flare too.
- Log of 1.29 (17:19-17:26): the game's key light is not a sun's path: it comes on at once ~31 deg up at azimuth -7
  (towards it), wavers to 28 deg / -2.6, climbs to 50 deg at -38 (noon), goes down to 28 deg at -72 and goes off at once
  (the moon). It never reaches the horizon; its azimuth goes one way (-5 -> -72). 1.29 took the dawn dip for noon
  (learned M = 31.2): our theta stuck at 90 while the game's sun climbed (shadows froze), azimuths far off; at night our
  maps were off (NIGHT): the game's moon shadows (blocky) from dusk on; the "hole": kept maps shifted by SD for a sun
  that had turned tens of degrees in a moment.
- SunPath 1.30: time of day p = where the game's azimuth is between its day's first and last (learned when a whole day
  went by: began and ended low, noon between; NFSLight_sun.txt "azOn azOff M A"; defaults -5 / -72 / 50 / -38); p only
  goes on within a day (the dawn waver), at most 4x the game's motion + 1% of a day a second (at once after a jump, the
  night, the start). Ours: theta = 180 p on the arc (rises at A + 90 on the day's start side, noon at A, sets opposite):
  from the horizon when the game's sun comes on to the horizon when it goes off. Its light: the game's key colour x
  smoothstep(0, SunRiseDeg (new name, default 8), its height). The game's key light: taken out by day (it points
  elsewhere), kept at night (the moon), its share g 1 <-> 0 over 1.5 s at the switches (P20.x). Our maps: ours while
  g < 0.5, else the game's (the moon); a turn of over 3 deg at once: the kept maps drawn anew.
- MoonShadows (137, default on): our maps stay on at night for the moon (NIGHT no longer); the sun pass's moon term
  uses them (P20.y). Off: the game's moon shadows as before.
- The game's sun corona: shaders with SunCoronaDirection (gObjectCB: the fog / sky scattering shaders and some
  materials; their VS puts the sun on screen with it) found by reflection at creation (CoronaNote, PS and VS); by day
  their constant buffer is swapped at the draw for a copy with our direction (its sign against the game's key light
  learned and logged once: "sun corona: ..."). The sky's glow and cloud light: ours by day (full direction).
  The lens flare (rings, ghosts) not found by name in the shader dumps: if it is image-based (from the bright sun) it
  follows; else to find with a frame trace.
- Harness ltest/suntest.cpp (b40) with a game sun like the log (on at 31 deg / -6.7, waver, 50 at noon, off at 28 /
  -72, the moon elsewhere): day 2: ours 0.0 deg up when the game's comes on and goes off (light 0), at the game's noon
  50.0 at -39.3, rises at +51 and sets at -129, azimuth step <= 0.15 deg a frame, the game's key light out / in over
  1.5 s; learned -6.7 / -72 / 50 / -39.4. Shaders (main + sky) compile; shadowtest2 / 3 unchanged.


## 1.31 (2026-10-18): the game's day tracked as a phase all day and night; our moon; the sun's flare follows ours
- User (1.30, Shift+U on the flare): at dawn ours first follows the game's sun, then jumps to where it should rise; it
  sets too early, then "the game's sun" again (shadows in strange places); the horizon very dark in the evening:
  "dawn the game's, morning ours, evening the game's".
- Log of 1.30 (17:44-17:54, 64 lines "sun path" every 10 s): one game day 144.5 s (the user's day speed). The game's key
  light swings to and fro on one line: azimuth = c + r cos(2 pi phase) within 0.65 deg rms over 4 days, day and night
  (c -37.65, r 35.05: -2.6 at its dawn turn = phase 0, -72.7 at its dusk turn = 0.5); height 28 at both turns, by day
  28 + 22 sin^2 (going down in azimuth), at night 28 + 12 sin^2 (coming back). The sun comes on at phase ~0.92 (still
  coming back, before the dawn turn) and goes off at ~0.535 (just after the dusk turn); the moon's light 0.22 after
  dusk, 0.01 at midnight, 0.27-0.48 before dawn. 1.30 read the time of day from the azimuth by day only: it stood still
  at the turns (at dawn 20 s with no key light at all; at dusk ours set 10-20 s before the game's went off), and at night
  our maps took the game's moon (its line back).
- SunPath 1.31 (sunshadow.inc): the phase is a straight line in the game's time (the time stops while the game's light
  stands still: paused), fitted by weighted least squares to the last ~1.3 days of phase samples (one per 1/200 day)
  where the azimuth moves well (two phases fit an azimuth: the one nearer the line) and to the turns' marks (the
  azimuth 2.5 deg back from its furthest: a known phase). Over a whole day the azimuth's own unevenness no longer bends
  the line: the phase is off by a constant at most, and the switches are learned in the same phase. A new day speed:
  the latest 3% of a day off the line by > 1.5%: the older samples dropped; a turn's mark far from the line: the line
  anew from it. The phase shown follows the line, never back, at most 3x ahead, and never further past the next turn
  than the azimuth came back from it (+0.4 deg): the line cannot run away at an old speed where the azimuth tells
  nothing. Start / jump: the branch from the way the azimuth goes (by day / night until it moved 0.2 deg).
- Learned (NFSLight_sun.txt, format "v2 c r on off M day k"; the 1.30 file is not read): the swing from the turns'
  azimuths (where the azimuth turns back by 2.5 deg, whatever the phase; the first turn corrects its side at once), the
  sun's on / off phases (the first switch taken whole, later halfway; far ones only when seen at the same place 3 times),
  the noon height, the day's length. Learned values are eased in (0.2% of a day / 0.2 deg a second: no jump).
- Ours: the sun rises at the horizon when the game's comes on, sets when it goes off (arc: rises at c + 90 on the side
  the game's day starts, noon at c, height M). MoonShadows (on) is now our moon: the same arc through the night (rises
  as the sun sets, sets as it rises), the game's moon colour, faded in / out over SunRiseDeg like the sun; the game's key
  light is out all the time (P20.x 0) and our maps follow ours always (at least 1 deg up). Off: the game's moon with its
  own shadows at night (1.30).
- Steps of the game's light: by the cross product (acos of a float dot cannot tell steps under ~0.02 deg: the game's
  light moves 0.017 deg a frame at x5, so they read as "still").
- The sun's flare (the frame trace with it on): after the bloom, at half size, glare quads (dump VS 1766 / 1803: screen
  quads lit by (k^3 x 4) GenericVector4_B, k from -dot(GenericVector4_A, the view ray / normal): A the sun's direction in
  view space) times the sun's visibility (PS 2445 / 3094 sample a 32x32 target at GenericVector4_D, filled before by PS
  2493 / VS 1813: a point at the sun in view space through `projection`, 7x7 depth samples). These shaders known by
  their DXBC checksums at creation (FlareNote); for their draws (by day, ours on) the VS is ours: the same maths, the
  game's light (key light or corona, matched in view or world space; else as it was) replaced by ours in view space from
  this frame's camera record (t0), the glare faded with ours (FlareCB at b5). Logged once: the game's A against its key
  light / corona in view space (to confirm the convention in game).
- Harness ltest/suntest2.cpp (b41): our flare VSs against the game's (dump DXBC): signatures equal by reflection, outputs
  by stream output equal (max 1.3e-7) for: ours = the game's; ours elsewhere (= the game's VS fed ours, faded); the game's
  light its corona; something else (unchanged). SunPath against a game like the log, 2400 s: day speed 150 s, 4x slower
  for 900 s, a time jump of +0.3, a 15 s pause at the dusk turn; truth not the defaults. Mode 0: phase within 0.0054 of a
  day (settled), 0.0001 at the slow speed, through the pause 0.0005; ours at the horizon at all 15 switches; largest
  step 0.074 deg a frame; learned swing / switches exact. Mode 1 (the user's values, azimuth 1 deg off a sine, the moon
  1.2 deg off the sun's line): 0.0093; worst while a new speed is found 0.077 (the change at the dusk turn); all 16
  switches at the horizon. shadowtest2 unchanged.

## 1.32 (2026-10-18): our own sun by a clock
- User (1.31): the sun still switches on at once where the game's starts going one way; asks for our own motion to
  control: when it rises and sets, its angle, and a clock to set the evening / night / dawn by.
- Found: the user's ini has SunShadowMaps=0 (since before 1.31): SunPath needs our maps (g_sunActive), so in that session
  ours was off entirely (no "sun path: ... deg up" lines) and the game's sun was seen. The menu now says so on SunPath.
- The clock (hours): 06:00 when the game's sun comes on (its learned phase), + ClockShift (138). Ours by it: the sun from
  SunriseHour (139, 06:00) to SunsetHour (140, 20:45: the game's goes off at ~20:46) on its arc, noon height SunNoonDeg
  (141, 50), the arc turned SunTurnDeg (142) from across the game's line; the moon (MoonShadows) through the night on
  the same arc, its light MoonLight (143..144: 0.25, bluish). SunColour (143) on: the game's noon sun's colour (learned at
  its phase 0.15-0.35) through the air of our sun's height (Kasten-Young air mass, extinction 0.10 / 0.18 / 0.36 a unit
  of air mass past the noon's: orange and dim low); off: the game's key colour now. The menu shows the clock (now HH:MM,
  our sun's height) on ClockShift and the hours as HH:MM; the log line every 10 s starts with the time.
- Harness suntest2 (sunset set to the model's switch): mode 0 all pass; mode 1 two sunsets with ours 2.5 / 4 deg up at
  the game's switch (the hours are fixed now; the line's phase is off the game's by a constant in an uneven game).

## 1.33 (2026-10-18): the sky follows the sun (not the moon); a dimmer moon; the night's brightness; the paths shown
- User (1.32, a screenshot at 23:00, sunset set 21:45): dark, the moon should shine, but first a sun-like warm light,
  then it fades; the moon even at 0.05 too strong; the night should be much darker; split the sun and the shadows in
  the menu, clearer items; a debug showing our sun's path and the game's, the sun as a dot.
- Cause: the sky's glow and cloud light (SK10), the corona and the flare took our moon's direction at night; the
  game's sky still in its twilight (its sun colour orange and bright) drew a sun at the moon. Now they take g_sunSky:
  our sun all the time, at night on its circle under the horizon (the glow where it set, gone deeper into the night);
  the flare's light is the sun's (0 at night).
- MoonLight: a tenth of before. NightEV (146, -1 EV): added to the LOOK exposure by the night's share g_nightF (0 with
  our sun at the horizon, 1 from 8 deg under it; with ours off: 1 - the game's day).
- SunPathDebug (145): drawn at Present (also with the menu hidden) with the overlay's VS: on the screen the paths as dots
  (ours over the day: yellow the sun, pale blue the moon; the game's light seen over its day, 128 bins of its phase: cyan
  the sun, magenta the moon; now: big dots), the horizon grey; a sky map bottom right (the rim the horizon, the middle
  overhead, up where the camera looks). The camera from this frame's camera record.
- Menu: SUN & MOON (sun / moon on, the clock, sunrise, sunset, noon height, turn, fade, strength, warmth, colour, night
  light, moon brightness, night EV, debug) and SHADOWS; shorter labels; times as HH:MM.
- Harness suntest2: mode 0 all pass; the debug picture drawn offscreen (sundebug.png) looked at.

## 1.34 (2026-10-18): the sky darkens with our night; the game's disc in the debug
- User (1.33, screenshots 21:21-23:55, sunset 21:45): the sky and our clouds stay sunset-lit until ~00:00 ("night
  only at 12"); the game's moon disc lower than its path in the debug.
- Our sky draws with the game's palette (its gradient, SunColour, cloud colour), which keeps its twilight ~3 h of our
  clock past its sun going off (its night lum 0.01 only from phase ~0.69 = our ~00:30). SkyNight (147, on): with our
  sun under the horizon (g_nightF, SK9.y) the gradient goes to its luminance x (0.55, 0.65, 1) x 0.22, the game's cloud
  colour likewise (x 0.25), no sun glow, the clouds' sun light x 0.1; night = max (the city's glow, the stars).
- The game draws its sun / moon disc where its sky's light points (its corona's direction, ~15 deg under its key
  light): the debug now shows that path too (the same colours, darker) and the disc now.
- Harness suntest2: mode 0 all pass, the sky's and the debug's shaders compile.

## 1.35 (2026-10-18): the game's sun sprite gone, our discs; the sun dimmer when low; the dawn's haze
- User (1.34; sunset moved to 00:00): flares / glow of the old sun still there; the haze black for the first ~30 game
  minutes of dawn; our sun's colour should suit the set times (with sunset at 00:00 it blinds in the evening).
- Log: our flare VSs drew 26-27 thousand times (the swap works). What stayed: the game's sun / moon sprite (an effect's
  quad, PS 2623 / 2757 of the dumps, reading the sun's visibility 32x32 target at t1) and its bloom. Now not drawn while
  ours shine (known by its PS and that target, captured at the visibility draw); our sky draws our sun's disc (0.4 deg,
  warm when low, SK9.zw) and the moon's (SK11) under the clouds.
- Our sun's strength by its height like the game's (~sin(height)^1.3, SunLowDim 148), the air's extinction only as a
  tint: at 18 deg ~0.3 of noon (1.32-1.34: ~0.8).
- The haze's sky light (AirLight): with ours, max(its light, the noon sun's by our sun's height from 4 deg under the
  horizon, P20.z): low at dawn it had almost none and darkened the distance to black.
- Harness suntest2: all pass; shaders compile.

## 1.36 (2026-10-18): the haze by the clock; the moon hangs; the trace names the VS
- User (1.35): the haze is the issue: set when it comes and goes (strong at dawn, a little by day, none at night: it
  only shows as a fault in the distance); move the game's moon texture to ours (ours is "only a flashlight"); our moon
  should not cross the sky like the sun: hang somewhere, move a little over the night.
- Haze x (HazeAmount): HazeNight (152, 0) at night, rising to HazeDawn (149, 2) over the hour before sunrise, thinning to
  HazeDay (151, 0.5) over HazeDawnHours (150, 2.5 h), back to HazeNight over the hour after sunset (g_hazeMul into P4.y;
  1 with our sun off). In AIR; the dawn line shows the multiplier now.
- The moon: MoonHeightDeg (153, 35), MoonTurnDeg (154, 0: over the sun's noon), drifting MoonDriftDeg (155, 20) over the
  night the sun's way; its light in over the night's first 8%, out over its last.
- The game's moon: not the effect sprite of 1.35 (it stays at the game's place at night), not one of the screen-quad
  VSs with gOffsetXYZ (1783-2018 of the dumps: screen passes). The frame trace (Shift+U) now writes each draw's VS
  checksum (its first 4 bytes, as the dumps' DXBC, VsSumOf from the kept VS code): a trace at night with the moon in view
  will name its draw.
- Harness suntest2: all pass (the moon at 35 deg at the game's midnight; at the switches its light low).

## 1.37 (2026-10-18): the game's moon moved to ours
- The night trace (23:02, Shift+U with the moon in view; 1.36 writes the VS): just after the sky dome a textured quad of
  an effect, VS 1859 of the dumps (POSITION x worldViewProj; colour through the exposure) with PS 2561 / 3030
  (DiffuseSampler, gVfxConstants): the moon, placed in the world where the game's moon is.
- For these draws (by their DXBC checksums; our sun / moon on) the VS is ours (VS_Moon): the same, but where its middle
  (worldViewProj row 3) is on the screen in the direction of the game's moon (its sky light or key light, within 6 deg),
  the whole quad moved on the screen to our moon's place (size and look kept; from this frame's camera record); our
  moon not up: out of sight. Our sky's moon disc (1.35) no more.
- Harness suntest2: our moon VS's signatures are 1859's; by stream output: not the moon: as the game's (4.8e-7); the
  moon: the game's output moved to ours (4.8e-7); all else passes.

## 1.38 (2026-10-18): the moon matched by its corners
- User (1.37, screenshot with the debug): the moon's texture stayed at the game's disc place. Log: the moon VS was swapped
  (logged under the wrong name) but never matched: the effect's mesh is in the sky's world (its origin, worldViewProj
  row 3, is not the moon). Now each corner within 12 deg of the game's moon (its sky light or key light) moves by the
  game's moon's screen place to ours (the same shift for all: the quad kept).
- Harness: the mesh's origin mid-screen, its corners at the moon: moved to ours (4.8e-7); all pass.

## 1.39 (2026-10-19): lamp groups edited in the menu; a lamp budget; reflections reach up, our sky in them
- User: lamp shadow maps cost without a visible gain; lamps very heavy with many of them (windows); toggles per kind and
  an in-game editor (brightness, colour...); reflections cut off vertically, our sky not in them.
- Log (night): lamps 6.2 ms, air (with snapshot, reflections) 4.1, half-res 3.5 (5120x1440); 3713 map lamps. Each pixel
  walks every lamp of its tile (light, shadows, glow in the air); every lamp had the global radius.
- Lamp groups (NFSLight_lamp_presets.txt, now "name hue sat power on radius reach glow"; old lines read with on 1, 0, 0,
  glow 1): a group off is not sent; its own light radius (LampX.y: fewer tiles, less work a pixel) and reach from the
  camera; no glow in the air (LampX.z). Menu LAMP GROUPS: Group (name, lamp count) and its values (mirrored params
  156-163, written back and saved a second after a change; Shift+P reloads). LampsMax (164): lamps a frame at most.
- Reflections: the ray goes SsrRay (165, 150 m) past the point (was 40 m: walls and towers cut). SsrSky (166): our sky
  as seen in a panorama (1024 x 256 R16G16B16A16F, 2 in turn, mips; PS_SkyPano: each texel's direction found on this
  frame's screen, sky there: its colour eased in, else kept): rays off the screen or into the sky take it (rough: a
  blurred level; never seen: the seen ones' mean), hits fade to it at the screen's edges.
- Harnesses: shaders compile; suntest2, shadowtest2 pass.

## 1.39b / 1.39c (2026-10-19): the sky panorama fixed
- User (1.39): neither our sky nor the game's in the reflections. 1.39b: the panorama shown in the debug (a strip at the
  top) and its smallest level read back every 10 s ("sky panorama: N% seen"): 0% seen, all checks. PS_SkyPano worked on
  made-up data (ltest/panotest.cpp: the colour and place right), so the sky test failed in game: the passes find the sky
  by depth - t1.w == 0 within 1e-9 (bit-exact with the game's own ray); the ray rebuilt from the camera record is not
  bit-exact. 1.39c: the sky where the depth gives a distance over 15 km (or none).

## 1.40 (2026-10-19): menu groups by Shift+I/O; wetness by WetGround, roads first, no wet trees, puddles; rays through facades; near shadows whole
- User (1.39c: the sky is in the reflections now): too many settings to walk (jump by group); Wet ground wets everything
  (trees too), reflections ignore buildings / too bright (buildings white or grey in them), Puddles does nothing; near the
  camera (our red cascade) shadows missing, whole building shadows gone at times.
- Menu: Shift+I / Shift+O: the first item of the group before / after (not in the lamp editor).
- Wetness: 1.39 divided it by WetGround again (wet01 = wet / WetGround: how wet the reflections looked did not follow the
  setting), and took "up" as the larger of the geometric and the normal map's normal (leaves face up in their normal
  maps). Now: wet = WetGround x up (geometric normal where known) x open x (roads 1, other floors WetOther (167, 0.3),
  grass 0.05); puddles on their own (Puddles; were x WetGround and only on asphalt darker than 0.16-0.3: now 0.3-0.5).
- Rays: the hit test's thickness + 1.2 x the step (long rays, 150-400 m, stepped through facades and took the sky
  behind). The panorama keeps all beyond 25 m (what is around, not only the sky): rays off the screen and hits fading at
  its edges take buildings there, not the bright sky.
- Shadows: our nearest (27 m across) got only the game's nearest cascade's casters (18 m) and its middle's; a building
  only in the game's widest (450 m) casting into ours was missing. Now every caster whose shadow reaches our nearest
  (SsReaches), once a frame (SsInst.nearF). The game's widest is drawn every frame (1900-2300 draws a frame in the log).
- Harnesses: suntest2, shadowtest2, panotest pass; shaders compile.

## 1.41 (2026-10-19): the reflections' sky follows the time of day; no far road in it; smoother puddles
- User (1.40: white buildings gone, settings work; near shadows still not right: later): the sky in puddles never
  changes with the time of day; in puddles lighter "puddles far away" or clouds, moving with the camera (parallax);
  puddle edges glitchy.
- The panorama only learns where the sky is on the screen: looking down, its old (day) sky stayed. Now kept premultiplied
  and fading (~8 s half, P21.z from the frame time); the gap filled by SkyGuess (the haze's sky light as AirLight: the
  sun's by its height, the city's glow at night; brighter at the horizon).
- 1.40's "all beyond 25 m" took the far road (and its puddles) near the horizon: now buildings only over 2 deg up.
- Puddles: no colourfulness gate, a soft brightness gate 0.25-0.65 (the texels' detail made grainy edges).
- Harness: shaders compile; suntest2 passes; panotest: the panorama gets the sky right (premultiplied, a 0.35 a frame).

## 1.42 (2026-10-19): puddles stay put; mirrors sharp; fewer glints
- User (1.41): in the debug view (wetness white, puddles blue) the puddles ride with the camera; reflections in puddles
  soapy and grainy at full size; too much shine in many places.
- The apply pass (PS_SSRApply) had no camera record at t28 (the lamp finder unbinds it; the blur leaves the last frame's
  or none): world = rel + 0: the wetness, the puddles and the roofs' dry patches were laid out around the camera. The
  ray pass had the right one (the two disagreed). Now this frame's record is bound for it.
- The gloss rides on the reflections' w (dist + round(gloss x 15) x 1e5; SsrDist / SsrGloss): the smoothing leaves
  mirrors (over 0.75, puddles 0.95) unaveraged (only fireflies held to the neighbourhood's mean + 2 spread), the rest
  averaged from samples held the same way; history fetched by point (the gloss on w), less of it on mirrors.
- A wet film's Fresnel at a glancing angle goes up to its gloss, not 1 (rough wet asphalt was a mirror far off). Dry
  reflections only from a specular over 0.08 (full at 0.15; was 0.04 / 0.08): stones shone dry.
- Harness: shaders compile; suntest2, panotest pass.

## 1.43 (2026-10-19): settings to find the sparkle; highlights' anti-shimmer
- User (1.42: puddles fine now): still noise / sparkling dots in the reflections (worse, it feels); asks for settings
  or debug to find what makes it.
- Menu group NOISE / SPARKLE: SpecAA (173, 1: the highlights' lobe widened by the normal's spread from pixel to pixel,
  in the sun pass and the lamps: stones' normal maps made lone bright pixels flicker), SsrSmooth (168: none / by gloss /
  always 4x4), SsrClamp (169: bright dots cut at mean + N x spread, 0 off), SsrHistory (170: x the frames' blend),
  SsrJitter (171: rays jittered or not), WetBumps (172: the stones' relief kept in wet reflections, was 0.1 fixed),
  WetLightGloss (174: the gloss wet ground gets for the game's own lights, was 0.7; only used while DryGloss < 1).
  Constants P21.w, P22, P23; rain RN2.w.
- Harnesses: shaders compile; suntest2, shadowtest2 pass.

## 1.44 (2026-10-19): reflections sharper, no jitter by default
- User (1.43): only turning the rays' jitter off helped; the reflections are mush next to the sharp scene, as if 4x4.
- SsrJitter off by default (the per-pixel jitter's noise did not settle over frames). The smoothing: 3x3 around the
  pixel (1-2-1), for gloss under ~0.7-0.9 only (the 4x4 box from -2..1, half a pixel off, made blocks). Wet ground's
  reflections' gloss WetSharp (175, 0.8; was 0.62 fixed: a high blurred level of the scene).

## 1.45 (2026-10-19): anti-shimmer for bumpy reflections; the reflections' sky keeps its level
- User (1.44: nicer, but grain and heavy shimmer; the sky not seen is forgotten and goes white).
- PS_SSR: the normal map's spread from pixel to pixel (ddx / ddy of the G-buffer normal, before any return) x what the
  wet flattening leaves of it raises the roughness (SpecAA, now for reflections too): wet cobbles' sharp reflections
  scattered into shimmering dots; flat floors and puddles stay sharp.
- The panorama is kept divided by the sky's level at writing (P23.z: 0.02 + g_skyLum with ours on) and multiplied back
  when read: unseen sky follows the time of day in brightness; it fades over ~60 s (was 8); never seen: the seen ones'
  mean, else the guess at half (1.41's guess was far brighter than the game's dark dawn sky: white reflections).

## 1.46 (2026-10-19): the reflections' history works (FP16 overflow since 1.42); temporal AA; the sky probe
- User (1.45): still shimmer; asks whether anti-aliasing (general or the reflections', not 3x3 / 4x4) can solve it; the
  player can never look up, so the sky is never seen and never reflected right: it needs loading automatically.
- Cause found: 1.42 put the gloss on the raw reflections' w (dist + gloss step x 1e5) in an R16G16B16A16_FLOAT target:
  past FP16's 65504 for any gloss over 1/30. Since 1.42 there was no history at all (the distance test never held), no
  depth-aware smoothing and no gloss-based sharpness: why only turning the jitter off helped (1.44).
- PS_SSR writes a second target g_ssrAux (R16G16_FLOAT, t69): the gloss and the ray's length to its hit (1000: the
  sky); w is the plain distance again.
- PS_SSRBlur: temporal anti-aliasing for the reflections alone. The rays jittered anew each frame (SsrJitter on again,
  default and the user's ini); the last result taken at ~90% (x SsrHistory) from where the reflection was a frame ago:
  for gloss over 0.45 the reflected point's mirror image (surface + view direction x the ray's length), else the
  surface; a third try at the same pixel in camera space (the player's car moves with the camera). The history texel is
  accepted only if its point (its distance along the last camera record's ray) lies on this pixel's plane (geometric
  normal; tolerance 5 cm + 0.8% of the distance); resampled Catmull-Rom (5 bilinear taps) and clipped toward this
  frame's 3x3 mean within SsrClip (176, new, 1.25) x its spread. Just uncovered: half the 3x3 blur for those frames.
- Sky probe (sky.inc): our sky in a 128^2 cube with mips (t68, for PanoSky where nothing was seen of late). The game's
  dome draw replayed with a face's rows: its VS is world = v0 x cb1[11..13] + cb1[14], clip = world x cb1[7..10].xyww
  (from NFSLight_sky.txt); our copy of the VS constants (240 bytes copied from the game's on the GPU, then rows 7..14
  copied in from a per-face buffer: x / y = the face's right / up, z = w = its axis, no translation; world rows = the
  axes at 0). Per face: the cloud PS marched at once (SK5 = 1/128, SK7.yz = 0.5: no 2x2 shift, SK9.x = 0: no depth
  test), then the sky PS over it (SK9.z = 0: no sun disc), blended in at 25% (blend factor; 100% for the first fill
  of all six or when older than 120 frames); one face a frame, GenerateMips. Shown under the panorama strip in the
  sun debug view (SunPathDebug).
- Harnesses: probetest (new, b43: a replica of the dome VS; the cube's brightest texel 0.2 deg from the key light,
  100% covered, the screen's sky bit-identical with the probe on / off, a face a frame); taatest (new, b44: a mirror
  floor reflecting a striped wall: history error 0.015 against 0.150 without; by the mirror image 0.015, by the
  surface's place 0.077; a still view's noise to ~30% in 24 frames, rough too); panotest, suntest2 pass. (The D3D debug
  layer is not installed here: the copy into a constant buffer checked by the result only.)

## 1.47 (2026-10-19): the reflections' source before the game's effects; big matte puddles
- User (1.46 shots, night, wet: likes the reflections now): cars are white / grey in reflections; wants a kind of puddles
  that are big but matte (a blurred reflection), as the game's own.
- Shots zoomed: under an oncoming car the puddle shows a flat pale teal block with the headlights, not the dark car. The
  air pass (and the snapshot, the reflections' source) runs right before the post-processing, so the scene then has
  every transparent: the halos the game draws over cars' headlights (traffic headlights are emissive + sprites, no
  lights: 0.62 recon) wash the car's front pale, and the reflections showed that.
- SsrEarly (180, on): after our sun pass, at the first draw on the scene target that blends and writes no depth (not the
  game's light shaders: LightKindOf), the scene is copied (CopyResource, a full-size texture like it); the snapshot's
  reflection output (g_hrt[6], PS_Snap's SV_Target1, via t70 + P24.z) and the sharp source (t39) read the copy; the
  bounce / lamp finder's output (g_hrt[4]) stays the live scene (the finder needs the sprites). Emissive signs, lamps
  and windows are in the G-buffer's add target: in the copy. Logged: "reflections' source: the scene copied before draw
  N after the sun pass (ps, its name, vs checksum, blend)", when that shader changes or hourly. The frame trace
  (Shift+U) lines now also give "blend src*100+dest" and "dw" (depth written), and mark the draws after the copy.
- Big matte puddles: PuddleBig (177, 1), PuddleBigSize (178, 0.5), PuddleBigGloss (179, 0.6) in RainCB RN3 (after RC:
  832 bytes). BigPuddle(world): value noise 12 m / 4 m / 1.2 m, cut at lerp(0.72, 0.4, size). Wetness() puddle = max(the
  small mirrors (Puddles), the big) on road-dark floors, out pGloss (0.95 where the small ones win, else PuddleBigGloss);
  PS_SSR / PS_SSRApply gloss = lerp(WetSharp, pGloss, puddle); GlossFix (the game's lights' gloss) the same (it still
  had the 1.40 grey x asph puddle mask). Puddles' Fresnel water's (0.98 at a glancing angle) blurred or not.
- Harness early147 (new, b45): no copy without blending / on another target / with depth written / for a game light,
  a copy before the effect's draw holding the scene before it, once a frame; on 128 x 128 m of dark road (Puddles 1)
  big matte puddles 19% (patches ~5-15 m, gloss 0.62), small mirrors 22% (puddles147.png). taatest, probetest,
  panotest, suntest2 pass.

## 1.48 (2026-10-19): the reflections' copy works with the game's typeless scene; damp patches
- Log (1.47 in game): "reflections' source before the effects: no copy (5120x1440 format 1)": the scene texture is
  R32G32B32A32_TYPELESS; a view with no description fails on a typeless texture, so 1.47's SsrEarly never ran (the cars
  were still pale). The copy's view now takes the scene RTV's format (g_air.rtvFmt, as g_sceneSrv). The copy is
  R32G32B32A32: 118 MB at 5120x1440, ~0.3 ms.
- User (1.47 shot, big puddle on cobbles): the big ones change their gloss but still reflect almost as a mirror; wants
  just matte wetness in places. 1.47 gave every puddle water's Fresnel (0.98) and full flatness.
- PuddleBigWater (181, 0.2; RN3.w): Wetness() out pWater (the small mirrors 1, the big ones this, blended by the
  small ones' share). Flatness (PS_SSR flatK, PS_SSRApply's normal) and water's Fresnel only x puddle x pWater;
  otherwise the gloss's Fresnel (0.02 + (gloss - 0.02) f5) and the bumps kept. Darkening 0.35 x max(wet, puddle x
  (1 - pWater)) + 0.1 x puddle: a damp patch is as dark as fully wet ground (the small mirrors as before).
- Harness early147: the scene typeless R32G32B32A32 with a typed RTV (as the game's); the big ones' water 0.25 for 0.2
  (the small mirrors' share inside them). suntest2, probetest, taatest, panotest pass.

## 1.49 (2026-10-19): the small puddles' settings; AO over frames
- User (1.48: cars reflect right now, puddles fine): the same settings for the ordinary puddles; AO is very noisy.
- PuddleSize / PuddleGloss / PuddleWater (182..184; 0.5, 0.95, 1 = as before) in RainCB RN4 (848 bytes): the small
  ones' threshold lerp(0.7, 0.42, size) (+0.14), their gloss and water in Wetness's pGloss / pWater and GlossFix.
- AO: 8 samples at half size, turned anew each frame (IGN), smoothed only with sky occlusion on, by a 4x4 box half a
  pixel off: per-frame noise. PS_ABlur now always (AO or sky occlusion on): 5x5 1-4-6-4-1 depth-aware, then the last
  result reprojected (this frame's camera G[L1.w], last frame's record t28; its distance within 2% + 0.1 m), clamped
  to the 3x3 neighbourhood (mean +- 1.5 spread, with the smoothed value), 85%. Into g_hrt[9 + cur] (kHalfRT 11), the
  last one at t71, P24.w.
- Harness aotest (new, b46): floor pattern + noise 0.25: raw 0.124, smoothed 0.042, 24 still frames 0.016, moving
  (0.3 m + 0.5 deg a frame) 0.023. early147 (small puddles 21.9% as before), taatest, panotest pass.

## 1.50 (2026-10-19): no relief on cars
- User (1.49: all fine now): sharp relief shadows on cars (dark lines round the door handle, seams; facets).
- Relief() integrates the G-buffer normal against the surface's plane from the depth (GeoN): on a car's low-poly body
  the smooth normals over flat facets read as bumps. The paint test (spec luminance > 0.06) missed this paint.
  OnCar(world): inside a box (|x| < 1.45, z -4.3..4.4, y 0.06..3.3 m) of any car in RainCB's list (RC: the player's and
  the 15 nearest traffic cars, bound in the sun pass by RainBind) -> relStr 0.
- Shaders compile (panotest); shadowtest2 passes.

## 1.51 (2026-10-19): no NaN dots from bright lamps in reflections; the new passes timed
- User (1.50): glitches on a tail light's white LEDs (coloured / black dots); FPS lower than before (day 45-50 -> 35,
  night 25-30 -> 25) after the AO or another fix.
- The sharp reflection source (tScene, the scene itself, R32 float) is not clamped: LED pixels past FP16's 65504 went
  inf into the R16G16B16A16 reflection target, and the 1.46 history (Catmull-Rom, clip: inf - inf) made NaN that stays.
  PS_SSR clamps its output to 6e4 (NaN -> 0); the blur guards the history fetch (NaN -> the mean) and its output; the
  AO history fetch too.
- The log's passes were as before (half-res ~4, sun ~2.8, snap ~3, reflections ~2.4, air ~4.7 ms); the 1.47 scene copy
  (in a game draw) and the 1.46 sky probe (in the sky draw) were not timed: new slots "reflections' copy" and "sky
  probe" (in mod GPU). The timing text buffer 768.
- Harnesses: taatest, aotest, probetest, panotest pass.

## 1.52 (2026-10-19): the sky probe cheaper; the copy after the game's deferred lights; no sky under cars
- Log (1.51): sky probe 0.6-1.3 ms (the cloud march at 128^2 at full quality), the copy 0.37 ms; the copy came before
  draw 1 after the sun pass: additive "deferred_depthBufferSamp, deferred_normalBufferSam, ..." shaders (the game's
  other deferred lights, light volumes) not known to LightKindOf. User: white halos on the road under cars.
- Probe 64^2, a face every other frame, the clouds at the lowest quality (SK4.w 0); PanoSky mips x6.
- EarlyCopyCheck skips shaders whose names have "deferred_".
- PS_SSR: tHide = where the ray first went behind a surface; a miss then returns the sky x saturate(tHide / 5 - 0.2):
  a ray from the road going under a car's body (its underside not on screen) found nothing and took the (now bright,
  1.46 probe) sky.
- Relief's OnCar only where Relief can work (under 16 mm a pixel): 16 cars' boxes per pixel everywhere cost ~0.8 ms.
- Harnesses: probetest (every other frame), taatest, early147, panotest pass.

## 1.53 (2026-10-19): a lit square in far buildings' shadows; shadows drawn again more often as the sun moves
- User (1.52: 42 FPS by day now): a square from a shadow cascade cut out of a far building's strong shadow; shadows
  move jerkily with the time of day (stretched, then jump to their place).
- Square: our nearest (and kept maps after a redraw) hold only what the game draws for its shadows now; a far building
  outside that is missing there. SunMaskAt: where its cascade finds no caster, the wider kept cascades (2, 3) are asked:
  a caster over 2 m away along the sun at the point (0.5 m bias: not the surface's own) -> 5 taps there (shifted by SD
  x that distance) -> its shadow. Lit pixels pay one or two depth taps.
- Jerk (log: kept maps drawn again for the sun 0-1 times in 900 frames: steps of 0.75..1.5 deg at our sun's ~0.05
  deg/s, SD's shift between them stretched, the redraw jumped): ShadowSunStep (185, 0.3 x the step) in SHADOWS.
- Harnesses: shaders compile; shadowtest2/3/4 run (no new failures).

## 1.54 (2026-10-19): buildings out of the game's shadow view still cast (the city's height map)
- User (1.53): a little better, the jerk and the square still there; buildings behind the camera cast no shadow.
- Our maps (and the kept ones after a redraw) take only the casters the game draws for its own shadows, fitted to its
  view: buildings out of it cast nothing. New: the city's sun shadow from the rain map (the city's height from above,
  512 m, kept: whatever the widest cascade ever drew, behind the camera too): PS_CityShadow (every other frame, 1024^2
  R32F, t72) stores per texel the height under which a point is shaded by something 10..245 m towards the sun (64 steps
  of the map); SunMaskAt, where no cascade (nor the kept 2, 3) finds a caster: CityLit(world) = saturate((y + 0.3 - h) /
  1.2). Casters nearer than 10 m are left to our maps (tree canopies near would shade as solid blobs). ShadowCityMap
  (186, on) in SHADOWS; SD[0].z its flag.
- Harness citytest (new, b47): a 30 m block 40 m east, the sun from the east at 20 deg: shadow height 15.3 (15.4 exact),
  24.6 at 25 m (24.5), low beside it and past its reach. Shaders compile; shadowtest2/3 run.

## 1.55 (2026-10-19): the game's time of day from the menu; the city's shadow without a saw-tooth edge
- User (1.54): ShadowSunStep 0.1 much better (wants a bit faster); the city map places buildings right but with big
  visual bugs (saw-tooth edges); far buildings' shadows still go missing at times; wants the day's speed and a time of
  day to scrub in the mod (not the ini and F8).
- The game's time (found in the dump): the environment update 0x8B3F10 (this = env) reads [env + 0x2A84] (seconds,
  0..86400; x 1/3600 = 0.000277778 at 0x8B47B7 -> the hour index). Its caller 0x8B5D70 gets ecx = world + 0x18B80,
  called from 0x476DFD with ecx = game + 0x2BC400; the game object: the global [0x10EC5F0] (main loop 0x427EC2..).
  So time = [0x10EC5F0] + 0x2D7A04 (float). gametime.inc: each frame (Present) the game's own advance since our last
  look x TimeSpeed (187; jumps over 900 s are the game's own, kept); TimeOfDay (188, 0..24 h, K/L 15 min) changed in
  the menu -> the time set, else it shows the time now. Read / written under SEH; logged once ("game time: found").
- PS_CityShadow: 80 coarse steps (to ~345 m), then 16 between the best step and the one before (its near edge: the
  coarse steps of 1.5..7 m quantised the shadow's height -> the saw-tooth).
- ShadowSunStep down to 0.02.
- Harnesses: citytest (15.5 / 24.6), panotest, shadowtest2 pass. Not checked in game: the time pointer.

## 1.56 (2026-10-19): the game's clock drives our sun; the day's speed through the game's own field; no crane trails
- User (1.55): after a time change the sky / our sun out of step; a crash while scrubbing; the speed works now and then;
  the city's shadow a mess near moving cranes; saw-teeth at some angles still.
- The game's time advance found (0x8B4C00): time += dt x [env + 0x2A90] (its speed, game s a second), + [env + 0x2AA8]
  (a jump, then 0), wrapped at 86400 (or held between [+0x2A8C], [+0x2A88] when they differ); [+0x2D08] += dt, then
  +0x2D04 = the time (what the environment shows). The setter 0x892960 (a message, 0x8A9824) writes the time, the
  limits, the speed and +0x2D04. 1.55 rewrote the time each frame (x TimeSpeed): fought the game's own advance.
- gametime.inc: TimeSpeed scales the speed field (the game's own last value x TimeSpeed); TimeOfDay writes +0x2A84 and
  +0x2D04; only while the world is drawn (g_air.frame) and the object looks right (time 0..86400, speed 0..100000).
- SunPathStep: its phase = the game's time / 86400 + TimeSunOffset (189), learnt once where its azimuth line is sure
  (a tenth of a day of samples, 600 frames averaged), then kept: jumps and speed changes at once (the azimuth line
  lagged after each: the sky's night out of step).
- The crash (Event log 13:33, NFS13+0x151F8E: a movaps from an array in 0x551F**): the game's own function, the same
  one as the 0.19-era crash (NFS13+0x151C29); not known to come from the time writes.
- Rain map: shadow draws of moving things and slow movers' spots (g_ssRainSkip, from the shadow instance test) are not
  drawn into it: cranes left trails there (whatever was ever drawn stays), the city's shadow a mess.
- Harnesses: suntest2, panotest, citytest, shadowtest2 pass; raintest's edge lines read as before (not touched).

## Rollback to 1.54 (2026-10-19)
- User (1.56 shot: puddles broken into white speckles, lighting and sky broken, time sometimes spinning endlessly):
  back to the version before the time control; not needed for now.
- Installed NFSLight_v154.asi.bak + the 1.54 HLSL; sources restored from the v154 / v155 backups (nfslight.cpp, NFSLight.hlsl,
  menu.inc from *_v154; sunshadow.inc, rain.inc from *_v155 = their 1.54 state); gametime.inc removed. Rebuilt: the same
  size as the 1.54 ASI. 1.55 / 1.56 kept as *_v156.*.bak (and *_v155 for 1.55).
- For later (from 1.56): the game's time = [0x10EC5F0] + 0x2D7A04 (env + 0x2A84), speed env + 0x2A90, jump + 0x2AA8,
  shown + 0x2D04; the learnt offset of our sun's day phase from the game's clock: 0.161 (TimeSunOffset in the ini).
  Unknown what broke the puddles / lighting in 1.56 (the speed field written? the rain-map skip?): to check before reuse.

## 1.57 (2026-10-19, from 1.54): car paint reflections without a mosaic of squares
- User (1.54 back, fine): sharp squares in the reflections on a car's body.
- PS_SSRBlur's history test used the depth's normal (GeoN): on a low-poly body a flat facet per triangle; the history
  held on some facets and not on the next (fresh pixels look different): a facet mosaic. On car paint (PaintOf > 0.3)
  the plane is the G-buffer's smooth normal, the tolerance x3, and no mirror-image candidate (a curved body).
- World editing (asked to think about): HAWAII has 169 TRK_UNIT*.BNDL (resource types 0x5 177, 0x2 113, 0x1 110,
  0x15 73, 0x51 60, 0x14 60, 0x20f 15, 0x205 11, 0x7 9, 0x214 9, 0x217 4, 0x81 3; no debug names), 8 ARENA, 7 DISTRICT,
  GLOBALRESOURCES (97 MB), WORLDLIST, PVS, TRIGGERS, TRAFFIC.

## World editing, step 1 (2026-10-19): bundles rewritten, props added to a track unit (test)
- burnout.wiki Resource Types (Most Wanted): 0x50 InstanceList, 0x60 PolygonSoupList, 0x204 DynamicInstanceList,
  0x205 WorldObject, 0x20F / 0x214 Groundcover, 0x213 LightInstanceList, 0x215 / 0x216 Compound, 0x217 PropObject
  (PS3 symbols: version, Model*, damaged Model*, physical definition handle, impact effect / sound handles, reset
  distance^2, remove instead of reset), 0x218 PropInstanceList (not documented: decoded here).
- PropInstanceList: header [2, 16, count, 0]; 0x60 a prop: 4x4 matrix (w 1.0 per row), +0x40 PropObject* (import),
  +0x48 id, +0x4C 1.0, +0x50 offset of an optional "InstanceAdditiveAndAO" block; then those blocks; the import
  table (16-aligned) per prop. 169 units, 12290 props, 112 kinds; all re-serialised byte-identical.
- Bundle 2 here: header, entries (72 B), block 0 and 1 packed, each resource zlib level 9 (the original bytes again).
  _NFSLight/worldtools: bndw.py (writer, byte-identical round trip), props.py, addprops.py, restore.bat.
- Test installed: TRK_UNIT157 (the player's start, camera ~1730 33 2311) + 3 props: a copy of inst 218 (kind
  04ff5d30, 111 in the city) at 1731.9 31.6 2314.4, of 82 (c3da99c2, 941) at 1739.4 31.6 2313.4, of 80 (e8507222,
  379) at 1739.0 31.6 2316.4; ids 23acd2..4 (past every id). Original in worldtools/orig. Not yet seen in game.
- 2026-10-19 (user): the 3 copies are there (a bench and a planter seen; the world editor picks "PIECE of the object
  at 1739.43 31.61 2313.41" = our copy), no crash, physical. Added props in TRK_UNIT bundles work.

## 1.58 (2026-10-19): world editor copies (Ctrl+D) and baking props into the track units
- worldedit.inc: a copy is an edit (copy, cn, src; key WeCopyKey(src, cn)) placed from the source as the game puts it;
  drawn after the source's draw (also when the source is hidden) by WeCopiesDraw: the same draw with the copy's
  matrix through the whole draw path (BeforeDraw, our shadow replays, AfterDraw), picked and selected by its own key.
  Ctrl+D copies the selection (whole objects) 1 m along x and selects the copies; Del deletes a copy; undo removes it.
  Saved as "copy x y z tag n move .. turn .. scale ..". Harness wecopy (b48): saved / loaded back, tidy deletes.
- worldtools/bake.py (bake.bat): props found by place (2 cm) + axes' tag (NFSLight's WeTag); moves (matrix edited as
  WeApplyEdit), hides (removed: props.remove, offsets moved back), copies (props.add, new ids) written to the units
  (originals in orig/), baked lines out of NFSLight_world.txt. Dry run on the user's file: 1 of their old edits is a
  prop (TRK_UNIT157 prop 84, matched by its tag); the statics they edited are InstanceList entries (TRK_UNIT80 / 157
  / 161: header [16, n, n2, 3], 0x60 an entry, its matrix at +0x20): not baked (collision elsewhere). A copy line
  dry-run: prop 218 + (2, 0, 0) m, turned 90 -> added. props.py add / remove / move tested on TRK_UNIT11.

## World editing, Blender (2026-10-19)
- User installed DGIorio's add-ons (import 2.7.1, export 3.6) + the game library in Blender 3.6. "Game library not
  found": the add-on looks for <scripts>/addons/NeedForSpeedMostWanted2012 (NFSMWLibraryGet). Import works (headless
  test: TRK_UNIT157 6380 objects, 16 s) with Resource type InstanceList (the default is GraphicsSpec).
- The library's TRKs is empty: the exporter copies TRKs/<unit> and otherwise writes empty Prop / Light / Dynamic /
  Compound / Groundcover lists and navigation mesh (its TODO: props not exported). prepare_unit.py unpacks the game's
  unit there (bundle_packer_unpacker.unpack_bundle_mw, pure Python). Round trip (headless import + export, unchanged):
  every original resource kept (1603), +3 SamplerStates; InstanceList, 113 Models / Renderables, 25 Materials, 1 Texture
  rewritten. Installed in HAWAII for the user to look at (the props-test version kept as
  worldtools/TRK_UNIT157_props_test.BNDL; orig/ has the original). install_unit.py checks no resource is lost.


## 1.59 (2026-10-19): no 25 s stall at the switch-on (a shader cache); no trails on the player's car; no black reflections on car lights / glass
- User (1.57/1.58): the game stands ~15 s when the mod is switched on; black reflections still (a tail light, the rear
  window at times); trails on the car at speed; far shadows (wants the whole city's shadows at once).
- Log: "resources: creating" 20:23:27.0 -> "NFSLight.hlsl compiled" 20:23:52.7: the 28 entries of the 150 KB source
  compiled one after another at OPTIMIZATION_LEVEL3 on the render thread.
- g_compile = CachedCompile (d3dcompiler_47's D3DCompile behind it): the blob kept as scripts\NFSLight_cache\<FNV-64 of
  source, entry, target, defines, flags>.cso (read back via D3DCreateBlob, checked "DXBC"; written .tmp + MoveFileEx;
  emptied past 600 files). Every g_compile user (sky, headlight, puddles, ...) gets it. CompileShaders: the 28 on up to
  8 threads (ShCompileAll); at the game's first CreatePixelShader (LoadCompiler) a below-normal thread fills the cache
  (ShPrewarm), CompileShaders waits for it. Harness (taatest rebuilt): cold 7.8 s on threads, cached 16 ms.
- Trails: every history pass (reflections, AO, sun mask, bounce) found the last frame by the point's place in the
  world: on the moving car a door point lay on the same door plane a frame ago (0.5 m further back at 100 km/h), the
  distance / plane tests passed: the history slid along the body. rain.inc: the player's matrix (read back 2+ frames
  late) carried on to now at its last speed per frame, and where it was a frame ago (RP[3] after RN4 in RainCB, 896 B;
  RN4.w: RC[0] is the player's); HLSL OnPlayer / PlayerPrev / HistPoint: the point in the car's frame, put where the
  car was. PS_SunTemporal, PS_ABlur, PS_GIBlur reproject HistPoint(world); PS_SSRBlur its okS from it, no mirror-image
  or camera-space candidates on the player's car, and on its paint less history and a tighter clip with its speed
  (x (1 - 0.45 run), clip x (1 - 0.5 run), run = its motion / 0.25 m a frame). (The relief's OnCar box no longer lags.)
- Black: PS_SSR's 1.52 under-car darkening (a miss after passing behind something: x saturate(tHide / 5 - 0.2)) hit
  car lights / glass too (their rays pass behind the car's own nearer parts, then leave the screen): now only on
  floors (geometric normal y > 0.6 .. 0.85) and never inside RC's car boxes.
- Harnesses: taatest, aotest, citytest, shadowtest2, probetest pass.

## 1.60 (2026-10-19, HLSL only): wheels, a white outline round cars, a tail light's dots
- User (1.59): spinning wheels get brighter; a one-pixel white outline round cars in the reflections; the tail light's
  white / black dots still there.
- Wheels: 1.59's car motion put a spinning wheel's history on another spoke (AO / shadow / reflection history of the
  wrong part). HistPoint(world, uv): on the player's car, under 0.8 m above its place and not paint: no history.
- Outline: PS_SSRApply's 4 half-size texels: where none is this surface (best depth mismatch > 1..2 of its tolerance)
  the reflection fades (match); car paint's Fresnel from max(N.V, 0.12) (the silhouette's grazing normal took the
  full sky).
- Tail light: PS_SSR hits under 0.3 m (inside the lamp's own housing: its LEDs) fade to the sky; PS_SSRBlur holds a
  texel to 2 x its 8 neighbours' brightest (a LED caught by one jittered ray).
- Harnesses: taatest, aotest, shadowtest2 pass.

## 1.61 (2026-10-19, HLSL only): far buildings' shadows where the cascades meet
- User (1.60): the tail light's dots and the outline still there; shadows: a building's shadow comes in ragged where the
  near cascade gives way to the middle one (debug view: cascade colours).
- SunMaskAt asked the wider cascades for a far caster (1.53) only where its own cascade found no caster at all around:
  with a post / tree / the building's near part around, the far building (missing from that cascade: drawn from what
  the game draws for its shadows) was ignored; in the dithered band between cascades the points took either: ragged.
  SsFarCheck (k + 1 up, a caster over max(minM, 4 texels) away): now also for every lit result (v > 0.02, minM
  max(4, 2 x this caster's distance)), the darker taken. The 1.53 path: k + 1 up (was from 2), minM 2.
- Harnesses: shadowtest2, citytest pass; shadowtest3 / 4 as before.

## 1.62 (2026-10-20, HLSL only): tail lights, under cars, dawn reflections, low-sun cascades
- User (1.61, debug views): "only what they add" shows white streaks added in the tail lights (mod off: clean red);
  in the morning reflections white too early, no dark / reflection under the car; with a low sun the cascades view a
  mess of yellow / blue patches in the near one; far shadows a bit better.
- Tail lights: PS_SSRApply, on a car's box and not paint: the dry reflection x saturate(1 - normal variance x 25) (the
  reflector's bumps: each pixel's ray elsewhere: dots), F tinted by a saturated albedo (lamp glass).
- Under the car: 1.59 left out the under-car darkening inside RC's boxes: the road under the car lies in its box. Now
  on every floor again (geometric normal y; car lights / glass have low y).
- Dawn: the sky probe (our sky) scaled to the seen panorama: its mean near the horizon (level 9) / the probe's mean of 4
  horizon directions (level 6), 0.2 .. 1.2.
- Cascades: 1.61's far check on every lit point read a coarse cascade's own ground as a caster with a low sun (a texel
  of flat ground spans metres along the sun): SsFarCheck needs a caster past 2 x texel x (2 + 1.5 |plane gradient|),
  its taps compared on the receiver's plane less that.
- Harnesses: taatest, shadowtest2, probetest, citytest pass; panotest as before. The white outline: not found yet.

## 1.63 (2026-10-20): ShadowOnly (test): one of our sun maps alone
- User: wants a mode with one map only, everything at once over its whole reach, to find where the shadow trouble is.
- ShadowOnly (187, SHADOWS, 0 off, 1..4 = map 1 red .. 4 yellow): SD[1].z; SunMaskAt takes that map wherever it reaches
  (past it: lit), no dithered band, no next map for the search / penumbra, no far-caster check, no city map. Each map
  still holds what the game drew for its shadows (its cascade's casters): the view shows which map lacks a building.
- Harnesses: shadowtest2, taatest pass (shaders compile).

## Release 1.63 packaged (2026-10-24)
- Version labels 1.63 (cpp header, log line, menu title was still "1.24b"); rebuilt, installed. addprops.py: the
  HAWAII path from its own folder (no absolute path).
- TODO.md: one list (open now / waiting for a decision / world editing / the older polish list); the dawn reflections
  and under-car fix (1.62) confirmed by the user, taken out.
- _NFSLight/publish/: github/NFSLight (README EN + RU, LICENSE MIT, CHANGELOG from the headings, TODO, docs/DEVLOG =
  this log without the backup paths, src without backups, worldtools scripts only, .gitignore), release/NFSLight_1.63
  (+ zip, forward-slash paths: dinput8.dll = Ultimate ASI Loader + its note, scripts: asi, hlsl, ini, lamps, zones,
  presets, templates, carlights; README EN/RU), nexus/ (BBCode EN / RU, summary), DEMO_PLAN.md (RU: what to shoot).
  um publish check: PASS on both (against an empty folder: against the game folder our own installed files read as
  "game files").

## 1.64 (2026-10-24): renamed NFSLight -> NewLook
- User: rename NFSLight to NewLook everywhere. Sources (strings, comments, file names: NewLook.asi / NewLook.hlsl /
  NewLook.ini [NewLook] / NewLook_*.txt / NewLook_cache / NewLook.log), worldtools (bake.py reads
  scripts/NewLook_world.txt), docs, the repo, the release. The dev folder _NFSLight and its backups keep the old name.
- MigrateOldNames (DllMain, before the ini is read): scripts\NFSLight* -> NewLook* (files and folders; not .hlsl,
  .log, _cache; never over an existing NewLook one), the ini's [NFSLight] -> [NewLook]. An old NFSLight.asi beside it
  (both would hook the game): renamed NFSLight.asi.old, this start does nothing (logged), the next is NewLook's.
  Harness migtest: all pass. Export NewLook_MouseCaptured + the old NFSLight_MouseCaptured.
- DroneCam (version.dll, rebuilt): looks for NewLook.asi / NewLook_MouseCaptured, then the old names (its backups:
  _DroneCam/dronecam_before_newlook.cpp.bak, version_before_newlook.dll.bak).
- Installed when the game closed: NewLook.asi + .hlsl, version.dll; scripts\NFSLight.asi / .hlsl / _cache removed
  (the asi kept as _NFSLight/NFSLight_v163.asi.bak); the data files are renamed by the mod at its first start.

## 1.65 (2026-10-24): full code review: faster lamp shadows, batched rain / lamp replays, per-draw caches, fixes
- User: review all of the code (bugs, weak spots, speed without losing quality), look at modern techniques, apply what
  fits. Every file read; findings and their status in REVIEW_1.65.md. Backups: src/*_v164.*.bak, NewLook_v164.asi.bak,
  NFSLight_ini_before_165.bak.
- Measured first (the log of 1.64 at night: GPU-bound at ~50 fps, the mod 11.7-12.7 ms of GPU, of it lamps 4.7-5.2 ms).
  New harness ltest/lampperf: PS_Lamps / PS_Half / PS_SSR at 2560x1440 on this PC's GPU (a street, 34 lamps, the
  user's settings), GPU timestamps, outputs summed to compare versions.
- HLSL: the screen-space marches (lamp shadows, contact shadows, sky occlusion, reflections) were latency-bound: each
  depth read waited for the one before, each step re-solved Project's 3x3. Now RayProj (the solve set up once per
  ray: linear along it) and the reads issued together (unrolled; reflections in groups of 4; the first hit decides as
  before). PS_Lamps 6.3-6.9 -> 5.1-5.2 ms, bit for bit the same; PS_Half a little faster, the same; PS_SSR the same
  speed (1 pixel in 921600 differs by rounding). LampShade's zone loop to the zones there are (it ran 16 sincos a
  pixel). Headlight beams: the ray clipped to the spot's frustum first (all 20 samples in the beam: less noise).
  The bounce light's history clamped to this frame's samples of the surface (no lingering). PS_Grade: triangular
  dither of +-1 step before the 8-bit write (no banding in skies / haze).
- GPU: the rain map's replays (40 a frame, 900 a frame while it refills after a 96 m move) and the lamp faces' were
  drawn inside the game's shadow pass one by one, two depth-target switches each (~9 us each): now recorded and drawn
  with the sun replays after the pass (SsFlush targets 9 / 10); the constant-buffer copies kept at night for them.
  Harness rectest: the rain map and the lamp faces bit for bit as before.
- CPU: Immediate() by pointer; the draw's VS info and depth target asked once a game draw (DrawScope / DrawVs /
  DrawDsv) instead of 3-5 times; world matrix keys memoised by the matrix (WeMemoOf; 12 floorf + 64-bit multiplies
  per draw before), the shadow instance hash on 32-bit lanes; found lamps against the 4000-lamp map by a 4 m grid
  (~800k distances a frame before); the menu text redrawn only when it changed; SaveIni one section write (initest:
  188 values back); the building normal maps read back without waiting (a stall per new material); the prop memory
  scan backs off to 2 min when it finds nothing.
- Fixes: ResizeBuffers hooked (the overlay's back-buffer view made a resolution change / full-screen switch fail);
  MakeRT frees a half-made target; the reflection targets do not retry a failed size every frame; the world editor's
  per-frame stats divided by the real frame count (they were x2 at 50 fps).
- Harnesses after the change: raintest, wetest, wecopy, cbcopy, aotest, taatest, citytest, gradetest, shadowtest2,
  rectest, initest: all pass. Installed (the game closed): scripts\NewLook.asi + NewLook.hlsl.
- Not done (waiting for a decision, they change the look): GTAO's cosine-weighted sky occlusion and multi-bounce AO;
  a visibility-bitmask AO / bounce light as an option. Not measured in game yet: the CPU savings (the stats lines:
  "world editor", "sun shadows ... rain map + lamp face draws", "timing").

## 1.66 (2026-10-24): modern AO options to compare (PLAN_1.66.md; all off by default)
- User: make the GTAO / bitmask ideas options to compare. Backups: src/*_v165.*.bak, NewLook_v165.asi.bak.
- AMBIENT & OCCLUSION group, new: SkyOcclusionCosine (188: SkyVis 1 - h^2, cosine-weighted as GTAO), AOMultiBounce
  (189: PS_Sun's ambient AO per albedo channel, Jimenez et al. 2016 fit), AOBitmask (190: ScreenAO as a visibility
  bitmask, Therrien et al. 2023: 2 slices through the normal x 2 sides x 3 steps, 32 cosine-weighted sectors, each
  sample covering its front to its back (thickness 0.3-0.5 m): light passes behind thin posts and rails). LightCB P25.
- lampperf mode 1: options off = 1.65's output bit for bit; on: PS_Half 0.59 -> 0.63 ms at 2560x1440. Installed.
- To compare in game: the bitmask AO is lighter than the old one at the same AOStrength (no 1.6x boost: it is the
  cosine-weighted share itself); raise AOStrength to taste.

## 1.66b (2026-10-24, HLSL only): reflected sky where it was never seen matches the sky on screen
- User (debug sky map screenshots): the probe (bottom) a blue day sky under an orange dusk, lit under a night sky,
  black at night, against the seen panorama (top). The probe is the sky's own draw, before our dusk / night darkening
  and haze; PanoSky scaled it by brightness only, clamped 0.2 .. 1.2. Now per colour channel, 0.02 .. 1.5, and a black
  probe gives the seen sky's mean. Backup src/NewLook_v166.hlsl.bak. Installed (Shift+P reloads it in game).

## 1.66c (2026-10-24): reflected-sky debug sliders (the user tunes; 1.66b alone did not help: the seen panorama was
## nearly black / unseen at dawn and the puddles showed a white sky)
- REFLECTIONS: ReflSkyBright (191, x), ReflSkySource (192: 0 auto, 1 the seen sky only, 2 the probe only matched, 3 the
  probe as drawn), ReflSkyMatch (193: how much the probe takes the seen sky's colour), ReflSkyLevel (194: the seen
  panorama stored by the sky's level now and read times it, or as seen: suspected of the white at dawn when the
  level rises). LightCB P26. Backups *_v166.*.bak, NewLook_v166.asi.bak. Installed (asi + hlsl together).

## 1.67b (2026-10-24, HLSL): reflected sky at dawn / dusk
- The probe was matched to the seen sky only with 5 % of the panorama seen; at dawn / dusk less is: the probe went in
  as drawn (bright orange clouds over a dark sky; the wet ground glowed). Now from 0.5 % (the seen mean is divided by
  its coverage anyway), and the match never brightens (ratio up to 1, was 1.5). Backup src/NewLook_v166c.hlsl.bak.

## 1.68 (2026-10-24): our anti-aliasing (FXAA 3.11)
- User: a light anti-aliasing of our own (the game's renders twice the pixels: 2560x2880 for 2560x1440).
- LOOK (COLOUR): AntiAliasing (195, off by default), AASoftness (196, sub-pixel blend 0..1, 0.5): FXAA 3.11 quality
  (8 search steps) on the game's finished picture in PS_Grade, before CAS sharpening and the grading (needs LOOK on);
  GradeCB Gr5.w = 1 + softness. Compiled; cost not measured in game (FXAA: ~0.2-0.4 ms at 1440p is typical).

## 1.69 (2026-10-24, HLSL): cars shaded with care; dark dots in reflections
- User (screenshots: blotches in steps on the white 911, a mirror's shadow in texels, blue patches; black dots in
  reflections). On car bodies (OnCar): our sun shadow from 5 mask taps 2 px apart (same cascade); screen-space AO and
  contact shadows a third as strong (half-res blotches on curved panels); the blue shadow tint 40% as strong.
  SSRBlur: a lone dark texel raised to half its neighbours' darkest (as the bright cap of 1.60).

## 1.70 (2026-10-24): cars in reflections, dark dots by a median, car paint layers
- User: black dots in strong reflections again (a new approach asked); a tyre's top shining; the car missing from the
  puddles seen from above; better paint (clear coat, metallic, soft highlights).
- Reflections: nothing in a car's box is wet road (SsrRay and SSRApply: wet / puddle x (1 - OnCar)): the tyre's top
  under its arch no longer reflects the sky like a puddle. RayCars: the cars as boxes (1.9 x 4.6 x 1.2 m) for a floor's
  ray that leaves the screen / meets the sky: through a car's box within 25 m it sees its dark body (sky x 0.08).
  SSRBlur: the 1.69 dark floor replaced by a median test: a texel under half / over twice (+0.05) its 3x3's median of
  row medians takes that median (dark and bright dots alike, edges kept).
- Paint (modern lighting, cars' boxes with a bright specular): the colour with a softer highlight (PaintSoft 198,
  0.4), a clear coat over it (PaintClearCoat 197, 0.6: GGX F0 4 %, roughness 0.045), metallic flakes on the player's
  car (PaintFlakes 199, 0.4: 3 mm cells on its body, tilted mirrors). MATERIALS group. LightCB P27.

## 1.70b (2026-10-24, HLSL): paint found by a paint-like specular; a bigger car box in reflections
- User: the paint layers showed only on rims and tail lights; the car still missing from the puddles. Paint: specular
  luminance 0.02 .. 0.3 (the body's; chrome above, rubber below; it was over 0.1: rims, lamps). RayCars box x +-1.1,
  y -0.7 .. 1.4 (the car's place may be its body's middle), z +-2.5; a hit found farther than a car's box on the
  way is darkened too (a bright far texel seen past the car's underside). Backup src/NewLook_v170.hlsl.bak. Installed.

## 1.71 (2026-10-24): reflections' 1-pixel outlines; the paint layers taken out
- User: the paint layers did not show on the body: removed (HLSL block and the menu entries; params 197-199 kept,
  unused). The outline round thin things (poles, window frames) in reflections: SSRApply took the 4 nearest half-size
  texels by place, weighted 1/(diff): on a thin thing none was its own, the background's reflection came in. Now a 4x4
  window, the ring weak by place, every texel by exp2(-3 x distance misfit): its own texel wins where there is one.

## 1.72 (2026-10-24): the player's car in puddles as a plane; puddle rims; a denser storm; TODO refreshed
- User: the box made a dark cube in the puddle: RayCars is now the player's car only (RN4.w), a flat 1.8 x 4.4 m
  underside 0.35 m over the floor the ray starts from. Traffic: nothing (it looked fine and the boxes stood out).
- Puddle rims: Wetness and GlossFix get a band of soaked asphalt round the small puddles (the noise just under the
  puddle threshold): wet, dark, glossy, not a mirror.
- Storm preset: cover 0.85 -> 0.95, cloud shadows 0.95 -> 1.0 (re-pick it to apply).
- Black dots in strong reflections remain (TODO). TODO.md rewritten for 1.72 with the user's answers and the feature
  list of 2026-10-15 (weather next). Backups src/NewLook_v171.hlsl.bak, src/sky_v171.inc.bak. Installed.

## 1.73 (2026-10-24): no sky glow under the player's car; rain drops and runs on it
- User (screenshot: a pale blue glow on the wet road under the car). Not our ray only: the game's own lighting lit the
  wet gloss there with its sky, and our modern-lighting sky term too. UnderPlayer(world): the player's footprint + 0.3 m,
  soft edges, floor height only: GlossFix's wetness x (1 - 0.85 k), SsrRay's sky x (1 - 0.9 k), PS_Sun's envS
  x (1 - 0.9 k) on floors.
- CarRainDrops (200, 0.7, REFLECTIONS; P27.w): on the player's car, with the wet-ground amount, out in the open: round
  beads on its tops (1.6 cm cells on its body), runs on its sides (0.9 x 7 cm cells sliding down with the frame count);
  each a small dome: its own sun glint (GGX, rough 0.03), the paint under it 15 % darker.

## 1.73b (2026-10-24, HLSL): car rain drops that look like water
- User (a reference shot: dense beads, each with a bright sky rim): ours were only dark spots (the glint came from the
  sun alone). Now: beads of two sizes (1.0 / 1.7 cm cells, random size and place) on every side of the body, runs on
  the sides; each a dome mirroring the sky (the place's ambient over its albedo, brighter upwards) by Fresnel: a
  bright rim, a sun pin-point, the paint darker through its middle. Backup src/NewLook_v173.hlsl.bak. Installed.

## 1.74 (2026-10-24): rain drops on the player's car simulated (carrain.inc)
- User: 1.73b better but far from the goal: the runs a fence sliding and jumping back, jerky (the frame count), drops
  should behave physically and run against the motion when driving (as NFS Heat / Forza Horizon).
- carrain.inc: 8192 drops in a 128 x 64 RGBA32F ping-pong state (place on one of five car-local unfoldings: top x z,
  sides z y, front / back x y; radius; velocity; last place). Once a frame at Present (real dt): rain spawns them
  (0.4 .. 1.6 mm) and grows them (tops most); pushed by gravity in the car's frame (its tilt), inertia (- its
  acceleration, from the matrix read-backs, smoothed) and the air (k |w| w / r, w = - its velocity); static friction
  9.81 (1.7 mm / r)^2 (big drops run, beads hold), sliding friction, viscous damping; water lost along the way; die
  small, off the body, or by chance (1/240 s). Drawn into an atlas of the unfoldings (2000 x 2250, 4 mm, R16_UINT index,
  the nearest by SV_Depth) and their paths into a drying trail map (R8, tau 10 s). PS_Sun (t73 .. t76): the nearest
  drop of the 2 x 2 texels round a pixel, its exact dome / runlet (thinner behind); fine static beads between (the
  procedural cells), wiped by the trails, blown off at speed (P28: per side, from the speed over 8 m/s); Fresnel sky
  rim, sun pin-point, darker middle; trails make the paint wetter. No procedural runs any more (the fence).
- Harness crtest (no game): standing 10 s: 6134 drops, side runs; 25 m/s: top drops blown back (mean -1.45 m/s), top /
  sides cleared in 3 s; standing again: back to ~5900. All 28 NewLook.hlsl shaders compile.

## 1.75 (2026-10-24): car rain drops: water caps that mirror the sky, teardrops with life cycles, denser runs
- User: the drops did not look real, stuck on vertical sides, little motion or volume. How games do it (Lagarde's
  "Water drop" series, PBR practice): a drop is a smooth water cap with its own normal; every reflection / highlight by
  that normal (its top mirrors the bright sky, its bottom the dark ground: the volume), Fresnel rim, the paint darker
  through it, a caustic on its far side from the light; a dense procedural layer with life cycles plus a flowing layer.
- Shading: the sky by PanoSky (the reflections' matched sky, clouds) along the drop normal, the ground dark below; the
  sun as water's GGX highlight (roughness 0.04); a caustic; the paint darker towards the rim. Beads: three sizes (0.7 /
  1.1 / 1.9 cm cells), teardrops on vertical surfaces (round below, drawn out above), each with its own 40 .. 90 s life
  (lands, grows ~10 s, stays, goes; real time: LightCB P29.x).
- Simulation: 16384 drops, spawned on the body's own extent (the car's place is its floor: y 0 .. 1.45, z +-2.4, x +-1)
  by area; runs from 1.4 mm on vertical sides; runlets up to 2.5 cm. crtest: 12148 on the body standing, ~25-50 running.

## 1.76 (2026-10-24): car rain drops readable from afar, a debug view; the under-car area rounded and soft
- User: drops invisible from a distance (want shadows or so), a debug view, the dark rectangle under the car in the
  puddles with rounded corners and soft edges.
- Beads: each casts a shadow on the paint (a dark crescent just outside its rim away from the light, a thin dark line
  where it meets the paint); the paint under drops darker (0.2 .. 0.65 to the rim). Far away (a pixel over ~4 mm of
  paint, foreshortening counted) the single beads give way to their average: the paint 8 % darker, the sky's sheen of
  their rims.
- View 37 (U list, surfaces): "car rain": red simulated drops held, green running, blue fine beads, yellow wet trails.
- UnderPlayer and RayCars: a rounded rectangle (corners 0.5 / 0.55 m, half 0.9 x 2.2 m) with soft edges (RayCars
  returns its cover w); the puddle's darkening lerps by it.

## 1.77 (2026-10-24): the player's car followed by place (it was lost now and then); drops on the body only
- User: now and then the car lost its drops, its shadows and the rest (and showed dark seams: the car's own treatment
  off); drops showed off the body. Cause: the player's matrix was the frame's FIRST car draw with bones (not a wheel);
  a traffic car near the camera drawn first was taken for it. Now up to 32 such draws a frame are copied (2 KB staging
  per frame) and RainBind picks the player's: the nearest to where it was (within 8 m), or, lost for 60 frames, the
  nearest to the camera. A log line every 900 frames (candidates a frame, the pick's distance, rejects).
- Drops only inside the body's extent (|x| < 1.05, |z| < 2.45, 0.05 < y < 1.5 m); OnPlayer's box is wider.

## 1.78 (2026-10-24): the player's car by its own part's mesh, its matrix of the same frame on the GPU
- User: 1.77 worse: the car hardly found; when found, the drops slid as if fixed to the road. Causes: (1) the car's
  parts (doors, bumpers) have their own matrices (other origins): 1.77's "nearest to where it was" jumped between parts;
  (2) the pose was the read-back's, 2-4 frames old, carried on at its speed: drops slid at speed.
- Each car draw (bones, not a wheel) gets a mesh key (index / vertex buffers, offsets, range). RainBind picks the
  player's: its part (the same key) near where the car should be (its last place carried on: within 2.5 m), else the
  nearest there; lost a second: its key anywhere, else the frame's first car draw (as before 1.77); the key kept.
  Every frame the draw with that key has its matrix copied on the GPU (DEFAULT buffer, t77; LightCB P29.y = there): the
  drops, UnderPlayer and RayCars take that pose (PlayerPose), so they ride with the car exactly. The drops' gate is the
  body's extent by that pose (InPlayerBody). The log line now says whether the GPU matrix was there.

## 1.79 (2026-10-24, HLSL): rain beads as lenses in the sun (DriveClub-like)
- User: the drops ride with the car now (1.78 works); asked for DriveClub-like drops: the shadow not right.
- A bead in the sun: its shadow is its own footprint moved away from the sun by its height x tan of the sun's angle to
  the surface (longer when low; up to 2.5 radii), taking the sun's light (0.7) there; inside it the light the bead
  focuses: a caustic spot (1.4 x the sun); a thin dark line where its rim meets the paint (also in the shade).
- The bead itself: its mirror at the true Fresnel (a bright arc only where its rim faces the sky; the rims had gone
  bright all round), the sun's glint; the paint through it a touch darker, its rim dark (0.1 .. 0.7), the sun thinned
  at its rim.

## 1.80 (2026-10-24): the car's rain drops by their physics: the car's shape, real merging, running, rain by flux
- User (1.79): the shadow better, but the drops flat, on the sides too, not merging or running as in rain, too many;
  asked for the most real behaviour and physics.
- The car's shape: while a bake is on (every 45 frames), the player's car's draws in the main view (bones, not a
  wheel; parts within 3.5 m of its own part) are recorded (SsRecord, targets 11 .. 15) and drawn again by SsFlush into
  a shape map (D32 800 x 900, the atlas' layout at 1 cm) from above, the right, the left, the front and the back
  (orthographic, by the player's part's matrix of that frame from our copy of its constants); taken (double-buffered)
  when >= 4 draws went in. CarRainTick flushes at Present. The sim reads depth there: the surface's normal (+-2 cm),
  whether the body is there; drops run down slopes, go over an edge onto the face they now face (dot with its normal
  0.08 above the old face's, and the surface there within 3 cm), drip off where the body ends.
- Merging (1.80's first try lost 85% of the drops: each decided alone): a grid of 16 mm cells, 4 layers (each the
  smallest index above the layer before: depth peeling with points); a "target" pass writes into which drop each one
  flows (the biggest bigger one it touches or swept through; only drops stored in the grid), then the sim: a drop
  dies only if its target flows on nowhere, and that target gathers exactly those (water, momentum, centre).
- Physics: hold ~ 9.81 (1.4 mm / r)^2 x the paint's own unevenness (value noise 0.5 .. 1.5: they meander, pulled to
  where it holds less) x (1 - 0.5 wet track: pulled onto it); sliding: kinetic 0.55, the rim's drag 60 (1.5 mm / r)^2
  /s integrated exactly (steady 2 cm/s .. 1 m/s); air drag 6e-5 |v| v / r along the surface (0.3 in the wake, up over
  a face it hits); gains water sweeping an unrun path, leaves some on its track; resting in the rain grows in chunks
  by the rain landing there (up to 2.8 mm); dries with no rain (the sim runs 20 min after); integer hash RNG (the sin
  hash biased spawns). No random deaths.
- Rain lands by its flux: the rain past the car (7 m/s down minus the car's velocity) through each face's normal per
  unit of its unfolding, splashes / spray low on the sides (0.3 + 0.05 x speed m/s); rejection sampling per face;
  none where a 48 mm square already holds 2 x CarRainDrops drops (the rain joins them instead).
- Shading (PS_Sun): a cap of contact angle ~80 deg; the overcast sky's soft highlight on its upper side; a drop smaller
  than the pixel spread over the pixels round it, fainter, as its average (sky ~10%, the sun's glint as a mirror
  ball's: a quarter of its Fresnel; no more fading to nothing past 3-9 mm pixels); drops stay after the rain / under a
  roof. View 37 also checks the shape map: green where it meets the surface (3 cm), red not, purple none (P29.z, t78).
- crtest (analytic car shape: the copy into a depth target does not take, read from a plain texture): first runners
  ~14 s into heavy rain, ~130 running on the top and ~110 on the sides at 30 s (fastest 1.2 m/s), ~5400 drops; 25 m/s
  for 5 s: ~1400 moving, blown back, the front takes rain; no rain 20 s: 1% of the water dried. A tick 0.28 ms.
- MSVC: the HLSL raw string over 16 KB (C2026): split into three.
- Not verified in the game yet: the bake (the log line "the car's shape baked"; view 37's green / red), that the
  main view's car shaders take our view matrix as the shadow ones do.
  NewLook_v178.asi.bak, NewLook_v179_installed.hlsl.bak. Installed.

## 1.81 (2026-10-24): the player's car kept; drops on the glass, not in the cabin; the drops' controls
- User (1.80): the drops work very well now (view 37: the baked shape green on the body); the wet tracks last too long;
  the car often "lost" (standing too: found, then not); no drops on the glass, some in the cabin seen through it; asked
  for controls (how much, how readily they run, more).
- The car lost: the log showed 32.0 car draws a frame (the staging's cap: the player's part could be left out) and the
  pick took the nearest part when its own was not there (a door, a bumper: own origins: the drops' box, the shape, all
  off); and CarRainTick cleared every drop after 30 frames without a read-back. Now 64 candidates (with their index
  counts); its part kept while it is drawn (20 frames), the same part trusted up to 6 m off; a new part only then: the
  biggest mesh within 2.5 m (the body). The drops pause through a loss (shown by the pose of now), cleared only after 5 s
  lost, a jump (>= 120 m/s: a reset, a teleport), or the rain long gone. The log: the part's changes, frames without
  its GPU matrix; the drops' clears and paused frames.
- Glass / cabin: the glass is not in the G-buffer (the cabin is), but it is in the baked shape. PS_Sun: drops only
  where the pixel is the body's outer surface (the shape's face meets it within 4 cm); the cabin (under the shape's
  surface by > 4 cm): the view ray bisected (8 steps) between the cabin point (inside the hull from the five views) and
  the car's box: the drops of the face crossed there, with that face's normal from the map (+-2 cm) and the pixel size
  at that distance; no shadows / tracks on the glass; out of the shape (wheels): none. View 37: green on the body, blue
  on the glass, red none.
- Controls (RAIN ON THE CAR group, 200 .. 207): CarRainDrops (on, how thick), CarRainLanding (x rain landing and
  the density cap), CarRainSlide (the paint's hold / x), CarRainSpeed (the running drag / x), CarRainTrail (the track's
  life, 3 s; was 10), CarRainSize (spawn size, growth cap, chunks x), CarRainWind (the air's drag x), CarRainDry (x).
- crtest as 1.80 (defaults); a tick 0.25 ms. All shaders compile (lampperf).

## 1.81b (2026-10-24): the player's car read back through a 16-copy ring; the drops drawn over its glass
- User (1.81): the car still lost now and then (the drops froze: 1.81's pause; the car's look glitched: dark seams,
  banded paint: the player car's own treatment off); the drops on the glass there but not seen.
- The log: "paused 400 .. 1300 frames (the car not seen)" every 30 s, and no "player car:" line in those stretches:
  the matrix read-back failed for hundreds of frames. It was a ring of 4 staging copies read without waiting from 2
  frames on: with the GPU 3-4 frames behind (a GPU-bound 60 FPS), each copy was written over before it was ready:
  never read, as the scene's load went. Now 16 copies.
- The glass: the game draws it after its lighting, over PS_Sun's drops. Each of its glass draws (a car draw with bones
  in the main view, blended, within 3.5 m of the player's part of this frame: our copy of its constants) is drawn once
  more with PS_CarGlass (the 29th shader; kShN), blended dest x (1 - a) + c (colour only): the world place from the
  glass's own depth and this frame's view ray record (t79), the glass's normal from its triangle, PS_Sun's atlas lookup
  and the cap's shading (sky mirror, the sky's highlight, the sun's glint, darker through its rim; the average when
  smaller than the pixel). Our b5 / b13, t67 / 68 (the sky), t73 .. t79, s11 .. 13 bound for it, the game's put back.
  The log line "car rain: ..." now also says how many glass draws were drawn again.
- All 29 shaders compile; crtest as before. Backups NewLook_v181a.asi.bak, NewLook_v181a_installed.hlsl.bak. Installed.

## 1.81c (2026-10-24): drops flickering at seams; the read-back without mid-frame flushes; CPU / long frames logged
- User (1.81b): the car is no longer lost. Drops flicker in places (very often), at edges / seams (a window's sill, a
  door's gap); big drops in FPS when turning the camera with the mouse.
- Flicker: drops landing on an edge, a seam or a panel's gap went at once (off the body, over to another face) and
  landed there again and again. Now no spawns where the shape jumps within 1 cm (> 1.2 cm, or the body ends), and a
  drop's age rides in S.w (its plane + age / 10, up to 4 s): it fades in over 0.25 s (PS_Sun, PS_CarGlass; its shadow,
  focused spot and rim line too), so one living a frame or two is not seen.
- The FPS drops: the log's 10 s timing lines in the slow stretch had every pass (lamps, half-res, snap, reflections,
  air) 1.5-2x slower at once (the GPU shared / clocked down: other windows over the game?), and one with 39 ms frames
  on 16 ms of GPU (a CPU stall). Ours that could stall: 1.81b mapped every read-back copy 2+ frames old without waiting
  (2-3 failed Maps a frame, each making the driver flush mid-frame). Now an event query after each frame's copies
  (End in RainBind), asked without a flush; only the newest done copy mapped, older ones dropped.
- The log ("car rain: ...", every 1800 frames) now has the CPU most in a frame of the glass passes, the tick and the
  read-back, and the frames over 40 ms (the longest): to tell whether a drop in FPS is ours.
- Note: the Python edits (newline='') turned the edited sources' CRLF into LF (no other change).

## 1.81d (2026-10-24): the hitch finder; the drops' shaders compiled on a worker
- User (1.81c): no flicker now; the drops in FPS when turning the camera happen with our effects off too; asked to
  find what it is, or make a tool for it.
- The log of 1.81c: with our effects off (GPU 7-8 ms a frame) 77 frames over 40 ms in 30 s, the longest 321 ms: the
  CPU side (the GPU idle). Once, "the tick 663 ms": our drops' 9 shaders compiled on the render thread when the rain
  first came; now on a worker (CarRainCompile; no drops for that half second).
- hitch.inc: per frame (Present to Present) the time inside the game's draws (the driver), ours round them, the PS
  binds (with our air pass), the making of textures (the driver / ours), views, shaders (the driver / ours), Map /
  Unmap / UpdateSubresource (the driver / ours), Present (the driver / ours before it); the rest = the game's own and
  calls not hooked. A frame over 50 ms (and 2.5x the average) logged as "hitch: ..." (2 a second at most); every 1800
  frames "hitches (the last N frames): ...". TSC stamps (__rdtsc) measured against QPC; ~4 stamps a draw.
- Not verified in the game yet. Backups src/*_v181c.*.bak, NewLook_v181c.asi.bak. Installed.

## 1.82 (2026-10-24): the weather's state (stage 1 of the weather)
- weather.inc: rain now (0..1) and cloudiness (0..1), by hand (WeatherRain, WeatherClouds; rain closes the clouds in
  to >= 0.84) or by itself (WeatherAuto: phases clear, fair, cloudy, overcast, drizzle, rain, heavy rain, WeatherPhase
  minutes each x 0.6..1.4; the next one a neighbour (sometimes two away) taken Metropolis-wise by each phase's share
  0.15 / 0.2 / 0.2 / 0.16 / 0.12 / 0.1 / 0.05, off the ends it stays). Clouds move with tau 40 s; rain with tau 20 s
  and only under clouds over 0.7..0.84 (it comes as they close in, stops before they open).
- It drives (every frame, the menu showing it): WetGround = the ground's wetness (soaks exponentially, 3 x faster per
  WeatherSoak minutes, faster in hard rain; dries linearly over WeatherDry minutes); the puddles (Puddles up to 0.85,
  PuddleWater, PuddleBigWater) by a level filling over WeatherPuddles minutes of rain, draining over 1.5 x WeatherDry;
  the haze x (1 + 1.2 rain) + 3 x WeatherFog; the sky's cover / type / cirrus / rain bellies / cloud shadows between
  sky.inc's presets (clear 0, fair 0.3, cloudy 0.55, overcast 0.78, storm 1). The car's drops land only while it rains,
  by how hard (carrain.inc: g_wxRain; with the weather off, as before by WetGround). The hand-set values of what it
  drives are kept when it is turned on and put back when off.
- Menu: WEATHER group (208 .. 216; Weather / WeatherAuto ON / OFF); a "weather: ..." line under the load figures, and
  the hitch finder's line.
- wxtest (sped-up time): rain 0.6 by hand: wet 0.88 at 2 min, puddles 0.55 at 4 min; no rain: dry at ~9 min, puddles
  gone at ~11; by itself 40 h: clear 13 / fair 17 / cloudy 18 / overcast 13 / drizzle 13 / rain 14 / heavy 12 % (before
  the shares' last trim), raining ~35-39 % of the time; off: every value back as set by hand.

## 1.82b / 1.83 (2026-10-24): the hitch finder's findings; rain falling, splashes, ripples, the wind
- The hitch finder's log (1.82, a session of ~10 min): (1) every 30 s exactly a ~90 ms frame: "ours round the draws
  70 ms, Map: the driver 66-71 ms (the longest one 65-70)": SkyAfterDraw's sky-constants log line read its copy back
  waiting for the GPU (3-4 frames behind): now read without waiting at a later sky draw (sky.inc). (2) Frames of
  50-150 ms when turning the camera: 40-140 ms of them "the rest" (the game itself, outside every D3D call we hook;
  our parts a few ms; the driver's Present 10-25 ms: the GPU behind): the game's own, as with our effects off (1.81c).
  (3) Once 526 ms in the PS binds (our air pass, its first frame: made once). Now also timed: GetData (the game asking
  its queries: a wait on the GPU would show there), Flush, CopyResource / CopySubresourceRegion.
- Rain falling (rainfall.inc, NewLook.hlsl VS_Rain / PS_Rain / VS_Splash / PS_Splash; kShN 33), drawn in the air pass:
  2 x 24000 streak slots (near 14 x 10 x 14 m, far 48 x 24 x 48 m lattices fixed in the world, wrapped round the
  camera; as many fall as the weather's rain x Rain), each falling 5.5 .. 9 m/s and drifting with the wind; a streak =
  its path over 1/60 s x RainLength as the camera sees it (the camera's own motion halved: the full one was a star
  field at 25 m/s; up to 1.2 m), 2 px wide at least (fainter: its light spread), sheltered ones left out (the rain
  map, one sample), hidden behind the scene (its depth, soft over 0.4 m); lit by the sky above and the light round it
  (the scene's mips, t80: lamps and headlights make it glint). Splashes: 6000 slots, each a burst of 6 droplets on arcs
  + a spreading ring for 0.14 s every 0.35 .. 0.75 s, at a new place each time in a 25 m disk round the camera (more
  near), on the rain map's top surface. Blended dest x (1 - a) + c. The vertex stage gets b5, b13, t51, t79 (saved and
  put back, with the VS / IA the air pass replays after).
- Ripples: RainRipple (cells of 14 cm, a drop each per 0.6 .. 1.2 s, fewer in lighter rain; a ridge running out at
  25 cm/s, fading), its slope added to the reflections' normal on standing water in the open (PS_SSR and its apply).
- The wind (weather.inc): Wind m/s (+ WindStorm x the weather's rain) towards WindDir, gusts wander its strength and
  direction; the rain's drift, the car's drops (the air past the car and the rain's flux: carrain.inc). The camera's
  velocity from its record (P32). LightCB P30 .. P33. Menu: RAIN & WIND (217 .. 225).
- raintest (1280x720, a street): streaks 0.04-0.05 ms, splashes 0.01 ms of GPU; images checked (rain at 1 / 0.4,
  camera 0 / 15 / 25 m/s, wind 3 / 8 m/s): slanted streaks, droplet splashes; 1 px streaks came out dotted: 2 px.
- Not yet: the wind in the trees' leaves (next: find the trees' draws, a vertex-displacement stage after their VS).

## 1.84 (2026-10-24): the player's car from its draws' constants; the dark patch's switch; splashes on the ground; rain speed; rain on the lens
- User (1.83): the car still lost now and then, rarely; then the rectangle round it shows (the dark patch under it in
  the puddles' reflections), sharp body facets, wet-road / rain shading on some parts, shadows and AO broken (its own
  treatment off: its pose off); asked for a switch for the patch in reflections. Splashes seen in the air at some
  angles, none on the ground. Asked for the drops' fall speed and rain on the screen, physical, moving with the camera.
- The log: "paused 300 .. 900 frames (the car not seen)"; its part changed up to 7 times a half minute, 1662 of 1800
  frames without its part drawn (its key mesh comes and goes: LODs); the read-back's prediction drifted while lost.
  Now the player's car is found in the same frame from its draws' constants (our CPU copies, WeCbNow): RainPlayerAfterDraw
  keeps each candidate draw's world matrix (up to 64), RainFrame (once a frame, before the sun pass's constants and
  wherever the wetness binds first) groups them by matrix (a car's parts on its root share one), takes near where it
  was (carried on at its speed; 3 m + 0.5 m a frame lost) the group with the most draws (then the most drawn, then the
  nearest); lost a second: the group with the most draws nearest the camera. Its root = g_playerMat (this frame's: no
  latency), uploaded to t77 (UpdateSubresource), g_playerKey = its most drawn member (the bake's capture). The old
  read-back stays as the fallback. The log line: "found from our constants' copies N times (its group: M draws)".
- UnderCarDark (227, REFLECTIONS): the sky hidden under the player's car (UnderPlayer) on / off.
- Splashes: only where the rain map's top is no higher than 2 m over the eye, and on the surface seen there (the
  scene's depth at the splash, from the vertex stage: t17 bound to it; within 0.3 m + 3 %).
- RainSpeed (226): the streaks' fall x (P32.w); the lens's rain too.
- Rain on the lens (rainfall.inc LensTick / LensDraw, NewLook.hlsl VS_Lens / PS_Lens, b10 LensCB; kShN 35): up to 400
  drops in screen heights, simulated on the CPU every frame: landing by the rain's flux into the view (the rain's
  fall + wind less the camera's velocity, into its forward) + 0.6 (eddies), 6 .. 23 px at 1440 (LensDropSize); gravity
  along the screen (the camera's tilt), the camera's acceleration (they lag), the air past a moving camera outwards
  from the centre ~ v^2 / r; held by their rim ~ 1 / r^2; viscous drag; a running one loses a little and draws a
  thinning trail; touching ones merge; dry with no rain. Each a small lens: the last frame's scene bent through it
  (inverted, smaller, blurred), its rim dark, a sky highlight. LensDrops (228), LensDropSize (229).
- raintest: splashes still on the ground with the depth test; the lens: standing 30 s ~50 drops (held), 20 m/s for 3 s
  ~118 (13 running, blown out); 1 px dots at first (sizes x3). "small" is a macro in the Windows headers (renamed).
- Built while the game ran (its timings then meaningless): installed by a wait-and-copy when it closes (pending184/).

## 1.85 (2026-10-24): splashes found on the ground; the lens drops lighter, growing, running, fewer in the middle
- User (1.84): the car not lost any more (driven with the debug view: fine). No splashes on the ground. The lens drops
  just sit, one now and then runs upwards; wanted fewer in the middle of the view.
- Splashes: the rain map's top stands ~0.3-0.5 m over the ground (1.83's splashes hung in the air; 1.84's check of
  the depth dropped them all). Now down the column from 0.3 m over the top to 0.75 m under it (8 steps) the view ray's
  crossing from passing over the surface to under it, the height interpolated, then checked against the depth there
  (an edge in front: none). raintest with the map's top 0.4 m high: splashes on the ground again. A little bigger.
- Lens: the rim dark only at the very edge (1.84 darkened from half the radius: grey discs), the light gathered low
  inside; the drops grow in the rain (by the flux into the lens), hold radius 0.009 (from 0.016): they run; a running
  one wanders a little; the air past a moving camera pushes them out to the sides and down (1.84 outwards every way:
  up above the middle); spawns in the middle 15 % as many (rising to all from 0.25 .. 0.75 of the way out).

## 1.86 (2026-10-24): the camera record's direction (rain in front, splashes, the lens); a lens switch; the wind's research tool
- User (1.85): no splashes; the lens drops all crawl up, an odd shape; asked for a switch for them, a small fix, and to
  focus on the tools the wind in the leaves needs.
- Cause of all three: the game's camera record holds its view rays pointing back (rel = t1 / (depth - t1.w), that
  negative; worldedit.inc builds it so, the flare reads forward as -(A + B/2 + C/2), up as +C). RfClip took A + B/2 +
  C/2 as forward: everything in front of the eye counted as behind (left out), what was behind was drawn mirrored
  through the eye: 1.83's "splashes in the sky", 1.85's white dots over the sky, the rain in front never drawn; the
  lens's gravity "down" was up. The test harness ran the forward convention, so it all looked right there. Now forward
  = sign x (A + B/2 + C/2), the sign from the record's own w (t1.w > 0.5: the game's, back; the harness's t1.w = -1);
  the lens on the CPU the same (a w of 0, from the world editor's record: the game's). raintest now runs the game's
  convention too (GAMECONV): streaks to the vanishing point when driving, splashes on the ground, lens drops falling.
- Lens: LensDropsOn (230, ON / OFF). A running drop drawn as its round head and a thin trail thinning behind it (1.84's
  tapered capsule made two "ears").
- The wind's research (Shift+X, the texture picker): it now also logs "wind pick N: ..." for the draw at the screen
  centre (draw kind, counts / instances, its PS and cut-out or not, its VS: car flags, world / view constants' slots,
  every output: semantic, register, mask, type), its VS disassembly into NewLook_sky.txt, and builds a pass-through
  geometry shader for exactly that VS's outputs (GsSourceFor: elements in register order, the compiler packing them as
  declared), compiles it (gs_4_0) and compares its input / output signatures with the VS's ("the wind can go in there"
  or what differs); and "wind census N: ..." the frame's G-buffer cut-out draws grouped by (VS, PS) with counts.
  gstest (offline): plain, packed (TEXCOORD0.xy + TEXCOORD1.zw in one register, TEXCOORD2.xyz + TEXCOORD3.w) and
  position-last signatures: all compile and match.

## 1.86b (2026-10-24): the wind in the leaves, preparation step 1: the leaves' draws known
- Shift+X x3 (user): the leaves = a cut-out PS "DiffuseTextureSampler | diffuseTintCol" with a VS of 3 outputs
  (SV_Position, TEXCOORD0.xyz, TEXCOORD1.xyz), world in cb1 at 0, 137-193 DrawIndexed a frame; the pass-through GS
  for it compiles and matches. wind.inc: each main-view draw checked (WindIsLeaves: that PS name, cut-out, 3 outputs,
  not a car); its VS noted ("wind: a leaves' VS found"), every 1800 frames "wind: the leaves: N VS, M draws a frame".
  Next (TODO, weather 5): the GS round these draws, the sway. Backups newlook_v186.cpp.bak, NewLook_v186.asi.bak. Installed.

## 1.87 (2026-10-24): the wind in the leaves
- wind.inc: a leaves' draw (cut-out PS with "diffuseTintCol", its VS with 3 outputs, main view) gets a geometry shader
  of ours before the game's draw (WindBeforeDraw in BeforeDraw; off again first thing in AfterDraw): built once per VS
  from its outputs (GsSourceFor, the position named "pos"), it reads the game's VP from the VS's cb0 (at vpOff) and the
  tree's world from cb1 (at wOff): each vertex's world place from its clip position (the packed VP inverted), moved
  (sway along the wind x (h over the base / 8 m)^2 in gusts, each tree its phase; flutter: quick small shakes, each leaf
  its phase), and only the difference added back in clip space (with no wind exactly the game's vertex). The game's own
  GS there: left alone. WindLeaves (231), WindFlutter (232) in RAIN & WIND (0: off). b2: wind, time, the two settings.
- The log: "wind: the leaves: N VS, M draws a frame, K with our GS"; "wind: the leaves' GS made for VS ...".
- windtest (offline): a VS laid out as the game's leaves' (VP in cb0 at 16, world in cb1 at 0, 3 outputs): the GS made.
- Not yet: the leaves' shadows (their shadow-pass draws) do not sway; the menu's double refresh (user) to look at.

## 1.88 (2026-10-25): the rain and the car's drops easier to see; rain lit in the headlights
- User (1.87): the leaves move, fine (their shadows: not now). The rain hard to see at times, the car's drops only up
  close; wanted the rain seen in the headlights' cone as in reality, without looking overdone.
- Streaks: alpha x1.3 (near 1.8, far 0.9), lit a little more by the sky and the scene round them; RainBright (233) x.
- The car's drops: CarDropsVisible (234, 1.6): a drop's coverage of its pixel x this (far ones, mostly spread over
  their pixel, are seen; near ones unchanged once covering it), on the glass too.
- Headlights: in VS_Rain two spots at the player's car's nose (car-local +-0.7, 0.7, 2.2 m along +z, a little down,
  ~25 deg, ~45 m, 1 / (1 + d^2 / 120)) from its pose (t77, now bound to the vertex stage too); the PS adds warm light x
  RainHeadlights (235) x 6 / (1 + 30 x the sky's luminance): bright at night, faint by day. LightCB P31.y, P33.x / .w.

## 1.88b (2026-10-25): the rain in the headlights from the game's own lights; the cost checked
- User (1.88): the lit drops pure white, not like drops caught in a beam, and lit with the headlights off too.
- Cause: 1.88's two guessed cones from the car's pose, x6 on a dark sky, and no check that the lights are on.
- Now VS_Rain lights a drop by the game's own headlight spot (headlight.inc's copy: HeadlightCB b8, pattern t43, s13,
  bound to the vertex stage in RainfallDraw, restored after): inside its frustum, pattern x the game's attenuation x
  its colour x 1 / (1 + d^2 / 400), out in TEXCOORD2; PS_Rain adds it x (0.2 + 0.6 x the drop's own random): some
  drops glint more, tinted by the lamp. P31.y = RainHeadlights only while the game draws its spot (HlOnNow: captured
  this or last frame), else 0. The t77 pose binding of 1.88 removed from the rain (not needed now).
- raintest: RainBright (P33.x) was 0 there since 1.88 (no streaks drawn: fixed, P33.x = 1, P33.w = 1.6); HL=1 = the
  game's spot as logged in 0.62 (att 0 / 0.25 / 10, colour 11.5); HLSL=path overrides the source. Middle of the view
  (background 0.05): mean 0.0579 -> 0.0604 with the lights, brightest 0.350 -> 0.394 (1.88 was ~x12 that).
- Cost: rain at 1280x720 splashes 0.014 ms + streaks 0.035 ms (headlights +0.00); windtest now times the leaves' GS:
  300k triangles +0.09 ms (0.3 ns a triangle; the game's 41-50 leaves draws a frame: well under 0.1 ms).
  Game log (1.88): car rain CPU tick 0.17-0.28 ms, glass 0.04-0.11, read-back 0.04-0.26; frames GPU-bound (GPU
  frame 15.8-19.9 ms of 16.7-20.5); mod GPU 7.4-8.7 ms mostly the older passes (half-res 2.2-2.6, sun 2.0, snap
  1.4-2.0, reflections 1.2-1.6); our CPU round the game's draws 4.5-6.3 ms a frame (sun shadows 1.2, world editor 1.5).

## 1.89 (2026-10-25): less sun through a thick cloud deck; the weather's kinds (presets), its walk, the change's time
- User (1.88b, storm by hand): the sun shines through the overcast too strongly (a bright patch round it on the
  clouds); the world's own light fine. Asked to prepare weather presets: rain variants, dawns with and without haze,
  clouds flowing between states, with a pattern, and a way to switch the weather / pick one.
- Sky (sky.inc): CloudDeck() = saturate((cover - 0.75) / 0.2) x (0.6 + 0.4 x rain clouds); SkyOvercastSun (236, 0.3)
  in SK12.x (SkyCB 192 -> 208 bytes, both buffers). Under a deck: the sun's light in the clouds x lerp(1, it, deck),
  their phase flattened (x0.85 towards isotropic: no bright patch), extinction x (1 + 0.8 deck (1 - it)); the game's
  glow behind x the same, our sun's disc x its square. The world's cloud shadows (CloudShadowCalc) untouched.
- Weather (weather.inc): 12 kinds (clear, clear misty dawn, fair, hazy humid, cloudy, overcast, fog, drizzle, rain,
  downpour, storm, after the rain): clouds, rain, and x the hand-set: drop size (219), their fall (226), wind (222),
  gusts (224), haze, the dawn's haze (149); fog (max with WeatherFog), cirrus +. The weather now owns 219 / 222 /
  224 / 226 / 149 too (kept and put back as the others). WeatherKind (237): 0 by hand (rain / clouds as before), else
  a kind: picked by hand = there now; by itself it walks the kinds' ways (each kind's next list), weighted by share x
  the hour (WxTod on our clock, sunshadow.inc WxHourNow: misty dawn 4-9 h only, fog night / morning, storms 13-21 h,
  stays a fifth), its phase x the kind's minutes; the menu shows where it goes. WeatherChange (238, 2 min): clouds
  and the kind's values with a time constant of a third of it, the rain half of that (was 40 s / 20 s fixed).
- wxtest (our clock a day per 2 h, 40 h): clear 12, misty dawn 3 (morning only), fair 25, hazy 11, cloudy 18,
  overcast 9, fog 2 (mostly morning), drizzle 5, rain 8, downpour 2, storm 1, after 4 %; raining 16 % of the time.
  Storm picked from clear: clouds 0.56 / 0.90 / 1.00 at 30 / 90 / 210 s, rain 0.81 at 90 s, wind 1.8 -> 6.6 m/s,
  gusts 0.28 -> 0.80, drops x1.25; weather off: the hand-set values back. The sky's 4 shaders compile (wxtest).
  The game was running: installed by a wait-and-copy when it closes (NewLook_v189_pending.*).

## 1.90 (2026-10-25): the rectangle round the car; the player's car picked by its mesh and its place in the view
- User (1.88b, screenshots: views wetness, reflection source, car rain): a sharp rectangle round / beside the car, in
  different projections, where wetness and reflections are cut out (UnderCarDark off did not hide it); the car's
  detection jumps to other cars after changing the car or in a race.
- Rectangle: OnCar (2.9 x 8.7 m round each car in RC, from 0.06 m over its place) kills wet and puddle in the
  reflection passes (and relief); the car's place (its root's origin) sits at the road or under it (view 37's red:
  the road inside InPlayerBody, > 0.05 m over the pose): the road round the car was its "body". Now OnCar from 0.3 m,
  OnPlayer (history) from 0.2 m, InCabin from 0.4 m (was 0.25).
- Pick (rain.inc RainFrame): 1.84 when locked took the group with the most draws within 3 m (a rival rubbing or
  beside, with more parts, won), when lost the car nearest the camera (a parked car at a jack spot). Now: each
  group's mesh (its biggest draw) and its place in this frame's view (the main view's VP from a car draw's own
  constants (WeCbNow at vpSlot), clip x, y, w ~ metres): locked: the group with the player's mesh (anywhere: a
  teleport), else the nearest (draws only a small tie-break); lost: the group nearest the player's place in the view
  (learnt while followed, quickly near it, slowly when far with no other car there; a chase camera's guess before);
  within 10 s of finding it again (or its mesh changing) another car steadily (20 frames) within 0.8 m of that place
  while the picked one is > 2 m off replaces it. Log: "player car: found again", "another car at its place".
- picktest (new): the player's car followed, a rival 2.5 m beside with 12 parts, rubbing at 1.2 m, a teleport, a new
  car at a jack spot with a parked car nearer the camera, a wrong pick while the camera was elsewhere: all car 0 (the
  last replaced after 20 frames); 1.89's rule took the rival from the first case on.
  The game was running: installed by a wait-and-copy when it closes.

## 1.91 (2026-10-25): the pick held on a car part (the rectangle all the time); the glow round the sun in a storm
- User (1.89 / 1.90 screenshots): SkyOvercastSun changes nothing, the sun still glows through a full storm deck; the
  rectangle by the car now there all the time.
- Rectangle: the 1.90 log "its group: 1 draws": the pick held by its mesh on a part with its own matrix (a door, a
  wheel), so the car's pose (t77: UnderPlayer, the boxes, the drops) sat off the car. Now only a group of 3+ draws
  holds by its mesh, the mesh is only taken from such a group, a part picked moves to the nearest group of 3+ draws
  within 2 m (not the one with the most: a rival rubbing its side is about as near), the place in the view is learnt
  only from such a group; locked, the draws' tie-break 0.6 m^2 a draw (was 0.3). Log: "a part's pick moved to its
  car's root N".
- Storm glow: from the haze's forward lobe round the sun (AirLight's mie), not from the sky draw (1.89 dimmed only
  that). Now the lobe x (our clouds' shadow map at the camera toward the sun)^2 x lerp(1, SkyOvercastSun^2, deck);
  the air pass binds the sky's constants and the cloud shadows (SkyBindForSun). AirLight takes the camera's
  position (was its height).
- picktest: rubbing now 1.95 m (1.2 m overlapped the cars; a first try by "the most draws within 2 m" took the rival
  there); new case: the pick stuck on the car's door (1 draw): car 0 again within 5 frames; all cases car 0.
  PS_Air / PS_Sun compile (fxc ps_4_0 with the clouds' common code).
  The game was running: installed by a wait-and-copy when it closes.

## 1.92 (2026-10-25): no lamps found on screen, no adding lamps by key; the game's sun glare under our clouds
- User (1.91 screenshots: storm, cover 0.95, SkyOvercastSun 0; a dawn): with the haze off the sun still glows through
  the clouds, SkyOvercastSun changes nothing, morning or day. Asked: take out the lamps found on screen and the key
  that adds them to the map (pressed by mistake: "added lamp 4012"), and remove the added ones.
- Lamps: the log shows 4010 lamps loaded at the start and two added this session (01:12:52, MapAddAtAim twice: 4011,
  4012, the same place, the last lamp's settings); the map had ~4000 lamps for days (NFSLight.log of 10-24: 3961 ..
  4020). The two removed from NewLook_lamps.txt (4010 left; before: NewLook_lamps_before_192.txt.bak). Code: the
  lamps found on screen no longer kept or used (LampsUpdate, MapLearn gone; the finder's pass stays: it brings the
  camera record and the aim point), lamps used = the map only (LampSource / LampAutoLearn out of the menu), Shift+K /
  the middle button (add at the aim) and Shift+L (learn the found ones) gone; Shift+J / Del delete and undo stay.
  Templates (AutoLamps, lamps on every post of a set-up kind) stay.
- Glare: the game's sun flare glare (VS 1766 / 1803, ours since 1.31) is drawn over the whole frame after the bloom;
  the game knows the sun as seen from the depth only (the sky there), so our clouds never hid it. Now its light x
  (our clouds' shadow map at the camera towards the sun, read in the VS, bilinear)^2 x lerp(1, SkyOvercastSun^2,
  deck) (FlareCB 96 bytes: FL4 the map's origin / texel, FL5.x the deck's factor; t50 bound to the VS and restored).
  The glare VSs compile (fxc vs_4_0). If a glow stays: the game's corona on its fog shaders (SunCoronaDirection) next.
  Installed (the game closed).

## 1.93 (2026-10-25): the game's sun corona (its air scattering) under our clouds
- User (1.92 screenshot: custom, cover 1.00, SkyOvercastSun 0, the whole sky and the hills washed orange round the
  sun): the same; the corona, as guessed.
- SHADERS1.BNDL scanned for "SunCorona" (scratchpad corona_scan.py: DXBC blobs in the zlib streams, D3DDisassemble):
  6 shaders. 5 PSs (the game's air scattering: gGlobalCB ScattCoeffs / ScatteringColor / ScatteringSettings (0.85,
  0.0033), some LayerFogCoeffs; one water / reflection one with KeyLightColour): the glow = ScatteringSettings.y /
  (1 + ScatteringSettings.x dot(view, SunCoronaDirection))^2 x ScatteringColor x the fog's amount, one of them with a
  16-tap radial blur towards the sun (shafts); the direction used only in that dot. 1 VS: the direction through
  ViewProjection to the screen (x / w) for the blur's centre.
- So the corona's direction (our sun since 1.30, CoronaCopy) is now shortened by f = (our clouds' shadow map at the
  camera towards the sun)^2 x lerp(1, SkyOvercastSun^2, deck), f >= 0.02: the peak (1 / 0.15^2 = 44x the side)
  flattens into the even haze (f 0: 0.0033 everywhere); the VS's x / w unchanged. The map's texel read back (sky.inc
  CsSunHere: 1x1 R16F staging ring of 3, DO_NOT_WAIT, smoothed 0.15 a frame; the sky off or no cloud shadows: 1).
  Installed (the game closed).

## 1.94 (2026-10-25): the game's own reflections in our sky's colour; the reflected sky from the probe, not old views
- User (1.93: the corona fixed, "отлично"; screenshot: a glass tower reflecting a sunset in a storm): the game's own
  reflections stay where ours do not reach; and the reflected sky (our pass) often old: the camera does not show the
  part of the sky needed.
- The game's reflections: SHADERS1 scanned for "SkyReflectionAverage": 76 PSs (G-buffer materials: windows
  (LitWindowColour), walls (MaterialDiffuse, lightmaps), decals; the forward glass with reflection_amount), all with a
  cube "ReflectionTextureSampler": reflection = cube.rgb x SkyReflectionAverageLight + cube.a x
  SkyReflectionAverageColour (the game's time of day, no weather), baked into the G-buffer's 4th target (sqrt) or the
  frame. New skyrefl.inc: the buffer (gGlobalCB, found by reflection: slot and both offsets) swapped at their draws for
  a copy with both colours = their own luminance x our sky's colour (the sky probe's 1x1 mips of its 6 faces read back
  every 15 frames, never waiting, smoothed) x a deck's darkening (1 - 0.55 overcast), by GameReflOurSky (239, 1) x
  our day (1 - the game's key light's share): the night as the game's. Copies cached per buffer (its contents' hash,
  our values' version). Log: "game's reflections (skyrefl.inc): N shaders, M draws tinted".
- The reflected sky (PanoSky): the seen panorama now fades with a ~6 s half (was ~60 s); its own detail only while
  fresh (weight (a - 0.25) x 2, was a x 1.5); the probe's colour matched to the seen sky by how much of it was seen of
  late (x seen share x 20): nothing seen lately, the probe (our sky now, all round) as drawn.
- All 28 PSs compile (fxc). Backups src/*_v193.*.bak, NewLook_v193.asi.bak, NewLook_v193_installed.hlsl.bak,
  NFSLight_ini_before_194.bak. Installed (the game closed).

## 1.95 (2026-10-25): our sun up in the game's night (the clock taken from the moon's azimuth)
- User (1.94: "стало лучше"; screenshot: the night, lamps lit, sharp sun shadows and sunlit walls): the sun shines at
  night.
- Log: 02:35 the game's day ended (21:28, its sun 0.81 -> the moon); 02:35-02:41 its light jumped 5..35 deg many times;
  each jump took the phase anew from the azimuth ("goes the night's way: its phase 1.000"), our clock 08:30..12:00,
  our sun up, under "key light 0.0x-0.4, the moon". The moon is off the sun's line (azimuth 56..114, the line about
  -37.6 +- 35): its azimuth clamps to the line's end = the dawn's turn = morning.
- Now (sunshadow.inc): not sure of the way and the game's light the moon (under 0.6): no phase from its azimuth: our
  night kept, else an hour after our sunset (SpPhaseAtHour: the clock's inverse). Sure, and 3 s of the game's moon
  with our sun over 5 deg (or its strong sun, over 2, with ours 5 deg under): the clock to an hour after our sunset
  (sunrise), once in 20 s ("sun path: the game's moon while ours is up (..): our clock to ..").
- suntest: new case (the night, our phase put at noon): our moon within 1 s; its 6 old checks (from 1.30) fail on
  1.94 as well: the harness is out of date (its moon fixed at azimuth 120, not on a line), to redo.

## 1.96 (2026-10-25): the menu for players (simple / advanced, sections on / off, quality); the quick bench (B); AMD
- User (Zelef): the menu easier for players (simple settings and an advanced view with every one), each section
  switched off whole, quality presets, the items regrouped by meaning; extra checks that cost out of the code; a
  bench players can read (2-3 min, every effect, day and night). Nexus (Timsterguy): RX 9060 XT at 1080p, 120 FPS
  (capped) without the mod, ~15 with it, the game's AA off. Zelef's RTX 3080: slow only with the game's AA on.
- New sections.inc: 14 sections (sun & moon, sky, weather, shadows, AO & bounce, air, reflections, wet roads,
  materials, street lamps, car lights, rain effects, wind, colour), each a switch (params 242-255, Sec*) with a
  "kill" list set to off while it is off; the player's own values kept aside (g_secKeep; the ini and the menu show
  them: UserVal / UserValue); SecEnforce every frame after WeatherTick (the weather drives some of them), after a key
  and LoadIni; a setting of a section that is off changed: the section on again. Rain effects off also zeroes the
  splashes and the puddles' rings (220, 221: they were left on).
- Quality (240): Low / Medium / High (= the defaults) / Ultra over 24 costly settings (shadow map size and reach,
  half-res mask, city height map, kept shadows, sky occlusion, bounce, reflection size / rays / early source,
  clouds, lamp half res / maps / screen shadows / budget / count, shafts, relief, parallax, leaves, lens drops);
  "custom" when they match none (its values kept: QualityCustom= in the ini).
- The menu (menu.inc): MenuAdvanced (241) 0 = simple: each section a line (ON / OFF) with its 2-3 main settings in
  plain words under the selected one; 1 = advanced: a heading per section, the open one's every setting under
  sub-headings, a window of 26 rows. A line under the menu says what the selected section is. A warning when the
  game's own AA is on (it draws 2x: 2560x2880 for 2560x1440, every effect costs that much more).
- Quick bench (bench.inc, B; Ctrl+B the selected setting, Shift+B the old run over every effect): scenes day 13:00,
  night 23:30 (the map's lamps lit), rain 14:00 (only with WEATHER on: a downpour forced, the ground soaked); per
  scene windows of ~1.4 s after 0.6 s (presets 1.5 s; a scene 3 s): a reference every third, the mod off, each
  section that is on switched off, by day each preset; vsync off; medians of the CPU frame, the GPU span, our passes,
  the wait in Present. A section's cost = the references round it - its window. Report scripts\
  NewLook_bench_report.txt (the GPU, its driver, the AA warning, a table per scene, the heaviest three, every
  window); the costs next to the sections in the menu; the log "quick bench:". Ultra skipped under 700 MB free
  address space.
- AMD (shaders): fxc showed dcl_indexableTemp (arrays indexed at run time: scratch memory on AMD) in PS_Sun, PS_Snap,
  PS_Lamps and PS_Tiles, all from LampShade (the 4 strongest lamps in arrays, the zones' values [16], the tile's
  words [8]), LampGlow (words [8]) and PS_Tiles (words [8], written by index). Rewritten: the 4 in vectors and named
  variables (selects), the zones as bit masks (a soft edge computed again), the words picked by selects; the 4 soft
  shadows in a loop instead of 4 copies. fxc: no indexable temps left; PS_Sun 11223 -> 9150 instruction slots,
  PS_Lamps 3526 -> 1469, PS_Snap 1185 -> 626 (more plain temps: what was in scratch now in registers).
- CPU per draw: Immediate() remembers the contexts (a wrapper's immediate one, the last deferred one) instead of
  GetType ~20 times a draw; the wind's "leaves?" kept per pixel shader (the name list was searched at every
  alpha-tested draw), nothing asked while the wind is off; the game's reflections' tint (skyrefl.inc): the constant
  buffer's copy's fill number (now unique among all buffers: g_cbsFill) instead of hashing all its bytes at every draw,
  the last shader's entry kept.
- The log: every 10 s "cpu:" (an average frame's parts: the game's draws, ours round them, binds, Map, copies,
  queries, Present (the driver: vsync / GPU queue; ours), the game's own); once "gpu:" (adapter, memory, vendor,
  driver version, quality, the game's picture size).
- Builds (C4018 in texreplace.inc as before); all PS variants compile (fxc). Not yet run in game. Backups
  src/*_v195.*.bak, src/NewLook_v196_before_shaders.hlsl.bak, NewLook_v195.asi.bak, NewLook_v195_installed.hlsl.bak,
  NFSLight_ini_before_196.bak, TODO_v195.md.bak. The game was running: installed by a wait-and-copy
  (NewLook_v196_pending.*) when it closed, 19:28.

## 1.96b (2026-10-25): the dawn clock, the moon's shape, sections all off = the game's look, the bench by the game's own clock
- User (Zelef), 1.96 in game: (1) at 04:30-05:00 by the mod's clock the sun began to rise and the clock went back to
  01:00; (2) the moon drawn out sideways when the camera turns away from it; (3) every section off and something still
  changes the picture ("PBR with colour grading"); (4) the bench's day only switched our sun on, the map's lamps stayed
  lit (the game's night): his report was measured at night; (5) keys: the quick bench on Ctrl+B, the selected setting
  on Shift+B, the run over every effect taken off (the same as the quick bench).
- (1) The 1.95 guard (the game's moon while our sun is up: our clock to an hour after sunset) fired at dawn: the log,
  19:48: ours 4.7 deg up at 04:26 while the game's key light was its moon at 0.50 and rising (0.035 per 10 s; ours
  0.45 deg per 10 s). Its threshold 5 -> 12 deg (both ways): the game's light passes 0.6 at ~6 deg of ours.
- (2) VS_Moon (sunshadow.inc kFlareMoon) moved the game's moon quad on the screen by (our moon's place - the game's):
  the quad kept the perspective stretch of the game's moon's place (near the sides of a 32:9 screen). Now each corner's
  view ray is turned on the sky by the rotation taking the game's moon to ours (Rodrigues, axis g x o) and projected
  again (DirUv): the disc's size and shape on the sky kept. fxc vs_4_0: compiles.
- (3) Settings in PS_Sun's look that no kill list covered (neutral values while the section is off): TIME + 9 -> 1,
  14 -> 0; SHADOW + 12 -> 1, 13 -> 0, 134 -> 0; AO + 8 -> 1, 15 -> 0, 38 -> 1; REFL + 173 -> 0; WET + 110 -> 1; CARL
  + 72 -> 1. And SecSunPass(): our sun pass (the game's sun light drawn again by PS_Sun) only while a section drawn in
  it is on (TIME, SKY, SHADOW, AO, AIR, REFL, WET, MAT, LAMPS, CARL, RAIN); all of them off: the game's own picture
  (COLOUR's grade, WEATHER, WIND are their own passes). The flare (FlareBefore) needs this frame's camera record:
  with the pass off it leaves the game's own.
- (4) New gametime.inc: the game steps its clock at NFS13.exe 0x8B4C28 (movss [esi+0x2A84], xmm0; its environment
  object, the time 0..86400, its midday 50000; HD Effects hooks 0x8B4C0A / 0x8B4C1A, not this): a 5-byte jump (+3
  NOPs) to a cave keeping esi and doing the same store (no flags touched: the je at 0x8B4C30 reads cmp 0x8B4C00's).
  Only when the 8 bytes are the expected ones (log "game time: its clock hooked" or why not). TodGet / TodSet.
  The quick bench rewritten on it: day = the game's 50000, night = 02:00 (7200), held every frame; rain = midday with
  a downpour; the time put back after (and on a stop). Clock not found: one scene "now" (the report says so: run it
  again by day / at night). P_CLOCK / P_LAMP_DAY no longer touched.
- The bench's windows: a reference before and after each (day: the mod off, each section on but WEATHER / RAIN; the
  street lamps only at night and last: their shadow maps fill again for seconds after; night: SKY, SHADOW, AIR, CAR
  LIGHTS, LAMPS; rain: RAIN, WET, REFL), presets at the end of the first scene; a scene settles 4 s, a reference after
  a window 1.0 s, a preset 1.5 s. A section's cost: max(the CPU frame's, the GPU span's) against the references round
  it (their mean; the one after far from the one before (6 %, 0.8 ms): the one before alone). The 1.96 report's costs
  were inflated (the game's own 60 FPS cap hides the CPU frame; the references stayed up after the lamps came back).
  The report: the game alone with its GPU work (and "its own frame cap" when that is what limits it), the noise, '.'
  for a section not measured in a scene.
- Keys: Ctrl+B the quick bench, Shift+B the selected setting (not in the lamp-zone view 24: there it adds a zone), B
  (with or without them) stops a run; plain B is the game's again. Ctrl+Shift+B (bench viewpoints) and the old run over
  every effect taken off the keys (the code is still there). The menu's key lines (simple, advanced) said so.
- The version shown: 1.96b (the log, the menu's title, the report).
- Builds (C4018 as before). Not yet run in game. Backups src/*_v196.*.bak (sections, bench, menu, sunshadow,
  newlook.cpp), NewLook_v196.asi.bak, NewLook_v196_installed.hlsl.bak, NFSLight_ini_before_196b.bak, TODO_v196.md.bak.
  The game was running: installed by a wait-and-copy (NewLook_v196b_pending.*) when it closed, 20:09.

## 1.96c (2026-10-25): our clock by the game's day and night; no moon samples; the bench puts our path back. FPS Unlock tried beside
- User (Zelef): the FPS cap off before testing: MW2012 FPS Unlock (Krashgamer, Nexus 124 / github.com/Krashgamer/
  NFSMW2012FpsUnlock, MIT) looked at, integrated "for now" or our own. Read its source (not copied): it replaces the
  game's frame pacer (NFS13.exe 0xAC82B0: a busy wait for the 60 Hz tick) with ticks owed by real time, render-only
  frames between; interpolates cars, camera, driver, lamps, props, debris, effects, readouts between the last two
  ticks; a render-worker barrier, bounds checks, a crash guard, DXGI latency 1, streaming in the tick's order (crashes
  in tunnels otherwise); borderless window. Its patch sites (0xAC82B0, 0x118371C, 0x10E6D68, 0x11ACDE4, 0xDA07A0,
  0xDA3710, 0xA5D620.., 0x476FD6, 0x47E1E0, 0x404D00, 0x8C33BC, 0xD97D80, 0xD9BB20, 0x46F987.., 0x41AEF0..,
  0x534B4D.., 0x791818, 0x7B53C0, 0x49BC60, 0x4A20A0, 0x5F92C5, 0x8E14C0, 0x5356FA, 0x53DB60, 0x4B1F3E, 0xA9A370,
  0x550252, 0x8A03BA, ...) do not meet ours (0x8B4C28). Chosen with the user: not in our code; its v1.0.0 asi beside
  ours (the user downloaded it from Nexus: the same 1,088,232-byte zip as the GitHub release): scripts\
  MW2012FpsUnlock.asi, .ini (VsyncInterval=0: the game shows no vsync setting; Borderless=1), its README and LICENSE;
  its dinput8.dll (9.7.4) and global.ini not taken (ours: the loader 1.0.0.0 from HD Effects, DontLoadFromDllMain=0).
  Nothing of it to take out at release. Our eases stepped per frame (faster over 60 FPS): TODO.
- User: "a rewind" of the clock at some moment. Log 20:46:34: "the game's moon while ours is up (05:32): our clock to
  an hour after sunset" (01:00): the user's ini has SunriseHour 3.75, SunsetHour 24: our sun up 2 h 15 before the
  game's comes on (our 06:00): the 1.95 guard (our sun's height, 12 deg in 1.96b) is wrong for any sunrise the player
  sets before the game's. Now by the game's day and night: SpWellIn(phase, day): 1.5 h of our clock inside them, from
  the learnt switches (aOn, aOff); the game's moon while our clock is well in its day: to an hour after its sun goes off
  (aOff + 1/24); its strong sun while ours is well in its night: an hour after it comes on. The not-sure branch at night
  the same (our phase kept unless well in its day; was: kept only with our moon up, else our sunset + 1 h).
- And 20:45:53 -> 20:46:03: our clock 03:17 -> 05:17 at once, unlogged; before it "lost the game's day (0.15 off its
  line)" every ~9 s through the night (20:42-20:45). The game's moon's azimuth is off the sun's line: its samples
  (within 0.06 of the line) bent the fit (over 3 s of span: its slope) and the shown phase went to the line at once
  (over 0.1 off). Now: samples, the lost check and the turns by day only (the night runs at the speed kept; the turns
  looked for anew by day: the dawn's mark is missed after a night, the samples set the line); the at-once move logged.
- The quick bench put the game's clock back but not our path (its readbacks of the bench's light: "jumped", then the
  night's way from a day phase). Now our SunPathState kept at its start and put back with the clock; the game's light
  taken as still 1.5 s after (read back late).
- "Mod off (Y): the sky and sun look pale, not the game's own": every per-draw change checked: all gated by g_enabled
  (or by g_sunActive / skyOn, which are); no shader is changed at its making; weather.inc only moves our params;
  HD Effects changes no colours. At the user's screenshot (20:54:54) our clock 09:28 (sunrise 03:45: our sun 36.5 deg)
  while the game's own light was its early morning (its phase 0.04, 28.5 deg, key light 2.28 against 6.4 at noon): Y
  shows the game's own early-morning sky; and its exposure, set for our brighter picture, takes seconds to follow
  (Y was pressed ~every 0.5 s). Asked the user for an A/B at one time (F8 midday: Y off, and without NewLook.asi).
- The log's "exception c0000005 at NewLook.asi+2c24f" (20:45:56, the game's AA turned on: 2560x2880): PropScan
  (proplink.inc, its thread reading the game's memory for lamp posts) met memory the game freed; its __try handles it
  (the log's vectored handler sees it first). Found with a map file of the same build (identical but for 4
  timestamp bytes): scratchpad mapbuild.bat (cl ... /link /MAP).
- The version shown: 1.96c. Builds (C4018 as before). Not yet run in game. Backups src/*_v196b.*.bak (sunshadow,
  bench, newlook.cpp, menu), NewLook_v196b.asi.bak, NewLook_v196b_installed.hlsl.bak, NFSLight_ini_before_196c.bak.
  Installed 21:05 (the game closed).

## 1.96d (2026-10-25): our clock is the game's own; the bench's report and night; the weather line's refresh
- User (Zelef), 1.96c with FPS Unlock, the game's AA off: ~200 FPS without the mod. (1) The clock still jumped (21:xx
  to 07:00); why move it at all: let it run as the game's, or is it for the bench and F8? (2) The bench's night had
  daylight. (3) The weather's values in the menu change very often. (4) The bench's way: one section off with all the
  rest on; would all off and one on be more right? COLOUR alone took 200 -> 185 FPS.
- (1) Since 1.96b we read the game's clock (gametime.inc, [esi+0x2A84], seconds of its day). Its sun comes on at
  ~06:00 of it and goes off at ~20:45 (from the azimuth fit: its midday scene 50000 s at phase 0.245, sun on at phase
  0.92, off 0.535: 05:58 and 20:44): our clock's 06:00 / 20:45 already. Now our clock is the game's: SunPathStep with
  the clock known (tod = eased && TodKnown()): out = SpPhaseAtHour(game s / 3600 + ClockShift); the azimuth's line,
  the restarts, the at-once moves and the guards only without it. F8 (HD Effects) and the bench move ours with it, at
  once. gametime.inc now included before sunshadow.inc. The log: "game time: its sun comes on / goes off at its
  hh:mm" (to check the 06:00 / 20:45). The log's jump (21:18:58, "the game's sun while our clock is in its night
  (20:17)") came after 8 F8 presses.
- (2) The night scene (the game's 02:00) got our clock from the not-sure branch: an hour after the game's sun goes
  off (21:45), and the user's sunset is 24:00: our sun up. Gone with (1): the night scene is 02:00 on ours.
- The report said "the game's clock: not found" while the log said "set": QbRestore clears g_qbTodSet before
  QbReport; now g_qbTodUsed for the report.
- (3) The menu's text was made anew every 30 frames while the weather ran (7x a second at 200 FPS) besides every 500
  ms: the frame-counted one taken out.
- (4) Answered: one off with the rest on is what switching it off saves (the shared work, the sun pass, its copies
  and half-res buffers, stays with the rest); one on alone would charge the shared work to whichever is alone.
  Offered an "alone" column as well. COLOUR: 200 -> 185 FPS is 0.4 ms (at 78 FPS the same 0.4 ms is ~2 FPS).
- Builds. Not yet run in game. Backups src/*_v196c.*.bak (sunshadow, bench, menu, newlook.cpp), NewLook_v196c.asi.bak,
  NewLook_v196c_installed.hlsl.bak, NFSLight_ini_before_196d.bak. Installed 21:22 (the game closed).

## 1.96e (2026-10-25): each section's share of NewLook's cost; its FPS from its own scene
- User (Zelef): no "alone" column; show each effect's share in percent. His 1.96d bench (RTX 3080, 2560x1440, the
  game's AA off, WEATHER off): the game 5.2 / 5.7 ms (day / night), NewLook 13.4 / 20.4 ms (75 / 49 FPS; he sees ~40 at
  night while driving, the menu open: GPU 24.8 ms there). Lamps 6.1 ms at night, sky 1.4 / 3.4, reflections 1.7, wet
  1.4, AO 1.1. Off costs more: SUN & MOON -2.2 (day), SHADOWS -1.3 and AIR -1.2 (night). Ultra = High (13.7).
  The day noise 0.87 ms (references 12.9..14.7).
- The menu's line showed the street lamps' night cost against the day's FPS ("76 -> 141 FPS off"): now each cost
  with its scene's frame (g_qbCostSc, g_qbAllMs) and "at night" said; its share of NewLook's whole cost in that scene
  (g_qbModMs: max of the CPU frame's and the GPU span's difference to the mod off). The report's table: "1.4 ( 17%)".
- The game's clock: "its sun goes off at its 23:36" twice and "comes on at 13:53" (the bench's jump): 23:36 is not
  the expected 20:45: F8's dusk? To see over a whole game day without F8.
- Builds. Backups src/*_v196d.*.bak (bench, menu, newlook.cpp), NewLook_v196d.asi.bak. The game was running:
  NewLook_v196e_pending.asi, a wait-and-copy installs it when it closes.

## 1.96f (2026-10-25): the sky timed in parts; a cheaper cloud march (SkyFast)
- User (Zelef): at night ~60 FPS with the sky off, a bit over 40 with it; he likes its look: no visible loss.
  His SkyCloudRes=2 (80%: the Ultra level, ~2.5x the march pixels of High's 50%), SkyQuality 0.5.
- The GPU profiler had the sky only as "sky probe": now also "clouds" (the march + resolve, PR_CLOUDS), "cloud shadows"
  (the 256^2 map, PR_CSHADOW) and "sky" (the sky draw itself: begun at the end of SkyBeforeDraw, ended in AfterDraw by
  g_skyDrawTimed); in the overlay's mod sum and the bench's kMod.
- New param 256 SkyFast (default 1, SKY section's advanced list; SK12.y): in clouds() the steps grow far off
  (x clamp(t/8000,1,4), the alpha by the step's length), 4 samples toward the light by day and 2 at night (were 5,
  the same 0..1 km spread), only the first with the fine detail (were 3), out at T < 2% (was 1%). 0: as before.
- fxc clean (clouds, main, resolve, shadowmap); builds. Backups src/*_v196e.*.bak (newlook.cpp, sky, bench, menu,
  sections), NewLook_v196e.asi.bak, NFSLight_ini_before_196f.bak. Installed 21:47 (the game closed). Not yet run.

## 1.96g (2026-10-25): SkyFast gentler (1.96f's look changed); no white 1-pixel rims on reflections' edges
- User (Zelef), 1.96f, dusk by the bridge: SkyFast 0: 52.6 FPS, GPU frame 18.31 ms; 1: 62.9 FPS, 15.32 ms (-3 ms).
  But the look changed: with 1 the bright veil of cloud by the sun was gone, the clouds darker and grainy. The
  overlay's GPU line ran past the menu (the sky's timings not seen): now wrapped (before "overlay" and "clouds").
- Why (read from the shots): the grown steps through the gaps skipped thin cloud (the jitter: grain); the light
  samples without the fine detail made the clouds denser to the sun: darker. SkyFast now 0..2: 1 keeps the gaps'
  steps as before and grows only inside a cloud, 4 light samples by day / 3 at night, all but the last with the
  detail; 2 is 1.96f's.
- User: white 1-pixel outlines with reflections on (a sign's frame and the coffee panel, a bin on the wet road, the
  918's engine-vent edges); no AA (too dear). The apply (PS_SSRApply) already takes the reflection depth-aware (1.71)
  and has the paint's ndv floor (1.60); the rim is the grazing Fresnel of an edge-on pixel. New SsrEdges (257, P25.w,
  REFLECTIONS adv): a pixel off its neighbours' plane (second difference of the 4 neighbours' distances near the first:
  a step, not a slope, so a far wet road keeps its Fresnel) with a neighbour well behind (3% + 5 cm): f5 and the
  paint's f5p x (1 - edge). The ground beside a thing (the thing nearer) is not touched (no dark outline).
- fxc clean (clouds, main; PS_SSRApply with the cloud common in front). Builds. Backups src/*_v196f.*.bak,
  NewLook_v196f.hlsl.bak, NewLook_v196f.asi.bak, NewLook_v196f_installed.hlsl.bak. The game was running:
  NewLook_v196g_pending.asi/.hlsl, a wait-and-copy installs them (and NFSLight_ini_before_196g.bak) when it closes.

## 1.96h (2026-10-25): the white 1-pixel rims' real cause: the anti-shimmer at things' edges
- User (Zelef), 1.96g: SkyFast 1 looks as before: kept. The rims stayed on bins, signs, traffic cars and the 918's
  vents; he found them gone with "Noise: anti-shimmer" (SpecAA, 173, P22.x) at 0 (and set it to 0).
- Why: SpecAA (1.43, the sun's and the lamps' highlights) and the SSR ray's roughness (1.45, nVar) widen the lobe by
  the normal's pixel-to-pixel spread (ddx/ddy of the G-buffer normal). Across a thing's silhouette that spread is the
  edge (another surface), not bumps: the edge pixels got rough, and a rough reflection there is the blurred bright sky.
- New DepthStep(i, depth) (the 4 neighbours' distances, the test of 1.96g's SsrEdges without its "behind" side): the
  spread x (1 - step) in SpecAA (PS_Sun, PS_Lamps) and SsrRay's nVar. The anti-shimmer works on bumpy stones again;
  ~4 depth reads more per pixel in those passes.
- fxc clean (PS_Sun, PS_Lamps, PS_SSR, PS_SSRApply; old warnings only). Builds. Backups src/*_v196g.*.bak,
  NewLook_v196g.hlsl.bak, NewLook_v196g.asi.bak, NewLook_v196g_installed.hlsl.bak. The game was running:
  NewLook_v196h_pending.asi/.hlsl, a wait-and-copy installs them when it closes.

## Release 1.96h packaged (2026-10-25)
- User (Zelef): prepare the release: a git commit, the zip with his current settings and the weather section off, a
  message for the AMD player, the full changelog for Nexus and the GitHub release.
- The repo (publish/github/NewLook): src (8 new .inc), worldtools scripts, TODO, docs/DEVLOG (local paths and the
  player's name taken out), CHANGELOG 1.72 .. 1.96h, READMEs (menu, sections, bench keys, costs, the game's AA, rain /
  weather / wind, known issues). Commit 4383656 (not pushed).
- publish/release/NewLook_1.96h(.zip): dinput8.dll (Ultimate ASI Loader), scripts: asi, hlsl, the user's ini (SecWeather 0,
  SkyFast 1: his saved 0 was from the A/B; SpecAA left at his 0), his lamps, zones, presets, templates, carlights.
  No FPS Unlock. um publish check: PASS, 13 files.
- Texts: publish/github/release_1.96h.md (EN, full), publish/nexus/update_1.96h.txt (EN + RU), description_en/ru
  ("what's new", keys), summary (version), message_amd_1.96h.txt.
- All 35 shader entries (with the PS_Sun variants) compile with fxc; 1.96h itself not yet run in game.

## 1.96i (2026-10-26): bright lines along contact lines in reflections; the grain in the clouds overhead
- User (Zelef), 1.96h (it runs): bright (orange at dusk) lines in the wet ground's reflections along every foot: a wall
  on the pavement, under the curb, round a bin's and a phone booth's base; the curb's went with "rays jittered" off.
  And grain in the clouds straight above, at any resolution, SkyFast 0 too.
- Cause (lines): a near hit was faded to the sky (1.60, conf x saturate(tHit / 0.3 - 0.2), meant for a car lamp's
  housing): at a contact line every hit is near. Now only off floors (gN.y). And the march's first step (0.1 .. 1 m with
  the jitter) went over a 15 cm curb into the sky: 3 near steps first (0.08 / 0.16 / 0.32 m x 0.75 .. 1.25), their own
  tolerance (8 cm + 0.6 t).
- Cause (grain, likely): the resolve reprojected the clouds' history at 400 m for every direction; overhead they are
  1.5 km up, so with any camera motion the history slid and was clamped away. Now at the clouds' base along the ray
  (400 .. 30000 m); this frame's share of a fresh pixel 0.35 -> 0.25.
- fxc: all 35 entries + clouds / resolve / main clean. Builds. Backups src/*_v196h.*.bak, NewLook_v196h.hlsl.bak,
  NewLook_v196h.asi.bak, NewLook_v196h_installed.hlsl.bak. The game was running: NewLook_v196i_pending.*, installed
  by a wait-and-copy when it closes. The release zip (1.96h) not rebuilt yet.

## 1.96j (2026-10-26): the street lamps cheaper at night (tiles cut by depth, weak lamps' shadow rays skipped)
- User (Zelef): 1.96i works (contact lines, the clouds overhead). Next: the lamps and their night light (1.96d bench:
  6.1 ms at night, 30% of NewLook there).
- How they ran: PS_Tiles (one pixel per 32 x 32 tile) set a lamp's bit when its light sphere touched the tile's view
  pyramid (its 4 side planes only): every lamp down the street through a wall's tile, up to 256. PS_Lamps (full size
  for the user: LampResolution 0) ran LampShade per pixel over all those bits (range, zones, window, BRDF), and the 4
  strongest got a screen shadow ray of 12 depth reads each (LampVis, LampShadows 1) plus the map's when on.
- New: PS_Tiles also reads its 32 x 32 depth texels (the sky skipped) for the surfaces' nearest / furthest distance and
  writes a second set (t81, t82: g_tileRT[2..3]) with only the lamps whose sphere reaches that range (exact: the same
  sphere as LampShade's per-pixel range test). LampShade uses it with LampTileDepth (258, P23.w, default 1); the glow in
  the air keeps the frustum set (it lights the air in front of the surfaces). TileCBind binds it wherever t31 is.
- LampShadowMin (259, P29.w, 0.03): a lamp under 3% of the pixel's lamp light gets no screen shadow ray (at most 3% off).
  LampVis a [loop] that stops at the first hit or off the screen (was 12 unrolled reads always).
- fxc: all 35 entries clean, no indexable temps; PS_Lamps 1469 -> 1167 slots, PS_Sun 9150 -> 8848, PS_Tiles 193.
  Builds. Not yet in game. Backups src/*_v196i.*.bak, NewLook_v196i.hlsl.bak, NewLook_v196i.asi.bak,
  NewLook_v196i_installed.hlsl.bak. The game was running: NewLook_v196j_pending.*, a wait-and-copy installs them.

- In game (user, night, 2026-10-26): lamps 4.1-4.8 ms on the overlay, bench 5.0 / 5.7 ms at night (was 6.1); the
  share of NewLook rose (39-41%) only because the rest got cheaper. LampShadowMin 0 vs 0.20: about 2-2.5 FPS.

## 1.96k (2026-10-26): the lamps' glow in the air cut per tile too
- LampGlow (in PS_Lamps, every pixel) looped over the whole frustum set: every lamp in view, two atans each, car lights
  loaded and skipped. PS_Tiles now writes a third set (t83, t84: g_tileRT[4..5], 6 targets): no car lights (exact: they
  have no glow), and no lamp whose sphere starts over its radius past the tile's furthest surface (300 m if the tile
  has sky): it would add under T / R^2 against pi / h of a lamp in front, not seen. Used with LampTileDepth (1), so 0
  is the A/B. TileCBind binds t81..t84.
- fxc: all 35 clean; PS_Tiles 212 slots, PS_Lamps 1172. Builds. Backups src/*_v196j.*.bak, NewLook_v196j.asi.bak,
  NewLook_v196j_installed.hlsl.bak, NFSLight_ini_before_196k.bak. Game running: NewLook_v196k_pending.*, wait-and-copy.

## 1.96l (2026-10-26): new settings marked in the menu, short labels
- The user could not find LampTileDepth: its label was a long sentence. Labels of 256-259 shortened ("Clouds faster
  (0 as before, 2 most)", "No white rims on edges", "Lamps cut per tile by depth (faster)", "Lamp shadows skipped
  under, share"). New rule: settings added since the last release are in kNewParams (menu.inc) and get a red bullet
  (cp1251/1252 0x95) in place of the last indent space; the list is emptied at each release. Now: 258, 259.
- Builds. Backups src/*_v196k.*.bak, NewLook_v196k.asi.bak, NewLook_v196k_installed.hlsl.bak. Game running:
  NewLook_v196l_pending.*, wait-and-copy.
- In game (user): the red dot shows. LampTileDepth 1 vs 0: no visible FPS difference (few lamps per pixel there
  anyway). Shift+B at night: Lamp shadows (screen space) +2.39 ms, Lamp glow under the noise (0.29), LampTileDepth
  under the noise (0.15), CAR LIGHTS +0.65 (Headlight beams in the air +0.61).

## 1.96m (2026-10-26): lamp shadow rays batched again
- 1.96j had made LampVis a [loop] with an exit at every step: each depth read waited for the last (1.65 had found the
  march latency-bound and unrolled it: PS_Lamps 6.6 -> 4.9 ms). Now two batches of 6 unrolled steps, out between them
  at a hit / off the screen. Same steps, same result.
- fxc all 35 clean; PS_Lamps 1380 slots, PS_Sun 9057. Builds. Backups src/*_v196l.*.bak, NewLook_v196l.asi.bak,
  NewLook_v196l_installed.hlsl.bak. Game running: NewLook_v196m_pending.*, wait-and-copy.
- Next candidates: headlight beams in the air (20 samples a pixel, +0.61 ms).
- In game (user): 1.96m lamp shadows under the noise (2.11) on Shift+B (was +2.39 ms); lamps 3.08 ms on the overlay.

## 1.96n (2026-10-26): SkyTest, to find where the sky's cost is
- User: the sky still costs a lot (73 -> 83 FPS on / off) even with a sliver of it on screen. The log's timers: clouds
  (march + resolve) 0.4-0.6 ms, sky probe 0.2, cloud shadows ~0, the sky draw ~0.01; the bench: SKY off saves 1.6 ms by
  day / 3.0 at night but the mod's own passes only 0.6 / ~1.7 of it: the rest is outside our timers. (The march already
  skips cloud pixels the city hides: SK9.x. WetGlossPass runs from the sky but returns: DryGloss 1. The game's
  reflections tint: ~130 draws a frame.)
- SkyTest (260, SKY adv list, red dot): 1 no march / resolve, 2 no cloud-shadow map, 3 no sky probe, 4 no tint of the
  game's reflections, 5 the game's sky shader (none of the pre-draw). A test only.
- Builds. Backups src/*_v196m.*.bak, NewLook_v196m.asi.bak, NewLook_v196m_installed.hlsl.bak. Wait-and-copy.
- In game (user, night, the 73 / 83 spot): SKY off 83, on 74; SkyTest 1 (no march) 78, 2 (no cloud-shadow map) 75,
  3 (no probe) 77, 4 (no tint) 74, 5 (the game's sky shader) 83. So it is all in the pre-draw: march + resolve ~0.7 ms,
  probe ~0.5 (64^2, its low rays 30 km through the layer at full cost), cloud-shadow map ~0.2, tint 0.

## 1.96o (2026-10-26): the sky cheaper, same look
- Probe: a face every 4th frame (was every other): it has no camera position, only directions; a full turn in 24 frames.
- Cloud-shadow map (256^2, 6.4 km): drawn every other frame; g_csOrigin moved only when drawn (readers keep the place
  it was drawn for).
- Resolve (cloud resolution, every pixel): the march marks pixels the city hides (a = 1 + 2^-10, exact in half); a
  resolve pixel whose whole 3x3 march neighbourhood is marked returns at once (no reprojection, no Catmull-Rom); the
  mark is clamped off (a <= 1) everywhere else.
- fxc: sky clouds / main / resolve / shadowmap clean. Builds. Backups src/*_v196n.*.bak, NewLook_v196n.asi.bak.
  SkyTest (260) kept for now (a test; to go before the release). Wait-and-copy.
- In game (user): no artefacts; the sky a bit cheaper: on / off 76 / 82 (was 74 / 83).

## Grass (started 2026-10-26): the user asked for grass on the big lawns, automatically
- Found from old picks (NewLook_textures\picked, pick 001/002): the lawn texture a2b6bb46a43d55e5 is a layer of the
  terrain shader f0aaf6ee2b3884dc: mask t0 (at gMaterialCB[5].yz, normalised) blends Tiling1..3 (t1..t3, uv v2.xy,
  v2.zw, v3.xy); G-buffer: o0 world normal x 0.5 + 0.5 (w: gloss x wet), o1 sqrt albedo (w: AO map .y), o2 gloss /
  spec (w 1), o3 sqrt baked light (lightmap x albedo + vertex light + planar reflection) x exposure.
- Plan: (1) a mask of the lawns: each terrain draw with a grass layer drawn again with our PS (the game's inputs),
  depth "equal", into an R32G32 target (grass share, depth); (2) before the game's sun draw (the G-buffer done, no
  lighting yet): a top-down height / colour map around the camera from the mask + depth + the game's view-projection
  (ViewProjectionModified via the VS's CbShadow, as worldedit's WeCamNote); (3) blade clumps instanced on it, written
  into the G-buffer (the game, our sun, shadows and lamps light them); (4) LOD / cost.

## 1.97a (2026-10-26): grass stage 1: the lawns found
- grass.inc: GrassNotePs (the terrain PS by its code hash), GrassAfterDraw (after a terrain draw whose t1..t3 include a
  grass texture: the mask PS replayed: depth EQUAL, mask target only), GrassBeforeSun (before the game's sun draw:
  view 38 blends green into the albedo where the mask is; a log line every 900 frames: terrain draws / with grass).
- Param Grass (261, MATERIALS adv list, red dot); view 38 "grass: the lawns found (green)". Builds; the game was
  closed: installed. Backups src/*_v196o.*.bak, NewLook_v196o.asi.bak.
- In game (user): view 38 not in the U list (the list is grouped: menu.inc kViewList). Log: the terrain shader found,
  the mask shader ready (the signature matched).

## 1.97b: view 38 in the U list (surfaces), the grass log line every 20 s (also with no grass seen)
- In game (user): view 38 showed nothing; log: 25577 terrain draws, 0 with grass. Two Shift+X picks on a lawn: its
  shader is d89be45b33ada3f2 (the same terrain shader without the puddle / planar reflection / ambient-spec parts:
  TEXCOORD0..6 only, Tonemap at t10), mask d915b7a25b36abc8, Tiling1..3 all a2b6bb46a43d55e5.

## 1.97c: terrain shaders found by reflection
- GrassNotePs: any PS with textures MaskTextureSampler + Tiling1..3TextureSampler and a cbuffer variable
  maskTilingRatios (slots and offset read); up to 32 variants. GrassMaskFor: each variant's mask PS generated from its
  input signature (TEXCOORD0.xy the mask's uv; the tiling read from that cbuffer at its offset), checked register for
  register. Builds; the game was closed: installed. Backups src/*_v197b.*.bak, NewLook_v197b.asi.bak.
- In game (1.97c log): 32 terrain variants found (the table's size: more there); the mask shaders built and matched
  (6, 8, 11 inputs); 240 terrain draws, 57 with grass in the first seconds; but the mask was remade several times a
  frame (512^2, 1024^2, 2560x1440): the terrain is drawn into reflections / maps too.

## 1.97d: the main G-buffer only, 128 terrain variants
- GrassAfterDraw: only when one of the bound targets is the G-buffer's normal (g_air.normal's resource). Table 128.
- Builds; the game was closed: installed. Backups src/*_v197c.*.bak, NewLook_v197c.asi.bak.
- In game (1.97d): the mask is made (~70 grass terrain draws a frame: 96132 in 20 s), 38 variants found, but view 38
  still showed nothing.

## 1.97e: the view at the main sun draw
- GrassBeforeSun ran at the frame's first sun draw (a reflection's / map's, before the main G-buffer is done): it set
  g_grassSunFrame and returned (no mask yet), the main one was skipped. Now: the mask made this frame + MainTarget.
- Builds. Backups src/*_v197d.*.bak, NewLook_v197d.asi.bak. Game running: NewLook_v197e_pending.asi, wait-and-copy.
- In game (1.97e): view 38 works: the lawns green, exact to their edges; but some triangles of the lawn show through
  paving / kerbs drawn over it later (the lawn's mesh goes on under them).

## 1.97f: the mask checked against the final depth
- View 38: the mask's depth (y) against the game's depth at the sun draw (g_air.depth): another surface drawn over the
  lawn later -> not grass (relative 2e-5). The same test is for the scatter of stage 2.
- Builds. Backups src/*_v197e.*.bak, NewLook_v197e.asi.bak. Game running: NewLook_v197f_pending.asi, wait-and-copy.
- User 2026-10-26: "всё идеально" (view 38 with the final-depth check).

## 1.97g: grass stage 2, the first blades
- grass.inc: at the main G-buffer's terrain draw (GrassNoteGb), once a frame, keep:
  - its 4 RTVs and the DSV (held until the sun draw);
  - its depth test, copied with depth writes on and the stencil off (the lawn's stencil is kept);
  - ViewProjectionModified from its VS cbuffer (WeCbNow). For this, constant-buffer copies are now on whenever Grass is
    on (worldedit.inc WeFrame).
- Before the sun draw, GrassDraw does two passes:
  - Map: a point for every other screen pixel. Each point is checked against the mask and the final depth, put back
    into the world (CPU 3x3 inverse of the view rows) and written to a 512² top-down map. The map has 4 targets:
    A = (height, 1, grass share), then the ground's o1, o3 and o2. GenerateMips fills the holes (value / A.y at the
    first mip that has data, up to mip 4).
  - Blades: a world-fixed grid of clumps round the eye, N² instances × 27 vertices (3 blades × 3 triangles), all built
    in the VS. A clump stands on the map's height and is kept with a probability equal to the grass share. Its albedo,
    baked light and o2 are the ground's, darker at the root. It has a two-sided normal bent to the up, wind sway, and a
    height fade over the last 35% of the range. Drawn into the G-buffer and the depth with the game's depth test, so
    the game's lighting and shadows treat it as the ground.
- New params (red dot): 262 GrassDist (18 m), 263 GrassDensity (1: 0.16 m spacing), 264 GrassHeight (1).
- Profiler: PR_GRASS "grass" (also in the bench list).
- The log line every 20 s now gives the clumps, whether the view was read and whether the G-buffer is known.
- fxc checks all four entries. Builds. Backups: src/*_v197f.*.bak, NewLook_v197f.asi.bak. Installed at 03:12 (game closed).
- User (1.97g screenshots): the blades work. Three problems:
  - "растёт немного криво": the grass runs past the lawn onto the kerbs and paving by up to ~1 m.
  - "дальность слишком низкая": the far part of a lawn is bare. The 18 m range is measured from the camera, which
    is high up. At 40 m with density 3 the grid hit its 600 cap, and the range was cut to ~28 m without saying so.
  - "отражения поверх травы": reflections show on the blades.

## 1.97h: the blades' feet checked on the screen, rings, matte blades
- Spill: the map's coarse mips (hole filling) spread the lawn a metre past its kerbs. Each blade's foot is now
  projected to the screen:
  - If the surface seen there is the foot's own (depth within 0.2 m + 1.5%), it must be lawn there (mask plus the
    final-depth check), otherwise the blade is dropped.
  - If the foot is hidden or off the screen, only map mips 0-1 are trusted.
  - The blade VS now also reads the mask (t4) and the depth (t5).
- Range: rings.
  - Ring 0 reaches 10 m at full density. Each next ring reaches twice as far with clumps twice as far apart, the same
    N² instances each (N capped at 400), and blades 1.6× wider per ring.
  - Neighbouring rings hand over by a complementary dither across the last fifth of the inner ring. Each ring has
    its own hashes.
  - The last 25% of the range shrinks the blades.
  - GrassDist: default 30, maximum 100, step 5. The map spans 2(R+1).
- Reflections: the blades' o2 (specular colour) is the ground's × 0.15, and o0.w stays 0. Not yet confirmed that
  this is the cause.
- Random lean: 0.9 → 0.5, capped at 0.8.
- The "mod GPU" sum now includes PR_GRASS.
- fxc checks; the build passes. Backups: src/*_v197g.*.bak, NewLook_v197g.asi.bak. Installed at 03:20 (game closed).
- User (1.97h): "уже лучше". Still:
  - too few blades, and it thins out strongly with distance;
  - it does not sit well in the world: the roots are dark and the shine is too strong;
  - it still turns up outside lawns in places.
- Log: PR_GRASS 0.57-0.89 ms at 142k clumps (40 m, density 3, 3 rings).

## 1.97i: blades matte, more blades, lighter roots
- The shine: the lighting reads o0.w as the gloss code, with power = 2^(11(1 - w)), so 1 is rough and 0 is a mirror.
  The blades wrote 0. Now:
  - the scatter reads o0 too (GrassGbSrv(0), t5);
  - map A.w holds the ground's o0.w;
  - the blades write that value, averaged like the other channels.
- More blades: 5 per clump in ring 0 (3 triangles each). Further rings have 8, 12 and 16 blades of one triangle each.
  New cbuffer row LB = (blades, vertices per blade); the ring hashes move to l×128.
- Roots: the albedo now goes 0.88→1.08 from root to tip, AO 0.75→1, baked light 0.85→1 (were 0.72/0.4/0.55).
- Outside the lawns: a hidden or off-screen foot is now kept only on map mip 0.
- fxc checks; the build passes. Backups: *_v197h. Installed at 03:26.
- User (1.97i): "стало лучше". Two problems left:
  - the lighting on the blades shimmers badly when the camera moves ("как дискотека");
  - more density wanted.

## 1.97j: steady blades, denser
- Shimmer, two causes fixed:
  1. The blade normal was flipped toward the camera, so it flipped as the camera moved. Each blade's side is now
     fixed by a hash, and the normal is face × 0.4 + up.
  2. The colours came from one map texel, which holds whichever screen pixel was written there last, a different one
     each frame. Albedo, baked light, o2 and gloss now come from mip 2-4, about half a metre around, divided by that
     level's A.y.
- Density:
  - 7 blades per clump near; then 12, 18 and 24 one-triangle blades in the further rings;
  - blades 1.2-2.4 cm wide;
  - GrassDensity default 1.5, maximum 6.
  - Hash stride: 7 per blade, 256 per ring.
- Builds. Backups: *_v197i. The game was running: staged as NewLook_v197j_pending.asi, with a wait-and-copy loop.
- 1.97j installed at 03:32 by the wait-and-copy loop.
- User (1.97j): lighting "куда лучше", but it switches in squares. Also: no puddles on grass and soil at all ("впитывается").

## 1.97k: filtered ground colours; lawns soak the rain up
- Squares: the colours were Loaded from one mip-2..4 texel, so 0.5-2.5 m squares showed, and they changed as the map's
  corner moved by one texel each frame. Now:
  - a linear-filtered SampleLevel at the clamped level (sampler g_grassSmp at VS s0, saved and restored);
  - the map's corner moves in 16-texel steps.
- Puddles off on lawns:
  - The mask's x is now at least 0.004 on every pixel of a lawn's draw (its soil too); the grass share still uses
    the 0.02 threshold.
  - The blades write the mask as a fifth target, x = 1 and y = their depth, so a blade pixel passes the final-depth
    test. Their feet check reads g_grassMaskB, a copy made just before.
  - The mask is bound at t85 (GrassSoftBind) at the sun draw and in WetGlossPass.
  - NewLook.hlsl: SoftGroundPx / SoftGround (mask x > 0.002 and its depth = this pixel's) zero wet and puddle in
    GlossFix, PS_SSRApply, SsrRay and debug view 27.
  - Grass off: the mask is not made, so puddles are as before.
- fxc: all 35 NewLook entries and the blade VS/PS compile. Builds. Backups: *_v197j (plus NewLook.hlsl and
  gamewet.inc). Installed asi + hlsl at 03:42.
- User (1.97k): puddles are still drawn on the lawns. Grass and the car overlap a little oddly (bare spots behind it,
  something at the roof edge). Wanted: more variety (taller and shorter patches); ideally the grass parts or is pressed
  down by the car.

## 1.97l: t85 bound for the reflections, patches, the car presses the grass
- Puddles: the SSR passes (PS_SSR / SsrRay and PS_SSRApply, newlook.cpp) did not have t85 bound. GrassSoftBind is now
  called right before both Replays (forward-declared in newlook.cpp).
- Holes behind the car: a foot hidden by something more than 0.5 m nearer (a car, a post) may use map mips up to 2.
  Off-screen feet: mip 0 only, as before.
- Variety: smooth value noise VN over the foot's xz, 4.5 m (65%) plus 1.4 m (35%), smoothstepped, scales the height
  0.45-1.65×. 4% of clumps are tall tufts (×1.7).
- The car: cbuffer rows CR0 (the place, on) and CR1 (side and forward axes, flat, unit) from g_playerMat (rain.inc).
  - The forward axis (row 0 or 2) is learnt from the car's motion: whichever axis it moves along at least 1.5× more,
    logged when it changes. Until then row 2.
  - A 2.1 × 4.6 m box with a signed distance: within 0.7 m of it the lean turns away from it (×1.3, k²). Under it the
    blades are pressed down to 25% height. Only within ±2.5 m in height.
- fxc checks; the build passes. Backups: *_v197k. Installed at 03:49.
- User (1.97l):
  - "трава будто бы прозрачная": the car shows through blades drawn in front of it (dark silhouette, its exhausts);
  - puddles are still on the lawns (night rain);
  - grass grows round the car on paving where there is no lawn (view 38 shows the blades there).

## 1.97m: the blades write the lawn's stencil; lawns matte in the rain; the map knows non-lawn ground
- Show-through: the blades did not write the stencil. Car pixels they covered kept the car's stencil, and a car pass
  of the game's (by the stencil) drew the car over them. Now:
  - g_grassDsDraw writes the terrain draw's stencil ref (REPLACE, ALWAYS, front and back);
  - the terrain DS's stencil setup is logged once ("grass: the terrain's stencil: ...").
- Puddles and shine: in the rain the game's own wet gloss stayed on the lawns, and the blades copy the ground's o0.w.
  GlossFix now returns (0, 0.9) on soft ground, so the gloss code is 0.9 (rough) before the scatter reads it.
- Grass on paving behind the car: the map could not tell paving from ground it had not seen. Now:
  - The scatter also writes other visible up-facing ground (normal y > 0.7) as "seen, not lawn".
  - A = (height·lawn, seen, lawn, gloss·lawn); D.w = the grass share; the lawn's values are divided by A.z.
  - The blades use the first level with anything seen. They are dropped where no lawn is there. A blade whose foot is
    not seen and that uses a coarse level needs lawn on at least 75% of the ground seen there.
  - Blade o2.w = 1.
- fxc checks (map, blades, WetGloss); the build passes. Backups: *_v197l (+ hlsl). Installed asi + hlsl at 04:02.
- User (1.97m): "всё осталось также". The main thing: puddles off on the lawns we draw grass on.
- Log: the terrain's stencil is on (ALWAYS, REPLACE, ref 144), so the blades now write 144. The "wet shader" lines
  show the terrain shaders (Mask/Tiling samplers) are the game's own wet shaders.

## 1.97n: the game's own puddles off on lawn draws
- The puddles on the lawns were the game's own. Its terrain shaders read puddleMapSampler (gamewet.inc PuddleNote):
  the map darkens, flattens, glosses and mixes in the planar reflection. NewLook's wetness exclusions never applied.
- gamewet.inc GameWetBefore: a lawn's draw (GrassDryDraw in grass.inc: a TerrPs shader with a grass texture bound in
  one of its layers, Grass on) gets g_puddleDry (alpha 0) for its puddle map, whatever GameWetness is. The map is put
  back after the draw as before.
- Builds. Backups: *_v197m. Installed at 04:08.
- Still open: the car showing through the blades (1.97m's stencil did not fix it, per the user). Cause unknown.

## 1.97o: lawns found by the world map too; diagnostics in view 31
- 1.97n did not help: the user's view 31 still showed NewLook's own puddles (small mirrors and big matte) on the lawns.
  Those come from Wetness in PS_SSR / PS_SSRApply. The screen test (SoftGround: the t85 mask plus a depth match) did
  not catch them. The cause is not known yet: either the mask was not bound or the depths did not match.
- A second test that does not depend on depth: SoftGroundW(world) reads the grass map A (g_gm[0], t86) from above.
  - Its place is in a one-element buffer at t87: corner x, z, 1/extent, on. GrassDraw writes it after GenerateMips
    (g_grassMapFrame).
  - It samples level 2 bilinearly with Loads. The lawn share z/y goes through smoothstep 0.45..0.7.
  - The height gate is -0.5..+1.3 m over the map's ground height (a.x/a.z), which takes in the blades.
  - Used in SsrRay, PS_SSRApply and GlossFix as max(screen test, map test).
- GrassSoftBind binds t85..t87 when Grass is on and the mask or map is from this frame or the last one. It used to need
  this frame exactly.
- Diagnostics:
  - Every 20 s the log has the line "the rain's lawns bound N times: X with no mask, Y with no map".
  - In view 31 (wetness and puddles), lawns show green where the screen test finds them, red where the map test does,
    and yellow where both do.
- Builds; all 35 shader entries compile with fxc. Backups: *_v197n, NewLook_v197n_installed.hlsl.bak. Installed at 04:25.

## 1.97p: the lawn screen test fixed; the grass map kept over frames; smooth ring handover
- 1.97o's view 31 showed red only (the map test), never green. The log showed the mask bound every time, so the screen
  test's depth match was what failed. SoftGround compared the mask at int(uv*size) with the depth sampled at uv, which
  could be the next pixel. On ground seen at a slant the depth differs from pixel to pixel. It now Loads the depth at
  that same pixel.
- PS_SSRApply: vis *= 1 - lawn, so lawns and blades reflect nothing. The user saw a puddle "through the grass": the
  half-size reflections of a puddle next to the lawn spilt onto the blades.
- The grass map is kept over frames (blades jumping; their light switching in soft squares as the camera moved). Each
  frame's map used to hold only what the screen showed that frame.
  - The scatter now writes g_gmC (no mips).
  - psKeep (vsFull, a full-screen triangle) writes g_gm = g_gmC + g_gmP*0.8, with g_gm and g_gmP swapped each frame.
  - The previous map is read moved by the corner's texel offset (LB.zw, cb[54..55]). It is reset (1e5) after a gap of
    more than 1 frame or when the extent changes.
  - The PS b0 constant buffer is now saved and restored around GrassDraw.
- Ring handover: clumps grow in and shrink out over 0.3 of the band around their own random distance. They used to
  pop on and off by a dither. The grass share test is soft too: shK = saturate((share - h)*8) scales the height.
- The blades' foot check read g_air.depth while the same texture might be bound as the DSV the blades write. D3D drops
  such an SRV, so the check read 0 and "seen" was never true. GrassFeetDepth copies the depth (CopyResource into an
  SRV-only texture of the same format) when the resources are the same. It logs once which case applies.
- Builds; the grass shaders and all 35 NewLook entries compile with fxc. Backups: *_v197o. Installed at 04:39.

## 1.98a: sharp reflections' detail rebuilt at full size (the optimisation, step 1)
- Why: below 100 % reflection resolution the reflections were mush. The reduced target held colours, and they were
  stretched to the screen (a depth-aware 4x4 upsample in PS_SSRApply). What a puddle or the paint mirrors lost its
  detail for good.
- Approach (as Frostbite's SSR: trace reduced, resolve full): keep where each ray hit and stretch those places, not the
  colours. On a flat mirror the places move smoothly from pixel to pixel; the colour is read from the full-size frame.
  - PS_SSR has a third target, g_ssrHit (R32G32B32A32F, reduced size): the hit uv, the start distance, and
    floor(mip*64) + conf*0.99. w = -1 means no sharp hit: blurred (mip >= 1), sky, or past a car's underside.
  - PS_SSRSharp (new, full size, before the apply) writes g_ssrDet (R16G16B16A16F, signed):
    - it takes the 4 nearest hits on the same surface (bilinear x same-distance weight) and blends their uv;
    - it reads the frame there (tScene, lerped to tRefl by mip) and subtracts the 4 hits' own reads: the detail the
      reduced target missed;
    - none when a same-surface neighbour has no sharp hit, or when the hits lie more than 4..6 reduced texels apart (an
      edge in the mirrored picture). New bright spots are clamped to 3x the neighbours' brightest.
  - PS_SSRApply: r += tSsrDet at its pixel (unbound: 0), so with it off it is exactly 1.97p.
- The setting ReflectionSharp (265, "Sharp detail at full size", default on) is in REFLECTIONS (simple and advanced)
  and has the red dot. It acts only when the reflection resolution is under 100 %.
- Not yet: the per-frame rotating sample position inside a reduced texel (temporal super-resolution). That comes next
  if needed.
- Builds; all 36 NewLook entries compile with fxc (PS_SSRSharp's early return inside the unrolled loop failed
  validation: replaced by a flag). Backups: *_v197p. The game was running: staged NewLook_v198a_pending.*, with a
  background copy when the game closes. Installed at 12:53.
- User test (1.98a, night rain, 5120x1440): at 50 % with the detail on, FPS 46.9, mod GPU 13.24 ms; at 100 % without
  it, FPS 44.3, 13.59 ms. Only ~0.35 ms apart, and the detail flickers.
  - Why so little: the ray pass was 1.42 ms at 70 % (timing log), so the reflections' resolution is a small lever.
    The mod's cost is spread over full-size passes: sun ~2.4, grass ~2.4, air ~2.6 (with snap and reflections),
    half-res AO / bounce ~1.6, and the lamps at night.
  - ReflectionSharp default set to 0 (source only, with the next build). Its flicker comes from the jittered hits; a
    fix would need the temporal rotation. Shelved (TODO).

## 1.98b: the pass profile (Ctrl+Shift+B), Grass off by default, cheaper clouds at night (the optimisation, step 1)
- Why: the user plays at 5120x1440 (RTX 3080) at about 40 FPS. The goal is NewLook's whole cost down by 40-50 %. The
  quick bench's per-section figures wobble by 2-3 ms, so they cannot pick the targets. The timestamps can.
- The pass profile (bench.inc, Pp*): Ctrl+Shift+B, about 3 min, hands off; B stops it.
  - Scenes: day and night (the game's clock set as the quick bench sets it, our sun path held), else "now".
  - Windows: a reference (everything as set), the mod off, then each setting that is on switched off in turn, with a
    reference after each. Settle 0.5 s (1.5 s after the lamps, 1 s after the mod back on), then 1 s measured.
    - Per pass: the mean of its timestamps.
    - The GPU frame span (the menu's overlay taken out): the median.
    - The CPU's wait in Present: GPU-bound or not (* in the report).
  - Settings (kPpFx): sun shadows, soft sun, contact, AO, sky occlusion, bounce, haze, shafts, sun glow, reflections,
    wet ground, car paint, puddles, our sky, grading, relief, both parallaxes, the lighting model, grass. At night also
    headlight beams, traffic lights, the lamps' glow, lamps on every post, their screen-space shadows, their shadow
    maps, the lamps (the dearest last).
  - A setting held off stays off after the weather (PpHold after SecEnforce: the weather drives the haze, the puddles,
    the wet ground).
  - Its cost: the references round it minus its window. When the reference after differs from the one before by over
    max(0.3 ms, 8 %) (caches refilling), the one before alone is used. Reported in our passes (with the five parts that
    change most) and in the whole frame (which also holds the costs inside the game's own draws).
  - Report: scripts\NewLook_profile.txt. Per scene: the frame, the game alone, NewLook's cost split into its own
    passes and the rest; our passes with no overlaps, most first, with % of the frame; the game's two timed passes
    (its sun light, the shadow maps) with the mod on and off; each setting's saving; every window's raw figures. The
    log gets "pass profile:" lines.
- New profiler slots: PR_TILES (in half-res: the camera record, the lamps' fix and tiles), PR_AO (in half-res: PS_Half
  with the AO blur), PR_APPLY (in air: the reflections onto the frame), PR_AIRPS (in air: PS_Air itself), PR_WETGLOSS
  (the two full-screen wet gloss passes before the game's lighting; untimed until now).
- ModPassMs (kModPass) sums the mod's passes once each, for the overlay, the quick bench and the profile. The quick bench
  had counted the sun shadow mask twice (it sits inside half-res), so its "mod passes" were inflated by the mask. The
  overlay now also counts the wet gloss.
- Grass (261) is off by default (the user: costly, made on a whim; put aside). The user's ini already had Grass=0.
- ReflectionSharp (265) is off by default (decided after the 1.98a test; built now).
- Clouds at night (the user: once it is dark the clouds hardly show):
  - SkyFill: the quality (SK4.w) scaled by 1 - night; the faster march (SK12.y) at least 1 past half of the night and
    2 past 85 % (the user has SkyFast 2 already). The probe is unchanged.
  - The march: no "look up" sample for the sky's light at night (SK9.y >= 0.8; ambV held at 0.8). That is one density
    fetch less per step inside a cloud.
  - The cloud shadow map is drawn every 4th frame past 70 % night (was every other frame).
- Noticed while placing the marks: the game's own sun light draw (PR_GAMESUN) still runs in full, and our sun pass
  draws after it. To check in the profile: if ours covers it everywhere, it could be skipped.
- Checks: the sky's 4 entries compile with fxc (ps_4_0); NewLook.hlsl unchanged. Builds. Backups: *_v198a. The game was
  closed: installed at 13:27 (asi only).
- User's profile (1.98b, 2026-10-26 13:39; screen 2560x1440 this time, RTX 3080, WEATHER off, ReflectionScale 100,
  LampResolution full, LampShadowMaps off):
  - Day: the frame 12.5 ms; the game alone 5.0 (not GPU-bound); NewLook ~7.5, of it 6.55 in its passes. Sun 1.48,
    half-res pass 1.33, reflections' rays 1.27, sun shadow mask 0.60, reflections onto the frame 0.43, the air 0.43,
    grading 0.38, clouds 0.25, snapshot 0.24.
  - Night: the frame 16.4; NewLook ~11.2, of it 10.1 in its passes. Lamps 2.97, sun 1.62, rays 1.28, half-res pass
    1.09, mask 0.65, camera record + tiles 0.52, snapshot 0.51, apply 0.45, air 0.44, grading 0.34, clouds 0.15.
  - The clouds are small (0.25 by day, 0.15 at night after 1.98b). The quick bench's 4.3 ms for SKY at night was noise.
  - The per-setting figures do not hold: the same "everything as set" moved between 5.9 and 8.1 ms in our passes from
    one window to the next (+-1.1 by day, +-1.5 at night), mostly in the sun pass, while settings change it by tenths.
    Many showed "off costs more" by 1-2 ms in the sun pass (AO, sky occlusion, bounce, wet ground). Cause not known
    (the view, the clocks, transients after a setting comes back).
  - Robust: reflections ~2 ms all told (rays 1.23 + apply 0.42 + some of the sun pass), the lamps ~3.5 at night (their
    pass 3.4 + tiles 0.5), the mask 0.6 (our maps), grading 0.38, the haze's share of the air 0.3, the lamps' glow 0.33.

## 1.98c: the pass profile as A / B in alternating blocks of frames
- Why: 1.98b's windows of a second, one after another, were swamped by the drift (above).
- Each setting (and the mod) is switched off and on every 8 frames. The first 3 of each block are left out (histories,
  caches); it runs until each side has 60 frames (or 6 s), then waits 7 frames for the last figures.
- Every profiled frame carries its state: ProfFrame::tag, set from g_pfTag when the frame's queries open (after
  Present; PpTick sets it before). It is read back with the frame 5 later (g_pfTagRead, seen by BenchSample).
- Per side: each pass's mean, the frame span's median; the uncertainty of "as set minus off" from the frames' spread
  (standard error) for our passes and for the frame.
- The breakdown "everything as set" now pools all the as-set frames of the scene: each part's mean, its spread from
  frame to frame (sd) and its most in one frame (to see spikes).
- The report and the log lines changed to match. It flickers while it runs (settings flip every 8 frames).
- Builds. Backups: *_v198b. The game was running: staged NewLook_v198c_pending.asi with a background copy when it
  closes.
- Installed at 13:51 (the game closed).
- User's profile (1.98c, 14:00; 2560x1440, the camera held still by DroneCam's free camera; the menu open):
  the uncertainties are now +-0.1..0.2 ms.
  - Day: NewLook 7.18 +-0.17 ms (the game alone 5.27), 6.83 of it in its passes. Settings: reflections 1.85 (rays 1.22,
    apply 0.43), relief 1.12 (all in the sun pass), bounce 0.75, sky occlusion 0.45 (half-res pass), our sky 0.40 in
    our passes / 0.70 in the frame, grading 0.38. Our maps: the mask +0.57, the sun pass -0.56 (they replace its own
    filter). AO, haze, shafts, glow, soft sun, puddles, wet ground, car paint, parallax, the lighting model: each ~0.
  - Night: NewLook 11.38 +-0.25 (the game alone 5.49). The lamps 5.22 (their pass 4.02 at full size, of it the
    screen-space shadows 1.22; tiles 0.51; their glow in the air 0.32), reflections 1.77 (frame 2.52), bounce 0.79,
    relief 0.60, grading 0.45, sky occlusion 0.39, AO 0.29, the lamps' glow 0.25. Our sky: -0.04 in our passes but
    +1.20 +-0.14 in the frame: something it drives outside our timed passes (to find: 1.98d's sky items).
  - The sun pass varies from frame to frame (sd 0.8, up to 4.3 ms; mean 1.5). Every pass has rare frames 2-5x its mean.
  - The user's LampResolution is 0 (full); its default is 1 (half: the strongest lamp's highlight redrawn at full size
    in the sun pass, the rest upsampled by distance). Half would save most of the lamps' 4 ms. Asked why full.

## 1.98d: Relief's sun march only where the sun is; the profile: the sky's parts, the lamps' resolution, frame states
- Relief (PS_Sun, 1.12 ms by day, 0.60 at night): its 12-step march towards the sun (24 reads a pixel) now only where
  its result shows: ndlN > 0, gNew > 0.004 (not in the sun's shadow), sw > 0.002 (our sun up). relief.x multiplies
  contact, which acts only through sunNew (x gNew x sw) and shadowAmt (x gNew, ndlN, sw); so the picture is unchanged.
  Its sky part (4 x 5 steps) stays.
- The pass profile:
  - PpFx has alt / useAlt (an item against another value, not the setting's off) and slow (blocks of 90 frames, 30 left
    out, on / off / on / off: for a switch that remakes targets).
  - New items: the sky's parts via SkyTest (1 no cloud march, 2 no cloud shadow map, 3 no probe, 4 the game's
    reflections untinted, 5 the game's sky shader), our night off, no stars, no cloud shadows on the ground. At night:
    the lamps at the other resolution (slow: EnsureLampLT remakes its 3 targets at a size change, and a failed make
    turns the lamps off for good, so not every 8 frames).
  - ProfFrame::flags: the frame's states (1 the sun shadow mask missing, 2 no half-res pass, 4 the lamp tiles not
    ready), set where the sun pass's constants are written, read back with the frame (g_pfFlagsRead). The report lists
    the as-set frames by state with their sun pass, our passes and frame: is a missing mask behind the sun pass's dear
    frames.
- fxc: all 36 entries clean (fxall.sh in the scratchpad). Builds. Backups *_v198c (+ NewLook_v198c_installed.hlsl.bak).
  The game was running: staged NewLook_v198d_pending.asi / .hlsl with a background copy when it closes.
- User (14:16, still 1.98c: the game had not been closed, so 1.98d was not in): LampResolution full because half lost
  too much: next to a wall lamp, the fixture and window frames in 2x2 blocks and noise. In the menu: half 70 FPS /
  13.4 ms, full 61 FPS / 17.2 ms. Cause: the near lamp's screen shadow (its noise) and its light on small shapes made at
  half size, then stretched by distance alone (no normals).

## 1.98e: lamps at half size, split: the pixel's strongest lamp whole at full size; a fix for the sun mask's flag
- LampResolution 1 (half) now splits:
  - PS_Lamps (half) leaves out the texel's strongest lamp's whole light (LampShade's gBestC x its shadow), not only its
    highlight. t42 holds (index + 1, zone factor (< 0: it had the screen shadow ray), its shadow, distance).
  - PS_Sun (full) computes that lamp per pixel: LampOne (was LampSpecOne: now the diffuse too, or the highlight alone)
    x zone factor x its shadow at full size (LampVis if the half pass cast one, the soft map shadow with the maps on).
  - The rest: LampRestAt, from the 4 nearest half texels with the same strongest lamp as the best of them; weights:
    bilinear x on this pixel's plane (each texel's point from its ray and distance) x a like normal (the G-buffer's,
    read where the lamp pass read it).
  - None of the 4 on this surface (conf < 0.05: thin things, 1 px wide): the full LampShade for that pixel. PS_Sun
    keeps one LampShade call (also the no-lamp-pass case) and one LampOne call (the full-size mode's highlight too).
  - The snapshot (bounce source) also takes the strongest lamp's diffuse out (x its half-size shadow from t42.z);
    t42 is bound there now.
  - LampResolution 0 (full) is as before.
- Fix: PS_Sun read "our sun mask bound" from P10.z, but the lamps write their target's width there (P10.zw) whenever
  they are on: in a frame without the mask it read an unbound t58 (0: everything in sun shadow). The flag is P14.w now.
- fxc: all 36 entries clean. Builds. PS_Sun 9902 asm lines (ps_5_0). Backups *_v198d (NewLook_v198d.asi.bak from the
  1.98d pending copy). The game was running: stopped the 1.98d copy task, staged NewLook_v198e_pending.asi / .hlsl
  with a new background copy when it closes.
- Not measured yet. To check: LampResolution half against full at the same lamp (the fixture, window frames, the
  shadow's grain), and the pass profile (lamps: the other resolution).
- 1.98e installed 14:37 (the game closed).
- User (1.98e, 14:47; the street of the lamp screenshots, 2560x1440): half 68-69 FPS against full 60-61, "the quality
  hardly drops, seen only on small details: a good optimisation". The pass profile:
  - Day: NewLook 6.47 +-0.21 ms (the game 5.69). Reflections 1.72, bounce 1.14 (of it 0.81 in the sun pass!), relief
    0.58 (the sun pass), our maps 0.48, grading 0.46, sky occlusion 0.31 (0.55 in its pass), clouds' march 0.28; the
    game's sky shader replaced by ours: +0.79 in the frame (0.28 in our passes).
  - Night: NewLook 10.23 +-0.25 (1.98c full: 11.38). Lamps 3.37 (their pass 0.90, the sun pass +1.38, tiles 0.49, the
    air's glow 0.34, the snapshot 0.27); at full res 2.50 more. Relief 1.44 (!, the sun pass; 0.60 in 1.98c), reflections
    1.67, bounce 1.14 (0.81 in the sun pass again), the lamps' screen shadows 0.53 (0.22 of it at full size), grading
    0.39, our maps 0.39 (+0.90 in the frame), stars 0.28. Our sky in the game's sky draw: +1.0 in the frame.
  - Every as-set frame "normal" (the mask, the half-res pass, the tiles there): the sun pass's spread (sd 0.85, up to
    9 ms) is not those states.

## 1.98f: the lamp tiles' depth range in blocks; tests for the profile (relief's parts, the split's parts, bounce)
- PS_Tiles read all 1024 depths of its 32 x 32 tile in one thread, one after another (80 x 45 threads at 1440p): the
  reads' latency. Now PS_TileZ first: one pixel per 8 x 8 block (64 reads unrolled, many pixels): nearest, furthest
  distance, sky in; RGBA32F at the tiles' size x 4 (t90). PS_Tiles reads its 4 x 4 of them. The same distances
  (the same rays: t00 + Xf * px), so the cut is as exact as before.
- PS_Tiles' lamp loop: 8 lamps at a time, their 16 reads first (each read waited for the last).
- Fix: with LampTileDepth off, dmax stayed 0 and the glow's tiles (gEnd = min(dmax, 300)) dropped every lamp past 2 radii.
- PerfTest (param 266, cb P34.x, PerfT() in the shader; out before a release, as SkyTest): 1 relief's sky part off,
  2 its sun part off, 3 the split without its full-size fallback, 4 the split's rest by distance alone (LampTexAt),
  5 no strongest lamp at full size, 6 no tGI fetch in the sun pass. Profile items for each (3..5 at night).
- Shaders 37 (PS_TileZ). Backups *_v198e (+ NewLook_v198e_installed.hlsl.bak).
- fxc: all 37 entries clean. Builds. Installed 14:58 (the game closed).
- User's profile (1.98f, 15:07, the same street):
  - Night: NewLook 9.31 +-0.20 ms (1.98e 10.23). Tiles 0.12 (0.52 before: PS_TileZ). Relief 1.18, of it the sky part
    1.26 (!) and the sun part 0.50 (the moon). The split's strongest lamp at full size 0.55, its plane / normal-aware
    upsample 0.27, its fallback 0.14 +-0.17 (not seen). Lamps' screen shadows 0.78 (0.52 at full size). Bounce fetch
    in the sun pass 0.12 +-0.12: 1.98e's 0.81 was not it.
  - Day: NewLook 6.58 +-0.15. Reflections 1.69, relief's sky part 0.84 (sun part 0.14), sky occlusion 0.70.
  - Our sky: +0.97 (day) / +1.17 (night) in the frame, 0.28 / 0.17 of it in our passes; SkyTest 5 (the game's sky
    shader) +0.64 / +0.75 in the frame, SkyTest 1 (no march) +0.76 / +0.90. Our timed sky draw is 0.01: the cost is
    elsewhere (other draws with our sky shader? the cloud pass run more than once a frame, targets remade?).
  - Its log: the CPU's frame 15.6 ms, "ours round the game's draws" 4-5 ms, the game's own 1.8, Present waits 6-7
    (GPU-bound); "resources made" 0.17 ms every frame.
- User: the traffic takes 10-20 FPS from 80 (it is off for the benchmarks); to find out what of it costs.

## 1.98g: relief's reads together; our CPU's parts in the log; our sky shader's binds and draws counted
- Relief (PS_Sun): both marches read one step at a time, the normal after the depth's test (RelNormal: [loop] with
  breaks): each read waited for the last. Now RelNormalR (ProjSetup / ProjAt: a ray set up once) reads depth and normal
  together; the sun's 12 steps in 2 batches of 6, the sky's 4 directions in a loop, each direction's 5 steps together.
  The same results (the breaks as an "alive" flag, as LampVis since 1.96m).
- hitch.inc: HsScope parts of "ours round them", logged every 10 s as "cpu, ours: ...": our passes at the game's sun
  draw, the sky (SkyBeforeDraw), our sun-shadow casters (SsAfterDraw), lamp shadow maps (LsAfterDraw), car lights
  (CarAfterDraw), rain, grade; the game's draws a frame; our sky shader's binds, its draws, the cloud passes a frame and
  the cloud targets remade. For the traffic: the same lines with it on and off.
- SkyTest 6 (and a profile item): our sky shader on the frame's first sky bind only (the other binds get the game's).
- fxc: all 37 entries clean (PS_Sun 10141 asm lines, ps_5_0; 9902 at 1.98e). Builds. Installed 15:17 (the game closed).
- User's profile (1.98g, 15:23, the same street): night ~8.3 ms (as set minus the game alone; 1.98e ~9.9), day ~6.2.
  Relief at night 0.46 (1.18 at 1.98f; its sky part 0.12 from 1.26). "Ours on the first sky draw only" (SkyTest 6):
  -0.41 ms by day, -0.58 at night in the frame.
- Its log (1.98g's "cpu," line): our sky shader bound 3 times a frame (8 draws), the cloud passes 3 a frame, the cloud
  targets made ~2500 / 10 s = each bind (the views' sizes differ): the main view's clouds never had a last frame to blend.
  Our sun-shadow casters (SsAfterDraw) 1.7-2.4 ms of CPU a frame, the most of ours; the frame GPU-bound (Present waits).
- Traffic (the user's DroneCam F3, by day): off 15:34:00-15:35:10 FPS 83-85, GPU frame 11.2-11.6 ms, mod GPU 5.6-5.9,
  the game's draws ~8150-8210; on 15:36:10-15:37:00 FPS 75-78, GPU frame 12.2-12.8, mod GPU 5.4-5.7, draws ~8720-8980.
  +1.1-1.3 ms on the GPU, none of it in our timed passes; our CPU parts the same (casters 1.7). By day (lamps 0.00): the
  headlights as lamps not in it.

## 1.98h: the sky's views apart; the frame map
- sky.inc: CloudSet: a set of cloud targets (pictures, march, viewProjection) per view: [0] the main one (the first sky
  draw a frame of the game's picture's size, g_rtW x g_rtH; none of that size last frame: each as the main one, as
  before, logged), [1] [2] the others' (found by size, else the longest unused). Nothing made anew each bind; the main
  view's clouds blend with its last frame (they never did: the targets were made anew at each of the 3 binds).
- SkyViews (267, sky section; red dot): the sky in the game's other views (its reflections): 0 the game's sky shader
  (put back at the draw), 1 ours without our clouds (no cloud pass), 2 (default) ours with clouds at the lowest
  quality, no history, no depth test (the bound depth is the main view's: holes before), no cloud-shadow map, probe or
  wet gloss there (all three ran at each bind: the probe drew 3 faces every 4th frame from the views' constants, the wet
  gloss wrote the main normal buffer at the other views' sizes). PR_CLOUDS / PR_SKYDRAW: the main view's.
- SkyTest 6 out (SkyViews 0 does it); the profile's items: "sky in the game's reflections: its own / no clouds of ours".
- The log: "sky: the game's views a frame (its sky draws): WxH (the main one), ..." every 30 s.
- Frame map (newlook.cpp FmMark / FmRead / FmText): GPU timestamps and the game's draws at marks: each view's sky bind
  (with its size; our sky off too), the game's sun-shadow pass start / end, its lighting (the sun draw), its final
  picture, our late pass; the frames alike summed, logged after the "cpu," line every 10 s ("frame map: ... | to view
  WxH ms, draws | ..."). For the traffic: which part of the game's own frame grows.
- Installed 15:53 (the game closed).
- User's profile (1.98h, 16:18): day as set 12.32 ms, the game alone 5.12 (NewLook 7.20); night 14.79 / 5.93 (8.86).
  The SkyViews items ~0: no view was "other" (below). "Sky: the game's sky shader" still +0.84 day / +0.61 night in the
  frame (our passes +0.25 / +0.05).
- Its log: "sky: the game's views a frame": every view "the main one", the cloud targets still made ~3 a frame. The
  main view was the one of g_rtW x g_rtH: g_rtW is the size of the last sun-pass draw, the game's reflections' too
  ("small skipped" in the stats), so none of the sky views matched it, "no view of the picture's size" (logged once,
  16:06:42) and each was taken as the main one, as before 1.98h.
- The frame map (1.98h). The game's views: by day one face of a 128x128 cube (the game's sky reflection cube), at night
  (and while its clock is set) all 6 a frame, 2 draws each; a 1024x1024 view (688 draws of its own); the main view
  2560x1440. Day, traffic off (16:23:27-16:24:07, GPU 12.0-12.2 ms): before the first sky 0.67 ms / 3886 draws, the cube
  face 0.23 / 6, the sun shadows 0.41 / ~1710, the 1024 view 0.24 / 688, its rest + the main G-buffer 2.61 / 1290, our
  sky at the main view 0.36 / 1, from the game's lighting to our late pass 4.25 / 143 (its lighting, our sun pass and
  half-res, its forward draws), our late pass to its final picture 2.56 / 17, to Present 0.72 / 2.
- Traffic by day (16:22:27-16:22:57, GPU 13.3-13.4): the main G-buffer +0.97 ms (+575 draws), lighting to the late pass
  +0.30 (+277), the 1024 view +0.01 (+70), the sun shadows none (fewer draws). At night (off 16:24:17-16:25:07, 14.2-14.3;
  on 16:25:37-16:25:47, 16.0-16.15): the G-buffer +1.3 (+586), lighting to the late pass +0.4 (+290): ~+1.8 ms.

## 1.98i: the main sky view by the screen's width
- sky.inc SkyBeforeDraw: the main view is the first a frame of the screen's width (as MainTarget: not 8 px narrower
  than the back buffer), not of g_rtW x g_rtH. The views' log line: each view "main" / "other", the screen's size, the
  fallback flagged.
- Installed 16:32 (the game closed).
- User (1.98i): the clouds shake, the buildings' edges smear up into them, the rims round things before them grew
  (the main view's cloud history, first used in 1.98i, is broken).
- Profiles 1.98i (17:19 with traffic, 17:23 without). Without: day NewLook 7.59 (the game alone 5.50), night 9.42 (6.14).
  "Sky in the game's reflections: its own" +0.87 / +1.13 ms in the frame, "no clouds of ours" +1.02 / +1.07: the
  other views' clouds ~1 ms (untimed). "Sky: the game's sky shader" +1.36 / +1.31. With traffic: night NewLook 10.97
  (1.86 of it in the game's draws, 0.78 without traffic); "traffic car lights" off: +1.31 ms in the frame, ~0 in ours.
- Frame map, mod off (Y): traffic on 17:13:11-31 GPU 6.2 ms, off 17:13:41-14:01 5.4: the main G-buffer +0.13 ms for
  +456 draws (with the mod on +0.97 for +575): our per-draw work on the traffic cars. CarAfterDraw (carlights.inc):
  2 CopySubresourceRegion a traffic car draw (the matrix to the GPU list and to the CPU's staging), by day too.

## 1.98j: the traffic cars' copies cut; the clouds' history off; SkyViews 1
- carlights.inc CarAfterDraw: nothing in full day (lamps off then: the cars' lights too) unless LampsByDay / view 24 /
  the world editor; the CPU's staging capture every other frame (its tracking goes by time).
- sky.inc: cs->hist = false for the main view too (as before 1.98h); the sets per view kept (no targets made anew).
- SkyViews default 1 (ours without our clouds in the game's reflections); profile item "with our clouds" (alt 2).
- Installed 17:29 (after the game closed).
- User (1.98j): the clouds no longer shake, no smears, puddles fine; traffic no longer costs by day; at night 56 / 64
  FPS with / without traffic. Also: the car paint reflects the game's clear-day clouds in a storm; the far mountain
  never takes our look (always hazy, bright against a storm sky); sharp contour-like steps in storm clouds, more with
  SkyFast 2.

## 1.98k: the game's reflections' sky in a storm; a car's GPU copies cut
- sky.inc main(): with no cloud picture of ours (SkyViews 1 in the game's views) the game's cloud layers fade with our
  cover (0.3 -> 0.8) and the sky goes the deck's grey (x0.7). kSkyMain split in two literals (MSVC C2026).
- carlights.inc CarAfterDraw: the GPU list (the lamp fix's car matrices) gets a car's big parts only (mesh bounds over
  2.5 m; parts not read back yet still copied); MeshOf once a draw (the staging uses it).
- Staged NewLook_v198k_pending.asi (the game running).
- TODO: the far mountain (what draws it: haze colour vs our storm sky?); the storm clouds' contour steps (SkyFast /
  the deck's march steps).
- Installed 17:41 (after the game closed).
- User (1.98k): night 62-69 FPS with / without traffic. The car still reflects drifting clouds and a sun glint in a
  storm: "the car uses the standard reflections, not ours".

## 1.98l: the car's reflections in a storm: the game's second-layer sky shader replaced too; no sun there behind a deck
- The game's sky shader with a second cloud layer (499EBBB8, SecondaryCloudSampler) was never replaced (SkyNoteGame
  left it out): the game's own clouds were drawn with it. It has the same 5 inputs as the replaced ones; its cbuffer
  has SecondaryCloudColour at 64 and SunColour at 80. Our sky's 4 shaders are now compiled twice (SKY_SEC: that
  cbuffer), and SkySubstitute binds the variant for the game's shader it replaces. The log says "a second cloud layer"
  at its creation and "the game's second-layer sky shader drawn (ours instead)" the first time it draws.
- Our sky in the views without our cloud picture (SkyViews 1: the game's reflections): the sun's glow and disc and the
  moon's fade with hideG (our cover) as the game's cloud layers do. Nothing hid them there: that was the sun glint in a
  storm.
- The car's G-buffer reflection (sky shaders 0/1 in NewLook_sky.txt) = (ReflectionTexture cube rgb + its alpha) x
  cubeSkyReflection^2 x 4.
- Not verified in game yet. Backups *_v198k.
- Installed 17:58.
- User (1.98l, storm): no game clouds in the car any more, but none of ours either; the sun still glints in the rear
  window; when the camera does not see the sky, the scene fills with light as if the sky were clear. A frame trace taken.
- The trace: the second-layer sky shader is the game's 512^2 reflection cube (6 faces a frame, each a small deferred
  frame); the main view's sky is the plain one. The glint: the cars' glass is forward-shaded (CrackedGlass* shaders,
  KeyLightColour in gObjectCB at 16 x pow(N.H) x the game's shadow map): the game's sun at full strength, no clouds.

## 1.98m: our clouds in the game's reflections (from the sky probe); the glass's sun glint under our clouds
- Our sky shader in the views without our cloud picture (SkyViews 1) returns the sky probe (t16, the 128^2 cube with
  our sky and clouds, a face a frame for the puddles) in its direction: our clouds in the cars at no march's cost.
  SK12.z = the probe drawn in the last 30 frames (else the 1.98k / 1.98l fallback: the game's clouds hidden by cover).
- skyrefl.inc KlNote / KlBefore: shaders with cubeReflectionSampler and a KeyLightColour get a copy of that buffer with
  KeyLightColour x our clouds at the camera (g_csSunHere) x the deck's (SkyDeckSunK), the way SkyReflBefore swaps
  its buffer. Logged every 900 frames: "game's glass (skyrefl.inc): N shaders, draws, its sun x k".
- Open: the light when the sky is out of view: the game's eye adaptation? (asked the user).
- Installed 18:09 (after the game closed; cmp checked).
- User (1.98m): the scene brightens over a couple of seconds when the sky is out of view, shadows seem visible; the cars
  still reflect the game's sunny sky (paint and glass), the glint is still there, the car looks lit by a sunny day.
- Its log: "game's glass: 15 shaders, ~150 draws a frame, its sun x 0.00": KeyLightColour was not the glint. So the
  cars' cube map (cubeReflectionSampler) holds the sun and the clear sky.
- The brightening: our sun pass dimmed the sun by the cloud shadows only (no deck rule): in a storm the sun came through
  thin places with shadows; the eye adaptation raised it further when the bright sky left the view.

## 1.98n: the cars' cube map -> our sky probe; the sun through a thick deck in the sun pass too
- skyrefl.inc CrBefore / CrAfter: shaders with a cube texture named cubeReflectionSampler (found by reflection, all
  bound resources) get our sky probe there while our sky is on and the probe is fresh, if the bound cube is not a
  render target (the game's static one; one it draws is kept). Each cube seen is logged once: "game's car reflections:
  cube ... WxH, mips, format, bind, usage: our sky probe instead / kept".
- NewLook.hlsl PS_Sun: Fc (our sun) x lerp(1, SK12.x, CloudDeck()), the same rule as the sky's glow ("the sun through
  a thick cloud deck", P236): with 0 no direct sun in a storm.
- Installed 18:17.
- User (1.98n): the cars still reflect the game's; log: "game's car reflections: cube 512x512, 10 mips, format 9, bind 28
  (render target): kept". The cars' cube map is the game's own 512^2 view around the car (6 faces a frame, each a
  small deferred frame): its sky is ours since 1.98l / 1.98m (the probe), but its city is lit by the game's deferred
  sun at full strength (ours lights the main view only) and its effects (the sun sprite) are drawn there.

## 1.98o: the game's reflections' views: its sun under our clouds, no sun sprite there in a storm
- skyrefl.inc KlNote: also the game's deferred sun shaders (deferred_normalBufferSampler + cubeIrradianceSampler,
  KeyLightColour in their cbuffer); KlBefore scales their KeyLightColour like the glass's (our clouds at the camera x
  the deck), off the main view only (MainTarget: there our sun pass).
- KlVfxSkip: the game's effects (gVfxConstants + TonemapSampler) are not drawn off the main view while that factor is
  under 0.3 (the sun hidden): the sun sprite in the car's cube map glinted in the glass.
- Installed 18:23.
- User (1.98o): the sun glint is gone; the cars' reflections still look the game's.
- The paint (28 CrumpleTextureSampler shaders): its clear coat reflects cubeReflectionSampler (the game's 512^2 view
  around the car) x the coat's Fresnel; its base layer EnvironmentSpecularTextureSampler (a cube, squared x 4, lod by
  roughness) x AmbientSpecSampler (3D); written as sqrt into the G-buffer's 4th target.

## 1.98p: Shift+U also saves the cars' cube map
- skyrefl.inc CrDump: at the first car draw after Shift+U, the cube bound at cubeReflectionSampler (mip 0 of its 6
  faces, half floats) saved as NewLook_capture\carcube_0..5.png (v / (1 + v), gamma 2.2), the mean in the log ("car
  cube: face N saved"). To see what the cars reflect before changing it further.
- Installed 18:29 (after the game closed; cmp checked).
- User (1.98p): the cube's 6 faces (NewLook_capture\carcube_*.png): our storm sky (the probe) and a dull grey city:
  our clouds are in the cars now ("all good"). Left: the car looks matte in a storm (its reflection darker than the
  street seen: the cube has no haze and its city only the game's ambient light); a haze / "sunset" on the buildings
  the user puts down to the eye adaptation: asked to switch it off or weaken it a lot.

## 1.98q: the game's eye adaptation weakened (EyeAdapt, 268)
- ExpoAdapt (newlook.cpp, from ExpoGrab at the game's tone-mapping draw, normal views only): the game's 1x1 exposure
  texture (R16G16B16A16 / R32 float, all 4 channels) copied to a ring of 3 staging textures before it is changed,
  read 2 frames late (DO_NOT_WAIT); a slow average kept in log space (time constant 20 s); the texture then set to
  avg x (game / avg)^EyeAdapt with UpdateSubresource. 1 = the game's as it is (nothing done), 0 = the slow average only
  (day / night still follow over ~20 s). Default 0.3.
- Param 268 "Eye adaptation (1 = the game's)" in COLOUR after the exposure; kNewParams (red dot).
- Not verified: whether the game's own adaptation reads this texture back (then ours feeds it).
- Installed 18:42 (after the game closed; cmp checked).
- User (1.98q): the car still looks matte in a storm (no gloss on its curves); with SkyViews 2 at 80 % cloud resolution a
  seam in the reflected clouds (seen in carcube too) and they are very noisy; EyeAdapt changed nothing; the user thinks
  the "sunset" is the haze lit by the evening / day sun regardless of the overcast.

## 1.98r: EyeAdapt works on the game's typeless texture; the haze under a deck; no seam in the other views' clouds
- ExpoAdapt: the game's exposure texture is typeless (R16G16B16A16_TYPELESS, 9; the car cube too): 1.98q accepted
  float formats only and did nothing. Now 1..2 (R32) and 9..10 (R16); its format logged once, its values, the average
  and our factor every 600 frames ("eye adaptation: ...").
- NewLook.hlsl AirLight: the air's sky light under a thick deck (CloudDeck) neutral grey and x lerp(1, 0.55 - 0.2 rain,
  deck): it was the sun's sky light (lumS) whatever the cover.
- sky.inc SkyBeforeDraw: the other views' cloud picture at half size at most, and the march / resolve viewports the
  picture's whole size (cw, ch): 512 x 80 % = 409.6 left its last column unwritten (the seam).
- Installed 18:57 (after the game closed; asi and hlsl cmp checked).

## 1.98s: the deck reaches the horizon in a storm; the sky's gradient grey under it; EyeAdapt's unused channels
- The user (AIR off, storm): the map's edge bright as at sunset, "as if not covered", lighting the city. Cause: our
  cloud pass fades the clouds out toward the horizon (exp(-t0/60 km) x smoothstep(0.003, 0.05, el)) and draws none
  under 3 deg or below the horizon; there the game's clear-sky gradient (sunset pink) showed, grey only to 80 %, and the
  sky probe (the city's ambient) took it in. (The game's own fog shaders ScattCoeffs / LayerFogCoeffs, dumped to
  scratchpad fog/: fog colour = GradientTextureA (1D, sampled at the screen's u) x height/distance fog; the inscatter
  ScatteringColor is 0 by default. Left alone for now.)
- sky.inc clouds(): under CloudDeck what the march leaves out ((1 - fade) x deck) filled with the far deck's grey
  (ambBot 0.8 + ambTop 0.1 + the sun through it 0.3), behind the rest (col += Tall x lost x deckC, Tall x (1 - lost)).
- sky.inc Setup: s.grad desaturated by CloudDeck x 0.85 (the sky and the clouds' sky light). main(): the grey of heavy
  cover max(ov x 0.8, CloudDeck()).
- ExpoAdapt: channels the game leaves 0 (rgb; it uses .w) written as 0 (1.98r wrote 1 there).
  resolve / shadowmap with and without SKY_SEC. Staged as NewLook_v198s_pending.asi (the game was running).
- Installed 19:15 (after the game closed; asi cmp checked).

## 1.98t: under a thick deck the game's fog gradient, its fill light and the sky's gradient grey; no sun shadows in the fill
- The user (1.98s): the horizon grey now, but in a storm the world still looks sunlit: the haze glows white, without
  it the distance is still bright, the far buildings pink.
- skyrefl.inc GfBefore / GfAfter: the game's fog shaders (GradientTextureA 1D + LayerFogCoeffs / ScattCoeffs: f_001..004
  in scratchpad fog/: fog colour = the gradient x the fog amount, its alpha the amount) under SkyDeck() (CloudDeck on
  the CPU) get a copy of their gradient: read back 2 frames late (DO_NOT_WAIT, a ring of 3), colour lerped to its
  mean luminance x (0.8 - 0.25 rain) x grey by deck x 0.9, alpha kept; formats RGBA8 / BGRA8 / R32 / R16 (others
  logged and left alone). Log: "game's fog: its gradient ..." once per texture, every 900 frames the draws.
- sky.inc Setup: under the deck s.grad = the gradient's mean over the dome (5 heights x A and B: the sky VS samples it
  by |dome y| (0 horizon .. 1 zenith), A / B mixed toward / away from the sun), grey, by deck x 0.9: the sky and the
  clouds' light no longer brighter / pinker toward the horizon. The far deck (1.98s) ambBot 0.65 + ambTop 0.05
  (was 0.8 / 0.1: brighter than the clouds' base: an edge).
- NewLook.hlsl PS_Sun: the game's non-sun light (ambient) grey under the deck by day (x 0.85; not at night: lamps);
  shadowAmt (the fill darker / bluer in the sun's shadows) x Fc / F: none where our clouds take the sun (the sun's
  shadow pattern stayed in the fill in a storm). AirLight under the deck x lerp(1, 0.35 - 0.15 rain) (was 0.55 - 0.2).
  NewLook_v198s_installed.hlsl.bak. fxc: sky main / clouds / resolve / shadowmap +- SKY_SEC; PS_Sun / PS_Air / PS_Half (9 ok).
- Installed 19:38 (the game closed; asi and hlsl cmp checked).

## 1.98u: the fog's grey gradient one copy for all (it flickered)
- The user (1.98t): everything that was the bright distance flickers, often. The log: the fog's gradient is a new
  texture each frame (4 different ones in 4 frames: a ring, 64 wide, R16G16B16A16 typeless, view float). 1.98t kept a
  copy per texture with 4 slots: most frames found none and the game's colour stayed.
- skyrefl.inc GfBefore: one copy (ours) for all of them; each frame the one bound at the first fog draw copied to the
  read-back ring; any gradient of the same size and format gets ours (16 looked-at pointers cached, reset when full).
- The user's second shot also had the minimap garbled (once?): watch for it.
- Installed 19:44 (the game closed; asi cmp checked).

## 1.98v: overcast light: the game's sky light swapped for the deck's under a thick deck (+ SkyOvercastLight, 269)
- The user (1.98u: no flicker): the city still too bright, lit "as by the sun" in a storm (warm on the walls facing the
  sunset; Shift+U 03_game_sun_light shows the game's sun, which ours already replaces x Fc = 0). Cause: the game's sky
  light (its sun shaders: 4 x cubeIrradiance(n)^2 x AO (diffuse.a) x (1 - F0) x albedo; lit/s_011) is its clear sky's
  by the time of day: brighter and warmer toward the sun. 1.98t only greyed it (and by day only).
- NewLook.hlsl PS_Sun: under CloudDeck that part (tGameIrr t63, already bound with F_IRR) taken out (never more than
  the ambient there: some variants mix in a second cube, s_013) and the deck's put in: the CIE overcast sky over ground
  of albedo 0.15: a roof 1, a wall 0.47, a ceiling 0.16 (eO(y) = 0.47 + 0.42 y + 0.11 y^2); the roof's = the cube's mean
  over 6 axes x 1.6 x (1 - 0.3 rain) x SkyOvercastLight, slightly cool. Lamps, windows (the additive) kept. Day and night.
  The sky reflection (envS, the cube by the mirror ray) the deck's too: roof x 9/7 x (1 + 2 cos t) / 3, below 0.15.
  1.98t's greying of the ambient replaced by this.
- newlook.cpp: param 269 SkyOvercastLight "Sky: light under a thick deck" 1 (0..2) -> P34.y; SKY & CLOUDS after 236;
  kNewParams + 269.
  fxc PS_Sun / PS_Air / PS_Half 9 ok.
- Installed 20:01 (the game closed; asi and hlsl cmp checked).

## 1.98w: the exposure under a thick deck (SkyOvercastExpo, 270)
- The user (1.98v): whatever is set (even SkyOvercastLight 0) the storm is still too bright. Their ini: EyeAdapt=1
  (the game's eye adaptation whole): it brings any darker scene back to its usual brightness.
- The game's tone mapping (tone/t_013, t_017 in scratchpad: 1 - exp(-c x w), w = the 1x1 exposure texture's .w): w is
  a multiplier (larger = brighter); its G-buffer shaders divide the additive (emissive) by it, so windows and signs keep
  their brightness on screen whatever w.
- ExpoAdapt: w (all non-zero channels) x (1 + (SkyOvercastExpo - 1) x SkyDeck()); also with EyeAdapt 1 (then the
  game's value as read, 2 frames late). Log line: "... (the deck's x N)".
- param 270 SkyOvercastExpo "Sky: brightness under a thick deck" 0.6 (0.2..1.5); SKY & CLOUDS after 269; kNewParams + 270.
- Installed 20:09 (the game closed; asi cmp checked).

## 1.98x: 1.98w's exposure out; the sun under a full cover gone whatever the rain clouds (SunDeck)
- The user (1.98w): the exposure bias just shifts the whole frame and made it jerk (the game's adaptation reads its last
  value back: x 0.6 each frame against it): out, newlook / sections / menu / bench back to 1.98v (param 270 gone).
- The user: OVERCAST (cover 1.00, rain clouds 0.35) shows our sun's light clear on the walls, STORM (rain clouds 1)
  not; it comes and goes over time. Cause: CloudDeck = by cover x (0.6 + 0.4 rain clouds) = 0.74 there: Fc kept 26 %
  of the sun (x the cloud shadows' 0.9) and the overcast light (1.98v) was 74 % of the way.
- sky.inc SunDeck() = saturate((cover - 0.75) / 0.2): the cover alone. For the light: PS_Sun Fc, the overcast light
  (dkA), AirLight's greying and mie, the sky's sunK (glow, disc, the clouds' sun), its gradient greying, the far deck
  fill, the grey of heavy cover; CPU: SkyDeckSunK (glass, corona), SkyDeck (fog gradient), the flare cb's deck.
  CloudDeck (with the rain part) kept for the clouds' own density / scattering.
  NewLook_v198w_installed.hlsl.bak. fxc: sky 8/8, PS_Sun / PS_Air / PS_Half 9 ok.
- Installed 20:21 (the game closed; asi and hlsl cmp checked).

## 1.98y: the overcast light actually in the picture
- The user (1.98x): the facing-the-sun glow still there in the final image; view 6 ("check: red = estimate error":
  max(ambient, 0)) already shows it right (grey, even), view 7 is the game's own sun (taken out anyway).
- Cause: the sun pass's result is blended: dest x K + S (BLEND_OUT): the change made to "ambient" (1.98t's greying,
  1.98v's overcast light) never reached it; only the debug view and the non-blend variant used it.
- NewLook.hlsl PS_Sun: ambD (the change) kept and added to S: (add - sunOrig x K + ambD x K) x hazeT. (Never below 0:
  what is taken out is at most max(ambient, 0) <= dest.)
  fxc PS_Sun / PS_Air / PS_Half 9 ok.
- Installed 20:30 (the game closed; asi and hlsl cmp checked).

## 1.98z — the game's sky light really taken out in a storm (fast path)
- Cause found with the user's captures: the captures draw the copy variant of the sun pass (dest read), the game draws
  BLEND_OUT (fast path, dest = 0 in the shader). 1.98v's `ambG = min(cube² × kD, max(ambient, 0))` was 0 there: the
  game's clear-sky light (warm, brighter on the walls facing the sun) was never taken out in game, only in captures.
  Also why view 6 ("check") looked black in game: it shows ambient, which is -sunOrig under BLEND_OUT.
- BLEND_OUT: `ambG = cube² × kD` (the game's term itself); the copy variant keeps the min.
- Note: views 6 / 9 are only meaningful in captures (Shift+U) or with Fast path off.
- Installed 21:11.

## 1.98aa — storm: the car, the transition, the eye adaptation
- Car: the overcast replacement (ambD) not on cars (x (1 - carK)): their sun shader's sky light is their own cube map,
  not tGameIrr; 1.98z took it out where it was not, below 0: a blue car turned red by day under a full deck.
- SunDeck (and SkyDeck, SkyDeckSunK, the flare cb) from 0.6 to 0.95 (was 0.75 to 0.95): the sun went from half to
  none between 0.85 and 0.95, shadows then none.
- Eye adaptation: the game's own 1x1 exposure saved (GPU copy) before ours is written, put back after its tone-mapping
  draw (AfterDraw -> ExpoRestore): its adaptation goes on from that texture, ours was fed back (jerks at EyeAdapt 0.3).
- Note from the user's screenshots: "light under a thick deck" was 0.00 in them (the black-and-white look: no sky light).
- Installed 22:18.

## 1.98ab — eye adaptation: no flicker from odd reads
- The log showed the game's exposure as read jumping 1.6 -> 11.5 -> 1.65 (a frame each): went straight into ours, the
  screen flickered dark / bright many times a second at EyeAdapt 0.3 (1.98aa's restore did not cure it).
- Now: median of the last 5 reads, then smoothed in log space (~0.25 s); the 20 s average from that. Odd reads (x2 off
  the median) logged (first 20) to find their source later.
- Installed 22:28.

## Release 1.98 packaged (2026-10-26)
- User (Zelef): grass off by default, the lawns still without puddles; the dots only on the grass and the weather
  (experimental), orange; the zip with his saved settings.
- grass.inc: the lawns found always (the mask, the map from above, the dry draws): no puddles on them with the grass
  off too; "Grass" now draws the blades only (the map pass runs, the blade loop skipped).
- menu.inc: kNewParams = the grass (261-264) and the weather (208-216, 237, 238); the dot orange (C_EXP); WEATHER's
  header with an orange dot; its hint "(experimental)". SkyTest out of the SKY menu (the pass profile keeps it, as
  PerfTest). Version strings "1.98".
- Installed 22:46. publish/release/NewLook_1.98(.zip), 1,723,349 bytes, 13 files: dinput8.dll, the user's ini
  (Grass 0, SkyTest / PerfTest 0, SkyOvercastExpo line dropped; SecWeather 0 as he saved it), his lamps, zones,
  presets, templates, carlights. No FPS Unlock. um publish check: PASS. READMEs: only the version changed.
- TODO: our own eye adaptation (the plan).
- GitHub: repo refreshed (src with grass.inc, TODO, docs/DEVLOG, CHANGELOG 1.96i .. 1.98, READMEs: version, grass,
  storm light), commit bbbd8c6 pushed to main (asked by the user). Texts: publish/github/release_1.98.md (EN, full),
  publish/nexus/update_1.98.txt (EN + RU), description_en/ru "what's new", summary. The release zip rebuilt with the
  repo's READMEs (1,723,572 bytes). MODLOG repaired first: the 1.98ab wait-and-copy (PowerShell Get-Content /
  Set-Content) had re-encoded it (cp1251 read, UTF-8 BOM written): fixed by a cp1251 -> UTF-8 round trip
  (MODLOG.md.mojibake.bak kept). Note: never rewrite MODLOG from PowerShell 5.1 without -Encoding UTF8.

## 1.98 (rebuild, 2026-10-26): the sun's path back as its own menu row
- The user: the row to switch the sun's path (the game's / ours), needed for showing it, was gone. It went in 1.96:
  the SUN & MOON section switch took its place, but that also resets SunScale / SunWarmth. SunPath (135, label now
  "Sun path": "the game's (a loop)" / "ours (by the clock)") is the first row of SUN & MOON again, simple and advanced.
- The release zip rebuilt with this asi (still 1.98). Installed 23:27 (wait-and-copy).
- The user's report of puddles flowing onto the car's top: put aside by the user (could not reproduce).

## 1.98a (2026-10-27): a lit view of another shape left alone (an AMD player's slow frames and too bright sun)
- The AMD player's log (RX 9060 XT, 1080p, a dxgi.dll proxy in the game folder): `sun passes/frame 2` always; the
  game lit a 4096x4096 view too (frame map: `to view 4096x4096 1.34, 124` before its lighting). SunPassLocked only
  skipped views smaller than the screen, so our passes ran on it as well, and the half-res / shadow mask / lamp tile
  targets were made anew twice a frame (46 600 "half-res targets" lines, 960x540 <-> 2048x2048; resources made 2-3 ms
  CPU, mod CPU 5 ms mean, 10.7 most; hitches ~100-130 ms all with our effects on). The profile's 6.45 ms "in the
  game's draws and untimed" is this. The player also saw a sun far too bright.
- Fix: a sun pass whose view is not of the screen's shape (2 %) is skipped (logged once); g_rtW/H only from the view
  we light. The game's own 2x AA (same shape) still goes through. Not reproducible here (no such view on the 3080):
  waiting for the player's new log (`sun passes/frame 1`, no repeated "half-res targets").
- publish/release/NewLook_1.98a.zip (1.98 + this asi).

## 1.98b (2026-10-27): no NaN / infinity out of the sun pass; our targets cleared when made (the AMD player's glare)
- The player (1.98a: 55-60 FPS, sun passes/frame 1, the 4096x4096 view logged as left alone): by day a white star
  round the car's glint, a car turned green, surfaces reflecting far too hard. Gone with MATERIALS off, and with the
  lighting model back to the game's: the modern lighting (GGX / split sum) gives NaN or infinite values on AMD (NVIDIA
  hides them), the game's bloom blows one pixel up into a star. Not seen here.
- Out() (PS_Sun's one exit): S cleaned with max(S, 0) + min(S, 0) (D3D min / max return the other operand for a NaN)
  and held to +-256, K to 0..16. Checked in the fxc assembly (O3): the min / max kept.
- MakeRT clears each new target (AMD gives new textures old memory's contents).
- Still to find: which term gives the NaN (debug views 34 sky reflected, 35 roughness on his PC).
- publish/release/NewLook_1.98b.zip (asi + NewLook.hlsl).

## 1.98c (2026-10-29): the cars' colours under a deck (a guard + what is in that buffer); the rectangle by the car
- User (on 1.98): over cover 0.60 the cars change colour (traffic and the player's: a white car black with a red top
  and cyan sides, a blue one with a red roof); and a light-blue rectangle on uneven ground ahead of the car, uphill.
- The colours start where SkyDeckSunK drops below 1: KlBefore (1.98m/o) swaps the cars' paint / glass shaders'
  KeyLightColour buffer for a copy (WeCbNow's CPU copy, KeyLightColour x k). Suspect: that buffer holds per-draw data
  (or is bound by a range), the copy carries another draw's colours. 1.98c: the swap only where the game's buffer is
  exactly the shader's cbuffer size and our copy as big; each shader's cbuffer and its variables logged once
  ("game's glass / paint"), and each buffer's size once. If the colours stay, the log says what to look at next.
- The rectangle: not ours by the shape (UnderPlayer is rounded and soft). Suspect the game's car blob shadow decal
  (blobbyShadowOpacity) writing gloss / spec into the G-buffer, the modern lighting's sky reflection (envS) then shows
  its quad. To check with debug views 34 / 25 / 26 and the lighting model off.
- 1.98c, the colours (user's tests): not KlBefore. Gone with REFLECTIONS off, weaker with less SSR, gone with
  "our sky where the screen has none" off: PanoSky. Its probe match took the seen sky's ratio to the probe per channel
  (clamp 0.02 .. 1 each): under a deck a grey seen sky over a probe of another hue made a red / cyan sky in the paint.
  Now the channels' ratios held within 0.7 .. 1.4 of the brightness's ratio, and the reflected sky greyed by SunDeck
  (as the sky itself under a deck). Shader only (Shift+P).
- 1.98c: the KlBefore buffer guard and its logs taken out again (not the cause; a GetDesc a draw). The PanoSky change
  only "a little better" (user): the colour is in the reflections but not only the off-screen sky's; next: views 30 /
  28 on a tinted car and the off-screen sky's source 1 / 2 / 3.
- 1.98c, the colours again (user: not the reflections after all; by day only, a red car teal, a white one black, with
  REFLECTIONS off too; linked to the cloud shadows and to SkyViews): the cars' own sun was taken out twice. KlBefore
  scales KeyLightColour (k = the cloud shadow at the camera x the deck's) in the cars' shaders, in the main view too for
  the ones that are not the deferred sun; drawn before our sun pass, that light is in dest, and PS_Sun then takes out the
  game's sun in full (sunOrig x K) and adds ours: below 0 per channel (the hue inverted). Now in the main view KlBefore
  only after our sun pass of the frame (g_frameSun > 0): the glass drawn after it still loses its glint.
- The views' list (U) and the title line show each view's number (the user).
- 1.98c, the colours, third try (the KlBefore order alone did not do it; view 7 on the car: the game's sun as sunOrig
  bright on a silver car where the frame had far less): on cars (carK) the sun no longer replaced by subtraction. The
  pixel x (sky + ours) / (sky + the game's) by brightness (sky = the game's cube term, 4 c^2 D.w (1 - F0) albedo),
  clamped 0 .. 1.5, plus the rest (bounce, lamps, envS); lerped in by carK. Cannot go below 0. All four PS_Sun variants
  compile (ps_4_0). The KlBefore change kept (dest then holds the car's full game sun, scaled once by the ratio).
- 1.98c, the cars' ratio did not do it either (a white car orange and black, a van orange). Tests for one run:
  CarTest (270, SUN & MOON's debug group; out before a release): 1 KlBefore off, 2 CrBefore off (the game's cube),
  3 SkyReflBefore off, 4 GfBefore off, 5 PS_Sun's old sun on cars, 6 no sky light change (ambD 0), 7 car pixels left as
  the game drew them. Views 39 the cars found (OnCar), 40 the sun: red the game's taken out, green ours (x4), 41 the
  cars' ratio (0.5 grey = 1).

- 1.98c (cars under a full deck): CarTest 6 (ambD off) cured it; view 39 showed OnCar found no car by day. Cause: 1.98j
  stopped CarAfterDraw in full day, so the traffic's boxes (RC, RN1.z) were empty and ambD's (1 - carK) never held.
  carlights.inc: by day the CPU's staging capture kept (every other frame, big parts only), the GPU list (lamps) still off.
- User: still there (view 39: no car red, the player's either); only near the player (the near cars' full shader with
  their own cube; far ones drawn simpler). OnCar fails in PS_Sun for every car (cause unknown yet). Guard now also by
  paint: paintG = saturate((Lum(Sp) - 0.1) * 5) (view 26: paint bright), ambD x (1 - max(carK, paintG)). View 39: red =
  OnCar, green = paint.
- Paint guard reverted (it caught road marks, windows, wet spots; missed matte paint after a respray). View 39 with box
  diagnostics: no squares, no blue: the shader gets no car boxes at all (OnCar dead in PS_Sun; still to find).
- User: fix the approach, not exceptions. Deck light now a ratio in K: fA = lerp(1, clamp(ovUp x eO(n.y) / cube(n)^2,
  0.2, 2.5), dkA); K x= fA; ambD / ambG / kD gone (both returns). The game's own sky light scaled, whatever its cube:
  cannot go below 0. Backup NewLook_v198c_additive.hlsl.bak. Shader only (asi unchanged).
- User: colours fixed by the ratio; the cars too dark under the deck; CarTest 1 (KlBefore off) brings their sheen back
  but peach (the game's warm KeyLightColour). KlBefore: kl = kl x k + (1 - k) x Lum(kl) x 0.3 x grey (0.95, 0.99, 1.04)
  instead of kl x k (0 under a deck).
- ROOT CAUSE of OnCar = 0: no "car boxes" / "rain map" lines in the log: g_rainCb (b13) was made only in RainEnsure,
  reached only from RainAfterDraw, which returns with wetness (P_SSR+1) 0 (WEATHER off). RainFrame returned at once:
  no car boxes, no player car (RC, RN4.w, RP) for any shader. rain.inc: RainFrame makes the cb itself (logged once),
  RainEnsure only if not made; RainBind calls RainFrame first. The car paths (OnCar, ratio path, UnderPlayer, ...)
  now live with WEATHER off: watch for side effects.
- User: OnCar works (view 39 red), but 1 box only (log: tracked cars 19, boxes 1): CarsRead was called only from the
  lamps' upload (night): RainFrame calls it too. Peach = fA per channel on cars (grey / blue clear cube): fA x (1 - carK).
- User wants the game's eye adaptation fully off (EyeAdapt 0 still drifts: = its ~20 s average) and our own. Plan pending.
- User (boxes live): near parked cars missed (by day big parts only: near LODs split under 2.5 m: removed); a band at
  the sills (OnCar from 0.3 m): OnCarLow(world, ny): -0.1..0.3 m, |lx| < 1.25, not facing up (gN, else n); the detected
  cars' colours odd: the car ratio path (carM) off by default (CarTest 5 = on now); fA on cars by luminance only.
- User: the cars fine now. Asked: a switch for the cars' care -> CarCare (271, SKY & CLOUDS after 269, red dot; P34.w:
  carK x 0 when off). The pink on the world (absent with CarTest 6): fA's colour per channel boosted the warm left in a
  pixel: fA = clamp(Lum ratio, 0.2, 1.25) x (its chroma held to +-10%, unit luminance); cars chroma 1.
- User: CarCare on/off hardly seen, slightly worse on; off +4 FPS (65 -> 69). CarCare default 0; off: by day no traffic
  capture (as 1.98j; view 39 still captures), the shader's OnCar / OnCarLow skipped ([branch] on P34.w or view 39).
  Kept: the b13 fix (the player's car for drops, UnderPlayer, history; the traffic for the lamps at night), the ratio.
- User: CarCare off by default, keep the tracking code. Go for our own eye adaptation with settings.
- autoexpo.inc (new, included after grass.inc): GPU only. At the game's first tone-mapping draw (ExpoGrab, views 0/1/24)
  with AeMode 1: a 2x1 pass (MRT: state R32G32B32A32 ping-pong + out in the game's format group) meters g_sceneSrv (our
  HDR scene: 32 x 18 Loads, centre-weighted, top 35% x 0.4, then clipped to +-1.5 EV of the mean), k = the game's key
  (its log2 exposure + metered, ~10 s), anc = a clear day's metered level (learned in full day, deck < 0.2, ~60 s;
  read back every 30 frames into AeAnchor 278 -> ini), target = k - (s m + (1 - s) anc) + EV (day/night by g_nightF +
  deck EV x SkyDeck()); to brighter tau 3 s / speed, to darker 1 s / speed; out = the game's 4 channels x 2^(ours -
  its). Copied into its 1x1 (CopySubresourceRegion), its own value kept in g_eaSave and put back after (1.98aa).
  Falls back to ExpoAdapt when not made / no scene SRV. g_eaSave / g_eaRestore moved to autoexpo.inc.
- Params 272 AeMode (1), 273 AeStrength (0.5), 274 AeSpeed (1), 275 AeDayEV (0), 276 AeNightEV (+1), 277 AeDeckEV (0),
  278 AeAnchor (hidden, learned). COLOUR > light: 272 before 268, then 273-277; red dots. Menu: 272 shows the scene vs a
  clear day and ours vs the game's; 268 "(the game's only)" with ours.
- User: blinks and brightness wandering in a storm. Log: the game's value as read by our pass jumped 2.0 / 11.5 / 5.2
  (still scene); k (learned from it) wandered; startup ours 0.000 for ~30 s (k from a 0 read). Also 1.98aa's restore
  after the FIRST tone draw left every later reader in the frame with the game's jumping value.
  Key fixed -2.95 (log: clear day 2.0 @ -3.9 EV, storm 11.5 @ -6.5 EV: both -2.95); ours copied in before EVERY
  HDRToneMapping draw (ExpoGrab: ours bypasses the once-a-frame guard; AeRun computes once a frame, then copies);
  nothing put back (ours never reads the game's). AeAnchor default -3.8, used at once (no first-frame learning).
  The user's ini AeAnchor set to -3.6 (the learned value in the log; backup NewLook.ini.bak_ae).

### 1.98c: the game's own cloud layers, the bright outline round the city (2026-10-29)
- The game's 4 cloud layers (dark streaks among ours) now x SkyGameLayers (param 279, SKY & CLOUDS, default 0: none; SK12.w).
  The sky gradient, sun glow and the rest of the vanilla sky are untouched.
- The 1 px bright outline round buildings against a storm sky: hidden-by-the-city quarter-size pixels were marked "no cloud"
  (transmittance 1), and the sky's Catmull-Rom upsample (reaching 2 px out) mixed that clear sky into the sky pixels next to
  the city. clouds(): a pixel now counts as hidden only if nothing of the sky lies within 3 quarter-size pixels round it
  (8 more depth taps), so the edge ones are marched for real.

### 1.98c: the water's sky, its shimmer, the far mountains (2026-10-29)
- User: the river's reflections too contrasty and saturated, twitching, no screen-space reflections; the far mountain
  not taking our look (lit, hazy in a storm).
- The river PS (SHADERS1: RiverFloor / Surf textures) reflects the car's cube (ReflectionTextureSampler, t7) x the sky cube
  (cubeSkyReflectionSampler, t8) decoded as t8^2 x 4. The game fills that 128^2 cube with a variant of its sky shader
  ending in sqrt(sky x 0.25). Ours replaced all 3 variants and wrote linear values: the water squared our sky.
  SkyNoteGame finds the variant by a sqrt opcode (75) in its SHDR chunk (tested on the 3 blobs: only it); main()
  compiled once more with SKY_SQRT (SKY_OUT: sqrt(max(c,0) x 0.25)), g_skyPSk[2], bound for it in SkySubstitute.
- The reflections' views (SkyViews 2, no history) and the probe: SK8.y (the march's start) 0: the same dither every
  frame (it shimmered there, a new one each frame).
- The far backdrop PS (diffuse x (KeyLightColour x v3.w + ambient) + cube reflection x SkyReflectionAverage*, the fog
  from GradientTextureA, SunCoronaDirection; no shadow map): KlNote marks it (KlSh.bd): its fog in g_gf (grey under
  a deck), its KeyLightColour x g_klK as the glass (KlScale); in SkyReflBefore, since its gGlobalCB is the one the
  reflections' tint swaps (KlBefore skips that slot). Cache version includes g_klVer.
- Not done: SSR on the water (it is forward, after our passes; would need a water mask from a re-draw).

### 1.98c: our reflections on the river; the far mountains by our sun (2026-10-29)
- User (after the sqrt fix): the mountain's light follows the game's sun, not ours; the water still twitches, no SSR.
- The backdrop PS's v3.w is the VS's N.L by the game's key light. water.inc: PS_Backdrop, a copy of it (signature
  checked against the game's with fxc) with nl = saturate(dot(normalize(v4), -our sun)) (b12 BD0: g_sunOurs, on while
  our sun is up; else the game's v3.w). Swapped in BeforeDraw (BdBefore, after the cb swaps: they still apply),
  put back in AfterDraw. KlNote collects the backdrop PSs (g_bdPS). FarSunOurs (282, SUN & MOON).
- The river: its VS (found by the PS's signature: TEXCOORD6 in o4.z) gives o5 = ViewPosition - point. After each
  river draw in the main view: the same draw (Replay) into our R16G16B16A16F target (cleared at the frame's first),
  depth LESS_EQUAL, no write, PS_WaterMask: n from the two normal-map layers (t5/s0, as the game's) via TEXCOORD7..9,
  w = length(TEXCOORD5). t91 + P35 (LightCB grows by 16 bytes) in the air pass.
- PS_SSR / PS_SSRApply: where the target has water, the point is moved to its distance (dd scaled), gN up, standing
  water (wet, puddle, pWater 1, gloss 0.97), no paint, no edge test, n = lerp(up, its normal, WaterRipple).
  Apply: o.c x WaterReflect, o.k = 1 - F x vis: ours replaces that share of the game's (its car-cube reflection).
- WaterReflect (280, 1), WaterRipple (281, 0.35) in REFLECTIONS; red dots.
- Not verified in game yet.

### 1.98c: the reflections' sky probe faster; the game's sun / moon out of its reflections (2026-10-29)
- User: the river's reflection now works (FPS 87 / 77 / 65: no SSR + no clouds in the game's views / SSR, SkyViews 1 /
  SSR, SkyViews 2). The twitch is the reflections' sky: SkyViews 1 (the probe, with our clouds) updates slowly
  (a face every 4th frame, blended 0.25), SkyViews 2 (a march per view) is heavy and noisy. Wants 1 but 4-6x faster.
  Also: the game's sun and moon in the water where ours are not.
- SkyProbeSpeed (283, 1..6, SKY & CLOUDS after SkyViews): 1 as before; 2 a face every 2nd frame (blend 0.35); 3 every
  frame (0.5); 4 two faces a frame (0.6); 5 three (0.75); 6 all six each frame (1, no blend).
- KlVfxSkip: the game's effects with gVfxConstants + TonemapSampler (its sun / moon sprites) left out of its
  reflections' views while our sun is on too (before: only under our clouds).
- main(), the probe path (SkyViews 1 in the game's views): + our sun's disc (as the main view's), x the deck's factor;
  SK9.z there x g_csSunHere (our clouds between the camera and the sun). The probe already has our moon.

### 1.98c: SkyViews two modes; the game's moon out of its reflections; the car's cube for paint's misses (2026-10-29)
- User: the probe speed works. Wants SkyViews' 3rd mode (a march per view) gone: "the game's (default)" / "ours".
  The moon still in the water (from the game's reflection, not ours). Clouds in the car's paint beside a wall.
- SkyViews 0..1 (2 read as 1); menu text.
- SunSpriteSkip: the game's sun / moon sprite (g_flareSh[6], [7]) left out of every view but the main one while our
  sun is on (the main one: as before, by its occlusion texture).
- CrBefore: the game's own car cube (a render target: the 512^2 view round the player's car) kept (g_carCubeSrv);
  t92 + P36 (LightCB +16 bytes) in the air pass. SsrRay: a paint pixel's miss (off the screen / the sky) takes that
  cube along the ray (mip (1 - gloss) x 6) instead of the panorama, x CarCubeMiss (284, REFLECTIONS, 1).
- Build note: a failed build once still copied the old .asi with the new .hlsl (21:55:43); rebuilt and installed
  the pair at 21:55:57. The install step now copies only when build.bat exits 0.

- 1.98c fix: CarCubeMiss was put before SkyProbeSpeed in the table: 283 / 284 swapped (the paint setting showed under SKY
  and moved the probe's speed; the probe's speed, up to 6, went in as the cube's amount: overdone). Order fixed (283
  SkyProbeSpeed, 284 CarCubeMiss); the ini is by name. Installed 22:08.

- 1.98c (fix): KlVfxSkip went back to its 1.98o rule (only while the deck hides the sun). The 1.98c widening (any time our sun was on) also dropped the game's light sprites and coronas from its reflection views, so at night the car cube lost the city lights and the paint looked flat/matte (user screenshots). The sun and moon sprites are still left out by SunSpriteSkip.
- 1.98c: CarPaintReflections (109) seemed to do nothing (user). Cause: above 1 it only scaled the clear coat's Fresnel (4% face on) by up to 1.5x. Now between 1 and 2 it raises the coat's face-on reflectance from 4% to 30% (a mirror-like look for shots); at 1 or below nothing changes. Red dot added (kNewParams).
- 1.98c: the player's car paint got no SSR on a white 918 (rims and lamps did): PaintOf needs specular luminance over 0.1, and that paint's G-buffer specular is darker. New PlayerPaint(world, alb) in NewLook.hlsl: on the player's car (OnPlayer), from 0.5-0.7 m over its place up, lower only where the albedo is light (no tyres or dark plastic), times CarPaintReflections; max with PaintOf in PS_SSR (SsrRay) and PS_SSRApply. Both compile (fxc ps_4_0). User note: CarCubeMiss shows in the menu by its label, not its name.
- 1.98c: the cars' paint mask (water.inc), replacing PlayerPaint. By place it put the mirror onto the 918's rims, tyres, brakes and driver (user screenshots). The game's car PSs (CrumpleTextureSampler) split into paint (PbrPaintClearcoatSettings, PbrPaintDiffuseColour...) and other materials (PbrMaterialRoughness, Scuff...: rims, tyres, plastics). PaintNote (from SkyReflNote) lists the paint PSs. PaintAfterDraw replays each of their G-buffer draws in the main view (rt[2] bound) with PS_PaintMask (SV_Position only: the car PSs' input starts with it) into an R8 target, depth LESS_EQUAL, no write, cleared once a frame. t93 / P36.z. PaintAt() in NewLook.hlsl: the mask x CarPaintReflections, else PaintOf as before.
- 1.98c: paint finishes for the player's car (user request), params 285 PaintFinish (0 the game's, 1 pearl, 2 colour shift, 3 candy, 4 chrome), 286 PaintFinishStrength (0.7), 287 PaintFinishHue (0: the car's own). P37 in LightCB. Applied in PS_SSRApply on the paint mask x OnPlayer, through the dual-source blend: frame x k + add (k recolours the lit paint, add = our reflection tinted). Pearl: a pastel hue sheen turning with the angle; colour shift: the hue turns 0.4 of the wheel from face-on to grazing; candy: own/hue colour squared, darker at grazing, tinted reflections; chrome: frame x 0.08 + the reflection. REFLECTIONS menu, red dots. Untested in game at build time.
- 1.98c: paint mask fixes and finish colour UI (user screenshots).
  - Reflections through walls: a car drawn before a wall left its mask behind the wall. The mask is now R32F with the paint's depth (PS_PaintMask returns pos.z). PaintAt(uv, Sp, t1, dist) takes it only where its distance matches this pixel's (1% + 3 cm).
  - The finish skipped the sills: OnPlayer starts 0.2 m up. New OnPlayerBody (down to -0.4 m) for the finish; the mask already limits it to paint.
  - New 288 PaintFinishBright (1, 0.1..1.5) and 289 PaintFinishSat (1, 0..1). P38 in LightCB. FinishTint() applies them to the finish's colours.
  - Menu: MLine.bar draws a colour strip under 287/288/289 (the hue wheel, with a grey piece for 0 = the car's own; brightness; saturation) with a white arrow at the value. Shown in the advanced menu while a finish is on. GDI DIB pixels written directly; the text hash includes the three values.
- 1.98c: more paint finishes (user request). PaintFinish (285) is now 0..8: 0 the game's, 1 colour (plain recolour), 2 pearl, 3 colour shift, 4 candy, 5 chrome, 6 satin, 7 matte, 8 matte metallic.
  - Earlier numbers shifted by one; the ini stores the number.
  - The player's paint is told in the mask: PaintIsPlayer reads the draw's world matrix through DrawVs/WeCbNow and checks it is within 3.5 m (+ speed) of g_playerMat, as CarMapRecord does. Those draws write -pos.z (PS_PaintMaskP). P36.w says so; the shader then uses the sign instead of the box.
  - Matte kinds work in the G-buffer itself. Right after each player paint draw, PS_PaintMatte replays it with a blend of dest x blend factor: target 0 alpha (gloss) x 0.75 / 0.4 / 0.55, target 3 rgb (the game's baked clear-coat and env reflection, sqrt-coded) x sqrt(0.5 / 0.1 / 0.25), all lerped by strength.
  - In PS_SSRApply our reflection on that paint is cut by 50 / 90 / 75 %. The colour kinds recolour through k = own/base. Matte metallic gets a soft bright edge.
- 1.98c: the finish's colour moved into the G-buffer (user screenshots).
  - The problem: the car's mirror image in puddles kept its old colour, because SSR reads the frame before our recolour. The plate and badges were recoloured too.
  - Now, right after each player paint draw, PS_PaintColour replays it into target 1 (albedo, sqrt-coded) with SRC_ALPHA / INV_SRC_ALPHA, writing the finish colour.
  - Alpha = 1 - the paint PS's diffuse texture alpha. The game lerps the paint colour to that texture by its alpha (decals, plate, badges, livery), so decals are kept. Variants without a t0/s0 DiffuseTextureSampler use PS_PaintColourN.
  - The colour: the hue's (x 0.8), or with hue 0 the paint's own PbrPaintDiffuseColour, read through WeCbNow at the slot and offset found by reflection in PaintNote. Then saturation and brightness are applied (PaintTarget).
  - PaintFinish in NewLook.hlsl no longer recolours the frame (base = the new albedo).
  - Brightness (288) is now a percentage: 1..150, step 1, default 100. The user's ini 0.2 became 20.
- 1.98c: a dry square of road in front of the player's car again (user screenshot, view 39: the box reached past the nose). The wet ground's car test is now OnCarWet(world, ny): the height is measured along the car's own up (cross of its axes), so a slope or a pitched car no longer lifts the road ahead over 0.3 m. Up-facing surfaces count as the car only from 0.5 m (bonnet and roof are higher). Used by PS_SSR and PS_SSRApply's wetness; OnCar is unchanged elsewhere.
- 1.98c: the finishes' colour by angle moved into the G-buffer: it was put over the game's tyre smoke (user screenshot), since PS_SSRApply runs after the effects when ReflEarly (180) is off.
  - PS_PaintColour / N compute it (PFinish in water.inc), with cb b13 = 3 float4s. Inputs used: TEXCOORD0 (view vector) and TEXCOORD1 (the surface normal), as the paint PSs' Fresnel uses them.
  - Pearl: pastel tint; colour shift: hue by angle; candy: deeper, darker edges; chrome: dark base; matte metallic: bright edge.
  - PS_SSRApply keeps only their tinted reflections (add). The SSR reflections themselves still go over smoke unless 180 is on.
  - TODO: the finish reaches traffic cars pressed against the player's car (kept, the user likes it).
- 1.98c: the user's pass profile (2026-10-31 21:33, 2560x1440, no traffic note):
  - Day: NewLook 8.35 ms (the game alone 6.07); night 9.25 (6.57). For comparison, 1.98i without traffic: 7.59 / 9.42; 1.98h: 7.20 / 8.86.
  - The day growth is the grass: 2.46 ms in its pass, 1.56 ms frame by day, 1.77 at night. The user's ini has GrassDist 100 (default 18) and GrassDensity 5 (default 1); 1.97's log had 0.57-0.89 ms at the defaults. Without it, day ~6.8: cheaper than before.
  - Reflections 1.85 / 1.67 (unchanged). Lamps 2.11 at night at half res (1.98c-old full res: 5.22). Relief 0.45 / 0.56 (was 1.12 / 0.60). Our sky ~0.9 day / 0.56 night in the frame. The new paint mask and finish replays are not timed: "in the game's draws and untimed" is -0.62 / -1.05, so no sign of a cost.
- 1.98c: the pass profile's results in the menu. The user: after the full profile the menu said nothing (only Shift+B single-setting and Ctrl+B section results were shown).
  - PpReport stores each real setting's (not useAlt) whole-frame saving per scene in g_ppCost[p][day/night] with its error.
  - BuildMenu adds "costs: day X ms night Y ms" (~0 within 1.5 x the error; red over 1 ms) to the setting's row.
  - Held until the game closes (not saved).
- TODO: tyre smoke plan (user request).
- 1.98c: the grass cheaper (the user: "strongly optimise it without losing quality"; the log at 100 m / density 5: grass 3.4-5.0 ms over lawns, 394805 clumps a frame).
  - All N x N cells of every ring were drawn, each vertex of each blade fetching the map, the depth, the mask. Two thirds were behind the camera or outside their ring.
  - GrassTiles (CPU): each ring's cells in tiles of 8 x 8. A tile is kept if it lies within the ring (handover start .. outer edge, plus the clumps' reach) and not wholly outside the view (all 8 corners outside one clip plane; its height taken as 60 m under the eye to 15 over).
  - The kept tiles go into one dynamic per-instance buffer (R16G16_UINT, step 64; one ring's from its byte offset). vsBlade: cell = base + tile * 8 + (inst & 7, inst >> 3 & 7).
  - Blades indexed (DrawIndexedInstanced): a near blade's 3 triangles share its 5 corners (9 vertex shader runs before); the far ones 3 (from index 63).
  - The look is unchanged.
  - Profiler: PR_GRASSMAP "grass map (in grass)" (the scatter, the history, the mips) apart.
  - Log: "N clumps last frame (tiles drawn of all)".
  - Builds; the grass shaders compile with fxc. Backups *_v198c15. Installed 21:54 (the game closed).
- The user: the shadows and puddles show "through" the grass, as if it were transparent. Not found in the code. The blades write the G-buffer and depth before the game's lighting; lawns have no puddles; their shadows are the ground's at their height.
  - Candidates:
    - the far rings are sparse: coverage relative to the first ring 57 / 34 / 18 / 7 % (blades a clump x width / cell area), so at 40-100 m the ground shows between them;
    - the blades' colour and baked light are the ground's at mip 2-4 (1.6-6 m at a 202 m map): whatever is on the ground is on them, blurred.
  - Asked for a screenshot (Grass 1 / 0).
- 1.98c (grass, after the user's screenshots: blades see-through above a line on the screen where the ground behind them stops being lawn; the road's puddle reflections and the pink car's paint on them; view 31's map lawn (red) a blob spreading onto the car and to the screen's edges; on a sloped lawn a staircase of squares).
  - Its cause, from the log: "the depth read is not the depth the blades write". The game's lighting and all our passes read a depth texture the game copied before the blades. Everything after the G-buffer lit, shadowed and reflected the blades as what stood behind them.
  - GrassDepthOut: after the blades, the depth they wrote (the DSV's texture) is copied over the depth read (CopyResource) when size, mips, samples and format match. Both formats and the outcome are logged once ("grass: the depth read WxH format ..."). Explains the TODO's open items too (a puddle and the car through the blades).
  - SoftGroundW (the lawn by the map from above): the map's first level filtered (the 2nd where the first saw nothing), lawn ratio smoothstep 0.6..0.85, only -0.4..+0.3 m round the ground. Its 3rd level and up to 1.3 m over the ground had made it a blob 1.5-6 m round the lawns at 100 m. The blades are the screen test's now.
  - The blades' foot height: the map filtered between texels at its level (SampleLevel A, x / z). Load stood them in steps of a texel (0.4 m at 100 m) on slopes.
  - Tiles: their height range is 6 m + 30 % of the distance under the eye to 3 m + 20 % over it. Only 3235 of 6480 tiles were culled with 60 m / 15 m.
  - The map's scatter: every 4th pixel each way, from a corner turning over 4 frames (WND.zw). The even pixels are covered in 4 frames and the map keeps them; the map was 0.7-1.2 ms. The user's log 1.98c15: grass 1.6-2.8 ms with the map 0.7-1.2 (was 3.4-5.0).
  - Builds; the grass shaders and PS_SSRApply / PS_SSR / PS_WetGlossMul compile with fxc. Backups *_v198c16. Installed 22:04.
- 1.98c: the user after GrassDepthOut (its log: format 44 both, "the blades' copied over it"): still see-through (the car and the sky through the blades), still the staircase (a square notch at the lawn's edge).
  - So the blades were drawn too late. At the sun draw the game had already put the sky, the baked light and the cars' reflections into the picture behind them, and the sun's light was added on top.
  - GrassEarly (BeforeDraw, first): after the main G-buffer's terrain draw, the first draw whose RTV 0 is not a G-buffer target and whose PS reads the depth read or a G-buffer target (by resource) gets the blades first. GrassBeforeSun only draws them if that never happened.
  - Logged every 20 s: "drawn N times at the G-buffer's end, M at the sun draw".
  - The grass share: the terrain's mask sampled by our linear wrap sampler at s15 (saved and restored around the replay), not the game's (its squares: the grass in steps).
  - Builds. Backups *_v198c17. Installed 22:11.
- 1.98c: the user: "drawn 1168 times at the G-buffer's end, 0 at the sun draw", every problem the same. So neither the depth copy nor drawing at the G-buffer's end is the cause of the see-through.
  - Diagnostics (grass.inc GrassDiagSrvs, every 30 s): the textures (t0..15) and targets (o0..7, depth) bound at:
    - the G-buffer's terrain draw (before ours);
    - the draw the blades now go before;
    - the sun draw.
    Each with its size, format, and which of ours it is (G0..G3, DSV, depth read). The frames counted in the "drawn" line (the blades may be missing on some).
  - Staircase: a seen foot takes the grass share from the screen mask at its pixel. The map's texel at the first level with data (0.4-1.6 m at 100 m; coarser since the scatter is a quarter a frame) set the share: squares.
  - Builds; vsBlade compiles. Installing when the game closes.
- 1.98c: the user's diag lines and views.
  - The G-buffer is the 4 targets (f27) + the DSV (f44). The blades go before the sun draw itself (deferred_* shader: reads the depth read, G0..G3; writes the picture, 2560x1440 f1). So the lighting reads our blades.
  - View 7 (the game's sun light) still shows the background through the blades.
  - So the picture already held, before the sun draw, what the game drew there by the depth without the blades: the sky, the roads' and the cars' reflections. The sun's light is added on top.
  - psClear (vsFull): before the sun draw, the picture (the sun draw's target, at the frame's size) is cleared to 0 where a blade is. A blade's pixel: the mask's x = 1 and its depth changed from the copy before the blades (g_grassMaskB). Logged twice ("the picture under the blades cleared / not cleared").
  - Builds; psClear compiles. Backup grass_v198c18.inc.bak.
- 1.98c: the user after psClear: "the picture under the blades cleared" logged, nothing changed; asked for every debug and check.
  - Found: view 7 is ours (sunOrig = U * gOrig * F from the G-buffer in PS_Sun), not the game's picture. Its blades see-through too, so even our sun pass's inputs mix them with the background.
  - The order: the game's sun draw, then our SunPass in AfterDraw.
  - GrassDebug (290, MATERIALS after the grass's settings; red dot):
    - 1: the blades magenta in the G-buffer (vsBlade, WND.z).
    - 2-5: the picture copied after the blades and the clear / after the game's sun draw / after our sun pass / after the air, put back (CopyResource) before the game's final draw.
    - 6 / 7: the albedo target copied right after the blades / at the game's sun draw, drawn into the picture (rgb^2 x 2) before the final draw.
  - Log (20 s): the game's sun draws, its draws into the G-buffer after the blades (and the first one's PS), the frames.
  - Diag every 30 s while the debug is on: the final draw's textures and targets.
  - Builds; vsBlade and the show PS compile. Backups *_v198c19.

- 1.98c grass see-through, round 2 (user test of the debug):
  - Mode 1 (blades magenta, normal up, alphas 1) gave solid blades; modes 2-7 changed nothing. So the blades' coverage, depth and timing are right: the see-through comes from the VALUES they write (copied from the ground's map).
  - Modes 2-7 showed nothing because the game's final draw (DOF, g_DOF_True_K4K) reads its own 2560x1440 f9 copy of the picture (f1), made earlier: the snapshot put back at the final draw was never seen.
  - What the channels are (from our PS_Sun): G1.a = the game's AO / sun term (F = 1-(1-D.w)*0.8, the sky light x D.w); G3.rgb = the additive buffer (added squared); G3.a = the material flag (> 0.992: Ashikhmin); G0.w = gloss (power = 2^(11-11w)).
  - GrassDebug 290 now 0-14: 1 all magenta; 2 albedo magenta; 3 additive G3 magenta; 4 no additive; 5 normal up; 6 both alphas 1; 7 G1.a 1; 8 G3.a 1; 9 matte, no specular; 10-12 the picture before the game's sun draw (now at its BeforeDraw, after the game's draws before it) / after it / after our sun pass; 13 / 14 the albedo after the blades / at the game's sun. Shown at our air pass's end (GrassDbgStage 5), not the final draw.
  - Builds; vsBlade compiles. Backups *_v198c20.

- 1.98c grass see-through, round 3 (user screenshots of 4, 5, 11, 13, 14):
  - 13 / 14 (the albedo after the blades / at the game's sun draw): solid blades. 4 (no additive) and 5 (normal up): still see-through.
  - 11 (the picture right after the game's sun draw, before any of ours): a level shadow edge runs across the blades, and the tree and lamp post behind them show in their light. The game lit the blade pixels by the depth of what stood BEHIND them (the shadow-map lookup at the background's position). Mode 1 looked solid only because its magenta additive (G3, added squared) swamped the light.
  - So the depth the lighting reads did not hold the blades, despite GrassDepthOut's copy at the blades' end.
  - GrassSunDepth (BeforeDraw of the game's sun draw): its t0 (the depth it reads) gets the G-buffer DSV's contents (the blades in it) copied in, when it is a texture like it. It counts whether t0 is the texture GrassDepthOut copied into, and logs that every 20 s.
  - GrassDebug 15: that depth copied before our copy, drawn at our air pass's end: on the mask's pixels green where it equals the blades' depth (mask.y), red where it does not.
  - Builds; the check PS compiles. Backups *_v198c21.

- 1.98c grass see-through, round 4:
  - Log: the sun draw's t0 was the texture GrassDepthOut copied into, every frame (1233 / 0 / 0). So that copy hit the right texture, but the game wrote it again between the blades and its sun draw.
  - With GrassSunDepth the near grass is solid (user screenshot). Still see-through: a screen box where the game's reflections of the cars on the wet road are, drawn before its sun draw, so by the overwritten depth.
  - Mode 15 tinted the whole picture red, not only the lawn (unexplained; the debug draw at the air pass's end).
  - GrassDepthWatch (every draw after the blades until the sun draw, in GrassDbgAfter) notes writes to the depth read: a draw with it the depth target (depth or stencil write on, not a read-only DSV) or a colour target. GrassNoteCopy (from the CopyResource / CopySubresourceRegion hooks) notes copies into it whose source is not the G-buffer DSV. Before the next draw that reads it, the G-buffer DSV is copied in again. Logged every 20 s with the first writer.
  - Builds. Backups *_v198c22.

- 1.98c grass see-through, round 5:
  - Log: no writes to the depth read between the blades and the sun draw (0 / 0 / 0). The diag shows why: the draw the blades go before IS the game's sun draw (ps 4DD31638, the same textures). GrassDepthOut and GrassSunDepth run in the same BeforeDraw with no game call between them.
  - Yet mode 15 (taken after GrassDepthOut, before GrassSunDepth's copy) was red on every blade and green on the bare lawn, near and far. So GrassDepthOut's copy did not happen.
  - The cause: its static state locked at "not copied" after any one frame where the sizes differed (a menu or a load), and it logged only the first time. g_grassDepthOutRes stayed the old pointer, which is why the sun-draw counter still said "the one the blades went into".
  - Fix: checked every call, logged on change, counted (copied / not) in the 20 s log. GrassSunDepth kept as a second guard.
  - Mode 15's red tint over the whole picture is bloom from the bright red / green written into the HDR picture.

- 1.98c grass see-through, round 6 (the likely root cause):
  - User: no change; in mode 15 the blade colour goes by HEIGHT, not distance: green at the feet, red up the blade. So the depth holds no blades at all, only the ground. At the foot a blade is within tolerance of the ground; up the blade the ground behind is farther.
  - The copies were fine; the source (the G-buffer DSV) never had the blades. The likely reason: the game's G-buffer DSV view (captured at the terrain draw) is READ-ONLY (its depth comes from a pass before it). The blades passed its depth test but their depth writes were silently dropped. The G-buffer colours (albedo etc.) still came out solid.
  - Fix: GrassNoteGb logs the view's format and flags. When it is read-only, it makes a writable DSV of the same texture (Flags 0), cached while the texture is the same. The blades draw with it, so they now write depth (and the terrain's stencil, 1.97m).
  - Not verified in game yet. Backup grass_v198c24.inc.bak.

- 1.98c grass see-through, round 7:
  - User: nothing changed; asked to recheck the whole method from scratch, since the fixes may be in the wrong place.
  - Log: the G-buffer's DSV is format 45, flags 0 (already writable, so round 6's guess was wrong). The terrain's depth test is 4 (LESS_EQUAL); the blades' state writes depth (ALL) and stencil 144. The blades' depth copied into the depth read every frame (941-1041 / 0 per 20 s).
  - The earlier car-paint case (3707: a car drawn before a wall left its paint mask behind the wall) was the same kind of thing: a screen mask from an earlier draw, valid only where the depth still matches. Here every depth-matched test of ours (SoftGroundPx, PaintAt) and the game's lighting need the depth read to hold the blades.
  - GrassDepthProbe (mode 15, every 3 s, at the sun draw before our copy there): staging read-backs of the DSV, the depth read (t0), the mask and the mask before the blades. On the blades' pixels (mask y changed by them) and the bare lawn's, it counts DSV = mask y, read = mask y, read = DSV, and logs one failing blade pixel's values. No shader of ours is involved.

- 1.98c grass see-through, round 8: the probe settles it.
  - User log: on the blades' pixels (101 247), the G-buffer depth = theirs 101 247; the depth read = theirs only 10; read = G-buffer depth 0. On the bare lawn (797) all equal.
  - So the blades ARE in the G-buffer's depth, and our CopyResource(depth read, G-buffer depth), called every frame and counted, leaves the read unchanged. Every depth-based test (the game's lighting and shadows, our SoftGround, puddles, SSR, air) saw the ground behind the blades. That is the see-through from the start.
  - Probe extended: logs both textures' format, bind, usage, misc and CPU flags and mips, then does a CopyResource(read, G-buffer depth) right there, reads it back and counts equal pixels (does the copy work at all?).
  - GrassDepthOut: when the read can be a depth target (BIND_DEPTH_STENCIL, R24G8_TYPELESS), a D24_UNORM_S8_UINT view of it and a full-screen pass (vsFull + PS writing SV_Depth = mask y where mask x >= 0.999 and mask y changed from the copy before the blades; depth ALWAYS, written, stencil off) write the blades' depth into it. Otherwise it falls back to CopyResource. Logged when the way changes, with the bind flags.
  - fxc ps_4_0 compiles; builds; installing when the game closes.

- 1.98c grass see-through FIXED (user confirmed: the grass is solid now; only its edges against the reflections are pixelly).
  - Log: the blades' depth goes into the depth read by the pass (SV_Depth from the mask). The read's bind flags are 0x48 (DEPTH_STENCIL | SHADER_RESOURCE).
  - Root cause, for the record: CopyResource from the G-buffer's DSV texture into the depth read (both R24G8_TYPELESS, same size) did nothing, silently. Every fix before (the copy at the blades' end, at the sun draw, the writable view) built on that copy.
  - GrassSunDepth's copy removed (a no-op); its counter and the probe stay for now.
- 1.98c: squares at the lawn's kerb edge (user screenshot: a stepped notch in the grass along the kerb).
  - vsBlade dropped a blade when the map's first level with ground seen held no lawn (a.z: 0.4 m texels at 100 m), before its foot's screen test.
  - Now: the height, share and colours come from the first level with lawn (Lh, up to 4); the map's no-lawn rule applies to unseen feet only. A seen foot is decided by the screen mask alone. Colours from mip max(L, Lh) (2..4).
- 1.98c: "sticking" (the map's lawn, lawnW, spreading onto car sills and kerb sides): in PS_SSR and PS_SSRApply, lawnW now x saturate((n.y - 0.8) x 10), up-facing ground only. The blades and lawns are lawnP's (the screen test) now that their depth is right.
  - fxc: vsBlade, PS_SSR, PS_SSRApply compile. Builds. Backups *_v198c26. Installed.

- 1.98c user (after the kerb fix): the edge is straight now in most places; in some a strip along the kerb has no blades, with a sharp vertical step on the screen. "Still sticks to the screen." New: driving, the grass ahead changes height "like a wave".
  - The wave: the rings' coverage (blades x width per ground) was 100 / 70 / 40 / 20 %. Ring widths were x1.6^l; the clumps 2^l apart had 7, 12, 18, 24 blades. Each ring's edge rides with the car. Also the far edge shrank every clump with the distance (75-100 m).
    - cb[51] (LV.w, the width) = 7 x 4^l x 1.4 / nb (1.4: a near blade's 3-triangle shape against a far one's single triangle), at most 10: 1, 3.3, 8.7, 10.
    - The far edge (fade): clumps drop one by one by a threshold (Hf lk+42, each growing in over 1/12 of it), not all shrinking.
  - GrassDebug 16 "why blades drop" (WND.z bit 128): blades drawn instead of dropped, coloured by the reason. Red: the screen mask is not lawn (m.x < 0.02). Blue: the lawn's depth is not the pixel's. Cyan: the ground seen there lies far behind the foot. Magenta: an unseen foot, the map's rule. Orange: share. Kept ones are green (seen) or yellow (map).
  - vsBlade compiles. Builds. Backups *_v198c27. Installing when the game closes.

- 1.98c user (GrassDebug 16 shots): the yellow blades (an unseen foot, the map trusted) are the "sticking". They sit round the car's outline on the road (feet hidden behind the car) and on the kerb at the screen's bottom (feet below the screen). Magenta (dropped by the map rule) cut real lawn along the screen's bottom.
  - Cause: for an unseen foot the map was trusted on any lawn in the texel (a.z > 0). Behind a car it accepted up to level 2 (1.6 m texels), so the lawn spread past the kerbs. Below the screen, ground the map had not seen yet was dropped.
  - Now:
    - edgeLawn: a foot off the screen but within 1.3x of its edge (NDC) is tested on the screen mask at the nearest edge pixel (lawn, its depth the lawn's). It is drawn white in mode 16.
    - The map (mapOk): level 0 only (behind a car or post, level 1). The lawn's part of the ground seen, filtered between texels (tA SampleLevel at L: z / y), must be >= 0.5 at level 0 and >= 0.8 at level 1.
  - vsBlade compiles. Builds. Backup grass_v198c28.inc.bak. Installing when the game closes.

- 1.98c user: the screen-bottom blades are white now (edgeLawn). The wave got STRONGER ("too strong a change of quality"). And a pixel ripple on the blades (dark dots; the grass looked soft before).
  - Wave: the coverage-matched widths (x3.3, x8.7, x10 single triangles) made a coarse step at each ring. Now:
    - ring 1 (6-20 m) has the near blades' shape (5 corners), 10 a clump, x2.4 wide (86 % of ring 0's cover);
    - rings 2 and 3 have single triangles, 24 a clump, x4.5 and x8;
    - the hand-over band is 0.4 of the inner ring's radius (was 0.2): a ring starts at 0.6 R_inner (rIn, cb[48]), its grow-in span lb = LV.x x 0.4/0.6;
    - the index buffer has 10 near blades (90 indices), then 72 identity indices from 90.
    - Draw: vpb 5 gives nb x 9 indices from 0, vpb 3 gives nb x 3 from 90.
  - Ripple: with the blades in the depth read, the screen AO, contact shadows and relief speckled them. PS_Sun scales ao and contact to 0.2 of their strength on SoftGround (after the car's 0.3).
  - MSVC C2026 (literal > 16 KB): kGrassDrawSrc split before vsBlade into two concatenated raw strings.
  - fxc: vsBlade, PS_Sun compile. Builds. Backups *_v198c29. Installed.

- 1.98c user: the ripple is worse in the sun, fine in shade ("can the grass ignore AO?"). The wave: the coarse clumps sink into the ground and the fine ones grow up, each its own size; they should just swap.
  - PS_Sun: on SoftGround, ao and contact are set to 1 (no screen AO, contact shadows or relief on the blades; the shadow maps stay). The dots in the sun were the contact rays to the sun hitting the next blades.
  - vsBlade: the ring hand-over is binary per clump. Outer: drawn when dist >= LV.x + (0.05 + 0.9 Hf) lb. Inner: drawn when dist <= LV.y - band + (0.05 + 0.9 Hf) band. Each clump is at full height or absent. The far edge is the same (dropped when fade < Hf, fk = 1).
  - fxc: vsBlade, PS_Sun compile. Builds. Backups *_v198c30. Installed.

- 1.98c (v198c31): the grass after the binary swap (the user: the wave better; the far blades "huge triangles"; the ripple in the sun still there; asked for the full quality to 50 m).
  - New 291 GrassNear "full detail to, m" (10-50, default 10, red dot): the first ring's radius. Each ring has about the same clumps (R0^2/s^2), so the cost grows with R0^2 but fewer rings are needed: estimated at GrassDist 100: the blades' cost x3 at 20-25 m, x4.4 at 30 m, x5.7 at 50 m (the blades were 1-1.6 ms of the grass's 1.6-2.8 at density 5). N cap 400 -> 1600, kGrassTileMax 16384 -> 65536.
  - Far rings (2+): 32 single triangles x2.6 / x3.6 wide (were 24, x4.5 / x8). Index buffer 90 + 96.
  - Ripple: blades never thinner than about 1.2 px (width from fc.w and |R0.xyz|); the normal's tilt 0.4 -> 0.12 over 25 m; per-blade shade fades out by 36 m; gloss at most broad (G0.w >= 0.75), spec 0.15 -> 0.08.
  - Not yet checked in game.

## 2.0.0-dev.1 (2026-11-01, built as "1.99"): getting ready to publish; the split view honest
- Version strings 1.99 (title, log, bench / profile files). Not packaged yet: waiting for the user's check in game.
- Menu dots (user): the last published version is 1.98. Green (C_NEW): new or changed since 1.98: 109 (CarPaintReflections above 1), 271 CarCare, 272-277 our eye adaptation, 279 SkyGameLayers, 280-281 the river, 282 FarSunOurs, 283 SkyProbeSpeed, 284 CarCubeMiss, 285-289 paint finish. Orange (C_EXP, kExpParams): the grass 261-264 + 291 and WEATHER 208-216, 237, 238 (experimental), as in 1.98. A legend line under the title ("new since 1.98", "experimental"). ParamDot() replaces IsNewParam().
- Release cleanup: 270 CarTest and 290 GrassDebug out of the menu (kept as ini values: keep them 0 in the shipped ini); views 39-41 (cars' tests) out of the U list; rain.inc's "car boxes" log out; grass: GrassDepthWatch (per draw), GrassNoteCopy (texreplace's copy hooks) and the GrassDiagSrvs lists no longer called, the 20 s summary without the depth-watch lines.
- Split view (view 1, the user: "the original on the left is not quite the original"). Since 1.98 much of ours lives in the game's own draws, so it showed on the left too. Now:
  - SplitBegin / SplitEnd (newlook.cpp): for a draw whose viewport is the game's picture or the back buffer, the rasterizer state's copy with a scissor (cached per game state, its own scissor intersected) and the right or left half.
  - SplitGameDraw (in the 4 draw hooks, after BeforeDraw): a game draw we changed (our PS bound instead by HkPSSetShader: sky, parallax, buildings, headlights (g_psFin != g_lastPS); or the wind GS, the game's puddle map, the headlights' blend, the exposure, the flare / corona VS, the reflections' tint, the glass's key light, the cars' cube, the fog gradient, the backdrop) or left out (the sun / moon sprites): ours on the right half; then the restores AfterDraw would do (no-ops after) and the game's PS; its own on the left; ours bound again.
  - The exposure: ExpoKeep saves the game's 1x1 before ours goes in (g_eaSave / g_eaRestore), put back between the halves.
  - Ours into the game's picture / G-buffer on the right half only: the blades, the paint colour and matte replays, the wet gloss (x a, + b), the car's glass drops, the rain streaks / splashes / lens drops (ReplaySplit or SplitBegin round the draw). PS_SSRApply returns untouched on the left (as PS_Sun, the air, the grade did).
  - The game's sun-shadow casters are not left out in the split view (SkipGameShadows' skip off): its left half lit by its own maps.
  - Still shared by both halves: what the game draws into its reflection views and cube maps (our sky there), the textures replaced from replace\, the world editor's changes.
- Other views checked against the newer passes: AO / contact (2, 3) show the values after the lawns' and cars' overrides; the reflection views 28-32 include the river; the debug views keep the game's exposure at 1 and ours off. No change needed there.
- fxc: PS_SSRApply compiles. Builds; installed.
- TODO: the grass's clump pass (full detail far out, cheaply).
- Texts: publish/nexus/update_1.99.txt (EN + RU), publish/github/release_1.99.md.

## 2.0.0-dev.2 (2026-11-01): the version scheme; grass on the dense green lawn texture
- The user: 1.99 checked, all fine (split view, dots). Asked for a sound version scheme.
- VERSIONING.md (new): MAJOR.MINOR.PATCH + "-dev.N" for test builds; no letters, no number reused. Why: the decimal-looking
  1.07 .. 1.98 ran out at 1.99, and the letters meant both pre-release builds (1.98a .. ab) and, after 1.98, a fix zip
  (1.98a, 1.98b) and a long feature run (1.98c, 31 builds). This release becomes 2.0.0 (1.99 never published).
- NL_VERSION (newlook.cpp) used by the menu's title, the log line, the bench and profile files. Texts renamed:
  publish/github/release_2.0.0.md, publish/nexus/update_2.0.0.txt (the scheme mentioned in the GitHub one).
- Grass missing on some lawns (user's Shift+X there): the draw's terrain shader has Tiling1 = 881af2945adab64f, a dense
  green grass texture, red in the mask (the lawn's main layer); only a2b6bb46a43d55e5 (Tiling2 here, patchy grass)
  was known as grass. Added to g_grassTex (2 now). Tiling3 9a6614fbc95af39c (dirt with sparse grass, the paths) left out.
- Builds; installing when the game closes.

## Release 2.0.0 (2026-11-01): the author's settings as the defaults
- The defaults in the g_p table (newlook.cpp) are now the values in the author's NewLook.ini (130 changed), except the
  menu / test ones (MenuAdvanced, Sec*, SunPathDebug, SkyTest, PerfTest, CarTest, GrassDebug) and Grass (0: off).
  WEATHER off (the author's ini has SecWeather=0; its default made 0 too). PaintFinish 0 (the author's 3 not taken: players keep the
  car's own paint by default; the user's request after packaging).
- The included NewLook.ini: the author's, with Grass 0, PaintFinish 0, the tests 0, Enabled 1 and ShowOverlay 1 (1.98's had
  Enabled=0: the mod was off after install until Y), SkyOvercastExpo (gone) dropped.
- NL_VERSION "2.0.0". Release notes with the new defaults and the known issues (the paint finish spreading to traffic
  cars pressed against the player's car; the grass's ripple, its sticking at the edges, blades on kerbs and paths).
- Packaged: publish/release/NewLook_2.0.0(.zip); the repo copy, CHANGELOG, READMEs and the Nexus texts refreshed.

## 2.0.0 (rebuild, 2026-11-01): every section off is the game alone again
- The user at 5120x1440 (RTX 3080): 118 FPS without the mod, ~30 with it, ~90 with every section off. The log: with
  all off, the grass still drew (1.6 ms of ours + its work in the game's G-buffer): Grass (261) was in no section's
  kill list. Added to the kill lists: MATERIALS + Grass; REFLECTIONS + WaterReflect, CarCubeMiss, PaintFinish;
  SUN & MOON + FarSunOurs; COLOUR + AeMode 0 and EyeAdapt 1 (the game's eye adaptation).
- Why one section off saves little: our full-size sun pass runs while any of 11 sections is on (SecSunPass), and the
  half-res pass while any of AO / sky occlusion / bounce / the shadow mask is; their cost goes only with the last.
- The profile at 5120x1440 (day): ours 13.6 ms: half-res pass 3.0, reflections' rays 2.5, sun pass 2.3, grass 1.6,
  shadow mask 1.0, refl. apply 0.9, air 0.8, look 0.7. Every pass scales with the pixels (3.6x 1080p's).
- The new defaults (the user's values) are above Ultra in the costly ones: ShadowDistance 810 (Ultra 450),
  ReflectionScale 100, SsrRay 380 (Ultra 250), BounceLight 4, ShadowFarBudget 400. Asked the user whether to ship
  Quality High instead.

## 2.1.0-dev.1 (2026-11-01): the checkerboard: the half-res pass and the reflections' rays over 2 frames
- The user (5120x1440, 120 -> 30-40 FPS) chose plan items 2 and 3 (TODO: Optimisation). Both passes drawn into a
  target half as wide: each texel is the left or the right one of its 2 pixels by the pair of rows and the frame
  (CbOff: ((y >> 1) + frame) & 1; pairs of rows so a 2x2 quad moves alike and the derivatives stay exact). CbMove
  shifts t0 / t1 / pos onto that pixel (by ddx x (off - 0.5) / 2); Size is the narrow target's, so ProjSetup's
  pixel offsets, SceneDist and the uv maths hold unchanged. CbPix: the full-width pixel for the noise (Ign) and
  ScreenGI's 4x4 pattern.
- PS_CbFill (new, t94..t96, P39.y the narrow width) puts them back at full width into the old targets (g_hrt[0..1];
  g_ssrRT[0], g_ssrAux, g_ssrHit): this frame's pixels as drawn, the others from the left / right neighbours (both
  drawn): averaged where both are this surface (distance within 3 % + 0.1 m), else the nearer; the 2nd / 3rd
  targets from the picked one (the hits' packed w is not averaged). The blurs' history (AO 85 %, bounce, the
  reflections' 90 %) settles them; nothing after them changed.
- New: HalfChecker (292, AO section, "AO, sky occl., bounce: 2 frames") and SsrChecker (293, REFLECTIONS, "Reflections:
  rays over 2 frames"), both on; green dots; in the pass profile (Ctrl+Shift+B) as A / B tests. LightCB + P39.
- Expected at 5120x1440: half-res pass 3.0 -> ~1.6 ms, rays 2.5 -> ~1.4 ms. To check: shimmer on sharp mirrors and
  at edges while moving (the filled pixels are a neighbour's for a frame), the history after a cut.

## 2.1.0-dev.2 (2026-11-01): the half-res pass by samples, not pixels; the rays' filled pixels from the history
- The user (dev.1, now at 2560x1440, ~75 FPS by day): strong stair-steps in the reflections (the car's deck, the road
  markings by the car), stripes crawling on the walls from the shadows, no FPS difference seen. The log: half-res
  1.3-1.8 ms, reflections 0.8-1.15 at 2560x1440: some saving, less than hoped.
- The stripes: PS_ABlur keeps a history for AO / sky occlusion (x) only; the contact shadows (z) and shafts (y) took
  the drawn half and the copied half in turn every frame. The half-res pass is back on every pixel; HalfChecker (292,
  "Sky occl., bounce: over 2 frames") now halves their samples instead (P39.z): SkyVis 2 opposite directions of its
  4 a frame (the other 2 the next), ScreenGI the even / odd of its 8. Their blurs' history adds them up.
- The rays (SsrChecker) keep the checkerboard; PS_CbFill marks a filled pixel (its ray length -1 - it, R16G16F) and
  PS_SSRBlur takes the history whole there (clipped to the neighbourhood) when it fits, the neighbour's copy only
  when there is none. A sharp hit between two of the same surface: their places' middle.
- TODO: the windscreen seen from inside reflects what is under the car, hugely magnified (the user).

## 2.1.0-dev.3 (2026-11-01): the rays' checkerboard off by default
- The user's pass profile (dev.2, 2560x1440, RTX 3080): the game 6.1 ms, NewLook 7.1 by day / 7.7 at night.
  "Sky occl., bounce over 2 frames" saves 0.43 ms by day / 0.29 at night (no artefacts reported: kept on).
  "Reflections: rays over 2 frames" saves 0.21 / 0.37, and the stair-steps stay along the reflections' edges (a car's
  sill in a puddle: the filled pixels there have no fitting history and take a neighbour's): SsrChecker 0 by default,
  kept as an option.
- The profile's biggest now (by day): grass 1.29 (on in the user's ini), our sun pass 1.21, clouds 1.00 ("no cloud
  march" saves 0.88), reflections 1.89 in all, half-res pass 0.80, sun shadow mask 0.56.

## 2.1.0-dev.4 (2026-11-01): the clouds' march over 2 frames (SkyCloudHalf, 294)
- The user: go on with the clouds (1.0 ms by day at 2560x1440, SkyCloudRes 80 %). How they ran: the march at half the
  cloud picture's size each frame (one quarter-size pixel of each 2x2 in turn, SK7.yz), the resolve without history
  since 1.98j (with it they shook and the buildings' edges smeared up into them).
- Now (SK11.w): the march drawn into half its width, each texel the left or the right march pixel of its pair by the
  pair of rows and the frame (CloudOff; the dome point moved along ddx as CbMove), no 2x2 turn with it (SK7.yz 0.5).
  resolveHalf: this frame's marched pixels round it (4 x 2, a tent 2 wide along the rows) give the picture; the last
  picture where this direction was (reprojected at the clouds' base, as before) half of it, held within those
  pixels' range (+10 %). Next to the city (a hidden march pixel round it) this frame's alone (no smearing there).
  cs->hist kept on for the main view with it.
- sky.inc's kCloudCommon split into three literals (MSVC's 16 KB limit: C2026).
- Menu: SKY & CLOUDS, after the cloud resolution; green dot; in the pass profile as an A / B test.
- User (dev.4): a slight loss in the clouds' quality, acceptable; 82 -> 86 FPS looking at the clouds, hardly any
  difference in normal play. Kept on by default.

## 2.1.0-dev.5 (2026-11-01): the sun pass, a lean shader

- PS_Sun was 78 temp registers (~10440 slots, fxc ps_4_0): the debug views (mode = L2.w) and the lamp code kept every
  value live. New compile-time variants (SUN_LEAN macro, kShList gets an int lean; g_psSunLean[2][4]):
  SUN_LEAN 1 = mode forced 0 (69 regs, ~9530 slots); SUN_LEAN 2 = also no lamp block (lampAll/LampShade/LampOne/GlowAt)
  (45 regs, ~7490 slots). Chosen in the sun pass when g_view == 0 and SunLean (295, on): variant 2 when cb.P8[0] == 0
  (no lamp pass this frame: by day), else 1. Captures (shots) keep g_psSun[0]. Menu: AO section after 292 (green dot);
  pass profile A/B "sun pass: lean shader (off: costs)". Same picture expected; to measure: day and night profile.

The user (dev.5): FPS did not change at all (the sun pass is fetch-bound, not register-bound).

## 2.1.0-dev.6 (2026-11-01): three cuts from the dev.2 QHD profile

- AirMerge (296): PS_SSRApply and PS_Air bodies made functions (SsrApplyAt, AirAt); PS_SSRAir draws both in the
  reflections' dual-source pass: c = air.rgb + refl.c * air.a, k = refl.k * air.a (one frame read/write less).
  Only g_view 0 with reflections on; the glow check (P10.y / t41) moved before the reflections.
- SunMaskHalf (297): SunMaskAt(..., par): PS_SunMask takes the even/odd 8 of the 16 Vogel taps (caster search and
  the penumbra disk) by frame (P39.w & 1); PS_SunTemporal averages them. PS_SunUp's full-size fallback keeps 16.
- ReliefSky2 (298): relief's sky part 2 opposite directions turned over half a circle (P39.w & 2), was 4 over a quarter.
  (Moving it to the half-res pass rejected: its detail is 1-2 pixels.)
- All three in the AO section after 295, green dots, A/B entries in the pass profile.

dev.6 profile (the user: 81-82 FPS at QHD, was ~75): AirMerge saves 0.30 ms of the frame by day and night;
ReliefSky2 0.14 day / 0.26 night; SunMaskHalf ~0 in the frame (the mask pass itself -0.08: the taps are not its
cost): its default set to 0 in the source (next build).

## 2.1.0-dev.7 (2026-11-01): reflections, two cuts (the user: reflections off = 80 -> 90 FPS)

- SsrEarlyOut (299, P39.w & 4): SsrNone() before Wetness in PS_SSR and PS_SSRApply: not a floor (or no wet weather),
  no dry gloss with a real specular colour, no paint -> as the late "nothing reflects" return (exact; debug views not).
  PS_SSR: paint and dryOk now worked out before the wetness.
- SsrApplyOne (300, P39.x in the apply's cb): reflections at the frame's size (ReflectionScale 100, no checkerboard):
  the apply loads its own texel; the 4x4 window at fq 0 gave 27% to texels right / below (a soft blur half a pixel
  off): slightly sharper reflections with it on.
- Both in REFLECTIONS after 293, green dots, A/B in the pass profile. fxc: PS_SSR 41 temps, apply 20, merged 20.
- SsrSharp / wetness shared between the passes: not done (Wetness is a few reads; a target for it costs as much).

The user (dev.7): looks fine so far.

## 2.1.0-dev.8 (2026-11-02): the railing by the river see-through
- Shot: an iron railing in front of the river showed the water's reflection through its bars. The water target is the
  river drawn again with the game's depth test, but the railing is drawn after the river: the target holds water there.
  PS_SSR / PS_SSRApply took the pixel as water at the water's distance. Now water only where the frame's surface lies at
  the water or behind it (its bed): dist > Wm.w * 0.97 - 0.2.

The user (dev.8): the railing is fine now.

## 2.1.0-dev.9 (2026-11-02): the bright sky keeps its colour (SkyKeepColour, 301)
- The user: at dawn the sky (dark ground, the eye adaptation up) goes from peach-pink to white; cloud brightness down only
  makes it grey; the car's reflections are good. Cause: the game's tone mapping 1 - exp(-c w) per channel.
- sky.inc main: SkyKeepHue(sky): e = c w (w: t120 = g_expoSrv, the game's exposure, a frame late); displayed
  d = lerp(1 - exp(-e), e (1 - exp(-m)) / m, SK13.x) (m: the brightest channel: as before; the others keep their
  ratio); back through the inverse: -ln(1 - d) / w. The sun disc kept apart (added after, behind our clouds as before).
  Main view only (SK13.x 0 in the probe and the game's other views): the car's reflections unchanged.
- SkyCB grows to SK13 (224 bytes: both buffers, SkyFill k[56]). Param 301 in SKY after H_LOOK (0..1, step 0.1, def 1).
- fxc: sky main / clouds / resolve / SKY_SQRT, PS_Sun, PS_SSRAir compile.

## 2.1.0-dev.11 (2026-11-02): puddles on the cars again; by-texture puddles weaker than meant
- The user (dev.10): puddles "riding onto the car" are back (1.98's unreproduced report); PuddleByTexture on or off:
  puddles still there, as if more were added. Their log: "puddles: material mask" never written (the mask was never made
  while they looked: the place or the draws unknown), so the toggle changed nothing.
- PS_SSR / PS_SSRApply: wet and puddle x (1 - saturate(paint x 4)) after OnCarWet: never on a car's paint (PaintAt: the
  paint mask, per pixel; OnCarWet's boxes come from the cars' places and can lag or miss a car).
- Wetness by texture: puddle x lerp(1, cover, rough) x pk (0.5: half the water; was x saturate(pk x 3): ~all of it);
  the soaked rim (wet = max(...)) removed; pGloss x lerp(1, 0.7, rough), pWater x lerp(1, 0.5, rough).
- The log every 20 s: "puddles by texture: N terrain draws with a listed layer, M drawn into the mask".

## 2.1.0-dev.12 (2026-11-02)
- Puddles by texture: the halo round a reduced puddle was the G-buffer gloss pass (GlossFix, PS_WetGloss*), which computed its own puddle without the texture value: the game's lighting still shone there. Now x PudCharPx there (puddle and rim), and the soaked rim in Wetness x the value too.
- NewLook_puddles.txt: + 86ed6779108544ec 0.4 (the same lot's third layer, worn concrete).
## 2.1.0-dev.13 (2026-11-02)
- Puddles by texture: the small puddles' soaked rim (Wetness and GlossFix) stayed as a bright ring round the dulled puddle (the user: "halos, not like puddles"). On a listed texture: no ring, an even soaked patch over the whole puddle x value squared.
## 2.1.0-dev.14 (2026-11-02)
- PuddleMaxSlope (303, def 5 deg): puddles (and the rim) full up to it, none from twice it (RN5.xy: cosines; geometric normal). Wetness and GlossFix.
- PuddleLowGround (304, def 1, experimental): the height against 4 pairs of neighbours ~1.2 m round (screen depth; interpolated by distance so a plane gives 0; neighbours over 0.4 m off or 4 m away left out); 5 cm below: full. Puddles deeper/wider there (even where the noise has none, x the puddle amount), less on humps; fades 30-60 m. 8 depth taps, only where a puddle can be.
- NewLook_puddles.txt: optional 3rd number = dry gloss kept per texture (the mask now RGBA16F: z; the generated mask shader writes dot(m, GF2) into z; g_grassCb 32 bytes). x dryOk in PS_SSR and the apply. 9f7d20957b38bd98 (slabs with a speckled gloss: mirror dots) 1 0.2.
- Rain cb 896 -> 912 bytes (RN5).
## 2.1.0-dev.15 (2026-11-02)
- dev.14 feedback: slope limit good (no puddles on ramps); but puddles in sharp squares/spots and changing with the camera's pitch: the low ground read slabs a few cm apart as basins/humps. Now 2.5 m round (was 1.2), full at 12 cm (was 5), humps take off half, neighbours up to 6 m / 0.5 m.
- SsrNoGraze (305, def 1, P39.w & 8): a floor's ray meeting a floor further on at a grazing angle (16 down to 2 deg: faded to the sky): the road mirrored in itself on rises and crests (the user).
## 2.1.0-dev.16 (2026-11-02)
- dev.15: the rise's self-reflection better (the user). A small puddle inside a big one showed as a mirror with its own rim (puddle in a puddle): its share and rim x (1 - pb*1.5) (Wetness, GlossFix).
## 2.1.0-dev.17 (2026-11-02)
- dev.16: small puddles merge into big ones (the user). The small ones' soaked rim was a band round them only: a bright ring (blurred sky) round the darker mirror. Now filled (goes on under the puddle), strength PuddleRim (306, def 0.4; was 1.6) in Wetness and GlossFix.
## 2.1.0-dev.18 (2026-11-02)
- dev.17: no rings round the puddles any more (the user).
- Autumn (season.inc, PS_Season; Season 307 = 1; 308..312: leaves turned, still green, lawns dried, fallen leaves, on roads). The albedo changed before the game's sun draw (copied, read, written whole: o1 is sqrt of the colour, alpha AO). Leaves: each leaves' draw (WindIsLeaves) replayed with depth EQUAL into an R8 mask (before WindAfterDraw: with our wind GS); recoloured by a 6 m world noise (yellow/orange/red/brown), green share only. Lawns: grass.inc's mask (depth match: ground and blades) to straw/brown. Fallen leaves: floors (geometric normal up), not cars (spec paint, OnCar), 2 layers of leaf shapes in a 0.16 m grid, drifts by noise, x0.3 on asphalt, far their average. Camera: G[s->oView] (the sun draw's gGlobalCB, this frame). Section WIND -> WIND & SEASON (307 in its kill list).
## 2.1.0-dev.19 (2026-11-02)
- dev.18: autumn on: the screen flickered fast (the user). Binding the albedo as our target unbinds it from the game's sun draw's textures; not put back. Now PS t0..t31 saved and put back round the season pass.
## 2.1.0-dev.20 (2026-11-02)
- dev.19: the flicker gone, trees and lawns' ground fine (the user). Reported: the grass blades still green; the fallen leaves on puddles "transparent"; leaves everywhere; wanted: more round the trees, falling leaves, leaves thrown up when driving past.
- Grass: the lawn drying was gated by the albedo's green share; the game's lawns (and the blades, which take the ground's colour) are grey-green (their green is the light's), so nearly unchanged. Now by the lawn mask alone (share > 0.02), + a 9 cm noise (blade to blade).
- Transparent leaves: the wet passes (Wetness: SSR, apply, our sun pass) put the puddle's mirror over the new albedo. PS_Season now writes 3 targets: albedo, the leaves' cover (R8 g_snCover, t127 via GrassSoftBind and after the season pass; Wetness: puddle x (1 - c), wet x (1 - 0.5c); dryOk x (1 - c)), the normal buffer's alpha (gloss code, blended + 0.6c x (1 - a): toward matte; formats with 8-bit alpha only). The game's own WetGloss pass runs at the sky draw, before ours: not covered.
- Trees' map (season.inc SeasonCanopy): the leaves' mask pixels (every 4th, corner over 4 frames) splatted from above (GrassView's inverse view) into a 512^2 RGBA32F map of 0.5 m round the camera (MAX: x 1, y top + 1000), corner in 8 m steps (last map shifted), mips. SnNearTrees: mip 2 (2 m) x 0.7 + mip 4 (8 m) x 0.3. Fallen density = AutumnFallen x lerp(away (313, 0.15) x clump, 0.5 + clump, near); a third leaf layer where D > 0.45 (nearly a carpet). (Fixed: layer 1's edge width used fw x 1.17 instead of / 1.17.)
- Leaves in the air (VS_Leaf / PS_Leaf, the air pass after the rain, blend dest x (1 - a) + c): 6000 slots in a 70 m box (world-fixed, wrapped): from the trees' map (its top), 0.7..1.5 m/s, wind drift, swing, yaw/roll tumbling, >= 1.5 px (fainter); AutumnFalling (314). Thrown up by the player's car (AutumnThrownUp, 315): CPU records every 0.08 s (g_playerMat place, velocity), 32 in the cb (SK), 32 leaves a record by the fallen density there and the speed (3..15 m/s): up 1..4.5 m/s, out, 0.2..0.55 of the car's velocity, air drag (tau 0.25..0.5 s) to falling + wind; gone back on the ground. Lit: PanoSky from above + the sun through (abs N.L) / pi, x0.35 under the rain map's top (a crown, a roof) when known, else 0.7.
- SeasonCB 48 -> 1104 bytes (SN0..SN4, SK[64]); kShN 48 -> 50.

## 2.1.0-dev.21 (2026-11-02): autumn fixes, leaves picked up by the car, wind gusts, whirls; rain map ceilings
User feedback on dev.20 (screenshots 591-594): the asphalt's stones show through the fallen leaves; with AutumnFallen up, roads near trees covered; the falling leaves sway back and forth too often (no real wind); leaves fly out from under the car where none lie (wish: the lying ones picked up); sometimes puddles / wetness under a bridge; the trees show through other surfaces; wish: local groups of leaves in the air. Lawns drying confirmed working.
- Leaves' mask by depth (season.inc): g_snLeaf R8 -> R32F, the replay's PS writes SV_Position.z; PS_Season and the trees' map splat take a pixel as a leaf only where |depth - mask| <= max(1e-6, z x 2e-5) (a surface drawn over the leaves later kept the trees' colour).
- Under the fallen leaves the normal buffer's normal too (RT2 now RGBA: rgb = n x cover + dst x (1 - cover); alpha = 0.65 (blend factor) x cover + dst x (1 - cover)): the asphalt's normal map (and relief, which reads it) no longer shows its stones through. Leaf normal = the geometric normal + a per-leaf tilt from SnLeafLayer (cupped edges, a random tilt; layers 1, 2 rotated back to world axes).
- Roads: road = (1 - smoothstep(0.40, 0.52, sqrt-lum)) x (1 - smoothstep(0.15, 0.32, saturation)) x not lawn x not green (old: only dark: light asphalt counted as not road); near-trees boost x (1 - 0.65 road).
- Swept map (season.inc SeasonSweep, before PS_Season): 512^2 RG32F of 0.25 m (128 m) round the camera, corner 8 m steps, rebuilt each frame from the last (shifted) with the player's car stamped (g_playerMat, the latest record's speed > 4 m/s; footprint 1.0 + m by 2.3 + 0.4 m, m = 0.15 + 0.012 v, ragged edge noise): x = the clock, y = the share lying when the pass began (regrowth since the last pass, 1 never). PS_Season: D = D0 x back (4-tap bilinear of saturate((clock - x) / 120)). Clock = QPC seconds from the season's start + 10 (SN4.x).
- Ground seen on the trees' map: PS_Season's second target is R8G8 (x cover, y (D0 x 254 + 1) / 255); the air pass splats it (every 4th pixel) into the trees' map's z (D0), w (ground height + 1000), write mask BA, no blend (latest). Leaf splat's MAX blend now writes RG only.
- Trees' map (+ ground) and its splats moved to the air pass (SeasonMaps), placed by this frame's camera record (g_camRec: A + B u + C v, the eye) instead of GrassView (that view exists only where lawn terrain is drawn: no trees' map in streets without lawns).
- Thrown-up leaves: records every 0.1 s, 40 (4 s), SK[80]; 48 samples a record in the strip the car went over (between it and the last record, side x (1.15 + 0.012 v)); each picks the ground's leaf in that cell (layer 0 or 1, the same hash: place, turn, size, colour) and flies only if one lay there: h0 < D0 (map z) x y (swept map) x AutumnThrownUp, and the swept map says this pass covered it (x >= record time - 0.3). Motion: 0.25..0.75 of the car's velocity, out to the sides, up 1.2..4 m/s (x speed), drag tau 0.35..0.8 s toward the wind field + falling 0.7..1.3 m/s; gone back on the ground.
- Wind for the leaves in the air: SnGust (noise ~35 m carried with the wind, ~8 s) and SnWind = U x (0.35 + 1.3 g) + swirls (~10 m, ~4 s) x max(|U|, 0.6) x (0.8 + 1.2 g) x 1.6. Falling leaves: path integrated over 6 steps; held up a little in gusts; release chance x (0.35 + 1.3 gust) (groups); 45% swing gently (0.04..0.12 m, 1.3..2.2 s, uneven), 30% tumble, the rest rock slowly; yaw +-0.8 rad/s (was 2.5); gone on the ground (map w).
- Whirls (AutumnWhirls, 316, 0..2, default 1): 6 slots in an 80 m box, period 10..17 s, chance 0.4 x param, only where the ground's density >= 0.12; 64 leaves caught one after another, round (2.2..4.5 rad/s) and up (to ~2.6 m), drifting with the wind, then flung out and settled (faded on landing).
- Rain map ceilings (rain.inc RainCeil, the air pass): the view's pixels (every 4th, corner over 16 frames) with the G-buffer normal facing down (n.y < -0.55) and 1.2..80 m above the camera, placed by the camera record, drawn as points into the rain map (depth LESS): bridges / roofs seen from below count even when the sun cascade never had them.
- SeasonCB 1104 -> 1376 bytes (SN0..SN5, SK[80]); new slot t118 (the swept map, PS and VS); state save/restore helper SnSave.

## 2.1.0-dev.22 (2026-11-02): smooth leaf drift, ivy turns, no leaves under water, more grass
User feedback on dev.21: the falling leaves "don't fly, they rush about"; leaves lying on a pond's water; the far sprite trees stay green; ivy walls (Shift+X) should turn too; grass missing on a slope (Shift+X); SsrNoGraze brings wrong bright reflections.
- Cause of the jitter: each falling leaf's path was re-integrated every frame over 6 steps of age/6, the wind field sampled at times and places that moved with the age, so the path was not the same from frame to frame.
- Leaf drift (season.inc SeasonDrift, NewLook.hlsl SnDrift): the CPU integrates one shared drift, a step every 0.5 s (double), velocity per step: the game's wind direction (none: 0.6 rad) + 0.6 sin(2 pi t/50) + 0.3 sin(2 pi t/23 + 1.3), speed max(0.8 |U|, 0.8) x (0.8 + 0.2 sin(2 pi t/31)). The last 48 steps (24 s) go to the cb as SDr[0..23] (2 per row, relative to the newest), SDr[24] = velocity now, newest step's time. Piecewise linear and fixed once summed, so a leaf's way p0 + m (C(t) - C(t_release)) is the same every frame. A gap > 24 s (or the clock going back) restarts it.
- Falling leaves: horizontal = drift x their own share 0.75..1.15; no swing, no gust lift; release chance from a slow noise over place and release time (not the wind any more); yaw +-0.4 rad/s, 20% tumble at 1.5..3.5 rad/s (was 30% at 2.5..6), the rest rock 0.35 x sin(0.8..1.6 rad/s). Thrown-up leaves: their wind replaced by the drift (velocity at release for the drag, the drift's way since). Whirls: centre moved by half the drift. SnGust / SnWind removed.
- The cb's array is SDr, not SD: SD is already a field of the shadow cbuffer (fxc X3003 redefinition).
- SeasonCB 1376 -> 1776 bytes (+ SDr[25]).
- No fallen leaves on a river's or a pond's bed: PS_Season reads last frame's water target (water.inc, t91; SeasonPass binds it when g_waterFrame is this or the last frame, saved and restored) at the same pixel, the same test as the SSR: Wm.w > 0.01 && dist > 0.97 Wm.w - 0.2. Needs WaterReflect and SSR on (the target is drawn only then); edges lag one frame on a fast turn.
- Grass: + 0x998e01022ec46b9b (pick 001, terrain shader ae7691b178a6346b, Tiling2) in g_grassTex (now 3).
- Leaves by texture (season.inc SeasonTexLeaves): a draw whose PS t0 (diffuse) hash is in kSnLeafTex goes into the leaf mask too. First entry: the ivy 0x03ab5e4e27857f01 (pick 002, the props' shader 87d160400be1b76f: 4 G-buffer targets, no discard, no 'diffuseTintCol' in its name). WindIsLeaves unchanged (the wind GS stays off the ivy).
- Sprite trees: not caught (no pick of them yet; probably another shader). Asked the user for a Shift+X on one.
- SsrNoGraze (305) default 1 -> 0; TODO.md note (the bright wrong reflections it brings).

## 2.1.0-dev.22b (2026-11-02): a setting for the fallen leaves under the trees
User: the drift is smooth now, but few leaves right under the trees; wants a separate setting to make many there.
- AutumnUnderTrees (317, "Autumn: leaves under trees", 0..4, default 1.5): SnFallenD's under-the-trees term (0.5 + clump) x it; the density stays capped at 1 (a full carpet: all three layers). Passed in SDr[24].w (was unused). Thrown-up leaves follow it by themselves (the canopy map's z is PS_Season's density). In the WIND & SEASON section after AutumnFallen; green dot.
- Built while the game ran: not installed then (the shader alone would read 0 from the old .asi: no leaves under trees).

## 2.1.0-dev.22c (2026-11-02): leaves under street trees, more thrown up, a debug view
User on dev.22b: no extra leaves under the trees, AutumnUnderTrees changes nothing; the car does not always throw up leaves where they lie.
- Likely cause (not seen in game): street trees stand on grey pavement, which the road test takes for road: near x (1 - 0.65 road) and x lerp(1, AutumnRoadLeaves 0.3, road) left ~1/3 of the under-tree density, and the setting's share with it (1.5 -> 4 moved the density ~0.07 -> ~0.16). Now under a crown the road's weight is rU = road x (1 - near x saturate(UT - 1) x 0.5).
- AutumnDebug (318, experimental, orange dot): PS_Season paints the fallen-leaf floors red = near the trees (their map), green = density D0, blue = taken for road. For the next screenshots: tells a missed tree map from the road cut.
- Thrown up: kSnKickPer 48 -> 96 (more of the strip's cells tried each 0.1 s; seed x 128 so serials don't overlap); speed threshold 4 -> 2.5 m/s (VS_Leaf and the swept map's stamp).
- SeasonCB + SN6 (112 rows).

## 2.1.0-dev.22d (2026-11-02): the trees' heap on any surface, falling leaves only from the crowns
User (with AutumnDebug shots 601/602): the trees' leaves should lie always, everywhere in their radius, whatever the surface, a heap round the tree; fewer apart from them. Leaves should fall from the trees themselves (now they just appear in the air).
- Debug shots: on the street (602) near the trees red only ~0.1 x the blue: the tree map's share there small (thin crowns), and all of it taken for road; on the lawn (601) red high.
- SnFallenD(xz, near, road) = SN1.x x max(away, heap): away = AutumnAwayFromTrees x clump x lerp(1, AutumnRoadLeaves, road); heap = near x (0.5 + clump) x AutumnUnderTrees, no road cut. dev.22c's rU removed.
- SnNearTrees readier: saturate(mip2 x 5) x 0.75 + saturate(mip4 x 6) x 0.25 (was x 2.5 / 0.7, x 4 / 0.3).
- Falling leaves: only where the tree map has leaves (the 3% anywhere gone), chance saturate(cn.x x 6) x (0.35 + 1.3 gust); start anywhere from the crown's top down to ~55% of the way to the ground (map w; unseen: top - 6 m), so they come out of the crown.
- Not verified in game. If the heap still misses street trees, the tree map itself is the suspect (its splat from the leaf mask in the air pass).

## 2.1.0-dev.22e (2026-11-02): leaves in the air shaded by the sun's shadow; the tree map's self-test
User on dev.22d: no change under the trees; the car does not throw up leaves everywhere they lie; the moving leaves are not shaded (too bright in shadows).
- All three point at the trees' map (tSnCan): the heap reads its x, the falling leaves start where its x is, the thrown-up ones need its z/w (the ground seen). Its splat code was read again (Pix / World / OnMap / psKeep / MAX blend / mips): no bug found by reading; the world-from-depth convention matches PS_CarGlass and others.
- AutumnDebug now tests the map: tree leaves green = their place is on the map (mip 0 x > 0.01), magenta = not; floors red = near, green = D0, blue = the ground seen on the map (SnGround z; was: taken for road).
- PS_Leaf: the sun term x LeafSunVis(world): our cascades (SsCoord / SsCmp), the first one holding the point, one tap, bias 0.15 m; SeasonAirDraw binds PS b7, s15, t57..t66 as the sun mask does (near, far 2/3, far 1, C1, C2), saved and restored. Our shadows off (or the maps older than 8 frames): lit as before.
- Not verified in game.

## 2.1.0-dev.22f (2026-11-02): the CPU's camera read back every frame (the trees' map stood still by day)
User's AutumnDebug shots (603/604): most trees magenta (not on the map), one tree split by a straight line into green and magenta, the ground seen (blue) only in one region.
- Cause: g_cam (the CPU's camera: the trees' map, the swept map and the rain map are placed round g_cam[3]) came only from the lamp finder's readback, and the lamp finder does not run in full day with LampsDay off. By day g_cam stood where the lamps last ran: the maps stayed round that place, everything farther than 128 m (64 m for the swept map) fell off them. The straight line through the tree = the map's edge. Explains all three: no heap (map x), falling leaves not from the trees (map x, y), not thrown up by the car (swept map / map z, w).
- Fix: CamStageCopy / CamReadBack (newlook.cpp): the camera record copied every frame into a ring of 4 staging textures, read back 2+ frames later without waiting; sets g_cam, g_aim, g_camKnown. The lamp finder's own readback still writes them too.
- Probably also fixes by day: the rain map round the camera (rain.inc 215), the lamp shadows' distances, other g_cam users.
- Not verified in game.

## 2.1.0-dev.22g (2026-11-02): fallen leaves' range, the season's GPU timings
User: dev.22f works (leaves under the trees). Asked: a slider for their visible range, check the cost, then winter.
- AutumnRange (319, "Autumn: fallen leaves distance", 20..400 m, default 150): SN6.y; the fallen leaves thin out over its last fifth (was a hard 150 m).
- GPU timings: PR_SEASON (SeasonPass: PS_Season over the frame; counted in mod GPU) and PR_LEAVES (the trees' map + the leaves in the air, inside air). Shown in the overlay's GPU ms lines ("season", "leaves (in air)"). Not measured yet (needs the game).

## 2.1.0-dev.23 (2026-11-02): winter, step 1
- Season (307) 0..2: 2 = winter (SeasonWinter). New: WinterSnow 320 (0.85), WinterSnowRoads 321 (0.3), WinterSnowTrees 322 (0.7), WinterSnowfall 323 (0..3, 1). SN6.z winter, SN6.w snow; SN7 roads, trees, snowfall. SeasonCB 113 rows.
- PS_Season, winter: trees' leaves dead brown (85%), snow where they face up (gn.y, noise) x SN7.y x RainOpen; floors and slopes (gn.y > 0.55): snow = SN6.w x lerp(1, SN7.x, road) x (1 + 0.4 lawn) x RainOpen (none under roofs / bridges) x (1 - 0.45 near the trees), drifts by noise; none on cars or under water; the car's tracks (swept map, back over 120 s) packed grey slush and thinner; written into the cover target (no puddle mirror under snow) and the normal buffer (smoothed up).
- Snowfall: kSnFall 6000 -> 12000 slots (autumn leaves now take a quarter of them: same density); winter: flakes in a 36 m box round the camera from 10 m above it, 0.6..1.3 m/s, the shared drift, a slow 0.2 m sway; camera-facing round soft dots (PS_Leaf, b.w = 1), lit by sky + sun x shadow. Winter: falling leaves, thrown-up leaves and whirls off; fallen leaves x 0.3.
- Not yet: the weather's rain stays rain (should be snow in winter); frozen puddles / no wet look; snow thrown up by the car; wheel ruts instead of the whole footprint; snow on roofs seen from above, on cars; the grass blades under snow. Not verified in game.

## 2.1.0-dev.23b (2026-11-02): winter fixes: ruts, drifts, soft edges, no grass, no leaves
User on dev.23 (shots 606-609): snow works; the grass had to be turned off by hand; the snow parts under the whole car, not the wheels; wants real drifts; small glitches, rough squares instead of neat edges; leaves still lie in places.
- Grass blades off in winter (grass.inc ring loop: Season < 1.5); the lawn mask still made (the snow knows the lawns).
- Ruts: the swept map's stamp in winter (CAR.z = 1) only two wheel strips: |abs(lx) - 0.8| < 0.2 + 0.15 m (noisy), |lz| < 2.3. Autumn unchanged (the whole car). HLSL: `in` is a keyword (renamed `inside`).
- Squares: the paving's dark bricks were taken for road one by one (bare bricks in the snow, 607). The road for the snow now the mean of 5 taps (the point + 4 at ~0.4 m on screen, 1..24 px). Under-roof edges (the rain map's 0.5 m texels, 608/609): the openness pushed by a 0.23 m noise before its threshold, the snow amount too: ragged, organic edges.
- Drifts: a noise height (2 m x 0.7 + 0.5 m x 0.3) x depth (S^2, less on roads and in ruts); its gradient (differences 0.15 m) tilts the snow's normal (x 0.35): lit mounds and hollows; tops a little brighter.
- Winter: fallen leaves 0 (was x 0.3).
- Not verified in game.

## 2.1.0-dev.23c (2026-11-02): smooth drifts
User (610-612): the drifts very low quality, the pattern too visible and pixelated.
- Cause: WetNoise is value noise on a float hash (frac(p x 123.34)...) that breaks up at the city's coordinates (thousands of m), and the drifts' slope was taken by differences 0.15 m apart of it: blocky lighting.
- SnGNoise: gradient (Perlin) noise on an integer hash, quintic, exact derivative. SnDriftH: 4 octaves (2.9 / 1.25 / 0.53 / 0.23 m, amplitudes 1 / 0.45 / 0.2 / 0.08), each turned by 1.7 rad, the first two stretched x 2.2 along the wind (the drift's way); each octave fades out under ~6 px (no aliasing far). Normal tilt = slope x 0.25 x deep. The snow amount's variation and the edge noise from SnGNoise too (the fine one faded far).
- Shader only besides the version: copied while the game ran (Shift+P reload); the .asi when it closes.

## 2.1.0-dev.23d (2026-11-02): the drifts stand still, smooth ruts
User (613): the drifts' noise moves every second; the ruts still in steps.
- Drifts: stretched along the drift's velocity (SDr[24].xy), which turns every 0.5 s step: the pattern crawled. Now a fixed direction (0.8, 0.6).
- Ruts: the swept map (0.25 m texels) stamped inside / outside: steps along a diagonal. Winter's stamp now the rut's cover of the texel (its edge over one texel), stored as an older time x = now - 120 (1 - cover), kept if newer: SnBack's bilinear makes the edges smooth, then they come back over 120 s as before. The season's clock starts at + 200 (was + 10) so these times stay > 0.
- The shader part copied while the game ran (Shift+P); the ruts need the .asi.

## 2.1.0-dev.23e (2026-11-02): no ghosts on roads, the paving by texture, leaf detail distance
User (614-616): in winter the road markings and the car tripled on asphalt; the brick paving's dark bricks bare (Shift+X 001: the 3-layer terrain shader f0aaf6ee2b3884dc, tiling 36bf258e016c1209 / 4c79e30366d529d9, both brick); autumn leaves turn into flat colour too close.
- Ghosts: the dev.23b road test averaged 5 albedo taps (the point and +-off px, up to 24 px): the markings' and the car's edges changed the snow off px away: copies. Now the pixel's own road test.
- Paving: in winter, a draw with one of kSnPaveTex in PS slots 0..7 (SeasonTexPave) writes minus its depth into the leaves' mask (g_psSnPave, entry "pave" of kSnLeafSrc); PS_Season: pave = the negative depth equal to the pixel's, road *= 1 - pave (full snow). The trees' splat ignores lz <= 0 already.
- New AutumnDetail (324, "Autumn: leaf detail distance", 2, 0.5..6): SN7.w scales the detail fade (smoothstep(0.12 k, 0.4 k, fw)); 1 = the old distance.
- Built; the .asi installs when the game closes (cb layout same, new param).

## 2.1.0-dev.24 (2026-11-02): DroneCam in the menu
User: DroneCam's settings in NewLook's menu (P) when both are installed; the drone leaves the drift pose too slowly; more freedom for the drone.
- New group DRONE CAM after the sections (only when version.dll exports DroneCam_GetParam / DroneCam_SetParam, DroneCam 0.22): params 325..343 (keys "DC_" + DroneCam's ini key): on, drift in / out / handbrake memory / follow, the drone's spring (freq, damping, velocity match, max sway, vertical freq / up / down), aim lag, bank, wobble, min distance, crash scene. Simple view: on, drift out, max sway, catch-up.
- Not saved in NewLook.ini: read from DroneCam at load and MenuInit (DcPull), a change pushed at once (DcPush -> DroneCam writes its ini, reloads its config on the game thread at the next camera update).
- g_order 320 -> 400 rows; the group index past kSecN guarded (no section switch, no bench cost).
- DroneCam 0.22: SmoothDriftOut 0.45 -> 0.25, HandbrakeMemory 1.2 -> 0.6 (ConfigVersion 21, the old defaults replaced). DroneCam 0.21 before: the fixed 60 Hz step (the jitter with FPS Unlock).

## 2.1.0-dev.24b (2026-11-02): the whole DRONE CAM group reachable; a livelier drone
User (619): the cursor stopped at "Drone: max sway"; more dynamics for the drone, a feel of being alive.
- MenuInit still capped the order at 320 rows (the array was raised to 400 in dev.24, the loop not): 308 + 3 + the first 9 of DroneCam's = 320. Now 400.
- DroneCam 0.23 (ConfigVersion 22, the old defaults replaced): DroneFreq 1.0 -> 0.8, DroneDamping 0.9 -> 0.65 (a little overshoot), DroneVelMatch 0.985 -> 0.97, DroneMaxLag 2.5 -> 4, DroneVertFreq 0.55 -> 0.5, DroneVertUp 0.6 -> 1.0, DroneVertDown 0.15 -> 0.3, DroneAimSmooth 0.08 -> 0.12, DroneBank 0.12 -> 0.25, DroneBankMax 3 -> 6, DroneTurbulence 0.025 -> 0.04, DroneTurbulenceRot 0.12 -> 0.2. The menu's defaults (J) the same.

## 2.1.0-dev.24c (2026-11-02): drone presets, RealDrone with a pilot
User: presets Classic (the old values), Dynamic (the current), RealDrone (full freedom, hesitating on turns, as if a person flies it).
- DroneCam 0.24 (ConfigVersion 23): DronePreset (1 Classic, 2 Dynamic, 3 RealDrone, 0 custom). DroneCam_SetParam("DronePreset") writes the preset's 19 values into the ini; any of those keys changed by hand sets the preset to 0. NewLook pulls the values back after each change (DcPull), so the menu shows them at once.
- The pilot (DronePilot 0..1, RealDrone 1): the spot the drone flies to is the wanted spot (relative to the car) from PilotDelay (0.3 s) ago, taken in steps every PilotHold (0.4 s, x0.6..1.4 random) and held between: on a turn the car swings away first, then the drone goes after it. The aim turned by hand toward the look point: AimStep with PilotTurnRate 110 deg/s, PilotTurnAccel 300 deg/s2, PilotAimLag 0.12 s (pitch at 0.6 x); the car never more than PilotMaxOff (12 deg, pitch 0.7 x) off the aim.
- RealDrone's drone: freq 0.6, damping 0.55, velocity match 0.95, max sway 7 m, vertical 0.4 Hz, up 1.8 / down 0.5 m, aim lag 0.15, bank 0.45 (max 12 deg), wobble 0.07 m / 0.35 deg.
- Menu: params 344 (Drone preset, a choice) .. 351 (the pilot's); P_DC_N 27; the preset second in the group; simple view: on, preset, drift out, max sway.

## 2.1.0-dev.24d (2026-11-02): RealDrone redone: a free drone, a smooth hand on the camera
User: RealDrone too torn and awkward, still tied hard to the car, shaken sharply on turns, as if corrected several times a second.
- Causes: 0.24's pilot decided in steps (PilotHold, the target jumping every ~0.4 s), the spot taken relative to the car (tied to it), the aim by AimStep (rate / accel limited: chatters near the target) with a hard clamp at PilotMaxOff.
- DroneCam 0.25 (ConfigVersion 24): the pilot flies the drone in the world (pPos, pVel; the fixed 60 Hz step makes that steady now). Its spot: the wanted distance and height round the car at an angle that follows the wanted angle by a critically damped spring (PilotOrbitLag 0.7 s). The pilot asks for the car's speed + the gap / PilotCatchUp (0.8 s), eases away inside 1.6 x MinCarDistance; the drone takes that speed over PilotResponse (0.3 s), at most PilotMaxAccel (12 m/s2). Its swerves feed the bank. The aim: yaw / pitch by critically damped springs (1 / PilotAimLag 0.25 s), stiffer smoothly past PilotMaxOff (10 deg), speed capped at PilotTurnRate (150 deg/s). No steps, no hard clamps.
- Menu: the pilot's rows 345..352 (orbit lag, catch-up, max accel, response, aim lag, turn rate, max off); presets write 20 values.

## DroneCam 0.25b (2026-11-02): the hang at loading
User: the game hangs at loading (twice). DroneCam.log stops right after the first gameplay camera (the camera ~1000 m from the car then). Cause: 0.25's aim spring was integrated explicitly with w up to ~2300 rad/s when the car was far off the aim (w * dt >> 2): it blew up, the yaw went huge and WrapPi (while loops) never ended.
- Crit now implicit (stable at any w * dt), w capped at 30; WrapPi returns 0 for NaN / |a| > 1e6 and fmods big angles first.

## 2.1.0-dev.24e / DroneCam 0.26 (2026-11-02): RealDrone keeps closer
User: RealDrone smoother now, but the drone flies off very far; it should try to catch the car closer.
- Causes: on a long pull the drone's response lag (0.3 s) and the catch-up (0.8 s) added up to metres of gap, and PilotMaxAccel 12 m/s2 is below a fast car's.
- The car's acceleration fed forward (x response); PilotCatchUp 0.8 -> 0.5 s, PilotMaxAccel 12 -> 25; new PilotLeash (3 m): past it the pilot pushes harder by up to x3 (the catch-up gain, the acceleration limit, and the response quicker by as much, so the damping stays ~0.65 and it does not swing). ConfigVersion 25, the old 0.8 / 12 replaced. Menu row 353 "Pilot: pushes harder past, m". (A variable named far broke the build: the FAR macro of windows.h.)

## DroneCam 0.27 (2026-11-02): RealDrone goes behind the car
User: closer now, much better, but it does not try to be behind the car: on a turn it feels like a free camera.
- The orbit angle followed the game camera's behind (late itself) through a critically damped spring of w = 1 / PilotOrbitLag (1.4 rad/s: ~3 s to settle). Now the angle aimed at is behind the car's travel (s.vel) plus the pose's own offset from the game camera's behind (drift poses keep their side), blended in from 2 to 6 m/s, not when reversing; w = 3 / PilotOrbitLag (~80% in PilotOrbitLag).

## 2.1.0-dev.25 / DroneCam 0.28-0.29 (2026-11-02): the cop scene
User: when a pursuit starts (you pass a cop, he is triggered), time slows down smoothly, the camera shows the cop who was near and triggered, then everything goes back.
- Research (the decrypted image, dumpbin on a section-fixed copy): world [0x1177868]; DrivingFactsManager world+0x24F70 (+0x694 the closest cop's race-car index, +0x698 behind, +0x6A0..0x6AC bearing / distances, +0x6C0 race cars: +0xA5D0 24 vehicle pointers); the player's pursuit [world+0x2F410]+0x89C (HasChaseStarted; 1 chase, 3 cooldown seen); the sim clock [[0x10EDACC]+4]+0x38: step f+0x10 (1/60) x f+0x14 (1.0: the scale).
- 0.28 probe log (user's drive): CHANGED 0 -> 1 with the cop idx 12 at 6.7 m (the one who saw him). The position call 0x6B9EA0 returned zeros: 0x573420 stores with movaps into the caller's buffer, ours unaligned: faulted, caught. 0.29 reads it directly: handle [veh+0xA0] + word [[0x10EDAE4]+4]+0x293C -> object [0x10EDB68+i*4] -> place +0x110.
- 0.29 the scene: on 0 -> chase with the closest cop under CopMaxDist (60 m), not in the crash scene, the clock scale ~1: CopSceneTime 2.8 s, in 0.55 s / out 0.8 s (smoothstep); the clock scale written every update to 1 - (1 - CopSlowMo 0.3) w; the eye up 1.2 m and back 1.5 m, the aim turned by yaw / pitch toward the point 0.8 of the way from the car to the cop; FOV + CopFov (-8) w. Cut off (an update without us: menu, cutscene, off) or finished: the scale restored. Once per 30 s. Menu rows 354..357.

## dev.26 / DroneCam 0.31-0.33 (2026-11-02)
- Cop scene slow motion works (0.32): the scale is written to the game speed [[0x10EDAD0]+8]+0x1531C (1.0, set once at 0x6AB032). Each frame 0x476647 copies it (via 0x69FF30) into the sim clock's requested scale (+0x50 of [[0x10EDACC]+4]); 0xAC8540 copies that into the scale in use (+0x4C). Writing either clock field was overwritten before the next step (0.29, 0.31).
- 0.33 / dev.26: new settings CopSlowIn, CopSlowOut, CopAim, CopRise, CopBack, CopMaxDist, CopCooldown (NewLook DC_ 358..364, P_DC_N 40). ConfigVersion 27.

## dev.27 / DroneCam 0.34 (2026-11-02): the nitro look
- DroneCam builds up s.nitroFx while nitro is held (NitroFxIn / NitroFxOut, tau = time/3). It exports fxBlue / fxDesat / fxTick at the end of DroneCamState (DroneCam_GetState).
- NewLook grade.inc NitroFx() reads it and fades it out if fxTick stops for 300 ms. The GradeCB grows to 112 bytes (Gr6). PS_Grade drains the colour and tints cold blue (less in highlights) before bloom.
- With the Look off, the grade pass still runs (neutral values) while the nitro look is on.
- Settings: DC_NitroFx 365..369 (P_DC_N 45). PS_Grade verified with fxc (CloudCommon + NewLook.hlsl).

## dev.28 / DroneCam 0.35: the nitro look: more contrast, darker edges
- NitroFxContrast 0.25 / NitroFxVignette 0.4 (DC_ 370, 371). They are appended after fxTick in DroneCamState.
- NewLook reads them only if DroneCam_GetParam("NitroFxVignette") exists (newer DroneCam).
- Gr6.z: contrast in stops around 0.18, with a soft cap at 0.8. Gr6.w: a vignette x0.85 with smoothstep(0.04, 0.6).

## dev.29 / DroneCam 0.36: the nitro dolly zoom
- s.dolly (NitroDollyIn / NitroDollyOut). At the end of the camera update: f1 = fov + NitroDollyFov x w; the eye moves toward T (the car, obj+0x150) by k = tan(f0/2) / tan(f1/2), so the car keeps its size.
- The look direction is kept. Skipped during the crash and cop scenes and in edit mode.
- Settings: DC_NitroDolly 372..375 (P_DC_N 51).

## dev.30 / DroneCam 0.37: nitro read from the game, the instant kind
- Nitrous manager: world [[0x10EDAD0]+8] + 0x264E0, per player stride 0xC8.
  - +0x20: amount, 0..100.
  - +0x7C: state; 0 = off, nonzero = UsingNitrous, 2 = InOverdrive ("nitrous punch").
  - Source: the HUD NitrousViewModel, filled at 0x6634F0; fields registered at 0x658EE0.
- Effects follow the game state; the keys are only a fallback. State 2: the look, the zoom and the camera nitro reach NitroPunchPower (1.35) in NitroPunchIn (0.3 s).
- To verify: "nitro: state" log lines, and which value each nitro kind gives.

## dev.31 / DroneCam 0.38: nitro curve and instant delay
- The look and the zoom now follow a linear progress over the In/Out time, raised to NitroCurve (1.4). Before, they used an exponential smooth.
- The instant kind (state 2) waits NitroPunchDelay (0.4 s), then starts.
- Settings: DC_ 378 (delay) and 379 (curve).

## dev.32-33 / DroneCam 0.39-0.40 (2026-11-03): shakes, hit flash, idle camera, the new menu
- DroneCam 0.39: shakes added on the final camera, before the dolly zoom. Each one moves the eye and turns the aim with a few sines.
  - Speed: SpeedShake* settings, from 150 to 300 km/h.
  - Nitro buzz: NitroBuzz* settings, 17-26 Hz.
  - Hit: ImpactShake* settings. A hit is detected when g_speedDrop > ImpactMinDrop and > 0.2 x peak (latched); it decays over ImpactTime.
  - DroneCamState gets a new field, fxFlash, after fxVignette. NewLook draws it via Gr7.x (cb 128 bytes); g_dcFx3 is set if the "ImpactFlash" key exists.
- DroneCam 0.40: idle camera.
  - Input = GetLastInputInfo + pad state change + speed > 1.5. After IdleCamAfter (30 s) it starts, but only from the gameplay camera.
  - The game's own idle scene (~60 s: gameplay flag off) is kept away with obj[-0x4C] |= 8, as the free camera does it.
  - 5 shots relative to carYaw, hard cuts every IdleShotTime, faded in over 1.5 s. Not verified yet whether the renderer follows the forced flag.
- NewLook dev.33: menu reworked.
  - Build flag /utf-8; text drawn with TextOutW (UTF-8 -> UTF-16).
  - Segoe UI Symbol font for icons and sliders; such segments take whole Consolas cells, so columns stay aligned.
  - The selected row gets a background bar. Groups get icons and ▾/▸ arrows; numeric settings get 10-cell sliders.
  - A help panel under the list shows the selected setting's words, range, step and default, or the section's hint.
  - Language setting P_LANG = 392 (English / Russian), in group 0.
  - lang.inc: kUi (menu words by their English text), and kLang in lang_p1/p2.inc (key, RU label, EN help, RU help) for every setting.
  - DroneCam rows are now in sub-headings H_DC* (-41..-50). Idle-camera settings DC_ 389..391 (P_DC_N 67).
- Checked: Segoe UI Symbol has every icon used; Consolas has Cyrillic.

## dev.34 / DroneCam 0.41 (2026-11-03): fixes from play
- Hit flash/shake fired on hard braking (handbrake) and on reverse-then-full-gas: those lose ~10 m/s in 0.5 s too.
  - Now it needs the game's damage "yes" (0x9B2530 hook, g_hitTick, any car) within 450 ms, plus a speed drop > ImpactMinDrop (default now 5).
- Idle camera never started: the pad state was compared by memcmp, and stick noise changed it every frame. Now dead zones are used (sticks 6000, triggers 30, buttons).
  - The game's own idle scene is kept away when the gameplay camera goes off after 40+ s without input (idleGameOff), even if IdleCamAfter is longer. A menu or cutscene comes after input, so it is not touched.
- Shake sizes are now in cm: SpeedShakeCm=1.2, NitroBuzzCm=1, ImpactShakeCm=25 (ConfigVersion 35). The old m keys are dropped.
- Menu changes:
  - An open section's window (g_menuWin, at most 26 rows) shrinks in UpdateText until all lines fit in kTextH, so the help panel always fits.
  - Labels are padded to 39 with a gap before the value.
  - ValueText: as many decimals as the step needs, none for whole values.

## dev.35 / DroneCam 0.42 (2026-11-03): two-column menu, the game's idle scene dropped
- The game asks for its idle scene with camera message 21, data 00000015 00000000 00000000 19C2A838. The log showed it both times the idle scene began.
  - OnCameraMsg21 now drops it (jumps to the director's default) when IdleCam is on and the car is standing, and sets g_gameIdleTick.
  - Seeing that tick, the camera starts our idle camera at once and keeps the gameplay flag on (fallback). This works even when our input watch disagrees: the game counts idle its own way, so a touched mouse resets ours but not the game's.
- Menu, Advanced view, now in two columns (MLine.col, g_mcol):
  - left (col 1): the section list;
  - right (col 2, x = 10 + 46 cells): the open section's title, its settings and the help (80 chars wide).
  - Text texture is 1280 wide. Each column has its own y in UpdateText and MenuTextHeight; full-width lines continue below the taller column.
  - The open-section window starts at 40 rows and shrinks to fit.

## dev.36 / DroneCam 0.43 (2026-11-03): idle shots lower and adjustable, input only while in front, menu layout
- Log check of 0.42: the 0x15 idle message was dropped (no gameplay-OFF after it). Our idle camera ended 14 ms later because GetLastInputInfo is system-wide: typing in another window counted as input.
  - Fixed in 0.43: keys, mouse and pad count only while GameIsForeground().
- Idle shots are lower (heights 0.45/0.8/1.6/0.3/2.8 m). New settings: IdleHeight (x), IdleDistance (x), IdleFov (deg), IdleLookHeight (m). ConfigVersion 36.
- NewLook: the second DroneCam param range is P_DC2 = 393, P_DC2_N = 4 (after P_LANG). DcIdx and DcPull cover both ranges.
- Menu (Advanced):
  - Left column: the menu's own rows, then the sections, then the help (60 chars, up to 7 lines).
  - Right column: starts at the top, with a bigger gap after its title.
  - colX = 10 + 66 cells; kTextW = 1400.
- Not done yet: a "keep-alive" input for the game (micro steering, so it never goes idle). The game takes input through DirectInput8/XInput loaded at run time; it would need export hooks. Postponed until we see whether dropping message 0x15 is enough.

## DroneCam 0.44 (2026-11-03): looking back
- Looking back at speed made the camera thrash. The game cuts its camera to the car's front in one frame. The drone spring (with slack and the car's acceleration fed in) then flew round through the car. With the nose not found, carYaw = camYaw also flipped, which looked like a 180-degree drift and brought in the drift poses.
- Fix:
  - A yaw jump > 100 deg in one frame (the car not teleported) toggles s.lookBack. Turning it on needs the camera ahead of the nose, or ahead of the motion.
  - While looking back: no drone (direct), no drift/burnout/jump poses, no look-ahead; carYaw = camYaw + pi when the nose is unknown.
  - Both changes are hard cuts (s.lookCut).
  - Safety exit: if the camera is behind the nose again, look-back is turned off.
- Not verified in game yet; the log says "look back: on/off".

## DroneCam 0.45 (2026-11-03): look-back stuck on
- In 0.44 a camera re-placement at 0 km/h (a load or restart) turned look-back on, and nothing turned it off, so the drone stayed off.
- Now it turns on only above 5 m/s, with the camera ahead of the motion (and of the nose, if found).
- It turns off when the camera is behind the motion or the nose again, or below 2 m/s.

## dev.37 / DroneCam 0.46 (2026-11-03): tail-light trails
- DroneCam stores the two tail lights in a ring of 256 points (TrailPt: left/right world positions, strength k, time). A point is added each frame once the car has moved 3 cm; a jump of more than 10 m clears the ring.
  - Light positions: T (the camera's look-at point) - nose*TrailBack +/- right*TrailSide + up*TrailHeight.
  - Nose direction: carYaw if found (or while looking back), else velYaw.
  - Strength: SmoothStep(TrailMinAccel, 4*TrailMinAccel + 0.5, accel), at least 0.6*nitro, smoothed over 0.12 s.
  - Export DroneCam_GetTrail(out, max) (version.def): a header (n, width, bright, -), then the left points, then the right, newest first, with w = k*(1 - age/TrailTime)^2.
  - ConfigVersion 37.
- NewLook trail.inc: TrailDraw in the air pass after the rain. Cbuffer b9 (8208 bytes), additive blend, 510 instances of VS_Trail/PS_Trail.
  - Each segment is a quad facing the eye, via RfClip / RfPixAngle; at least 2 px wide (then fainter).
  - Pixel shader: red with a hotter core; hidden behind the scene with 0.5 m of slack, so the car's own body does not hide it.
  - Params 397..404 (P_DC2_N 12), sub-heading H_DCTRAIL -51.
- fxc test compile: VS_Trail and PS_Trail OK. Not seen in game yet: the light positions (TrailBack/Side/Height relative to T) are a guess.

## dev.38 / DroneCam 0.47 (2026-11-03): trails only on nitro, placed on the car
- In 0.46 the streaks began ahead of the car. T (the camera's look-at point) sits ahead of the car, and the heading was not found ("heading cam").
- 0.47 reads the player car's own matrix (PlayerCarFrame):
  - path: [0x1177868] + 0x24F70 + 0x6C0 = rc; [rc + 0xA6B4] = player idx; [rc + 0xA5D0 + idx*4] = vehicle; then VehiclePos's handle path to the object;
  - the 64 bytes at object + 0xE0 = rows right, up, forward, position (position = +0x110, as VehiclePos reads).
  - Checked: unit axes, up.y > 0.3, within 8 m of T. If forward points against the velocity, forward and right are both flipped.
  - Not verified yet; the log says "trails: the car's own matrix found / not found".
- Light positions in car terms: TrailLightBack 2.15, TrailLightApart 0.68, TrailLightHeight 0.75. Fallback: T - fwd*(back + 2.2), height - 0.6.
- Streaks are drawn only on nitro (s.nitro > 0.05), plus TrailAfter (0.6 s). TrailMinAccel is gone. ConfigVersion 38; the NewLook params are renamed.

## dev.39 / DroneCam 0.48 (2026-11-03): trails in the tail light's shape
- Log of 0.47: "trails: the car's own matrix found". The screenshot showed the streaks right across, but starting a little high and forward.
  - Defaults moved: TrailLightRear 2.3, TrailLightUp 0.68 (keys renamed, so the new defaults apply).
- Shape: each light is now two world-space ribbons along the path:
  - one flat across (TrailLightWidth 0.3 m, along the car's right axis);
  - one upright (TrailLightTall 0.07 m, along its up axis).
  - Together they form the slit light's band drawn out.
- Per point the export now gives 16 floats (left, right, half width vector, half height vector).
  - NewLook cbuffer b9: TrP[1024]; 1020 instances.
  - Edge-on segments are kept 2 px across the streak's screen direction, fainter. Soft edges, hot core.
- ConfigVersion 39.

## dev.40 / DroneCam 0.49 (2026-11-03): trail length, near cut, start jitter
- TrailTime did nothing visible. The chase camera is ~6 m back, and 1.5 s at speed is tens of metres, so every streak ran past the eye whatever the time.
  - It is now TrailLength in metres (default 6): fade along the path, f*sqrt(f).
  - Points older than 4 s are cut. The newest 0.3 m fades in.
- Streaks were cut before the eye: a segment with one end behind the near plane (w < 0.3) was dropped whole. Now it is cut at w = 0.35.
- Jerky start: drawing runs up to a frame after the camera update. The newest point is now moved on by the car's velocity times the time since it was recorded (performance counter, at most 0.05 s).
- ConfigVersion 40.

## DroneCam 0.50 (2026-11-03): TrailAfter works
- The trails were keyed on s.nitro, the nitro look's smoothed value. It fades out over SmoothNitroOut after release, so TrailAfter was hidden inside that tail.
- Now they key on nitroIn: the game's own nitro state, from the frame before. They hold for TrailAfter, then fade in 0.25 s.

## dev.41 / DroneCam 0.51 (2026-11-03): two tail lights a side
- Cars with four round lights (Corvette) got one band per side.
- New settings:
  - TrailLightsPerSide (1/2): with 2, "lights apart" is the middle of each pair.
  - TrailLightPairGap (0.24 m): between the middles of the two lights of a pair.
  - TrailLightTall: also in the menu now; set it equal to the width for round lights.
- Export header: [1] = lights a side, [3] = the gap. VS_Trail draws 8 ribbons; each light of a pair is offset by +/- gap/2 along the half-width vector.
- NewLook params 405..407 (P_DC2_N 15).
- Still to do: per-car profiles. The car's identity is not read yet.

## dev.42 / DroneCam 0.52 (2026-11-03): diagnostics: "no streaks", which car
- Report: no streaks with 0.51 / dev.41. The logs looked fine: matrix found, shaders compiled, nitro on twice but briefly (0.25 s and 1 s, amounts 4 and 11). No cause found in the code.
  - Added log lines: DroneCam "trails: nitro on/off (points, strength)"; NewLook "trails: N points, strongest, brightness, lights a side, first at" every 2 s while drawing.
- Per-car tail lights need the car's identity. CarIdProbe logs, once per vehicle:
  - every dword of the vehicle and of its object (0x800 bytes each) that points at text, directly or one level deeper;
  - plus the first 8 dwords.
  - Compare two cars' logs to find the name / id field.

## 2026-11-03: NewLook 2.1.0-dev.44 / DroneCam 0.54
- Trails were sometimes not drawn at all although DroneCam sent the data (logs: points, strength up to 0.98, in front of the camera). Cause: TrailDraw left the game's rasterizer and depth-stencil states in place, so culling/depth test from the game's current state could drop the ribbons. Fix: own RS (cull none, no depth clip) and DSS (depth off; the shader reads scene depth), restored after.
- DroneCam 0.53 dumped only one DroneCam_car*.bin: switching cars keeps the same vehicle and object. 0.54 also dumps 2 s after the car jumps more than 25 m (a car change moves it).

## 2026-11-03: NewLook 2.1.0-dev.45..49 (trail bug found)
- dev.45: GPU pipeline-statistics + occlusion query around the trail draw: 4080 triangles, ~150k pixels written, so geometry was fine.
- dev.46/47: DXVK test. NewLook hooked only the system d3d11/dxgi; with DXVK in the game folder it now hooks DXVK (detected by the "DXVK" string), and Detour moves plain gcc prologues (sub esp / push ebp; mov ebp, esp). DXVK itself was slower than native DX11 with NewLook and was removed again.
- dev.48: debug look (scripts/NewLook_debug.ini [Debug] Trail=1): solid magenta streaks + a green square. Magenta showed in the right place.
- dev.49, the cause: TrailDraw set constant buffers b5/b9 only for the vertex shader; PS_Trail read TrH.z (brightness) and Size from whatever the game had in PS b5/b9, mostly zero, so the streaks were black (additive: invisible), sometimes visible by chance. Fix: PS b5/b9 bound too, saved and restored.

## 2026-11-03: trails finished; tyre smoke v1 (NewLook 2.1.0-dev.50..54, DroneCam 0.56..0.61)
- Trail preview while the menu is on a trail setting (DroneCam_TrailPreview); built live from PlayerCarFrame each draw (the idle camera stopped the update path); menu use counts as input (no idle camera).
- Per-car trail layout: car id = dword at object+0x10 (Corvette ZR1 = 00060005, same over sessions); [Car_<id>] sections (Name= optional); GetParam/SetParam go to the car section for the 7 layout keys; NewLook shows the car at the trail heading and re-pulls on a change (DroneCam_GetCar).
- Streak start in the car at speed: the game state (PlayerCarFrame) runs 1-4 m ahead of the drawn car at 200+ km/h. NewLook puts the start on the drawn car (g_playerMat, extrapolated when 1-3 frames old) using DroneCam_GetTrailLayout, and drops recorded points ahead of it.
- TrailDelay / TrailFadeIn / TrailFadeOut (408..410): a global envelope g_trailEnv on all points; ring cleared when it reaches 0.
- Tyre smoke v1 (411..414, smoke.inc, VS_Smoke/PS_Smoke): DroneCam_GetSmoke gives rear wheel contacts (axle 1.35 m back, +-0.78 m) and emission max(burn, drift x speed); CPU puffs (480 max), sorted, soft noisy lit billboards in the air pass. Shaders compile with fxc. Not yet seen in game.
- Tyre smoke v2 (dev.55): 1000 puffs, spread low and sideways, relax to g_wind (not to rest), ground clamp, flatter billboards (SmH.z 0.6), SmokeLight 415. Clouds follow g_wind direction (g_cloudOff -> SK13.yz, CloudWind()).
- Tyre smoke dev.56: user: still balls, still too bright by day. Cause of brightness: own sun term without P2.y/pi scale + scene colour (tRainBg mip5) as ambient. Now lit like PS_Leaf (PanoSky*P2.x + SunLc*P2.y/pi, our sun shadow maps b7/s15/t57..66 + RfTop), no scene term. Balls: density now mostly world-space noise (shared by neighbouring puffs) with squared fall-off; bigger spawn radius, 0.4 s fade-in. smoke.inc moved after season.inc (needs sunshadow.inc globals).
- Tyre smoke dev.57: user: too dense, still a bit bright, hard to see at night, heavy (air 1.5 -> 2.5 ms at 5120x1440). Now drawn into its own half-size RGBA16F target (g_smRT), then VS_SmokeUp/PS_SmokeUp lay it over (premultiplied); split view keeps full size. Puff Q.w = pixel scale for RfSceneDist. Emission 90->65, alpha 0.12+0.2e -> 0.07+0.13e; under roofs/bridges (RfTop) sky light x0.4; + 0.3 x blurred scene (tRainBg mip5) for lamps at night.
- dev.57b: smoke vanished in dev.57: the half-size pass used g_smBlend (alpha ZERO/ONE, write mask 7) so the target alpha stayed 0 and PS_SmokeUp discarded all; own g_smBlendHalf (alpha ONE/INV_SRC_ALPHA, mask 15). User confirmed smoke back.
- dev.58 + DroneCam 0.62: nitro plate (416..420, plate.inc, VS_Plate/PS_Plate, b11). DroneCam_GetNitro(o18): amount (world+0x264E0+0x20), state, key, car frame, velocity. Plate at rear right corner roof high, spring K=40 zeta 0.35 pushed by smoothed car acceleration, clamp 0.6 m; 7-segment digits + 20 cells; air pass, no depth test. Not yet seen in game.
- Crash 2026-11-03: address space 230-800 MB free from start: ReShade dlss5-feed addon + LumeniteFX Kernel; disabled (dlss5-feed.addon32.off, ReShadePreset Techniques= empty, backup .bak_lumenite). Removing dxgi.dll (ReShade) itself crashed in RTSSHooks at device creation: keep ReShade. After: 1.27 GB free.
- Nitro plate dev.58b..d: mirrored (camera B points left: R = -B); now a solid bowed strip by the car (DroneCam R points to the car LEFT), 1 m x 7 cm, foot R*1.45 - F*1.55 + U*0.3, burning ragged front (SmNoise) with sparks, inward swing held to 10 cm, no leader line.

## 2.1.0-dev.58e..58l (2026-11-03)
- Nitro plate (plate.inc) refined to a thin single-colour neon tube; burning front: flare, streak, sparks (58k: ~3x faster, each column its own speed).
- 58l: fallen leaves lay on traffic cars. Cause: by day the traffic capture (carlights.inc, dayOnly) is skipped, so the shaders' car boxes (OnCar) hold no traffic, and traffic paint is too dull for the specular test. Fix: PS_Season also takes the cars' paint mask (water.inc, t93; needs params 109 + SSR). Log line 'car boxes for the shaders' added (rain.inc).
- 58l: TrafficPaths (423, 424): debug view of the followed traffic cars (trafficviz.inc, VS/PS_TrPath, t97): their past path (Car.hp ring, 64 points), velocity arrow (2 s), footprint; green driving, yellow->red standing after driving, grey parked. Forces the traffic capture by day. Not the game's AI routes.

## 2.1.0-dev.58m..58p (2026-11-03)
- 58m: leaves' cells hashed by an integer hash (WetHash on whole cells repeated every ~3 cells: rows/checks). Car boxes for the shaders within 300 m (was 80: drone views had none). Traffic paths also as view 42.
- 58n: g_viewR (42 drawn as 0): views other than 0/1/24 skip the air pass and parts of lighting.
- 58o: traffic paths drawn at Present on the back buffer (after tone map/bloom: they were blown out white).
- 58p: the game's traffic lanes. HAWAII\\TRAFFIC.BNDL is BND2 (v5, platform 1, 0x48-byte entries: id u64, usz[4], dsz[4], off[4], importOffset, type, importCount u16), zlib per resource. TrafficData = type 0x701 (2.3 MB), header: u16 ver 3, u16 hulls (294), u32 size, +0xc hull ptr array. Hull: u8 sections, spans, junctions, stoplines, neighbours, static vehicles, u16 rungs; +0x10 ptrs sections (48 B each), rungs (32 B: left xyz w, right xyz w), cumulative lengths, ... Section: u32 first rung, u8 rung count, +7 lane index, +8 u16 fwdHull[3], +0xe u16 backHull[3], +0x14 u8 fwdSect[3], +0x17 u8 backSect[3], +0x20 float length. 6758 sections. NewLook finds the resource in game memory (scan, header test, full parse), draws lanes near the camera and each car's lane + every forward branch 70 m (TrafficPathsLanes 425). Which branch a car takes is not read (yet).

## 2.1.0-dev.58q..58x (2026-11-03): looking for the car's chosen turn; sky highlights
- 58q..58s: research passes (logged). Section pointers found in memory were the game's own lists of all sections (rows 0x30 apart), not cars'. Copies of each car's position (floats within 2 m) with lane numbers near them in 8 ways: no shared offset.
- 58t..58u: our own stack copy excluded (a false "global section at -4"). More kinds (hull ptr, u16 section + u16 hull, u32 pair, rung ptr).
- 58v: research 3, by numbers alone: the cars' u32 global sections (hullSec[h] + s) sit densely in a few places (7 cars within 0x200 B at ~3a68c378, 5 at ~0a703c98). Slow (15..32 s).
- 58w: AeHighlights (426, 0.7): auto exposure keeps a bright part of the frame (> 2 EV over the mean, 5..20 % of it) at ~2^0.5 at most: meant to keep the sky over a dark street from going white (untested).
- 58x: research 4 only (2 and 3 removed): the u32 section numbers (>= 200), the dense windows (0x400 B, 3+ cars), each match dumped -0x40..+0x7c with C (its section) / F (one of its next sections) / S (any section), and the F offsets counted over the cars.
- 58x result: the dense places were the game's index lists (0, 1, 2, ...), not cars'. A dead end.
- 58y: from the game's code (capstone over the local image dump). 0x7c5900 / 0x7c5970: next / back section by choice index (unreferenced). 0x43aa40: picks the next section at random (a PCG step, mult 0x5851f42d4c957f2d, state at [arg+0x20]), weights per choice from the hull data (+0x28 / +0x2c floats). 0x7ca0e0 forward / 0x7ca430 back: walk a lane cursor a distance, taking the next section by a choice index arg. The cursor: +0 vec4, +0x10 float, +0x14 float (place along the rungs), +0x18 u32 hull, +0x1c u8 section, +0x1d u8 rung, +0x1e u8. (Earlier searches missed it: u32 hull, then the section byte at +4.) Research 5 looks for such cursors at the cars.
- 58y result: no such cursors at the cars (only junk matches): that cursor is not how traffic cars keep their lane.
- 58z: the traffic manager, from the code: pointer at 0x10edae8; +0x697fc / +0x69800 its TrafficData handle; 256 vehicle slots of 0x80 at +0x1bf80 (+0 u16 hull, +2 u8 section, +0x54 flags, bit 0 in use; +0x21 flags), places 0x40 each at +0x23f80 (compared by distance in 0x6029xx), another 0x10-byte array at +0x27f80; a slot index table at +0x2ae00 (u8 per hull?) into 0x498-byte records at +0x37f08. Research 6 reads the slots directly and marks (u16 hull, u8 section) pairs that are a next section.
- 58z result: 0x10edae8 is another object (handle 7fffffff, slots at 0,0,0).
- 58z2: the manager found by its TrafficData handle ([+0x697fc] + 0x28 deref + [+0x69800] = the TrafficData address): 2 candidates, one (0a31e780 that run) with 10 slots at seen cars, 7 on our lane. Slot layout confirmed: +0 u16 hull, +2 u8 section, +3 u8 (rung?), +4 float; +8..+0x1b up to 5 route entries u32 (u8 ?, u8 section, u16 hull), 0x7fffffff ends: the sections it will take, turns chosen (e.g. 237/32 > 215/81 > 215/82 > 215/84, at 82 it had 84 or 65). +0x54 flags (bit 0 in use).
- 58z3: each car's chosen route drawn from its slot (cyan, 150 m along the listed sections); the old every-way drawing only for cars without a slot.
- 58z3 result: routes right (the user), but blinking; the log: standing cars matched, driving ones mostly not (the slot place at +0x23f80 lags a moving car past 5 m).
- 58z4: per car the slot kept (in use, within 30 m); a new one: within 30 m with our lane among its sections, else the nearest within 6 m.
- 58z4 result: no blinking (the user: all fine).
- 58z5: the aimed car (nearest the screen centre, 200 m): white footprint + mast, its route yellow 7 px, the alternative (first junction with 2+ ways: the next way after its choice, then first ways on) magenta; the other cars dimmed. Velocity arrows removed. N writes the alternative into its slot's route entries (byte 0 kept), a second later logged kept/changed. Whether the game obeys: to test.
- 58z5 result: N works (the car takes the written turn; "changed" in the log = the entry list moved on as it drove).
- 58z6: G (aimed car, then aimed road point): Dijkstra over the sections' next links by length; the slot's 5 route entries refilled from the path each frame, re-planned when off it, let go at the target; Ctrl+G lets all go. M (aimed lane end, then aimed lane start): a link written into a free next way of the game's section (VirtualProtect + SEH) and ours, kept in NewLook_traffic_links.txt and put in each start; Ctrl+M drops the pick or takes the last link off. Whether random traffic uses a new link (the choice weights at 0x43aa40 come from elsewhere): to see. Only while the traffic paths are on.
- 58z6 result: G and M work; random traffic takes a new link too; but a link is a straight jump (no rungs between).
- 58z7: links as curved lanes of their own. Hull struct is 0x40 bytes (+0 u8 sections, spans, junctions, stoplines, neighbours, static vehicles; +6 u16 rungs; +8..+0xf u16 counts (unknown, 0 in ours); +0x10 8 pointers: sections, rungs, running lengths per rung, ?, neighbours (12 B: 2 floats, u16 hull, u8 section), spans, ?, ?; +0x30 u8 list). 164 hulls are empty (one shared zero struct): the highest empty one takes our connectors (a block of ours, the hull pointer in the list at [TrafficData+0xc] swapped; the old block kept). Each connector: A's 48-byte section copied, rungs a Bezier from A's end along its way to B's start along its (2.5 m apart, 4..32), the width from A's to B's; next = B, back = A; A's free next way = the connector. Ours parsed again from a copy of TrafficData with the block appended. Taken off: A's way back to none, the connector kept till restart. Traffic editor Ctrl+T (traffic paths on, effects stay on: the overlay needs the mod's camera record): LMB = M, RMB / Del = the aimed link off (red), Ctrl+Z = the last off.

## 2.1.0-dev.58z8 (2026-11-03)
- Links: connectors now live in A's own hull (appended sections + rungs after the game's originals), not in empty hull 289 (cars despawned there: no spans/junctions). Original hull pointer read once per hull and restored when it has no links.
- Taken-off links: their connector is dropped by a rebuild every ~2 s once no slot is on it or routes into it (TlConnBusy); before, it stayed as a dead trajectory till restart.
- Blue crosshair at the screen centre (8 m out) in the editor (Ctrl+T) and while picking (M / G).
- Ctrl+T editor: all mod look sections saved and set off on open (SecEnforce), restored on close; the pipeline stays on so paths still draw.
- Not done: spawning a car on a chosen lane (needs RE of the manager's slot allocation).

## 2.1.0-dev.58z9 (2026-11-03)
- Cars took no link by themselves in 58z8: the turn choice (0x43aa40: r = PCG & 0xff; way 1 if r < w1*256, way 2 if r < w2*256, else way 0; w from the weight table via section +0x24) reads the game's ORIGINAL section, not the one in our swapped hull block. Now A's way z is written into the original section too (TlOrigWay), reset when the link goes.
- Taken-off links never dropped: TlConnBusy looked at the whole hull (always some car on a live connector). Now per connector section; only a hull's last connectors are dropped (others' numbers stay under cars); the rest hidden from our lane drawing (g_tlHide) till restart.
- Editor: S_TIME kept on, SecSunPass forced on while g_teOn (all sections off had stopped the pass the paths draw in).
- The cross: the world editor's screen-space one (WeOverlay at Present), blue, in the editor and while picking (M / G); the world-space one removed.

## 2.1.0-dev.58z10 (2026-11-03)
- 58z9 test: 0 of ~20 cars took a link by themselves. The turn odds: section +0x24 indexes the table at [TrafficData + 0x10] (8 B entries: attrib collection, offset; data = [coll + 0x28] + off; +0x24 speed, +0x28 w1, +0x2c w2), read by 0x43aa40 / 0x43ccf0 / 0x43cd50 (no direct callers found by refs.py: virtual / indirect?). Guess: a lane with one way has w1 = 0.
- TlOdds: the table copied (256 slots) with our entries appended (A's data copied, odds shared evenly), A's +0x24 pointed at it; restored when its links go. Logs each A's original w1/w2 (to confirm the guess).

## 2.1.0-dev.58z11 (2026-11-03)
- 58z10 log: the odds guess was wrong: A lanes' entries already have w1 0.5 (2 of 26 had 0). Kept (harmless). User: cars seem to drive A-to-B shortest; a lane-change link got used a lot, the old way then never.
- RE note: 0x60afb0 = a section's time (length +0x20 / speed attrib +0x24); 0x60ce20 = a same-hull DFS over ways summing it (visited bitset), called from 0x60db90 (PCG % 100, hull +5 count, [hull+0x24] stride 0x50: the spawner?), not the route choice.
- Logged now: per link, how many cars' routes go A -> link vs A -> another way ("traffic choice:" every 20 s).
- Section starts drawn as bright posts (ends too where no way goes on).

## 2.1.0-dev.58z12 (2026-11-03)
- 58z11 stats (5 min, 25 links): only 196 96>215 36 (15 of 21) and 196 92>215 36 (2 of 8) taken by the game; all others 0 of up to 24. So the route is planned to a goal (shortest), the odds table is not what decides.
- Now: a car with A in its route and the game's way after it: 1 in (A's ways) rerouted by us (connector, B, B's first ways). Checked 2 s later: kept / lost, logged in "traffic choice:". Runs only while the traffic paths are drawn (TcFrame).

## 2.1.0-dev.58z13 (2026-11-03)
- 58z12: 50/50 works (sent, kept, lost 0), but cars got stuck at one place then slid in zigzags, not physical. Cause (likely): a car with two link A's in its route flipped lastA between them and was re-rolled every 250 ms, its route written over while it drove; the "link" counts (100+ for 7 sent) showed the flipping.
- Now: one decision per car per A (8 remembered per slot, cleared when the slot frees), and only with A ahead in the route (q >= 1), not the lane the car is on.
- Seen: 215 74>215 47: sent 10, kept 0, lost 0 (all those cars gone within 2 s: despawned?). To look at.

## 2.1.0-dev.58z14 (2026-11-03)
- 58z13: cars sent on links froze at the connector's end, vanished, came back elsewhere and wandered off the roads; cars often not physical (through each other). User: maybe the turn's direction is needed.
- Route entry byte 0 (kept from the old entry so far): guess = the way index (0..2) from the section before. Slot route accessors 0x5e90f0 / 0x5e9110 (slot*32 + q)*4 + 0x1bf88, only called indirectly; the writer not found.
- Now measured from the game's own routes (cars we never touched): byte 0 vs the way taken, 200 pairs, histogram + samples logged ("traffic entries:"); if 90 %+ match, all our writes (links, G paths, N) put the way index there.

## 2.1.0-dev.58z15 (2026-11-03)
- 58z14 confirmed: route entry byte 0 = the way index from the section before (200 of 200: byte 0 -> way 0 x191, 1 -> 1 x6, 2 -> 2 x3). Now written by all our routes. The freeze at the connector's end stayed.
- Next guess: B has no way back to the connector. Now a free back way of B (+0xe hull / +0x17 sect) = the connector, in the game's own section (the blocks copy it); freed when the link goes. Logged: how many set / with no free one.

## 2.1.0-dev.58z16 (2026-11-03)
- 58z15 (B's way back set for all 29): no change. Found: the manager's per-hull objects (160 x 0x498 at M+0x37f08; M+0x2ae00[hull] = which, 0xff none; set up by 0x5eafa0 when a hull streams in: +0x50 u16 per section = the car on it (0xffff none), +0x250 u8 x hull[3], +0x40 u8 per junction (hull +0x28 stride 0x150, +0x34), +0x490 u16 hull, +0x492 in use, +0x493 section count, +0x494 hull[3]). Ones set up before our rebuild keep the old count and junk at the connectors' indices: likely the freeze at a connector's end (a phantom car ahead), the teleport and cars going through each other.
- TlHullObjFix: for active objects of our hulls, places from the stored count to the hull's now set to 0xffff, the count updated; at each rebuild and each second (logged when it changes something).

## 2.1.0-dev.58z17 (2026-11-03)
- 58z16: the hull objects were fixed (195 24->26, 196 99->109, 215 87->102, 216 58->60) but the freeze at the connector's end stayed.
- Trace: the first 6 cars sent on links, 15 s each: slot section, +3, +4, flags +0x54/+0x55, place, the car-on-section entry and count, the first 3 route entries; every 0.5 s and at each section change; a dump of the slot (0x80) and place (0x40) when it stands 1.5 s.

## 2.1.0-dev.58z18 (2026-11-03)
- 58z17 traces: 5 of 6 sent cars drove A -> connector -> B fine; one stood 5 s on 215 42 (before A, others came and went on its section: a queue / a light), then its slot was freed and reused 600 m away (the "teleport": a respawn; our trail joins the two places = the zigzag). Slot +3 = int(+4), +4 = place along the section in rungs; +0x54 0x41 in use, 0x42/0x40 freeing.
- User: our curves too smooth, cars slow on them. Now a rung each 6 m, 3..12 (was 2.5 m, 4..32).
- Instead of the sent-car traces: any car standing 2 s on a link's A / connector / B or with a connector in its next 2 entries: logged (25 at most) with m left on its section, the car the manager has on it and on the next, that car's state, the slot dump.

## 2.1.0-dev.58z19 (2026-11-03)
- F (traffic paths on): the aimed car (white box) marked: its last 20 s logged from a per-slot history (every 250 ms: section + tag A / CONNECTOR / B, place along it, world place, the manager's car-on-section, 3 route entries, flags; one entry when the slot frees), the slot dump, then its next 20 s ("traffic mark:").

## 2.1.0-dev.58z20 (2026-11-03)
- F marks (58z19): slot 213 drove A 215 73 -> connector 215 101 to its end, then the route (written by our forced reroute: 3 entries at once) said 215 88 (another link's connector, 215 74>215 47) by way 1: the car jumped 25 m onto it = the teleport. So TlFirstFwd(connector 101) gave 88: its ways not B only (cause not found by reading).
- Fixes: the forced route names B after the connector (not its first way); two links on one A (215 16, 196 2, 196 95 twice each) had picked the same free way (the plan saw the original before either was written), the second overwriting the first: now each its own.
- TlLinkCheck at each rebuild: per link, the connector as in the game's block (ways on / back, rungs, the hull's count), A's way, ours; BAD marked.

## 2.1.0-dev.58z21 (2026-11-03)
- Traffic links: the forced reroute stops scanning the car's route after it writes one. Before, the loop went on with the stale old entry as "prev"; with chained links (A's next lane being another link's A, e.g. 215 73>10 then 215 74>47) the second link matched and wrote its connector right after ours (route 73 -> 101 -> 88), so the car froze at the connector's end, jumped ~25 m and zigzagged off-road. Found with the F mark (slot 213); TlLinkCheck showed the game data itself correct (29 links, 0 bad).

## 2.1.0-dev.58z22 (2026-11-04)
- Measured live (ReadProcessMemory sampler, 90 s, 389 sections): the game's own 90 deg junction turns (radius 6..13 m) are driven at 15..25 km/h; our connectors (70..80 deg, radius 20..28 m) at 19..28 km/h, i.e. the same, though twice as gentle. A 58 deg native turn: 44 km/h. So the AI's turn speed follows the angle more than the radius.
- Test: odd links get dense rungs (each 1.5 m, up to 24), even links as before (6 m, up to 12), to see whether the speed follows the angle per rung.
- Cars passing through each other: the marks (slots 154/222) show a car on connector 215 95 crossing native lane 215 84>83 4 m apart; our connectors are in no junction, so neither car yields. Slot +0x58/+0x5a look like the per-section car list links (prev/next slot).

## Release 2.1.0 (2026-11-04): seasons, puddles, faster passes, DroneCam add-on support
- NL_VERSION "2.1.0" (built from 2.1.0-dev.58z22: the traffic tools as they are; the odd/even connector rung test kept,
  it only touches links a player makes in the experimental traffic editor).
- The included NewLook.ini: 2.0.0's shipped values, every new setting at its code default (Season 0 = summer, the
  tests and debug views 0), the DroneCam keys (DC_*) left out (DroneCam keeps them in its own ini).
- New data file shipped: NewLook_puddles.txt. Not shipped: NewLook_traffic_links.txt, NewLook_world.txt (the author's).
- Texts: publish/github/release_2.1.0.md, publish/nexus/update_2.1.0.txt (350 characters each).
- Packaged: publish/release/NewLook_2.1.0(.zip); the repo copy, CHANGELOG, READMEs and the Nexus description refreshed.

## DroneCam 1.0.0 (2026-11-04): the first public release
- CrashMode and CrashCutscenes 0 by default (the crash scene still has bugs; the user's request). Diagnostics off by
  default: CameraProbe, PursuitProbe, CrashTelemetry, and the new CarIdProbe (the DroneCam_car*.bin dumps were written on
  every car change). ConfigVersion 42: an old ini holding 1 for any of these gets 0.
- ResearchDump (the decrypted image of NFS13.exe) compiled only with DC_RESEARCH: not in released builds at all.
- Repo https://github.com/ZelefRU/nfs-mw-2012-drone-cam (pushed, MIT): _DroneCam/publish/github/DroneCam. Release zip
  _DroneCam/publish/release/DroneCam_1.0.0.zip (version.dll + READMEs + LICENSE; no ini: written at the first start).
  Nexus texts: _DroneCam/publish/nexus/description_en/ru.bbcode, summary.txt.
- NewLook after its 2.1.0 release: kNewParams emptied (green dots = new since 2.1.0 from the next build).

## Release 2.1.0, repacked (2026-11-04): the author's settings, the seasons experimental
- The included NewLook.ini is now the author's own (set for the best look) with: Season 0, Grass 0, PaintFinish 0 (the
  car's own paint), SecWeather 0, ShowOverlay 1, the tests and debug views 0. The author's SecLook 0 (COLOUR off) kept.
- The seasons' settings (307..324) are orange (kExpParams): experimental like the grass and WEATHER.
- menu.inc taken back from the release copy (kNewParams had been emptied after packaging), rebuilt as 2.1.0;
  kNewParams emptied again afterwards for the next cycle.

## 2.2.0-dev.1 + DroneCam 1.1.0-dev.1 (2026-11-04): the photo mode
Asked for: a photo mode like the Realistic Plugin's shots (the car sharp, the road and walls streaked), with the values
shown on screen. DroneCam's free camera (the ' key) is the photo camera:
- DroneCam: Z / X zoom (FOV written at the camera's +0x80; the mouse slower when zoomed), Q / T roll, Backspace both
  back; C follows the car (carried by the look-at point's step); G freezes time, , / . the game's speed 1 .. 1/50
  ([[0x10EDAD0]+8]+0x1531C, written every update, 1 back when the camera ends or stops); the camera glides
  (FreeCamSmooth, 0.25 s). The car's speed per game second kept while frozen (for the blur). DroneCam_GetPhoto exports it.
  A watch thread: the camera's updates stop for 0.4 s with our speed written: the speed back to 1 (a menu); if a
  freeze (0) itself stopped them, freezes write 1e-4 from then on (not known yet whether 0 stops the camera update).
- NewLook (photo.inc, PS_PhotoBlur / PS_PhotoDof): right after the game's last post pass, before our grading:
  the motion blur of a camera following the car (each world point's streak = its screen place with the camera moved by
  the car's travel over the shutter, -/+ half; the player's car's box (t77 or the CPU copy) not blurred and not smeared
  over the rest; the sky not streaked); depth of field by a real lens (the vertical FOV from the camera record ->
  focal length on a 24 mm frame, f-number, focus = the car's middle or by hand), a 48-tap golden-angle gather.
  The HUD hidden (draws after the last post pass skipped). A panel at the bottom middle: zoom, FOV (mm), roll, time,
  following, DOF f/ and focus, shutter and the car's speed, the keys; V hides it.
- Keys in NewLook while it is on: [ ] focus, \ on the car, - = aperture, 9 0 shutter, N DOF, M blur, V panel; NewLook's
  Ctrl+T, Shift+T, Shift+X off meanwhile (T rolls, X zooms).
- Settings 427..437 (green): DC_FreeCamSmooth, DC_FreeCamSpeed (a third DroneCam range P_DC3), PhotoDof, PhotoAperture,
  PhotoFocus, PhotoBlur, PhotoShutter, PhotoStreak, PhotoHideHud, PhotoPanel, PhotoBlurMax; in the DRONE CAM group
  under "photo mode".
- Not yet verified in game (built, shaders compiled offline with fxc). Open: is the depth buffer still the scene's at
  the last post pass; is the game's FOV vertical (the panel takes the FOV from our camera record).

## 2.2.0-dev.2 + DroneCam 1.1.0-dev.2 (2026-11-04): the photo mode reworked after the first test
- The panel, the hidden HUD, NewLook's photo keys did nothing: DroneCam_GetPhoto (stdcall) was not in version.def
  (only the cdecl exports come out undecorated): added.
- Time stops as soon as the free camera comes on (FreeCamPhoto=1).
- Keys cut down (Z, W, - are the game's, C another mod's): ESDF move, R / Space up, A down (W freed), Shift faster,
  the mouse wheel the speed (x1.2 a notch, saved as FreeCamSpeed; a WH_GETMESSAGE hook on the game window's thread,
  the wheel taken from the game meanwhile), Ctrl+E / D zoom, Ctrl+S / F roll, G time. Everything else in a new menu
  group PHOTO (under DRONE CAM): FreeCamPhoto (its switch), camera smooth (FreeCamGlide, off: plain as before, the
  "stiff, physical" feel was the 0.25 s glide), glide time, speed, follows the car, game speed; depth of field, aperture,
  focus, biggest blur; motion blur, shutter, longest streak; hide HUD, panel. NewLook's photo keys gone.
- Bounce light noisy and in patches at its full strength (the user's shot: blotches on the car's paint): BounceRays
  (438: 8 / 16 / 24 rays, 16 default, in the quality presets 8 8 16 24; P39.w & 16 / 32), and the 4x4 blur weighted by
  the full-size G-buffer normal too (a panel no longer takes the light of the one next to it).

## 2.2.0-dev.3 + DroneCam 1.1.0-dev.3 (2026-11-04): stopped time is not 0
- The user's test: with time stopped the picture froze (our panel drawn, the game's HUD over a still frame). The camera
  updates went on (no watch message), but at the game's speed 0 the game draws no new world picture (its last frame
  composed again, no last post pass: our HUD skip and effects never ran). Stopped now = FreeCamFreeze (0.0005 by
  default; 443 DC_FreeCamFreeze in PHOTO). The menu shows 4 decimals for steps under 0.001.

## 2.2.0-dev.4 (2026-11-04): the frozen screen was our HUD skip
- dev.3 did not help: the screen still showed old frames, the menu left trails. The cause: the photo mode's HUD skip
  left out every draw after the game's last post pass, the frame's own (opaque) copy to the back buffer among them.
  Now only blended draws are skipped there (the HUD's). The stopped time's 0.0005 kept (FreeCamFreeze; 0 may work too).

## 2.2.0-dev.5 / DroneCam 1.1.0-dev.4 (2026-11-04)
- Motion blur did nothing: time stops on entering the free camera, so the car speed was never measured (0). DroneCam now takes the speed from before entering (log: photo: car speed at entry).
- Photo mode with time stopped: bounce history weight 0.985 (more frames averaged; less noise on a still picture).
- Open: user reports noise with BounceRays 24 (AO vs bounce?) and pixelated shadows; asked to isolate by toggling.

## 2.2.0-dev.6 (2026-11-04)
- Photo blur: the car mask began 6 cm above the floor, so tyre bottoms (and the spray over them) were streaked with the road: a piece of the wheel missing. Wheel zones (|x|>0.5, 0.85<|z|<2.0) now count down to -8 cm; the road under the sills between them stays streaked.

## 2.2.0-dev.7 (2026-11-04)
- dev.6 wheel zones left sharp road patches round the wheels. Now: below 25 cm a surface facing up (normal from neighbouring depths, |n.up|>0.9) is road, not car; wheel zones still count down to -8 cm otherwise.

## 2.2.0-dev.8 (2026-11-04)
- Blocky flickering bounce light on the lower body of a moving white 918: HistPoint dropped the history for everything on the player car below 0.8 m that is not paint, and the paint mask misses this car. Now only in the wheel zones (|x|>0.45, 0.8<|z|<2.1). Affects GI, sun-shadow and SSR history alike.

## 2.2.0-dev.9 (2026-11-04)
- Snowfall: the 36 m box only followed the camera, so a free-camera / zoomed shot of a car far away had no flakes round the car. When the car (SK[0]) is over 14 m from the camera, every other flake slot is centred on the car instead (VS_Leaf).

## 2.2.0-dev.10 (2026-11-04)
- dev.8 reverted (history on the low body smeared GI, SSR and shadows into mush while driving: PlayerPrev uses a few-frames-old matrix).
- PS_GIBlur on the player car (OnPlayer): no history at all; a 16x16 half-res average of this frame (distance + normal weighted) instead.

## 2.2.0-dev.11 (2026-11-04)
- Grain on the player car low body: AO x sky occlusion (PS_ABlur) had no history there (HistPoint) and only a 5x5 blur. On the player car (OnPlayer) now a 12x12 half-res average of this frame, distance + normal weighted, no history (as PS_GIBlur in dev.10).

## 2.2.0-dev.12 (2026-11-04)
- HalfChecker flicker on the player car: with no history there (dev.10/11) the half-samples-a-frame and the frame-shifted noise changed every frame. In PS_Half on the player car (static sCar): all samples each frame, IgnStill and an unshifted GI pattern.

## 2.2.0-dev.13 (2026-11-04)
- Map lamps: a spot cone and a shape. MapLamp + cone (half angle, deg; 0 all round), aimYaw / aimPitch (deg), width /
  height (m: a rectangle facing the aim). Saved as 5 optional columns after the zone channel (lamps file header says so).
  Lamp editor (view 24): props 5..9 (I/O pick, K/L change); a new cone points down; Ctrl+C / Ctrl+V copy them too.
- Lamp buffer t33: 5 entries a lamp (was 4): + A (half width, half height). PS_LampFix and the CPU buffers / viewport
  follow. LampNear(): the rectangle's point nearest the shaded point stands in for the lamp (LampShade loop, LampOne,
  the screen shadow ray of the picked lamps). The air glow, tiles and editor dots still use the centre.
- Not done: auto light from emissive objects (signs); baked light off (to research: are the lightmaps in a G-buffer
  target of their own or in the game's ambient?).

## 2.2.0-dev.14 (2026-11-04)
- Lamp editor: MMB adds a lamp at the cross again (MapAddAtAim, removed in 1.92 with Shift+K; now the middle button only, view 24 only). Keys moved: post template Shift+I -> Shift+H (Shift+H elsewhere still saves), tie to object Shift+O -> Shift+N. Shift+I/O in view 24 now switch sections as elsewhere.

## 2.2.0-dev.15 (2026-11-04)
- Lamp editor: the selected lamp's cone and shape drawn. Cone: the circle where the light lands (3x the gizmo length
  out), 4 lines to it, the axis; the orange square on the rim drags the angle (1..85 deg), the square in the centre
  drags the aim. A shape without a cone: an arrow where it faces, its tip drags the aim. Rectangle: its frame, blue
  squares on the side / top drag the width / height (both ways from the middle, 0.05..30 m).
- LampCB + selD (aim, cone cos), selA (half w, half h, drawn length, on). Handles are drag ids 11..14 (hover 14 px).
- Untested in game.

## 2.2.0-dev.16 (2026-11-04)
- Map lamps: their own glow in the air. MapLamp + glowSet, glow (x; 0 = none), glowR (m; 0 = the Lamps' light radius,
  capped by it: the glow tiles are cut by that radius). Lamp editor props 10 / 11 ("glow in air", "glow radius"), K/L;
  copied by Ctrl+C / Ctrl+V. Saved as 2 more columns after the shape (written with zero shape fields when only these set).
- Upload: A.z = glow - 1 (0 = x1 for every lamp not from the map), A.w = glow radius; glow 0 sets X.z = 1 (left out of
  the glow, as a group without it). LampGlow: radius min(A.w, P8.z), strength x max(1 + A.z, 0).
- Untested in game.

## 2.2.0-dev.17 (2026-11-05)
- AMD player's log (2.1.0, RX 9060 XT, ReShade dxgi.dll): "paint mask: a 4096x4096 / 1920x1080 target" and "season: the
  leaves' mask 4096x4096 / 1920x1080" 16305 times each: the game draws its G-buffer into a square 4096^2 view too every
  frame (the sun pass skipped it since 1.98a, MainTarget() did not). The paint mask was remade twice a frame and the
  screen-size one left uncleared (its clear was spent on the 4096 one): garbage in the reflections on the paint (sharp
  dark-blue blotches on a blue car). Fix: MainTarget() also rejects views not of the screen's shape; a new paint mask is
  cleared first. Likely also the cause of "snow only in races" (the season pass guarded by MainTarget could run in that
  view first, g_snFrame then spent): unconfirmed, the log was autumn only.

## 2.2.0-dev.18 (2026-11-05)
- AMD player: blocky sky. His log: "sky: the game's views a frame: ... 4096x4096 main, 1920x1080 other": the square
  4096^2 view came first and SkyBeforeDraw took it as the main view (only the width was checked); the screen then got
  the other-view clouds (half size at most, no history, lowest quality): big blocks. isMain now also needs the screen's
  shape (as MainTarget, dev.17). Left as they are: objtools.inc:213, worldedit.inc:1173 (editor tools, width only).

## 2.2.0-dev.19 (2026-11-05)
- Lamp shadow maps flickered: pieces of a lamp's light (cube faces) went dark and came back one by one, several times a
  minute. Cause: 32 slots for 4300 map lamps; a slot taken over (or a face redrawn: lamp moved, reach changed, camera
  much closer) was drawn into the face in place over several frames (100 casters a frame) while the shader read it:
  another lamp's depth, or half a map. Fix: faces drawn into g_lsScratch (one 256^2 D32) and copied into the array when
  finished; LsSlot.valid[f] per face (cleared on takeover, a move > 25 cm, another reach; kept on a redraw for the camera
  coming closer or a tiny move); LsSlotOf returns slot + mask / 32, LampMapVis skips faces not in the mask (lit).

## 2.2.0-dev.20 (2026-11-05)
- dev.19 broke the lamp maps: with them on no lamp light anywhere (the user's screenshots). The faces read were the
  array's, filled only by CopySubresourceRegion from the scratch face: evidently it did nothing (never cleared: 0 =
  all shadowed); not found why (whole-subresource depth copy, same typeless format; our hook on the context's
  CopySubresourceRegion is a suspect). Replaced: no copy. The array has 2 layers a face (320 slices, 84 MB); a face is
  drawn into the layer not read (g_lsDrawLayer, cleared at its start) and LsSlot.front[f] flips when it is finished.
  X.x = slot + (valid mask | front mask << 5) / 1024; LampMapVis reads slice (slot * 5 + face) * 2 + front.

## 2.2.0-dev.21 (2026-11-05)
- Lamp editor gizmo glowed (drawn into the HDR scene before the game's exposure and our bloom: at night x many).
  PS_Editor's colour now x DbgScale() (1 / the game's exposure, t56 bound for it) x 0.7.
- Tilt at -85 and below broke the rectangle and lost the turn: U = cross(up, dir) fell back to (1, 0, 0) at
  |dir.y| >= 0.99 (pitch beyond ~82 deg). Now the CPU keeps the tilt within +-89.9 for dir (upload, editor axes) and
  U comes from the turn (CPU: (cos yaw, 0, -sin yaw); HLSL: normalize(dir.z, 0, -dir.x), both places).

## 2.2.0-dev.22 (2026-11-05) - lamp performance
- Pass profile (5120x1440, night, STREET LAMPS alone, dev.21): lamps 3.5 ms of the frame: lamp pass 1.50, the strongest
  lamp at full size in the sun pass 0.81, the snapshot 0.65 (for the lamp finder only), glow in the air 0.56, tiles 0.12;
  screen-space shadows 0.43, shadow maps 0.44 (NewLook_profile.txt).
- The lamp finder removed (`lamps = false`: PS_Emit and its read-back no longer run; the camera has CamReadBack since
  dev.22f). The snapshot (g_hrt[4] / [6]) now only for the bounce, the reflections, the rain's drops and the smoke
  (g_snapUsed: set where rainfall.inc / smoke.inc bind t80; kept made 8 frames after).
- The glow in the air (and the headlight beams in it) in a pass of its own, PS_LampGlow, at half the lamp light's size
  (g_lampGQ; PS_Lamps then gets P14.x = P15.x = 0); GlowAt reads its size from the texture (LampTexAtS); GlowSrv()
  picks g_lampGQ when it was drawn this frame.
- Lamp shadows by distance: the map's soft blocker search within 30 m only (2 taps further), the screen-space ray within
  60 m (was 120).
- Not done: the strongest lamp at full size cheaper (item 4), checkerboard + history for the lamp pass (item 5).
- Untested in game.

## Research (2026-11-06): the "E3 graphics" mod (nfsmods.xyz 7977) and the environment keyframes' layout
- The mod replaces GLOBALEFFECTS.BNDL (116/214 effect resources, +10 materials, +6 textures), POSTFX.BNDL (bloom: 7
  floats) and HAWAII/ENVIRONMENT.BNDL (all 25 timelines -> one 17-key day, 9 colour cubes, 24/27 sky textures).
  Installed for viewing; originals in _backup_mod7977_originals (RESTORE_ORIGINALS.bat).
- The schemas (type 0x14) carry the type names (Genesys.Gen.EnvironmentKeyframe{.Camera,.Clouds,.Fog,.HeatHaze,
  .LightRig,.Mini_DOF,.Sky,.Vfx,.Weather}, EnvironmentTimeline{.TimelineKeyframe}, LayerFog, EnvironmentSettings{...});
  field names only as hashes (not CRC32/FNV/djb/lookup2/3/murmur3 of the names tried; no field names in NFS13.exe).
  Field entry = 0x1c bytes from schema +0x28: type hash, 0, name hash, size, offset, flags, 0 (count = byte 2 of
  word 0; flags 0x0204000N = array of N; 0x01xx0001 = pointer to a sub-struct). A keyframe object: sub-struct offsets
  at +0x20..+0x40 (Camera, Clouds, Fog, HeatHaze, LightRig, Mini_DOF, Sky, Vfx, Weather). A timeline: +0x10 the
  entries' offset, +0x14 their count (u16); entry 0x1c: the keyframe as an import at +0xc, its hour at +0x18.
- Tools: worldtools/env/gen.py (schema reader, decode), tod.py (timelines, value at an hour); table.txt = each field
  at 0..21 h, the original's median over the timelines vs the mod.
- Guesses from the values: LightRig#2 = the key light (sun / moon) colour (noon ~7.9/5.9/3.5); LightRig#1/#3/#4 fill /
  ambient colours; Fog#0 the fog colour, Fog#6 its distance (orig ~1400 m by day, 20000 at night; mod 450..940);
  Sky#0..#2 the sky's colours; Weather#1 the wet road (0.23 -> 0.8 at night in the mod).
- User looked at it in game: "так себе", not wanted; originals restored (md5 checked). No E3 preset. The keyframe
  layout and tools stay for our own time-of-day work.

## 2.2.0-dev.23 (2026-11-06): the world editor's middle button picks a piece again
- User: in Ctrl+J the middle button no longer selects one piece of an object (the lamp editor's MMB add works).
- Log: every MMB pick ran its 8 tries "reading the object's pieces..." then "cannot be split", with no mesh failure
  logged. Cause: the pieces table (g_weMesh, 512) never freed an entry (each holds its buffers); with 127 part edits
  and the world's streaming bringing new buffers it filled up: WeMeshOf found no free slot in its 32 probes, so the
  wanted model's mesh was never read.
- worldedit.inc: 2048 entries; WeMesh.used (the last lookup's frame); with no free slot the oldest ready / failed
  entry unused for 600+ frames in the probes is dropped (WeMeshDrop: buffers released, memory freed) and reused at
  once (no hole in a probe chain; the per-frame job limit is checked first). Log lines: "an old mesh given up",
  "no slot for a mesh's pieces".

## Research (2026-11-06): turning the game's baked light off (not done, the plan)
- Where it is: the G-buffer materials write o3 = sqrt(lightmap x albedo + vertex light + planar reflection + emissive)
  x exposure (G3.rgb, "the additive"); our PS_Sun adds G3 squared. So it cannot be told apart in the sun pass alone.
- The baked street lamps: the materials' constants LightmappedLights{Red,Green,Blue,Alpha}ChannelColour (+ the
  texture LightmapLightsTextureSampler): channels of a lamp lightmap, coloured / switched by those constants.
- Plan A (precise, lamps only): as skyrefl.inc does for SkyReflectionAverage*: at shader creation find the PSs with
  LightmappedLights*ChannelColour by reflection (slot + offsets), at their draws swap the buffer for a copy with
  those colours x a new param "BakedLamps" (0 = off; our lamps replace them). Reflections and windows kept.
- Plan B (quick, coarse): texreplace a black LightmapLightsTextureSampler texture.
- Plan C: the day's baked GI (the LightMap on uv2): a separate multiplier in the same swap, if a constant scales it;
  otherwise its texture only.

## 2.2.0-dev.24 (2026-11-06): the game's baked street lamps off (plan A)
- New BakedLamps (444, lamps section, default 1 = the game's): skyrefl.inc's note now also finds, per PS, the cbuffer
  holding LightmappedLights{Red,Green,Blue,Alpha}ChannelColour (offLm[4], -1 absent; entries made for shaders with
  them even without SkyReflectionAverage*); SkyReflBefore swaps the buffer for a copy with those colours x BakedLamps
  (with or without the sky tint; the copy's version keyed on both). Shaders with the lamps in another buffer than the
  first matching one: counted (log "with them in another buffer: not done"). Log line every 900 frames: "baked lamps: N
  shaders, M draws x k". Not checked in game.
- dev.24 in game (user): BakedLamps 0..1 changed nothing seen. Log: 22 shaders, 17612 draws swapped at 0: the
  channels' colours are not what lights the streets (or not alone).
## 2.2.0-dev.25: the lamp lightmap texture black (BakedLamps < 0.5)
- skyrefl.inc: for those shaders the texture named LightmapLights* (texLm) bound to a 1x1 black SRV at their draws,
  put back in SkyReflAfter; every texture name with "ightmap" logged once ("baked lamps: a shader texture ..."), to
  know what else bakes the light if this is not it. Not checked in game.
- dev.25 in game (user): no change either. Log: 4504 draws with the LightmapLights texture black at 0.35, only one
  such name (LightmapLightsTextureSampler, t6) among those 22 shaders. So the street lamps' light seen on roads / walls
  is not drawn by these shaders' lamp lightmap. Next suspects: the materials' own LightMap (uv2: day GI + night light
  together) and the per-instance / per-vertex baked light ("InstanceAdditiveAndAO" blocks in the units' instance
  lists, o3's vertex light). Next step: log every PS texture / vertex input name with "ight" or "Additive" across all
  shaders, pick a lit road pixel's draw (the texture picker) to see its shader and inputs. BakedLamps kept (harmless).

## 2.2.0-dev.26 (2026-11-06): the lightmaps' global intensities
- Offline scan of SHADERS1.BNDL (worldtools/env/shader_scan.py: every DXBC's RDEF / signatures): 680 PSs, 266 write
  the 4-target G-buffer. Their light inputs: LightMapTextureSampler (90), AOMapTextureSampler (99),
  LightmapLightsTextureSampler (22), IlluminanceTextureSampler (17); constants gGlobalCB.
  DynamicLighting_GlobalLightMapIntensities (float4, 153 shaders), gMaterialCB.AdditiveIntensities (float2, 130; in
  gObjectCB in 16), gMaterialCB.lightMapIntensity (50), LightmapColour (31), gObjectCB.InstanceAdditiveAndAO (11).
- skyrefl.inc: SrSh.offGli; BakedLamps also scales that float4 (all 4) at those draws; its min / max over 900 frames
  logged ("GlobalLightMapIntensities in N: min .. max .."), to tell which channel is the lamps (night vs day).
  g_sr 512 (was 256). Not checked in game.
- dev.26 in game (user, screenshots): at 0 all the baked light goes (windows too, the light on buildings from lamps
  that are not there), the street lamps' own glow-dots stay. GlobalLightMapIntensities at night: 1 1 1 0, constant.
## 2.2.0-dev.27: which channel
- BakedLampsCh (445, 1..15, default 15): the bits of GlobalLightMapIntensities it dims (1 x, 2 y, 4 z, 8 w): to find
  the channel of the lamp light on buildings vs the windows. Not checked in game.
- dev.27 in game (user): channels 1..15: the baked light flips on / off with bit 1 only (y z w: nothing seen).
## 2.2.0-dev.28: the lightmap's light without the windows
- A window facade PS disassembled (SHADERS1; d3dcompiler D3DDisassemble): lightmap light = LightMap.rgb x GLI.x x
  gMaterialCB.AdditiveIntensities.x (+ the AO map's), windows = spec.a^2 x AO.w x LitWindowColour x GLI.x x
  AdditiveIntensities.y, all x albedo. So GLI.x dims both.
- skyrefl.inc AiNote / AiBefore / AiAfter: the buffer with AdditiveIntensities (130 PSs, mostly gMaterialCB) swapped
  at their draws for a copy with .x x BakedLamps (cache of 64 copies keyed on the buffer + its fill number + k);
  skipped when that slot is already swapped by SkyReflBefore. BakedLampsCh (GLI bits) now 0 by default (a test).
  Log every 900 frames: "baked light: AdditiveIntensities in N shaders, M draws x k". Not checked in game.
- dev.28 in game (user): BakedLamps 0 with channels 0: no change seen (log: 146 shaders, ~1.8M draws a 900 frames
  swapped); channels 1: the windows and part of the map's light go, the lamp light on the roads stays. The road PS
  with IlluminanceTextureSampler (disassembled): light = AI.x x LightmapColour x GLI.x x Illuminance.y, so .x should
  have done it: either the swap does not reach the picture, or the road pools come from elsewhere.
  (Crashes reported at the car's start, 11:55 / 11:56: MW2012FpsUnlock's crash guard emulated 4.6M game faults
  (first at 0x8AA08B / 0xED9AD7), then itself faulted at 0 -> the game died; dev.28's swap was inactive then. User:
  skip for now.)
## 2.2.0-dev.29: a test of the swap
- BakedLampsCh 16 (+ GLI bits, range 0..31): AiBefore also scales AdditiveIntensities.y (the windows): if the windows
  do not go at BakedLamps 0 + channels 16, the material swap does not reach the picture.
- dev.29 in game (user, screenshots): BakedLamps 0 (AI.x): the billboards' light, the bridge's and some buildings'
  uplights go; channels 16 (AI.y): all the windows go -> the swap works. The road lamp pools stay.
## 2.2.0-dev.30: the roads' and terrain's lightmap
- Offline: the G-buffer PSs without AdditiveIntensities that read LightMapTextureSampler are the roads (RoadDepth,
  Line_*, ColourMap / DetailMap) and the terrain (Tiling1..3): x gMaterialCB.lightMapIntensity (float). AiNote takes
  it when AdditiveIntensities is absent (AiSh.ai false: only [0] scaled, the test bit 16 not). Not checked in game.

## 2.2.0-dev.31 (2026-11-07)
- dev.30 result (user): BakedLamps 0 removes billboard/bridge/building uplights (AdditiveIntensities.x); windows kept; channel 16 (AI.y) kills windows only. Road lamp pools stay with every lightmap factor at 0 and NewLook lamps off.
- dev.31: hypothesis — the road pools are the game's deferred point lights (LightKindOf == 1, deferred_lightPositions/Colours). GameLightSkip() skips those draws while BakedLamps < 0.5 (headlights = kind 2 untouched). Log line "the game's point lights skipped N" every 900 frames.
- Build fix: g_glSkipped declared before #include "skyrefl.inc" (its log uses it).

## 2.2.0-dev.32 (2026-11-07)
- dev.31 result: "point lights skipped 0" — the road pools are not the batched deferred_lightPositions lights. User: knocking a lamp down removes its pool -> a per-object light.
- Log showed gObjectCB layouts with deferred_lightColour + deferred_lightPosition (singular) and + deferred_lightDirection: per-object light volumes. dev.32: NameShader collects PSs reading deferred_lightPosition (not kind 1/2) into g_objLightPS; GameLightSkip skips them too at BakedLamps < 0.5.
- Road shader (pick f0aaf6ee): o3 = albedo*v5 (vertex light) + albedo*LightMap*lightMapIntensity(8) + planar reflection. Test bit BakedLampsCh 32: planarReflection texture bound black in lightmapped shaders (range now 0..63).

## 2.2.0-dev.33 (2026-11-07)
- dev.32 result: no change in any mode; log: object-light PSs found 0 (deferred_lightPosition lives in a VS's gObjectCB, not a PS), reflections black 25-45k draws with no visible change -> pools are not the planar reflection.
- New debug tool dbgskip.inc: DbgSkipPS (446) / DbgSkipVS (447) skip all draws of the N-th pixel / vertex shader (numbered in first-drawn order, immediate ctx, lists fill only while the tool is on). Menu line "DEBUG skip: ..." shows name and draws/frame; PS disassembly -> NewLook_textures\picked\dbg_ps_N.txt; for VS the log lists the PSs drawn with it. In the lamps section advanced list.

## 2.2.0-dev.34 (2026-11-07)
- dbgskip found the road pools: PS 195 (spot light volume: deferred_depth/normalBuffer + DiffuseSampler + SpecularSampler, light data from the VS, TEXCOORD3 = direction) and PS 194 (point: parks/walls). The rest of the user's map in TODO.md.
- NameShader marks them by that signature (GameLampOf 2 spot / 1 point, logged "the game's lamps: a ... light shader"); new params GameRoadLamps (448), GameWallLamps (449) skip their draws in GameLightSkip.

## 2.2.0-dev.35 (2026-11-07)
- dev.34: road lamps OK; "park lamps" switch killed all lighting: the signature also caught the world's own deferred lighting PSs (they bind AdditiveSampler at t2, Diffuse/Specular later). Now a lamp needs DiffuseSampler bound before AdditiveSampler (lamps: depth t0, normal t1, Diffuse t2, Specular t3, Additive t4).

## 2.2.0-dev.36 (2026-11-07)
- dev.35 still caught the world's lighting (bind-point compare useless: GetResourceBindingDescByName finds the sampler entry of the same name). Now the PS's resource-name list must contain "normalBufferSam,DiffuseSampler," (lamps) — the world's lighting has "normalBufferSam,AdditiveSampler,".

## 2.2.0-dev.37 (2026-11-07)
- dev.36: park/wall lamps switch OK (user).
- Y (mod off) now leaves the game's light as is: GameLightSkip, AiBefore and the lightmap part of SkyReflBefore check g_enabled.
- dbgskip dumps now dbg_ps_N_<codehash>.txt (the N differ per run; dbg_ps_106 had been overwritten by a car-paint PS).
- Next: the lamps' halo PS (to find again with DbgSkipPS) -> its own toggle; the road's remaining warm pools with all lamp settings 0: road PS = albedo*v5 (VS-made, TEXCOORD4) + albedo*LightMap*lightMapIntensity + reflection; LM already x0 -> v5 or another road shader: needs a Shift+X pick on a lit road spot.

## 2.2.0-dev.38 (2026-11-07)
- User's dbgskip finds: lamp beams = PS 28 (TonemapSampler,DiffuseSampler,|gVfxConstants; code FNV low32 f922023d), lamp halo = PS 214 (GenericSamplerA,TonemapSampler; b2dd1d22); VS 24 = all glows at once.
- New toggles GameLampHalos (451), GameLampBeams (452): LampFxNote matches the PS code hash at creation; GameLightSkip skips them (Y off: not).
- The road's remaining overall light: the Shift+X pick on it was OUR road POM shader (matpom.inc): o3 = col * v7.xyz (TEXCOORD5 from the game's road VS: light baked in the road) + reflection. New RoadBaked (450) x v7 via PomCB PM2.x (cbuffer 16 -> 32 bytes). Only while our road relief is on (else the game's own road PS).

## 2.2.0-dev.39 (2026-11-07)
- dev.38: halos, beams, road toggles OK (user). Markings and kerbs still lit: picks fa08e928 (road Line_*), c7e8a682 (Decal_*), c9e86a7c (MaterialDiffuse, kerb) — game PSs, light from a VS interpolant.
- Offline (shscan/vsdis.py on SHADERS1): the road VSs read COLOR + gGlobalCB DynamicLighting_GlobalLightMapIntensities; e.g. VS 0x10000084d37a746: o8 (TEXCOORD5) = COLOR.rgb^2 x GLI.x x 0.318. So the road's baked light = vertex colour x GLI.x.
- VsGliNote (HkCreateVS) notes every VS reading GLI; VgBefore swaps its gGlobalCB copy with GLI.x x RoadBaked (450) (PS-side GLI untouched: windows kept). matpom's PM2.x back to 1 (the VS does it; else k^2).

## 2.2.0-dev.40 (2026-11-07)
- dev.39: markings and kerbs go with RoadBaked (user: all good).
- Our lamps' glow in the air (LampGlow, NewLook.hlsl): points keep the closed form; spots and shaped lamps (LD.w > 0 or LampA.xy) now integrate 12 jittered samples along the view ray inside the lamp's radius: source = LampNear (the rectangle's nearest point: halo follows the shape), cone factor with a softer edge (x1.6, +0.35 bias, squared) and a small all-round halo within 0.6 m of the mouth. Offline compile check: scratchpad hlslc.py on sky.inc kCloudCommon + NewLook.hlsl (PS_LampGlow, PS_Lamps OK).

## 2.2.0-dev.41 (2026-11-07)
- dev.40: the cone shows but dotted (user): the jitter at the glow's quarter size. Now 16 even steps, no jitter.
- Per-object baked light (user's ask): WeEdit.dim (0..4, x (1 - dim/4)); world editor Ctrl+J: , / . dim / brighten the selected objects' baked light by 25% (undoable), saved as "baked k" in the world edits file; WeKeep (hidden | moved | dim) keeps such edits. WeBakedK() (g_weKey of the draw, model edits only, not parts / copies) multiplies AiBefore's factor (AdditiveIntensities.x: windows kept). WeBefore runs before BeforeDraw, so g_weKey is the same draw's.

## 2.2.0-dev.42 (2026-11-07)
- dev.41: cone smooth but "slides on the ground" (even 16 steps over up to 2 x radius = ~7 m apart, cut by the surface). Now equi-angular sampling about the ray's nearest point (t = tc + h tan a), weight pd2 / d2, x da / h: dense near the lamp, stable.
- Per-object baked light did nothing: edits saved (baked 0.75 / 0.00) but the log's AI draws stayed 0. Diagnostics added to the "baked light" log line: draws keyed (WeKeyed), with an object's own factor (g_aiObj), of them baked-light shaders (g_aiCand).

## 2.2.0-dev.43 (2026-11-07)
- dev.42: cone OK; per-object baked light works (the user had tested inside Ctrl+J, where our effects are off).
- Our spots' glow split: LampBeam (453, P38.z) the cone in the air, LampHalo (454, P38.w) + LampHaloSize (455, m, P5.z) the all-round halo round the lamp's own shape (was a fixed 0.25 within 0.6 m). Point lamps keep the closed form (LampGlow only).

## 2.2.0-dev.44 (2026-11-07)
- Per-lamp cone and halo in the air (user): MapLamp.beam / halo (default 1), lamp editor props 12 "glow: cone", 13 "glow: halo" (K/L 0.1 steps, 0..6.3), saved after glow / glowR in NewLook_lamps.txt (old lines: 1 1), Ctrl+C / Ctrl+V copy them. Upload: LampX.w = -(1 + 64 round(beam*10) + round(halo*10)) for map lamps (car lights use X.w > 0; PS_LampFix passes X.w < 0.5 through); LampGlow decodes and multiplies P38.z / P38.w.

## 2.2.0-dev.45 (2026-11-07)
- dev.43/44: cones and halos gone (user): P38.zw were set only in AirPass's constants; the lamps' glow (PS_LampGlow) uses SunPassLocked's cb (lcb = cb), where they stayed 0. Now set there too (next to P5.z).

## 2.2.0-dev.46 (2026-11-07)
- dev.45: cones back (user). Rectangles still had a hard start: in front of the plate the nearest point is ~0 m away (a flat bright plate with sharp edges). Now a soft core by the shape (0.3 + 0.5 min + 0.15 max half-size, m) added to d2 (and to the weight's pd2), halo exp(-2.5 d2s / size^2) instead of (1 - d2/size^2)^2.

## 2.2.0-dev.47 (2026-11-07)
- Lamp groups made in the game (lamp editor): Ctrl+G = a new group from the selected lamp (its colour, power, cone,
  shape, glow, cone/halo in the air, zone channel), then its name is typed (letters, digits, Space/- = _, Enter, Esc);
  Ctrl+R renames the selected lamp's group. Preset grew: set bits (1 cone 2 shape 4 glow 8 cone/halo 16 channel) +
  the values, extra columns in NewLook_lamp_presets.txt (old lines: nothing shared).
- A lamp put in a group (K/L on "group", MMB add with the last group) takes the group's shared values; place and aim
  stay its own. K/L on a group lamp's cone/shape/glow/channel (and handle drags) go to the group and all its lamps
  (Ctrl held: this lamp only); hue/saturation/power on a group lamp now edit the group itself.
- Knocked-down lamps without a tie (LampGameKnock, 456, on): GlNote in GameLightSkip reads each game lamp draw's VS
  gObjectCB (slot 1, 96/112 bytes: deferred_lightPosition at 16/32, world matrix after) and marks the map lamp within
  4 m seen (3 tries: as given, + camera, the matrix's translation; votes in the log). A lamp seen 20+ times goes dark
  when near (0.75 x the farthest seen, 15..60 m), on screen, the game drew 3+ lamps that frame and it was not drawn
  for 40 frames; back when drawn again. CB copies kept on for it. Untested in game.

## 2.2.0-dev.48 (2026-11-07)
- Knocked lamps go out at once: unseen 6 frames (was 40), checked by 4 points from the lamp down 6 m (its light's
  pool: the game draws the volume whenever that is in view), 0.25 a frame. The lamp head alone was above the view
  when the post is hit next to the car (the user: it went out only when looked at).
- Lamp editor panel in sections with icons (GROUP, COLOUR, SHAPE, AIM, GLOW, ZONE; kLampOrder, I/O follow it),
  colour swatches, the group's shared values blue with a diamond.
- Group list (Ctrl+G): all groups 3 a row (swatch, name, lamps), typed letters filter, arrows/PgUp/PgDn/Home/End,
  Enter puts the selected lamp(s) in, Ctrl+N new group (from the lamp, the selection joins), Ctrl+R rename, Ctrl+D twice
  delete (its lamps custom with their colour; undo cleared), Esc clears the filter / closes.
- Several lamps selected: Ctrl+click adds / takes off (cyan ring, bit 20 of P.w in the editor), Ctrl+A all of the
  group (custom: within 30 m). K/L and handle drags go to all selected (aim as a delta, the rest copied; their groups
  too unless Ctrl), Ctrl+V pastes onto them.

## 2.2.0-dev.49 (2026-11-07)
- False knock-outs driving past (the user). Log: the game's lamp positions are camera-relative (matches only with +camera:
  ~160k / 15 s, as given 0, the matrix a few hundred); our camera record lags, so at speed lamps were missed. Now the
  mean offset of a frame's matches corrects the next frame (logged "camera offset"), with the plain +camera as a
  fallback. "no data" draws (up to 900 / 15 s: the constants copy not ready) froze no lamp before: now a frame with any
  of them counts as not seen for none. Not within 7 m of the camera (possibly inside the light's volume).

## 2.2.0-dev.50 (2026-11-07)
- DroneCam's free camera held (DroneCam_HoldFreeCam: keys, arrows, mouse, Ctrl+E/D zoom) while a group name is typed or
  the group list is open; let go on close (only on our own transitions: the benchmark's hold left alone).
- Hints shorter (the editor's 5 lines, the group list's 2): the menu was as wide as the screen.
- Ctrl+click on no lamp keeps the selection.
- The cone gizmo: at most the lamp's light reach (2..12 m), no longer 0.36 x the camera's distance.
- Picking: only lamps sent to the shaders within the last 4 frames (MapLamp.upFrame), within 300 m and not farther than
  the surface in the cross + 4 m (lamps blocks away behind buildings were picked).

## 2.2.0-dev.51 (2026-11-07)
- Far lamps (LampFarReach 457, 400 m; 0 off): the map lamps beyond their near reach (or left out by the 256 cap, 30 m+)
  up to 400 m, in view, into t98 (Buffer, 3 float4: place+radius, colour x knock x weight, spot dir+cos; max 2048);
  VS_FarLamps: a quad facing the eye at the sphere's front (1.25 r), PS_FarLamps: depth -> world, n.l diffuse x the
  radius window x cone x day scale x albedo, added to the lamp light target after PS_Lamps (g_blendAir, src.a 1: alpha =
  the distance kept). No shadows, zones (channel > 0 lamps left out), glow. Near lamps fade out over their last 25 m
  while the far ones fade in. Untested in game.
- Knock-outs only for breakable lamps (the user: lamps on no post went out): Ctrl+B (lamp editor, the selection too)
  marks breakable (saved: channel + 256), Shift+N tied ones count; LampGameKnock 2 = also any at a game road lamp
  (spot, glType 2). Match radius 3 m. Ctrl+B no longer starts the quick benchmark in the lamp editor.

## 2.2.0-dev.52 (2026-11-07)
- Lamp editor: dots, picking and the Shift+J/K targets only within "Lamps drawn up to" (LampReach + 2 m), not 300 m.
- The game's baked light coming back while flying past lamps: the constant-buffer copies (which RoadBaked 450 / BakedLamps 444
  dim through) were on only while lamps were near (g_lampUse); off -> the game's baked ground light in full, and every toggle
  dropped all copies. Now always on while 444 or 450 < 1 (worldedit.inc WeFrame).
- Lamp shadow maps: 64 lamps (was 32, ~160 MB now); a slot taken from the furthest lamp not wanted for 0.2 s (was the one
  unused longest: near lamps' maps lost and redrawn: "forgotten"); faces with no map first; twice the budget for them;
  LampShadowBudget default 400 (was 100); redrawn when the camera is within 0.6 of the distance drawn from (> 40 m).
  The maps' far plane = the widest light radius incl. groups' own (was the Lamps' radius: a group lamp's light beyond it had
  no shadow at all) -> LampScr.y in the shader.

## 2.2.0-dev.80 — static lamp shadows kept between frames; simplified lamps by view; Ctrl+B, picking fixes
- Groups: "static shadows" (474, Preset.stat, 20th field): bit 22 of LampP.w. PS_Lamps writes a 4th target (RGBA32_UINT
  ping-pong at the lamp pass size, LsHistEnsure, <= 64 MB): 4 shadow-slot ids (slot + 1, 8 bits), their map visibility
  (8 bits), the pixel's distance. Next frame (t102 + last camera t103, ReprojectOld; same surface within 2 % + 5 cm) a
  static lamp's soft map visibility (LampMapVis, 18 taps) is taken from it; every pixel redoes it once in
  LampStaticRefresh (475, 4) frames (2 x 2 pattern). The screen ray (cars, detail) stays per frame (LampShadowAtC).
- LampFullCount ranks by upRank = Lum x R^2 / (d^2 + R^2) x priority, R = the light's real reach (to LampCutoff); a lamp
  whose real light sphere is out of view is not sent at all (glow-off groups; glow-on groups keep their old sphere).
- The hard map shadow (non-top-4 / simplified lamps): 4 taps at 1.5 texels (was 2 at 1.2: blotchy and dark).
- Ctrl+B on a tied lamp (Shift+N) now makes it unbreakable (breakable 2, saved as channel + 512; PropLight ignores the
  post); the menu shows the effective state. Knocked-out lamps stay sent (dim) in the lamp editor: they can be picked.
- Not found / not mine: "baked light maps broken again" = BakedLamps=1.000 in the ini (the dev.78 log had it at 0).
  dev.79's slower lamps pass (4.2-5 ms vs 1.3-1.8) came with LampFullCount 52, LampDetailDist 120 in the ini.

## 2.2.0-dev.79 — lamps: tiles by their real reach, group priority, full-quality budget
- The user: window_blue_dot (11 lamps, power 0.04, the Lamps' radius) cost ~7 FPS (62 vs 69 at 5120x1440).
- PS_Tiles: the surfaces' sets (A/B, C/D) by Rs = min(radius, sqrt(maxch(LC) x max(1, P8.w) / LampCutoff - 0.25)):
  beyond it LampShade's LampCutoff drops the light anyway (same picture); the glow's set (E/F) unchanged.
- Groups: priority 0..5 (472, Preset.prio, 19th field in NewLook_lamp_presets.txt; written only when not 2): the score
  x 2 / 2^prio (0: x1e6, never dropped). LampFullCount (473, 24): beyond that many by score a lamp is simplified (bit
  21 of LampP.w): not one of the 4 soft-shadow lamps (the map's hard shadow), the glow 1 point; priority 0 never.
  The timing log line: "(N simplified)".
- Answered: the lighting is not baked anywhere (only the shadow maps' depth faces, disk cache). Next candidate: a
  screen-space history of the static lamps' shadow visibility, refreshed 1/4 per frame, cars always fresh.

## 2.2.0-dev.78 — the wipers removed
- The user: not what was wanted; WiperTick, LensWiper, params 472/473 taken out (files from the dev.76 backups).

## 2.2.0-dev.77 — the old stars back, wipers; DroneCam 1.1.0-dev.6 (jump camera room)
- sky.inc: the dev.76 stars reverted to the old block (the user: too many problems; ours improved later if needed).
- Wipers (472: 0 off, 1 near views = camera within 3.5 m of the player's car, 2 every view; 473 WiperSpeed), rainfall.inc
  WiperTick: two screen arms (pivots below the picture at 0.24/0.62 of the width, lengths 0.80/0.72 screen heights),
  a stroke 1.03 s / speed up to 100 deg and back (cosine eased), pauses 0..3 s by the rain (1.5 s after it while drops
  are left); the blade (outer 70 %) wipes the lens drops it passes. Drawn by PS_Lens (instances with d1.w 1 arm, 2 blade:
  LensWiper). Idea from the Dec 20 2011 PS3 build: VEH_*_MS.BNDL has "<car>_Wipers_Behaviour", a
  Genesys.Gen.TriggerAnimationBehaviour (field Loop) pointing at an AnimationList (31 frames at 30/s, 3 channels) on the
  car's skeleton; the steering wheel the same way (SteeringWheelBehaviour). Retail NFS13 has neither the type nor
  wiper bones in its vehicle bundles, so ours is a screen effect. Bundle notes: bnd2 v5 PS3 big-endian, 72-byte entries
  (id u64, 4 uncompressed sizes, 4 disk sizes, 4 offsets, import offset, type, import count u16), 4 data blocks,
  zlib per resource, debug XML string table names every resource.
- DroneCam 1.1.0-dev.6: JumpVertRoom (2.5 m): the vertical limits (DroneVertUp 1.0 / Down 0.3) held the dev.5 lag and
  dip to centimetres; the room opens with a jump or a hard vertical kick of the car (|carAcc.y| 8..20) and closes over
  ~1 s, the drone eased back in (0.15 s). Logs the landing's jolt/dip and the camera's travel per jump.

## 2.2.0-dev.76 — Thermal vision, stars like a real sky
- New Thermal (471, COLOUR section): 0 off, 1 white hot, 2 black hot, 3 ironbow, 4 rainbow. PS_Sun (P40.x, new CB float4 after P39): a heat value 0..1 out instead of the lit scene (x DbgScale: the game's exposure taken out): the air's temperature (+ by day), the sun's heat in what it lit (dark more), the ground keeping heat, plants cooler, metal/glass mirror the cold sky; cars (RC boxes + the car mask t120, now built with Thermal on too): body warm, engine bay (front, +z assumed), tyres/brakes, exhaust hot, cabin cooler; the sky cold (warmer at the horizon); fades to the air's over ~700 m. PS_Grade (Gr7.y): auto gain round the picture's average, detail lift from the local average, palette, sensor noise; grade runs with Thermal even with the look off. The game's later effects (lamp sprites, headlights) stay bright = hot.
- Inspired by the 2011 PS3 prototype (its VisionModeThermal shaders are in retail NFS13.exe too); our own heat model, nothing taken.
- DroneCam 1.1.0-dev.5 (same install): VertAccelUp/Down 10/20 m/s^2 cap the drone's world vertical acceleration (a take-off leaves it behind, a landing it follows faster), JumpLandShake 0.6 (a landing jolt by its speed, own state, no flash), JumpFov +4 deg in the air, RoadShakeCm 0.5 (bumps from the quick part of the car's vertical acceleration x speed).
- Stars (sky.inc): were hash cells on an atan2/asin grid (crowded at the zenith, all alike). Now: cube-face cells (uniform), ~11 % hold a star, magnitudes 0..6.5 weighted to faint (2.5x a step), colours blue-white..orange, Milky Way band (more stars + faint glow), the sky turning round the pole (38 deg N, north +z) with the sun's hour angle (SK10), twinkle and dimming near the horizon, a star ~1 px at any resolution / FOV (fwidth).

## 2.2.0-dev.75 — lamp shadow atlas in two textures
- View 43 showed every lamp purple (no map); the log: "lamp shadow maps: texture failed (768 layers)". dev.71's R32 atlas of 64 x 6 x 2 = 201 MB is over D3D11's one-resource limit (~128 MB; dev.69's 120 MB and dev.70's 113 MB passed): dev.71-74 had NO lamp shadow maps (only the screen shadows: "Screen shadow detail does nothing", "the old screen shadows came back").
- Now two textures of 384 layers (100 MB each): layer k -> texture k & 1, slice k >> 1; the second at t100 (tLampSM2, bound in LsBindCache); the shader: uvs.z + 1000 = the second; readback copies from the right one.
- Lesson: check the log for "texture failed" after any atlas size change.

## 2.2.0-dev.74 — debug view 43: lamp shadows
- User: LampScreenMode new vs map only: no difference. HLSL paths compared with dev.68: same maths (LampScrMix, LampVis 2 x 6 steps), so the data is suspect. View 43 (shadows group): the strongest lamp's full-size split pass: grey = map vis, green = penumbra (detail ray run; faint = car ray only), red = screen ray hit, blue = face from disk (dim blue: no face / not ready), purple = lamp without a map, dark grey = not worked out. Statics gLsDbg / gLsSt set in LampShadowAt / LampMapVis.

## 2.2.0-dev.73 — LampScreenMode switch
- New LampScreenMode (470, default 1) for lamps with a shadow map: 0 map only (+ car rays), 1 new: map + LampScreenDetail inside its shadow, 2 old: full screen ray x map (LampShadowAt early-out) -> LampMisc2.y; LampMisc.z (detail) sent only in mode 1. User: after dev.72 no noise, but Screen shadow detail still shows nothing: to compare.

## 2.2.0-dev.72 — lamp shadow disk cache ver 2
- dev.71 still showed noisy (stippled) lamp shadows, the map-checked screen detail acting everywhere like the old screen shadows: 1348 of the 1605 cached faces were saved under dev.70 from the 16-bit atlas (coarse depth), and dev.71 kept loading them (a loaded face isn't saved again). LscHead ver 1 -> 2: they are not read; the faces are drawn and saved anew.

## 2.2.0-dev.71 — lamp shadow maps 32-bit again
- dev.70's D16 atlas made the lamp shadows noisy (acne: 16-bit perspective depth too coarse with small near planes) and the poles' shadows bad: back to R32/D32, kLsSlots 64 (201 MB), LsNearQ[16]; the 2-bit slot code kept.
- LampDetailDist default 60 (user: 30 hurt the look, little gained).
- Editor: a knocked-down lamp kept at 3 % (was 8 %: taken for "not quite out").

## 2.2.0-dev.70 — lamps: levels of detail, cut-off, 72 shadow slots, settings cleanup
- New LampDetailDist (468, 30 m): soft map shadows < D, screen/car rays < 2D, sun-pass recompute of the strongest lamp < D (beyond: lamp pass's bb.z), glow occlusion 4/2/1 points (< D, < 3D, beyond), spot glow 16/8/4 steps. Reuses LampMisc.x (was 462).
- New LampCutoff (469, 0.0007): a lamp's irradiance under it is skipped (smooth 1x..2x fade) -> LampMisc2.x (new float4 after LsNearQ). Non-top lamps under 3 % of the strongest skip their map lookup.
- Shadow atlas R32/D32 -> R16/D16, kLsSlots 40 -> 72 (113 MB); slot code 2 bits a face (0 none, 1/2 layer, 3 disk), / 4096; cache readback reads uint16. More slots = far lamps in view get maps: their glow/cone no longer leaks through decks.
- Hidden: 459, 460 (BakedLampMaps, forced to the game's), 462 LampScreenWithMap (0), 32 ManualLampPower (new lamps power 1).

## 2.2.0-dev.69 (2026-11-08)
- Dev.68: car shadows appear (rough). Reported: "not loaded" patches that never recompute (a sign lamp lit only in a small square; a big blocky shadow at a junction), and FPS dropped a lot. Timing at 44-54 FPS: lamps 5.7 ms GPU, air 4.1, our CPU around the game's draws 7.7 ms. The car mask replayed about 400 car draws a frame (717k in 1800 frames).
- Cache fix: dev.67's CopySubresourceRegion from R32_FLOAT into the R32_TYPELESS depth atlas evidently did not take, so the layer kept another lamp's map. Loaded faces now go to their own R16_UNORM array tLampSMC (t99, 240 layers, slot*6+face, distance/far, 31 MB). LsSlot.cached marks them, and LsSlotOf packs those bits << 12 (fraction / 2^18). In HLSL, LampMapVis and LampMapVisGlow pick the layer, and LsDepthAt with nr < 0 reads distance * far. A face being drawn is no longer aborted on load; its finished drawing replaces the cached copy (cached = false).
- Perf: the car mask now takes only parts larger than 1.2 m (by g_mesh bounds). New LampShadowAt computes the map first, then runs a screen ray only where it can matter: inside the map's soft shade (full length, 12 steps), else a short car-only ray (8 m, 6 steps: LampVis nb = 1), and none in the map's full shadow. The glow test went from 5 taps to 3.

## 2.2.0-dev.68 (2026-11-08)
- Dev.67 car shadows never appeared. The log has no "paint mask: a WxH target" line: the paint mask is only built with REFLECTIONS on, and the user has that section off (and CAR LIGHTS, so there are no RC car boxes either). Added our own car mask: water.inc CarMaskAfterDraw replays every VsInfo car draw (player, traffic, parked) with PS_PaintMask into an R32 target (t120 tCarMask), gated by LampCarShadows, the maps and g_lampUse > 0.
- Screen shadows without their artifacts: LampScreenDetail (467, LampMisc.z, which was free since dev.65). For a map lamp the screen ray runs full length and LampVis reports carHit. LampScrMix gives vis = mv * lerp(1, sv, w) with w = max(car, saturate((1 - mv) * k)). So screen detail shows only inside the map's own shade, and car hits always. LampScreenWithMap now applies only when both 467 and 465 are off.
- Cache: works (log: 1480 saved, 765 loaded, 2500 "not usable", 630 files). The user reports occasional missing patches of light that come back when fitting changes. A loaded face now gets g_lscCheck and is redrawn once, quietly (double layer), when the camera is within 40 m, so a stale or partial file can't stay. The first 12 not-usable files are logged with their mismatching fields.

## 2.2.0-dev.67 (2026-11-08)
- Car shadows. The lamp maps have no cars: LsAfterDraw skips e->car draws, which move. Their shadows came from the screen shadows, which the user turned off for map lamps (LampScreenWithMap 0). New LampCarShadows (465, LampMisc.w): for a map lamp, LampScrLen gives -1, which makes LampVis run the full screen ray but count hits only on tPaintMask (t93, the cars' paint from water.inc, built when CarPaintReflections and Reflections are on). t93 is now bound for the lamp pass and PS_Sun. Glass and tyres don't stop the ray.
- Fitting is shared per group: GS_FIT = 32 (GS_ALL 63) and Preset.lFit, saved as the 18th field in NewLook_lamp_presets.txt. The K/L fitting change goes to the group (Ctrl: this lamp only), and MultiApply passes on GS_FIT.
- Shadow maps on disk: new LampShadowCache (466). A face finished within 40 m (drawnDist <= 40; never redrawn for closeness) is copied to a staging ring (6) and written about 3 frames later to NewLook_lampshadows\<hash of pos at 5 cm>_<face>.lsm. The header holds pos, far, near, res, tan and flags (461, cut). The data is linear distance as uint16 (/far), runs packed as 0xFFFF n v. When a slot is taken, its near changes, or the lamp moves, g_lscTry is set; at the cascade start LscTick loads up to 2 lamps a frame: it decodes to z, then UpdateSubresource into an R32_FLOAT texture and CopySubresourceRegion into layer 0 (front 0, valid, done). If the face being drawn gets loaded, its drawing is aborted. Immediate context only. Not verified in game yet; the copy R32_FLOAT -> R32_TYPELESS depth layer still needs checking.

## 2.2.0-dev.66 (2026-11-08)
- Dev.65 confirmed: shadows now hold when turning. New complaint: on double-globe posts, when circling them, first one lamp glows, then the other, then both (flicker). Cause: the glow occlusion (dev.61/62) used LampMapVis at points on the view ray clamped to T. When looking at the globe, T is its shell, so the points sat on the shell itself and were lit or not by a hair. Fix: a new LampMapVisGlow cuts the glow only for a blocker clearly between the lamp and the point (depth < d*0.7 - 0.3, and never within the near plane + 5 cm). It takes 5 point taps and no normal offset. A lamp under the ground is still cut. Not verified in game yet.

## 2.2.0-dev.65 (2026-11-08)
- Per-lamp shadow fitting. The lamp editor has a new property 14, "fitting, m" (section SHADOW, after GLOW). MapLamp.fit: 0 means LampShadowFitting (464). It is saved as " F<m>" at the end of the map line. Templates store it after " ^" (before "~ name"), and multi-select applies it. K below 0.05 returns to the global value. Each shadow-map slot has its own near_ (LsNearFor), and LsMatrix takes it. When a slot's near changes, only that slot's faces are redrawn; the dev.64 global LsInvalidate on a 464 change is gone. LampCB has lsNear[40] (HLSL LsNearQ[10], after LampMisc). LsDepthAt and LampMapVis use LsNearOf(slot). LampMisc.z is still filled but unused.
- "Lighting keeps disappearing and recalculating when I turn away." Cause: lamps whose light sphere is out of view are not sent, so LsAssign doesn't want them. After 200 ms their slots went to new lamps in view (the furthest unwanted first), and turning back redrew all 6 faces. Since dev.59 there are 40 slots, and dev.61's all-cascade casters make faces slower. Fix (hysteresis): an unwanted slot is taken only by a lamp clearly nearer (candidate d^2 >= newcomer d^2 * 1.5 + 25) or after 15 s unwanted (was 3 s). Otherwise the newcomer goes without a map for now. Not verified in game yet.

## 2.2.0-dev.64 (2026-11-07)
- Dev.63 shadows confirmed sharp. New: lamps in glass globes (double lanterns). A source above the globe made a huge shadow under it; inside, no light; in the middle, wrong shadows both ways. Added LampShadowFitting (464, default 0.35 m): the shadow maps' near plane (was kLsNear 0.1 fixed), so nothing that near the lamp casts. With DepthClipEnable the geometry is clipped. C++ g_lsNear sets LsMatrix; on change every map is invalidated. The HLSL kLsNear comes from LampMisc.z.

## 2.2.0-dev.63 (2026-11-07)
- User: dev.62's glow and blocks fixed; shadows "great". New complaint: up close (the soft path within 30 m) they smear and some almost vanish. Cause: penumbra up to 12 texels, with only 8 taps. Added LampShadowBlur (463, LampMisc.y, default 4) as the widest penumbra (it also caps the blocker search); taps raised to 12.

## 2.2.0-dev.62 (2026-11-07)
- Glow occlusion: dev.61's share of 4 points drew shadow streaks in the glow that slid and turned with the camera. Now the glow goes out only when none of the 4 points is seen (max, x2, saturated), so the underground case is still cut.
- LampScreenWithMap (462, default 0, LampMisc.x in LampCB, which got a misc[4] field): the screen shadow ray of a lamp that has a shadow map. Was 2.5 m in dev.60/61, which made false dark blocks next to thin posts (on the pavement at the pole's foot, on the awning by its top). With 0, those lamps cast only their map's shadow.

## 2.2.0-dev.61 (2026-11-07)
- dev.60 near lights: the log has the layout lines (gObjectCB b1: deferred_lightColours@0[4], Directions@64, Positions@128). But it has no "GameNearLights 2" stats line, so NlSwap was never reached: the kind-1 PSs never draw while we watch. The user saw no effect from GameNearLights or BakedLampMaps in any mode, and the flashes came back, so the flashes are something else again. Reverted on request: GameNearLights max is back to 1. The flashes stay open; the user will think about it.
- Glow occlusion: the share of 4 equi-angular points (within the glow radius, clamped to the surface) the lamp's map sees, instead of 1 point. The old single point gave hard dark blobs under bridges and sharp sign shadows in the air.
- LampShadowSmall (461, default 1): lamp shadow maps take casters from every sun cascade, not only the widest. Reason: the game leaves posts and poles out of the widest one, and the user's post shadow was missing on the wall.
- Re-making a template (Shift+H) now updates its lamps already placed on standing posts (PS_LIT): cone, shape, glow, channel and aim, matched to the nearest template lamp. Checked: templates do save cone, width and height (the quad_factory_lamp line has 59.1 / 1.77 / 1.0).

## 2.2.0-dev.60 (2026-11-07)
- GameNearLights gets a third value: 2 = off only at our map lamps, so traffic lights and similar keep their light. NlReflect reads the near-light PSs' constants (deferred_lightPositions or deferred_lightPosition, and a deferred_light*Colour var) and logs the first 6 layouts. NlSwap copies the constants and zeroes the colour of each light within 4 m of a map lamp, trying the position both as world and as camera-relative. With no colour var, the draw is skipped only if all its lights match. The counts are logged every 900 frames. Not verified: the light-space guess, and whether the colour var exists.
- Glow in the air: each lamp's glow is multiplied by its shadow-map visibility at the ray point nearest to it, so an underground lamp no longer glows through the ground.
- Screen shadows: the margin at the lamp is 0.6 m + 6 % of the distance (was 0.6). A lamp with a shadow map gets only a 2.5 m contact ray, since its map casts the far shadows. This addresses shadows in the air and a lamp shadowing its own light.

## 2.2.0-dev.59 (2026-11-07)
- Flashes: solved by the user with GameNearLights 0 while keeping BakedLamps 1. BakedLampMaps (dev.58) showed no visible difference.
- Lamp picking ignores the surface in the cross: lamps can be picked through walls and objects, up to LampReach + 2.
- Underground lamps lit buildings above through the ground. The lamp shadow maps had no "up" face, and LsFace returned lit for v.y > 0. Added face 5 (up: f +y, r +x, u -z). Slots 48 -> 40 (40 x 6 x 2 x 256^2 x 4 B = 120 MB, under the 128 MB limit). The face mask is now 6 bits plus front << 6, packed / 4096 (was 5, << 5, / 1024), and the HLSL uses slot * 6.

## 2.2.0-dev.58 (2026-11-07)
- BakedLamps must stay at 1: bridges, billboards and buildings need their baked light, and below 0.5 the world is more than 2x darker. New setting BakedLampMaps (460, "Game's lamp light maps"): 0 none, 1 as the game, 2 not on the ground. In mode 2 the LightmapLights texture is bound black only at "ground" draws, meaning the current VS is a road VS (g_vg) or the PS reads lightMapIntensity (g_ai !ai). The black binding moved into LmBlackBind and is now independent of the constant-buffer swap. Log: "lamp light maps: black on the ground at N draws".
- Not yet confirmed: that the flashing pools come from these ground draws (pavements might use other shaders).

## 2.2.0-dev.57 (2026-11-07)
- Flashes found (confirmed by the user): the game's baked lamps. With BakedLamps < 0.5 they go at once. Below 0.5 the LightmapLights texture is bound black and the kind-1 lights are skipped. Above 0.5 only the channel colours / AdditiveIntensities scale, and the lamp lightmap the game streams in near the camera stays. That is by design, not a bug; the help text now says so. The user should use BakedLamps 0.
- The cyan line from the selected lamp to the last picked object stayed on untied lamps. The last picked object is now shown only while connecting (Shift+N) or with no lamp selected.
- dev.56 (ground lightmap x RoadBaked) reverted: a wrong guess, and it could darken the terrain.

## 2.2.0-dev.56 (2026-11-07)
- The dev.55 "light back:" log showed no new light shader when flying past lamps (only the game's lamps, which are skipped, and HDR / VFX). There are no deferred contexts (exec-lists 0).
- Hypothesis: near the camera the game streams in the roads' and the terrain's own lamp lightmaps (PS lightMapIntensity, AiNote !ai). These were scaled only by BakedLamps (1 for the user). AiBefore now also scales the !ai shaders by RoadBaked (450). Not confirmed yet.

## 2.2.0-dev.55 (2026-11-07)
- Baked light flashes persist with GameNearLights 0. Added a diagnostic: "light back:" log lines (at most 600). Each line is a pixel shader drawn additively, or a known light shader, that is drawn again after 2 s unseen. It logs the name, kinds and camera position.
- Double lamps blinked: the game's single light matched one head of a post, then the other. GlNote now marks every lamp tied to the same post as seen.
- Shift+H on a lamp already from a template reuses that template's mesh, so no re-tie is needed. The old message said Shift+O (the key is now Shift+N) and was too long.
- Template list: I/O move too.

## 2.2.0-dev.54 (2026-11-07)
- Baked light flashes: the dev.53 log showed the road's light has a copy at every draw (0 misses), so the flashes are not RoadBaked. Likely cause: the game's point lights it turns on near the camera (deferred_lightPositions batches of 4, LightKindOf 1, and the objects' deferred_lightPosition PSs). They were skipped only with BakedLamps < 0.5. New setting GameNearLights (459, "Game's near lamp lights", STREET LAMPS after GameWallLamps): 0 skips them. Not yet confirmed in game.
- Post templates get names: typed right after Shift+H (Esc keeps template_N); saved as "  ~ name" at the end of the template line.
- Map lamps remember their template (MapLamp.tpl, saved as " T<n>" at the line's end). AutoPlace sets it. TplMake sets it on its post's lamps. AutoHasLamps adopts older lamps tied exactly to a post of that kind.
- Template list: Ctrl+H in the lamp editor. Up/Down; Enter selects all its lamps; Ctrl+R renames; Ctrl+D twice deletes the template and keeps its lamps; Ctrl+X twice deletes it and its lamps. Undo is cleared, as with a group deletion. The lamp panel shows "from template: name".

## 2.2.0-dev.53 (2026-11-07)
- Lamp shadow maps were off entirely in dev.52: 64 slots = 160 MB texture > the 128 MB a resource is always allowed
  ("lamp shadow maps: texture failed"). Now 48 slots (120 MB).
- False knock-out of a far tied lamp: the game draws small lamps only near; now a lamp goes out only nearer than 0.8 x the
  furthest the game was seen drawing its lamp there (MapLamp.glFar). In the lamp editor a knocked-out lamp stays (dim) and
  can be picked.
- Road's baked light flashes: constant-buffer table 8192 (was 2048, could fill while driving); a buffer never filled while
  watched is read back once (staging copy, 2 frames, never waiting); the log counts why a road draw had no copy
  ("road's baked light: draws with no copy ...").
- Templates (Shift+H): every lamp's aim kept in the post's own axes (+ cone, shape, glow, channel, breakable); a new post
  gets them turned with it. File: old lines still load ("|" then the new fields).
- New LampShadowDist (458, "Screen shadows up to, m", default 60 = before, 20..400): LampShadows' reach (was 60 fixed) ->
  LampScr.w.

## 2.2.0-dev.81-ab78 (2026-11-09): A/B test build
- The user: FPS lower right after dev.79/80 at the same spot, even with 4 lamps. Log (dev.80): GPU 24.4 ms, mod 11.4; the game's draws 9168 a frame, main view 3239 draws; lamps 52 used, 28 simplified; view 24 (lamp editor) most of the session.
- No cause found by reading the diff (dev.79/80 changes are lamp-shader only, plus the selection scores x0.5 at priority 2, hard map shadow 2 -> 4 taps). Built dev.78's code as dev.81-ab78 (_NFSLight/ab78) and installed it for a same-spot comparison; dev.80's asi/hlsl and all scripts/NewLook* files backed up in _NFSLight/ab78/backup_dev80 (dev.78 code drops lamp priorities/static and saves breakable 'never' as breakable).
- Result: the A/B build (dev.78 code) gives the same ~50 FPS at the spot: not the code. The bench (A/B build, most sections off): night game alone 8.1 ms, with NewLook 16.7 ms; STREET LAMPS 6.4 ms (74 %). At the spot the game's own share is ~12.6 ms (a heavier place). NFS13 logs one access violation in NewLook.asi just after the world loads (both builds, caught by the FPS Unlock crash guard): to look at.

## 2.2.0-dev.82 (2026-11-09)
- dev.80's code back, plus GameNearLights (459) back in the street lamps' menu (after GameWallLamps), no longer forced to its default (dev.70 did that, undoing the user's dev.59 fix for the baked-light flashes: GameNearLights 0, or 2 = off only at our lamps). Max 2.
- Same-spot A/B with benches (2026-11-09): dev.78 code: in game 66 / 62 FPS (window_blue_dot off / on), bench night 15.4 ms (lamps 6.2); dev.82: 61.7 / 60, bench night 17.2 ms (lamps 9.3; the as-set windows 16.7 / 18.4 / 16.5). The regression is real but ~1 ms, in our lamp pass (mod passes 7.5 -> 8.6 ms at night); the game's part the same.

## 2.2.0-dev.83 (2026-11-09)
- The hard map shadow (every lamp past the 4 soft ones: LampShade's other lamps) back to 2 taps (dev.80 made it 4 everywhere); 4 only for a lamp giving over a quarter of the strongest's light at the pixel (gHard4).
- PS_Lamps split: the plain one (3 targets) has none of the static history's work; PS_LampsH (4 targets) bound only when a static group is in view and LampStaticRefresh > 1. Shader list 66.
- dev.83 checked by the user: FPS back to normal.

## 2.2.0-dev.84 (2026-11-09)
- The user: simplified lamps' light goes through everything. Cause: a simplified lamp (past LampFullCount) never joins the per-pixel 4 soft ones, so it only gets the map's hard shadow; with no map slot (64 slots, LsAssign keeps slots with nearer lamps) or faces not drawn yet it had no shadow at all (before dev.79 the screen ray covered it). Now a simplified lamp with no map can still be one of the 4 (its screen ray).

## 2.2.0-dev.85 (2026-11-09)
- Dark blots in the lamps' halos (user screenshot): taken to be our leaves / flakes (season.inc, PS_Leaf): drawn after the air, they hid the glow in front of them and had no lamp light. Now: their lamp light from t35 (the surface behind's / 0.25, a road's albedo, capped) and the glow in front (t41 x their share of the way). t35 bound in SeasonAirDraw (saved / put back). Not confirmed that the blots are the leaves.

## 2.2.0-dev.86 (2026-11-09): lamp shadows by hardware comparison
- LsCmpAt: SampleCmpLevelZero, s9 (LsBindCache makes g_lsCmp: bilinear, LESS_EQUAL; the callers save / put back s9..s13 now). A live face: z >= a - nr a / dr; a disk face: dr / far. One fetch = 2 x 2 texels filtered.
- Soft filter 12 point reads -> 6 fetches (2 when the penumbra is under 2 texels); hard 2 / 4 point -> 1 / 2 fetches; the glow's test 3 point -> 2 fetches. Blocker search unchanged (6).
- SM 4.0 has no SampleCmp on texture arrays: with feature level >= 10.1 (logged at the device hook) every ps_4_0 entry compiles as ps_4_1 with LS_CMP; else LsCmpAt falls back to 2 point tests.
- dev.86 result: the device is feature level 10.0 (a000): LS_CMP never on, the fallback 2 point tests (no gain). SampleCmp on a texture array needs ps_4_1; at 10.0 the maps would have to become one 2D atlas (Texture2D: SampleCmp works in ps_4_0). Not done yet. The "unknown prologue, not hooked" lines are normal (the vtable is patched instead). The blots were not the leaves (the user turned them off).
- Static shadows: no FPS change (log: up to 25 static, history 2560x720 made). With LampFullCount 4 (62 of 66 simplified) the lamp pass is still ~6.2 ms: the soft shadows are not its main cost.

## 2.2.0-dev.87 (2026-11-09)
- Lamp editor: priority and static shadows per lamp (MapLamp prio / stat, -1 = the group's; saved " P<n>" " S<n>"). K/L on a lamp using the group's value changes the group's (all its lamps); Ctrl+K/L its own (cycling back to the group's). The selection takes the lamp's own first.
- Reflections: the lamps' glow (t41) added to the reflected colour (a puddle in a halo was black); t41 now bound for the SSR apply also when not merged with the air.
- PerfTest 7-10 (pass profile, Ctrl+Shift+B, night): the 4 strongest hard, no screen ray, no hard map shadow, no lamp specular: to find what the lamp pass spends its 6 ms on.
- dev.87: the blots stay with our reflections off (the user, Shift+U capture): 02_with_mod min -0.47: negative colour.

## 2.2.0-dev.88 (2026-11-09)
- The black blots in the lamps' halos (puddles, sign edges): LampShade's strongest lamp (gBestK) is taken out of the half-size sum and drawn at full size by the sun pass (split, P15.w) with gBestVis; gBestVis was set only for the 4 soft ones. Since dev.79 a simplified lamp (never one of the 4) can be the strongest: its light in the sum carried the hard map shadow, but its whole light (vis 1) came off: below zero where it is shadowed (or its puddle highlight). Now gBestVis = 1 when a new strongest is found, and the hard path sets it when the lamp it shadows is the strongest.
- Quick bench (dev.87, night): game 7.4, with NewLook 16.0, street lamps 4.8 ms (with them off the game's own lamps are drawn again: frame 11.8 with our passes 1.3).
- Pass profile (dev.88, night, 2026-11-09): lamps 4.85 ms (29.5% of the frame). Off saves: lamps all 5.6 (ours); shadow maps 1.7; glow in the air 1.1 (0.43 in the lamp pass, 0.64 in the air); the 4 strongest hard 0.19; hard map shadow (the rest) 0.30; screen ray ~0; specular ~0; full res instead of half costs +11.9 ms. So: the per-pixel lamp loop itself is most of it, and it scales with the pixels: fewer pixels is the lever (LampFarDist); the atlas for hardware PCF (~0.5 ms at best) and the screen ray (0) not worth it now.

## 2.2.0-dev.89 (2026-11-09)
- Pass profile: items of a switched-off section skipped (PpSec: the setting's section, the PerfTest / SkyTest items by their names).
- LampFarDist (476, default 40 m, in STREET LAMPS): beyond it the lamp light comes from a quarter pass (PS_Lamps at half the lamp size into g_lampLQ, P15.w -1: only pixels beyond 0.85 x the distance), fetched depth-aware (t104) by the main pass; far pixels no split (lo.b 0). Only with LampResolution half.
- Pass profile (dev.88, night, 2026-11-09): lamps 4.85 ms (29.5% of the frame). Off saves: lamps all 5.6 (ours); shadow maps 1.7; glow in the air 1.1 (0.43 in the lamp pass, 0.64 in the air); the 4 strongest hard 0.19; hard map shadow (the rest) 0.30; screen ray ~0; specular ~0; full res instead of half costs +11.9 ms. So: the per-pixel lamp loop itself is most of it, and it scales with the pixels: fewer pixels is the lever (LampFarDist); the atlas for hardware PCF (~0.5 ms at best) and the screen ray (0) not worth it now.

## 2.2.0-dev.89 (2026-11-09)
- Pass profile: items of a switched-off section skipped (PpSec: the setting's section, the PerfTest / SkyTest items by their names).
- LampFarDist (476, default 40 m, in STREET LAMPS): beyond it the lamp light comes from a quarter pass (PS_Lamps at half the lamp size into g_lampLQ, P15.w -1: only pixels beyond 0.85 x the distance), fetched depth-aware (t104) by the main pass; far pixels no split (lo.b 0). Only with LampResolution half.
- dev.89 LampFarDist: the user: no gain at any setting, the picture worse. Taken out.

## 2.2.0-dev.90 (2026-11-09)
- dev.88's code + dev.89's pass-profile fix (off sections skipped). LampFarDist removed.
- Noted (the user, not to fix now): the excavator casts almost no lamp shadow: the lamp maps take only the game's sun-cascade casters (lampshadow.inc), and it is not one of them; the screen ray (used while a face is not ready, e.g. moving the lamp) sees it in the depth buffer. A fix would add G-buffer draws near a lamp as casters (as sunshadow.inc does for our sun maps).

## 2.2.0-dev.91 (2026-11-09) — the wet car, step 1
- carrain.inc: the trail map R8 -> R8G8: y = a run's old track, kept CarRainTrack s (478, 40): wiped of the mist, drawn
  as a chain of small beads (3.5 mm cells); later drops are held less on it (TrW). D10.x = CarRainStick (479): pinning
  spots in Pin (VN^6 spikes): a running drop slows, stops, fills, breaks loose; it leaves more water on a fresh path
  (shrinks, gets caught). cb 160 -> 176 bytes.
- g_crFilm (P40.y): the car's wet film, ~25 s to soak in the rain, ~4 min to dry (CarRainDry x); 0 when the drops clear.
- PS_Sun: the mist (CarMist 476, P40.z): fine beads 1.6 mm and 0.7 mm cells (density x film, less where blown off at
  speed: P28.yzw now used, none on old / fresh tracks), only when the pixel is under ~2 mm / ~0.9 mm; its average far
  away; a damp film (paint 6% darker, a grazing sky sheen).
- PS_CarGlass: fog (CarGlassFog 477, P40.w): milky glass x film (~16% at full), clear on tracks and under drops; drawn
  even where no drop is (it discarded there before).
- Not yet: mist beads on the glass, drops' own zigzag on glass, drops on other cars. Not seen in game yet.

## 2.2.0-dev.92 (2026-11-09) — the wet car, step 2 (the user's dev.91 shots)
- The user: drops unseen at night / under lamps; hidden under the paint's reflection and the custom finish (they were
  under them: PS_SSRApply adds the coat's reflection and the finish after PS_Sun shaded the drops); the glass wiped fully
  by every run; CarMist did nothing visible; the wind blew the drops flat across the glass; drops only on the rain's
  side; the tracks looked unnatural.
- SsrApplyAt: on the player's paint, CarDropAt (new shared helper: the atlas' drop, else CarBeadAt's beads) -> the coat's
  reflection and the finish's add x (1 - cov), k toward 1, + the drop's mirror of what the reflection found there (r x
  0.15 + 1.4 Fresnel at its tilted normal): lamps / signs glint in the drops at night. CarRainBind now also before the
  apply draw.
- PS_CarGlass: t80 (g_hrt[6], the last frame's scene, mips; g_snapUsed kept) bound in CarGlassDo: drops mirror the scene
  along rv (RfClip; else the blurred light round them); the fog x film x 2.5 (faster), 22%, a run clears 70%, an old
  track 25%; the light round it in the fog.
- carrain.inc: the weather's wind x 0.35 on the body; + 0.1 x |rain| landing on the faces away from it (n.y > -0.5);
  the old track narrower.
- CarBeadAt: old-track beads sparse (3 mm cells, 30%); mist cells 2.4 / 1.1 mm, seen to 4 / 2 mm pixels; far average
  0.35 x mist; the film darkens 10%, an old track 4% more.

## 2.2.0-dev.93 (2026-11-09) — the wet car, step 3 (the user: drops unseen at night and at the usual camera distance; the
fine beads in rows like a repeated texture)
- PS_Sun: the drops lit by the lamps: lampIn = lamps / max(Lum(albedo), 0.15) (<= 8); a GGX pin-point (a2 0.0025)
  towards the pixel's strongest lamp (LampP(bk), kept as dropLampP; else from above), + 0.3 x lampIn in the lens, +
  its glint spread over a sub-pixel drop.
- DropSpread: a sub-pixel drop's share of the pixel 1 / Rs^1.2 (was 1 / Rs^2, its true area: unseen from the chase
  camera). In PS_Sun, CarDropAt and PS_CarGlass.
- BeadWarp: each bead layer turned its own way (golden angle x salt) and its lattice bent by two slow waves; mist
  densities 0.6 / 0.75 (were 0.7 / 0.85).

## 2.2.0-dev.94 (2026-11-09) — the wet car, step 4 (the user: unseen from the chase camera; at night no shadows, clear)
- PS_Sun: what the drops darken (K / K before them) now darkens the sun's and the lamps' light on the paint too (K
  is the sky / game light alone: lamp-lit, the drops looked clear). The strongest lamp's shadow and focused spot per
  resolved drop, as the sun's (lampsSurf: the lamps without their glow in the air).
- Sub-pixel drops: darker through them (0.6, was 0.75), more sky in them (0.12 / 0.06).
- Installed by the waiter (the game was running).

## 2.2.0-dev.95 (2026-11-09)
- The user: CarDropsVisible changes how strong, not how far the drops are drawn; a white car grey under an overcast day.
- carrain.inc: g_crDens (R16F, the merging grid's 16 mm cells): each drop's share of its cell added up (ps_dens, points,
  additive) after the sim; t104 (CarRainBind). PS_Sun / CarDropAt: a pixel over 3 .. 10 mm takes that share (x
  CarDropsVisible) as its drops' cover (s 0: the average shading) where it beats the nearest atlas drop's.
- CarOvercast (480, default 1, P41.x; menu: by the sky's overcast light): the deck's sky-light ratio (fA) not on cars
  (max(carK, OnCar(world)), also without CarCare): their sky light is our probe's, dark under a deck already, the
  ratio darkened them twice. New cbuffer slot P41.
- Installed by the waiter (the game was running).

## 2.2.0-dev.96 (2026-11-09) — fix
- dev.95 put P41 BEFORE P40 in the HLSL cbuffer but after it in LightCB: the shader read CarOvercast (1) as P40.x =
  Thermal: the whole world in the thermal palette (the user). P41 moved after P40. Lesson: a new cbuffer slot goes at
  the end in both, same order.

## 2.2.0-dev.97 (2026-11-09)
- The user (shot): with CarOvercast the 918's sills (lowest ~0.3 m) another colour again (the 1.98c band), and an Audi
  parked beside it lit by halves. dev.95 tested "a car" by OnCar's box: from 0.3 m up (the sills out) and 2.9 x 8.7 m
  (a car beside it half in).
- Now by the cars' paint mask (t93, water.inc), this pixel's own surface (its depth within 1% + 3 cm), bound in both
  sun-pass paths; P41.y = the mask there. Without it: max(carK, OnCar, OnCarLow).
- Installed by the waiter (the game was running).

## 2.2.0-dev.98 (2026-11-09): rain on the car stays while driving; no wait for the shaders at the start
- Slow start (minutes): after every new NewLook.hlsl all 66 shaders compile again (~110 s, log: "shader cache: ready in the
  background in 109766 ms"), and EnsureResources waited for that on the render thread. Now it returns false while the
  prewarm thread runs: the game loads and plays without our effects, they switch on when the cache is ready. With an
  unchanged hlsl (the cache hit) nothing changes.
- Drops at speed: the air drag 6e-5 -> 2.5e-5 (the boundary layer next to the paint): a 2 mm drop runs at ~70 km/h, 1 mm at
  ~100, the fine ones stay (all were blown off from ~45 km/h). Blown fine beads: 0.04 -> 0.012 per m/s, at most 0.35
  (was 0.95), the refill by the rain x (1 + 0.1 x speed).

## 2.2.0-dev.99 (2026-11-09): the shader wait back
- dev.98 crashed (MW2012FpsUnlock.asi+702a, then a call to 0 in NFS13, at a swap-chain resize): the game loaded while the 8
  compiler threads ran; free address space fell to ~200 MB (1100-1500 normally). EnsureResources waits for the prewarm again.
  Lesson: nothing big in parallel with the game's own loading in this 32-bit process. The minutes' load is only after a new
  NewLook.hlsl (a cache miss); the dev.98 drop changes stay.

## 2.2.0-dev.100 (2026-11-09): the shader compile within the address space
- dev.99 crashed too (the same place, later): free address space 998 -> 160 MB in the menu while the prewarm ran. Measured
  offline: one PS_Sun (ps_4_1, O3) takes ~250 MB and ~50-60 s now; up to 8 at once. Now 4 threads at most, and a PS_Sun
  starts only with over 700 MB of address space free (or none running). The cache hits cost nothing.

## 2.2.0-dev.101 (2026-11-09): a status line while the shaders compile; more drops at speed
- dev.100 did not crash (32 compiled in 169 s, the least free address space 777 MB) but the game hung meanwhile: the render
  thread waited. Now EnsureResources returns false while the prewarm runs (the dev.100 memory gate keeps it safe) and
  CompileStatusDraw puts "NewLook: compiling shaders n / 66 (s)" with a progress bar top left: GDI into a texture of the
  back buffer's format (BGRA / RGBA / R10G10B10A2), CopySubresourceRegion onto the back buffer (no shader of ours yet).
- CarRainSpeedHits (481, 1.0, 0-3): the spawn tries x (1 + 0.06 x speed m/s x it), about x2.8 at 110 km/h; the merging
  grid's room for drops (D8.y) x the same, at most 2.5. The front faces get most by the flux already.

## 2.2.0-dev.102 (2026-11-09): CarDropsFar
- The user (dev.101): more drops at speed now, but unseen from the chase camera. CarDropsFar (482, 2.0, 1-4): DropGrow(pxs)
  = 1 + (it - 1) x smoothstep(1.2 mm, 6 mm, pxs) scales a drop's radius in PS_Sun, CarDropAt and PS_CarGlass (the atlas
  look-up's 2x2 texels of 4 mm bound how far a grown drop reaches), and the far density x its square. P41.z.

## 2.2.0-dev.103 (2026-11-09): the compile order
- dev.102's status line stood at "0 / 66 (41 s)": the 4 threads all started on PS_Sun (the list's first 4 entries,
  ~1 min each, longer with the game running), so nothing had finished yet (the user: "not compiling at all"). The jobs now
  go one PS_Sun, then 4 light ones, in turn, so the count moves from the start; the line says the big ones take ~1 min.

## 2.2.0-dev.104 (2026-11-09): CarDropsFarMax
- The user (dev.103 shots): far drops grown "into giants". CarDropsFarMax (483, 2.0 mm, 0.5-6): DropFarR(r, pxs) = r x
  min(DropGrow, max(1, cap / r)): grown at most to that radius, a bigger drop kept as it is. P41.w (m).
- TODO: the out-of-process 64-bit compile helper noted under Later (not now), with the compile-time measurements.

## 2.2.0-dev.105 (2026-11-09): CarDropsFarMax in pixels
- The user (dev.104): with the 2 mm cap the far drops were gone again (a pixel is 3-5 mm of paint at the chase camera).
  The cap is now a radius in the screen's pixels (1.0, 0.2-4): cap = it x pxs, so a far drop keeps a size on the screen
  and is never grown beyond it (nor beyond CarDropsFar's factor).

## 2.2.0-dev.106 (2026-11-09): GameReflDeck
- The user: with REFLECTIONS on the whole picture and the car much darker (overcast, rain). The section's GameReflOurSky
  (skyrefl.inc SrTint: gGlobalCB's SkyReflectionAverageColour/Light, ~2 million draws per 900 frames, the cars' too) set
  their brightness x (1 - 0.55 x deck): x0.50 in the log. Now GameReflDeck (484, 0.8, 0.2-1): k = 1 - (1 - it) x deck.
  (A first try added 484 to the section's kill list by mistake: C2078; it is in the menu rows, after 239.)
- Also darker with the section on: wet ground k = 1 - 0.35 wet - 0.1 puddle in SsrApplyAt (not on car paint): not changed.

## 2.2.0-dev.107 (2026-11-09): CarSkyProbe
- The user: Reflections 0.0 -> 0.05 darkens the car at once (so not the reflections' amount). With Reflections > 0 the
  sky probe is drawn (sky.inc SkyProbePass), and with it CrBefore swaps the cars' static cube (the game's clear day) for
  the raw probe (not matched to the seen sky as PanoSky does), and SrTint gets our sky's colour. CarSkyProbe (485, 1,
  0/1): 0 leaves the game's cube (the city cube still kept for CarCubeMiss). To compare in the game; then a brightness
  match of the probe for the cars if 1 is the darker one.

## 2.2.0-dev.108 (2026-11-09): ReflSkyLift
- The user: "Reflections: our sky where the screen has none" (SsrSky, 166) is what darkens the car: the sky probe is the
  sky's draw without the haze / the deck's glow seen on the screen, darker than the seen sky; the cars' paint gets it raw
  (CrBefore) and PanoSky's match never brightened it (ratio clamped to 1). ReflSkyLift (486, 1, 0-1): the probe x a gain
  in its draw (sky.inc SK13.w = g_probeGain): the seen sky's luminance (the panorama's 8x2 mip read back, now each second,
  x the sky's level when kept divided by it) over the probe's own (5 faces' last mip but the lower, over the gain it had),
  1 .. 4, smoothed. Logged with the panorama line (every ~10 s).

## 2.2.0-dev.109 (2026-11-09): the new parameters' indices fixed
- Since dev.102 each new parameter was inserted BEFORE the last one in g_p[] (the table is positional), so the indices
  the code, the menu rows and kNewParams used were shifted: in dev.108 481 was CarDropsFar, 482 ReflSkyLift, 483
  CarSkyProbe, 485 CarDropsFarMax, 486 CarRainSpeedHits (the user could not find CarSkyProbe; the REFLECTIONS rows showed
  "far drops at most" and "more drops hit at speed"; the sliders drove other things). Reordered to 480 CarOvercast,
  481 CarRainSpeedHits, 482 CarDropsFar, 483 CarDropsFarMax, 484 GameReflDeck, 485 CarSkyProbe, 486 ReflSkyLift.
  Lesson: a new parameter goes after the LAST entry of the table, and its index is checked by listing the table.
- CarOvercast up to 2 (over 1: brighter than the clear sky's light; the user wanted the car lighter).
- The user's dev.108 findings: SsrSky (166) and ReflSkySource "seen sky only" make the car normal, the latter at the
  cost of the edges' sky; ReflSkyLift (now really at 486) is meant to fix that with the probe kept.

## 2.2.0-dev.212 (2026-11-22): matte foliage (foliage.inc)
- User: the modern lighting (GGX/PBR) makes trees and leaves, esp. flat 2D sprites, glossy.
- After each foliage draw in the main G-buffer (WindIsLeaves || SeasonTexLeaves || hash in scripts/NewLook_foliage.txt):
  replay (own VS/GS, depth EQUAL) with a PS writing target0 = normal buffer alpha -> lerp(own, 1 - 0.12*545, 544),
  target1 = spec buffer rgb x (1 - 544) (blend factor = amount, write masks A / RGB). The buffers' slots found by
  matching g_air.normal / g_air.spec resources against the bound RTVs. Hooked in AfterDraw HKT(18).
- Diag: cut-out PSs in the main view not counted as foliage are logged once each ("foliage diag: ...", texture hash) to
  find the tree sprites' shader / textures. Log every 20 s: draws made matte / skipped.
- Params 544 FoliageMatte (1), 545 FoliageSheen (1), in MATERIALS after the model's settings.

## 2.2.0-dev.211 (2026-11-22): spray lit by the scene only
- User: drops bright beige in one place, right in another (storm, sun 19 deg up). Log: our sun's light stays 1.00 under a
  storm's clouds (clouds 1.00), so the sunlit-by-shadow-map spots got full sun on the drops.
- PS_Smoke spray: no own sun term; mist 0.9 bgL(mip3) + 0.25 bg(mip5) + 0.05 sky; drops (bgL + 0.3 bg) x (1 + 0.35 fwdS) + 0.07 sky.
- Open: our sun's light not dimmed by full cloud cover (check the leaves / tyre smoke too).

## 2.2.0-dev.210 (2026-11-22): no tyre smoke on wet roads (it was the angular white sheets)
- Log showed ~100-300 non-spray puffs beside ~190 spray ones: the "angular, bright mist" in the rain was TYRE SMOKE
  (wheel slip in the wet; user's SmokeLife 10 s, SmokeSize 0.4), drawn with the smoke's noise threshold and lighting.
- With spray on and the road wet: smoke emission x (1 - wet); the slip emits spray mist instead (25/s x e x wet x 533 x 541).
- Drop texture: clusters thin out to the edge (gaussian radius, fewer drops) - no disc rims; drop s0 0.18..0.30, grow 0.25.

## 2.2.0-dev.209 (2026-11-22): spray lit by the scene; softer mist texture; drops/mist settings
- User: drops hardly visible; mist in game angular and white unlike the renders; glows in overcast weather.
- PS_Smoke spray light: mostly the scene behind (tRainBg mip 3 x0.85-1.0, + mip 5 x0.2), sky 0.12-0.18, our sun 0.1 / drop
  glints only (was 0.5*(sky+sun) + 0.45 bg: glowed under a grey sky).
- Mist texture: softer threshold, faded to 0 inside the cell's circle (turned sprites cut the corners: angular edges).
- Drops alpha x2 (0.12..0.24).
- New params 538 SprayDrops, 539 SprayDropSize, 540 SprayDropVis, 541 SprayMist, 542 SprayMistSize, 543 SprayMistVis
  (WET ROADS list, kParamVer 209, lang_p2).

## 2.2.0-dev.208 (2026-11-22): spray drops: loose, round, half size; player speed from positions
- User: the streak fan keeps its heading in a turn; wants just loose drops; drops 40-50 % too big; after a crash spray flew on.
- Texture G regenerated: loose drops only (make_spray.py; v204 kept as make_spray_v204.py). VS: no streak quad, drops
  rotated like the mist; velocity no longer packed in o[5].
- Drop s0 0.22..0.38 -> 0.11..0.19, grow 0.35 -> 0.18.
- Player car velocity = smoothed (0.1 s) position delta of DroneCam's frame, reset on >80 m/s jumps (physics velocity
  kept going in crashes).

## 2.2.0-dev.207 (2026-11-22): spray: less, traffic drops only, none over lawns, sits on the wheels in turns
- Player rates: mist 22/6 -> 12/3, drops 32/8 -> 18/4. Traffic: mist off (looked like smoke), drops 22/6.
- Inherited car speed: drops 0.72.. -> 0.5..0.65, mist 0.5.. -> 0.3..0.5 (in a turn the spray kept the old heading, off
  the wheels). SprayBack: each particle born at a random moment within the frame (placed back along its relative path).
- VS_Smoke LawnAt(xz): grass map (t86/t87, bound for the VS in SmokeDraw, saved/restored) -> spray alpha 0 over lawns.

## 2.2.0-dev.206 (2026-11-22): lamp editor: no hiding lamps behind walls
- LampHiddenYield (505, dev.179) off while g_viewR == 24: map lamps, far lamps and car lights are not dropped as hidden
  behind the scene in the lamp editor (user: they vanished behind walls while editing). Gameplay keeps the optimisation.

## 2.2.0-dev.205 (2026-11-22): spray tuning after screenshots
- User: much better; player's spray = walls of white (too much), traffic's mist = smoke puffs on the road, the streak fan
  should fly apart, not trail after the car.
- Drops' streak oriented by velocity minus g_camVel (as seen): behind a moving car they fly back/out. Length cap 0.8 m.
- Drops: a0 halved, player rate 70/25 -> 32/8, traffic 35/12 -> 28/8; light bg 0.6 -> 0.35.
- Mist: a0 ~0.4x, bigger (s0 0.2..0.32, grow 0.55..0.85) and more often (player rear 22, traffic 24/8): a veil, not clumps.

## 2.2.0-dev.204 (2026-11-22): spray = textured mist + flying drops; no wind
- User: dev.203 looked like small tyre smoke; asked for a real spray texture; spray blown half across the map by the wind.
- Own texture, generated: _NFSLight/assets/make_spray.py -> spray.dds (512x512 RGBA8 + mips; R mist clumps with fine drops,
  G a fan of drop streaks along +u; 2x2 cells). Installed to scripts/NewLook_textures/spray.dds (ship it in releases!).
  Bound at PS t19 (tDiffuse's slot, aliased: fxc allows it when one shader uses only one of them), saved/restored.
- Puff kind 2 = drops: life 0.25..0.65 s, gravity, drag 0.8/s, die at the road; velocity packed into o[5] (3x8 bit,
  0.25 m/s, +-32); VS draws a streak quad along the on-screen motion (length w + |v|*45 ms).
- Mist + drops ignore the wind (relax to still air). Rates: player rear mist 18 / drops 70, front 6 / 25; traffic 10/4, 35/12.
- Half-size pass keeps the kind: o[7] = floor(o[7]/10)*10 + 2.

## 2.2.0-dev.203 (2026-11-22): spray was opaque white balls (user screenshot) -> thin low mist
- a0 ~1/4 (0.008..0.022), s0 0.08..0.14, grow 0.35..0.55, growth 0.25+0.8*sqrt(age), life x0.4..1.0, up 0.25..1.05 m/s, settles 0.5.
- PS: shape^3 edge, road-contact soft fade rad*1.5 (no flat-bottom domes), fade near the eye 2..6 m, light 2.0 -> 1.1, bg 0.45.
- Wet needs the WEATHER section on or WetGround > 0 (RAIN EFFECTS alone does not wet the road).

## 2.2.0-dev.202 (2026-11-22): water spray from wheels (Driveclub-style rain, step 1)
- smoke.inc: Puff + kind (0 smoke, 1 spray) + grow; kSmMax 1000 -> 2000 (HLSL SmP[4000], within 4096 float4).
- SprayEmit: player car 4 wheels from DroneCam_GetNitro (rear 45/s, front 18/s x amount x wet x speed factor (sp-6)/22, cap 1.6);
  traffic from g_car (age>=2, not parked, seen <1 s, within 130 m fading from 80), wheels from bounds (rear 26/s, front 10/s).
- Spray sim: drag exp(-2dt) to the wind, settles 0.25 m/s^2; radius s0 + grow*(0.3+1.2*sqrt(age)).
- Wet = SecOn(S_WET) ? g_p[65] : 0; spray only above 0.05. Smoke now only if 411 on; SmokeDraw runs if smoke or spray.
- o[7] = pixel size + 10 marks spray; VS_Smoke decodes, PS_Smoke: finer/softer noise, white-blue, forward scatter, 0.55 bg light.
- g_sprayCars: carlights tracks traffic by day too while spray wants it.
- Params 533 CarSpray, 534 SpraySize, 535 SprayLife, 536 SprayTraffic, 537 SprayLight (SmH.z) in WET ROADS & PUDDLES.
- Log: "smoke: up to N puffs ..., M of them spray (wet W)".
- Again caught a mid-line comment swallowing code (g_smData[3] time) before install: append comments only at line end.

## 2.2.0-dev.201 (2026-11-22) — the seasons back
- The user: "the seasons broke: switching only takes the grass away". dev.200's edit of SeasonInit put a comment in the
  middle of the season buffer's line ("bd.ByteWidth = 114 * 16;   // ... bd.Usage = ...; bd.BindFlags = ..."): the
  usage, bind and CPU flags were commented out; the buffer was made as a plain one (no Map, no binding as constants):
  PS_Season / VS_Leaf read nothing (every season did nothing, the trees' map never made). The flags back.
- Lesson: a comment added inside a line in an edit script: put it at the line's end.

## 2.2.0-dev.200 (2026-11-22) — Spring (Season 3)
- The user: "make spring, spectacular, I'll check it all at once". On the autumn's machinery (season.inc, PS_Season,
  VS_Leaf / PS_Leaf), the spring's own settings mapped into its slots (SN0.yzw, SN1.x, SN2.z) + SN8 (x on, y colours,
  z flowers; SeasonCB 114 float4s):
  - trees: a share in bloom (a 7 m noise vs SpringBloomShare): pink / white / deep pink by SpringColours, clusters over
    the crown (green between), the game's shading kept and brightened; the rest a fresh light green;
  - lawns: a lush green; flowers in patches (two rotated grids of 0.11 m cells): dandelions, daisies with a yellow eye,
    crocuses; far: a faint tint;
  - the ground: petals instead of leaves (cells 0.085 m, round, no midrib, a few browning), far a pink average; the car
    sweeps them up (the same swept map), whirls carry them;
  - the air: petals (hl 9..15 mm), slower (0.3..0.75 m/s), more of them, tumbling (60 %), fluttering to the sides; PS_Leaf
    draws them round with a notch at the tip (b.w 0.25).
- Season max 3 (label); SeasonWinter() now 1.5..2.5; grass.inc: the blades stay in spring (they were off for >= 1.5).
- New: 527 SpringBlossom 1, 528 SpringBloomShare 0.6, 529 SpringFlowers 0.7, 530 SpringPetals 0.6, 531 SpringPetalsAir 1,
  532 SpringColours 2 (WIND & SEASON, after Season). Thrown up / whirls: the autumn's settings.
- Installed by the waiter (the game was running).

## 2.2.0-dev.199 (2026-11-22) — the night sky turns round our sun's own axis, by the clock
- The user: the sky "turned once and that was it": fast at first, then still (time switched by hand too). dev.198's angle
  was our sun's place seen round a pole of its own (38 deg N, +z), but our sun's path (SunPath: E, H, the noon height m)
  turns round another axis: the angle ran unevenly and stalled.
- Now (sunshadow.inc, SunPath): g_starPole = E x U (U = cos m H + sin m up: the sun's circle's axis) and g_starAng = the
  hour (15 deg an hour, 0 at midnight), into SK17 (SkyCB 288 bytes, k[72]); sky.inc StarFrame / StarDir turn round it
  (the same way as the sun). The aurora's "north" = the side of that pole above the horizon.
- Installed by the waiter (the game was running).

## 2.2.0-dev.198 (2026-11-22) — the night sky turns; the moon's glow and ring
- The user (shots of dev.197): "all great", but the Milky Way turned into a rectangle on one side, the aurora cut off
  sharply at its edges; asked for the stars and the Milky Way tied to the time (the Earth turning) and a glow / halo
  round our moon.
- Milky Way: the early-out at |v| > 0.42 cut the band near its wide core (a straight side): now 0.8, faded from 0.5.
- Aurora: the top faded out (0.55..1.2 of the height span; was cut at 1), its hem wavy (noise on the height), softer
  towards east / west (dh.y 0.05..0.45).
- SkyTurn (526, on): StarFrame / StarDir: the sky turned round the pole (38 deg N, north +z) by our sun's hour angle
  (SK10, also at night under the horizon), 0 at midnight (the Milky Way where dev.197 had it). The old stars on rows of
  equal-area cells in that frame (no crowding at the pole; the atan2 grid's look otherwise kept).
- Moon: MoonGlow (524, 1): a tight + a wide glow, also over our clouds (x 0.45..1 by their transmittance); MoonHalo
  (525, 0.5): the 22 deg ice ring, reddish inside / bluish out. SK16.yzw.

## 2.2.0-dev.197 (2026-11-22) — the Milky Way and the northern lights
- The user's fun request ("в духе Осени и Зимы"): both, then Spring (next). The dev.77 stars kept as they are (dev.76's real
  sky was reverted for "many problems"): the new layers are smooth, no point stars of their own, no rotation.
- sky.inc main: MilkyWay(d): a band fixed in the sky (north +z), its core low SSW, across the zenith to NE; ragged edges,
  mottled star clouds, a dark rift (3D value-noise fbm, Nz3 / Fbm3 from a hash: no seams); old stars' threshold lowered
  along it (more stars there, the extra ones fainter). Aurora(d, el): 3 folded curtains 95..255 km high, ~650 km north
  (SkyAuroraHigh -> 60 km: overhead); each view's hit on a sheet by a damped fixed point along the ground; bright lower hem,
  drifting rays, slow pulses, colour by height (0 green, 1 violet hem/green/red-violet top, 2 red, 3 rainbow); a faint
  glow low in the north. Both x night x (1 - SunDeck()), drawn before the game's layers / our clouds (they cover them);
  in the reflections and the sky probe too (the same shader).
- SkyCB + SK15 (MilkyWay 522, Aurora 519, colour 520, speed 521), SK16.x (523 SkyAuroraHigh): g_skyCb / g_probeSkyCb 272
  bytes, k[68]. Menu: SKY after "Sky: stars"; Russian labels in lang_p2.inc.
- Strengths are guesses (aurora peak ~0.03 like the brightest star, the Milky Way ~0.0035): to tune by the user's shots.

## 2.2.0-dev.196 (2026-11-22) — the far mountain, take two: it is in the G-buffer
- dev.195 did nothing (the user: "Ничего не изменилось"): no "far backdrop" line in the log; the Shift+X pick was a G-buffer terrain shader (6397da70d4d1dc45). The mountain is a deferred pixel past 3000 m, and PS_Sun's `dist > 3000` branch only added AirLight (AIR off for the user: nothing) and kept the game's clear-day light while the city got the deck.
- That branch now, under a thick deck (SunDeck(), as the city): the game's light x FarDeckSky (516, default 0.7 -> 0.55, label "Far mountains: light, overcast") and the deck's grey fog over it, FarDeckFog (517) x the deck; the fog's colour as the deck's light on a roof (the game's irradiance cube's 6-way mean^2 x 4 x 1.6 x (1 - 0.3 rain) x SkyOvercastLight, x0.75) x the new FarDeckFogLight (518, 1.0).
- LightCB + P42 (C++ and HLSL, after P41).
- Not verified in game yet.

## 2.2.0-dev.195 (2026-11-21) — the far mountain under a cloud deck

- The user (dev.194, more FPS; optimisation paused): the far mountain does not take the effects, stands out (in rain
  most). Shift+U capture + Shift+X pick.
- Found: in every capture view (shadows, haze, cascades, sky light) the mountain is its own colour: it is the far
  backdrop (KlNote "back"), drawn forward after our passes (the G-buffer passes treat > 3000 m as far scenery anyway).
  Its PS is ours since 1.98c (water.inc PS_Backdrop): only the sun's direction was taken from ours; under a thick deck it
  stayed sunlit (KeyLightColour x N.L + the game's clear-sky ambient), the city around it darkened (SunDeck: the sun x
  SkyOvercastSun, the sky light the deck's). The user's AIR section was off: no haze on it either.
- Now PS_Backdrop (BD1): the deck (as SunDeck, the cover alone), the sun x lerp(1, SkyOvercastSun, deck), the sky light x
  lerp(1, FarDeckSky, deck), its reflection x (1 - deck / 2), the sun's scattering glow x (1 - deck), and the fog's
  colour (the game's gradient) moved up by FarDeckFog x deck. BdBefore no longer needs our sun (the deck's part works
  with the game's too; the sun's direction still only with ours).
- New FarDeckSky (516) "Far mountains: sky light, overcast" 0.7, FarDeckFog (517) "Far mountains: fog, overcast" 0.6
  (SUN & MOON, after "Far mountains lit by our sun").
- Checked: build OK, PS_Backdrop compiles; installed (the game closed). In game: not yet. Rain's wetness on it: not done.

## 2.2.0-dev.194 (2026-11-21) — lamp shadows: soft only where it shows

- The user's lamps-only profile (dev.193, night, 5120 x 1440): lamps 4.25 ms; the full-size pass 1.78 -> 1.48 (dev.192);
  quarter size -1.38 ms but too smeary (the user: kept for editing lamps only); the shadow maps' reads ~1 ms (the light
  pass), the screen rays ~0.7; the night lamp items measured at last (dev.193).
- Found: in the split (LampResolution 1) PS_LampsB gave all 4 strongest of a pixel the soft map shadow (blocker search 6 +
  filter 6 reads) within LampDetailDist (120 m) whatever their share, LampSoftShadows not applied there; and the pixel's
  strongest got the soft shadow + its screen ray there although LampSurfAt works it out again at full size (with
  LampShadowReuse off, as here, that value fed only the bounce's take-off).
- Now: the strongest within LampDetailDist: the map's hard shadow, no screen ray, in PS_LampsB. The others (and the
  non-split path, and the strongest at full size): soft only within LampSoftDist and for a lamp giving at least
  LampSoftShare of the pixel's lamp light, else the hard one (2 filtered reads).
- New LampSoftShare (514) "Lamp soft shadows: min share" 0.15, LampSoftDist (515) "Lamp soft shadows up to, m" 60
  (capped by LampDetailDist); cbuffer LampMisc4 (LampCB misc4). Bench (night): "every share" (0), "to 120 m".
- Checked: build OK, PS_Lamps / A / B / LampFull / LampFullAll / Sun compile; installed (the game closed). In game: not yet.

## 2.2.0-dev.193 (2026-11-21) — the pass profile runs the night's lamp items

- The night's lamp items (headlight beams, car lights, glow, shadows, the split's tests) were never measured: the list is
  capped at kPpWinMax 48 items a scene and they come last (the user's dev.189 profile: no lamp item at night). Now 96.
- New item "lamps at a quarter size, not as set" (LampResolution 2; night, slow: its switch remakes targets).
- (dev.192 was installed a few minutes before with only the change below; this one on top.)
- Checked: build OK, installed (the game closed). In game: not yet.

## 2.2.0-dev.192 (2026-11-21) — the full-size lamps' second pass: only its own pixels

- The user's profile (night, 5120 x 1440): "lamps: at full size (before the sun)" 1.78 ms: PS_LampFull then
  PS_LampFullAll, both over the whole screen. PS_LampFullAll read the G-buffer and worked out the split's light
  (LampRestAt) on every pixel only to discard all but the few needing every lamp (no texel of the split on that surface).
- Now PS_LampFull marks those pixels (a 2nd target, R8 at full size, g_lampFb, 7 MB) and writes 0 there instead of
  discarding; PS_LampFullAll reads the mark (t47) first and leaves at once elsewhere.
- Checked: build OK, PS_LampFull / PS_LampFullAll / PS_Sun compile. In game: not yet.

## 2.2.0-dev.191 (2026-11-21) — night: the moon's shadow mask at a quarter size

- The user's pass profile (dev.189, 5120 x 1440, RTX 3080): night +16.7 ms (day +13.2). At 02:00 the sun shadow mask still
  0.90 ms and the shadow maps 0.39: with "Night light" (MoonShadows 137, on) our maps and mask serve the moon (MoonLight
  0.05: faint, soft). Other findings, not acted on yet: lamps 4.7 ms at night (light pass 2.17 + full size 1.78 + glow
  0.50 + tiles 0.25); the half-res pass 2.6 (sky occlusion 1.2-1.5 of it); grass outer rings ~0.85; clouds ~1 by day;
  spikes up to 9 ms (half-res, lamp light pass); lamp shadow maps cheap (all maps 0.39): skipping cube faces not worth it.
- New MoonMaskQuarter (513) "Night: moon shadow mask 1/4 size" on: at night (g_nightF > 0.95, back under 0.85; the moon on
  our maps) the mask's raw and smoothed targets at a quarter of the frame (1280 x 360 here), not half: about a quarter of
  their pixels. The targets are made anew at the switch (once at dusk / dawn). SsScale() (hlsl) 4 when the mask is under
  a third of the frame. The city's shadow (t72) at night every 4th frame, not every other.
- Bench: "night: moon mask 1/4 size (off: costs)" (night, slow). "Night light" itself not added: its switch takes 60
  frames to act (g_ssNight), the 8-frame toggling would mix the two.
- Checked: build OK, the 3 mask shaders compile; installed (the game closed). In game: not yet.

## 2.2.0-dev.190 (2026-11-21) — car lights: out of the view / hidden behind the scene left out

- The user, dev.189 (hidden lamps right again): "where I don't see, don't draw" elsewhere; car lights first.
- Before: the traffic's lights had no view or hidden test: the cap/4 (64) car slots were mostly full ("+ 64 car lights"),
  many on the streets behind the houses or behind the camera.
- Now each car light, as the map lamps: out of the view (LampViewMargin; past it LampOutOfView's smaller sphere, its reach)
  left out; hidden behind the scene 3 frames in a row (LampHiddenYield, sphere min(0.75 reach, LampHiddenR), the tiles'
  depth) left out. The hysteresis per car slot and light (c * 4 + q). Their slots go to the map lamps.
- Counts: the menu's lamps line "car lights N, H hidden, O out of view", the lamp debug log line, the Shift+U log line.
- Checked: build OK; installed by the waiter when the game closes. In game: not yet.

## 2.2.0-dev.189 (2026-11-21) — hidden lamps at 5120 x 1440

- The user, dev.188: lamps behind buildings no longer drop out (no blue). The log: "hidden (gave way) 0, far skipped 0"
  all the time; the swap chain 5120 x 1440, lamp tiles 160 x 45 = 7200.
- Cause: TzRead kept the tiles' depth only up to 4096 tiles (g_occFar / g_occNear / g_occSky); past that it skipped
  silently, so nothing was ever found hidden (the earlier tests were at a smaller size).
- Fix: kOccMax 32768 (8K's 240 x 135 fits); over it, one log line "hidden lamps: ... not tested".
- Checked: build OK, installed (the game closed). In game: not yet.

## 2.2.0-dev.188 (2026-11-21) — the lamps' view margin a setting

- The user, dev.187 (the states over the map, clear now): asked to set the side angle added round the view.
- New LampViewMargin (512) "Lamps: view margin round, deg" 20 (0..60): added to the camera's half angle (was 0.35 rad
  fixed); past it a lamp counts as out of the view (LampOutOfView's smaller sphere), near list and far lamps alike.
- The page: /state and /shot carry "margin"; drawn as dotted lines outside the view's sides.
- Checked: build OK, the page's script parses, installed (the game closed). In game: not yet.

## 2.2.0-dev.187 (2026-11-21) — the lamps' states on the lamp map page (over its picture)

- The user, dev.186 (Shift+U made): asked the same over the lamp map page and its picture (lampmap_bg).
- The game (LampStateSnap): {"cam","fwd" (flat),"half" (the view's half angle from above),"carLit","l":[[x,z,state,index]]}, states
  as the dots + 6 = in the list but out of the view. GET /state: live, 4 times a second, while "Debug: lamp state" (504) and
  "Lamp map page link" (494) are on; GET /shot: the last Shift+U, also NewLook_capture\lamps_state.json.
- lampmap.html, new "Состояния ламп (отладка)": live / last Shift+U (dashed magenta view sides; a new shot centres the map
  on it), the rest of the lamps paler, rings 50/150/250 m, a legend with counts, "сохранить вид PNG" (the canvas with the
  picture).
- Fix: lamps_150m/600m.png (dev.186) had red / yellow the old way round; now as the dots (2 red far, 3 yellow cut).
- Checked: build OK, the page's script parses, installed (the game closed). In game: not yet.
- Then (the page only, same build): the user, seeing it work: the other lamps too alike (light blue next to cyan / blue). With a
  shot or live states shown, the rest of the map lamps are grey at 20 % ("остальные лампы серые и на 80% тусклее", on by default).

## 2.2.0-dev.186 (2026-11-21) — lamps out of view with a smaller sphere; the lamps' map from above on Shift+U

- The user, dev.185: hidden lamps right now (blue: no light, shadow map, glow or cheap light). Facing a wall: 111 lamps in the
  list (+34 car lights), most behind / round the camera: every lamp within its sphere's radius (60 m here) was taken all
  round. Asked: the lamps behind loaded about half as far (behind, only a near post matters), a setting; and a debug picture
  showing which lamps out of the frame are loaded.
- New LampOutOfView (511) "Lamps out of view: reach x" 0.5 (0.1..1): a lamp whose centre is out of the view (past viewAng,
  the camera's half angle + 20 deg) is taken only if within that many times its sphere (vRad), or that smaller sphere
  reaches into the view. The far (cheap) lamps the same (gRad).
- Shift+U (with the capture) also writes NewLook_capture\lamps_150m.png and lamps_600m.png (LampMapPng, 1024 px): from above,
  the view up the picture, the camera magenta in the middle, the view's sides white, rings every 50 / 200 m; each lamp in
  the debug dots' colours (the states are made for that frame even with the debug off); in the list but out of the view:
  cyan. The log: "lamp map: ... (full light: N in the view, M out of it)".
- Checked: build OK, installed (the game closed). In game: not yet.

## 2.2.0-dev.185 (2026-11-21) — hidden lamps out of the list

- The user, dev.184 (sphere 3 m, facing a house with lamps ~30 m behind it): a few blue, most still green (full light).
- Cause: a hidden lamp was only ranked last (x0.02, then 1 / (d + 1) in "distance only"); with room left in the list (not
  full there) it kept its full light. Blue showed only for those that also found no room.
- Fix: hidden 3 frames in a row -> not in the list at all (blue); the far (cheap) lamps already skip it (OccStep). Coming
  round a corner it comes back as soon as a depth read (2+ frames old) sees it: a few frames' delay possible.
- Checked: build OK. In game: not yet.

## 2.2.0-dev.184 (2026-11-21) — the hidden test's sphere capped

- The user, dev.183: the bands right (distance only kept for now). The hidden test feels like a short ray: lamps behind an
  overpass not found hidden.
- How it works: the light sphere (3/4 of min(glow radius, light reach)) on screen (+20 %), hidden only if no tile there sees
  sky and its near side (d - r) is past every tile's furthest surface; lamps nearer than r + 5 never. With the lamps' radius
  60 the sphere was 45 m: its rectangle took in the far road / sky almost always, and nothing within 50 m was tested.
- New LampHiddenR (510) "Hidden test: sphere up to, m" 15 (3..60): the sphere at most this big (near list and far lamps). A
  lamp found hidden still gets the cheap light past 30 m.
- Checked: build OK. In game: not yet.

## 2.2.0-dev.183 (2026-11-21) — lamp debug colours swapped

- The user, dev.182: the bands work (green, then red, then yellow) but read red as worse than yellow. Swapped: yellow = cut
  (in reach, no room: the cheap light), red = beyond the reach (the cheap light). Green / grey / blue unchanged.

## 2.2.0-dev.182 (2026-11-21) — "Lamp priority: distance only"

- The user, dev.181 (dots): still red (cut) lamps along the road near by while lamps on a building far off are green; asked
  for a switch: no priorities, only the distance from the camera and whether buildings hide the lamp.
- New LampDistOnly (509) "Lamp priority: distance only" 0: the list's rank = 100000 / (d + 1), a hidden one (505) 1 / (d + 1)
  (after every seen one); the groups' priorities (0 "never cut" too), brightness and the bands not used. The cars' lights
  the same (still their own quarter of the list).
- A likely cause of dev.181's picture (not checked): a group with priority 0 ("never cut", x1e6, above the bands) on that
  building.
- Checked: build OK. In game: not yet.

## 2.2.0-dev.181 (2026-11-21) — lamp priority by distance bands

- The user, dev.180 (dots): which lamps get cut looks like guessing (red ones scattered near and far, no clear radius);
  wanted: a near band (~80 m, adjustable) kept first, cut only if it alone overfills; then to ~250 m; beyond: cheap if the
  limits are reached; the middle band all cheap when the near band holds more than some number.
- LampsUpload: after the rank x priority, a band base (priority > 0 only; 0 "never cut" keeps its x1e6): near band
  (LampBandNear 506, 80 m) +2000, middle band (LampBandMid 507, 250 m) +1000, beyond +0; the rank capped at 999 below it. A
  hidden lamp (505) gets no base. LampBandMidOff (508, 0 = never): more lamps than this in the near band last frame: the
  middle band gets no base either. The cars' lights get the same bases (their own quarter of the list as before).
- Menu lamps line: the near band's count, "middle band off".
- sections.inc: + 506 507 508 after 505 (68 rows).
- Checked: build OK. In game: not yet.

## 2.2.0-dev.180 (2026-11-21) — the hidden test tighter, hidden far lamps skipped, cut lamps stay red

- The user, dev.179 (dots): better, but facing a wall many lamps behind it still green; a whole layer behind a building drawn
  for nothing; lamps near by on the road yellow while barely seen far ones are green.
- The hidden test took the glow's radius (vRad: 60 m here): the sphere's rectangle almost always took in sky tiles over the
  building, and its near side (d - 60) was rarely past the wall. Now 3/4 of min(vRad, lRad) (lRad: the light's own reach to
  the cut-off), at least 3 m: its outer quarter lights ~1/5 at most.
- OccStep (MapLamp.occAt): the hidden count stepped once a frame per lamp, for the list's candidates and the far lamps; a far
  (cheap) lamp hidden 3 frames in a row is skipped too (counted with "nothing to light").
- Debug dots: a cut lamp (in reach, no room) stays red after it is given the cheap light (dev.177-179 turned it yellow: one
  could not tell "cut" from "beyond its reach"). Yellow now: beyond the list's reach (or its group's own), cheap light.
- Checked: build OK. In game: not yet.

## 2.2.0-dev.179 (2026-11-21) — hidden lamps give way; the list ranked by what one sees

- The user, dev.178 (the dots): the "going out" was the hand-over to the cheap far lamps; but which lamps keep a full light
  looks random: many behind a building (unseen) in the list, lamps right by the camera (the bridge) cut to cheap.
- Ranking (LampsUpload): was Lum3(col) / (d^2 + 4) x priority: a very bright group far off (HUGE_quad_lamp, brightness 153)
  outranked dim lamps near by. Now sqrt(Lum3) x lRad^2 / (d^2 + lRad^2) x priority (lRad: its light's reach to the cut-off):
  the share of the view it lights. The cars' lights on the same scale (their reach: traffic / tail light reach, x1.5).
- New LampHiddenYield (505) "Lamps hidden by walls give way" 1: PS_TileZ's 8 x 8 blocks (furthest surface, sky) copied to a
  staging texture (3 in turn, read 2+ frames later with DO_NOT_WAIT: TzCopy / TzRead), kept per 32 px tile. OccHidden: the
  lamp's sphere (vRad) on screen (+20 %), no sky in its tiles and its near side (d - r) past their furthest surface x1.05 + 3 m:
  hidden. 3 frames in a row (MapLamp.occN) -> its rank x0.02 (still lit if there is room). Needs "Lamps cut per tile by
  depth" (258) on (the tiles' depth ranges are made only then).
- Debug dots: blue = hidden and given way (not in the list); the log line counts them.
- sections.inc: Section.adv 64 -> 80 (the lamps' list is 65 rows now: + 505 after 500).
- Also (the user: yellow dots over a district not loaded, seen from high up): with 505 on, a far (cheap) lamp whose sphere
  has no surface in its range on screen (the tiles' nearest .. furthest, now kept too) is not drawn: OccNothing; the debug
  log line counts them ("far with nothing to light").
- Checked: build OK. In game: not yet.

## 2.2.0-dev.178 (2026-11-21) — the lamp debug dots shown

- The user, dev.177: LampDebug on, nothing shown. The log had its counts (in the list 240 + 16 car lights, far 275, cut 0):
  the dots were made, but TrPathPresent is called at Present only when TvOn() (the traffic paths).
- Fix: called when TvOn() or LampDbgOn().
- Seen in dev.177's log: with the traffic on, 16 car lights, 0 cut: the car cap works there.

## 2.2.0-dev.177 (2026-11-21) — traffic lights no longer black out map lamps; lamp state debug dots

- The user, dev.176: the dark wedge gone. But lamps (fairly near ones too) go fully dark and come back as the camera turns,
  not handed to the cheap far lamps; started once the traffic was on again (the list full).
- Cause: LampsUpload added the traffic cars' lights (up to 4 a car, within 300 m, ranked x3) AFTER the far list was made. Once
  the 256 slots were full they pushed map lamps out of the list, and those were in neither list: no light at all.
- Fix: the car block moved before the far list (a map lamp pushed out goes to the cheap far lamps, past 30 m), and the car
  lights get at most a quarter of the list (cap / 4: 64 of 256), their best by rank (a partial selection sort over all).
- New LampDebug (504) "Debug: lamp state (x-ray dots)" (lamps section, after LampZones): a dot on every map lamp looked at,
  drawn with the traffic paths' lines (trafficviz.inc, TrPathPresent: on the back buffer, dimmed behind the scene): green in
  the list, yellow far (cheap), red cut (in reach and view, no room), grey out (knocked down / no post). The menu's lamps line
  shows the car lights' count and whether any are cut; the log every 5 s: "lamp debug: ...".
- Not done: lamps hidden behind buildings still take slots (no occlusion in the ranking): the dots will show how many.
- Checked: build OK. In game: not yet.

## 2.2.0-dev.176 (2026-11-21) — far beams / points no longer wipe the lamp light under them

- The user, dev.175: a dark cone-shaped patch in a near lamp's light (ground and air), gone with Far cones 0.
- Cause: FarGlowDraw draws with g_blendAir (colour = src.rgb + dest x src.a); PS_FarGlow and PS_FarCone returned alpha 0
  (since dev.167 / dev.170), so every pixel a far beam (or a far glow point's quad) covered lost the lamp light already there.
  The beams' quads are big: a dark cone. The points' small holes were there too since dev.167.
- Fix: both return alpha 1 (src + dest).
- Checked: offline compile, build OK. In game: not yet.

## 2.2.0-dev.175 (2026-11-21) — "Far cones: from"; beams soft where they meet things

- The user, dev.174: simple cones come in too near (over the lamps' own beams); hard ugly edges where a beam meets a wall /
  gantry (a cyan beam by the rails).
- New FarConesFrom (503) "Far cones: from, m" 150 (30..1000): VS_FarCone x smoothstep(from, from x 1.2 + 10, d). The glow
  header [1]: z = 453 x 68 / 0.3 (dev.174's two in one), w = 503.
- PS_FarCone, every quality: the beam fades into what is in front of it over its own width there (z tanC + 0.15, at least
  3 m), not the hard cut of quality 1 (dS < dF - 2 discard); quality 2-3 keep their extras.
- menu.inc kParamVer { 503, 175 }; sections.inc lamps list + 503 (63).
- Checked: offline compile, build OK. In game: not yet.

## 2.2.0-dev.174 (2026-11-21) — far cones follow the near beams; glow in the middle distances

- The user, dev.173: streaks gone. But: the far cones far too strong far off (the near beams are only faint, "atmospheric");
  a control for the cones wanted; still no glow in the middle distances; near-ish lamps seem left out ("the far ones count
  in the limits").
- Far cones: their strength now x "Lamp glow: cone" (453) x "Lamp glow in the air" (68) / 0.3 (glow header [1].z w), and the
  base halved (502 x 0.025). Far cones: strength (502) stays the far ones' own control.
- Middle distances: a lamp among the near ones got far-glow weight 0 (its own glow in the air), but that fades ~1/distance at
  the same angle: now its weight goes 0 -> 1 between 40 and 120 m (smoothstep), so the far glow fills in for it.
- Checked: the log of dev.173: lamp zones took none out (0 lines); far lamps (in lamps) 0.2-0.4 ms. The near list ranks by
  brightness / distance^2 (far lamps never push near ones out unless the 256 slots are full, as with "Lamps drawn up to" 630 m
  from high up). Offline compile, build OK. In game: not yet.

## 2.2.0-dev.173 (2026-11-21) — the real cause of the stretched beams: the glow header

- The user, dev.172: still streaks; only Far cones 0 removes them; the lighting near by broken in bands too.
- Cause: dev.171's edit of GlowBuild left `H[2] = strength; H[3] = MainW();` behind a `//` comment on the same line. The header's
  screen width stayed 0, so the cones' least width (1.5 px in metres: 1.5 / ppm, ppm from max(H.w, 1)) came out ~1000x too
  wide: beams hundreds of metres across, cut only by the depth (the bands, also over the near street), 12 ms. The far glow's
  strength was 0 too (the points gone).
- Fix: the two on their own line; both VS draw nothing while H.w < 64 (a guard). dev.172's whole-quad culling kept.
- Checked: offline compile of the 4 shaders, build OK. In game: not yet.

## 2.2.0-dev.172 (2026-11-21) — far beams stretched over the screen fixed

- The user, dev.171: "the beams are stretched over the whole map", lamps pass 11.99 ms.
- Cause: since dev.171 the far glow and cones start at 30 m (not at the near lamps' reach). A beam's quad then often had a corner
  behind or right at the eye; VS_FarCone dropped only that vertex (w < 0.05), and the other three spread its triangles over the
  whole screen (full-screen overdraw: the 12 ms).
- Fix (NewLook.hlsl): VS_FarCone checks all four corners (start width and end width) and drops the whole beam if any is less than
  2 m in front of the eye; VS_FarGlow drops the point if its centre or the size probe is under 2 m, a corner under 1 m.
- Checked: offline compile of VS/PS_FarGlow, VS/PS_FarCone (ps_4_0/vs_4_0); build OK. In game: not yet.

## 2.2.0-dev.171 (2026-11-21) — far cones even across, no gap after the near glow

- The user (screenshots): (1) a cone bright to a hard line on one side, faded on the other, in every quality: the
  across / along coordinates were interpolated over the trapezoid's two triangles. Now PS_FarCone finds them from the
  pixel's own point (its distance down the axis and off it, the lamp and the cone's tangent passed flat), x >= 1 cut.
  (2) the middle band without cones (a lamp with only its ground light): a lamp left out of the near lamps (256 a frame
  by score) nearer than the far glow's start (LampFarReach x 0.85) had no glow at all. Now points and cones start at
  30 m for every lamp not among this frame's near lamps: a per-lamp weight (t101, R32F, eased 0.15 a frame on the CPU
  from the near list) - no doubled glow, no pop. Dimmer-with-distance from 300 m. Groups with their glow off: no far
  glow either. Shaders compile; not run in game yet.

## 2.2.0-dev.170 (2026-11-21) — far cones (spot lamps' beams far off), in 3 qualities

- The user: cones far off, in several qualities to compare look and cost. 501 FarCones "Far cones: 0 off, 1-3 quality"
  (1), 502 FarConesK "Far cones: strength" (1). The glow list now 3 float4 a lamp (place + beam length 4..10 m from
  the group's radius | colour + cone cosine | beam direction) and a 2nd header (cones' strength x0.05, quality).
  VS_FarCone: a quad along the beam facing the eye, wider down it (tan of the cone, max 1.5), at least 1.5 screen px;
  the same instanced draw count as the points, lamps without a cone culled in the VS. PS_FarCone: 1 simple (soft
  across, fading along, a hard cut behind nearer things); 2 soft (+ its foot fades into the ground over 3 m, brighter
  seen across); 3 best (+ 1/z^2 from the lamp, an exp core, forward scattering looking up the beam).
- The points: a spot seen from behind x0.3..1. Cost: in "far lamps (in lamps)" of the pass profile (with the points
  and the lamp probes). Shaders compile; not run in game yet.

## 2.2.0-dev.169 (2026-11-21) — far glow smaller and dimmer

- The user (dev.168 screenshots, Far glow strength 0.6): still big round blobs, blown out. Sigma 1 screen px (was 2.5;
  the quad 2 sigma each way: still a pixel of the half-size lamp target), strength x0.15 (was 0.35), no longer x the
  lamp light (LampPower 2.5 in the user's ini: the core saturated into a disc). Shaders compile; installed by the waiter
  when the game closed.

## 2.2.0-dev.167 / dev.168 (2026-11-21) — lamps by the game's zones, far glow, our memory report (PLAN_2.3 steps 3, 4, 5.3)

- LampZones (500, "Lamps: out where the game has none", on): no list of loaded zones needed: up to 256 map lamps a frame
  (3..70 m, in view) are looked up on the frame's depth (VS/PS_LampProbe, a 256x1 R32F target at the lamp pass, after
  FarDraw; read back 2+ frames later, 3 staging copies). 13 points round the lamp (0, +-0.35, +-0.8 m on each axis):
  something within 0.5 m + 0.4 % -> "there"; the eye past 6+ of them -> "empty"; nearer things -> nothing known.
  10 empty looks 0.2 s apart (dev.167: 6 / 0.15 s took a lamp out for 24 ms as its zone loaded) and none "there" -> the
  lamp is an orphan: its light fades (near, far lamps; knocked-down style dot in the editor); seen "there" -> back.
  Session only. Log: "lamp zones: lamp N at x y z ...". Names g_lp* (g_probe* are the sky probe's, sky.inc).
- Far glow (498 "Far glow: up to, m" 2000, 499 "Far glow: strength" 1): every lit map lamp (not off, knocked, orphan) a
  gaussian point drawn instanced into the lamp light target after the far lamps (one draw; the list on the GPU, rebuilt
  every 15 frames: t117 [0] from/to/strength/screen width); fades in past LampFarReach x 0.85, out over the last 20 %,
  dimmer further off; hidden by the depth. dev.167 (the user, screenshot): halos hundreds of pixels wide and too
  bright: the size came from the view record's rays (~80x off). dev.168: sized by FarClip of 1 m across (2.5 screen
  px sigma), strength x0.35 (was x2), x (from/d)^0.7.
- Memory (5.3): every CreateTexture1D/2D/3D/CreateBuffer of ours goes through NlTex*/NlBuf (file:line = site) with a
  SetPrivateDataInterface tag released with the resource. MemReport in the log 3 min after start, then every 5 min.
  First numbers (dev.167, 5120x1440, all sections on): ours 1484.6 MB (textures 1482 MB in 100, staging 1 MB, buffers
  1.3 MB), free address space 2012 of 4095 MB. Biggest: sunshadow.inc SsDepthTex 576 MB (9 maps 4096^2 R32: near, cars 1
  and 2, kept 1-3 twice), newlook.cpp:1601 (the shared target helper) 510 MB (65), lampshadow 192 + 48 MB, grade 37.5,
  sky 36, water 28+14+14, season 14. Next: one spare for the kept maps (-128 MB), D16 or smaller car maps.
- Verified: new shaders compile (d3dcompiler_47 with the cloud common prefix); dev.167 ran 3 min in game (cache
  rebuilt: 64 compiled, 0 failed), memory report ok, one probe out/in at load. dev.168 not run yet.
- Also seen: MW2012FpsUnlock logs NewLook.asi+0x5A31E (PropScan) and +0x88FF5 (TlMgrScan) access violations: our
  __try-guarded memory scans (first-chance, caught), not crashes.

## 2.2.0-dev.166 (2026-11-21) — clouds: reach, base, thickness (PLAN_2.3 step 2)

- The user: the clouds look too far off, maybe a cost too. Before: the march ran from the layer's entry to +30 km, faded
  by exp(-t0 / 60 km); the layer fixed at 1500..5000 m.
- New: 495 SkyCloudDist "Sky: cloud reach, km" (20; 5..60), 496 SkyCloudBase "Sky: cloud base, m" (1500),
  497 SkyCloudThick "Sky: cloud layer thickness, m" (3500). Sky section: base/thickness after cloud size, reach first
  under quality. kParamVer dev 166.
- sky.inc: SkyCB + SK14 (x reach km, y base, z thickness; 0 = as before); CL0 / CL1 are macros on it, CLDIST the reach.
  The cbuffers (g_skyCb, g_probeSkyCb) 224 -> 240 bytes, k[60], memcpy sizeof(k).
- The march: no march when the layer's entry is past the reach; t1 capped at the reach; each sample's alpha x
  CloudReach(t) = 1 - smoothstep(0.72 R, R, t) (no edge at the horizon); fadeF x CloudReach(t0), so under a thick deck
  what is past the reach is the deck's grey (as the 60 km fade before). Reprojection depth clamp min(30 km, reach).
  Cloud-shadow heights: base + 150 .. base + min(2200, 0.63 x thickness).
- Verified: all 9 sky shader variants compile offline (d3dcompiler_47, ps_4_0: main/clouds/shadowmap/resolve, SKY_SEC,
  SKY_SQRT); game alive 80 s with dev.166. Not verified in game: the user's ini has SecSky=0 (the section off), so
  the look and the cost are for the user to check (clouds ms in the pass profile, looking at the horizon).

## DroneCam 1.1.0-dev.7 (2026-11-12) — NFS13Fix's 240 Hz simulation

- NFS13Fix runs the game's simulation at its FrameRate (0 = the monitor's refresh: 240 Hz here), MW2012FpsUnlock kept it at 60.
  DroneCam's FixedStep=60 took each camera update (one per simulation step) as 1/60 s: speed, acceleration, drift 4x too
  small: no drift camera, "like the default one" (the user). Now with NFS13Fix and FixedStep=60, the step is NFS13Fix's
  rate worked out as it does (NFS13Fix.ini [Fix] FrameRate, else the monitor's rate). Log: "NFS13Fix (GAMEFIX) in the
  game: its simulation at 240 Hz". Verified: the line, 240 camera updates/s; the drift itself is for the user to try.

## 2.2.0-dev.165 (2026-11-12) — NFS13Fix's DLSS / FSR with NewLook (no ReShade)

- dev.162: nested Present / ResizeBuffers call DXGI's code past the hot-patch jump (CleanEntry: prologue from disk + jmp +5).
  Not enough alone: the loop went through the Steam overlay deeper.
- dev.163: the real fix of the Present loop: NFS13Fix makes a throwaway swap chain (borderless.cpp) before the game's
  device; we hooked Present there, before the Steam overlay hooked: the order reversed -> round and round. With
  NFS13Fix the factory's swap chains are not hooked until the game's device is (the game's own one from
  D3D11CreateDeviceAndSwapChain). Verified: alive 100 s, no ReShade.
- dev.164: NFS13Fix's borderless back buffer is the monitor's (5120x1440) for a 2560x1440 game: the scene test
  (ScnNote) and the shape tests (sun pass, MainTarget, sky) now use the scene's size (MainW / MainH), not the back
  buffer's. Effects on with DLSS (scene 1707x480 / 2970x836).
- dev.165: NFS13Fix hooks Draw / DrawIndexed / UpdateSubresource only when DLSS / FSR gets turned on (lazily) and only
  over "8B FF 55": our jump at the start made it refuse ("unexpected prologue"): the scene in a band, no FPS gain (the
  user's screenshot). Now our jump goes at +5 (over "push -1; push imm32", a stub pops ebp and jumps to ours): its
  start left for NFS13Fix: the game -> NFS13Fix -> ours -> D3D. Verified: all 6 variants "detoured", menu switching
  dlss / fsr, running 1707x480 -> 5120x1440 with our effects on.
- RTSS (RivaTuner) 7.x crashes at the start (RTSSHooks.dll+367fa) with NFS13Fix and no ReShade, NewLook or not.

## 2.2.0-dev.161 (2026-11-11) — NFS13Fix without ReShade: the right device, nested Present skipped

- dev.159 (log only): d3d11's own D3D11CreateDevice goes through the D3D11CreateDeviceAndSwapChain export (from
  d3d11.dll+ad65c, no swap chain desc): the game's probes. NFS13Fix gives them a context; the game's real call comes
  through NFS13Fix.asi+16ea4 with a desc (2560x1440, window) and a swap chain.
- dev.160: with NFS13Fix the device is hooked only from a call that makes a swap chain ("a probe device, not ours").
- dev.161: a Present entered inside our Present (the Steam overlay's round trip, no ReShade) returns S_OK instead of
  calling DXGI's own (which went round again: stack overflow).
- Seen: an exception in PropScan (NewLook+59f3e, PropThread) is the scan's own handled read at a page end: harmless.
- Not yet verified: no-ReShade + DLSS run with dev.161 (two EA licence exits; the game then started late by itself
  in the normal ReShade setup: dev.161 + ReShade + NFS13Fix ran fine, 240 FPS).

## 2.2.0-dev.158 (2026-11-11) — NFS13Fix (GAMEFIX) together with ReShade: picture back

- dev.157: with NFS13Fix the game's throwaway D3D11CreateDevice calls get a context (its IAT hook always asks for one),
  so we hooked a throwaway device: our shaders/textures on a dead device -> black screen, crash in d3d11.dll+1b076f.
  Now with NFS13Fix only the device from D3D11CreateDeviceAndSwapChain is hooked.
- dev.158: with ReShade all contexts share ReShade's static vtable, and NFS13Fix (libmem VMT) patches it in place,
  already for the throwaway contexts, then again for the real one -> it saved OUR OMSetRenderTargets as its original
  -> endless loop ("RECURSION: Targets ... NFS13Fix.asi+17704"). Now: our OMSetRenderTargets hook goes in at the
  first Present (after its own), and the raw OMSetRenderTargets / PSSetSamplers come from dxgi.dll on disk
  (PristineSlot) when the slot is NFS13Fix's.
- dev.156: re-entry guards (REC_GUARD, Present/ResizeBuffers/CreateSwapChain), NewLook_nofix13.txt test switch.
- Game folder: NFS13Fix 1.0.6 mods\UI\LANGUAGE\00NN.BNDL all had language id 1 -> crash NFS13.exe+6de386 on a
  non-English game; ids fixed (originals in removed\NFS13Fix_1.0.6_LANGUAGE_orig).
- Verified: ReShade + NFS13Fix (Upscaler=0) + NewLook: 120 s alive, 237 FPS, paint mask made; the user: works.
- Open: NFS13Fix DLSS needs ReShade gone (with ReShade its code hooks refuse the prologues -> device removed);
  without ReShade NewLook + NFS13Fix: Present loop with the Steam overlay (dev.156 guard not enough) — to retest
  after dev.157 (the throwaway device may have been part of it).

## 2.2.0-dev.155 (2026-11-11)

Compatibility with NFS13Fix ("Most Wanted 2012 GAMEFIX", nfsmods.xyz/mod/8022, github slopmeister420/NFS13Fix 1.0.6:
DLSS / FSR, borderless, no 60 FPS cap, a mods folder). A player said NewLook did not work with it. Read from its source:
- Its upscaling draws the scene smaller (3413x960 for 5120x1440 at "quality"); our "main view" checks (`d.Width + 8 < g_bbW`
  in MainTargetAsk, the sun pass, sky.inc, objtools.inc, skyrecon, worldedit) took it for a small view: our passes stayed
  off. Now `MainW()`: with NFS13Fix, the biggest G-buffer bind (3+ targets + depth, the screen's shape) of the last frame
  that had one (`ScnNote` in HkOMSetRT, `Fix13Frame` at Present).
- It inline-hooks Draw / DrawIndexed / UpdateSubresource lazily (first OMSetRenderTargets with upscaling on) and only where
  they still start 8B FF 55; ours were there first: it hooked nothing (no jitter, the game's FXAA blit not skipped).
  Now with NFS13Fix.asi loaded: our three code hooks wait (`CodeHookLater`), go in at Present once its jump is there
  (rel32 retargeted to ours, ours calls its hook: `oDrawNext` / `oDrawIndexedNext` / `oUpdSubNext`) or, upscaling off,
  once a full-size G-buffer was drawn (as before). Our own draws (oDraw...) are a copy of the prologue + jump: straight to
  Direct3D (its draw hook skips until a draw with another texture: our look pass would have ended the skipping).
- It hooks OMSetRenderTargets / PSSetSamplers in a copy of the context table: the scene colour it upscales is the last
  scene-sized target bound before the back buffer; it mip-biases samplers. Our 134 binds and 41 sampler sets now go
  through `OmSet` / `PsSmp`: past its table (Direct3D's own function, g_rtGen still bumped).
- Turning DLSS / FSR on in the game's menu after our hooks went in normally: logged, restart needed.
- MW2012FpsUnlock removed (NFS13Fix always unlocks the frame rate itself): moved to _NFSLight/removed/MW2012FpsUnlock_2026-11-11.
  NFS13Fix 1.0.6 installed (NFS13Fix.asi, NFS13Upscaler, mods, NFS13Fix.ini with Log=1; defaults DLSS + native AA).
Untested in the game.

## 2.2.0-dev.154 (2026-11-10) — optimisation, step 3: the world editor's per-draw key

- dev.153 log. Every section off: a frame 10.0 ms (was 11.3-11.9), our code round the draws 3.8 (was 5.4-6.0);
  SsBeforeGameDraw 0.12 (was 0.6-0.8), GameLightSkip 0.24 (0.5), VgBefore 0.10 (0.3-0.4), the rest at the timer's
  floor (~0.08 a site); WeBefore 1.8 left alone. Mod off (Y): 11.5 ms. All on, the heaviest place: ours 8-13 ms (was
  11-16) but the frame still 25-31 ms: the GPU's queue 10-13 ms: **GPU-bound there**: mod GPU 17-28 ms at 5120x1440
  (half pass 2.4-4.0, reflections rays 2.2-2.5 + smoothing 0.5-0.8 + apply 0.9-1.4, lamp light 1.9-4.3 + lamps at full
  size 1.5-2.7, the sun pass's own ~2-3, sun shadow mask 1.0-2.0, grass blades 1.1, look 0.6-1.4, clouds 0.6-0.7).
- WeBefore: with the editor closed a draw's object is looked up only if its place (cm) is one an edit stands at
  (g_weBloom: 65536 bits set from every edit's q in WeIndex; the answer kept per buffer fill). Its own QPC timer off.
- Not verified in game yet. Next on the CPU: the constant-buffer copies (0.8-1.4 ms), the sun-shadow casters with the
  shadows on (1.2-2.6). On the GPU: the list above (a decision on quality / resolution for the wide screen).

## 2.2.0-dev.153 (2026-11-10) — optimisation, step 2: the draw hooks' dearest

- dev.152 log (the user: 90 FPS instead of 120 with every section off): with all off a frame 11.3-11.9 ms, our code
  round the draws 5.4-6.0 of it; all on in the heaviest place 26-32 ms, ours 11-16, the GPU's queue ~10. "draw
  hooks:" (each site's floor ~0.08 = its two rdtsc): WeBefore 1.0-3.2, SsBeforeGameDraw 0.6-3.8 (0.6-0.8 with the
  shadows off: only "is this the sun shadow map?"), GameLightSkip 0.5-1.4, SeasonLeafAfterDraw 0.5-1.0, VgBefore
  0.3-0.6, GrassEarly 0.1-0.7, GrassAfterDraw 0.2-0.5, HlScaleBegin 0.2-0.36, SkyReflBefore up to 0.46.
- g_rtGen: a number for the immediate context's bound targets (hooks: OMSetRenderTargets 33, ...AndUnorderedAccessViews
  34, ClearState 110; + ExecuteCommandList, Present). DrawDsv and MainTarget ask Direct3D once per number (were: once a
  draw); GrassEarly's "still the G-buffer" and GrassDbgAfter too.
- PsRec: per pixel shader what it is among the game's lights (game lamp type, light kind, object light, halo / beam),
  one hash slot, remade when a table grew: GameLampOf / LightKindOf / ObjLightOf / LampFxOf read it (were linear
  scans a draw). PsBackNote once a frame per run of one shader. GrassTerrOf: the last shader's answer kept.
- VgBefore: the vertex shader from DrawVs' cache (DrawVsPtr). SeasonLeafAfterDraw: the view tested first.
- Next: WeBefore (the user's 385 world edits keep it on for every draw), the sun-shadow casters with shadows on.
- Not verified in game yet.

## 2.2.0-dev.152 (2026-11-10) — optimisation, step 1: the auto lamps' stall, MainTarget once a draw, hook timers

- Review (TODO.md "Optimisation review"): the log's "cpu:" line: our code round the game's ~9500 draws 7.5 ms of a
  17 ms frame; ~4 ms of it in ~40 small per-draw checks never timed apart.
- AutoHasLamps walked all 5300 lamps for each of up to 96 posts every 8th frame: now a grid of the tied lamps' posts
  (4 m cells, g_objGridHead) + the lamps' own grid for object templates; both made at AutoPresent's start and after a
  lamp is put (g_autoGridOld).
- MainTarget(): asked once a draw (g_mtSeq, as DrawVs / DrawDsv), not by each of its 14 callers.
- "draw hooks:" log line every 10 s: each per-draw hook timed on every 16th draw (HKT, x 16), the dearest first: to
  pick what to rebuild next (the view's kind per target change, a record per pixel shader). Temporary: its cost is
  small but not zero; to be taken out when the work is done.
- Not verified in game yet.

## 2.2.0-dev.151 (2026-11-10) — lamp editor: turn / tilt rings, arrows along a shaped lamp's sides

- A shaped (cone / width / height) selected lamp gets two rings (radius 0.9 x the arrows): 15 turn (level, about the
  vertical: aimYaw), 16 tilt (upright through its facing, about U: aimPitch, clamped +-90). LampRingPoint /
  LampRingAngle on the CPU (hover within 7 px, after the handles; drag by the angle gone round on the ring's plane),
  drawn in PS_Editor (yellow / magenta, white while held). Roll is not a lamp parameter (U comes from the yaw).
- A lamp with a width / height: the move arrows along U (red), -aim (green) and V (blue) on both sides.
- PS_Editor checked with fxc ps_4_0 (kCloudCommon + NewLook.hlsl): compiles.

## 2.2.0-dev.150 (2026-11-10) — template sets nested, names edited in place

- Names (template and group) start as they are when renamed; a new template's name starts as the name typed last.
- Ctrl+H: one name's templates = a set row (closed: name, lamps, count); the set holding the cursor opens with its
  templates numbered under it (as the menu's groups). I/O move template by template; Ctrl/Shift+I/O to the set
  before/after; Shift+K/L the whole set's group; Shift+Enter the whole set's lamps selected.
- Ctrl+U now also sets its lamps on the map (all but place/aim). The user's "lamps without a group": the files show
  every template with its group; gas_station_logo2 had 4 lamps in group 14 and 4 in 15 (its group changed after the
  first were put: Ctrl+U changed the template only). No code fault found.
- menu.inc held two double-encoded glyphs (U+25A6, U+25CF as UTF-8 read as cp1252, since before dev.143): fixed.

## 2.2.0-dev.149 (2026-11-10) — template sets, group / settings edit, 64 templates

- User confirmed dev.148: a re-made bridge-head template put lamps on all its heads.
- Templates of one name = a set: Ctrl+H list sorted by name (then as made), "name #k" when the set has more than
  one, 22 rows round the cursor. An object template (Shift+H on an untied lamp) is always new (never replaces);
  post templates still replace on the same mesh. Several templates on one mesh all placed (AutoPresent loops them).
- List keys: K/L or Left/Right = its lamps' group (template + its lamps on the map, none..last); Ctrl+U = the
  selected lamp's colour/group/cone/shape/glow/channel/breakable/fit into the template (not place/aim).
- kTplMax 64 (was 16): g_tpl, look/why/seen arrays, lamp file "T" index.

## 2.2.0-dev.148 (2026-11-10) — a template's lamps on every alike piece of the object

- dev.147 log: template_7 (bridge lamp head, mesh 735/0/0 stride 24, constants b1+0, matrix layout 4) made; its
  object read 850+ times "had lamps": the lamp heads are one mesh with one matrix, one object -> one lamp only.
- After TplMakeWe the object's mesh is read into pieces (WeMeshOf/WeMeshWork as Ctrl+J MMB, live while the job runs):
  the piece nearest the first lamp (<= 1.5 m) and every piece of the same box size (2 cm / 3 %) -> T.rep[] (box-centre
  differences, object units, max 32); saved after "& lay stat nrep ...". AutoPlaceStatic puts the lamps on each copy
  (a copy with a lamp within 1 m of its first spot is skipped). Pieces turned 90 deg only counted in the log.
- Existing template_7 has no copies saved: made again with Shift+H.

## 2.2.0-dev.147 (2026-11-10) — knocked posts: car-in-post rule; templates picked from the lamp editor

- dev.146 log: "flag watch" on posts flagged 0x800 (flags 01010c00): 0 words changed in 2 s, also for lamp 484 the car
  really knocked: for this kind the instance we tie to is never updated by a hit (the falling post is another object).
  Flags appeared one after another along the road as the user drove through posts -> 0x800 is a real hit there.
- Lamp 2616 (the screenshot): car touched 18:16:14, out 18:33 — the car path needed the camera > glNear + 6 m (20 m).
- Fix: GlCarHitTick also checks tied lamps (any glHits): its post inside the car box + 0.25 m (height -2.5..+1.5 m)
  = glCarDeep: out at once, back only when the game draws its lamp again (>= 4 s later) or the post is read standing
  unflagged. Flag newly set with the player's car within 8 m = knocked (propFlagCar); logged with the car distance (40).
- Lamp editor Shift+H on an UNTIED lamp: world-editor pick under the pointer (g_weLampPick, Ctrl+J closed; keys/copies
  live while it runs), then TplMakeWe. Lamp to object origin limit 600 m (was 60: a bridge piece 170 m off its origin).

## 2.2.0-dev.146 (2026-11-10) — lamp templates from any Ctrl+J object

- The user: lamp heads on walls/bridges (many over the map) can be picked in Ctrl+J with MMB but could not be tied
  or made a template. The world editor's pick now keeps its draw (index count/start/base, stride, kind) and where its
  matrix is (VS slot, offset, layout 1/2/4) in g_tplWe.
- Lamp editor Shift+H with an UNTIED lamp selected and a Ctrl+J pick within 60 m: template of that mesh, the lamp and
  untied lamps within 3 m (max 4) in the object's axes (divided by |axis|^2: scaled objects work). File: "& lay stat"
  before the name. stat templates: lamps placed untied (no prop search, no knock), an object gets none if any lamp is
  within 1 m of its first lamp's spot; transposed matrices turned to rows at read-back.
- Not verified in game yet.

## 2.2.0-dev.145 (2026-11-10) — knocked post lying on the road, its lamp lit

- Log (dev.144): a real hit sets flag 0x800 first, the post moves 40-180 ms later (lamps 5279, 2349). The post at
  -533.1 30.0 -696.1 got the flag and was never seen moving ("flagged hit but standing ... kept lit"), no further
  line: most likely the game took that instance out, and the lamp went silently LIT -> SEARCH, staying lit.
- Fix: a post seen flagged whose instance then goes = knocked (out, flicker), relit when found standing again.
  Flag + the player's car inside the post's box this second = knocked at once.
- Diagnostics: "flag watch" dumps changed words of a flagged post's instance 2 s later (8 a session); an unflagged
  lit post's instance going within 60 m is logged (30). Probe NaN accepted fixed.

## 2.2.0-dev.144 (2026-11-10)
- Lamp map page (tools\lampmap.html, new): every map lamp top-down (kind / group / own colour, filters, coverage grid,
  find by number), a map picture under it (pairs of points, least-squares similarity; manual fitting: move, scale,
  turn, stretch, mirror; "remember" folds it into one image->world affine). The user's Fairhaven fitting is built in
  (DEF_FIX, picture 2200 x 1400), copy in tools\lampmap_settings.json.
- Map link (MapLink, 494, "Lamp map page link", Street lamps, on): maplink.inc, a read-only HTTP server on
  127.0.0.1:27060 (own thread, select / accept, off = the port let go). GET /pos (camera, its forward, the player's
  car and its forward, the lamps file's write time, count, version; refreshed 10 x a second at Present), /lamps,
  /presets, /templates, and the page itself: / and /lampmap.html, /lampmap_bg.png|jpg|webp, /lampmap_settings.json
  (scripts\NewLook_<name>, else _NFSLight\tools\<name>). CORS open + the private network preflight.
- Why it serves the page: Claude's browser blocks a local / data: page's requests to 127.0.0.1
  (ERR_BLOCKED_BY_CLIENT) but opens http://127.0.0.1:27060/ as an address; there the page reads its own origin, and
  its storage works (a data: page has none). Tested with a mock server: 5230 lamps, groups, templates loaded, the
  arrows drawn. The game's own server not run yet.
- The page: white arrow = the camera, red = the car; "ко мне", "следовать за мной"; the lamps reloaded when the mod
  saves them (lampsTime changes).

## 2.2.0-dev.143 (2026-11-10)
- One block's posts never found in the game's memory (the user: lamps there must be tied to their post and go out
  only when it is really hit). Likely cause: the search queue holds 256 requests; every tied lamp within 300 m asked
  every 2 s in index order, all in step (propNext set even when the request was dropped): with 1508 template lamps the
  same first 256 by index (many far, never found) went every time, the rest never. Now PropTick sorts the lamps due by
  distance to the camera and asks nearest first; a dropped one asks again in 0.3 s. A post within 80 m not found:
  the whole-memory scan every 15 s (the gap no longer grows to 2 min while one is near: a block streamed in may have
  its props in an allocation not known yet).
- Log every 15 s: "props: tied lamps with their post found N, looked for M (K within 80 m); asked, put off; whole
  scans, pools". Probe: a tied lamp within 30 m still not found 25 s on, after a whole scan: every place within 0.1 m
  of its post logged ("props: probe lamp N: ..." with position offset, flags, standing / loose), 6 a session.
- (`near` is a Windows macro: the field is isNear.)

## 2.2.0-dev.142 (2026-11-10)
- Lamps still out in one block (the user; lamp 1549, template street_lamp_warm, its post not found in memory).
  dev.141's log: 9 outs, all tied with the post not found, 21 .. 23 m from the camera; the game seen drawing them from
  22 .. 25 m at the nearest: it stops (as we read it) at that range every time, so glNear - 2 let them out right
  there. Now only beyond glNear + 6 m (in view and car-touch paths). 5 of the 9 were "the car touched its post" with the
  DroneCam ~20 m behind: brushing the kerb-side posts; those now wait for the camera to be far enough too.
- Open: why this block's posts are not found in the game's memory (others are).

## 2.2.0-dev.141 (2026-11-10)
- Lamps out driving up to them (the user, another place). dev.140's log: 13 lamps "out" by the game-lamp path
  (GlKnockStep), 9 .. 23 m from the camera, "in view" (2 "the car touched its post"), the game seen drawing them up to
  350 .. 470 m: near, the game's light for them is not read as drawn. Now (1) a tied lamp whose post is found standing
  in the game's memory ignores the game-lamp path (the prop decides); (2) the rest go out only where the game was seen
  drawing them: not nearer than MapLamp.glNear (the nearest it was drawn from, new) - 2 m, car-touch path too. The
  log line gives "drew it from N to F m" and tied / not tied.
- World editor (Ctrl+J): a piece's baked light (middle button, then , .) now works: WeSplitDraw sets g_wePartNow for
  each run group, WeBakedK takes the piece's own factor over the model's. Before, it was saved but ignored ("works on
  the whole object only").

## 2.2.0-dev.140 (2026-11-10)
- Knocked-down lamps cost nothing and give no light (the user). Before, in the lamp editor a knocked lamp stayed in the
  lamp list at 3 % (light, shadow map, glow still drawn), and with "falls with the post" a knocked lamp stayed lit
  where the post lay (the far lamps too). Now a knocked lamp (prop knocked / gone, or the game's lamp there gone) is
  never sent; in the lamp editor its dot only, from a separate list (LampCB.dead[32], misc3.w its count; PS_Editor,
  darker than a lit lamp's dot), within "Lamps drawn up to". It can still be picked (the pick reads the map). "falls
  with the post" now only moves that dot with the post.

## 2.2.0-dev.139 (2026-11-10)
- False knock-outs driving past, again (the user). dev.138's log: lamps 4801 and 4799 "knocked down" with their posts
  not moved (0.00 m), upright (up 1.000 / 0.998), flags 01010c00, the car 11 m off: the game sets the hit bit 0x800 when
  its physics wakes a prop near the car, not only on a knock. Knocked now = moved 0.3 m or tipped past 14 degrees
  (up < 0.97), exact and by-matrix props alike; a flagged post still standing is logged ("flagged hit by the game but
  standing: kept lit", the first 20 posts).

## 2.2.0-dev.138 (2026-11-10)
- Static lamp shadows' history removed (no gain, dev.136): no bit 22, PS_LampsH / PS_LampsBH not compiled (72 shaders), LampGroupStatic (474) and LampStaticRefresh (475) out of the menu, its bench test out. Per-lamp / group "static" values stay in the files, unused.
- Mod off (Y) and the game's baked light not back (the user; settings: RoadBaked 0, GameRoadLamps / GameWallLamps / GameNearLights / GameLampHalos 0). Every path read is gated by g_enabled; not found by reading. Log for 3 s after Y off, each second: "mod off: ..." what of ours still acts (each skip, world-editor hidden objects, swapped constants, black lightmap). SkyReflAfter / AiAfter now also run when only their texture was swapped.
- Lamps out driving past (the user, again). Prop path: an instance moved but standing still, upright, no hit flag = the game reused its memory for another prop: not a knock, looked for again (logged "its prop's memory now holds another"). Knock log with moved / up / flags / camera distance. Game-lamp path (GlKnockStep): "lamps: lamp N out (...)" with the reason.

## 2.2.0-dev.137 (2026-11-10)
- Night lamp profile (dev.136, 11:39): "static shadows redone every frame" saves +0.01 +-0.06 ours, +0.04 +-0.09 frame: the static history gains nothing measurable (the soft map visibility is not the lamp pass's cost). Kept for now; a candidate to drop (PS_LampsH, the 4th target) - TODO.
- Lamp editor, connect mode (Shift+N): a quiet pick every 0.5 s under the cross (no log, no scan) shows on the object tools' line: the mesh's index count, stride, start, base, how many drawn, and the template it matches (or "another copy" / none). A click during a hover pick waits for it.

## 2.2.0-dev.136 (2026-11-10)
- Double park lamps by the river: the user's pick (11:29) is a DrawIndexed of 481 indices (start 0, base 0, stride 24), 33 draws a frame; the template double_park_lamps is 1731 indices. Another mesh (not a copy: dev.135's look check could not take it), so it needs its own template (tie lamps on one post, Shift+H).
- objtools: a click during the 3-minute research watch ends it (it blocked the next pick: "busy").
- Bench test: "lamps: static shadows redone every frame (no history)" (LampStaticRefresh 475 -> 1), night. Before only an FPS look (dev.81: no change).

## 2.2.0-dev.135 (2026-11-10) - template posts in another mesh copy; why a post gets no lamps
- The user (again): a park's double lamps get no lamps (shots 66/67; the riverside park). The log: double_park_lamps
  drawn 11-33 a sampled frame, so its exact mesh is seen; dev.115's other suspect: the same post's mesh in another
  streamed copy (its start / base differ), never matched (TplMatch wanted all of indexCount, start, base, stride).
- TplMatch: a draw with the template's index count and stride but another start / base is taken as the template's when
  its VS, PS and first PS texture's size and format are the template's own draws' (learnt from the first exact one,
  logged "template X's look"). Logged every ~30 s: each copy (start, base, draws, taken or NOT, the camera then) and
  per template: placed / had lamps / tilted (least upright) / waiting still.
- Upright from 0.995 (5.7 deg) to 0.985 (10 deg): a post on a slope may lean. Untested; if still none, the log says why.

## 2.2.0-dev.134 (2026-11-10) - the geometry shader undone: slower
- dev.133 grass profile: per corner (the old way) 0.27-0.32 ms CHEAPER than once a blade + gsBlade (the blades
  1.55). Points of 7-32 a tiny instance through a GS cost more on the RTX 3080 than the repeated corner work. Back to
  dev.132's grass.inc (vsBlade 727 instructions; the GS version kept as grass.inc.v2.2.0-dev.133-gs.bak), test 23 out.
- Same profile: the whole-clump lawn check (dev.131) now -0.20 without it: it helps here; near ring 1.16 of 1.55;
  pixels 0.68; far clumps 16 blades -0.36.

## 2.2.0-dev.133 (2026-11-10) - the grass blades once each: a geometry shader makes their corners
- dev.132 grass profile (a lawn-rich place): blades 2.08 ms; pixels off -0.72 (so the vertices ~1.35); first ring only
  -0.94; far 16 blades -0.18; dev.131's clump check ~0 (keep, harmless); dev.129's merge ~0. Relief 0.94 in the sun
  pass (its sun part 0.62): later.
- vsBlade split: BladeCore (all a blade's own values: the map, the feet's test, colours, lean, the trail, the car)
  and BladeVtx (a corner). vsBladeP once a blade (points, DrawInstanced nb x tiles*64 via oDrawInstanced), gsBlade
  [maxvertexcount 5] its strip (5 near, 3 far). ~730 + ~330 instructions a near blade (was 5 x ~730), far 3 x -> once.
  vsBlade kept for PerfTest 23 (per corner, indexed). GS cb slot 0 saved and restored; the GS unset after the blades.

## 2.2.0-dev.132 (2026-11-10) - the pass profile by part; the tyres' trail in the grass
- ProfileOnly (491, menu group 0, advanced): Ctrl+Shift+B runs only one section's items (PpSec; the PerfTest items
  named "grass..." -> S_MAT, "reflections..." -> S_REFL) or 15 the grass's alone (names starting "grass"); the mod's
  window always. ProfileScenes (492): both / day / night. (The full one took 5-6 min.)
- GrassTrail (493, 60 s, 0 off): a trail map 512^2 x 0.25 m RGBA32F round the camera (moved in 8 m steps, as the
  season's swept map): x the press, yz the push way x press, w the ground height x press (filtered means stay right).
  psTrail each frame: fades by dt / GrassTrail, stamps the player's car's tyre strips (1, +-0.8 m, 0.28 wide) and
  the body between (0.35), stretched over its travel this frame. vsBlade: flat along the push while press > 0.6, then
  rising (smoothstep); not where the trail's height is 2 m off the blade's. GrassF cb 16 -> 20 registers (TR0..3).
  vsBlade 17 temps, 727 instr. Untested in game.

## 2.2.0-dev.131 (2026-11-10) - the grass: a whole clump dropped where the map has no lawn
- dev.130 bench (day 68 / night 55 FPS; AO, car lights, rain, wind, colour, weather, air off): grass 1.32: the blades
  1.20 (map 0.19, copies 0.11, depth + clearing 0.10: the merge saved ~0.05, noise); "first ring only" -0.8: the far
  rings (32 one-triangle blades a clump) are two thirds of it. Reflections 2.96: rays 1.27 = march ~0.6 + setup ~0.65
  (no-march test); 16 steps: -0.05 day / -0.19 night; edge fix free (keep); 50 % size -1.22.
- vsBlade did a clump's lawn search per blade per vertex (32 x 3 a far clump: up to ~6 map loads to find no lawn). Now
  one filtered read of the map's level 4 at the clump drops it first (the mips are means: none there, none finer).
  vsBlade 17 temps.
- Tests: 20 the blades' pixel shader off (the vertices alone), 21 no clump check (as before), 22 far clumps 16 blades.

## 2.2.0-dev.130 (2026-11-10) - the reflections: tests that split the rays' cost; the view list scrolls
- The user's views 46/47: dry paving with leaves is traced everywhere (green no hit / yellow hit: the dry gloss
  reflects, wanted), but the march stops early there (dim blue: off the screen in a few steps); in the rain the far
  road's hits take all 28 (red). So the dry cost is the per-pixel setup (Wetness, PaintAt, ...), not the steps.
- Bench tests: PerfTest 18 no march (the setup alone), 19 16 steps (4 groups); "no edge fix" (SsrEdges 257 off).
  PS_SSR still 42 temps.
- The view list: a window of g_menuWin rows round the chosen one, "^ / v N more", its group line repeated (42 and
  the traffic group were cut off the text's bottom).

## 2.2.0-dev.129 (2026-11-10) - the grass: timed in parts; its depth and the clearing in one pass
- Grass 1.33 ms (most 5.2) by the dev.127 bench. Its pass, untimed inside but the map: copies (the feet's depth, the
  mask RG32F 5120x1440 = 59 MB), the blades, then two full-size passes each reading both masks (2 x 118 MB): the
  blades' depth into the depth read (GrassDepthPass) and the picture under them cleared (psClear).
- PR_GCOPY, PR_GBLADE, PR_GOUT; the bench's leaves: grass: the map / copies / the blades / depth out + clearing / the
  rest (kPpLeafMax 40).
- GrassDepthPass(scene): one pass "both" (SV_Target0 = 0 and SV_Depth, psClear's test) when the picture is the mask's
  size; logged "grass: the clearing in the depth's pass". PerfTest 16: apart, as before; 17: the first ring only.
  Bench tests for both.

## 2.2.0-dev.128 (2026-11-10) - the view list: the new views in it, with marks
- The user: views 46/47 not in the list (the U list is kViewList, not kViews). Added 44, 45 (light), 46, 47
  (reflections), and the cars' 39-41 (left out since 1.98c, group "cars"). ViewItem.dev: a view's mark as the
  settings' (star new to the player, the dot by age).
- Bench dev.127 (AIR off): reflections day 2.82 ms ours (rays 1.45, smoothing 0.52, onto the frame 0.84, panorama
  0.02); at 50 % size -1.2 .. 1.4 ms the frame; rays over 2 frames -0.45; reach 100 m nothing; the share day +0.25
  frame (+-0.09), night noise (-0.12 +-0.15).

## 2.2.0-dev.127 (2026-11-10) - reflections: the share, timers, views, bench tests
- Full bench dev.126 (all sections but WEATHER): day 51 FPS (the game 146), the mod 12.7 ms; night 45 (127), 14.3 ms.
  Reflections ~3.2 ms (rays + blur 1.9, onto the frame 0.9, snapshot 0.35); the user's ReflectionScale = 100: the
  rays at the full 5120 x 1440.
- The share: at 100 % (SsrApplyOne, no checkerboard) PS_SSR writes the wetness as the apply needs it (wet, puddle,
  standing water, covered | the wet gloss, the lawns, made) into 2 RGBA8 targets (g_ssrS, t114/t115, P39.w & 64);
  SsrApplyAt takes them and skips Wetness / OnCarWet / SoftGround (~880 instructions a pixel); where PS_SSR stopped
  first (its SsrNone is stricter: DryChar) the apply works it out as before. PerfTest 15: off (bench test). The
  share's values as out parameters written where made (held through the march as float4s: 41 -> 44 registers;
  now 42).
- g_ssrHit (R32 x 4, 118 MB at 5120 x 1440) made only when the sharp detail is used (below 100 %): it was always made.
- Timers: PR_SPANO (sky panorama), PR_SRAY (rays + checker fill), PR_SBLUR (smoothing + history), PR_SSHARP (sharp
  detail); bench leaves "refl: ..." (6).
- Views 46 (what each ray pixel did: dark blue skipped early, teal dry, green no hit, yellow hit, grey too far) and 47
  (the march's steps, blue few .. red all 28, dim no hit), through PS_SSRDbg (in PS_SSR they took 2 registers); the
  blur passes them raw, the apply shows them. Views 44, 45 (PS_Sun's deck views since dev.112) named; kViewCount 48.
- Bench tests: at 50 % size, rays over 2 frames, rays reach 100 m, the sharp detail on, the apply works the wetness out
  again (PerfTest 15).

## 2.2.0-dev.126 (2026-11-10) - the glow's tiles by its own radius
- Bench dev.125 (night): the full-size lamps apart: sun 1.70 -> 0.88 + the new pass 1.07; the test "in the sun pass,
  as before" -1.37 ms the frame (+-0.22). LampGlowEvery 2: the glow pass 0.44 -> 0.24. 85 FPS by the GPU.
- The user: the glow round a lamp in a box (straight edges). PS_Tiles' glow set (tiles E/F) tested each lamp's light
  radius (LampX.y), LampGlow lights the air out to the Lamps' radius (P8.z, or the lamp's own glow radius, never
  more): a lamp with a smaller light radius had its glow cut at its tiles. Now max(its radius, P8.z). Unconfirmed
  that this was the box (LampGlowEvery 1 to rule out the carry).

## 2.2.0-dev.125 (2026-11-09) - the lamps out of the sun shader; the glow every N frames
- PS_Sun's lamp code (the split's rest, the strongest lamp whole with its soft shadow, LampShade for the pixels with no
  texel of their surface) moved into LampSurfAt; two full-size passes run it before the sun pass into g_lampFull
  (RGBA16F, t111: light, the strongest's index + 1): PS_LampFull (27 temps; discards the pixels needing every lamp) and
  PS_LampFullAll (59; only those). PS_Sun SUN_LEAN 1 reads t111: 81 -> 48 temps (as SUN_LEAN 2). Without them this
  frame (no lamp pass, a debug view, PerfTest 14) the whole PS_Sun (part 0, as before). Timer PR_LFULL, bench leaf
  "lamps: at full size (before the sun)", test "test: lamps at full size in the sun pass, as before dev.125".
- LampGlowEvery (490, "Lamp glow: made every N frames", default 2): the map lamps' glow (static: car lights never had
  glow) made every N frames into g_glowKeep with a copy of that frame's camera record (g_glowCam); PS_GlowWarp (14
  temps) each frame finds every pixel's ray point in the kept glow's camera, reads it by GlowAtT's log-distance
  weights, adds the headlights' beam (dynamic: every frame) into g_lampGQ as before. 1 = every frame, as before.
- Not yet seen in game.

## 2.2.0-dev.124 (2026-11-09) - the quarter glow target
- Bench dev.123 (night): the split saved what the lite test did: light pass 4.15 -> 2.59 ms; "one pass" test -1.68 in
  the pass, -1.30 the frame. 84 FPS by the GPU (was ~70). Picture unchanged (the user).
- Quarter lamp size: the glow pass drew lw x lh (dev.114: the glow stays a quarter) into g_lampGQ made at half that:
  only the screen's top-left quarter landed, GlowAt stretched it over the screen: the haze and its post shadows slid
  apart from the view, in big blocks (the user, dev.121 screenshots too). EnsureLampLT(w, h, glowFull) makes it lw x lh.

## 2.2.0-dev.123 (2026-11-09) - the lamp pass in two
- Bench dev.122 (night): the lite shader (soft shadows compiled out) made the light pass 1.58 ms cheaper; the same work
  skipped at run time (test 7) only 0.03. The cost is the shader's size (68 temps, 3362 instr), not its work.
- Split sizes (half / quarter) now run two shaders: PS_LampsA (62 temps, 1545 instr) walks every lamp, the rest's hard
  shadows, and leaves the 4 strongest as index (+512 screen ray, negative = the pixel's strongest) + light in 4 more
  RGBA16F targets (g_lampD, made lazily: EnsureLampSplit); PS_LampsB / PS_LampsBH (49 / 53 temps) do only those 4's
  soft shadows (+ static history), add their light, write the strongest's shadow into b.z. Same picture.
- Bench test "test: lamps: one pass, as before dev.123" (PerfTest 13). PerfTest 12 (lite) also runs one pass.
- Not yet seen in game.

## 2.2.0-dev.122 (2026-11-09): the lamp editor by tiles; a lite lamp shader test; the Language label
- dev.121 bench (night): lamps: the light pass 3.62 ms (its map shadows ~1.5), glow pass 0.47, far lamps 0.28; sun
  1.34, air 0.84. No runtime test takes the pass's ~2.1 ms base. DXBC: PS_Lamps 68 temps / 3362 instr, PS_LampsH 71,
  a compiled-out lite one 64 / 1653: the registers are the tile loop's. Depth bins: +0.25 +-0.14 (not saving): off by
  default now, PerfTest 11 turns them on.
- PS_LampsLite (PerfTest 12, bench "test: lamps: lite shader"): LampShadeX(..., lite) with lite a literal: the 4
  strongest the map's hard shadow, no soft search, no screen ray, compiled out. To see if the size alone costs.
- The user: the lamp editor (view 24) 70 -> 45 FPS. PS_Editor read all 256 lamps in every pixel at 5120x1440 (~2
  billion reads a frame). Now its tile's lamps (t31 / t32 bound when the tiles were made this frame; else all, as
  before: by day with no lamps lit).
- The menu's "Language / Язык" was mojibake in the source (cp1251 read of UTF-8): fixed.

## 2.2.0-dev.121 (2026-11-09): the glow's upscale without blocks; the lamps' timer in parts
- The user (quarter lamp res for tuning): the glow / haze in 4 x 4 blocks along every edge (trees, posts against the
  haze). GlowAt used LampTexAtS: depth tolerance 1.5 % of the distance, else the nearest texel's value. Now its own:
  weights by the ratio of the distances (log2), relative to the best match among the 4 texels (x 1/64 at 2x, ~0.56 at
  10 %), x bilinear (+0.02): smooth, never a hard switch. Half res gets it too.
- dev.120 bench (night): depth bins in the tiles: +0.02 +-0.04 (nothing); lamps 4.65 as before. The tests explain
  ~2.4 of them by nothing (no specular, no screen ray, no hard map shadows, fewer lamps a tile: ~0). PR_LAMPS now in
  parts: PR_LPASS (PS_Lamps), PR_LFAR (FarDraw), PR_LGLOW (PS_LampGlow), the rest; the bench's leaves likewise.

## 2.2.0-dev.120 (2026-11-09): lamps: depth bins in the tiles; the loop reads less; two settings out
- Lamp tiles (2.5D culling): PS_TileZ also marks which of 32 log depth bins (0.5 .. 1000 m) hold a surface (packed
  in z / w as floats); PS_Tiles keeps a lamp in a tile's surface set only if its light sphere's [d - R, d + R] meets
  an occupied bin (besides the tile's min / max). A tile with a post in front and the street's end behind no longer
  lists every lamp between. Test: PerfTest 11 = without ("test: lamps: no depth bins in the tiles (off: costs)").
- LampShade's loop: a lamp's place, radius and shape first (LampP, LampX, LampA; LampD only for a shape), its colour
  and aim only when the point is in its range (were 5 reads for every lamp of the tile).
- 488 LampShadowReuse, 489 LampSoftShadows out of the menu and the bench, held at 0 / 4 (the bench: +0.04 +-0.09;
  the user: coarser shadows, no gain).
- Unverified: the saving (bench at night).

## 2.2.0-dev.119 (2026-11-09): marks: big red dot, a full square; LampShadowReuse off
- The user: the experimental marks did not read as squares (U+25AA too small): now U+25A0. The last build's (age 1,
  red) a big dot U+25CF, older the small bullet.
- dev.118 bench (5120x1440, only STREET LAMPS on): day: ours 0.02 ms, the mod 0.71 +-0.18 (CPU-bound; was ~1.6: the
  idle passes skipped). Night: lamps 4.63 (map shadows ~1.6, glow ~1.3 with the air's 0.6, the rest the per-pixel
  lamp loop ~2.3), sun 1.40, air 0.83. "2 soft shadows a pixel": +0.04 +-0.09 (nothing). LampShadowReuse: the user saw
  coarser shadows and no gain: off by default, experimental (kExpParams).

## 2.2.0-dev.118 (2026-11-09): the crash at the menu's first draw (dev.117)
- The user: the game crashes. Not the address space: 0xc0000409 (/GS stack cookie) in NewLook.asi at the overlay's
  first draw, every start. Dump: %LOCALAPPDATA%\CrashDumps\NFS13.exe.<pid>.dmp; read with a small minidump parser
  (scratchpad mdstack.py: the exception, the ebp chain, the stack's text) against a /MAP build of the same source:
  BuildMenu's own cookie check failed, its saved ebp overwritten by the profile text ("...wet gloss 0.00 grass map").
- Cause: ProfText wrote unbounded into BuildMenu's pt[512]; the text is ~750 chars since dev.114 (two more timers:
  rain fx, lens). dev.114-116 overwrote other locals by luck; dev.117's bigger frame put the cookie there.
- Fix: ProfText(p, cap) bounded (_vsnprintf), the buffers 2048 (the menu's and the log's, was 768).

## 2.2.0-dev.117 (2026-11-09): the menu's marks by version
- The user: too many green dots, all alike; wanted them by version, a colour step each build. menu.inc kParamVer
  { p, dev, c } (the versions recovered from the table's comments and MODLOG's first mentions), MarkOf:
  - a white star: added after the build the menu was last opened in (ini [NewLookMenu] SeenDev, default 115);
  - a dot by age in builds: red 1, orange 2-3, yellow 5, green 8-10, cyan 11-14, blue 17, violet 20-25, grey older;
  - a ring: changed then (44 LampResolution, dev.114); a small square, orange-yellow: experimental (kExpParams);
  - a section's name: its newest setting's mark; the help line: "new in dev.N" / "changed in dev.N";
  - the legend under the title with the colours' dev numbers. Marks drawn one cell wide (f 3, centred).
  - MLine: 20 segments (were 10).

## 2.2.0-dev.116 (2026-11-09): passes off with their sections; the lamps' shadows cheaper
- The user: with every section off ~90 FPS, not 120. Passes now skipped when nothing in them is on:
  - PS_Half (AO, sky occlusion, contact shadows, shafts, bounce, a debug view all off): its target cleared to 1
    (HalfFetch reads "open, lit"), P5.w kept 1 (else the sun pass works AO / contact out at full size); its blur too.
  - The full-size sun draw when STREET LAMPS is the only sun-pass section on and no lamp is lit (by day): the pass
    itself still runs (day / night, the camera record, SaveAir) - SecSunOnlyLamps in sections.inc.
  - PS_Air with AIR and WEATHER off and no lamps' glow.
  - GrassDraw (the lawns' map, ~0.3 ms) with no blades and REFLECTIONS, WET, RAIN, WIND off and no season.
- The lamps (the user: x2 wanted): two new settings in STREET LAMPS, under "Lamp full detail up to, m":
  - 488 LampShadowReuse "Lamps: reuse half-res shadow" (1): the sun pass's strongest lamp takes the lamp pass's shadow
    (bb.z) where the 4 texels round it are its, of this surface (Cf > 0.5) and agree within 0.03 (all lit / all in
    shadow); only the penumbra's edges get LampShadowAt again (was ~0.96 ms at LampDetailDist 120).
  - 489 LampSoftShadows "Lamps: soft shadows per pixel" (4): of the 4 strongest, the N strongest get the soft search,
    the others the map's hard one (2 filtered taps) + the screen ray as before; a hard one is not kept in the static
    history as the soft. Bench: "lamps: half-res shadow reused (off: costs)", "lamps: 2 soft shadows a pixel".
- Unverified in game: the saving of each (bench at night and by day with only STREET LAMPS on).

## 2.2.0-dev.115 (2026-11-09): templates reach every post; half-res lamps on thin edges
- The user: a park double-lamp template places lamps on some posts, never on others. AutoAfterDraw copied the first 96
  template draws of each 8th frame, always the same ones (the common street lamps first): the later posts were never
  read. Now a window over the frame's template draws, moved by 96 each sampled frame; the log counts each template's
  draws ("auto lamps: template draws seen"). Unconfirmed (another cause: the posts drawn from another mesh copy: a
  template's count 0 there would show it).
- The user (half res fine, quarter: the glow blocky, the light poor): bright thin things shimmer in half-size blocks.
  LampRestAt's confidence took the plane only: an edge's texels on its plane but facing elsewhere lent their light.
  Now x the normal's match (saturate(wn^4 x 3)): such pixels get the full-size fallback (all lamps there).
- dev.114 profile (night, lamps only, half): lamps 5.55 ms: their map shadows 2.64 (the lamp pass 2.0, the sun pass's
  strongest lamp at full size 0.96; LampDetailDist set to 120 by the user, default 60), the glow 1.2.

## 2.2.0-dev.114 (2026-11-09): the paint mask without reflections; lamps at a quarter; rain timed
- The user found the wall's light rectangle: "Cars: keep their sky light under a thick deck" (CarOvercast, 480). With the
  reflections off the paint mask was not drawn (PaintAfterDraw returned) and the shader fell back to the cars' boxes
  (2.9 x 8.7 m): a wall in front of the car inside the box kept the clear sky's light. The mask now also for
  CarOvercast > 0 (the finish / matte parts still only with the reflections). (So dev.111/112's guesses were not it.)
- Lamps cost: the log at 5120x1440, night, only lamps (+ rain): lamps 8 ms (61 used), "air" 4.2 ms of which the air
  itself 0.95. The air pass's rain falling, trails, smoke, plates, paths and the lens drops were untimed: now timed
  apart ("rain, trails, smoke (in air)", "lens drops (in air)").
- LampResolution 0..2: 2 = a quarter each way (1/16 of the pixels; the pixel's strongest lamp is still the sun pass's
  at full size, the rest come up depth- and normal-aware by LampRestAt; the glow stays at a quarter). Expected: the
  lamps' pass ~3-4x cheaper. Green dot on it. The pass profile: a quarter is measured against half. Untested.

## 2.2.0-dev.113 (2026-11-09): drops kept at speed
- The user: driving fast the drops vanish for a moment and start anew, so they are seen only on the front. The log:
  "drops cleared" 12-26 times in 15 s. Cause: the teleport test (|vx| + |vz| >= 120 m/s on one step); the car's matrix
  is read back late and a step now and then holds 2-3 frames' travel: at 200+ km/h a "jump". Now: a jump only over
  150 m/s + 3x the smoothed speed and 8 m (logged "the car jumped"); a step over 1.7x the speed + 10 is left out of the
  speed (no inertia spike for the drops). Untested in game.

## 2.2.0-dev.112 (2026-11-09): drops cling (CarDropsGrip); no lit facets under a rainy sky
- dev.111 at the user: the patch stays (a new Shift+U at (1053, 28, -323), 18:15, rain: a stone bench wall, one flat
  facet ~3x the next in linear light, sharp vertical edges). Not the AO this time (0.82 vs 0.98 only); 05 (the game's
  light without its sun) the same on both. Likely: the overcast ratio fA (the deck's sky light / the game's clear-sky
  cube in the normal's direction) clamped at 0.2: a facet facing the cube's bright (evening) side kept 0.2 of it, more
  than the deck gives. Floor now 0.04. Capture: + 22 bounce, 23 sky reflected, 24 sun game/ours, 25 the overcast ratio
  (r: raw x0.5, g: used x0.5, b: the deck), 26 the sky light's factor K x0.5 (modes 44, 45). Unconfirmed in game.
- The user: the drops on the car slide as on ice. New param 487 CarDropsGrip (0.6; 0 = as before): the hold at rest
  x(1 + 0.6 g), the running rim drag 0.55 -> 0.85 of the hold, the viscous drag x(1 + 2 g), and a drop slower than
  3 cm/s x g that the push no longer beats stops (stick-slip). D10.y. Car-rain shader compiled offline OK.

## 2.2.0-dev.111 (2026-11-09): no lit wedge behind a sign (sky occlusion)
- The user (long-standing, Shift+U at ~(1022, 26, -580), day, rain): a lighter sharp-edged parallelogram on the wooden
  ramp behind a beacon sign. The capture: in 02_with_mod, not 01; of the layers only 09_ao_mask has it (a smooth light
  wedge, its edges meeting at the beacon's ball; the planks round it dotted darker).
- Cause: SkyVis (SkyOcclusion 0.9, radius 10.5 m) marches 4 directions along the surface; a sample whose depth read
  found a thing well in front of it (the sign near the camera) was skipped: that direction counted as open sky.
- Fix: such a sample (seen > 1 m + 10% nearer than the sample, adding no horizon) is hidden; a direction's hidden share
  takes the seen directions' mean (all hidden: open, as before). No new param. Untested in game.
- Not done (an idea): the horizon plane from the bumped normal makes plank / stone ground dotted darker; a flatter
  (geometric) normal for the 10 m sky occlusion would be steadier.

## 2.2.0-dev.110 (2026-11-09): a lamp hit by the car goes out unseen
- The user (dev.109: the car fine now): a knocked park double lamp stays lit unless looked at. Tied lamps whose prop is
  found go out by its memory state (camera-free), but the game-knock path (GlKnockStep) needs the lamp or its pool in
  view; 14 of the 24 group-20 lamps (double_lamp_park_short) are untied, and a tied lamp whose prop is not found yet
  falls back to it too. GlCarHitTick (rain.inc, each frame before the lamp loop): a knockable lamp's post (its object,
  else under the lamp) inside the player's car box (2.1 x 4.8 m + 0.6 m) -> glCarHit; GlKnockStep then puts it out when
  the game has not drawn its light for 6+ frames within 2 s of the touch, in view or not (back when drawn again).
  Logged "lamps: the car touched lamp N's post". Untied, unmarked lamps (14 of group 20) still need Ctrl+B (breakable).

## DroneCam 1.1.0-dev.8 (2026-12-06) — free camera: the world streams around it, no mouse judder under FPS Unlock
- Streaming focus (from the decrypted image): world streamer [[0x10EDADC]+4], state +0xEF858 (0xC loaded), focus mode
  +0xEF868 (1 posted position +0xEF810 / dir +0xEF820, 2 render view [[0x10EDAF4]+4]+0x140 pos / +0x130 fwd, 3 locked,
  4/5 loading moves); per frame 0x558740 (from 0x55AE50, runs unless the clock is paused by its bits) -> 0x5586E0.
  The time freeze (clock scale) does not stop it. The free camera now locks it (mode 3) at the camera and gives the old
  mode/focus back when it ends (FreeCamStream=1; log "streaming focus taken (game mode N ...)").
- Mouse: read once per 60 Hz step, steps land on frames (10..23 ms apart at 100-200 fps), FPS Unlock shows each step
  1/60 s long -> turning juddered. The counts are now spread at the steps' pace (FreeCamMouseEven=1).

## DroneCam 1.1.1-dev.1 (2026-12-08) — CrashMode 2: a photo replay over the game's own crash
- The game's crash is no longer cancelled (mode 1 did: no reset near the rivals in races). Mode 2: when the gameplay
  camera goes off right after a crash of our car (crash answer for the player object, or crash answers + our speed
  lost, or a damage hit + hard stop), the camera's active bit is kept on (as the free camera vs the idle scene) and our
  camera is drawn over the game's crash camera; the game's crash, damage and reset run as before.
- Replay (real seconds): time 1 -> CrashPhotoScale 0.1 over CrashPhotoSlowIn 0.3 s (smoothstep, our camera coasting),
  CrashPhotoShots 3 shots of CrashPhotoShotMin..Max 0.25..0.35 s from preset sides of the car (sides alternate, random
  jitter, slow push in, small roll), a last wide low shot CrashPhotoLast 0.5 s, then time back to 1 over CrashPhotoOut
  0.7 s, ease-in power CrashPhotoEase 2. A white flash at each cut (CrashPhotoFlash) and a photo grade (CrashPhotoLook:
  colour gone, contrast, dark edges) through DroneCam_GetState (NewLook's nitro / flash fields).
- After it our chase camera stays until the game's crash is over (CrashPhotoKeepDrone, at most CrashPhotoHoldMax 8 s).
  The pause menu (clock paused 4 updates) ends it. F2 plays it as a test, F4 cycles CrashMode 0 / 1 / 2.
- Untested in game. Backups: _DroneCam/src/dronecam.cpp.v1.1.0-release.bak, _DroneCam/version_1.1.0_installed.dll.bak,
  DroneCam.ini.bak_1.1.0.

## DroneCam 1.1.1-dev.2 (2026-12-08) — crash photo replay after the first test
- Log of the test: after our 2.4 s the game's crash ran 3-4 s more (our drone with the game's crash fov: "the last shot
  does not end"). Now the rest runs at CrashPhotoSkip x6 game speed under the last shot (fixed camera), ending when the
  gameplay camera comes back (CrashPhotoHoldMax 3 s, then the game's camera).
- Wall crashes: no crash answer and no damage "yes" at all, the camera just goes off at speed. Now: off at > 12 m/s with
  no crash answers = started at once, called off at 0.25 s if the car kept 60 % of its speed (a race's end).
- Shots farther (x1.5..2) and wider (fov 50..68), the push in no longer changes the fov look (slower, 4 %/s).
