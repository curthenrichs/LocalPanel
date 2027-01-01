# LocalPanel

Arduino library (`LocalPanel`) for WiFi setup and saved settings on ESP8266. Used by the grow light, the air purifier
and both binary switch examples. It was called `local-node` until 2026-12-31, the older specs still say so.

It must not know the Polip protocol. The sketches connect the two libraries.

## Working rules

- Work only from an approved ticket, one at a time. The owner reviews each diff before it is committed.
- Ask before changing the login, saved settings or dependencies.
- Report other bugs and ideas instead of fixing them along the way.
- Do not wait on the network in `local_panel_begin()` or `local_panel_update()`.
- Say what was compiled, what was tested, and what was tried on real hardware. These are different claims.

## Files

| File | Contents |
|---|---|
| `local-panel.h` | What sketches include |
| `local-panel.*` | Public functions. Carries out what the logic decides |
| `local-panel-logic.*` | When to try a network, when the setup network is open, all wait times. No WiFi calls |
| `local-panel-settings.*` | Checks and stores settings |
| `local-panel-web.*` | Settings page, login, search for networks |
| `local-panel-dashboard.*` | Page and API to control the device |

Dependencies: the ESP8266 core only. Spec and plan are in `docs/superpowers/`.

## Tests

Kept outside this repo on purpose, in `local_panel_tests/` in the Arduino sketchbook folder, see its README. Do not add
test sketches here.

## Behaviour to know

- Raise `SETTINGS_VERSION` when `local_panel_settings_t` changes, and take over the old version as `_loadVersion1` does.
  Otherwise the owner has to set up the device again.
- Settings and the data of the sketch share one flash sector. Always open `EEPROM` with `EEPROM_SIZE`, saving erases
  whatever is behind the opened part.
- The stack has only 4 KB, and the settings take about 0.5 KB. Do not make copies of them, or of `local_panel_t`, on the stack.
- The time comes from the time service of the core, which runs in the background and repeats every hour.
- The key is shown nowhere. The page only says whether one is saved.
- An empty `serverUrl` means the default of the sketch.
- `WiFi.persistent(false)`: the chip's own copy of the network is only read, for devices that used WiFiManager.
  `local_panel_settings_erase()` clears it too, and must wait for it: the chip forgets a network in use only a moment later.
- Leave the old network before joining a new one, otherwise the old connection counts as success.
- The chip cannot search and join at the same time, so a search waits for the end of a try.
- Only requests to `/settings` count as using the page. Phones check for internet by themselves.
- On the setup network the page has no login. `local_panel_is_setup_client()` decides that. The address a client connected
  to is not enough: the chip answers on the home network for the address of its setup network too.
- The core's web server can wait forever for a broken `multipart/form-data` request, before any of our code runs. A timer
  restarts the chip after 30 s.
- The core's login keeps one nonce for all clients and does not compare the signed address with the requested one. Someone
  who can read the traffic can repeat a login until the next refused request. Two devices using the page in turn may be
  asked for the password again.
- Every form needs the form code, and all text from outside must go through `local_panel_escape_html()`. Network names come
  from anyone nearby.
- The API needs the header `X-Local-Panel: 1` to set something. Browsers do not let other websites send it, so do not
  answer `OPTIONS` requests or add CORS headers.
- Only setting something counts as using the page. The dashboard reloads the state every 5 s, and that must not stop the
  WiFi tries.
- A new setup password applies to the login at once, and to the setup network the next time it opens.
- Joining a network and opening the setup network each pause `loop()` for up to 1 s, inside the chip's own code.
