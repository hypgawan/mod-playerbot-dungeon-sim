#ifndef MOD_PLAYERBOT_DUNGEON_SIM_MISSION_COMMANDS_H
#define MOD_PLAYERBOT_DUNGEON_SIM_MISSION_COMMANDS_H

// Handlers of `.dngsim mission *` (registered by the module's command script).

#include "ChatCommandTags.h"
#include "Define.h"
#include "Optional.h"

#include <string>

class ChatHandler;

namespace PBDSim
{
    bool HandleMissionRoster(ChatHandler* handler);
    bool HandleMissionDungeons(ChatHandler* handler);
    bool HandleMissionSend(ChatHandler* handler, uint32 dungeonId, Acore::ChatCommands::Tail names);
    bool HandleMissionStatus(ChatHandler* handler);
    bool HandleMissionDetail(ChatHandler* handler, Optional<std::string> idArg);
}

#endif
