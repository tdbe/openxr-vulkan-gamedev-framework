#pragma once
#include <typeindex>
#include <vector>

#include "../GameDataId.h"
#include "../GameData.h"

namespace Game
{
    /// [tdbe] Note on chunking memory layout, cache: The entity should not contain expandable data; std::vector<GameDataId::ID> components is allocated to a constant size. 
    /// [tdbe] newb-friendly-note: you'll get linker errors if you declare but don't define template
    /// functimons in the header file. (the compiler won't read the definition and won't know if/how to handle the
    /// various types, (and of course won't explain this to you in hoo-man terms or any terms))
    struct GameEntity : GameDataId
    {
      public:
        /*
        /// [tdbe] faster than dynamic casts but won't return objects that inherit from T.
        template <typename T> std::vector<GameDataId::ID> GetComponentIDsByType() const
        {
            // static_assert(std::is_base_of<GameComponent, T>::value, 
            // must inherit from GameComponent");
            auto target = std::type_index(typeid(T));
            std::vector<GameDataId::ID> foundVec = std::vector<GameDataId::ID>();
            for (size_t i = 0; i < components.size(); i++)
            {
                if (components[i].IsCleared())
                    continue;

                if (components[i].typeIndex == target)
                {
                    foundVec.emplace_back(components[i]);
                }
            }
            return foundVec;
        };
        */
        
        std::vector<GameDataId::ID> GetComponentIDsByTypeUID(uint64_t typeUID) const
        {
            std::vector<GameDataId::ID> foundVec = std::vector<GameDataId::ID>();
            for (size_t i = 0; i < components.size(); i++)
            {
                if (components[i].IsCleared())
                    continue;

                if (components[i].typeUID == typeUID)
                {
                    foundVec.emplace_back(components[i]);
                }
            }
            return foundVec;
        };
        
        std::vector<GameDataId::ID> GetAllComponentIDs() const;
        size_t CountValidComponents() const;

        /// [tdbe] (first component but there might be more (of the same type))
        template <typename T> T* GetComponentByTypeIndex() const
        {
            uint64_t typeUID = GameData::Instance().TypeUIDs.FromTypeIndex(std::type_index(typeid(T)));
            std::vector<GameDataId::ID> ids = GetComponentIDsByTypeUID(typeUID);
            T* found = nullptr;
            for (size_t i = 0; i < ids.size(); i++)
            {
                found = static_cast<T*>(GameData::Instance().GetComponent(ids[i]));
                break;
            }
            return found;
        };

        template <typename T> std::vector<T*> GetComponentsByTypeIndex() const
        {
            uint64_t typeUID = GameData::Instance().TypeUIDs.FromTypeIndex(std::type_index(typeid(T)));
            std::vector<GameDataId::ID> ids = GetComponentIDsByTypeUID(typeUID);
            std::vector<T*> foundVec = std::vector<T*>();
            for (size_t i = 0; i < ids.size(); i++)
            {
                auto comp = static_cast<T*>(GameData::Instance().GetComponent(ids[i]));
                foundVec.emplace_back(comp);
            }
            return foundVec;
        };
        
        template <typename T> std::vector<GameDataId::ID> GetComponentIDsByTypeIndex() const
        {
            uint64_t typeUID = GameData::Instance().TypeUIDs.FromTypeIndex(std::type_index(typeid(T)));
            std::vector<GameDataId::ID> ids = GetComponentIDsByTypeUID(typeUID);
            return ids;
        };

        /// [tdbe] NOTE: make sure you <see cref="ClearComponentId"/> of same type before adding a component! (we don't support multiple components of same type on the same entity (use a special non-chunked component buffer component for that))
        /// [tdbe] NOTE: you create or clear a component via its corresponding <see cref="TiledGameDataPool"/> or <see cref="TiledGameDataPoolsGroup"/> or <see cref="TiledGameDataPoolsTable"/>,
        /// here we just mark that component X is (also) attributed to game entity E.
        /// [tdbe] NOTE: The component needs to be requested from the same chunk as this entity (unless it's a shared component);
        /// but the <see cref="TiledGameDataPoolsTable"/> should already take care of that.
        void AddComponentId(GameDataId::ID component);
        /// [tdbe] Note: this does not destroy or affect the actual components,
        /// here we just mark that component X was disassociated from game entity E.
        void ClearComponentId(GameDataId::ID component);
        /// [tdbe] Note: this does not destroy or affect the actual components,
        /// here we just mark that components {X,Y,Z} were disassociated from game entity E.
        void ClearComponentIDs();

        /// [tdbe] ECS Note: this can and will be called from within a thread. (the thread running on this item's chunk)
        /// so for every unsafe operation (modifying dependencies external to this compinent), queue a ECB command!
        virtual void NotifyItemCleared(bool unsafe, bool clearDataLoadedFromStorage = false) override;

        /// [tdbe] e.g. whether or not it will be part of the active game. Some components also have an isVisible.
        void SetEnabled(bool enabled);
        /// [tdbe] e.g. whether or not it will be part of the active game. Some components also have an isVisible.
        bool IsEnabled() const;
        
        /// [tdbe] whether the mask to match is included in this entity's archetype mask.
        /// [tdbe] usage: MatchesArchetype(GameData::TypeUIDs.someIdOrSomeCombinationOfIDs)
        bool MatchesArchetype(uint64_t toMatch) const;
        /// [tdbe] if you want to check in reverse, check for == exact match etc.
        uint64_t GetArchetype() const;
        
        /// [tdbe] You shouldn't call this constructor directly, instead use <see cref="TiledGameDataPool::GetFreeItem"/> or <see cref="TiledGameDataPoolsGroup::GetFreeItem"/> or <see cref="TiledGameDataPoolsTable::GetFreeItem"/>
        /// See <see cref="GameData::LoadGameWorlds"/>. And remember you can add components.
        GameEntity(GameDataId::ID id = {});
        virtual ~GameEntity() {};

      private:
        /// [tdbe] which component types are on this entity
        uint64_t archetypeMask = 0ULL;

        /// [tdbe] References for immediate/scripting convenience. An entity usually has just a few (e.g. 4-12) components (max 64).
        /// NOTE: each must be marked as free, e.g. via <see cref="NotifyItemCleared"/>.
        /// TODO: deprecate and replace with a hierarchy cache system
        std::vector<GameDataId::ID> components;
        
        /// [tdbe] e.g. whether or not it will be part of the active game. Some components also have an isVisible.
        bool isEnabled = true; 
        /// [tdbe] Also find anyone that caches our ID and clear it (e.g. our components have set us as their owner), and any lone component that would be left dangling.
        /// NOTE: if this entity has dependencies outside of the immediate memory chunks, and you wanted to be maximally efficient clearing millions of items, 
        /// you wouldn't hop around memory with this function, you'd instead construct some global command buffers marking all the entities 
        /// and all the components the game wants to clear on this frame, and then run a sync point with a job on the buffers coherently contiguously.
        void ClearItemDependencies();
        
        /// [tdbe] usage: AddToArchetype(GameData::TypeUIDs.someIdOrSomeCombinationOfIDs)
        void AddToArchetype(uint64_t componentMask);
        /// [tdbe] usage: RemoveFromArchetype(GameData::TypeUIDs.someIdOrSomeCombinationOfIDs)
        void RemoveFromArchetype(uint64_t componentMask);
    };
} // namespace Game