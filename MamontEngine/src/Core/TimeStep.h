#pragma once


namespace MamontEngine
{
	class TimeStep
	{
    public:
        using Clock = std::chrono::steady_clock;

        TimeStep();
        ~TimeStep() = default;

        void Update();

        inline double GetMillis() const { return m_Timestep * 1000.0; }

        inline double GetSeconds() const { return m_Timestep; }

        double GetElapsedSeconds() const { return m_Elapsed; } 

	private:
        Clock::time_point m_LastTime;

        double m_Timestep{0.0};
        double m_Elapsed{0.0};
	};
}