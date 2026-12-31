#include "ECS/Components/AudioComponent.h"
#include "Audio/Sound.h"

#include "Utils/Reflection.h"
#include "Core/Engine.h"
#include "Core/Log.h"

#include "Asset/AssetManager.h"

namespace MamontEngine
{
    IMPLEMENT_REFLECT_COMPONENT(AudioComponent, "AudioComponent")
    {
        meta.base<Component>();
        meta.data<&AudioComponent::SoundAsset, entt::as_ref_t>("SoundSource").custom<EAssetType>(EAssetType::Audio);
        meta.data<&AudioComponent::IsLoop, entt::as_ref_t>("Loop");
    }
    FINISH_REFLECT()

    AudioComponent::AudioComponent() = default;

    AudioComponent::~AudioComponent()
    {
        Stop();
    }

    bool AudioComponent::LoadSound()
    {
        if (SoundAsset.IsLoaded())
            return true;

        if (!SoundAsset.GetID())
            return false;

        auto sound = AssetManager::Get().LoadAsset<Sound>(SoundAsset.GetID());

        if (sound == nullptr)
            return false;

        SoundAsset.Set(std::move(sound));
        return true;
    }
    
    void AudioComponent::Play()
    {
        Stop();

        if (!LoadSound())
            return;

        m_PlaybackHandle = MEngine::Get().GetAudioSystem().PlaySound(SoundAsset.GetShared(), IsLoop);
    }
    
    void AudioComponent::Pause()
    {
        if (m_PlaybackHandle != 0)
        {
            MEngine::Get().GetAudioSystem().PauseSound(m_PlaybackHandle);
        }

    }
    
    void AudioComponent::Stop()
    {
        if (m_PlaybackHandle != 0)
        {
            MEngine::Get().GetAudioSystem().StopSound(m_PlaybackHandle);
            m_PlaybackHandle = 0;
        }
    }

    void AudioComponent::SetLooping(bool inValue)
    {

    }

    bool AudioComponent::IsPlaying() const
    {
        return m_PlaybackHandle != 0 && MEngine::Get().GetAudioSystem().IsPlaying(m_PlaybackHandle);
    }

}