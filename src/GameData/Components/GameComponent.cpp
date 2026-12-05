
#include "../../Utils/Util.h"
#include "GameComponent.h"
#include "../Entities/GameEntity.h"
using namespace Game;

/// [tdbe] You shouldn't call this constructor directly, instead Add (emplace (or reuse)) with the <see
/// cref="TiledGameDataPool"/>. And depending on type of Component, you probably should do it via the creation of a new <see
/// cref="GameEntityObject"/>.
GameComponent::GameComponent(GameDataId::ID id, GameDataId::ID owner) : GameDataId(id), owner(owner)
{
}

size_t GameComponent::CountValidOwners() const
{
    return owner.IsCleared() ? 0u : 1u;
}

void GameComponent::AddOwnerId(GameDataId::ID owner)
{
    if (owner.IsCleared())
        std::throw_with_nested(std::exception(
            ("[GameComponent][AddOwnerId]\t You're trying to add an owner which is invalid (cleared): " +
             owner.PrintGlobalUidToString() + " to Game Component: " + id.PrintGlobalUidToString() + ".")
                .c_str()));

    if (!this->owner.Equals(owner) && !this->owner.IsCleared())
    {
        util::DebugError("[GameComponent][AddOwnerId]\t Component " + id.PrintGlobalUidToString() + " already has owner " +
                         this->owner.PrintGlobalUidToString() + "\". You shouldn't replace it with " + owner.PrintGlobalUidToString() +
                         ", remove the previous owner first. (This component is not a shared component).");
    }
    this->owner = owner;
};

void GameComponent::ClearOwnerId(GameDataId::ID owner)
{
    if (this->owner.Equals(owner))
        this->owner.Clear();
    else
        util::DebugError("[GameComponent][AddOwnerId]\t Component " + id.PrintGlobalUidToString() + " does not have owner " +
                         owner.PrintGlobalUidToString() + "\". Because this is a single-owner non-shared component, you probably made a mistake deleting from/the wrong component.");
};

void GameComponent::ClearOwnerIds()
{
    owner.Clear();
};

/// [tdbe] ECS Note: this can and will be called from within a thread. (the thread running on this item's chunk)
/// so for every unsafe operation (modifying dependencies external to this compinent), queue a ECB command!
void GameComponent::NotifyItemCleared(bool unsafe, bool clearDataLoadedFromStorage)
{
    if (!unsafe)
        ClearItemDependencies();
    ClearOwnerIds();
    GameDataId::NotifyItemCleared(unsafe, clearDataLoadedFromStorage);
}

void GameComponent::ClearItemDependencies()
{
    #ifdef DEBUG_VERBOSE
    util::DebugLog("[GameComponent][ClearItem]\t " + id.PrintGlobalUidToString());
    #endif

    if (id.IsCleared())
    {
        util::DebugError("[GameComponent][ClearItem]\t There's a mistake: you're trying to clear id \"" +
                         id.PrintGlobalUidToString() + "\", which is already empty!");
    }

    // [tdbe] we need to clear (some of) the owner(s) of this <see cref="GameComponent"/>, and their references to us
    for (GameDataId::ID ownerId : GetOwnerIDs())
    {
        if (ownerId.IsCleared())
            continue;

        GameEntity* owningEntity = GameData::Instance().GetEntity(ownerId);
        if (owningEntity == nullptr)
            continue;
        auto componentIDs = owningEntity->GetAllComponentIDs();

        // [tdbe] clear the convenience reference to this <see cref="GameComponent"/>, that the current entity used to have.
        for (auto componentId : componentIDs)
        {
            if (componentId == id)
            {
                owningEntity->ClearComponentId(ownerId);
                break;
            }
        }
    }
}

GameComponent::~GameComponent() 
{
}
