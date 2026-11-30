#pragma once
#include <cstdarg>
#include <format>
#include <concepts>
#include <mutex>

namespace MamontEngine
{
    class LogCategory
    {
    public:
        explicit LogCategory(const std::string &inName) : m_Name(inName)
        {
        }
        ~LogCategory() = default;

        const std::string &GetName() const
        {
            return m_Name;
        }

    private:
        std::string m_Name;
    };

    class Log : NonMovable
    {
    public:
        explicit Log();
        ~Log();

        enum class ELevel : uint8_t
        {
            Info = 0,
            Warning,
            Error
        };

        template <typename... Args>
        static void Info(const std::format_string<Args...> fmt, Args &&...args)
        {
            if (!s_Instance)
                return;

            s_Instance->AddMessage(ELevel::Info, std::format(fmt, std::forward<Args>(args)...));
        }

        template <typename... Args>
        static void Warn(const std::format_string<Args...> fmt, Args &&...args)
        {
            if (!s_Instance)
                return;

            s_Instance->AddMessage(ELevel::Warning, std::format(fmt, std::forward<Args>(args)...));
        }

        template <typename... Args>
        static void Error(const std::format_string<Args...> fmt, Args &&...args)
        {
            if (!s_Instance)
                return;

            s_Instance->AddMessage(ELevel::Error, std::format(fmt, std::forward<Args>(args)...));
        }

        static void AddMessage(const LogCategory &inCategory, ELevel inLevel, const std::string &inMessage);

        static ImGuiTextBuffer &GetTextBuffer();

        static const ImVector<int> &GetLineOffsets();

        static const ImVector<ELevel> &GetLevels();

        static void Clear();

    private:
        ImGuiTextBuffer  m_TextBuffer;
        ImVector<int>    m_LineOffsets;
        ImVector<ELevel> m_Levels;

        std::mutex m_Mutex;

        static Log *s_Instance;

        void AddMessage(const ELevel inLevel, const std::string &inMessage);
    };

    template <typename T>
    concept ValidLogCategory = std::constructible_from<LogCategory, T>;

} // namespace MamontEngine


#define DEFINE_LOG_CATEGORY(name)                                                                                                                              \
    namespace                                                                                                                                                  \
    {                                                                                                                                                          \
        const MamontEngine::LogCategory name(#name);                                                                                                           \
    }

#define ME_LOG_IMPL(category, level, str, ...)                                                                                                                 \
    do                                                                                                                                                         \
    {                                                                                                                                                          \
        static_assert(MamontEngine::ValidLogCategory<decltype(category)>, "Category must be of type LogCategory");                                             \
        MamontEngine::Log::AddMessage(category, MamontEngine::Log::ELevel::level, fmt::format(str, ##__VA_ARGS__));                                                           \
    }                                                                                                                                                          \
    while (0)

#define ME_LOG(category, level, str, ...) ME_LOG_IMPL(category, level, str, ##__VA_ARGS__)

DEFINE_LOG_CATEGORY(LogTemp);
