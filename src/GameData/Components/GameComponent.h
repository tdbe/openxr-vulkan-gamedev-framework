#pragma once
#include <span>
#include <string>
#include <vector>   

#include "../GameDataId.h"
#include "../GameData.h"

namespace Game
{
    struct GameEntityObject;// [tdbe] newb-friendly-note: predeclaring here because we're only storing a pointer to the owner (and we need to avoid circular dependency)

    /// [tdbe] Note on chunking, memory layout, cache: most common components are non-shared (single owner).
    /// But some of the wording / virtual functions imply multiple owners, to support derived shared components (e.g. <see cref="CMaterial"/>, <see cref="CModel"/>
    /// For shared components, the singular <see cref="owner"/> param becomes a cache of the most recently added owner.
    struct GameComponent : GameDataId
    {
      public:
        /// [tdbe] ECS Note: short-lived (at most 1 frame) - the owners can change (in addition to some version ids maybe becoming outdated).
        /// [tdbe] Non-shared (single owner) components return a span over the 1 <see cref="owner"/>, shared components return their owners vector (which can be empty).
        virtual const std::span<GameDataId::ID> GetOwnerIDs()
        {
          return std::span<GameDataId::ID>(&owner, 1);
        };
        /// [tdbe] The single owner or on shared components the most recently added owner.
        GameDataId::ID GetOwnerID() const
        {
          return owner;
        };
        /// [tdbe] The single owner or on shared components the most recently added owner.
        const GameEntity* GetOwner() const
        {
          return GameData::Instance().GetEntity(owner);
        };
        virtual size_t CountValidOwners() const;

        virtual void AddOwnerId(GameDataId::ID owner);
        virtual void ClearOwnerId(GameDataId::ID owner);
        virtual void ClearOwnerIds();

        /// [tdbe] ECS Note: this can and will be called from within a thread. (the thread running on this item's chunk)
        /// so for every unsafe operation (modifying dependencies external to this compinent), queue a ECB command!
        virtual void NotifyItemCleared(bool unsafe, bool clearDataLoadedFromStorage = false) override;

        /// [tdbe] You shouldn't call this constructor directly, instead use <see cref="TiledGameDataPool::GetFreeItem"/> or <see cref="TiledGameDataPoolsGroup::GetFreeItem"/> or <see cref="TiledGameDataPoolsTable::GetFreeItem"/>
        /// See <see cref="GameData::LoadGameWorlds"/>. And remember to add it to some <see cref="GameEntity"/> or <see cref="GameEntityObject"/>.
        GameComponent(GameDataId::ID id = {}, GameDataId::ID owner = {});
        virtual ~GameComponent();

      protected:
        /// [tdbe] A reference for immediate/scripting convenience. 
        /// NOTE: must be marked as free, e.g. via <see cref="NotifyItemCleared"/>.
        GameDataId::ID owner = {};

        /// [tdbe] TODO: Legacy non-ECS: Also find anyone that caches our ID and clear that also (e.g. our owners).
        /// ECS NOTE: if this entity has dependencies outside of the immediate memory chunks, and you wanted to be multithread-safe and efficient clearing millions of items, 
        /// you wouldn't hop around memory with this function, you'd instead construct some global command buffers marking all the entities 
        /// and all the components the game wants to clear on this frame, and then run a sync point with a job on the buffers coherently contiguously.
        virtual void ClearItemDependencies();
    };
} // namespace Game