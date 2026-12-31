#include "Audio/AudioSystem.h"

#include "Core/Log.h"

#include "soloud/include/soloud_wav.h"
#include <soloud/include/soloud.h>
#include "Audio/Sound.h"

namespace MamontEngine
{
    DEFINE_LOG_CATEGORY(LogAudioSystem);

    constexpr int  AudioSampleRate = 48000;
    constexpr int  AudioFrameSize  = 512;

    AudioSystem::AudioSystem()
    {
        m_Soloud              = std::make_unique<SoLoud::Soloud>();
        const auto initResult = m_Soloud->init(SoLoud::Soloud::CLIP_ROUNDOFF, SoLoud::Soloud::MINIAUDIO,
                                        AudioSampleRate,
                                        AudioFrameSize);


        Log::Info("Soloud init: {}", !initResult);

        m_Soloud->setGlobalVolume(1.0f);
        m_Soloud->setMaxActiveVoiceCount(128);
    }

    AudioSystem::~AudioSystem()
    {
        StopAll();
        
        m_Soloud->deinit();
    }

    void AudioSystem::Update()
    {
        m_Soloud->update3dAudio();

        std::erase_if(m_ActiveSounds, [this](const auto &entry) { return !m_Soloud->isValidVoiceHandle(entry.first); });
    }

    SoundHandle AudioSystem::PlaySound(std::shared_ptr<Sound> sound, bool isLooping)
    {
        if (!sound || !sound->IsLoaded())
        {
            ME_LOG(LogAudioSystem, Warning, "Cannot play invalid or unloaded sound");
            return 0;
        }

        const auto handle = m_Soloud->play(sound->GetWav());

        if (handle == 0)
        {
            ME_LOG(LogAudioSystem, Error, "Failed to play sound");
            return 0;
        }

        m_Soloud->setLooping(handle, isLooping);

        m_ActiveSounds.emplace(handle, std::move(sound));

        return handle;
    }

    void AudioSystem::PauseSound(SoundHandle handle)
    {
        if (m_Soloud->isValidVoiceHandle(handle))
        {
            m_Soloud->setPause(handle, true);
        }
    }

    void AudioSystem::ResumeSound(SoundHandle handle)
    {
        if (m_Soloud->isValidVoiceHandle(handle))
        {
            m_Soloud->setPause(handle, false);
        }
    }

    void AudioSystem::StopSound(SoundHandle handle)
    {
        if (handle == 0)
            return;

        if (m_Soloud->isValidVoiceHandle(handle))
            m_Soloud->stop(handle);

        m_ActiveSounds.erase(handle);
    }

    void AudioSystem::StopAll()
    {
        m_Soloud->stopAll();
        m_ActiveSounds.clear();
    }

    bool AudioSystem::IsPlaying(SoundHandle handle) const
    {
        return handle != 0 && m_Soloud->isValidVoiceHandle(handle);
    }

    bool AudioSystem::LoadSound(std::string_view inFilePath)
    {
        const std::string filePath{inFilePath};

        /*if (auto it = m_Sounds.find(filePath); it != m_Sounds.end() && it->second)
        {
            return true;
        }

        auto       wav    = std::make_shared<SoLoud::Wav>();
        const auto result = wav->load(filePath.c_str()); 
        if (result != SoLoud::SO_NO_ERROR)
        {
            Log::Error("Error loading wav '{}': code {}", filePath, static_cast<int>(result));
            return false;
        }

        m_Sounds.emplace(filePath, std::move(wav));*/
        return true;
    }
} // namespace MamontEngine
