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
            std::deque<Job>    Queue;
            mutable std::mutex Locker;

        public:
            void PushBack(Job job)
            {
                std::scoped_lock<std::mutex> lock(Locker);
                Queue.push_back(std::move(job));
            }

            bool PopFront(Job &job)
            {
                std::scoped_lock<std::mutex> lock(Locker);
                if (Queue.empty())
                    return false;

                job = std::move(Queue.front());
                Queue.pop_front();
                return true;
            }

            bool Empty() const noexcept
            {
                std::scoped_lock lock(Locker);
                return Queue.empty();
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
                Alive.store(false, std::memory_order_release);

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

                if (job.Context->Counter.fetch_sub(1, std::memory_order_acq_rel) == 1)
                {
                    std::scoped_lock lock(job.Context->Mutex);
                    job.Context->Cv.notify_all();
                }
            }

            bool TryExecuteJob(uint32_t startIndex)
            {
                for (uint32_t i = 0; i < NumThread; ++i)
                {
                    Job job;
                    const uint32_t queueIndex = (startIndex + i) % NumThread;
                    if (auto &queue = ThreadQueues[queueIndex]; queue && queue->PopFront(job))
                    {
                        Execute(job);
                        return true;
                    }
                }

                return false;
            }

            void Submit(Job inJob)
            {
                std::scoped_lock lk(WakeMutex);

                const uint32_t queueIndex = NextQueue.fetch_add(1, std::memory_order_relaxed) & NumThread;

                ThreadQueues[queueIndex]->PushBack(std::move(inJob));

                WakeCondition.notify_one();
            }
        };
        static State *s_State = nullptr;

        void Init()
        {
            PROFILE_FUNCTION();

            assert(s_State == nullptr);

            s_State = new State();

            State *state = s_State;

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

            inContext.Counter.fetch_add(1, std::memory_order_relaxed);

            const Job job = {
                    .Context     = &inContext,
                    .Task        = inTask,
                    .GroupID     = 0,
                    .GroupOffset = 0,
                    .GroupEnd    = 1,
            };

            s_State->Submit(job);
        }

        void Dispatch(Context &ctx, uint32_t jobCount, uint32_t groupSize, const JobTask &&task)
        {
            PROFILE_FUNCTION();

            if (jobCount == 0 || groupSize == 0)
                return;

            const uint32_t groupCount = DispatchGroupCount(jobCount, groupSize);

            ctx.Counter.fetch_add(groupCount, std::memory_order_relaxed);

            Job job = {.Context = &ctx, .Task = task, };

            for (uint32_t groupID{0}; groupID < groupCount; ++groupID)
            {
                job.GroupID     = groupID;
                job.GroupOffset = groupID * groupSize;
                job.GroupEnd    = std::min(job.GroupOffset + groupSize, jobCount);

                const uint32_t queueIndex = s_State->NextQueue.fetch_add(1) % s_State->NumThread;
                s_State->ThreadQueues[queueIndex]->PushBack(std::move(job));
            }

            s_State->WakeCondition.notify_one();
        }


        uint32_t DispatchGroupCount(uint32_t jobCount, uint32_t groupSize)
        {
            return (jobCount + groupSize - 1) / groupSize;
        }

        bool IsBusy(const Context &inContext)
        {
            return inContext.Counter.load(std::memory_order_acquire) > 0;
        }

        void Wait(Context &inContext)
        {
            PROFILE_FUNCTION();

            while (IsBusy(inContext))
            {
                if (!s_State->TryExecuteJob(0))
                {
                    std::unique_lock lock(inContext.Mutex);
                    inContext.Cv.wait(lock, [&] { return inContext.Counter.load(std::memory_order_acquire) == 0; });
                }
            }
        }

    } // namespace JobSystem
} // namespace MamontEngine
