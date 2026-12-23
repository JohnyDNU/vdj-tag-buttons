# Tag Buttons for VirtualDJ - User Guide

Tag Buttons adds a window to VirtualDJ with one button per tag from your own
list. Select tracks in the browser, press a button, and the tag is added to
(or removed from) all of them at once. The button colour shows whether all,
some or none of the selected tracks have the tag.

![Tag Buttons next to the VirtualDJ browser](screenshot.png)

## 1. Choose a file

Each package has two variants of the same plugin. Install only one.

| Your VirtualDJ | Windows file | macOS file | How the window opens |
| --- | --- | --- | --- |
| VirtualDJ Pro | `TagButtons.dll` | `TagButtons.bundle` | with the gear next to the plugin in the effects list |
| Any other licence, or if the Pro file does not show up | `TagButtonsFx.dll` | `TagButtonsFx.bundle` | when the effect is switched on |

`TagButtonsFx` is a sound effect that passes the audio through unchanged; it
exists only because VirtualDJ loads sound effects where it does not load
general plugins. Both variants work the same way otherwise.

## 2. Put it in the right folder

Close VirtualDJ first. The VirtualDJ folder is:

- Windows: `Documents\VirtualDJ`
- macOS: `~/Documents/VirtualDJ` (Documents in your home folder)

| File | Folder inside the VirtualDJ folder |
| --- | --- |
| `TagButtons.dll` / `TagButtons.bundle` | `Plugins64\Other` (or `Plugins64\AutoStart`) |
| `TagButtonsFx.dll` / `TagButtonsFx.bundle` | `Plugins64\SoundEffect` |

Create the folder if it does not exist, then start VirtualDJ.

On macOS, copy the whole `.bundle` (it is a folder). If macOS refuses to load
a downloaded bundle, run this in Terminal, with your own path:

```
xattr -dr com.apple.quarantine ~/Documents/VirtualDJ/Plugins64/Other/TagButtons.bundle
```

The macOS version has not been tried in VirtualDJ yet; please report how it
works for you.

## 3. Add your tags

1. Open the plugin window (see the table in step 1).
2. Press the gear in the window's title bar to open the settings.
3. Press `+`, type a tag and confirm. Repeat for every tag (up to 64).
4. Press the check mark in the title bar to go back to the buttons.

In the settings you can also:

- click a button to select it, then move it left or right, put it into a new
  group, or delete it;
- choose the field the tags are written to: Comment (default), User 1 or
  User 2 (the field button cycles through them);
- reload the list from its file (the circular arrow next to `+`);
- turn on the debug log (only needed when reporting a problem).

Every change is saved at once.

## 4. Tag your tracks

- Select one or more tracks in the browser and press a tag button.
- If all selected tracks already have the tag, it is removed from all of
  them. Otherwise it is added to the tracks that do not have it yet.
- Button colours: dark - no selected track has the tag; dim blue - some
  have it; bright blue - all have it.
- The buttons update when you select other tracks. The circular arrow in the
  title bar reads the selection again on demand.
- The line at the bottom says what the last press did.
- The close button (x) closes the window and switches the plugin off.

In a field the tags look like `#Opener #Warm-up`; whatever else the field
holds is kept. A space inside a tag is written as `_` (`Peak Time` becomes
`#Peak_Time`).

## 5. Find tracks by tag

VirtualDJ's Quick Filters turn the tags into one-click filters above the
browser: make a Quick Filter on the field you tag (Comment, User 1 or
User 2) with the tag as its value, and the browser shows only the tracks
that have it. The "Tags" dropdown above the browser in the screenshot is
such a filter. How to create Quick Filters (Instant Filters button at the
top right of the browser):
https://virtualdj.com/manuals/virtualdj/interface/database/search.html#quickfilter

A tag can also be used in a filter folder.

For the tags to be written into the audio files themselves, and not only
into VirtualDJ's database, turn on `setTagsAuto` in VirtualDJ's settings.

## Good to know

- The plugin uses VirtualDJ's **sidelist** as temporary space while it edits
  tracks, and clears it afterwards. If you keep your own tracks in the
  sidelist, the plugin refuses to work until it is empty, so nothing of
  yours is lost.
- The window follows VirtualDJ's interface language and colour scheme.
- A track whose field holds a backtick, a control character or both kinds
  of quotes cannot be changed; such tracks are skipped and the status line
  says how many.

## The tag list file

The buttons are kept in `tag-buttons.txt`, next to the plugin file. You can
edit it in any text editor (close the plugin window first, or press the
reload arrow in the settings afterwards). One tag per line; an empty line
starts a new group:

```
Opener
Warm-up
Peak Time

Acapella
Instrumental
```

## Settings file

VirtualDJ keeps the field choice and the debug log switch itself, in the
plugin's `.ini` file next to it:

```
[autoparams]
Switch Debug log 0=0
String Tag field 1=comment
```

`Tag field` is `comment`, `user1` or `user2`.

## Removing the plugin

Close VirtualDJ and delete the plugin file (and, if you like,
`tag-buttons.txt`, the `.ini` file and any `tag-buttons-debug*` files) from
its folder.
