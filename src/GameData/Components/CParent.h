#pragma once
#include "GameComponent.h"
#include "../GameDataId.h"

namespace Game
{
	/// [tdbe] CParent component for entity hierarchy. 
	/// Related to <see cref="CTransform"/>, <see cref="SystemTRSParentingPropagation"/>", and maybe <see cref="CChildren"/>.
	/// [RequireOwnerRestriction(1)]
	struct CParent : public GameComponent
	{				
		GameEntity* GetParent() const
		{
			if(parentId.IsCleared())
				return nullptr;
			return GameData::Instance().GetEntity(parentId);
		};

		/// [tdbe] TODO: deprecate and replace with a hierarchy cache system: ecs performance & racing warning: <param name="ripple"> also calls <see cref="AddOwnerToChildrenOfParent"/></param>
		/// [tdbe] ecs racing warning: it's in the same chunk column and normally handled by the ECB, but this updates data in its owner's Transform component.
		void SetParent(GameDataId::ID newParentId, bool ripple = true);
		
		/// [tdbe] TODO: deprecate and replace with a hierarchy cache system: loop & ecs performance & racing warning: <param name="ripple"> also calls <see cref="RemoveOwnerFromChildrenOfParent"/></param>
		/// [tdbe] ecs racing warning: it's in the same chunk column and normally handled by the ECB, but this updates data in its owner's Transform component.
		void ClearParent(bool ripple = true);

		/// [tdbe] ECS Note: this can and will be called from within a thread. (the thread running on this item's chunk)
		/// so for every unsafe operation (modifying dependencies external to this compinent), queue a ECB command!
		virtual void NotifyItemCleared(bool unsafe, bool clearDataLoadedFromStorage = false) override
		{
			#ifdef DEBUG_VERBOSE
			if(!unsafe)
				util::DebugLog("[Component][CParent]\t clearing this item: " + this->id.PrintGlobalUidToString());
			#endif
			if(!unsafe)
				ClearParent(!unsafe);
			GameComponent::NotifyItemCleared(unsafe, clearDataLoadedFromStorage);
		};

		/// [tdbe] You shouldn't call this constructor directly, instead use <see cref="TiledGameDataPool::GetFreeItem"/> or <see cref="TiledGameDataPoolsGroup::GetFreeItem"/> or <see cref="TiledGameDataPoolsTable::GetFreeItem"/>
		CParent(GameDataId::ID id = {}, GameDataId::ID owner = {});
		~CParent();

	  private:
		/// [tdbe] TODO: deprecate and replace with a hierarchy cache system: ecs performance & racing warning: This is an immediate way to jump to 
		/// the parent entity's CChildren component and remove itself from that list.
		void RemoveOwnerFromChildrenOfParent();
		
		/// [tdbe] TODO: deprecate and replace with a hierarchy cache system: ecs performance & racing warning: This is an immediate way to jump to 
		/// the parent entity's CChildren component and add itself to that list.
		void AddOwnerToChildrenOfParent();
		
		GameDataId::ID parentId;
	};
} // namespace Game
