#pragma once
#include <glm/vec3.hpp>

#include "GameComponent.h"

using namespace Game;

namespace Game
{
    /// [tdbe] Multiple types of lights (incl volumetric).
    /// [RequireComponentOnOwnerEntities(typeof<CTransform>))]
    /// [RequireOwnerRestriction(1)]
    struct CLight : public GameComponent
    {
      public:
        static const struct LightTypes
        {
            static const int LIGHT_TYPE_DIRECTIONAL = 0;
            static const int LIGHT_TYPE_POINT = 1;
            static const int LIGHT_TYPE_SPHERE = 2;
            static const int LIGHT_TYPE_TUBE = 3;
            static const int LIGHT_TYPE_CUBE = 4;
            static const int LIGHT_TYPE_QUAD = 5;
            static const int LIGHT_TYPE_DISC = 6;

            static const int LIGHT_TYPE_TENTACLE = 103;
        } lightTypes;

        virtual const std::span<GameDataId::ID> GetOwnerIDs()
        {
            return std::span<GameDataId::ID>(owners);
        }
        virtual size_t CountValidOwners() const override;
        virtual void AddOwnerId(GameDataId::ID owner) override;
        virtual void ClearOwnerId(GameDataId::ID owner) override;
        virtual void ClearOwnerIds() override;

        /// [tdbe] update light properties (also relies on the owner's CTransform)
        void SetRenderProperties(int lightType);
        /// [tdbe] update light properties (also relies on the owner's CTransform)
        /// <param name="colorAndIntensity">You are technically allowed to use values above 1.0</param>
        void SetRenderProperties(glm::vec4 colorAndIntensity, int lightType);
        /// [tdbe] update light properties (also relies on the owner's CTransform)
        /// <param name="colorAndIntensity">You are technically allowed to use values above 1.0</param>
        void SetRenderProperties(glm::vec4 colorAndIntensity);
        /// [tdbe] update light properties (also relies on the owner's CTransform)
        void SetRenderProperties(glm::vec3 color);
        /// [tdbe] update light properties (also relies on the owner's CTransform)
        /// <param name="colorAndIntensity">You are technically allowed to use values above 1.0</param>
        /// <param name="radiusMultiplier">Extra radius to adjust in addition to the radius coming from the light's transform's scale.</param>
        void SetRenderProperties(glm::vec4 colorAndIntensity, float radiusMultiplier);
        /// [tdbe] update light properties (also relies on the owner's CTransform)
        /// <param name="colorAndIntensity">You are technically allowed to use values above 1.0</param>
        /// <param name="radiusMultiplier">Extra radius to adjust in addition to the radius coming from the light's transform's scale.</param>
        void SetRenderProperties(glm::vec4 colorAndIntensity, float radiusMultiplier, int lightType);
        /// [tdbe] update light properties (also relies on the owner's CTransform)
        /// <param name="radiusMultiplier">Extra radius to adjust in addition to the radius coming from the light's transform's scale.</param>
        void SetRenderProperties(float radiusMultiplier, int lightType);
        /// [tdbe] update light properties (also relies on the owner's CTransform)
        /// <param name="radiusMultiplier">Extra radius to adjust in addition to the radius coming from the light's transform's scale.</param>
        void SetRenderProperties(float radiusMultiplier);
        /// [tdbe] send this to the shaders, it represents everything about this light
        glm::mat4 GetShaderMatrix();

        /// [tdbe] just a dumb flag that tells the shaders to skip past this light in their for loop 
        /// (we still send this light's data to the shader as part of the fixed lights array)
        void SetVisible(bool visible);
        bool IsVisible();

        /// [tdbe] ECS Note: this can and will be called from within a thread. (the thread running on this item's chunk)
        /// so for every unsafe operation (modifying dependencies external to this compinent), queue a ECB command!
        virtual void NotifyItemCleared(bool unsafe, bool clearDataLoadedFromStorage = false) override;
        
        /// [tdbe] this is just a wrapper for scriptable <see cref="GameData"/> it shouldn't be here but people are used to it here.
        void SetName(std::string name);

        /// [tdbe] this is just a wrapper for scriptable <see cref="GameData"/> it shouldn't be here but people are used to it here.
        std::string GetName() const;

        /// [tdbe] You shouldn't call this constructor directly, instead use <see cref="TiledGameDataPool::GetFreeItem"/> or <see cref="TiledGameDataPoolsGroup::GetFreeItem"/> or <see cref="TiledGameDataPoolsTable::GetFreeItem"/>
        /// See <see cref="GameData::LoadGameWorlds"/>. And remember to add it to some <see cref="GameEntity"/> or <see cref="GameEntityObject"/>.
        CLight(GameDataId::ID id = {}, GameDataId::ID owner = {});
        ~CLight();

      private:
        bool isVisible = true;
        float lightType = LightTypes::LIGHT_TYPE_DIRECTIONAL;
        /// [tdbe] extra radius to adjust in addition to the radius coming from the light's transform's scale.
        float radiusMultiplier = 1.0f;

        // [tdbe] each matrix row is: const int COLOR = 0 (.w means disabled if 0.0); const int CENTRAL_VEC = 1 (and .w
        // is radius); const int SHAPE_VEC_0 = 2; const int SHAPE_VEC_1 = 3;
        glm::mat4 shaderMatrix = glm::mat4(1.0f);
        glm::vec4 colorAndIntensity = glm::vec4(1.0f);

        // [tdbe] for lights, the matrix will be baked into the multi value shadermatrix that gets sent to the shaders
        glm::mat4 GetOwnerTransformWorldMatrix();
        void SetShaderProperties();

        /// [tdbe] Shared Component owners. (the base class only stores one inline owner)
        /// At some stage of the frame, owners can expire, and this must be updated, <see cref="ClearOwnerId"/>, <see cref="NotifyItemCleared"/>.
        std::vector<GameDataId::ID> owners;
    };
} // namespace Game