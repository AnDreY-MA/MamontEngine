#include "Log.h"
#include <vadefs.h>
#include <print>
namespace MamontEngine
{
    Log *Log::s_Instance = nullptr;

    Log::Log()
    {
        s_Instance = this;
        s_Instance->Clear();
    }

    Log::~Log()
    {
        s_Instance->Clear();
        s_Instance = nullptr;
    }

    void Log::Clear()
    {
        s_Instance->m_TextBuffer.clear();
        s_Instance->m_LineOffsets.clear();
        s_Instance->m_LineOffsets.push_back(0);
        s_Instance->m_Levels.clear();
    }

    void Log::AddMessage(const LogCategory &inCategory, ELevel inLevel, const std::string &inMessage)
    {
        const std::string resultMessage = std::format("[{}] {}", inCategory.GetName(), inMessage);

        s_Instance->AddMessage(inLevel, resultMessage);
    }

    void Log::AddMessage(const ELevel inLevel, const std::string &inMessage)
    {
        std::lock_guard lock(m_Mutex);
        const int         old_size    = m_TextBuffer.size();
        std::string withNewline = inMessage + '\n';
        m_TextBuffer.append(withNewline.c_str());
        //fmt::print(withNewline.c_str());

        for (int i = old_size; i < m_TextBuffer.size(); i++)
        {
            if (m_TextBuffer[i] == '\n')
            {
                m_LineOffsets.push_back(i + 1);
                m_Levels.push_back(inLevel);
            }
        }
        std::println("{}", withNewline);
    }

    ImGuiTextBuffer &Log::GetTextBuffer()
    {
        return s_Instance->m_TextBuffer;
    }

    const ImVector<int> &Log::GetLineOffsets()
    {
        return s_Instance->m_LineOffsets;
    }

    const ImVector<Log::ELevel> &Log::GetLevels()
    {
        return s_Instance->m_Levels;
    }

}