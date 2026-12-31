# arduino-esp8266-local-node

Arduino library (`local-node`) that takes care of WiFi for ESP8266 devices:

- The sketch runs at once and joins WiFi in the background. Without WiFi, the device still works.
- WiFi is set up from a phone. The device opens its own setup network when it needs one.
- A settings page for WiFi, server address, serial number, key, time zone and setup password, also on the home network.
- A page and a small API to control the device. The sketch only lists what can be controlled.

The library knows nothing about the server or its protocol. It only keeps the address for the sketch.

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

```cpp
#include <local-node.h>

static local_node_t node;

static void onConnected(local_node_t* node) { /* ask for the time, contact the server */ }
static void onServerChanged(local_node_t* node) { /* use the new address */ }

void setup() {
    node.name = "grow-light";                                   // Letters, digits and hyphens, up to 27
    node.defaultServerUrl = "http://api.okospolip.com:3021";    // Until the owner sets another one
    node.hooks.connectedCb = onConnected;                       // Optional
    node.hooks.serverChangedCb = onServerChanged;               // Optional
    local_node_begin(&node, millis());
}

void loop() {
    local_node_update(&node, millis());
}
```

| Function | Purpose |
|---|---|
| `local_node_is_connected(&node)` | On the home network? |
| `local_node_server_enabled(&node)` | Does the owner want to use a server? |
| `local_node_server_url(&node)` | `http://host` or `http://host:port`. The pointer stays valid and always shows the address in use |
| `local_node_serial(&node)`, `local_node_key(&node)` | For the server, from the settings or `node.defaultSerial` and `node.defaultKey` |
| `local_node_local_time(&tm)` | Local time. `false` until the time is known, which needs the internet after each start |
| `local_node_data_save(&x, sizeof(x))`, `..._load` | Keeps up to 64 bytes of the sketch. Writes only if changed, but do not save every second |
| `local_node_id(&node)` | Name on the network, for example `grow-light-a1b2` |
| `local_node_reset(&node)` | Deletes all settings and restarts. Give the owner a way to do this |
| `local_node_web_server(&node)` | The web server on port 80, to add pages |

### Controls

```cpp
static const local_node_control_t CONTROLS[] = {
    // name       label         type               options       get       set
    {"power",     "Power",      LOCAL_NODE_CHOICE, "on,off",     getPower, setPower},
    {"off_after", "Off in (h)", LOCAL_NODE_NUMBER, "0,24",       getHours, setHours},
    {"start",     "Start",      LOCAL_NODE_TIME,   NULL,         getStart, setStart},  // "07:00"
    {"runtime",   "Runtime",    LOCAL_NODE_TEXT,   NULL,         getTime,  NULL},
    {"home",      "Home",       LOCAL_NODE_BUTTON, NULL,         NULL,     goHome},
};

// In setup(), before local_node_begin
node.controls = CONTROLS;
node.numControls = sizeof(CONTROLS) / sizeof(CONTROLS[0]);
```

`get` is `String get()`, `set` is `void set(const String& value)`. `set` only gets values that fit the options. It must
not wait, only note what to do.

The page is at `http://<name>.local/`, with the same login as the settings. Other programs can use the API:

```
curl --digest -u admin:<password> http://<name>.local/api/state
curl --digest -u admin:<password> -H "X-Local-Node: 1" -d "power=on" http://<name>.local/api/state
```

Both answer with `{"id":"grow-light-a1b2","state":{"power":"on","off_after":"0"}}`, all values are text. Several values can
be set at once, separated by `&`. If one is wrong, none is set and the answer is `{"error":"..."}` with status 400.

### Limits

The time zone is US Pacific unless `node.defaultTimezone` or the owner sets another one from the list.

Only one node per sketch. Do not use WiFiManager next to it, and do not use `EEPROM` for anything else. A network that
WiFiManager saved is used as long as there are no other settings.

Pages that you add have no login, unless you check it yourself.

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

## Dependencies

Only the ESP8266 Arduino core (tested with 3.1.2).
