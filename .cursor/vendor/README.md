# Cursor skill upstreams

GitHub skill packs live here as **git submodules**. Cursor still loads
`.cursor/skills/<name>/SKILL.md` (a short stub that points at the submodule
file). Windows cannot create git symlinks without Administrator, so stubs
are used instead of directory links.

| Submodule | Remote | Pin |
|-----------|--------|-----|
| `gstack` | https://github.com/garrytan/gstack.git | `098b986` (`main`) |
| `caveman` | https://github.com/JuliusBrussee/caveman.git | `c1b12c1` (`main` / v5.1.0+) |
| `ponytail` | https://github.com/DietrichGebert/ponytail.git | `ebd8654` (`main`) |
| `anthropic-skills` | https://github.com/anthropics/skills.git | `c82f95b` (`main`) |
| `mattpocock-skills` | https://github.com/mattpocock/skills.git | `f72828b` (`main`) |
| `vercel-labs-skills` | https://github.com/vercel-labs/skills.git | `71e158f` (`main` / v1.10.1) |

Update one pack:

```powershell
git submodule update --remote .cursor/vendor/gstack
git add .cursor/vendor/gstack
```

Clone with skills:

```powershell
git clone --recurse-submodules https://github.com/BearThreeStones/Blunder-Engine.git
# or after a normal clone:
git submodule update --init -- .cursor/vendor
```

`gstack/bin` dist builds, `browse/dist`, and `design/dist` stay gitignored
upstream and are not part of the pin (same binaries skipped when we copied
markdown only).
