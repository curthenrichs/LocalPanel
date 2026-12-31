# Ticket 3: dashboard and local API

Status: approved by the owner on 2026-12-30.

**Goal:** control a device from a phone or another program on the home network, without a server. It also works on the
setup network, so without a router.

**Not in this ticket:** the four sketches (tickets 4 to 6), schedules, history, more than one device on a page.

## Page

At `http://<name>.local/`. It shows the state, has buttons for each control, and links to the settings.

```
grow-light-a1b2
Power        [ On ] [*Off*]
Brightness   [ 0 ] [ 1 ] [ 2 ] [ 3 ] [*4*]
Channels     [*All*] [ A ] [ B ]
Turn off in  [    ] hours  [ Set ]
[ Home ]
Settings
```

The buttons work without JavaScript. With it, the page also updates the state every 5 s.

## For the sketch

The sketch lists its controls, the library builds page and API from that:

```cpp
static const local_node_control_t controls[] = {
    // name        label          type                options     get        set
    {"power",      "Power",       LOCAL_NODE_CHOICE,  "on,off",   getPower,  setPower},
    {"intensity",  "Brightness",  LOCAL_NODE_CHOICE,  "0,1,2,3,4", getDim,   setDim},
    {"off_after",  "Turn off in", LOCAL_NODE_NUMBER,  "0,24",     getHours,  setHours},
    {"home",       "Home",        LOCAL_NODE_BUTTON,  NULL,       NULL,      home},
};
```

| Type | On the page | Accepts |
|---|---|---|
| `CHOICE` | A row of buttons | One of the options |
| `NUMBER` | Field with "Set" | A number from the first to the second option |
| `BUTTON` | One button | Anything |
| `TEXT` | Text only | Nothing |

`get` returns the value as a `String`. `set` gets a checked value, and must only note what to do, not wait.

## API

| Request | Answer |
|---|---|
| `GET /api/state` | `{"id":"grow-light-a1b2","state":{"power":"on","intensity":"4"}}`, all values are text |
| `POST /api/state` with `power=on&intensity=2` | Sets one or more controls, answers like `GET` |

One unknown name or wrong value: status 400 with `{"error":"..."}`, and nothing is set.

Same login as the settings page, none on the setup network. A `POST` from another program must also send the header
`X-Local-Node: 1`. Browsers do not let other websites send that, so they cannot switch the light. Example:

```
curl --digest -u admin:<password> -H "X-Local-Node: 1" -d power=on http://grow-light-a1b2.local/api/state
```

## Calls made here

- Our own code in the library, no new dependency. ArduinoJson is not needed for answers this simple.
- Without controls, `/` leads to the settings as now.
- On the setup network the phone still opens the settings first, with a link to the controls.
- Pressing a control there pauses the tries to join WiFi for 5 min, like using the settings. The updates every 5 s do not,
  or an open page would keep the device offline.

## Checks

A few controls in the demo sketch, new cases in `test_page.py` (login, header, setting, wrong values, page), the existing
tests, and one look on the owner's phone. Work on branch `ticket-3-dashboard`, one diff at the end.
