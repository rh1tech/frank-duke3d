# Vendored sources

| Directory | Upstream | Commit |
|---|---|---|
| jfduke3d | https://github.com/BSzili/jfduke3d (branch amiga) | caaa4a0edcede399be8227d33abef3eced1af703 |
| jfduke3d/jfbuild | frank-shadowwarrior's `third_party/jfsw/jfbuild`, itself frank-blood's: https://github.com/BSzili/jfbuild (branch amiga) 1e5b708c5096071e1ffc379aff40d183bf559cd5 with frank-blood's and frank-shadowwarrior's changes | frank-shadowwarrior (working tree of 2026-11-20) |
| jfduke3d/jfaudiolib | the same way: https://github.com/BSzili/jfaudiolib (branch amiga) e424f0e585f7562acdf1e18900b656bd8e86a35d with frank-blood's changes | frank-shadowwarrior |
| jfduke3d/jfmact | the same way: https://github.com/BSzili/jfmact 1f0746a3b9704906669d8aaed2bbb982053a393e | frank-shadowwarrior |
| apogee_opl, emu8950 | frank-shadowwarrior's (frank-blood's) `third_party/apogee_opl`, `third_party/emu8950` | frank-shadowwarrior |

jfduke3d pins jfbuild 67f1010b4bdfcb6c72eddfeab3129111c21134d1, 11 commits
after frank-blood's base and none of them touching what the game uses (Haiku
support, the editor, KenBuild audio, `fstatat` in directory listings);
jfaudiolib and jfmact at the same commits as frank-blood's. Here it builds on
frank-shadowwarrior's copies instead: the same engine as frank-shadowwarrior
and frank-blood, with the RP2350 work already in it. Left out of jfduke3d:
`xcode`, `installer`.

Local changes are listed in `MODIFICATIONS.md`. As in frank-shadowwarrior,
`NB_SMALL` replaces most `__AMIGA__` conditionals (small-machine code paths);
`__AMIGA__` is kept only where the code is AmigaOS-specific.
