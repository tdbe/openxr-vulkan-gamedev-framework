#pragma once
#include "GameComponent.h"
#include "../GameDataId.h"
#include <unordered_set>
#include <memory>

namespace Game
{
	/// [tdbe] TODO: deprecate and replace with a hierarchy cache system: CChildren component for entity hierarchy. 
    /// Instead of this, query entities (e.g. run jobs on chunks checking entities' archetypes for whether they have parent and get parent's id), 
    /// otherwse you'd just iterate through 100% cache-miss children of children.
    /// Related to <see cref="Parent"/>.
    /// [tdbe] Note: this is mainly for crawling animated character hierarchies, conveniently knowing relationships, legacy OOP. 
    /// 
	/// [RequireOwnerRestriction(1)]
	struct CChildren : public GameComponent
	{
        /// [tdbe] Note: this is for knowing relationships. If you want performance,
        /// you need to run a job over the entity pool with a command buffer, 
        /// don't just iterate over 100% cache-miss children.
        const std::unordered_set<GameDataId::ID>& GetChildren() const
		{
			return *children;
		};

        bool HasChildren() const
		{
            if(children->size() == 0)
                return false;
            for(auto& childId: *children)
            {
                if(!childId.IsCleared())
                {
                    return true;    
                }
            }
            return false;
		};

        bool HasChild(const GameDataId::ID childId) const
		{
			return children->contains(childId);
		};

        /// [tdbe] TODO: deprecate and replace with a hierarchy cache system: ecs performance & racing warning: <param name="ripple"> also calls <see cref="AddOwnerToParentOfChild"/></param>
		void AddChild(const GameDataId::ID newChildId, bool ripple = true)
		{
			if (children->contains(newChildId))
				return;
            children->emplace(newChildId);
            if(ripple)
                AddOwnerToParentOfChild(newChildId);
		};
        
        /// [tdbe] TODO: deprecate and replace with a hierarchy cache system: ecs performance & racing warning: <param name="ripple"> also calls <see cref="RemoveOwnerFromParentOfChild"/></param>
        void ClearChild(const GameDataId::ID childId, bool ripple = true)
		{
            if(!HasChild(childId))
                return;
            #ifdef DEBUG_VERBOSE
                util::DebugLog("[CChildren]\t clearing this child: " + childId.PrintGlobalUidToString() + " because the paren't");
            #endif
            if(ripple)
                RemoveOwnerFromParentOfChild(childId);
			children->erase(childId);
		};

        /// [tdbe] TODO: deprecate and replace with a hierarchy cache system: ecs performance & racing warning: <param name="ripple"> also calls <see cref="RemoveOwnerFromParentOfChildren"/></param>
		void ClearChildren(bool ripple = true)
		{
            if(ripple)
                RemoveOwnerFromParentOfChildren();
            children->clear();
		};
        
        /// [tdbe] TODO: deprecate and replace with a hierarchy cache system: ECS Note: this can and will be called from within a thread. (the thread running on this item's chunk)
        /// so for every unsafe operation (modifying dependencies external to this compinent), queue a ECB command!
        virtual void NotifyItemCleared(bool unsafe, bool clearDataLoadedFromStorage = false) override
        {
            #ifdef DEBUG_VERBOSE
            if(!unsafe)
                util::DebugLog("[Component][Parent]\t clearing this item: " + this->id.PrintGlobalUidToString());
            #endif
            ClearChildren(!unsafe);
            GameComponent::NotifyItemCleared(unsafe, clearDataLoadedFromStorage);
        };
        
        /// [tdbe] You shouldn't call this constructor directly, instead use <see cref="TiledGameDataPool::GetFreeItem"/> or <see cref="TiledGameDataPoolsGroup::GetFreeItem"/> or <see cref="TiledGameDataPoolsTable::GetFreeItem"/>
        CChildren(GameDataId::ID id = {}, GameDataId::ID owner = {});
        ~CChildren();
            
      private:
        /// [tdbe] TODO: deprecate and replace with a hierarchy cache system: ecs performance & racing warning: This is an immediate way to jump to 
		/// the child entity's Parent component and set itself to as the parent.
        void AddOwnerToParentOfChild(const GameDataId::ID childId);
        
        /// [tdbe] TODO: deprecate and replace with a hierarchy cache system: ecs performance & racing warning: This is an immediate way to jump to 
		/// the child entity's Parent component and remove itself.
        void RemoveOwnerFromParentOfChild(const GameDataId::ID childId);
        
        /// [tdbe] TODO: deprecate and replace with a hierarchy cache system: ecs performance & racing warning: This is an immediate way to jump to 
		/// the children entity's' Parent components and remove itself.
        void RemoveOwnerFromParentOfChildren();

        /// [tdbe] Note: this is for knowing relationships. If you want performance,
        /// you need to run a job over the entity pool with a command buffer, 
        /// don't just iterate over 100% cache-miss children.
        std::unique_ptr<std::unordered_set<GameDataId::ID>> children = std::make_unique<std::unordered_set<GameDataId::ID>>();
    };
    
}