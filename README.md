# ResourceMembrane v1.3.1 (Stamina & Magicka Ambient Membrane)

*Formerly **PowerAttackStaminaHUD** — renamed because it now covers both stamina (power-attack cost) and magicka (spell cost) thresholds.*

An SKSE-only ambient membrane indicator around your **stamina** and **magicka** bars. Zero hard dependencies (pure SKSE + native Scaleform). Designed for **Scrambled Bugs** (`powerAttackStamina = true`) and **Blade and Blunt** on stamina, and native `SpellItem::CalculateMagickaCost` on magicka. Integrates with **SKSE Menu Framework** if installed (F7 -> `ResourceMembrane` -> `General`).

## Shared membrane language
A thin luminous filament hugs the bar frame with a smooth multi-layer soft falloff halo:
- **Enough resource**: `ColorReady`.
- **Not enough resource**: `ColorLow`.
- **Near-ready cue (`NearReadyMode`)**: fires only while still below cost, inside the last `NearReadyRange` fraction of the deficit (default `0.20`).
  - `0`: off (pure two-state colors).
  - `1` (default): deficit blink — line alpha breathes (`40%..100%`, ~3.2 Hz); stops the instant you cross the threshold.
  - `2`: tail blend — blends toward `ColorReady` capped at 80% mix.
- **`FlashOnReady`** + **`FlashIntensity`** (`0.0..3.0`, default `1.0`): 0.32s pop on crossing to ready (line swell + halo boost + warm-white highlight lifted from that bar's own ready color). `FlashIntensity` scales pop strength without changing timing; `0` disables the pop.

## Tabs in the in-game menu
Clean three-tab layout (`igBeginTabBar` via SKSE Menu Framework exports, automatic stacked fallback if exports are absent):
1. **Stamina**: stamina enable, drawn-only toggle, dual-wield mode, split style, stamina color preset + custom pickers, near-ready & flash settings, stamina X/Y/width fit sliders.
2. **Magicka**: magicka enable, drawn-only toggle, split / dual-cast / concentration toggles, magicka color preset + custom pickers, magicka path display/reset and X/Y/width fit sliders.
3. **Appearance & Fit**: shared line thickness, halo spread/intensity, frame offset and opacity, outer-frame preference, HUD path probe/binding, INI reload/reset, language selector.

Color pickers are **only shown for custom colors** (when current ready/low pair does not match one of the 12 presets, or `Custom` is chosen). Picking a preset immediately collapses the pickers.

## v1.3.1 final polish
- Fixed **Custom color picker deadlock**: choosing `Custom` in the preset dropdown now always reveals the two color pickers immediately (keeping current colors as starting point); picking a numbered preset collapses them again. INI reload/reset resets custom-picker mode.
- `SplitStyle` selector is now also available in **Appearance & Fit** so magicka split style remains adjustable even when stamina `DualWieldMode = 2`.
- Stamina membrane **auto-hides when both hands hold non-power-attack items (e.g. two spells / staff + spell)** and requires a stamina-capable hand (melee weapon, bow/crossbow, shield, or bare fist). Unified cost uses the capable hand (e.g. left-hand power cost when right hand holds a spell).
- Weapon drawn check uses version-aware `AsActorState()->GetWeaponState()` (no static inheritance offset mismatch on runtime 1.6.1170).
- Non-capable hands skip `GetAttackStamina` calls; probe button/hints updated in all 17 languages to document `[S]`/`[M]` bindings; removed unused `GetConfigPath` export.

## Drawn-only auto-hide & independent enable toggles (v1.3.0)
- Master `Enabled` switch sits at the top of the menu at all times.
- Per-resource toggles: `StaminaEnabled` (default `true`) and `MagickaEnabled` (default `true`) — you can run stamina-only, magicka-only, or both.
- **`StaminaOnlyWhenDrawn`** (default `true`) and **`MagickaOnlyWhenDrawn`** (default `true`): membranes hide while weapons/hands are sheathed (`Actor::IsWeaponDrawn()` is false). For magicka this also prevents glowing when spells remain assigned to hand slots but sheathed. Turn off either toggle if you prefer a persistent membrane.
- Additionally, magicka membrane **hides whenever neither hand has an applicable spell** and follows the HUD bar's own visibility/alpha (respects TrueHUD auto-fade).

## Stamina dual-wield & two-handed behavior
- `DualWieldMode` (default `3`):
  - `3`: Split hand-position mapping — left half = left hand / RMB cost, right half = right hand / LMB cost.
  - `0`: Split button mapping — left half = LMB / right hand cost, right half = RMB / left hand cost.
  - `2`: Unified max — bright only when both hands are ready. *(Legacy `1` -> `2`.)*
- Split is active **only** when left hand holds a melee weapon AND **neither hand holds a two-handed or bow/crossbow weapon type** (`kTwoHandSword` = greatsword, `kTwoHandAxe` = battleaxe/warhammer, `kBow`, `kCrossbow`). Greatswords/axes/hammers/bows therefore always render as a **unified single rim with no center tick**.
- `SplitStyle` (split modes only):
  - `1` (default): **Center tick** — closed rim with narrow blend and center index marks. Tick core color auto-follows the seam blend lifted toward warm white (no separate tick color key). Legacy `0` auto-migrates to `1`.
  - `2`: **Smooth** — continuous gradient with per-side colored glow halves.

## Magicka gating logic
- **Eligible spells**: normal `SpellType::kSpell` spells equipped in left/right hands. Powers, lesser powers, shouts, diseases, and scrolls never gate it.
- **Fire-and-Forget** (instant casts, charge-and-release spells, one-shot buffs): gated by `SpellItem::CalculateMagickaCost(player)` vs current magicka from `ActorValueOwner`.
- **Concentration**: ignored by default (`MagickaIncludeConc = false`). Optional `true` uses 1 second of drain as reference cost.
- **Same spell both hands** (`MagickaDualCastCost = true`, default): gated by official dual-cast cost `MagicFormulas::CalcDualCastCost` (respects `GetNoDualCastModifications()`); `false` uses single-cast cost.
- **Different L/R spells** (`MagickaSplit = true`, default): left half = left-hand spell cost, right half = right-hand spell cost (hand-position mapping) with center tick; unified max cost if costs match within 0.5 or `MagickaSplit = false`.
- **Independent colors**: `MagickaColorReady` (default `C9C2E3` lilac silver) / `MagickaColorLow` (default `B85C78` dusky plum) — independent of stamina `ColorReady`/`ColorLow`.
- **Independent Scaleform overlay**: container `PASH_MembraneM` with its own 96-quad fixed pool (lazily built on first active draw) and its own flash rising-edge tracker — runs simultaneously with stamina membrane without contention.
- **Auto binding**: `MagickaBarClipPath` (empty by default) derives from stamina `BarClipPath` by replacing trailing `Stamina` with `Magicka`/`Mana`, then falls back to `playerWidget.Magicka`. Probe candidates tagged `[M]` bind magicka path; `[S]` bind stamina path.

## Compatibility & safety
- `PreferOuterFrame` (default `true`) fits `Frame`/`FrameMount` with sanity checks per bar and falls back to `Mask`; 2D rotation supported.
- Containers at `_root` depth `999` (stamina) and `998` (magicka). Fixed pools of pre-built native display objects mutated only via transform/visibility/Cxform (`kA` alpha applied in same `SetCxform`); no runtime vector rebuilding.
- All INI reads/writes and Scaleform operations execute on the main thread; INI hot-reload ~1s, menu edits auto-save after ~0.4s idle.

## Multi-language UI
Default `sLanguage = auto` (follows Windows UI language). 18 dropdown entries: `Auto` plus `zhs`, `zht`, `en`, `ja`, `ko`, `de`, `fr`, `it`, `es`, `pl`, `ru`, `ptbr`, `pt`, `hu`, `tr`, `uk`, `ar`.

## Logs
`Documents/My Games/Skyrim Special Edition/SKSE/ResourceMembrane.log`

## Install
Copy the `SKSE` folder from the release archive into your Skyrim Special Edition / Anniversary Edition `Data` folder, or install the archive with Vortex / Mod Organizer 2. No ESP, no save data written.

## Building
`cmake -S . -B build && cmake --build build --config Release` (vcpkg manifest mode; CommonLibSSE-NG is pulled as a submodule dependency). Output: `build/Release/ResourceMembrane.dll`.

## License
Copyright (C) 2026 QINHEQWE.

This mod is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version. It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

The full, unmodified GPL-3.0 text is in [LICENSE.txt](LICENSE.txt) and at <https://www.gnu.org/licenses/gpl-3.0.txt>.

This plugin links CommonLibSSE-NG (GPL-3.0-or-later with Modding and Linking exceptions).
