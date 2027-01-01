# LocalPanel

**ESP8266 devices that belong to your home, not to a cloud.** List what your device can do, and this Arduino library
adds a web page, a small API and WiFi setup from a phone. The device keeps working when the internet, the server or the
WiFi is gone.

- **Never waits for WiFi.** The sketch runs at once and joins in the background.
- **WiFi setup from a phone.** The device opens its own setup network when it needs one. No passwords in the code.
- **A page and an API from one list.** Describe a control once, and it can be used from a browser and from other programs.
- **Settings page** for WiFi, server address, serial number, key, time zone and setup password.
- **Local time** with daylight saving, and a little storage for the sketch's own values.
- **No extra libraries**, only the ESP8266 Arduino core.

A server is optional. The library does not talk to one, it only keeps the address and login details for the sketch.

It is a hobby project, made for a grow light, an air purifier and a few switches. See [Pauses](#pauses) and
[Known limits](#known-limits) before you build on it.

## Quick start

1. Install the [ESP8266 core](https://github.com/esp8266/Arduino#installing-with-boards-manager), tested with 3.1.2.
2. Put this repository into the `libraries` folder of your Arduino sketchbook.
3. Flash this sketch. It puts the LED of the board on a page:

```cpp
#include <local-panel.h>

static local_panel_t panel;
static bool ledOn = false;

static String getLed() {
    return ledOn ? "on" : "off";
}

static void setLed(const String& value) {
    ledOn = (value == "on");
    digitalWrite(LED_BUILTIN, ledOn ? LOW : HIGH);      // This LED is on when the pin is LOW
}

static const local_panel_control_t CONTROLS[] = {
    {"led", "LED", LOCAL_PANEL_CHOICE, "on,off", getLed, setLed},
};

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);
    setLed("off");

    panel.name = "my-lamp";                              // Letters, digits and hyphens, up to 27
    panel.controls = CONTROLS;
    panel.numControls = sizeof(CONTROLS) / sizeof(CONTROLS[0]);
    local_panel_begin(&panel, millis());                  // Does not wait for WiFi
}

void loop() {
    local_panel_update(&panel, millis());
}
```

4. Connect it to your WiFi as described below, then open `http://my-lamp-<id>.local/`. The device's name with its id is
   also the name of its setup network.

## Set up a device

1. Join the WiFi network named after the device, for example `grow-light-a1b2`. The password is `purple-octopus-42`.
2. The settings page should open by itself. If not, open `http://192.168.4.1`.
3. Choose your network, enter its password and save. The page tells whether it worked.
4. Set your own setup password. **Everyone can look up the default one here**, and with it change the settings of a device
   nearby whenever its setup network is open.

Later, the page is at `http://grow-light-a1b2.local/settings` on your home network, or at the device's IP address. Log in
as `admin` with the setup password.

Forgot the setup password? The reset of the device, usually a button, deletes all settings.

## When the setup network is open

| Situation | Setup network |
|---|---|
| No network saved | At once |
| Not connected for 60 s, for example because the router is off | Opens, the device keeps trying to join |
| Connected again | Closes after 60 s |

The device tries to join for 20 s, then pauses for 10 s. While someone uses the settings page, it only tries again 5 min
after the last use.

## In a sketch

Set these before `local_panel_begin`. Only `name` is needed:

| Field | Purpose |
|---|---|
| `panel.name` | Kind of device, for example `grow-light`. Part of the chip's id is added |
| `panel.controls`, `panel.numControls` | What can be controlled, see [Controls](#controls) |
| `panel.defaultServerUrl` | Until the owner sets another one, for example `http://192.168.1.50:3021` |
| `panel.defaultSerial`, `panel.defaultKey` | For the server, until the owner sets others |
| `panel.defaultTimezone` | One from the list in `local-panel-settings.cpp`. US Pacific if not set |
| `panel.hooks.connectedCb` | `void f(local_panel_t* panel)`, called after joining the home network |
| `panel.hooks.serverChangedCb` | Same, called when the server address, on/off, serial number or key changed |

| Function | Purpose |
|---|---|
| `local_panel_is_connected(&panel)` | On the home network? |
| `local_panel_server_enabled(&panel)` | Does the owner want to use a server? |
| `local_panel_server_url(&panel)` | `http://host` or `http://host:port`. The pointer stays valid and always shows the address in use |
| `local_panel_serial(&panel)`, `local_panel_key(&panel)` | For the server, from the settings or `panel.defaultSerial` and `panel.defaultKey` |
| `local_panel_local_time(&tm)` | Local time. `false` until the time is known, which needs the internet after each start |
| `local_panel_data_save(&x, sizeof(x))`, `..._load` | Keeps up to 64 bytes of the sketch. Writes only if changed, but do not save every second |
| `local_panel_id(&panel)` | Name on the network, for example `grow-light-a1b2` |
| `local_panel_reset(&panel)` | Deletes all settings and restarts. Give the owner a way to do this |
| `local_panel_web_server(&panel)` | The web server on port 80, to add pages |

### Controls

```cpp
static const local_panel_control_t CONTROLS[] = {
    // name       label         type                options       get       set
    {"power",     "Power",      LOCAL_PANEL_CHOICE, "on,off",     getPower, setPower},
    {"off_after", "Off in (h)", LOCAL_PANEL_NUMBER, "0,24",       getHours, setHours},
    {"start",     "Start",      LOCAL_PANEL_TIME,   NULL,         getStart, setStart},  // "07:00"
    {"runtime",   "Runtime",    LOCAL_PANEL_TEXT,   NULL,         getTime,  NULL},
    {"home",      "Home",       LOCAL_PANEL_BUTTON, NULL,         NULL,     goHome},
};

// In setup(), before local_panel_begin
panel.controls = CONTROLS;
panel.numControls = sizeof(CONTROLS) / sizeof(CONTROLS[0]);
```

`get` is `String get()`, `set` is `void set(const String& value)`. `set` only gets values that fit the options. It must
not wait, only note what to do.

### Limits

Only one panel per sketch. Do not use WiFiManager next to it, and do not use `EEPROM` for anything else. A network that
WiFiManager saved is used as long as there are no other settings.

Pages that you add have no login, unless you check it yourself.

## API

The page is at `http://<name>.local/`, with the same login as the settings. Other programs can use the API:

```
curl --digest -u admin:<password> http://<name>.local/api/state
curl --digest -u admin:<password> -H "X-Local-Panel: 1" -d "power=on" http://<name>.local/api/state
```

Both answer with `{"id":"grow-light-a1b2","state":{"power":"on","off_after":"0"}}`, all values are text. Several values can
be set at once, separated by `&`. If one is wrong, none is set and the answer is `{"error":"..."}` with status 400.

## Pauses

Longest time between two runs of `loop()`, measured on an ESP8266 at 80 MHz:

| While | Pause |
|---|---|
| Connected, or no network in range | 15 ms |
| Showing the page, saving, searching for networks | up to 90 ms |
| **Joining a network, once each time** | 0.9 s |
| **Opening the setup network** | 1 s |

The two long ones happen inside the chip's own WiFi code. A sketch that times something shorter, such as the press of a
button, must allow for them.

A slow or broken request can hold up `loop()` for longer, because the core's web server waits for the rest of it, even
before the login. If one request takes more than 30 s, the chip restarts. This also applies to pages that you add.

## Known limits

- 2.4 GHz networks only. No HTTPS, so what you type on your home network travels unencrypted. The login itself does not
  send the password in readable form.
- Saved passwords are not shown anywhere, but they are not encrypted in the chip either.
- While searching for networks, the page takes about 4 s to answer.
- When joining a network, the setup network can move to another channel. Phones may leave it for a moment.
- Many routers do not say that a password is wrong. The page then asks to check it.
- `.local` names do not work on every phone, and can take a moment after the device has joined.

## License

MIT, see [LICENSE](LICENSE).
