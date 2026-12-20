// This file is part of ClassicAPI.
//
// ClassicAPI is free software: you can redistribute it and/or modify it under the terms
// of the GNU General Public License as published by the Free Software Foundation, either
// version 3 of the License, or (at your option) any later version.
//
// ClassicAPI is distributed in the hope that it will be useful, but WITHOUT ANY
// WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR
// PURPOSE. See the GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along with
// ClassicAPI. If not, see <https://www.gnu.org/licenses/>.

// `C_Minimap.GetViewRadius()` — retail's (MinimapDocumentation: no args,
// `yards` non-nilable). 3.80.2 does not register it; its C_Minimap is the
// four tracking/POI functions. The answer is the engine's own minimap radius,
// GetZoomRadius (Offsets::FUN_MINIMAP_GET_ZOOM_RADIUS) — the value the ping,
// the blips and the dots are placed with — so it follows the indoor/outdoor
// switch and both zoom cvars exactly as the minimap does.

#include "Game.h"
#include "Offsets.h"
#include "guid/Guid.h"
#include "object/Resolve.h"
#include "unit/Position.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Minimap::View {

namespace {

using GetZoomRadius_t = float(__cdecl *)();

float ViewRadius() {
    auto fn = reinterpret_cast<GetZoomRadius_t>(
        static_cast<uintptr_t>(Offsets::FUN_MINIMAP_GET_ZOOM_RADIUS));
    return fn();
}

int __fastcall Script_GetViewRadius(void *L) {
    Game::Lua::PushNumber(L, ViewRadius());
    return 1;
}

struct Match {
    uint64_t guid;
    uint32_t id;
    double north, west;
    float distSq;

    double Distance() const { return std::sqrt(static_cast<double>(distSq)); }
};

bool Nearer(const Match &a, const Match &b) {
    return a.distSq < b.distSq || (a.distSq == b.distSq && a.id < b.id);
}

template <class Fn> void ForEachMatch(void *L, Fn visit) {
    float player[3];
    if (!Object::RegistryReady() || !Unit::Position::ReadToken("player", player))
        return;
    const double radius = ViewRadius();
    if (!(radius > 0))
        return;

    Object::ForEachVisible([&](uint64_t guid) {
        if (!Guid::IsGameObject(guid))
            return true;
        void *object = Object::ByGuid(Offsets::TYPEMASK_GAMEOBJECT, guid, nullptr, 0);
        const uint32_t id = Object::Entry(object);
        if (!id)
            return true;

        // A filter's __index must not run Lua in the middle of the object walk.
        Game::Lua::RawGetI(L, 1, static_cast<int>(id));
        const bool wanted = Game::Lua::ToBoolean(L, -1) != 0;
        Game::Lua::SetTop(L, -2);
        float pos[3];
        if (!wanted || !Unit::Position::Read(object, pos))
            return true;

        // The minimap clips in two dimensions. Rank by the same three-dimensional
        // distance as ClosestGameObjectPosition, counting each spawn, not each ID.
        const double dx = static_cast<double>(pos[0]) - player[0];
        const double dy = static_cast<double>(pos[1]) - player[1];
        if (dx * dx + dy * dy > radius * radius)
            return true;
        visit(Match{guid, id, dx, dy, Game::DistanceSq(pos, player)});
        return true;
    });
}

int __fastcall Script_GetClosestGameObject(void *L) {
    if (Game::Lua::Type(L, 1) != Game::Lua::TYPE_TABLE) {
        Game::Lua::Error(L, "Usage: C_Minimap.GetClosestGameObject(gameObjectIDs)");
        return 0;
    }

    int count = 0;
    Match best{};
    ForEachMatch(L, [&](const Match &match) {
        if (!count || Nearer(match, best))
            best = match;
        ++count;
    });
    if (!count)
        return 0;

    Game::Lua::PushNumber(L, best.id);
    Game::Lua::PushNumber(L, best.north);
    Game::Lua::PushNumber(L, best.west);
    Game::Lua::PushNumber(L, best.Distance());
    Game::Lua::PushNumber(L, count);
    return 5;
}

int __fastcall Script_GetVisibleGameObjects(void *L) {
    if (Game::Lua::Type(L, 1) != Game::Lua::TYPE_TABLE) {
        Game::Lua::Error(L, "Usage: C_Minimap.GetVisibleGameObjects(gameObjectIDs)");
        return 0;
    }

    std::vector<Match> matches;
    ForEachMatch(L, [&](const Match &match) { matches.push_back(match); });
    // Preserve the first match chosen by GetClosestGameObject for equal IDs and distances.
    std::stable_sort(matches.begin(), matches.end(), Nearer);

    Game::Lua::NewTable(L);
    int index = 0;
    for (const Match &match : matches) {
        char guid[Guid::STRING_SIZE];
        Game::Lua::NewTable(L);
        Game::Lua::SetFieldString(L, "guid", Guid::FormatAsString(match.guid, guid, sizeof guid));
        Game::Lua::SetFieldNumber(L, "gameObjectID", match.id);
        Game::Lua::SetFieldNumber(L, "north", match.north);
        Game::Lua::SetFieldNumber(L, "west", match.west);
        Game::Lua::SetFieldNumber(L, "distance", match.Distance());
        Game::Lua::RawSetI(L, -2, ++index);
    }
    return 1;
}

const Game::Doc::Field kViewRadiusRets[] = {
    Game::Doc::Req("yards", "number"),
};
const Game::Doc::Function kGetViewRadius{
    "Returns the distance in yards from the center of the minimap to its edge at the current "
    "zoom level, indoors or outdoors.",
    {}, kViewRadiusRets};

const Game::Doc::Field kFilterArgs[] = {
    Game::Doc::Req("gameObjectIDs", "table", "A set keyed by game object ID."),
};
const Game::Doc::Field kClosestRets[] = {
    Game::Doc::Req("gameObjectID", "number", "The nearest matching object's ID."),
    Game::Doc::Req("north", "number", "Yards north of the player."),
    Game::Doc::Req("west", "number", "Yards west of the player."),
    Game::Doc::Req("distance", "number", "Yards from the player, including height."),
    Game::Doc::Req("count", "number", "All matching spawns within the minimap radius."),
};
const Game::Doc::Function kGetClosestGameObject{
    "Returns the nearest matching game object and the number in minimap range, or nothing "
    "when none match.",
    kFilterArgs, kClosestRets, nullptr, true};

const Game::Doc::Field kObjectFields[] = {
    Game::Doc::Req("guid", "WOWGUID", "Identifies this particular spawn."),
    Game::Doc::Req("gameObjectID", "number", "The game object template ID."),
    Game::Doc::Req("north", "number", "Yards north of the player."),
    Game::Doc::Req("west", "number", "Yards west of the player."),
    Game::Doc::Req("distance", "number", "Yards from the player, including height."),
};
const Game::Doc::Structure kObject{"MinimapGameObject", "Minimap", kObjectFields,
                                    "A visible spawn within the minimap radius."};
const Game::Doc::Field kVisibleRets[] = {
    Game::Doc::Req("objects", "table", "An array of MinimapGameObject, nearest first."),
};
const Game::Doc::Function kGetVisibleGameObjects{
    "Returns every matching spawn in minimap range, or an empty array when none match.",
    kFilterArgs, kVisibleRets, nullptr, true};

void RegisterLuaFunctions() {
    Game::Lua::RegisterTableFunction("C_Minimap", "GetViewRadius", &Script_GetViewRadius,
                                     &kGetViewRadius);
    Game::Lua::RegisterTableFunction("C_Minimap", "GetClosestGameObject",
                                     &Script_GetClosestGameObject, &kGetClosestGameObject);
    Game::Lua::RegisterTableFunction("C_Minimap", "GetVisibleGameObjects",
                                     &Script_GetVisibleGameObjects, &kGetVisibleGameObjects);
}

const Game::ModuleAutoRegister _autoreg{&RegisterLuaFunctions};

} // namespace

} // namespace Minimap::View
