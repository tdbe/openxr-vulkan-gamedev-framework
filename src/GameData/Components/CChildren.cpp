#include "../../Utils/Util.h"
#include "CChildren.h"
#include "CParent.h"
#include "../Entities/GameEntityObject.h"

using namespace Game;

CChildren::CChildren(GameDataId::ID id, GameDataId::ID owner) : GameComponent(id, owner)
{
}

void CChildren::AddOwnerToParentOfChild(const GameDataId::ID childId)
{
    const GameEntity* owner = GetOwner();
    auto parentComponentOfChildEntity = 
        GameData::Instance().GetEntity(childId)->GetComponentByTypeIndex<CParent>();
    // [tdbe] don't ripple: don't loop back to here.
    parentComponentOfChildEntity->SetParent(owner->id, false);
}

void CChildren::RemoveOwnerFromParentOfChild(const GameDataId::ID childId)
{
    auto parentComponentOfChildEntity = 
        GameData::Instance().GetEntity(childId)->GetComponentByTypeIndex<CParent>();
    // [tdbe] don't ripple: don't loop back to here, we're cleaning ourselves up.
    parentComponentOfChildEntity->ClearParent(false);
}

void CChildren::RemoveOwnerFromParentOfChildren()
{
    if(!children)
        return;
    const GameEntity* owner = GetOwner();
    for(auto childId : *children)
    {
        // [tdbe] no, we are not clearing children while iterating.
        RemoveOwnerFromParentOfChild(childId);
    }
}

CChildren::~CChildren()
{
}