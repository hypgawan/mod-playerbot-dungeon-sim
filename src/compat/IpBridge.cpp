#include "compat/IpBridge.h"

// Optional dependency: without mod-individual-progression every call is a no-op.
#if defined(__has_include)
#  if __has_include("IndividualProgression.h")
#    include "IndividualProgression.h"
#    define PBDSIM_HAS_IPP 1
#  endif
#endif

#ifdef PBDSIM_HAS_IPP

bool PbDsimIp::IsCompiledIn() { return true; }

bool PbDsimIp::IsEnabled() { return sIndividualProgression->enabled; }

int PbDsimIp::Limit() { return int(sIndividualProgression->progressionLimit); }

int PbDsimIp::GetState(Player* player)
{
    return player ? int(sIndividualProgression->GetPlayerProgressionFromQuests(player)) : 0;
}

#else

bool PbDsimIp::IsCompiledIn() { return false; }
bool PbDsimIp::IsEnabled() { return false; }
int PbDsimIp::Limit() { return 0; }
int PbDsimIp::GetState(Player*) { return 0; }

#endif
