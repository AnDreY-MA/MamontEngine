#include "Core/JobSystem.h"

#include <cstdint>
#include <deque>
#include <mutex>
#include <thread>
#include "Core/Log.h"
#include "Utils/Profile.h"

DEFINE_LOG_CATEGORY(LogJobSystem);

namespace MamontEngine
{
    namespace JobSystem
    {
        struct Job
        {
            Context *Context{nullptr};
            JobTask  Task;
            uint32_t GroupID{0};
            uint32_t GroupOffset{0};
            uint32_t GroupEnd{0};
        };

        struct JobQueue
        {
        private:
            std::deque<Job>    m_Queue;
            mutable std::mutex m_Mutex;

        public:
            void PushBack(Job job)
            {
                std::scoped_lock<std::mutex> lock(m_Mutex);
                m_Queue.push_back(std::move(job));
            }

            bool PopFront(Job &job)
            {
                std::scoped_lock<std::mutex> lock(m_Mutex);
                if (m_Queue.empty())
                    return false;

                job = std::move(m_Queue.front());
                m_Queue.pop_front();
                return true;
            }

            bool PopBack(Job& job)
            {
                std::scoped_lock lock(m_Mutex);

                if (m_Queue.empty())
                    return false;

                job = std::move(m_Queue.back());
                m_Queue.pop_back();

                return true;
            }

            bool Empty() const noexcept
            {
                std::scoped_lock lock(m_Mutex);
                return m_Queue.empty();
            }
        };

        struct State
        {
            uint32_t NumThread{0};

            std::vector<std::unique_ptr<JobQueue>> ThreadQueues;

            std::atomic_bool        Alive{true};
            std::condition_variable WakeCondition;
            std::mutex              WakeMutex;
            std::atomic<uint32_t>   NextQueue{0};

            std::vector<std::jthread> Threads;

            State()
            {
                NumThread = std::max(1u, std::thread::hardware_concurrency());

                ThreadQueues.reserve(NumThread);
                for (uint32_t i = 0; i < NumThread; ++i)
                {
                    ThreadQueues.emplace_back(std::make_unique<JobQueue>());
                }

                Threads.reserve(NumThread);

                ME_LOG(LogJobSystem, Info, "Threads: {}", NumThread);
            }

            ~State()
            {
                {
                    std::scoped_lock lk(WakeMutex);
                    Alive.store(false, std::memory_order_release);
                }

                WakeCondition.notify_all();

                for (auto &thread : Threads)
                {
                    if (thread.joinable())
                    {
                        thread.join();
                    }
                }

                ThreadQueues.clear();

                Threads.clear();
            }

            bool HasWork() const
            {
                for (auto &queue : ThreadQueues)
                {
                    if (!queue->Empty())
                        return true;
                }
                return false;
            }

            void ReserveJobs(Context& inContext, uint32_t inCount)
            {
                if (inCount <= 0)
                    return;

                std::scoped_lock lock(inContext.Mutex);

                if (inContext.m_State == Context::EState::Wait)
                {
                    throw std::logic_error("Cannot dispatch jobs to a Context while it is waiting");
                }

                const uint32_t current = inContext.Counter.load(std::memory_order_relaxed);

                if (inCount > std::numeric_limits<uint32_t>::max() - current)
                {
                    throw std::overflow_error("Context counter overflow");
                }

                if (inContext.m_State == Context::EState::Idle)
                {
                    assert(current == 0);
                    inContext.m_State = Context::EState::Active;
                }

                inContext.Counter.fetch_add(inCount, std::memory_order_relaxed);
            }

            void CompleteJobs(Context& inContext, uint32_t inCount)
            {
                assert(inCount > 0);

                uint32_t previous = inContext.Counter.load(std::memory_order_relaxed);
                
                for (;;)
                {
                    if (previous < inCount)
                    {
                        assert(false && "Context counter underflow");
                        break;
                    }

                    if (inContext.Counter.compare_exchange_weak(
                        previous, previous - inCount, std::memory_order_acq_rel, std::memory_order_relaxed))
                    {
                        break;
                    }
                }

                if (previous != inCount)
                    return;

                inContext.Cv.notify_all();
            }

            void CompleteJob(Context& inContext)
            {
                CompleteJobs(inContext, 1);
            }

            void Execute(Job &job)
            {
                JobDispatchArgs args{.GroupID = job.GroupID};
                for (uint32_t i = job.GroupOffset; i < job.GroupEnd; ++i)
                {
                    args.JobIndex       = i;
                    args.GroupIndex     = i - job.GroupOffset;
                    args.IsFirstInGroup = (i == job.GroupOffset);
                    args.IsLastInGroup  = (i == job.GroupEnd - 1);
                    job.Task(args);
                }

                CompleteJob(*job.Context);
            }

            bool TryExecuteLocalJob(uint32_t id)
            {
                Job job;
                if (!ThreadQueues[id]->PopFront(job))
                    return false;

                Execute(job);
                return true;
            }

            bool TryStealJob(uint32_t id)
            {
                for (uint32_t offset = 1; offset < NumThread; ++offset)
                {
                    const uint32_t queueIndex = (id + offset) % NumThread;
                    Job            job;
                    
                    if (!ThreadQueues[queueIndex]->PopBack(job))
                        continue;

                    Execute(job);
                    return true;
                }

                return false;
            }

            bool TryExecuteJob(uint32_t startIndex)
            {
                if (TryExecuteLocalJob(startIndex))
                    return true;

                if (TryStealJob(startIndex))
                    return true;
                /*for (uint32_t i = 0; i < NumThread; ++i)
                {
                    Job job;
                    const uint32_t queueIndex = (startIndex + i) % NumThread;
                    if (auto &queue = ThreadQueues[queueIndex]; queue && queue->PopFront(job))
                    {
                        Execute(job);
                        return true;
                    }
                }*/

                return false;
            }

            bool TryExecuteAnyJob()
            {
                for (uint32_t i = 0; i < NumThread; ++i)
                {
                    Job job;

                    if (ThreadQueues[i]->PopFront(job))
                    {
                        Execute(job);
                        return true;
                    }
                    if (ThreadQueues[i]->PopBack(job))
                    {
                        Execute(job);
                        return true;
                    }
                }

                return false;
            }

            void Submit(Job inJob)
            {
                {
                    std::scoped_lock lk(WakeMutex);

                    if (!Alive.load(std::memory_order_acquire))
                    {
                        throw std::runtime_error("JobSystem is shutdowned");
                    }

                    const uint32_t queueIndex = NextQueue.fetch_add(1, std::memory_order_relaxed) % NumThread;

                    ThreadQueues[queueIndex]->PushBack(std::move(inJob));
                }

                WakeCondition.notify_one();
            }
        };
        static State* s_State = nullptr;

        void Init()
        {
            PROFILE_FUNCTION();

            assert(s_State == nullptr);

            s_State = new State();

            for (uint32_t threadID{0}; threadID < s_State->NumThread; ++threadID)
            {
                s_State->Threads.emplace_back(
                        [&, threadID]
                        {
                            const std::string name = std::format("JobSystem_{}", threadID);
                            PROFILE_SETTHREADNAME(name.c_str());

                            while (s_State->Alive.load(std::memory_order_acquire))
                            {
                                if (s_State->TryExecuteJob(threadID))
                                    continue;

                                std::unique_lock lock(s_State->WakeMutex);
                                s_State->WakeCondition.wait(lock, [&] -> bool { 
                                    return !s_State->Alive.load(std::memory_order_acquire) || s_State->HasWork(); 
                                    });

                                if (!s_State->Alive.load(std::memory_order_acquire) && !s_State->HasWork())
                                    break;
                            }
                        });
            }
        }

        void Shutdown()
        {
            delete s_State;
            s_State = nullptr;
        }

        void Execute(Context &inContext, const JobTask &&inTask)
        {
            PROFILE_ZONE("Job execute: %i", inContext.Counter.load());

            const Job job = {
                    .Context     = &inContext,
                    .Task        = inTask,
                    .GroupID     = 0,
                    .GroupOffset = 0,
                    .GroupEnd    = 1,
            };

            s_State->ReserveJobs(inContext, 1);

            s_State->Submit(job);
        }

        void Dispatch(Context &ctx, uint32_t jobCount, uint32_t groupSize, const JobTask &&task)
        {
            PROFILE_FUNCTION();

            if (jobCount == 0 || groupSize == 0)
                return;

            const uint32_t groupCount = DispatchGroupCount(jobCount, groupSize);

            s_State->ReserveJobs(ctx, groupCount);

            Job job = {.Context = &ctx, .Task = task, };

            for (uint32_t groupID{0}; groupID < groupCount; ++groupID)
            {
                const uint32_t groupOffset = groupID * groupSize;
                const uint32_t remaining   = jobCount - groupOffset;
                const uint32_t groupEnd    = groupOffset + std::min(groupSize, remaining);

                job.GroupID     = groupID;
                job.GroupOffset = groupOffset;
                job.GroupEnd    = groupEnd;

                s_State->Submit(job);
            }
        }

        uint32_t DispatchGroupCount(uint32_t jobCount, uint32_t groupSize)
        {
            return jobCount / groupSize + static_cast<uint32_t>(jobCount % groupSize != 0);
        }

        bool IsBusy(const Context &inContext)
        {
            return inContext.Counter.load(std::memory_order_acquire) > 0;
        }

        void Wait(Context &inContext)
        {
            PROFILE_FUNCTION();

            {
                std::scoped_lock lock(inContext.Mutex);
                if (inContext.GetState() == Context::EState::Idle)
                {
                    //fmt::println("Context already in Idle");
                    return;
                }

                if (inContext.GetState() == Context::EState::Wait)
                {
                    fmt::println("Context is already being waited");

                    throw std::logic_error("Context is already being waited");
                }

                inContext.m_State == Context::EState::Wait;
            }

            while (IsBusy(inContext))
            {
                if (s_State->TryExecuteAnyJob())
                    continue;

                std::unique_lock lock(inContext.Mutex);
                inContext.Cv.wait(lock, [&] { return inContext.Counter.load(std::memory_order_acquire) == 0; });
            }

            {
                std::scoped_lock lock(inContext.Mutex);
                assert(inContext.Counter.load(std::memory_order_acquire) == 0);
                inContext.m_State = Context::EState::Idle;
            }
        }

    } // namespace JobSystem
} // namespace MamontEngine
