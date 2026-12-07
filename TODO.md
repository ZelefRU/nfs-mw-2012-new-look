# NewLook: what is left (1.81c, 2026-10-24)

Rule: features first, polish later. (check) = done, not yet seen in game.

## BEFORE THE RELEASE (the user, 2026-12-05): MUST
- (done 2.2.0-dev.513: only with /DNL_DEV_KEYS) Remove the key aliases 2 = Y and 3 = Ctrl+J (newlook.cpp, 2.2.0-dev.453: "alias2", "alias3"): the user's own
  convenience only, never in a release.

## Traffic lights from the engine (the user, 2026-12-06: "записать в todo")
- dev.462 faded the traffic headlights in (0.4 s) and lights clearly driving cars after 0.1 s, but a car coming out
  from behind the camera still lights up as it shows: carlights.inc knows cars only from their main-view draws.
- The fix: the cars from the game's traffic manager (slots found in dev.58z3, memory nfsmw2012-traffic-manager):
  every car's place, heading, speed, seen or not; lights from the start, no 'seen driving' wait.

## Menu (2026-11-27, after dev.304; the menu worker)
- Next: the mouse in the menu as a toggle (the user: Shift+' or similar; the free camera uses the mouse, never grab it
  by default): click a section / row, wheel = K/L, click on a slider = its value.
- Later (the user: "in notes, maybe later"): favourites (F pins a setting, a "Favourites" section) and a "Recent
  changes" section (what the player changed + the newest builds' settings).
- Not done: embedding into the game's own menu (the user: not yet).

## The user's requests (2026-11-20): the plan in PLAN_2.3.md
1. Test stands: a menu item takes the car to a saved spot set up for checks (time, weather, traffic, debug view) +
   a 10 s measurement; first research: moving the car (the game's own reset/respawn, else its physics body).
2. Clouds drawn too far (marched +30 km, fading at ~60 km on an ~8 km map): "Clouds: distance, km" (495), maybe the
   layer's height (496, 497); likely cheaper at the horizon.
3. Lamps by the game's zones (TRK_UNIT blocks): our map lamps show outside loaded zones (floating, wrong places):
   block bounds offline (worldtools), the loaded list in game, lamps only in loaded blocks; a clean-up tool.
4. Far lamp glow (cheap, just for the look): sprites to 1.5-3 km, one draw (498, 499); also over unloaded (LOD) city.
5. Optimisation: a world grid / per-zone work on the CPU; per-tile (sky / far / near) cheaper passes; shadow casters
   culled; auto quality by a frame budget; address-space report.

## Baked lamp light (2026-11-23, dev.264-265; the user: "что нужно, чтобы запечь освещение в карту?")
Done: the export (NewLook_bake_lamps.txt), NewLookBake.exe (light.nlb + top / cover / at pictures + missing.txt),
BakeScan (591: the roads / ground the lamps' shadow faces lack, into NewLook_bake\scan.bin). Next:
1. The user: drive the city with BakeScan on (any time of day), and at night with LampShadowCache on past the 1900
   lamps with no faces (NewLook_bake\missing.txt, cover.png red dots); then run NewLookBake.exe, check top.png / at.png.
2. Check the scan in game: points where the surfaces are (at.png over a scanned street), no cars, no sky.
3. Runtime: DONE in dev.267 (LampBaked 592, bake.inc + BakeAt): 0.5 m cells within 96 m, live spheres for knocked /
   changed lamps, live round cars. To check in game (mode 2 shows where), then:
   a. Seams between baked and live (cars' 6 m circles, live spheres, coverage edges): brightness / shadow softness.
   b. Beyond 96 m: a 2 m level (the baker averages 4 x 4 x 4 cells; key bit 30) out to ~300 m.
   c. The cost: the lamp pass and its parts in the profile, with and without (Ctrl+Shift+B), day / night.
   d. Upload hitches: 2 MB a frame (UpdateSubresource box) while driving fast: check the hitch log.
   e. Lamps knocked: their sphere live (k < 0.98); later a per-lamp bake for the knockable ones (subtract).
   dev.268: redone as "baked shadows" (version 3: per cell its 4 strongest lamps lit / edge + the rest; the pixel works
   the listed lamps out exactly, shadow from the bake; always-on lamps baked). To check in game (area 1265 1103, mode 2:
   green / yellow / red / blue), then:
   f. The speed: a separate small shader for the pixels with no edge lamp (no soft-shadow code: the dev.122 finding),
      split from the full one by the depth (a stencil / depth mask from a cheap classify pass). First cut the edges:
      86 % of the kept tops are edges ("mixed texels"): look at what they are (the plane at a slant: the live filter's
      own acne? posts near the cell?), e.g. a picture of the edge cells by reason, a tighter footprint (+- 0.25 m) with
      the runtime reading only the pixel's own cell for the state.
   g. Tunnels (2-3 thousand always-on lamps later, the user: no cost by day): a zone-aware bake (the zone walls in the
      bake), so zones take the whole bake (now: listed lamps only, the rest live there).
   h. The whole map in version 3 (light.nlb is still dev.267's version 2: ~400 MB at 32 B a cell?); a coarse far level.
   i. The strongest lamp at full size (sun pass): a baked lit one still gets its live shadow there (LampShadowAt) within
      LampDetailDist: could be skipped (a flag in tLampBest).
   j. 2026-11-24, the cost of dev.268 (+0.71 / +0.91 ms in the light pass) measured apart, no build yet:
      - the gather (lookup): NewLookGBench 1280x720 over the baked area: 0.19 ms now, 0.14 with 4 keys a load;
      - the rest: the shader's size (DXBC PS_LampsABk 61 -> 67 temps, 1430 -> 1989 slots; PS_LampsBk 67 -> 73, 2905 ->
        3474); dev.122's lite test gave ~0.9 ms per 1000 slots in this pass: ~0.5 ms;
      - edges can't be baked as values: VisLive (the game's soft filter emulated in --stats) is a plane within 0.02 over a
        cell's reach in only 31 % of edges;
      - PLAN (no change in the picture): a pre-pass PS_BakePre (30 temps, 843 slots) does BakeModeAt + BakeShade, writes
        the rest's light (RGBA16F, its alpha unused) and 8 listed lamps (2 x RGBA32 uint: mode-1 bit 31 | file index 16 |
        edge | share 14 bits; mode 2 share = 1); the lamp shader starts its sum with the rest, per baked lamp reads the 2
        (the address + (k >> 30): else fxc hoists them out of the loop: +4 registers held), matches BakeI: 61 -> 63 temps,
        +60 slots (PS_Lamps 67 -> 69). The debug tint in the pre-pass. Bench: the pre-pass with 3 targets 0.17 ms
        (1280x720, all baked). Forecast: +0.25 ms in all instead of +0.7 .. 0.9. Prototype: scratch proto_v3.py.
      - Edges baked finer (nlbake --stats, SubGridTest: the game's filter VisLive from a grid over the cell, 8-bit,
        bilinear, vs itself at 16 points): within 0.004 at 0.0625 m 47 % (43 % with the surfaces' spread off the plane),
        0.125 m 41 / 39 %, 0.25 m 38 / 37 %. The live shadow has 1-texel detail (a near caster's penumbra: 2 .. 8 cm):
        no lossless baking of edges; dropped.
      - FlatTest: DONE in dev.269 over the cell's whole reach (+- 1 cell: the trilinear weights): 24.6 % of the edges flat
        (10.7 lit, 13.9 dark); cells with a live edge 76.5 -> 65.6 %. (Over the cell alone it was 34.5 %: too narrow.)
      - The pre-pass and the lit lamps' place: DONE in dev.269. Measured by the user (Shift+B x 4 in the area): the lamp
        light pass +0.27 .. +0.49 ms with LampBaked (dev.268: +0.71 / +0.91); the pass ~2.1 ms. No picture change (as meant).
        area_light.nlb: rest light in 0.9 % of the cells; 41.9 % list no lamp; 1.31 listed a cell (scratch nlbstat.py).
        The bake here only gives shadow states; the listed lamps are shaded live. A per-pixel skip pays only when all 32
        pixels of a group skip, so a lossless bake can't beat live here. Keep it off (its default); speed from the live
        shader (below).
      - The game's own lightmaps for this (the user asked): not worth it: diffuse only (no lamp highlights on wet roads),
        coarse (a ground LightMap 16 px; roads per vertex), the same edge problem, files not shareable. Our cells' rest
        is already that kind of light (one read).
      - Lighter lamp maths (2026-11-24 research, the user's ask: no loss, or unseen at the edges). Ranked:
        a) register diet, lossless: bl0..3 recomputed from bk (LampP(k).xyz - camPos: exact). shstat: PS_LampsA 61 -> 57
           temps, 1430 -> 1410 slots; PS_Lamps 67 -> 62. bst from bk: no change (fxc did it already). DONE dev.270:
           to measure (Shift+B on lamps).
        c0) LampPenTiles (dev.270): the share of 32 x 32 tiles with a penumbra pixel, in the log: decides c).
            Measured (the user, 180 samples): open roads 0 .. 5 % of the lamp tiles, streets 10 .. 20 %, downtown
            30 .. 55 %, a tunnel 55 .. 78 %; the pixels far fewer (0 .. 15 %, peak 32 %). shstat of PS_LampsB (1556
            slots, 49 temps): no soft map 1180 / 39; no screen rays 569 / 36; neither 191 / 21: the RAYS are the size
            (LampVis' unrolled steps), and the short car ray (LampCarShadows on) runs in the green tiles too.
        c2) (2026-11-24, the user) simplified lamps (beyond LampFullCount) vs full ones: the half-res lamp light of a full
            one comes out brighter, so a lamp crossing LampFullCount (walking away) visibly dims. Find why (the hard map
            shadow? the 4-strongest path's sum vs the rest's?) and match them. (dev.309: likely this: the split's B added the strongest twice since dev.274; recheck)
        c1) TRIED dev.271, measured a wash in dev.272 (-0.29 / +0.17 / +0.20 ms, 3 spots), off by default in dev.273
            (PerfTest 24 = the split; the rays cost 0.2-0.7 ms in all: little to win). As built (the car test uses the car mask's blocks, not RC): B1 (map shadows, soft included, no rays) everywhere, writes each lamp's map vis + a
            "ray needed" flag: the long ray (pen) or the car ray only where the 8 m segment to the lamp passes near a
            car box (RC, RainCB; the 16 nearest: beyond them as now); the flagged pixels get stencil 1 (a discard pass
            into a D24S8 at the lamp size); B2 (the rays, reads B1's vis) with stencil EQUAL 1 only.
        b) min/max of the cached static lamp faces (a "hierarchical shadow map", e.g. 8x8 texels per value): the filter's
           whole footprint below / above the pixel's depth -> lit / dark exactly, no taps; else the full filter.
           Lossless when the test is conservative. PS_LampsB, LampMapVis, the sun pass's strongest lamp.
        c) penumbra tiles: a low-res pass marks the 8x8 tiles where any top-4 lamp's footprint is mixed (b's test); a
           split shader without the soft code elsewhere (the size is what costs: a small shader for most pixels).
        d) near-lossless: Gather4 (ps_4_1) in the blocker search (4 texels per fetch; the pattern moves to 2x2 quads).
        e) lossy, not for now: temporal reuse (dev.138 took it out), half rate on edges, VSM/MSM (light leaks). one bounce from the lit cells (the scan's albedo is missing: the frame's colour could be kept too).
5. scan.bin: duplicates across blocks (merged by the baker); a "compact" mode in NewLookBake to merge in place.

## The user's status notes (2026-11-22, after dev.196)
- Far mountain under a deck: better with dev.196 (PS_Sun's far branch). Still open: it is missing from puddle reflections.
- Storm clouds' contour steps: fine now. **SkyFast 2**: the clouds repeat in several vertical layers, as if smeared: fix later.
- **Knocked lamps**: some lamps still go out when the car only drives past them. Wanted: a debug catcher (log + mark which
  rule turned it off: post box, hit flag 0x800, game-lamp path; the car's distance / speed), then sort it out.
- Dark wedges in a two-globe lamp's glow: FIXED (remove from the list below).
- **Winter**: the bare paving brick by brick and no snow on the cable bridge: still there. NEW: the snow on the far mountain
  is computed badly and looks bad (glitches too): take the snow off the mountain. Later.
- Grass: the car / puddles through the blades FIXED; left: grass "sticking to the screen".
- Fences: transparent in the REFLECTIONS (not in the view).
- Eye adaptation: ours exists already; nuance: at night in well-lit places it sometimes pushes the brightness too far. Later.
- **Lightning**: the game has it (at least the world's light flicker): a developer showed the user the flash on the world
  exists, without the sound and the bolt. Try to find and trigger it (with our own bolt / thunder?).

## Fun (2026-11-22, the user: "что-то весёлое в духе Осени и Зимы")
- (dev.197, check) Milky Way + northern lights in our night sky. Maybe later: the aurora's green light on snow / wet roads.
- (dev.200, check) Spring (Season 3): blossom, fresh green, lawn flowers, petals on the ground / in the air / thrown up.

## NFS13Fix (GAMEFIX) notes (2026-11-12, dev.165)
- With ReShade (dxgi.dll) NFS13Fix's DLSS / FSR cannot work: its Draw / DrawIndexed / UpdateSubresource hooks refuse
  ReShade's functions ("unexpected prologue", "0 matrix uploads jittered"): the scene in a band, no FPS gain. Not ours.
  Idea: NewLook shows a warning in its menu when ReShade + NFS13Fix with upscaling on ("DLSS / FSR of GAMEFIX: no
  ReShade"); the README: DLSS -> no ReShade, ReShade -> upscaler off.
- NFS13Fix 1.0.6's mods\UI\LANGUAGE bundles all carry language id 1: crash in non-English games; tell its author
  (ask the user first) or note it in our README.
- RTSS (RivaTuner) crashes at the start with NFS13Fix and no ReShade (not ours): README note.

## Optimisation review (2026-11-10, dev.151 code, the log of 21:24: night, 5120x1440, ~9500 game draws, lamp editor open)
Measured (the log's "cpu:" line): a frame 17.3 ms = our code round the game's draws 7.5 ms + Map/Update ours 0.8 +
Present ours 0.4; the game's own 2.6, the driver's draws 0.8. Of the 7.5: world editor keys 1.7 (sampled), sun-shadow
casters 0.7, our passes 0.5, lamp shadow maps 0.3, rest ~4 ms = ~40 small checks a draw (not timed one by one).
1. **Draw hooks (the big one, x3-5 hoped)**: (a) a per-pixel-shader record made at PSSetShader (flags: game lamp,
   light kind, object light, halo/beam, terrain, leaves, puddle, sky refl / baked / glass / cube / fog tables' index)
   instead of ~10 linear table scans a draw (GameLampOf 64, ObjLightOf 128, LightKindOf, LampFxOf, Sr/Ai/Kl/Cr/Gf);
   (b) hook OMSetRenderTargets: the view's kind (main G-buffer / sun-shadow cascade / reflection 512 / other) known
   once per target change: MainTarget() (14 call sites: OMGet + GetResource + QI + GetDesc each) and DrawDsv become a
   read; hooks that only matter in the main view skipped for the ~7000 draws of other views; (c) hook VSSetShader /
   VSSetConstantBuffers: WeBefore and VgBefore without COM Gets; (d) SeasonLeafAfterDraw: PSGetShaderResources +
   TxFind on every draw before the MainTarget test: test the view first, keep the answer per texture view.
   First step: an rdtsc counter per hook for one build (which of the 40 cost what), then (b), (a), (d), (c).
2. **Every 8th frame's stall**: AutoPresent: up to 96 posts x AutoHasLamps over all 5300 lamps (+ AutoPlaceStatic:
   x its copies): ~0.5 M distance tests on that frame. Use the lamp grid (MapNearestGrid's cells): x100.
3. **PS_Editor** (lamp editor only): ~2.7 ms at 5120x1440 (the "air" bracket's untimed rest); the gizmo's loops
   (cone ring 48, dev.151 rings 2 x 48, arrows) run for every pixel of the screen: a scissor / early-out on the
   gizmo's screen box.
4. Lamp light pass 1.5-1.9 ms (the mod's dearest GPU pass in play): the bake plan above (far lamps first); the
   checkerboard + history pass still open (risky on the moving car).
5. Constant-buffer copies (Map redirected to our memory, 0.8 ms): only for buffers bound at a world-matrix slot.
6. Per-frame loops over all lamps (PropTick, GlCarHitTick, the upload loop's GlKnockStep / PropLight, the editor's
   targets): each walks 5300 lamps; a near list rebuilt every ~0.5 s from the grid (lamps within 300 m) for all.

## Fixes to come back to
- **Light leaking under bridges (2026-11-29, the user: left as is for now).** Under the canal bridge at -424 11.7 4060
  (Shift+U capture), lamps 3655 / 3656 on the deck light the walls and up-facing ledges under the bridge's edges; by
  day the sun does the same (the game's own shadows too). Cause: the road there is not among the game's sun shadow
  casters, and our lamp faces (.lsm) and sun shadows are made from those casters: the down faces have wide empty
  regions along the road beyond the bridge mesh (not cracks). Possible fix: re-draw the road draws the game makes in
  the G-buffer pass into our sun map and the lamp faces (cache flag bump: faces made again). Risks: the road over
  one's head may not be drawn under a bridge (check that first, cheaply); CPU / GPU cost; several dev rounds.
- (2026-11-23, dev.266, the user's screenshot) **Dark speckles over the game's own tyre smoke**: a burnout's smoke
  (the game's particles, not ours) has a dotted dark pattern on it, as if our AO or shadow mask (half size, noisy) were
  applied over the smoke: the smoke is drawn after our pass but darkened by something of ours read at its pixels (the
  AO / sun mask taken from the depth behind it?), or our pass runs after the smoke. Check: which of our passes runs
  after the game's particles; the speckle = checkerboard / half-res AO pattern? Toggle AO, sky occlusion, contact
  shadows, our shadows one by one with the smoke on screen.
- (2026-11-10, dev.139-151, open) **Knocked lamps, not verified in game yet**: dev.147 rules (the car in its post's box
  + 0.25 m = out at once; the hit flag 0x800 newly set with the player's car within 8 m = knocked). Watch the log for
  "the car went into lamp N's post" on posts only brushed past (false outs) and "flagged hit ... kept lit" with the
  car near (missed). Posts hit by traffic / cops: only the game-lamp path (out late or, near the camera, not at all).
  A flagged instance (01010c00) never changes when hit: the falling post is another object, not found yet (probe
  lists other places at the same position: one may be the live body).
- (2026-11-10, dev.148, open) Object templates: pieces turned 90 deg in the object are skipped (only counted in the
  log "turned 90 deg: not used"); max 32 copies an object. Lamp roll (turn about the beam) is not a lamp parameter:
  asked if the user needs a rectangle tilted sideways (dev.151 rings: turn + tilt only).
- (2026-11-10, idea, the user asked) **Bake our lamps** (no load later): measure first (worst spot on the map: lamps
  GPU / shadow maps; dev.144 log: lamps 0.4-0.6 ms GPU, shadow maps 0.05-0.5 ms CPU, the mod 3-4 ms). Plan: (B) a
  top-down light map in 64 m tiles, ~0.25 m texels, baked from all our lamps with their shadows using the rain map's
  top-down depth, cached on disk like the lamp shadow faces, rebaked per tile on edits / knocks (per tile: its lamps
  listed); first for the far lamps, then ground light near with live highlights over it; (C) a sparse 3D irradiance
  grid (~1 m, directional) for walls / air later. Rejected: writing into the game's own light maps (unknown UV2,
  low res, lamps could no longer go out one by one).
- (2026-11-10, the user, dev.126, shots 55/56) **Known, not a bug: the wall lit by itself at night, a bright patch
- Static lamp shadows history (LampStaticRefresh, PS_LampsH, 4th target): measured dev.136, saves ~0 (+0.01..0.04 ms). Drop it to simplify?
  that comes and goes** (shots 57/58: a red brick wall) = the GAME's own near lamp light, not ours. Fix: "Game's near
  lamp lights" (ini key GameNearLights) = off (0). The user hit it several times; check this setting FIRST before digging.
- (FIXED, the user 2026-11-22) (2026-11-10, the user, dev.126, shots 55/56, small) **Dark wedges in a lamp's glow** round a two-globe post (the
  glow cut in fan-shaped dark sectors spreading from the head). LampGlowEvery does not change it; the lamp's "fitting"
  (where its light sits in the globe) does: likely the post's own head / globes casting into its glow's map shadow
  (LampMapVisGlow sees the globe from inside). Maybe: skip the lamp's own head (a bias / a near radius) in the glow's
  map test.
- (2026-11-09, the user, dev.121, shot 49) **The mountain (the snowy peak behind Hughes Park) is a problem**: the sky /
  haze does not darken it (it stands out bright and clear through the night fog, as if lit by day), and it is missing
  from the reflections (puddles show the trees and lamps, not it). Probably drawn apart from the world (a backdrop /
  distant mesh: another pass, its own depth or none, maybe after our air / not in the depth the SSR reads). When we get
  to it: capture it (Shift+U, the frame trace), find its draw and shader, then fog it with the air and give the
  reflections a sky-like stand-in for it.
- (2026-11-09, idea) **Screen rain drops: study NFS Rivals** (Frostbite 3, DX11): capture a rainy frame with RenderDoc
  (the user's own copy: not installed yet), find the lens-drop pass, read its textures (drop normal/mask atlas?), the
  refraction, how drops spawn / run / blow off with speed and the camera's turn; then write our own for NewLook (ideas
  only, no shaders or textures copied). Forza Horizon 4/6 are installed too but DX12 + protected: harder.
  (dev.77's screen wipers were rejected and removed in dev.78.)
- (2026-11-02, the user, 2.1.0-dev.23e, shots 617/618) **Winter: the brick paving still bare by brick** (617): whole
  dark bricks with no snow, sharp brick-shaped holes, so the paving mark (SeasonTexPave, kSnPaveTex 36bf258e016c1209 /
  4c79e30366d529d9, pick 001) did not take there. Check: other tiling hashes on this paving (Shift+X it again), the
  texture in a slot past 7, the draw not Immediate / not MainTarget, or the bricks a decal (f8ce502cc364eff0) drawn
  over with its own depth (then the mask depth does not match). Maybe tell paving by the albedo's brick-red hue too.
- (same) **Winter: no snow on the big cable bridge** (618, I92 South): the deck bare all along. Suspects: RainOpen
  (the rain map sees the cables / pylons as a roof), the deck taken as underwater (tWater), or road only (SN7.x).
  Check with the debug view what kills S there.
- (2026-11-02, the user, 2.1.0-dev.21) **Reflections: no road in the road** (SsrNoGraze, 305) fixes the road seen
  reflected in the road, but brings bright reflections where there should be none. Off by default from dev.22; to
  rework (which rays it cuts: the grazing test too wide? a confidence instead of a hard cut).
- (2026-11-01, the user) The windscreen from inside (the cockpit / bumper view): its reflection shows what is under
  the car, hugely magnified. Our reflections on the car's glass from below (carrain.inc's glass, or SSR on the glass)?
- **Black dots in strong reflections** (car tail lights / lamp glass, sun on wet ground): not gone after 1.69 (dark
  floor) and 1.70 (3x3 median). Next idea: no ray-marched reflections on lamp glass and other small bumpy car parts
  (the sky probe only), or a confidence from how far the ray's hit is from its neighbours'.
- Shadows (skipped for now, user 1.71): far buildings' shadows ragged where cascades meet; broken spots on cars;
  phantom sharp shadows in the mountains (dev.494: shadow-only far meshes left out near the camera; spillway confirmed); buildings' shadows popping when the camera turns; far shadows of moving
  things in steps; the shadow pass's cost.
- Squares on a car's door standing on grass (cause not found; probably grass shadows at a coarse map texel).
- 1.98a ReflectionSharp (full-size detail of reduced reflections): flickers, gains ~0.3 ms at most; default off.
  Needs the per-frame rotation of the sample and full-size history to be steady; low value (the reflections' rays are
  ~1.4 ms at 70 %).
- Procedural grass (1.97, grass.inc), left as it is at 1.97p (user, 2026-10-26):
  - (1.98c: the depth read had no blades: GrassDepthOut copies them in; check these two below) A puddle on paving next to a lawn still shows through the blades. 1.97p stopped lawns and blades reflecting
    anything; not confirmed to be enough. Next ideas: cut the half-size reflection's spread at lawn pixels, or let no
    puddle within ~0.5 m of the lawn map's edge.
  - The car shows through the blades. 1.97m's lawn stencil did not fix it; cause unknown. Ask for screenshots with
    Grass 0 / 1.
  - Shadows on the blades may still jump in soft squares (the sun shadow's half-size smoothing?) if 1.97p's map
    history did not cure it.
  - Cost: ~3.3 ms at range 100 / density 5. Stage 4 optimisation still to do.
  - (1.99) Full detail far out, cheaply (the user wants the grass coarser only past ~50 m; GrassNear 50 costs ~x5.7 the
    blades now). Today every vertex of a blade redoes its whole clump's work (the map, the screen test, the colours:
    5-9 times a clump). Plan: a clump pass first (compute shader or a point-list VS with stream-out) over each ring's
    tiles writing the visible clumps (place, height, colours, normal tilt) to an append buffer, then the blades drawn
    from it with DrawIndexedInstancedIndirect (their VS reading one record). Expected several times cheaper, so
    GrassNear 30-50 affordable; also the far rings could then keep the near blades' shape.
  - Optional: a pressed trail left behind the car.
- Lamps: lights not always going out when a post is knocked down; lamp shadow faces redrawn one by one; night cost.
- Parallax: a zigzag seam along some slabs; more wall shaders to rewrite.
- Some ripple left in the AO.

## Just done (check)
- 1.74 .. 1.81c: rain drops on the player's car (simulated on its baked shape, merging, running; on its glass too;
  RAIN ON THE CAR controls). 1.81c: flicker at seams, the read-back's flushes; the log line has CPU / long frames.
- 1.72: the player's car in puddles as a flat underside (no sky under it), not a box; traffic left as it was.
- 1.72: puddles' rims: a band of soaked asphalt round them.
- 1.72: the storm preset denser (cover 0.95, cloud shadows 1.0); re-pick "storm" in SKY to get it.

## Settled by the user (1.71)
- The three AO options (cosine sky occlusion, multi-bounce, bitmask) stay as options.
- Trails on traffic: not seen any more. Puddles / walls wet above the camera: gone. The sky (far clouds, cloud
  shadows, the sun in a storm): fine.
- FXAA: too heavy for the user; left off. The car paint layers (1.70): did not take on the body; taken out.

## New features (the list of 2026-10-15, with the user's answers)
1. Anti-aliasing (TAA): at the very end (FXAA tried in 1.68: too heavy).
2. Time of day / day speed from the mod's menu: with the weather, later. (Our sun / moon by the clock are done; the
   game's own time fields: MODLOG "Rollback to 1.54".)
3. Draw distance / LOD (cinematic mode, WorldDistance patches): part of the optimisation.
4. Depth of field / bokeh: not wanted.
5. Proper motion blur (per-object velocity): after the optimisation.
6. Shadows past 270 m from the city's height map: done (1.54), more in the shadows rework.
7. Volumetric light in tunnels / under lamps (light in the air with shadows, not a halo): to look at (the lamps'
   glow in the air exists, without shadows).
8. Lens flares / dirt on the "lens": the game has its own; a dynamic one undecided.
**Weather** (the next big block; plan of 2026-10-24, after the car's drops 1.74 .. 1.81c):
1. (1.82, check) The weather's state (weather.inc): rain 0..1 (by hand, or by itself: clear -> clouds -> rain -> clearing, minutes
   per phase); from it, smoothly: the sky (cover, rain clouds, cloud shadows: overcast while it rains), the wet ground
   soaking in a minute or two and drying over ~10 min, the puddles filling and draining slower, the car's drops (rain
   on / off by it), the haze thicker in rain. Its settings move in the menu as it goes; off: all as set by hand.
2. (1.83, check) Rain falling: streaks round the camera (instanced, stretched by their fall and the camera's motion, lit by the sky,
   the sun and the lamps), none under roofs / bridges / in tunnels (the rain map), thinning with distance into a haze.
3. (1.83, check: the ground; not on cars yet) Splashes on the ground and the cars (short bursts where rain hits, by the rain map); ripples in puddles.
4. Fog (morning / heavy rain): denser low air with the haze, its own setting.
5. The wind in the trees' leaves (asked 2026-10-24): the game's trees have no wind of their own (no such constants).
   1.86: the tool: Shift+X on a tree logs "wind pick" (its VS's outputs, a pass-through GS built for them and checked)
   and "wind census" (the frame's cut-out (VS, PS) pairs). Next, with the user's log: pick the leaves' VS / PS, insert
   that GS for their draws (GSSetShader round the game's draw), displace each vertex in world space (from SV_Position
   back through the camera record, forward again): gusts from weather.inc's wind, leaf flutter by a world-place hash;
   trunks (not cut-out) stay.
   Findings (Shift+X x3, 2026-10-24): the leaves = VS with 3 outputs (SV_Position o0, TEXCOORD0 o1.xyz, TEXCOORD1
   o2.xyz) + PS "DiffuseTextureSampler | diffuseTintCol", cut-out, 137-193 draws a frame, DrawIndexed (not instanced),
   its world matrix in cb1 at 0 (gObjectCB): the tree's own base is known per draw. The pass-through GS for it compiles
   and matches. (Pointers change per session: know it by the PS's names + cut-out + the VS's 3-output signature or its
   DXBC checksum.) Other cut-outs: "materialDiffus" 4-10 draws (grass / bushes?), 8-output families (fences, signs?).
   Plan 1.87: (1) know the leaves' pair at shader creation; (2) at their draws set our GS (built once from the VS's
   signature), bind cb1 (its world: the base) and our LightCB to the GS; (3) the GS: world from SV_Position through the
   camera record (mind its sign: RfClip), sway = wind x (height over the base / 8 m)^2 + flutter (hash of the place,
   gusts in time), back to clip (depth = t1.w + s); (4) WindLeaves / WindFlutter settings; (5) a harness test with a
   fake tree; (6) also the "materialDiffus" family if the user confirms it is grass.
6. (1.89, check) Weather kinds (presets) + their walk by the hour + WeatherChange; less sun through a thick deck.
   2.2.0-dev.371 (check): the kinds editable + saved (NewLook_weather.txt), Ctrl+Shift+W next, WeatherHours (the game's
   clock), 5 new kinds (showers, light rain broken cloud, golden evening, pink dawn haze, grey mist), cloud looks by kind.
   Left of the list below: fog proper (stage 4).
   Next (asked 2026-10-25): its own menu tab: the kinds' values editable and saved (an ini section per kind, as the
   lamp presets), a "next weather" key, the walk's pace tied to the game's clock (a day's length), the kinds' own
   cloud looks (type, height, speed, rain bellies by kind, not only by cloudiness), more rain variants (showers that
   come and go under cumulus, light rain without full cover), dawn / dusk variants (golden clear, pink haze, grey
   mist), fog proper (stage 4) for the fog kinds, lightning for the storm.

## Waiting for a decision
- The city's height map from the game's own collision files (far buildings always cast).
- Cascade 1 drawn every frame (moving things' shadows steady, costs more).

## World editing
- Collision for new objects (Blender: TRK_COL, PolygonSoupList).
- Not yet tried in game: copies (Ctrl+D) and worldtools/bake.bat.

## Optimisation (1.96 started it; the priority now)
- 2026-11-10 (dev.127-134 profiles; the user: "запиши пока что в планы"), still to do:
  - grass, the near ring (1.16 of the blades' 1.55 ms): blades past ~8 m with 3 corners, not 5 (no bend), as a test
    to judge by eye; pixels ~0.7 ms (5 targets, overdraw). The geometry shader (once a blade) was 0.3 ms SLOWER:
    undone (dev.134; grass.inc.v2.2.0-dev.133-gs.bak).
  - reflections: rays 1.27 = march ~0.6 + setup ~0.65; 50 % size -1.2 ms (the user's call; maybe 75 % or an
    edge-aware upscale); 16 steps nothing; the edge fix free.
  - relief in the sun pass 0.94 ms (its sun part 0.62): next suspect.
  - SUN & MOON off made the frame 0.7 ms DEARER (quick bench dev.131): some fallback path costs more.
  - also: the half-res pass (indexable x0[4], x1[4]), the look 0.62 ms, the sun mask ~1.1-1.3 ms, PS_Snap 47 temps,
    the spikes ("most" up to 5 ms).
- 2.0.0 profile (2026-11-01, 5120x1440, RTX 3080, the user's settings above Ultra): the game 7.7 ms, NewLook day
  15.9 (ours 13.6: half-res pass 3.0 = sky occl. 1.4 + bounce 0.9 + AO 0.3; reflections 2.5 rays + 0.9 apply; sun
  pass 2.3; grass 1.6; shadow mask 1.0; air 0.8; grading 0.7), night 18.5 (lamps 5.5 of it, bounce 2.2). The user:
  120 -> 30-40 FPS is still too much. Plan, by gain:
  1. A pixel budget: past ~3.7 MP (1440p) our internal targets do not grow with the screen: the half-res pass,
     reflections' rays and the air at a capped size (5120x1440 -> about 2560x1440's), with the depth-aware upsample.
     ~3-4 ms there. A menu row "our effects' resolution" (auto / 100 / 75 / 50 %).
  2. Sky occlusion and bounce over 2 frames (half of the pixels each, the camera record's reprojection): ~1.2 ms.
  3. Reflections: rays for half of the pixels a frame (checkerboard) + the TAA there already: ~1.2 ms.
  4. The sun pass leaner: the slow terms (bounce fetch, relief's sky part) from the half-res pass: ~1 ms.
  5. Lamps at night: screen-space shadows with fewer steps far away (1.9 ms now).
  6. Ship Quality High rather than custom (the user's SsrRay 380, ShadowDistance 810 are above Ultra).
- 1.98b plan (user, 2026-10-26; target -40..50 % of NewLook: day ~16 -> 8-10 ms, night ~25 -> 12-15 ms at 5120x1440):
  1. (1.98b, check) the pass profile: Ctrl+Shift+B, by day and at night; the user sends scripts\NewLook_profile.txt.
  2. The lighting split: the smooth terms at half size, a lean full-size pass.
  3. The lamps at night: their diffuse at half size, shadows for the main lamps of a tile only.
  4. The sky and clouds spread over frames (1.98b: cheaper at night, check the look at dusk).
  5. What several passes compute (wetness, puddles, the lawns) once a frame.
  Also: does the game's own sun light draw (PR_GAMESUN) still need to run under ours?
  1.98c profile (2560x1440, reliable): day 7.2 ms = reflections 1.85, relief 1.12, bounce 0.75, sky occl. 0.45, sky 0.4
  (+0.3 untimed), grading 0.38, the rest base; night 11.4 = lamps 5.2 (full size: LampResolution 0), reflections 1.8,
  our sky 1.2 untimed (unknown: 1.98d profile), bounce 0.8, relief 0.6. The game's sun light is 0.2: not worth it.
  Next by size: the lamps (half size if the user agrees, cheaper screen shadows), the night sky's 1.2, reflections,
  relief's sky part, the half-res pass (sky occlusion / bounce: fewer samples a frame with the history), grading.
  1.98e: lamps at half size split (the strongest lamp of a pixel at full size). If the user still sees a loss: the
  2nd strongest at full size too; or the half pass's other screen shadows fewer. If it holds: make it the default and
  measure the fallback's share (thin things: trees, fences).
  1.98e profile: the split holds (user: "hardly drops"). Next by size, night 10.2 / day 6.5 ms: the sun pass (relief
  1.44 at night, bounce fetch 0.81 (?), the split 1.38), reflections 1.7, our sky shader in the game's draw (+1.0 at
  night, +0.8 by day; stars 0.3), grading 0.4, tiles 0.5 (1.98f). Before a release: remove PerfTest (266) and SkyTest (260).
- AMD (Timsterguy, RX 9060 XT, 1080p, the game's AA off: 120 -> ~15 FPS): cause not known. Wanted: his
  scripts\NewLook.log (the "timing:", "cpu:", "gpu:" lines) and NewLook_bench_report.txt after B. 1.96 took the
  arrays indexed at run time out of LampShade / PS_Tiles / LampGlow (AMD: scratch memory); next suspects: PS_Sun's
  size (9150 slots, ~85 temps: variants per feature set instead of one uber-shader), the leaves' GS, PS_Half (3464).
- PS_Half and its blur skipped when AO, sky occlusion, contact shadows, shafts and bounce are all 0 (PS_Sun's
  P5.w = 0 makes it march AO / contact itself at full size: needs a "nothing" mode there first).
- The overlay (the menu) costs ~1.4 ms of GPU while shown (1.95 log): draw its text once into a texture.
- Quick bench (1.96b: Ctrl+B, by the game's own clock): run it again; check that the day scene really is the game's
  day (the lamps off), the costs against the 1.96 report (inflated), the time it takes. Why the references stayed
  up for several windows after the street lamps came back (their shadow maps refilled? LsPickFace skips slots unused
  > 500 ms). Ultra tried only with > 700 MB address space free: is that the right line.
- Over 60 FPS (MW2012 FPS Unlock, Krashgamer, MIT: tried next to ours, not in our code): eases stepped per frame, not
  by time, run faster: proplink.inc:272 (a knocked lamp's fade, 0.25), sky.inc:404/426 (the sun through our clouds,
  0.15), skyrefl.inc:55 (the reflections' sky tint, 0.05): 1 - (1 - a)^(dt * 60).
- Sun path (1.96c): the dawn turn's mark is missed after each night (the turns looked for by day only); anchor the
  line at the game's sun coming on (aOn known) instead? (the switches are learnt from our phase: not both at once).
- The log's vectored handler logs PropScan's handled faults (proplink.inc, the game freeing memory as it is read):
  leave those out (an address inside PropScan) so real faults stand out.
- Bench 1.96c (RTX 3080, 2560x1440, day): the game 4.6 ms, NewLook 12.9 ms. SKY 2.1-3.6, REFL 2.1, LAMPS 1.8 (night),
  WET 0.9, MAT 0.8. SUN & MOON off and SHADOWS off cost MORE (-1.0, -0.8): what runs instead (the game's light
  back in our pass? its cascades?). COLOUR ~0.4 ms for a grade at 1440p: its copy + full pass, look.
- Optimisation order (1.96d bench): street lamps at night 6.1 ms (30% of NewLook there), sky & clouds 3.4 at night,
  reflections 1.7, wet 1.4, AO 1.1. Negative costs (a section off makes it slower): SUN & MOON -2.2, SHADOWS -1.3,
  AIR -1.2: find what takes over. Ultra = High: which Ultra settings do nothing. Windows 1.4 s: day noise 0.9 ms.
- Sky (1.96f): read the overlay's clouds / cloud shadows / sky at night, SkyFast 1 vs 0. Next if still dear: the
  "up" ambient sample every other step, the march every other frame per 2x2 (history), the probe less often.
- The moon (1.96b): drawn only while the game's moon quad is in front of the camera (its corners give the place):
  our moon in view while the game's is behind is not drawn.
- The menu (1.96: simple / advanced, sections, quality): not yet seen in game.

## Wet car (planned 2026-11-09, the user: "the car must feel as wet as possible"; started first)
- (check) 2.2.0-dev.91: step 1 in: old bead tracks, sticking, mist, damp film, glass fog (MODLOG).
- Real drop trails: a run's track breaks into a chain of tiny beads that stay and dry slowly; a later heavy drop
  follows the old track faster (the wet path pins it).
- Drops' own motion: stick-slip (sits and fills, breaks loose in a jerk, slows, zigzags, sticks again), in carrain.inc's
  simulation (cheap).
- Fine mist like from a sprayer: thousands of tiny glinting / refracting beads seen up close, a matte damp film far
  away (~0.2-0.4 ms with the car big on screen).
- Fogging: the glass a little matte, clear where a drop ran; the body a damp film (reflections a little blurred, the
  paint deeper). Budget for all of it ~0.5 ms, only in rain.

## Logical puddles (planned 2026-11-09, the user; after the wet car)
- A live water map round the camera (~1024^2 over the rain map's 512 m): rain fills it, water runs to the low ground
  and the kerbs, evaporates after the rain, wheels (the player's + traffic from carlights.inc) squeeze it out: the
  wheel paths dry first by themselves (~0.3 ms). Places far away start from a "typical" state when you come back.
- Kerbs: the step up beside the road in the rain map's heights (0.5 m texels, refined by the screen's depth): a band of
  water along it, fewer puddles in the open road (~0.1-0.2 ms).
- Ruts in the lane's middle: fall out of the live map; else from the AI road network (traffic routes, see the
  traffic-manager notes).
- "Always wet" zones in an editor (like the lamp groups): embankments where waves splash, with a strength and maybe a
  periodic re-wetting splash. No hand-painted map of the whole city (too big).

## Later
- (done in 2.2.0-dev.260: NewLookCC.exe, nlcc.cpp) (idea, 2026-11-09, not now: the compile runs once per hlsl change) the shader compile out of the game's process: a small
  64-bit helper next to NewLook.asi (d3dcompiler_47 on all cores, writing NewLook_cache), started at the game's start. In
  the 32-bit game a PS_Sun (~90 s, ~250 MB each, 12 variants) is gated by the free address space (dev.100: 1-2 at a time,
  ~3-5 min with the game running); the helper would do all 12 at once: ~1.5-2 min, no crash risk, FPS unchanged.
  Measured: the O levels change nothing; SKIP_OPTIMIZATION 6 s but twice the code; all [unroll] -> [loop] 16 s (but some
  unrolls are there for speed: the lamp shadows' 6-step batches, bench +2.4 ms as loops); the costly ones: ScreenAOBitmask
  (~507-547), the lamp-shadow march (~1275), others spread over lines 1-1600.
- PS_SunMask: does it read every cascade per tap (0.9 ms; needs a harness).
- Modern lighting with real roughness data (with the materials work).
- 1.98h: traffic: with the frame map, off / on (by day and at night) to see which part of the game's frame grows; at night our lamps (car headlights among them?). Our sun-shadow casters' CPU (SsAfterDraw 1.7-2.4 ms a frame) if the frame ever gets CPU-bound. The sky's other views: what they are (the log's "sky: the game's views").
- 1.98c: paint finish spreads to a traffic car pressed against the player's (PaintIsPlayer: any paint draw whose world matrix is within 3.5 m + speed of g_playerMat). A known bug the user likes: keep for now; later tell the player's draws by their mesh key (g_playerKey, rain.inc) instead of by distance.
- 1.98c: the game's moon still in the river's reflections (SkyViews 0, the game's) after SunSpriteSkip skips g_flareSh[6]/[7] in non-main views: another shader draws it there (find it: the river's sky-cube views). Deferred by the user 2026-10-29.
- 1.98k: the far mountain stays hazy / bright under a storm sky: dev.196 (better, the user). Storm clouds' steps: fine now; SkyFast 2 layers: see the notes of 2026-11-22.

## Our own eye adaptation (replace the game's; planned 2026-10-26, after 1.98)
The game's meters the whole frame's mean and pulls it to one mid-grey: a storm is brought back to a clear day's
brightness; looking at dark wet ground brightens everything, the sky in view darkens it. EyeAdapt (< 1) only damps its
answer and reads its value on the CPU (2 frames late; odd reads up to 7x off, 1.98ab's median hides them).
- Exposure from the light, not the frame: sun + sky illuminance we know (time of day, SunDeck, ovUp), as a camera's
  "sunny 16": a storm stays darker than a clear day.
- The frame's metering only as a small correction (about +/- 1 EV): centre-weighted, sky and extremes left out, the
  histogram's middle (as UE's); looking down or turning barely changes it. Night: more weight on the metering (lamps).
- Eye-like speeds: slower to dark, faster to light; no feedback (the game's own value never used).
- All on the GPU: a small pass at half res writes the 1x1 texture the game's tone mapping reads (no CPU read-back),
  the game's own value put back after (as 1.98aa's restore).
- Settings: mode (the game's / ours), how much darker a storm, the metering's range, the adaptation speed. 1.98w's
  storm darkening becomes part of it.
- First check: who else reads the 1x1 (bloom? the HUD? the odd 11.5 reads), the game's light units by time of day.
- About 2 versions: diagnostics + the exposure behind a switch; then tuning by day / storm / night shots.

## Tyre smoke (planned 2026-10-31, the user: realistic drift / burnout smoke that fills the place)
- When: drift from the player's car's motion (slip angle: velocity vs heading, from its matrices); burnout / donuts from
  the game's own tyre-smoke particle draws near the wheels (find them first: their PS / VS, where they are spawned).
- Our GPU particles: born at the wheels, grow and rise, carried back by the airflow and the wind, linger several
  seconds, fill the space in donuts; soft against the ground and walls.
- Lit by our sun, sky and lamps; self-shadowed (dense inside, bright edges in the sun), shadows of the car and walls on
  it; headlights / tail lights glow in it at night.
- The game's smoke kept or replaced by ours (a setting). Aim ~1-2 ms with a lot of smoke, ~0 without.
- Steps: 1) find the game's tyre smoke and the emit signal; 2) emit + simulate (simple shading); 3) lighting and
  shadows; 4) tuning from the user's shots.

## Ideas from the dbgskip.inc session (2026-11-07, 2.2.0-dev.33; N = first-drawn order of that run, not stable: identify by signature)
- PS 64 (DiffuseTextureSampler,|diffuseTintCol) / VS 26: tree foliage -> winter "bare trees" option by skipping it.
- PS 182 / VS 85: road markings (useful for our own traffic rules / road layer later). VS 49: road text decals (route names), VS 50: petrol-station arrow.
- PS 193 (deferred_depth,normal,AdditiveSampler,Tonemap): the global deferred lighting (sky/world light); off = dark world + trails. VS 21 likewise.
- PS 194 / VS 33: game's point lamps (parks, walls). PS 195 / VS 22: game's road spot lamps. -> dev.34 GameWallLamps / GameRoadLamps.
- PS 200: sky/horizon haze; VS 94: haze that tints clouds -> AIR option to turn off the game's haze and use ours.
- VS 24: glow of all light sources (lamp halos, light cones in the air, car lights, crane lights). PS 106: halo of all lamps -> a lamps-section toggle.
- VS 38: fences — they are transparent by day again (bug to look at). VS 47: lawns only (better grass tracking, remaining grass bugs).
- VS 57 traffic bodies, 58 player-drivable car bodies, 61 glass (windows, car glass), 87/88 player tyres+brake calipers (L/R), 89 player rims, 45 buildings & physics props, 81 physics props & litter, 80 excavators?, 91 AO?, 105 water splash effects, 19 car shading or sky.
- PS 228-231: HUD backing, HUD info, HUD glow.

## Lamp spill (dev.413, "outside cone, %")
- NewLookBake.exe: take the spill (export it in NewLook_bake_lamps.txt, f *= lerp(spill, 1, c^2) in nlbake.cpp); until then
  spots with spill > 0 are exported "on 0" and stay live.
- Far glow dots (tGlowL E[7]: a spot "dimmer from behind"): brighter from behind by the spill.
