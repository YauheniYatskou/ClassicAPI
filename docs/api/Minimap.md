# Minimap

## `C_Minimap.GetViewRadius()`

Returns the distance in yards from the center of the minimap to its edge at
the current zoom level. When the minimap shows its indoor view, the value
comes from the indoor zoom (`minimapInsideZoom`). At other times, it comes
from the outdoor zoom (`minimapZoom`).

| Zoom | Outdoors | Indoors |
|---|---|---|
| 0 | 233.3 | 150 |
| 1 | 200 | 120 |
| 2 | 166.7 | 90 |
| 3 | 133.3 | 60 |
| 4 | 100 | 40 |
| 5 | 66.7 | 25 |

The minimap sends `MINIMAP_UPDATE_ZOOM` when it changes between its indoor
and outdoor views. The indoor view does not always agree with
[`IsIndoors()`](State.md#isindoors), so use this function for the minimap.

```lua
-- pixels per yard on the minimap, to put a pin at the correct distance
local pixelsPerYard = (Minimap:GetWidth() / 2) / C_Minimap.GetViewRadius()
```

## `C_Minimap.GetClosestGameObject(gameObjectIDs)`

Returns `gameObjectID, north, west, distance, count` for live game objects
inside the current minimap radius. Returns nothing if there is no match or
the player is not in the world. This is a ClassicAPI extension.

Pass a table keyed by game object ID. A truthy value includes the ID.
The caller chooses which IDs to track. The function checks objects visible
to the client, not textures or pins drawn by addons.

`north` and `west` are signed offsets from the player in yards. The minimap
radius is horizontal, but `distance` includes height. The nearest match
has the shortest distance. Equal distances favor the lower object ID.
`count` includes every matching spawn, even when several share an ID.

```lua
local veins = { [1731] = true, [1732] = true } -- Copper and Tin
local id, north, west, yards, count = C_Minimap.GetClosestGameObject(veins)
if id then
    print(count, "veins in range; nearest:", id, yards, "yards")
end
```

## `C_Minimap.GetVisibleGameObjects(gameObjectIDs)`

Returns an array of visible spawns, nearest first. This ClassicAPI extension
uses the same ID filter, minimap radius and distance rules as
`C_Minimap.GetClosestGameObject`. The array is empty when no objects match
or the player is not in the world.

Each entry has `gameObjectID`, `north`, `west`, `distance` and `guid`.
Use the `guid` string to follow one spawn across scans. Two Copper Veins
can have the same `gameObjectID`, and their order can change as you move.

```lua
local veins = C_Minimap.GetVisibleGameObjects({ [1731] = true })
for _, vein in ipairs(veins) do
    print(vein.guid, vein.distance, "yards")
end
```
