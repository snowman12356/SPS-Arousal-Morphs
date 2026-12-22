# Changelog

## 1.5.0 (in progress)

- **BodySlide presets.** New Presets page: pick a soft and an erect BodySlide preset for you or any NPC from the INI. Every slider that differs between them moves from the soft value to the erect value with arousal, with a switch per slider to leave one alone. Low and High weight are blended by each character's weight. Build your body with the erect preset. Works alongside the slider list; a slider switched on in your list wins.
- **Turn off my slider list** (Presets page): only the presets shape the body, from soft to erect. A slider you switch off in the list now also leaves that slider to the presets.
- **Override presets** switch on each listed slider: it keeps working, with its own values, when the slider list is turned off (INI `OverridePresets`).
- **Bone transforms** (You page, your character only), with the options of SOS Grower - Extended: size, thickness, length, yaw, pitch and roll per genital part, each with a low-growth, a full-growth and a weight value, plus a weight limit (INI `[Bones]`, `[Bone.<part>]`).
- **Pick from the sliders being worn** (You and NPC pages): lists the slider names built into the meshes, the schlong first, with an Add button each.
- **Starts at growth** and **Ends at growth** on each listed slider: it moves only between those two percents of growth (INI `StartAtGrowth`, `EndAtGrowth`).
- Inverted BodySlide sliders and slider defaults are handled: the mod reads the slider set each preset names, plus its add-ons, from `CalienteTools/BodySlide/SliderSets`. An unlisted slider uses the set's default like BodySlide (for example UBE's `NipplesShowUp` at 100), and an inverted slider moves the right way. The Presets page marks inverted sliders and sliders the set does not define. Negative slider values work.
- Weight check: the Presets page shows the weight the presets are blended by, read from the character's NPC record where RaceMenu keeps it. Changing weight in RaceMenu re-blends at once, for you and for NPCs.
- One switch turns all sliders in the slider list off or on, and one switch turns all preset sliders off or on. The slider list switch and **Shape the bones** work at once, without **Apply**.
- The preset list shows every preset with a name filter (OBody friendly) and is read on a worker thread, at startup only when presets are in use, otherwise when the page opens or on Refresh.
- New INI keys `[Presets] Enabled, Soft, Erect, IgnoreCount, Ignore1..` and `PresetEnabled, PresetSoft, PresetErect, PresetIgnoreCount, PresetIgnore1..` on NPC sections, plus `ReplaceList` / `PresetReplaceList`. NPCs added during play cannot use presets yet.
- **Skyrim VR** (experimental, not tested in game): the same DLL now also targets Skyrim VR 1.4.15. It needs RaceMenu VR 2, not the older `skeevr.dll`, and ImGui VR Helper to show the menu in the headset.
- Fixed: a damaged preset name could crash the game while presets were being read, and slider sets with an apostrophe in their name could be missed.
- Fixed: NPCs added during play lost **Starts at growth**, **Ends at growth** and **Override presets** when the save was loaded.
- Fixed: NPCs could keep the value of a slider removed since the save was made.
- Fixed: two NPCs with the same name can both be picked in a dropdown, and slider names that differ only in upper and lower case count as duplicates.
- Fixed: the SMP hold on a sudden arousal jump now also works with only presets or bones set, and is not requested when every slider is off.
- Fixed: in the classic pages, adding or removing an NPC no longer discards unsaved edits to other NPCs.
- Fixed: your body no longer twitches every few seconds with Soft Body Physics while arousal creeps up or down. The length now waits until there is at least a 5% step to make, then moves smoothly.
- Fixed: changing a bone's size no longer resets its animated angle and position for a moment.
- NPCs show "The mod is off" when it is, and several tooltips and one warning now say what really happens.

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
