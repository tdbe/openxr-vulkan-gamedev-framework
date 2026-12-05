#pragma once
#include "GameComponent.h"
#include "../GameDataId.h"

namespace Game
{
    /// [tdbe] Shared Component. The mesh is part of a global memory span of indices for the locations of vertices (positions, normals) and
    /// triangle indices on the mesh. <see cref="MeshData"/> 
    /// Here we just store the AABB and start location and count of the indices for one mesh.
    /// One mesh/model can be rendered multiple times with different materials etc. 
    struct CModel final : public GameComponent
    {
      public:
        size_t firstIndex = 0u;
        size_t indexCount = 0u;
        /// [tdbe] object-space mesh bounds; not processed by the entity's CTransform Matrix. 
        /// Use the <see cref="CBounds"/> and <see cref="CTransform"/> components instead.
        glm::vec3 minPointAABB = glm::vec3(0.0f);
        // [tdbe] object-space mesh bounds; not processed by the entity's CTransform Matrix.
        /// Use the <see cref="CBounds"/> and <see cref="CTransform"/> components instead.
        glm::vec3 maxPointAABB = glm::vec3(0.0f);

        virtual const std::span<GameDataId::ID> GetOwnerIDs() override
        {
            return std::span<GameDataId::ID>(owners);
        };
        
        virtual size_t CountValidOwners() const override
        {
            size_t count = 0;
            for (size_t i = 0u; i < owners.size(); i++)
            {
                if (owners[i].version == GameDataId::FREE)
                    continue;
                count++;
            }
            return count;
        };

        virtual void AddOwnerId(GameDataId::ID owner) override
        {
            if (owner.IsCleared())
                std::throw_with_nested(std::exception(
                    ("[CModel][AddOwnerId]\t You're trying to add an owner which is invalid (cleared): " +
                    owner.PrintGlobalUidToString() + " to Game Component: " + id.PrintGlobalUidToString() + ".")
                        .c_str()));

            for (size_t i = 0u; i < owners.size(); i++)
            {
                if (owners[i].Equals(owner))
                {
                    owners[i] = owner;
                    return;
                }
            }
            owners.emplace_back(owner);
            this->owner = owner;
        };

        virtual void ClearOwnerId(GameDataId::ID owner) override
        {
            for (size_t i = 0u; i < owners.size(); i++)
            {
                if (owners[i].Equals(owner))
                {
                    owners.erase(owners.begin() + i);
                    break;
                }
            }
            this->owner = owners.empty() ? GameDataId::ID{} : owners.back();
        };

        virtual void ClearOwnerIds() override
        {
            owners.clear();
            this->owner = GameDataId::ID{};
        };

        /// [tdbe] ECS Note: this can and will be called from within a thread. (the thread running on this item's chunk)
        /// so for every unsafe operation (modifying dependencies external to this compinent), queue a ECB command!
        virtual void NotifyItemCleared(bool unsafe, bool clearDataLoadedFromStorage = false) override
        {
            #ifdef DEBUG_VERBOSE
            if(!unsafe)
                util::DebugLog("[Component][Model]\t clearing this item: " + this->id.PrintGlobalUidToString());
            #endif
            GameComponent::NotifyItemCleared(unsafe, clearDataLoadedFromStorage);
            firstIndex = 0u;
            indexCount = 0u;
        };
        
        /// [tdbe] this is just a wrapper for scriptable <see cref="GameData"/> it shouldn't be here but people are used to it here.
        void SetName(std::string name);

        /// [tdbe] this is just a wrapper for scriptable <see cref="GameData"/> it shouldn't be here but people are used to it here.
        std::string GetName() const;

        /// [tdbe] You shouldn't call this constructor directly, instead use <see cref="TiledGameDataPool::GetFreeItem"/> or <see cref="TiledGameDataPoolsGroup::GetFreeItem"/> or <see cref="TiledGameDataPoolsTable::GetFreeItem"/>
        /// See <see cref="GameData::LoadGameWorlds"/>. And remember to add it to some <see cref="GameEntity"/> or <see cref="GameEntityObject"/>.
        CModel(GameDataId::ID id = {}, GameDataId::ID owner = {}) : GameComponent(id, owner)
        {
        };
        ~CModel() {};

      private:
        /// [tdbe] Shared Component owners. (the base class only stores one inline owner)
        /// At some stage of the frame, owners can expire, and this must be updated, <see cref="ClearOwnerId"/>, <see cref="NotifyItemCleared"/>.
        std::vector<GameDataId::ID> owners;
    };
}