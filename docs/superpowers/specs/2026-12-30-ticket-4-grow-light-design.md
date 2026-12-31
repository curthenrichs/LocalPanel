# Ticket 4: grow light with local control

Status: approved by the owner on 2026-12-30, without a daily schedule.

**Goal:** control the grow light from a phone, with or without router, internet and server.

**Not in this ticket:** a daily schedule, and remembering the state over a power cut. The light stays off after a restart,
as now. Both would be good next tickets.

## Controls

At `http://grow-light-<id>.local/`:

```
Power                    [ on ] [*off*]
Channels                 [*all*] [ a ] [ b ]
Brightness               [ 0 ] [ 1 ] [ 2 ] [ 3 ] [*4*]
Turn off in (hours): 0   [      ] [ Set ]
[ Home ]
Settings
```

- "On" uses the last chosen channels and brightness. Choosing those while the light is off only remembers them.
- "Turn off in" accepts 0 to 24, also 1.5. 0 cancels it. It shows the hours left.
- "Home" finds the off state again if page and light disagree, then goes back to what was set.

## Changes in the sketch

| What | Change |
|---|---|
| WiFi | `local-node` instead of WiFiManager. Nothing waits for WiFi any more. The saved network is taken over |
| Button presses | The 0.1 s press no longer lets the chip's WiFi code run in between, which could stretch it to 1 s and skip a step |
| Timer | Counts by itself, so it needs no internet. The timer from the server uses the same one |
| Server | Only used while connected and switched on in the settings, with the address from there. Messages stay the same |
| Internet time | Only asked for while the server is used. Nothing else needs it now |
| Reset button | Must be held for 3 s, and then deletes all settings. Now a short tap during a pause can be enough |

If a server timer is cancelled on the page, the server is told that it failed. The serial commands stay.

**Known issues that stay:** a wiring fault can still hang the start, because homing has no limit.

## Checks

- On the bare board: controls and timer through the API, WiFi off and on, and the existing `grow_light_tests`.
- On the real light, by the owner: every button, all channels and brightness steps, a short timer, and 10 changes in a row
  without page and light getting out of step.

CLAUDE.md of the grow light is updated. Branch `ticket-4-local-control`, one diff at the end. Starts when the other
session's compiler warning fixes in this repo are merged.
