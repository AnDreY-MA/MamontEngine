#include "Audio/Sound.h"
#include "Utils/Reflection.h"
#include "Core/Engine.h"
#include "Core/Log.h"
#include "Audio/AudioSystem.h"
#include "Asset/AssetImporter.h"

namespace MamontEngine
{
    DEFINE_LOG_CATEGORY(LogSound);
    /*IMPLEMENT_REFLECT_OBJECT(Sound)
    {
        meta.base<Asset>();
        meta.data<&Sound::m_FilePath>("File");
    }
    FINISH_REFLECT()*/

    Sound::Sound()
    {
        m_Type = EAssetType::Audio;
    }

    Sound::~Sound()
    {
    }

    bool Sound::Load(std::string_view inFilePath)
    {
        SoundData soundData{};

        const std::filesystem::path filePath{inFilePath};

        if (!AssetArchive::Load(filePath, EAssetType::Audio, soundData))
        {
            ME_LOG(LogSound, Error, "Failed to load sound asset: {}", filePath.string());
            return false;
        }

        if (soundData.Data.empty() || soundData.Data.size() > std::numeric_limits<unsigned int>::max())
        {
            ME_LOG(LogSound, Error, "Invalid sound data: {}", filePath.string());
            return false;
        }

        const auto result = m_Wav.loadMem(soundData.Data.data(), static_cast<unsigned int>(soundData.Data.size()), true, false);

        if (result != SoLoud::SO_NO_ERROR)
        {
            ME_LOG(LogSound, Error, "Failed to decode sound '{}': code {}", filePath.string(), static_cast<int>(result));
            return false;
        }

        m_FilePath = filePath.generic_string();
        m_Loaded   = true;

        return true;
    }


}