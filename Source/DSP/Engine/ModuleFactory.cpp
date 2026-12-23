#include "DSP/Engine/ModuleFactory.h"

#include "DSP/Modules/DeBleed.h"
#include "DSP/Modules/DeBreath.h"
#include "DSP/Modules/DeClick.h"
#include "DSP/Modules/DeClip.h"
#include "DSP/Modules/DeEss.h"
#include "DSP/Modules/DeHum.h"
#include "DSP/Modules/DeNoise.h"
#include "DSP/Modules/DePlosive.h"
#include "DSP/Modules/DeReverb.h"
#include "DSP/Modules/DeWind.h"
#include "DSP/Modules/MouthDeClick.h"
#include "DSP/Modules/SpectralDePlosive.h"

namespace zygote::repair
{
std::unique_ptr<TimeModule> createTimeModule (ModuleId m)
{
    switch (m)
    {
        case ModuleId::DeClip: return std::make_unique<DeClip>();
        case ModuleId::DeClick: return std::make_unique<DeClick>();
        case ModuleId::DeCrackle: return std::make_unique<DeCrackle>();
        case ModuleId::DeHum: return std::make_unique<DeHum>();
        case ModuleId::DePlosive: return std::make_unique<DePlosive>();
        case ModuleId::MouthDeClick: return std::make_unique<MouthDeClick>();
        case ModuleId::DeBreath: return std::make_unique<DeBreath>();
        case ModuleId::DeEss: return std::make_unique<DeEss>();
        default: return nullptr;
    }
}

std::unique_ptr<SpectralModule> createSpectralModule (ModuleId m)
{
    switch (m)
    {
        case ModuleId::DeNoise: return std::make_unique<DeNoise>();
        case ModuleId::DePlosive: return std::make_unique<SpectralDePlosive>();
        case ModuleId::DeWind: return std::make_unique<DeWind>();
        case ModuleId::DeBleed: return std::make_unique<DeBleed>();
        case ModuleId::DeReverb: return std::make_unique<DeReverb>();
        case ModuleId::DeEss: return std::make_unique<SpectralDeEss>();
        default: return nullptr;
    }
}

bool usesSpectrum (ModuleId m, const ParamSet& p) noexcept
{
    switch (m)
    {
        case ModuleId::DeWind:
        case ModuleId::DeBleed:
        case ModuleId::DeNoise:
        case ModuleId::DeReverb: return true;
        case ModuleId::DeEss: return p.choice (Param::EssMode) >= 4;
        case ModuleId::DePlosive: return p.choice (Param::PlosiveEngine) != 1;
        default: return false;
    }
}

bool usesNetwork (ModuleId m, const ParamSet& p) noexcept
{
    switch (m)
    {
        // Set to a network, whether there is one for the content and the quality or not: see RepairEngine::worksWithNetwork().
        case ModuleId::DeClip: return p.choice (Param::ClipShape) == 0 && p.choice (Param::ClipMethod) == 4;
        case ModuleId::MouthDeClick: return p.choice (Param::MouthEngine) == 2;
        case ModuleId::DePlosive: return p.choice (Param::PlosiveEngine) == 2;
        case ModuleId::DeWind: return p.choice (Param::WindEngine) > 0;
        case ModuleId::DeBleed: return p.choice (Param::BleedModel) >= 3;
        case ModuleId::DeNoise: return p.choice (Param::NoiseMode) >= 4;
        case ModuleId::DeReverb: return p.choice (Param::ReverbEngine) > 0;
        default: return false;
    }
}
} // namespace zygote::repair
