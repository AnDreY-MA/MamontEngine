#pragma once

#include <cstdint>
#include <condition_variable>

namespace MamontEngine
{
    namespace JobSystem
    {
        struct JobDispatchArgs
        {
            uint32_t JobIndex{0};
            uint32_t GroupID{0};
            uint32_t GroupIndex{0};
            bool     IsFirstInGroup{false};
            bool     IsLastInGroup{false};
        };

        using JobTask = std::function<void(const JobDispatchArgs &)>;

        struct Context final : public NonMovable
        {
            std::atomic<uint32_t> Counter{0};
            std::mutex            Mutex;
            std::condition_variable Cv;

            enum class EState : uint8_t
            {
                Idle = 0, Active, Wait
            };

            inline EState GetState() const
            {
                return m_State;
            }

        private:
            EState m_State = EState::Idle;

            friend class State;
            friend void Wait(Context&);
        };

        void Init();
        
        void Shutdown();

        void Execute(Context &inContext, const JobTask &&inTask);

        void Dispatch(Context &ctx, uint32_t jobCount, uint32_t groupSize, const JobTask &&task);

        uint32_t DispatchGroupCount(uint32_t jobCount, uint32_t groupSize);

        bool IsBusy(const Context &inContext);

        void Wait(Context &inContext);
    } // namespace JobSystem
} // namespace MamontEngine
