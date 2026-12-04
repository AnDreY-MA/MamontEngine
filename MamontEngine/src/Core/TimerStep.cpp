#include "TimeStep.h"

namespace MamontEngine
{
    TimeStep::TimeStep()
        : m_LastTime(Clock::now())
    {
    }

    void TimeStep::Update()
    {
        const auto currentTime  = Clock::now();
        constexpr double maxDeltaTime{0.1};
        
        const auto deltaTime = std::chrono::duration<double>(currentTime - m_LastTime).count();

        m_Timestep = std::min(deltaTime, maxDeltaTime);
        m_LastTime = currentTime;
        m_Elapsed += m_Timestep;
    }
}