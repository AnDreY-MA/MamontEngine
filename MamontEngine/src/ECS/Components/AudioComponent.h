#pragma once

#include "ECS/Components/Component.h"
#include "Asset/AssetHandle.h"
#include "Audio/AudioSystem.h"
#include "Audio/Sound.h"

namespace MamontEngine
{
    class Sound;
    class AudioSystem;

	struct AudioComponent : public Component
	{
    private:
        REFLECT();

    public:
        AudioComponent();
        ~AudioComponent();

        bool LoadSound();

        void Play();
        void Pause();
        void Stop();

        void SetLooping(bool inValue);

        bool IsPlaying() const;

        AssetHandle<Sound> SoundAsset;
        SoundHandle        m_PlaybackHandle{};

        bool IsLoop{false};
	};
}

namespace cereal
{
    template<typename Archive>
    void serialize(Archive& ar, MamontEngine::AudioComponent& component)
    {
        ar(component.SoundAsset, component.IsLoop);
    }
}