# Proposed plans: how other apps send a plan to Black Blade for review

Black Blade watches one folder for plans made by other apps, such as Claude through the px4-drone MCP server.
A plan dropped there shows up in Plan view in a review panel with a route preview and stats. Nothing reaches the
vehicle until the operator presses **Upload to vehicle**.

## The folder

`<save path>/Proposals`, where `<save path>` is **Application Settings › General › Application Load/Save Path**.
On Windows the default is `C:\Users\<you>\Documents\QGroundControl\Proposals`, or
`...\Documents\QGroundControl Daily\Proposals` for the CI-built daily installers. From WSL that is
`/mnt/c/Users/<you>/Documents/QGroundControl Daily/Proposals`.

Black Blade creates the folder when it starts. After review, files move to `Proposals/Reviewed` (loaded or
uploaded) or `Proposals/Discarded`. Nothing is deleted.

## The file

A normal QGC `.plan` file (`"fileType": "Plan"`). It may add an optional top-level `blackBlade` object, which the
QGC loader ignores:

```json
"blackBlade": {
    "source": "Claude",
    "name": "Irchel complex perimeter",
    "prompt": "Fly the perimeter of the Irchel campus at 40 m and return home.",
    "validated": true
}
```

- `source` is shown as "Proposed by <source>".
- `name` is the plan's title. Without it the file name is used.
- `prompt` is the request the plan came from, shown in quotes.
- `validated: true` shows "Checked by the app that made it". Only set it if the app really checked the plan.

**Write atomically.** Write to `<name>.plan.tmp`, then rename to `<name>.plan`. Black Blade only reads `*.plan`, so it
never sees a half-written file. If several plans are waiting, the newest is shown first.

## Example: MCP server tool (Python)

```python
import json
import os
from pathlib import Path

PROPOSALS = Path(
    os.environ.get("BLACKBLADE_PROPOSALS", "/mnt/c/Users/YOU/Documents/QGroundControl/Proposals")
)


def _item(seq, command, lat, lon, alt, param1=0):
    return {
        "type": "SimpleItem",
        "doJumpId": seq,
        "autoContinue": True,
        "frame": 3,  # MAV_FRAME_GLOBAL_RELATIVE_ALT
        "command": command,
        "params": [param1, 0, 0, None, lat, lon, alt],
        "AMSLAltAboveTerrain": None,
        "Altitude": alt,
        "AltitudeMode": 1,
    }


def propose_plan(plan_id, name, home, waypoints, prompt="", validated=False, hover_speed=5.0):
    """home: (lat, lon, alt_amsl). waypoints: [(lat, lon, alt_rel), ...]. Takes off, flies the route, returns home."""
    items = [_item(1, 22, home[0], home[1], waypoints[0][2])]  # MAV_CMD_NAV_TAKEOFF
    items += [_item(i + 2, 16, *wp) for i, wp in enumerate(waypoints)]  # MAV_CMD_NAV_WAYPOINT
    rtl = _item(len(items) + 1, 20, 0, 0, 0)  # MAV_CMD_NAV_RETURN_TO_LAUNCH
    rtl["params"] = [0, 0, 0, 0, 0, 0, 0]
    items.append(rtl)
    plan = {
        "fileType": "Plan",
        "version": 1,
        "groundStation": "px4-drone MCP",
        "mission": {
            "version": 2,
            "firmwareType": 12,
            "vehicleType": 2,
            "cruiseSpeed": 15,
            "hoverSpeed": hover_speed,
            "plannedHomePosition": list(home),
            "items": items,
        },
        "geoFence": {"version": 2, "circles": [], "polygons": []},
        "rallyPoints": {"version": 2, "points": []},
        "blackBlade": {"source": "Claude", "name": name, "prompt": prompt, "validated": validated},
    }
    PROPOSALS.mkdir(parents=True, exist_ok=True)
    tmp = PROPOSALS / f"{plan_id}.plan.tmp"
    tmp.write_text(json.dumps(plan, indent=2))
    os.replace(tmp, PROPOSALS / f"{plan_id}.plan")
    return {
        "status": "proposed",
        "message": "Sent to Black Blade for review. It is not on the vehicle yet.",
    }
```

To keep a person in the loop, have the MCP server's upload step call `propose_plan` instead of uploading to PX4
directly, or add `propose_plan` as a separate tool and tell the assistant to prefer it.

## Try it without changing the MCP server

Copy `blackblade/samples/sitl-perimeter-sample.plan` into the Proposals folder while Black Blade is open on Plan
view. It is a loop around the default PX4 SITL home position.
