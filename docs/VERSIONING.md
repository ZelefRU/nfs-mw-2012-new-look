# NewLook: how versions are numbered (from 2.0.0, 2026-11-01)

## Why it changed
Up to 1.98 the versions looked like decimals (1.07 ... 1.98). They were running out (after 1.99 comes nothing that
reads well). Letters were used for two different things:
- test builds before a release (1.98a ... 1.98ab);
- after 1.98, again from "a", for both a fix zip for a player (1.98a, 1.98b) and a long run of new features (1.98c,
  31 test builds).
So "1.98a" means two different builds, and "1.98c" says nothing about how much changed.

## The scheme: MAJOR.MINOR.PATCH, plus -dev.N for test builds
- **MAJOR**: a big break. Old settings files no longer fit, the mod is renamed or rebuilt, or a release changes the
  look as a whole. 2.0.0 is the first one under this scheme (the 1.x numbers ran out; the release is large: our eye
  adaptation, the river, paint finishes, solid grass).
- **MINOR**: each published release that adds features or settings: 2.1.0, 2.2.0, ...
  The menu's green dots mark what is new since the last published one.
- **PATCH**: a published release that only fixes things, with no new settings: 2.0.1 (for example a quick fix for
  one player's graphics card).
- **-dev.N**: test builds of the next version, before it is published: 2.1.0-dev.1, 2.1.0-dev.2, ... N goes up by
  one for each build installed for testing and is never reused. When it is published, the suffix is dropped
  (2.1.0).
- A number is never used twice. No letters.

## Where it lives
- `src/newlook.cpp`: `#define NL_VERSION`. The menu's title, the log's first line and the bench / profile files
  read it.
- MODLOG headings: `## 2.1.0-dev.3 (date): what`. Backups: `*_v2.1.0-dev.3.*.bak`.
- Release texts and zips: `publish/nexus/update_<version>.txt`, `publish/github/release_<version>.md`,
  `publish/release/NewLook_<version>.zip`.
- The "new since" in the menu's legend: the last published version.
