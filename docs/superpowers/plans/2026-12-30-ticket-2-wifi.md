# Ticket 2: Local Node WiFi Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to
> implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** An ESP8266 library that joins WiFi in the background, opens a setup network when needed, and serves a settings page.

**Architecture:** Settings (checking and storing) and the WiFi decisions are separate from the hardware, so both can be
tested with made-up values and times. `local-node.cpp` carries out the decisions, `local-node-web.cpp` serves the page.
Everything is driven from `local_node_update()`.

**Tech Stack:** ESP8266 core 3.1.2 (ESP8266WiFi, ESP8266WebServer, DNSServer, ESP8266mDNS, EEPROM), arduino-cli, Python 3
standard library for the page tests.

**Spec:** `docs/superpowers/specs/2026-12-30-ticket-2-wifi-design.md`

## Global Constraints

- Only the ESP8266 core as dependency. No Polip code or names in `src/`.
- No waiting on the network in `local_node_begin` or `local_node_update`. Longest pause: target below 100 ms.
- Timers compare `now - start >= wait`, so they survive the `millis()` rollover.
- Default setup password `purple-octopus-42`, login user `admin`, device id `<name>-<last 4 hex digits of the chip id>`.
- Times: try 20 s, pause 10 s, setup network after 60 s, closes 60 s after joining, page use pauses tries for 5 min.
- Passwords are never printed over serial, shown on the page or written to test output.
- Tests stay in `local_node_tests/` in the Arduino folder, never in the library.
- The four sketches and the polip library are not changed.
- **Commits:** the owner reviews each task's diff first. Nothing is pushed.

## Review Focus

- A network name with HTML or quotes in it: shown as text, never run. Anyone nearby can choose such a name. (Task 4)
- Open networks and names of 32 characters: can be joined and saved. (Tasks 1, 3)
- A wrong password for a new network: the old network keeps working afterwards. (Tasks 2, 3)
- One wrong field on the page: nothing from that form is saved. (Task 4)
- Power lost while saving: the device starts with defaults, not with half a setting. (Task 1)

## Calls made here, not in the spec

- One extra file pair, `src/local-node-logic.*`, holds the WiFi decisions. That makes the wait times testable.
- The server address is stored empty while it equals the sketch's default, so a new default in a later firmware is used.
- A network that is not in the list, such as a hidden one, can be typed in.
- An empty WiFi password keeps the saved one if the network stays the same. For another network it means "open".
- The page works without JavaScript, because setup windows on phones can be limited.

---

### Task 1: Settings

**Files:**
- Create: `library.properties`, `src/local-node-settings.hpp`, `src/local-node-settings.cpp`, `src/local-node.h`
- Test: `local_node_tests/local_node_test/local_node_test.ino`

**Interfaces (produces):**

```cpp
typedef struct _local_node_settings {
    char ssid[33] = "";             //! Empty if no network is saved
    char wifiPassword[65] = "";     //! Empty for an open network
    char setupPassword[64] = LOCAL_NODE_DEFAULT_SETUP_PASSWORD;
    char serverUrl[129] = "";       //! Empty for the default of the sketch
    bool serverEnabled = true;
} local_node_settings_t;

bool local_node_settings_load(local_node_settings_t* settings);        // false: defaults were used
bool local_node_settings_save(const local_node_settings_t* settings);  // false: writing failed
void local_node_settings_erase();                                      // Also the network saved by WiFiManager
// These return NULL if fine, otherwise a message for the page
const char* local_node_check_url(const char* input, char* output, size_t outputSize);
const char* local_node_check_ssid(const char* ssid);
const char* local_node_check_wifi_password(const char* password);
const char* local_node_check_setup_password(const char* password);
```

- [ ] **Step 1: Write the failing tests**

| Input to `local_node_check_url` | Result |
|---|---|
| `http://192.168.1.50:3021`, `http://api.okospolip.com:3021` | Unchanged |
| `192.168.1.50:3021`, `HTTP://host/`, ` http://host ` | `http://192.168.1.50:3021`, `http://host`, `http://host` |
| `https://host`, `http://host/path`, `http://`, `http://ho st`, `ftp://host`, `http://user@host` | Refused |
| Ports `0`, `65536`, `12a`, empty after `:` | Refused |
| Exactly 128 characters, 129 characters | Accepted, refused |

  - WiFi password: empty, 8, 63 characters and 64 hex digits are fine. 7 characters and 64 others are refused.
  - Setup password: 8 and 63 characters are fine. Empty, 7 and 64 are refused. Network name: 1 to 32 bytes.
  - Storage: save and load gives the same values, including a 32 character name. Saving the same again does not write to
    flash (compare the flash sector before and after, and check that `EEPROM.commit()` had nothing to do).
  - One flipped byte, another version number, and an erased sector each load defaults and return `false`.
  - Without settings, but with a network in the chip's own storage: `load` returns that network, everything else default.
  - After `erase`, `load` gives defaults and no network.
  - The tests delete the network saved on the board. At the end they put it back from the existing `test_config.h` in
    `polip_library_tests/`, because Task 3 needs it.

- [ ] **Step 2: Run them, expect failures** with functions that return empty results, so that the sketch compiles.
- [ ] **Step 3: Implement.** Record: 32-bit magic, 16-bit version, the struct, `crc32()` over all of it. Read through
  `EEPROM.getConstDataPtr()` and write with `EEPROM.write()`, because `getDataPtr()` always marks the data as changed. The
  chip's own network comes from `wifi_station_get_config_default()`.
- [ ] **Step 4: Run them, expect** `DONE passed=<n> failed=0`.
- [ ] **Step 5: Show the diff,** commit after approval.

### Task 2: WiFi decisions

**Files:**
- Create: `src/local-node-logic.hpp`, `src/local-node-logic.cpp`
- Test: `local_node_test.ino`

**Interfaces (produces):** no WiFi calls in here, only time and facts in, one decision out.

```cpp
typedef struct _local_node_inputs {
    bool connected;         //! On the home network right now
    bool hasNetwork;        //! A network is saved
    bool newNetwork;        //! The page asks to try another network, true for one call
    bool pageUsed;          //! A request came in since the last call
} local_node_inputs_t;

typedef struct _local_node_actions {
    bool startSaved, startNew;      //! Begin a try with the saved or the new network
    bool stopTry;                   //! Give up the current try
    bool saveNew, dropNew;          //! New network worked, or did not
    bool openAp, closeAp;
} local_node_actions_t;

void local_node_logic_begin(local_node_logic_t* logic, unsigned long now);
local_node_actions_t local_node_logic_step(local_node_logic_t* logic, const local_node_inputs_t* in, unsigned long now);
```

- [ ] **Step 1: Write the failing tests,** each with made-up times:

| Case | Expected |
|---|---|
| No saved network | `openAp` on the first step, no try |
| Saved network, not found | Try at 0 s, stop at 20 s, next try at 30 s, `openAp` at 60 s, tries go on |
| Router back after an hour | Connected during a try, `closeAp` 60 s later |
| Page used at 65 s | Current try ends normally, no new one until 5 min after the last request |
| Phone connected without requests | Tries go on |
| Connection lost after a day | Try at once, `openAp` 60 s after the loss |
| Lost for 5 s only | Setup network never opens |
| New network works | `startNew`, then `saveNew` |
| New network fails, old one saved | `dropNew` after 20 s, then `startSaved` at once |
| New network fails, none saved | `dropNew`, setup network stays open |
| New network while a try runs | `stopTry` and `startNew` in the same step |
| Whole outage across the `millis()` rollover | Same as without |

- [ ] **Step 2: Run them, expect failures.**
- [ ] **Step 3: Implement** as a state machine: idle, trying saved, trying new, pausing, connected.
- [ ] **Step 4: Run all tests, expect** `failed=0`.
- [ ] **Step 5: Show the diff,** commit after approval.

### Task 3: The node

**Files:**
- Create: `src/local-node.hpp`, `src/local-node.cpp`
- Test: `local_node_test.ino`, `local_node_tests/local_node_demo/local_node_demo.ino`

**Interfaces:**
- Consumes: everything from Tasks 1 and 2.
- Produces: `local_node_t` with `name`, `defaultServerUrl`, `hooks.connectedCb`, `hooks.serverChangedCb` (both
  `void (*)(local_node_t*)`), and:

```cpp
void local_node_begin(local_node_t* node, unsigned long now);
void local_node_update(local_node_t* node, unsigned long now);
bool local_node_is_connected(local_node_t* node);
bool local_node_server_enabled(local_node_t* node);
const char* local_node_server_url(local_node_t* node);
const char* local_node_id(local_node_t* node);          // "grow-light-a1b2"
void local_node_reset(local_node_t* node);
ESP8266WebServer* local_node_web_server(local_node_t* node);
// For the page
void local_node_try_network(local_node_t* node, const char* ssid, const char* password);
const char* local_node_status_text(local_node_t* node); // "Not connected", "Trying Home", "Wrong password", ...
```

- [ ] **Step 1: Write the failing tests:**
  - `begin` returns within 100 ms with a saved network that does not exist, and `connectedCb` is not called.
  - The board joins the network saved in its chip, `connectedCb` is called once, and the id ends in four hex digits.
  - `local_node_try_network` with a wrong password: status says so, and the board is back on the old network within 60 s.
    The stored settings did not change.
  - The setup network needs its password: `softap_get_config` reports WPA2, the id as name and the right password length.
- [ ] **Step 2: Run them, expect failures.**
- [ ] **Step 3: Implement.** `WiFi.persistent(false)`. `setAutoReconnect(true)`, so that the chip repeats a failed attempt within one try. Use
  `WIFI_AP_STA` only while the setup network is open. Start `.local` names after each join. Names longer than 27 characters
  are cut so that the id fits into 32.
- [ ] **Step 4: Run all tests, expect** `failed=0`.
- [ ] **Step 5: Write the demo sketch:** a node, a counter for the longest pause between two `loop()` runs, and serial
  commands `status?`, `pause?`, `reset`. It is used by the next tasks and the phone check.
- [ ] **Step 6: Show the diff,** commit after approval.

### Task 4: Settings page

**Files:**
- Create: `src/local-node-web.hpp`, `src/local-node-web.cpp`
- Test: `local_node_tests/test_page.py` (takes the board's address as argument)

**Interfaces:**
- Consumes: the functions "For the page" and the checks from Task 1.
- Produces: `void local_node_web_begin(local_node_t*)`, `void local_node_web_update(local_node_t*, unsigned long now)`,
  `String local_node_escape_html(const String&)`.

| Request | Answer |
|---|---|
| `GET /settings` | Page with status, form and found networks |
| `POST /settings` | Checks every field, then saves all or nothing. Shows the page with a message |
| `POST /settings/search` | Starts a search in the background, page reloads itself after 3 s |
| `GET /` | To `/settings`, until ticket 3 puts the dashboard there |
| Anything else | On the setup network to `http://192.168.4.1/settings`, so that phones open the page. Otherwise 404 |

- [ ] **Step 1: Write the failing tests** in `test_page.py`, against the board on the home network:
  - No login and wrong login: 401. Right login: 200, and the page has no saved password in it.
  - `POST` without the form code or with a wrong one: 403, nothing changed.
  - A new server address is shown after saving and after a restart. `https://x` is refused with a message.
  - A valid server address together with a 7 character setup password: neither is saved.
  - A new setup password works for the login at once, the old one gives 401. The test sets the old one again at the end.
  - Switching "Use a server" off and on is kept.
  - Last test, over the serial port: `reset` while connected, then the setup network is open and the network is forgotten.
    This once failed in Task 3, and the tests on the board cannot restart it.
  - Unknown path: 404. While the default password is set, the page asks to change it.
  - On the board: `local_node_escape_html("<b>\"&'")` gives `&lt;b&gt;&quot;&amp;&#39;`.
- [ ] **Step 2: Run them, expect failures.**
- [ ] **Step 3: Implement.** Digest login, skipped when `server.client().localIP()` is the address of the setup network. The
  form code is 16 random bytes made at each start. Only requests to `/settings` count as using the page. Phones check for
  internet by themselves, and that must not stop the WiFi tries. All text from outside goes through `local_node_escape_html`. The DNS
  server for the setup network runs only while that is open.
- [ ] **Step 4: Run page and board tests, expect** all passed.
- [ ] **Step 5: Show the diff,** commit after approval.

### Task 5: Pauses, documentation and phone check

**Files:**
- Create: `README.md`, `CLAUDE.md`, `local_node_tests/README.md`

- [ ] **Step 1: Measure** with the demo sketch: longest pause while joining, with no network in range, during a search, while
  loading the page 20 times, and while saving. Known from Task 3: about 0.9 s once per join, inside the chip's own WiFi
  code. Tickets 4 and 5 must check that this cannot make a button press too long. Expected: below 100 ms each. A higher value is reported to the owner with
  its cause, not hidden.
- [ ] **Step 2: Write the documents.** README: use, screen, default password and why to change it, known limits.
  CLAUDE.md: the working rules of the other repos, files, wait times, how to test.
- [ ] **Step 3: Compile** the demo and the four sketches. The sketches do not use the library yet, this shows that nothing
  else broke.
- [ ] **Step 4: Phone check by the owner,** with the demo sketch:
  1. Join the setup network, the page opens by itself.
  2. Enter a wrong WiFi password: the page says so.
  3. Enter the right one: the page shows the new address.
  4. Open `http://<id>.local/settings` on the home network and log in.
  5. With a phone hotspot saved as the network, start the board first and switch the hotspot on two minutes later: the
     board joins by itself.
- [ ] **Step 5: One independent review** of the whole library, then fixes, each with a test first.
- [ ] **Step 6: Show the final diff,** commit after approval.

## Order and stops

Tasks 1 and 2 do not depend on each other, 3 needs both, 4 needs 3. The work stops for the owner after each task, and in
Task 5 for the phone check. The empty repo is needed before the first commit, at the end of Task 1.
