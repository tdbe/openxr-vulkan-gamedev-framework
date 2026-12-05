#pragma once
#include <typeindex>
#include <stdint.h>
#include <string>
#include <functional>

#include "../Utils/Util.h"

namespace Game
{
    /// [tdbe] The base of all components and entities of the engine. All info you need for any type of sampling from any situation.
    /// Has hash implementation, comparison implementations, ToString implementation.
    /// Usage:
    /// <see cref="TiledGameDataPool::GetFirstFree"/> 
    /// or <see cref="TiledGameDataPoolsTable::GetFirstFree"/>
    /// or <see cref="TiledGameDataPoolsGroup::pools[i]::GetFirstFree"/> 
	struct GameDataId
	{
        static const uint32_t FREE = 0;
        
        /// [tdbe] Essentially used as a weak reference in the data pools in <see cref="GameData"/>.
        /// worldIndex:typeUID:chunkIndex:indexInChunk:version and typeIndex
        /// The ID is a little big/verbose but the aim is to not obfuscate or compromise real-world game-making convenience.
        struct ID 
        {
            /*
                [tdbe] 00: Why the numbers "01:"? After deciding the int sizes here and while benchmarking I realized 
                the allocator forces noticeable alignment paddings around ints that have contrasting sizes. 
                And even though we want a comfortable abundance of info in these IDs, 
                they should also be as compact as possible for cache line reasons.
                The order to read these to understand them is 01, 02, 03, 04, 05, 06.
                But the compact allocation order is big to small - saves 8 bytes.
            */
            
            /// [tdbe] 05: the above entries make up an ID relative to the pool<this item type>. 
            /// This a custom uid of the type of element, used for archetype masks, and sometimes scriptable lookups.
            uint64_t typeUID = 0;
            
            /// [tdbe] 01: Version 0 means deleted/free/clear/unused.
            /// u2^32, 0 to 4,294,967,295 -> the total max number of times you can change items in the owning
            /// vector/array while still maintaining unique IDs (no-clash guarantee).
            uint32_t version = 0;
            
            /// [tdbe] 02: indexInChunk in the owning vector/array. 2^32, +-2,147,483,647 -> the max number of items in an owning
            /// vector/array is 2,147,483,647.
            int32_t indexInChunk = 0;
            
            /// [tdbe] 03: We don't have archetype enforcement chunking but we have Tiled multi component pools. Chunky Tiles.
            int32_t chunkIndex = 0;

            /// [tdbe] 04: using this to disabmiguate between pools of the same <see cref="typeUID"/>. 
            /// Useful if you switch pools like you do entities/component versions, or if you have e.g. a render queue where each entry is a pool of <see cref="CMaterial"/>. 
            uint16_t typeVersion = 0;
            
            /// [tdbe] 06: the index of the game world containing the pool that holds this item.
            int16_t worldIndex = 0;

            /// [tdbe] counts as if deleted
            bool IsCleared() const
            {
                return version == GameDataId::FREE;
            }

            /// [tdbe] counts as if deleted
            /// todo: accessing this should be restricted to <see cref"TiledGameDataPool"/> and <see cref"TiledGameDataPoolsGroup"/> and <see cref"TiledGameDataPoolsTable"/>
            void Clear()
            {
                version = GameDataId::FREE;
            }

            std::string PrintGlobalUidToString() const
            {
                return "world_"+util::ToString(worldIndex) + ":type_" + util::BitMaskToString_64u(typeUID) + ":typeVersion_" + util::ToString(typeVersion) + ":chunk_" + util::ToString(chunkIndex) + ":index_" + util::ToString(indexInChunk) + ":version_" + util::ToString(version)+"";
            }

            bool Equals(GameDataId::ID other) const
            {
                return indexInChunk == other.indexInChunk && version == other.version && chunkIndex == other.chunkIndex &&
                       typeVersion == other.typeVersion && typeUID == other.typeUID && worldIndex == other.worldIndex;
            }

            bool operator==(const GameDataId::ID& other) const
            {
                return Equals(other);
            }

            bool operator!=(const GameDataId::ID& other) const
            {
                return !operator==(other);
            }

            bool operator<(const GameDataId::ID& other) const
            {
                if(worldIndex != other.worldIndex) return worldIndex < other.worldIndex;
                if(typeUID != other.typeUID) return typeUID < other.typeUID;
                if(typeVersion != other.typeVersion) return typeVersion < other.typeVersion;
                if(chunkIndex != other.chunkIndex) return chunkIndex < other.chunkIndex;
                if(indexInChunk != other.indexInChunk) return indexInChunk < other.indexInChunk;
                return version < other.version;
            }
            
            bool operator>(const GameDataId::ID& other) const
            {
                if(worldIndex != other.worldIndex) return worldIndex > other.worldIndex;
                if(typeUID != other.typeUID) return typeUID > other.typeUID;
                if(typeVersion != other.typeVersion) return typeVersion > other.typeVersion;
                if(chunkIndex != other.chunkIndex) return chunkIndex > other.chunkIndex;
                if(indexInChunk != other.indexInChunk) return indexInChunk > other.indexInChunk;
                return version > other.version;
            }
        } id;

        /// [tdbe] ECS Note: this can and will be called from within a thread. (the thread running on this item's chunk)
        /// so for every unsafe operation (modifying dependencies external to this compinent), queue a ECB command!
        /// NOTE: on memory usage: every derived function has its own vtable pointer, so this function ends up taking 8 bytes. TODO: maybe deprecate it after ECB?
        virtual void NotifyItemCleared(bool unsafe, bool clearDataLoadedFromStorage = false)
        {
            #ifdef DEBUG_VERBOSE
            if(!unsafe)
                util::DebugLog("[Game][GameDataId]\t Id Cleared: " + this->id.PrintGlobalUidToString());
            #endif
            id.Clear();
        };

        GameDataId(GameDataId::ID id = { 0, 0, 0, 0, 0 })
        {
            this->id.indexInChunk = id.indexInChunk;
            this->id.version = id.version;
            this->id.chunkIndex = id.chunkIndex;
            this->id.typeVersion = id.typeVersion;
            this->id.typeUID = id.typeUID;
            this->id.worldIndex = id.worldIndex;
		};
        ~GameDataId() {};
	};

    /// [tdbe] Don't bother with something like this here. There's no gamedev benefit to the extra management overhead. (<see cref="TiledGameDataPool.h"/> / <see cref="TiledGameDataPoolsGroup.h"/> / <see cref="TiledGameDataPoolsTable.h"/> description for options)
    /*
    struct LinkedGameDataId
    {
        GameDataId prevItem;// [tdbe] previous empty or used
        GameDataId id;// [tdbe] current empty or used
        GameDataId nextItem;// [tdbe] next empty or used
    };*/
} // namespace Game

namespace std
{
    template<>
    struct hash<Game::GameDataId::ID>
    {
        size_t operator()(const Game::GameDataId::ID& id) const noexcept
        {
            size_t h1 = hash<int32_t>{}(id.indexInChunk);
            size_t h2 = hash<uint32_t>{}(id.version);
            size_t h3 = hash<int32_t>{}(id.chunkIndex);
            size_t h4 = hash<int16_t>{}(id.typeVersion);
            size_t h5 = hash<uint64_t>{}(id.typeUID);
            size_t h6 = hash<int16_t>{}(id.worldIndex);
            return h1 ^ (h2 << 1) ^ (h3 << 2) ^ (h4 << 3) ^ (h5 << 4) ^ (h6 << 5);
        }
    };
}