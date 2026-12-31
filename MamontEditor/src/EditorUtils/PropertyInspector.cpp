#include "PropertyInspector.h"
#include "Utils/MetaInspector.h"
#include "Graphics/Resources/Models/Model.h"
#include "Core/Engine.h"
#include "EditorUtils/EditorUtils.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetHandle.h"
#include "Core/Log.h"
#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>
#include <entt/meta/factory.hpp>
#include <entt/meta/meta.hpp>
#include "Scripting/Script.h"
#include <Audio/Sound.h>

namespace MamontEditor
{
    static bool AssetPicker(MamontEngine::UID &assetID, MamontEngine::EAssetType type)
    {
        using namespace MamontEngine;

        const auto &registry = AssetManager::Get().GetRegistry();
        const auto *metadata = registry.Find(assetID);

        const std::string currentName = metadata ? metadata->GetRuntimePath().stem().string() : "None";

        if (!ImGui::BeginCombo("##Asset", currentName.c_str()))
            return false;

        bool changed = false;

        if (ImGui::Selectable("None", !assetID) && assetID)
        {
            assetID = UID{0};
            changed = true;
        }

        for (const auto *entry : registry.GetAssetsByType(type))
        {
            const bool isSelected = assetID == entry->ID;

            const auto displayName = entry->GetRuntimePath().stem().string();
            const auto id    = static_cast<uint64_t>(entry->ID);

            ImGui::PushID(id);

            if (ImGui::Selectable(displayName.c_str(), isSelected) && !isSelected)
            {
                assetID = entry->ID;
                changed = true;
            }

            if (isSelected)
                ImGui::SetItemDefaultFocus();

            ImGui::PopID();
        }

        ImGui::EndCombo();

        return changed;
    }

    template <typename T>
        requires std::derived_from<T, MamontEngine::Asset>
    static bool InspectAsset(MamontEngine::AssetHandle<T> &asset, MamontEngine::EAssetType type)
    {
        using namespace MamontEngine;

        UID assetID = asset.GetID();

        if (!AssetPicker(assetID, type))
            return false;

        if (!assetID)
        {
            asset.Reset();
            return true;
        }

        asset.SetID(assetID);
        asset.Set(AssetManager::Get().LoadAsset<T>(assetID));

        return true;
    }

    template <typename T>
        requires std::derived_from<T, MamontEngine::Asset>
    static void RegisterAssetInspector()
    {
        entt::meta_factory<MamontEngine::AssetHandle<T>>().func<&InspectAsset<T>>(f_Inspect);
    }

    void InitPropertyInspector()
    {
        using namespace MamontEngine;
        RegisterAssetInspector<Model>();
        RegisterAssetInspector<Script>();
        RegisterAssetInspector<Sound>();
       // RegisterAssetInspector<Material>();
        //RegisterAssetInspector<Texture>();
    }

    void InspectProperty(entt::meta_any &property, entt::meta_data &propertyMeta, const entt::id_type propertyID)
    {
        using namespace MamontEngine;

        ImGui::PushID(static_cast<int>(propertyID));
        ImGui::Indent(10.f);

        if (const auto *assetType = static_cast<const EAssetType *>(propertyMeta.custom()); assetType)
        {
            if (const auto inspectFunction = propertyMeta.type().func(f_Inspect); 
                inspectFunction)
            {
                inspectFunction.invoke(property, *assetType);
            }
        }
        else
        {
            const std::string label = propertyMeta.name() ? std::string{propertyMeta.name()} : std::string{propertyMeta.type().info().name()};

            InspectType(label, property, propertyMeta);
        }

        ImGui::Unindent(10.f);
        ImGui::PopID();
    }


       /* if (propertyType.is_pointer_like())
        {
            if (entt::meta_any ref = *property; ref && ref.allow_cast<Asset>())
            {
                if (auto* asset = ref.try_cast<Asset>(); asset)
                {
                    const auto& p = asset->GetPath();
                    const std::string selectedString = p.stem().string();

                    if (ImGui::BeginCombo("##File", selectedString.c_str()))
                    {
                        const auto extensions = AssetManager::GetExtensionsFromType(asset->GetType());
                        const std::vector<std::string>       files      = MamontEditor::ScanFolder(AssetsPath, extensions, true);
                        for (const auto &file : files)
                        {
                            const bool isSelected = (selectedString == file);

                            const std::filesystem::path pathFile{file};

                            if (ImGui::Selectable(pathFile.lexically_relative(AssetsPath).filename().string().c_str(), isSelected))
                            {
                                asset->Load(file);
                            }

                            if (isSelected)
                            {
                                ImGui::SetItemDefaultFocus();
                            }
                        }
                        ImGui::EndCombo();
                    }
                    
                    if (ref.allow_cast<Model>())
                    {
                        if (auto model = static_cast<Model *>(asset); model)
                        {
                            ImGui::Text("Nodes: %i", model->GetSizeNodes());
                            ImGui::Text("Meshes: %i", model->GetSizeMeshes());
                            ImGui::Text("Textures size: %i", model->GetTexturesSize());

                            if (ImGui::TreeNodeEx("Materials"))
                            {
                                for (size_t i{0}; i < model->GetSizeMaterials(); i++)
                                {
                                    auto material = model->GetMaterial(i);
                                    if (!material)
                                        continue;

                                    ImGui::PushID(static_cast<int>(i));

                                    if (ImGui::TreeNode(material->Name.c_str()))
                                    {
                                        if (ImGui::ColorEdit4("Base Color", &material->Constants.ColorFactors[0]))
                                            material->IsDirty = true;
                                        if (ImGui::DragFloat("Metallic", &material->Constants.MetalicFactor, 0.01f, 0.f, 1.f))
                                        {
                                            material->IsDirty = true;
                                        }
                                        if (ImGui::DragFloat("Roughness", &material->Constants.RoughFactor, 0.01f, 0.f, 1.f))
                                        {
                                            material->IsDirty = true;
                                        }

                                        ImGui::TreePop();
                                    }

                                    ImGui::PopID();
                                }

                                ImGui::TreePop();
                            }
                        }

                    }
                }
            }
        }

        ImGui::Unindent(10.f);
        ImGui::PopID();
    }*/

    void InspectType(const std::string& name, entt::meta_any& value, entt::meta_data& meta)
    {
        if (meta.type().is_pointer_like())
        {
            if (entt::meta_any ref = *value; ref && !ref.allow_cast<MamontEngine::Asset>())
            {
                const std::string childId = name + "Field";
                ImGui::BeginChild(childId.c_str());
                ImGui::Indent(10);
                for (auto [id, metaData] : ref.type().data())
                {
                    auto        instance = metaData.get(ref);
                    const std::string metaName = std::string(metaData.name());
                    InspectType(metaName, instance, metaData);
                    metaData.set(ref, instance);
                }
                ImGui::Unindent(10);
                ImGui::Separator();
                ImGui::EndChild();
            }

            return;
        }

        if (!value.type().func(f_Inspect))
        {
            ImGui::Text("No meta inspect function detected\n");
            return;
        }

        auto propertyInspected = value.type().func(f_Inspect).invoke({}, name.c_str(), entt::forward_as_meta(value), meta);

        if (!propertyInspected)
            ImGui::TextColored(ImVec4(1, 0, 0, 1), "Failed to render type");
    }

    void InspectComponent(entt::registry &registry, entt::entity owner, entt::meta_any &data)
    {
        using namespace MamontEngine;
        if (!data)
        {
            Log::Warn("InspectComponent: invalid data");
            return;
        }

        const auto dataType = data.type();

        constexpr ImGuiTreeNodeFlags TREE_FLAGS = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_AllowItemOverlap |
                                                  ImGuiTreeNodeFlags_Framed | ImGuiTreeNodeFlags_FramePadding;

        const bool menuOpen = ImGui::CollapsingHeader(dataType.name(), TREE_FLAGS);

        // TODO: Fix for MeshComponent
        if (ImGui::BeginPopupContextItem())
        {
            if (ImGui::Button("Remove"))
            {
                data.type().func(f_RemoveComponent).invoke({}, entt::forward_as_meta(registry), owner);
            }

            ImGui::EndPopup();
        }

        if (!menuOpen)
            return;

        const std::string id = std::to_string(dataType.id()).append("Component");
        ImGui::PushID(id.c_str());
        ImGui::Indent(10.f);

        for (auto &&[proprtyId, propertyMetaData] : data.type().data())
        {
            auto instance = propertyMetaData.get(data);

            InspectProperty(instance, propertyMetaData, proprtyId);
            propertyMetaData.set(data, instance);
        }

        ImGui::Unindent(10.f);
        ImGui::PopID();
    }
}