#pragma once
#include <string>

#include "GameEntity.h"
#include "../GameData.h"
#include <functional>
#include <unordered_map>

namespace Game
{
    struct GameEntityObject : public GameEntity
    {
      public:
#pragma region Events
        using EventType = std::function<void(GameEntityObject*)>;
        static std::unordered_map<std::string, EventType> OnGameEntityObjectAddedHandlers;
        static std::unordered_map<std::string, EventType> OnGameEntityObjectRemovedHandlers;
        static void SubscribeGameEntityObjectEvents(std::string uniqueFunctionIdentifier_Added, EventType handler_Added,
                                                    std::string uniqueFunctionIdentifier_Removed, EventType handler_Removed)
        {
            OnGameEntityObjectAddedHandlers.insert_or_assign(uniqueFunctionIdentifier_Added, handler_Added);
            OnGameEntityObjectRemovedHandlers.insert_or_assign(uniqueFunctionIdentifier_Removed, handler_Removed);
        }
        static void UnsubscribeGameEntityObjectEvents(std::string uniqueFunctionIdentifier_Added,
                                                      std::string uniqueFunctionIdentifier_Removed)
        {
            if (!OnGameEntityObjectAddedHandlers.empty())
                OnGameEntityObjectAddedHandlers.erase(uniqueFunctionIdentifier_Added);
            if (!OnGameEntityObjectRemovedHandlers.empty())
                OnGameEntityObjectRemovedHandlers.erase(uniqueFunctionIdentifier_Removed);
        }
#pragma endregion Events
        /// [tdbe] this is just a wrapper for scriptable <see cref="GameData"/> it shouldn't be here but people are used to it here.
        void SetName(std::string name, uint16_t worldId);
        /// [tdbe] this is just a wrapper for scriptable <see cref="GameData"/> it shouldn't be here but people are used to it here.
        std::string GetName() const;

        /// [tdbe] ECS Note: this can and will be called from within a thread. (the thread running on this item's chunk)
        /// so for every unsafe operation (modifying dependencies external to this compinent), queue a ECB command!
        virtual void NotifyItemCleared(bool unsafe, bool clearDataLoadedFromStorage = false) override;
        //virtual void NotifyItemVersionChanged() override;

        /// [tdbe] You shouldn't call this constructor directly, instead use <see cref="TiledGameDataPool::GetFreeItem"/> or <see cref="TiledGameDataPoolsGroup::GetFreeItem"/> or <see cref="TiledGameDataPoolsTable::GetFreeItem"/>
        /// See <see cref="GameData::LoadGameWorlds"/>. And remember you can add components.
        GameEntityObject(GameDataId::ID id = {},
                         void (*runExtensions)(GameEntityObject* owner) = nullptr);
        ~GameEntityObject();

      private:

#pragma region Events
        /// [tdbe] Raised when its version was updated.
        /// [tdbe] (There's a nice multi-subscribe Visual C++ event system, with __hook, __unhook, __event, __raise, keywords etc., however it would only be compilable from visual studio. So instead that, we emulate it in peasant land :))
        void RaiseGameEntityObjectAdded();
        /// [tdbe] Raised when this object was Cleared.
        /// [tdbe] (There's a nice multi-subscribe Visual C++ event system, with __hook, __unhook, __event, __raise, keywords etc., however it would only be compilable from visual studio. So instead that, we emulate it in peasant land :))
        void RaiseGameEntityObjectRemoved();
#pragma endregion Events
    };
} // namespace Game