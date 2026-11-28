# Test Element IDs

The IDs e2e tests use to find, click and read plugin controls through the test harness
(`tests/e2e/multiscoper_test_utils.py`, HTTP API on `localhost:8765`). Every ID below is
registered by the code; the `ElementIdDocLint` ctest (`scripts/element_id_doc_lint.py`, label
`lint`) fails when a documented ID is one the code never builds.

## Naming

- `{area}_{control}` in camelCase: `sidebar_options_tooltipsToggle`, `configPopup_nameField`.
- The suffix names the control: `Btn`/`Button`, `Toggle`, `Dropdown`, `Slider`, `Field` (text entry),
  `Display` (read-only label).
- A part inside a control appends `_{part}` to its parent's ID: a segmented control's segments
  (`sidebar_timing_modeToggle_time`), a colour picker's hex field (`..._hex`), a pane selector's
  dropdown (`..._dropdown`).
- `{placeholder}` marks the part computed at run time: `{index}` is a 0-based display position,
  `{paneId}` the pane's ID from the state API.

## When elements exist

Opening the editor registers everything below, dialogs included: each dialog is built once and
hidden. Check `visible` (or `client.wait_for_visible`), not existence, to know whether a dialog or
a collapsed section's controls are on screen. Expand a sidebar section by clicking its ID
(`sidebar_oscillators`, `sidebar_timing`, `sidebar_options`).

Each pane registers the same `pane_*` child IDs; a lookup returns the control of the pane that
registered first. Address another pane through `pane_{paneId}` bounds, or the per-track routes
(`get_element_for_track`, `click_on_track`) for other plugin instances.

## Registry

### Sidebar
| ID | Owner | What it is |
|----|-------|------------|
| `sidebar` | SidebarComponent | Sidebar container |
| `sidebar_resizeHandle` | SidebarComponent | Drag handle that resizes the sidebar |
| `sidebar_oscillators` | SidebarComponent | Oscillators section header (click to expand) |
| `sidebar_timing` | SidebarComponent | Timing section header (click to expand) |
| `sidebar_options` | SidebarComponent | Options section header (click to expand) |

### Oscillators section
| ID | Owner | What it is |
|----|-------|------------|
| `sidebar_addOscillator` | OscillatorSidebarSection | Opens the Add Oscillator dialog |
| `oscillatorList` | OscillatorListComponent | List of oscillators |
| `sidebar_oscillators_item_{index}` | OscillatorListItem | Oscillator row at that display position |
| `sidebar_oscillators_item_{index}_name` | OscillatorListItem | Name; double-click to rename |
| `sidebar_oscillators_item_{index}_vis_btn` | OscillatorListItem | Show/hide the trace |
| `sidebar_oscillators_item_{index}_settings` | OscillatorListItem | Opens the oscillator config popup |
| `sidebar_oscillators_item_{index}_delete` | OscillatorListItem | Deletes the oscillator |
| `sidebar_oscillators_item_{index}_mode` | OscillatorListItem | Processing-mode buttons (shown on the selected row) |

### Timing section
| ID | Owner | What it is |
|----|-------|------------|
| `sidebar_timing_modeToggle` | TimingSidebarSection | TIME / MELODIC segmented control |
| `sidebar_timing_modeToggle_time` | TimingSidebarSection | TIME segment |
| `sidebar_timing_modeToggle_melodic` | TimingSidebarSection | MELODIC segment |
| `sidebar_timing_intervalField` | TimingSidebarSection | Time interval in ms (TIME mode) |
| `sidebar_timing_noteDropdown` | TimingSidebarSection | Note interval (MELODIC mode) |
| `sidebar_timing_syncToggle` | TimingSidebarSection | Sync to host tempo (MELODIC mode) |
| `sidebar_timing_bpmField` | TimingSidebarSection | Manual BPM while not synced |
| `sidebar_timing_bpmDisplay` | TimingSidebarSection | Host BPM while synced |
| `sidebar_timing_waveformModeDropdown` | TimingSidebarSection | Waveform mode: Free Running, Restart on Play, Restart on Note, Triggered |
| `sidebar_timing_triggerLevelField` | TimingSidebarSection | Trigger level (Triggered mode) |
| `sidebar_timing_triggerEdge` | TimingSidebarSection | Trigger edge segmented control (Triggered mode) |
| `sidebar_timing_triggerEdge_rising` | TimingSidebarSection | Rising edge |
| `sidebar_timing_triggerEdge_falling` | TimingSidebarSection | Falling edge |
| `sidebar_timing_triggerEdge_both` | TimingSidebarSection | Either edge |

### Options section
| ID | Owner | What it is |
|----|-------|------------|
| `sidebar_options_gainSlider` | OptionsSection | Display gain |
| `sidebar_options_autoScaleToggle` | OptionsSection | Auto-scale traces |
| `sidebar_options_gridToggle` | OptionsSection | Show grid |
| `sidebar_options_layoutDropdown` | OptionsSection | Pane column layout |
| `sidebar_options_themeDropdown` | OptionsSection | Theme |
| `sidebar_options_editThemesButton` | OptionsSection | Opens the theme editor |
| `sidebar_options_gpuRenderingToggle` | OptionsSection | GPU (OpenGL) rendering |
| `sidebar_options_qualityPresetDropdown` | OptionsSection | Capture quality preset |
| `sidebar_options_bufferDurationDropdown` | OptionsSection | History length kept for scrubbing |
| `sidebar_options_autoAdjustToggle` | OptionsSection | Adjust capture quality to fit the memory budget as sources come and go |
| `sidebar_options_statusBarToggle` | OptionsSection | Show the status bar (user preference, every instance) |
| `sidebar_options_tooltipsToggle` | OptionsSection | Show tooltips (user preference, every instance) |

### Panes
| ID | Owner | What it is |
|----|-------|------------|
| `pane_{paneId}` | PaneComponent | A pane |
| `pane_nameLabel` | PaneHeader | Pane name; double-click to rename |
| `pane_closeBtn` | PaneHeader | Removes the pane |
| `pane_holdBtn` | PaneActionBar | Hold (freeze) the display |
| `pane_statsBtn` | PaneActionBar | Shows the statistics overlay |
| `pane_body` | PaneBody | Trace area; sideways scroll (or Shift + wheel) moves a held view back in time |
| `pane_historyTimeline` | HistoryTimeline | Scrubber under a held pane (visible only while held) |
| `pane_liveBtn` | HistoryTimeline | Releases the hold (Live) |
| `crosshairOverlay` | PaneBody | Crosshair readout while the mouse is over the trace |
| `statsOverlay` | StatsOverlay | Per-pane statistics |
| `statsOverlay_resetBtn` | StatsOverlay | Resets the statistics |

### Add Oscillator dialog
| ID | Owner | What it is |
|----|-------|------------|
| `addOscillatorModal` | DialogManager | Modal window |
| `addOscillatorDialog` | AddOscillatorDialog | Dialog content |
| `addOscillatorDialog_sourceDropdown` | AddOscillatorDialog | Source |
| `addOscillatorDialog_nameField` | AddOscillatorDialog | Name |
| `addOscillatorDialog_paneSelector` | AddOscillatorDialog | Target pane |
| `addOscillatorDialog_paneSelector_dropdown` | PaneSelectorComponent | Target pane dropdown |
| `addOscillatorDialog_colorPicker` | AddOscillatorDialog | Trace colour |
| `addOscillatorDialog_visualPresetDropdown` | AddOscillatorDialog | Visual preset |
| `addOscillatorDialog_okBtn` | AddOscillatorDialog | Adds the oscillator |
| `addOscillatorDialog_cancelBtn` | AddOscillatorDialog | Closes without adding |

### Oscillator config popup
| ID | Owner | What it is |
|----|-------|------------|
| `configModal` | DialogManager | Modal window |
| `configPopup` | OscillatorConfigDialog | Popup content |
| `configPopup_closeBtn` | OscillatorConfigDialog | Close |
| `configPopup_nameField` | OscillatorConfigDialog | Name |
| `configPopup_sourceDropdown` | OscillatorConfigDialog | Source |
| `configPopup_paneSelector` | OscillatorConfigDialog | Pane |
| `configPopup_paneSelector_dropdown` | PaneSelectorComponent | Pane dropdown |
| `configPopup_modeSelector` | OscillatorConfigDialog | Processing-mode segmented control |
| `configPopup_modeSelector_stereo` | OscillatorConfigDialog | Stereo |
| `configPopup_modeSelector_mono` | OscillatorConfigDialog | Mono |
| `configPopup_modeSelector_mid` | OscillatorConfigDialog | Mid |
| `configPopup_modeSelector_side` | OscillatorConfigDialog | Side |
| `configPopup_modeSelector_left` | OscillatorConfigDialog | Left |
| `configPopup_modeSelector_right` | OscillatorConfigDialog | Right |
| `configPopup_modeSelector_goniometer` | OscillatorConfigDialog | Goniometer (stereo field) |
| `configPopup_colorPicker` | OscillatorConfigDialog | Trace colour |
| `configPopup_lineWidthSlider` | OscillatorConfigDialog | Line width |
| `configPopup_opacitySlider` | OscillatorConfigDialog | Opacity |
| `configPopup_visualPresetDropdown` | OscillatorConfigDialog | Visual preset |

### Colour, pane and theme dialogs
| ID | Owner | What it is |
|----|-------|------------|
| `colorDialogModal` | DialogManager | Colour dialog window |
| `colorDialog_swatches` | OscillatorColorDialog | Palette swatches |
| `colorDialog_picker` | OscillatorColorDialog | Colour picker |
| `colorDialog_picker_hex` | MultiScoperColorPicker | Hex entry |
| `colorDialog_okBtn` | OscillatorColorDialog | Applies the colour |
| `colorDialog_cancelBtn` | OscillatorColorDialog | Closes without applying |
| `selectPaneModal` | DialogManager | Select Pane window |
| `selectPaneDialog` | SelectPaneDialog | Dialog content |
| `selectPaneDialog_paneSelector` | SelectPaneDialog | Pane |
| `selectPaneDialog_paneSelector_dropdown` | PaneSelectorComponent | Pane dropdown |
| `selectPaneDialog_okBtn` | SelectPaneDialog | Confirms |
| `selectPaneDialog_cancelBtn` | SelectPaneDialog | Cancels |
| `themeEditorModal` | DialogManager | Theme editor window |
| `themeEditor` | ThemeEditorComponent | Theme editor content |
| `themeEditor_themeList` | ThemeEditorComponent | Themes |
| `themeEditor_nameField` | ThemeEditorComponent | Theme name |
| `themeEditor_createBtn` | ThemeEditorComponent | New theme |
| `themeEditor_cloneBtn` | ThemeEditorComponent | Duplicate the selected theme |
| `themeEditor_deleteBtn` | ThemeEditorComponent | Delete the selected theme |
| `themeEditor_importBtn` | ThemeEditorComponent | Import a theme file |
| `themeEditor_exportBtn` | ThemeEditorComponent | Export the selected theme |
| `themeEditor_applyBtn` | ThemeEditorComponent | Apply changes |
| `themeEditor_closeBtn` | ThemeEditorComponent | Close |

### Status bar
| ID | Owner | What it is |
|----|-------|------------|
| `statusBar` | StatusBarComponent | Status bar (hidden when the user turns it off) |
| `statusBar_fps` | StatusBarComponent | Frames per second |
| `statusBar_cpu` | StatusBarComponent | Processing load |
| `statusBar_mem` | StatusBarComponent | Capture buffer memory |
| `statusBar_mode` | StatusBarComponent | Rendering mode (GPU/CPU) |
| `statusBar_osc` | StatusBarComponent | Oscillator count |
| `statusBar_src` | StatusBarComponent | Source count |

## Giving a control an ID

The MultiScoper UI primitives (`MultiScoperButton`, `MultiScoperToggle`, `MultiScoperDropdown`,
`MultiScoperSlider`, `MultiScoperTextField`, ...) take the ID as a constructor argument and
register themselves:

```cpp
statusBarToggle_ = std::make_unique<MultiScoperToggle>(getThemeService(), "Status Bar", "sidebar_options_statusBarToggle");
```

A component deriving from `TestIdSupport` calls `setTestId(id)`, which registers through its
`registerTestId()` override (`MULTISCOPER_REGISTER_TEST_ID(testId_)`). A plain JUCE child is
registered by its owner with `MULTISCOPER_REGISTER_CHILD_TEST_ID(*child, "parent_child")`. The macros
(`ui/components/TestId.h`) compile to nothing outside the test harness build. Add the new ID to the
registry above in the same change; `ctest --preset dev -L lint` checks the doc against the code.

## Querying elements

```bash
curl http://localhost:8765/ui/elements                                   # every registered ID with its state
curl http://localhost:8765/ui/element/sidebar_options_statusBarToggle    # one element
curl -X POST http://localhost:8765/ui/click -H "Content-Type: application/json" \
  -d '{"elementId": "sidebar_addOscillator"}'
curl -X POST http://localhost:8765/ui/slider -H "Content-Type: application/json" \
  -d '{"elementId": "sidebar_options_gainSlider", "value": -6.0}'
```

In tests use the client (`client.click(id)`, `client.toggle(id, True)`, `client.get_element(id)`);
an element's JSON has `testId`, `visible`, `showing`, `enabled`, `bounds`, its control state
(`toggled`, `value`, `selectedText`, `text`, ...) and `tooltip` when it has one.
