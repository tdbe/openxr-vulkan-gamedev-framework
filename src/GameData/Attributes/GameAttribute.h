#pragma once
#include "../Components/GameComponent.h"
#include "../GameDataId.h"

namespace Game
{
	/// [tdbe] Attributes are technically just components and for the record there's nothing in our setup that prevents them from storing small data or references.
	/// [RequireOwnerRestriction(1)]
	struct GameAttribute : public GameComponent
	{
		GameEntity* GetOwner() const
		{
			std::vector<GameDataId::ID> ownerIDs = GetOwnerIDs();
			GameEntity* found = nullptr;
			if(!ownerIDs[0].IsCleared())
			{
				found = GameData::Instance().GetEntity(ownerIDs[0]);
			}
			return found;
		};

		/// [tdbe] ECS Note: this can and will be called from within a thread. (the thread running on this item's chunk)
		/// so for every unsafe operation (modifying dependencies external to this compinent), queue a ECB command!
		virtual void NotifyItemCleared(bool unsafe, bool clearDataLoadedFromStorage = false) override
		{
			#ifdef DEBUG_VERBOSE
			if(!unsafe)
				util::DebugLog("[Attribute]\t clearing this item: " + this->id.PrintGlobalUidToString());
			#endif
			GameComponent::NotifyItemCleared(unsafe, clearDataLoadedFromStorage);
		};

		/// [tdbe] You shouldn't call this constructor directly, instead use <see cref="TiledGameDataPool::GetFreeItem"/> or <see cref="TiledGameDataPoolsGroup::GetFreeItem"/> or <see cref="TiledGameDataPoolsTable::GetFreeItem"/>
		GameAttribute(GameDataId::ID id = {}, GameDataId::ID owner = {})
		{
		};
		~GameAttribute() {};

	  private:

	};
} // namespace Game
