# Changelog

## 1.5.0

### New

- **BodySlide presets** (Presets page): pick a soft and an erect BodySlide preset, for you or for any NPC that comes from a plugin. Every slider that differs between them moves from the soft value to the erect value with arousal. Build your body with the erect preset.
  - Works alongside your slider list; a slider switched on in the list wins. **Turn off my slider list** leaves the shaping to the presets, and **Override presets** on a listed slider keeps that one working.
  - Each preset slider has its own switch, and one switch turns them all on or off. The preset list has a name filter.
  - Low and High weight are blended by each character's weight, and a weight change in RaceMenu is picked up at once.
  - Inverted sliders and slider defaults are read from your BodySlide slider sets, so they move the right way.
- **Bone transforms** (You page, your character only): size, thickness, length, yaw, pitch and roll for each genital part, each with a low-growth, a full-growth and a body weight value. The options follow SOS Grower - Extended; do not run both.
- **Pick from the sliders being worn** (You and NPCs pages): lists the slider names built into the meshes being worn, the schlong first, with an Add button each.
- **Starts at growth** and **Ends at growth** on each listed slider: it moves only during that part of the growth.
- **All sliders** switch: turns the whole slider list off or on. It and **Shape the bones** work at once, without **Apply**.
- **Skyrim VR** (experimental, not tested in game): the same DLL now also targets Skyrim VR 1.4.15. It needs RaceMenu VR 2, not the older `skeevr.dll`, and ImGui VR Helper to show the menu in the headset.

### Fixed

- Your body no longer twitches every few seconds with Soft Body Physics while arousal creeps up or down. The length now waits until there is at least a 5% step to make, then moves smoothly.
- NPCs could keep the value of a slider removed since the save was made.
- The SMP hold is no longer requested when every slider is off.
- In the classic pages, adding or removing an NPC no longer discards unsaved edits to other NPCs.
- Slider names that differ only in upper and lower case now count as duplicates.
- NPCs show "The mod is off" when it is, and several tooltips and one warning now say what really happens.

### Good to know

- The licence is now GPL-3.0-or-later instead of MIT, as CommonLibSSE-NG, which is built into the DLL, requires. `NOTICE.md` has the details.
- The new features are set up in the control panel. The classic pages keep those settings but cannot edit them.
- NPCs created during play cannot use presets.
- Your settings and saves carry over. The INI gets new `[Presets]` and `[Bones]` sections, and `StartAtGrowth`, `EndAtGrowth` and `OverridePresets` on each slider.

## 1.4.0

- **New menu.** One **Control panel** entry with its own pages: Dashboard, You, NPCs, Settings and Help.
  - Dashboard: live arousal and length bars with marks at your growth points and SPS's erect point, status at a glance, the main switches, and quick actions.
  - You and NPCs: timing, sliders and bulge in tidy cards, with the live bars on the same page. Edits wait for **Apply** in the bottom bar; **Discard** drops them.
  - NPCs are picked from a list on the NPCs page instead of each getting its own menu entry.
  - Search box that finds any setting and jumps to it.
  - **Undo** for the last change, a dot on every setting that differs from its default with a one-click reset, and a tooltip on every control.
  - Turn off and clear, Remove NPC and Reset ask before they act.
  - UI scale slider and an animations switch (Settings page), saved in their own file, `SPSArousalMorphs_Menu.ini`.
  - Settings are now saved off the render thread.
- **Bulge under clothes** (optional, off by default): an outfit slider, `Penis_Bulge` by default, driven by arousal only while Schlongs of Skyrim conceals the penis. Available for you and for each NPC. The outfit must be built in BodySlide with that slider.
- **Older RaceMenu builds** (BodyMorph interface V4, such as RaceMenu for Skyrim 1.5.97) are now accepted, and the addon reconnects if RaceMenu missed its first message.
- If SKSE Menu Framework is too old for the new menu, the log says so and the menu is left out instead of crashing.
- **Both menus in one DLL.** The installer asks which you want: the new control panel or the classic pages of earlier versions. Switch later from the control panel's Settings page or the classic Overview page; the change takes effect after a restart. Saved in `SPSArousalMorphs_Menu.ini` (`[Menu] Style=modern` or `classic`).
- FOMOD installer: the default settings file is now optional, so upgrading no longer has to overwrite your settings.
- Your settings and saves carry over. The INI gets a new `[Bulge]` section.

## 1.3.3

- Classic SexLab scenes now hold the sliders fully extended. Classic SexLab gives SPS no scene role, so "Follow role" used to keep the pre-scene length. Needs the updated SPS that reports this.
- SexLab P+ and OStim scenes work as before.

## 1.3.2

- Menu redone: Overview, You and NPCs pages, with live status bars, clearer wording and Apply / Discard buttons.
- New INI-only settings for update speed: `NpcReadSeconds` and `PlayerUpdateSeconds`.

## 1.3.1

- New "During a scene" setting, for you and for NPCs: Follow role (default), Always fully extended, or Keep the length from before the scene. The INI gets one new line, `SceneMode`.

## 1.3.0

- NPC support: add an NPC from the crosshair in the menu; each gets its own arousal points, timings and morph list (needs SPS with API V3).
- Scene roles through SPS API V4/V5: in a SexLab or OStim scene the morph is fully extended only while the actor is penetrating.
- Runtime-created NPCs can be added; they are stored per save in the SKSE cosave, never in the INI.
- Optional temporary SMP hold while extending; with SPS API V4 the hold is taken before SPS evaluates an arousal jump.
- Renamed from SPS Retractable Addon: remove the old `SPSRetractableAddon.dll`. The old INI is read once if the new one is missing, and old RaceMenu morphs are cleared on load.
