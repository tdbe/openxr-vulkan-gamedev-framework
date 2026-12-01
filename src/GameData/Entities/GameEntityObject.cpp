
#include "../../Utils/Util.h"
#include "GameEntityObject.h"
#include "../GameData.h"

using namespace Game;

std::unordered_map<std::string, GameEntityObject::EventType> GameEntityObject::OnGameEntityObjectAddedHandlers;
std::unordered_map<std::string, GameEntityObject::EventType> GameEntityObject::OnGameEntityObjectRemovedHandlers;

GameEntityObject::GameEntityObject(GameDataId::ID id,
                                   void (*runExtensions)(GameEntityObject* owner))
: GameEntity(id)
{

    if (runExtensions != nullptr)
    {
        runExtensions(this);
    }

    //RaiseGameEntityObjectAdded();
}

/// [tdbe] ECS Note: this can and will be called from within a thread. (the thread running on this item's chunk)
/// so for every unsafe operation (modifying dependencies external to this compinent), queue a ECB command!
void GameEntityObject::NotifyItemCleared(bool unsafe, bool clearDataLoadedFromStorage)
{
    #ifdef DEBUG_VERBOSE
    if(!unsafe)
        util::DebugLog("[GameEntityObject]\t clearing this item: " + GetName() + "; id: " + id.PrintGlobalUidToString());
    #endif
    RaiseGameEntityObjectRemoved();
    GameEntity::NotifyItemCleared(unsafe, clearDataLoadedFromStorage);
}

/// [tdbe] ECS Note: this can and will be called from within a thread. (the thread running on this item's chunk)
//void Game::GameEntityObject::NotifyItemVersionChanged()
//{
//    RaiseGameEntityObjectAdded();
//}

void GameEntityObject::SetName(std::string name, uint16_t worldIndex)
{
    auto& namedIds = GameData::Instance().namedGameObjectIDs;
    auto it = namedIds[worldIndex].right.find(id);
    if(it == namedIds[worldIndex].right.end())
    {
        namedIds[worldIndex].insert({name, id});
        auto resByName = namedIds[worldIndex].left.at(name);
        auto res = namedIds[worldIndex].right.at(id);
    }
    else
    {
        auto it = namedIds[worldIndex].left.find(GetName());
        namedIds[worldIndex].left.replace_key(it, name);
    }
}

std::string GameEntityObject::GetName() const
{
    auto it = GameData::Instance().namedGameObjectIDs[id.worldIndex].right.find(id);
    if(it != GameData::Instance().namedGameObjectIDs[id.worldIndex].right.end())
    {
        return GameData::Instance().namedGameObjectIDs[id.worldIndex].right.at(id);
    }
    else
    {
        return "EMPTY_NAME_GAME_ENTITY_OBJECT";
    }
}


void GameEntityObject::RaiseGameEntityObjectAdded()
{
    for (auto& handler : OnGameEntityObjectAddedHandlers)
    {
        handler.second(this);
    }
}

void GameEntityObject::RaiseGameEntityObjectRemoved()
{
    for (auto& handler : OnGameEntityObjectRemovedHandlers)
    {
        handler.second(this);
    }
}

GameEntityObject::~GameEntityObject()
{
}