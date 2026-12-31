# Ticket 7: daily schedule, and device key on the settings page

Status: approved by the owner on 2026-12-30, default time zone US Pacific.

**Goal:** the grow light turns on and off by itself every day, also after a power cut. Every device can run the same
firmware, with its own serial number and key entered on the settings page.

**Not in this ticket:** more than one schedule, weekdays, the other sketches (they can use the new settings later).

## Settings page (library)

| New field | Notes |
|---|---|
| Serial number | Default from the sketch |
| Key | Never shown again after saving. Empty keeps the old one. Default from the sketch |
| Time zone | List of common ones, with daylight saving. Default from the sketch |

Settings saved by the current version are taken over, so nothing has to be entered again.

New for sketches: `local_node_serial()`, `local_node_key()`, `local_node_local_time()`, a control type for times (`07:00`),
and 64 bytes to save the sketch's own values.

Signing and messages do not change, only where serial and key come from.

## Schedule (grow light)

```
Schedule        [*on*] [ off ]
Start           [ 07:00 ] [ Set ]
Hours           [ 12    ] [ Set ]
```

- At the start time the light turns on with the last channels and brightness, and the existing timer is set to the hours.
  So "Turn off in" shows what is left.
- Turned off by hand, it stays off until the next start. The timer can be changed or cancelled for the day as usual.
- Schedule, channels and brightness are saved in the chip.
- **After a power cut** within the hours, the light turns on again for the rest, once it knows the time. If it had been
  turned off by hand before, it turns on too. That is accepted.
- The time comes from the internet, asked once an hour. Without internet it keeps counting. After a restart without
  internet it does not know the time, so the schedule waits, and the page says so.

In the server messages, the state gets one more field. It can be set by the server like brightness:

```json
"schedule": null | {"start": "07:00", "duration": 12, "enabled": true}
```

`null` means that none was ever set. A server that does not send the field changes nothing.

## Checks

On the spare board: old settings are taken over, key never on the page, schedule with a made-up clock (start, power cut,
turned off by hand, midnight, daylight saving). Then the owner flashes the real light and tries a start time a few minutes
ahead, and pulling the plug once.

One branch `ticket-7-schedule-and-key` in the library and in the grow light repo, one diff at the end.
