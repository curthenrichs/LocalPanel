# Ticket 2: local node library, WiFi

Status: approved by the owner on 2026-12-30, with the implementation plan.

## Why

The devices wait in `setup()` until WiFi works. If the router is slower than the device after a power cut, the device sits
in its setup portal until someone comes along. The server address can only be changed in the code.

## Goal

A new library that any ESP8266 sketch can use to:

- run at once, with or without WiFi, and join the network in the background,
- let the owner set WiFi from a phone, without knowing the device's address,
- keep settings through restarts and new firmware: WiFi, server address and setup password.

It replaces WiFiManager. It knows nothing about the Polip protocol, sketches connect the two.

## Not in this ticket

- Dashboard and API for controlling a device (ticket 3). The library only gets a settings page now.
- Using it in the four sketches (tickets 4 to 6). They do not change here.
- NTPClient. It stays in the sketches.
- The device's serial number and key, HTTPS, fixed IP addresses, updates over WiFi.

## Approaches considered

| Approach | Trade-off |
|---|---|
| **A. Own code on the web server in the ESP8266 core (proposed)** | No new dependency, and ticket 3 can share the page and port. More to write and test. |
| B. WiFiManager in its non-blocking mode | Less to write. Its page and the dashboard compete for port 80. The owner decided to replace it. |
| C. An asynchronous web server library | Better with slow clients, but a new dependency. |

## What the owner sees

1. A new device opens the WiFi network `grow-light-a1b2`, password `purple-octopus-42`. The ending is different on each chip,
   so two devices do not get mixed up.
2. After joining, the phone opens the settings page by itself, or the owner opens `http://192.168.4.1`.

   ```
   grow-light-a1b2                    Not connected

   WiFi network   [ Home            v]  [Search again]
   WiFi password  [                  ]
   Server         [x] Use a server
   Address        [ http://192.168.1.50:3021         ]
   New setup password  [             ]  (empty: keep)
                                          [ Save ]
   ```

3. The device tries the new network while its own stays open. The page then shows the new address, or what went wrong.
4. From then on the page is at `http://grow-light-a1b2.local/settings` on the home network, or at the IP address if the
   phone does not support `.local` names. It asks for user `admin` and the setup password.

## Behaviour

### WiFi

- `local_node_begin` starts everything and returns. `local_node_update` runs in `loop()` and never waits for the network.
- **No saved network:** the setup network opens at once.
- **Saved network not found:** the device keeps trying, one try of up to 20 s, then a 10 s pause. After 60 s without a
  connection the setup network opens too, and the tries go on. When the router is back, the device joins by itself.
- **Someone is using the page:** the tries pause for 5 min after the last request, because searching for a network
  disturbs the setup network. A phone that only stays connected does not stop the tries.
- **Connected:** the setup network closes 60 s later, so that the page can still show the new address.
- **Connection lost later:** the same as "not found".
- **New network entered:** it is saved only after joining worked. Otherwise the old one is used again.
- **First start after WiFiManager:** if there are no settings yet, the network that WiFiManager saved is used. The three
  installed devices do not need to be set up again.

### Settings

- Stored in the chip's EEPROM area with a version and a checksum. Nothing else in the four sketches uses it. Missing or
  damaged settings mean defaults, so the setup network opens. Only changed settings are written.
- The sketch gives the device name and the default server address.
- **Server address:** `http://host` or `http://host:port`, at most 128 characters. A missing `http://` is added, a slash at
  the end removed. HTTPS, paths and spaces are refused with a message. Using the server is on by default.
- **Setup password:** 8 to 63 characters, for the setup network and the login. WiFi password: empty or 8 to 63
  characters, or 64 hex digits.
- `local_node_reset` deletes all settings, including the network saved by WiFiManager, and restarts. Sketches call it for
  the reset button. It is also the way out after a forgotten setup password.

### Safety

- The default password will be in a public README. During an outage anyone nearby could use it to open the settings, so the
  page asks to change it until that is done.
- On the home network the page needs a login. On the setup network it does not, joining it already took the password.
- The login itself does not send the password in readable form. What is typed into the page on the home network does
  travel unencrypted, because there is no HTTPS.
- Each form carries a random code, so another website cannot change settings through the owner's browser.
- Saved passwords are never shown on the page or printed over serial. They are not encrypted in the chip.

### Known limits

- The core's web server can wait forever for the rest of a broken request, even before the login. The device restarts if
  one request takes more than 30 s.
- Joining a network can move the setup network to another radio channel, and phones may drop out for a moment.
- Only 2.4 GHz networks, because of the chip.

## For the sketch

```cpp
#include <local-node.h>

static local_node_t node;

void setup() {
    node.name = "grow-light";
    node.defaultServerUrl = "http://api.okospolip.com:3021";
    node.hooks.connectedCb = onConnected;           // For example POLIP_WORKFLOW_RETRY_NOW
    node.hooks.serverChangedCb = onServerChanged;
    local_node_begin(&node, millis());
}

void loop() {
    local_node_update(&node, millis());
}
```

| Function | Purpose |
|---|---|
| `local_node_is_connected(&node)` | On the home network. Sketches ask for the time only then |
| `local_node_server_enabled(&node)` | The "Use a server" setting |
| `local_node_server_url(&node)` | Address, the pointer stays valid |
| `local_node_reset(&node)` | Delete all settings and restart |
| `local_node_web_server(&node)` | For ticket 3, to add pages |

One node per sketch. The style follows the polip library.

## Files

New library `libraries/arduino-esp8266-local-node`:

| File | Contents |
|---|---|
| `src/local-node.h` | What sketches include |
| `src/local-node.hpp`, `.cpp` | WiFi, setup network and the functions above |
| `src/local-node-settings.*` | Storing and checking settings |
| `src/local-node-web.*` | Settings page |
| `README.md`, `CLAUDE.md`, `library.properties` | Use, rules and known limits, library data |

Dependencies: only the ESP8266 core (WiFi, web server, DNS, mDNS, EEPROM).

## Checks

Tests are written first and stay outside the library, in `local_node_tests/`, next to `polip_library_tests/`.

| What | How |
|---|---|
| Checking addresses and passwords, storing, damaged settings, saved WiFiManager network | Test sketch on the board |
| Wait times, opening and closing the setup network | Test sketch with made-up times |
| Page on the home network: login, wrong login, form code, wrong input, address change | Python script on the PC |
| `loop()` keeps running: longest pause measured while joining, searching and showing the page | Board, target below 100 ms |
| Setup from a phone: page opens, wrong password, right password, `.local` name | The owner, with a short checklist |
| Router back after an outage | The owner, phone hotspot switched on late |

The bare board is enough. The page is tried on one phone, other phones may behave differently.

## Needed from the owner

- An empty repo, at the latest before the first commit. The name `arduino-esp8266-local-node` is a proposal.
- A phone for the last two checks.

## Done when

The checks pass, README and CLAUDE.md are written, and the owner has approved the diff.
