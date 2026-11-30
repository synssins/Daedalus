# Daedalus

## Description

Daedalus is a wall-tablet dashboard system for Home Assistant. It has two components:

- **Daedalus Workshop** is a Home Assistant add-on. It stores dashboard designs, manages registered tablets, and
  provides the dashboard editor.
- **Daedalus Panel** is a tablet app. It discovers the Workshop over mDNS, registers with it, and renders the
  assigned design. The design is cached on the tablet, so the app starts when the Workshop is unreachable.

Tablets do not store a Home Assistant token. Each tablet is issued its own key and connects to Home Assistant
through the Workshop. Removing a tablet in the Workshop revokes its key.

![Dashboard rendered by Daedalus Panel](docs/img/dash-home.jpg)

## Features

### Dashboards

Tiles are placed freely on the grid and can be grouped by room or by function. A dashboard has one or more pages.
Each tile can use the theme or its own look: fill, gradient, transparency, frosted glass, border, corner radius,
shadow style.

![Dashboard page with a camera tile](docs/img/dash-outside.jpg)

### Controls

A light button follows the light. A light that only switches is toggled by a tap. Any other light opens a popup
with the controls that Home Assistant reports for it: level, colour temperature, colour, effects. Setting a value
on a light that is off switches it on at that value. A button design can show the colour and level of a lit light
on the button. Select entities on the same device as the light, such as presets, are shown
as lists in the popup.

A light group whose members Home Assistant reports opens the same popup for the whole group and lists its
members, each of which opens by itself. On a room page, the group that holds the most lights of the room is shown
as **All lights**, a smaller group inside the room is shown as one button, and its members are not shown
separately. A group that does not report its members, such as a Zigbee2MQTT group, is treated as one light.

The **Scenes** button holds the scenes of a room, a floor, or the whole house. A tap drops a list from the button
and choosing a scene sets it. A scene button is lit while the lights are in the state the scene stores, and no
longer when one of them is changed. Where the button design shows light status, the lit button shows the scene's
lights from left to right in their stored colours. Room pages show one Scenes button for the room.

**Save scene** stores the current state of the lights of a room or a floor as a Home Assistant scene, as a new
scene or over an existing one. The scene is written through Home Assistant's scene editor API by the Workshop, so
it is kept across restarts and remains editable in Home Assistant. Lights, remotes, televisions and receivers are
stored.

Locks, garage doors and alarm panels ask for confirmation before acting. Where Home Assistant requires a code for
the entity, a PIN pad is shown and Home Assistant checks the code. The confirmation is a panel setting.

Thermostats, blinds and other covers, fans and media players open the same popup with the controls each one
reports: target temperature and modes; position, tilt, open, stop and close; speed, preset, oscillation and
direction; volume, transport, mute, source and sound mode with the current artwork.

Numbers open a bar over their range. Selects drop their options from the button. Text, time and date entities open
an entry field that uses the device's keyboard and pickers. Counters, timers, robot vacuums and lawn mowers open
their actions. Valves, humidifiers and water heaters open their level and modes. A siren and an update ask for
confirmation.

**Calendar**, **To-do list** and **Forecast** tiles show upcoming events of one or more calendars, the open items
of a to-do list with check-off and add, and the daily or hourly forecast of a weather entity.

The **Media player** tile shows the picture and title of what is playing with previous, play or pause, and next.
The picture opens the media browser of that player, as Home Assistant provides it: folders open, items play. Search is shown where Home Assistant offers it for the player or the folder, and uses
Home Assistant's search. Pictures are fetched through links signed by Home Assistant. The title opens the player's
controls.

Where Home Assistant marks a player as able to join a group, the controls and the media browser list the other
players of the same integration that can join. A name joins or leaves the group through Home Assistant's join and
unjoin services, and each listed player has its own volume bar. The tile shows how many other players play along.

The **Remote** tile opens a remote control for a `remote` entity: power, volume, channels, the four directions with
OK, back, home, menu, play, sources and activities. Button commands are mapped for the Android TV Remote, Samsung
TV, Roku, Apple TV, Bravia and webOS integrations; other remotes show power and activities. Volume and source use
the media player on the same device, or a media player chosen in the editor. A held volume, channel or direction
button repeats. Televisions and receivers are stored in a saved scene as on or off with volume and source.

**Value**, **Gauge** and **Chart** tiles show an entity: its state in large type, a number against a range, or its
history over 1 hour to 7 days. Binary sensors are shown in the words of their device class, such as Open and
Closed for a door.

The **Battery** button lists battery sensors with the lowest first. A light or switch button can show the
battery level of its device where the device reports one.

The alarm panel button opens the arming modes that the Home Assistant alarm entity supports.

### Fonts

Five fonts are included and served by the Workshop: Inter, Nunito, Jost, Gelasio and JetBrains Mono. Panels use
these on every device; no font of the device is used. A font file (TTF, OTF, WOFF) can be added in the theme
editor and is then listed with the five. A theme saved with one of the earlier device fonts is shown in the
nearest of the five.

### Editor

![Dashboard editor](docs/img/editor.jpg)

- Snap-grid layout with drag and resize.
- Tiles are added by device type (light, switch, lock, media player and others) or, under **Advanced**, by tile type.
- Live preview that uses the tablet renderer and current Home Assistant state.
- Tile types: clock, weather, people, alerts, entity, scene, room, media, camera, page link, text, picture,
  multi-device button, alarm panel, scenes, save scene, battery, value, gauge, chart, calendar, to-do list, forecast, remote, voice assistant.
- Theme settings: background image, tile fill, corner radius, glass effect.
- Designs can be fitted to other screen sizes and orientations.
- Saved changes are pushed to tablets within a few seconds.

### Overlays

30 animated overlays are included. An overlay is drawn over the dashboard and interacts with the tile layout.
Examples: snow, rain, fireflies, koi, vines, goose, tank battle, walkers.

Live demo: [overlay test page](https://synssins.github.io/Daedalus/web/fx-demo.html?kind=snowcrew,goose&opt=always:true).
The overlay is selected in the list under the dashboard. The tiles on this page are not connected to any device.

| | |
| --- | --- |
| ![Snow Crew overlay](docs/img/fx-snowcrew.jpg) Snow Crew | ![Train overlay](docs/img/fx-train.jpg) Train |
| ![Goose taking a tile](docs/img/fx-goose-steal.jpg) Goose taking a tile | ![Goose chasing the Snow Crew](docs/img/fx-goose-crew.jpg) Goose chasing the Snow Crew |
| ![Goose derailing a train](docs/img/fx-goose-train.jpg) Goose derailing a train | ![Walkers overlay](docs/img/fx-walkers.jpg) Walkers |

## Installation

### Daedalus Workshop

1. In Home Assistant, open **Settings > Add-ons > Add-on Store > Repositories**.
2. Add `https://github.com/synssins/Daedalus`.
3. Install **Daedalus Workshop** and start it.
4. Open **Daedalus** in the sidebar.

Supported architectures: amd64, aarch64. The add-on uses the host network on port 8722 and is advertised over mDNS
as `_daedalus._tcp`.

### Daedalus Panel

The app is not distributed through the App Store. The current build targets iPadOS 15 and is installed over SSH on
a jailbroken device.

1. Push the repository to GitHub. The `build` workflow compiles the app and uploads `DaedalusPanel.app.tar` as an
   artifact.
2. Place the SSH private key for the tablet's `mobile` user at `~/.ssh/ipad_panel_ed25519`.
3. Run the deploy script:

```powershell
.\deploy.ps1 -Ip <tablet address>
```

`deploy.ps1` downloads the latest build artifact, installs it over SSH, and launches the app. The `-WebOnly` switch
copies only the `web` folder.

### Daedalus Panel on ESP32

`esp32/` holds a panel firmware for the Waveshare ESP32-S3-Touch-LCD-7B (1024 × 600), built with ESP-IDF 5.5 and
LVGL 9. The firmware joins WiFi from a list on its screen, discovers the Workshop over mDNS, registers like a
tablet, and draws the assigned design. It implements a subset of the tile types.

```sh
cd esp32
idf.py -p <port> flash
```

Later firmware is fetched over the network. The Workshop serves one firmware file per board type; a panel fetches
the file when its build differs and returns to the previous firmware when the new one does not reach the Workshop
within three minutes. A firmware file is uploaded with `PUT /admin/api/firmware/waveshare-s3-7b`.

The firmware contains a JavaScript runtime (quickjs-ng) and no tiles or popups of its own. The Workshop serves
the engine script (`web/mcu.js`), and the panel runs it, so tiles and popups change without new firmware. The
script applies themes, button designs and backgrounds from the theme editor. `PUT /admin/api/script` replaces the
served script with an uploaded one; `DELETE /admin/api/script` returns to the served one. Script test:
`node tests/mcu-test.js`.

The panel keeps the last engine script, design and font in its flash. At power-on the panel is drawn from flash
before the network is joined, and stays on the screen while the Workshop does not answer. A start that follows a
crash skips the kept copy and fetches all three again.

Pictures are fetched through the Workshop at the size they are shown: `/api/picture?w=132&h=132&src=<address>`,
asked for with the panel's key. The Workshop fetches the picture, cuts it to that size, converts it to JPEG and
keeps it in its data folder. A cover of several hundred kilobytes reaches the panel as a few kilobytes.

A microSD card in the board's slot is optional. With a card formatted as FAT32, the panel keeps the pictures it
has shown and the folder lists of the media browser in the folder `daedalus` on the card. A folder opened before
is shown from the card and updated when Home Assistant has answered. The card is not formatted by the panel.
Deleting the folder `daedalus` empties what is kept.

`esp32/sim` builds the same engine files, LVGL and JavaScript runtime as a PC program without a window, for
looking at a panel and operating it by command: the picture is written to a PNG file and a touch is given as a
line of text. It registers with the Workshop as a device of its own. Build with CMake and a C compiler after an
`idf.py build` has fetched the components; `--script` runs an engine script from a file.

The panel's orientation is a property of the design: **Orientation** and **Inverted** in the editor's Dashboard
tab. The firmware turns display and touch to match.

The screen's light is set in the same place, for every kind of panel. **Dim screen** lowers the backlight to a
level after a number of minutes without a touch; **Screen off** switches it off after a number of minutes. A touch
restores it. A touch on a screen that is off only wakes it. The tablet apps set the device's own brightness; a
television, whose light an app cannot set, is covered in black instead. **Wake on camera** restores the light when
the tablet's camera sees movement. The camera is open only while the screen is dimmed or off, and the picture
stays on the tablet. The ESP32 panel has no camera.

## Usage

1. Open Daedalus Panel on a tablet on the same network as Home Assistant. The tablet is listed under **Tablets**
   as waiting.
2. Select **Approve** and assign a design.
3. Open the design in the editor, make changes, and select **Save**.

The Workshop also serves the rendering engine to tablets. Updating the add-on updates the engine on all tablets.
The app requires reinstallation only for changes to native code.

## Development

Run the Workshop locally against a Home Assistant instance:

```sh
cd addon
HA_URL=http://homeassistant.local:8123 HA_TOKEN=<long-lived token> DAEDALUS_MDNS=0 \
  uv run --with-requirements requirements.txt python -m server
```

The editor is served at `http://127.0.0.1:8722/`. `DAEDALUS_MDNS=0` disables mDNS advertising, so tablets do not
connect to the development instance.

- Store tests: `python addon/tests/test_store.py`
- Scene capture tests: `python addon/tests/test_scenes.py`
- Picture tests: `uv run --with-requirements addon/requirements.txt python addon/tests/test_picture.py`
- Overlay test page: `web/fx-demo.html?kind=walkers`
- Popup and confirmation tests: `node tests/guard-test.js`. The test uses a development Workshop on port 8723,
  invented entities, and records service calls without sending them.

## Repository layout

| Path | Description |
| --- | --- |
| `Sources/` | Tablet app shell (Swift, WKWebView) |
| `web/` | Renderer: tiles, overlays, voice assistant |
| `addon/server/` | Workshop server (Python, aiohttp) |
| `addon/studio/` | Workshop page and editor |
| `addon/renderer/` | Copy of `web/` served by the add-on |

## Credits

Fonts in `web/fonts`: Inter, Nunito, Jost, Gelasio and JetBrains Mono, each under the SIL Open Font License; the licence
of each is beside it. The files in `web/fonts/static` are fixed-weight copies made from them.

Background photo in the screenshots: "Snowy mountains at dusk" by Nitish Meena, CC0, via Wikimedia Commons.
