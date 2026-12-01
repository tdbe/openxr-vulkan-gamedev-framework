#pragma once
#include <vector>
#include <boost/bimap.hpp>

#include "../Utils/Util.h"
#include "GameDataId.h"
#include "TiledGameDataPool.h"

namespace Game
{
    struct GameEntity;
    struct GameComponent;
    struct GameAttribute;

    /// <summary>
    /// [tdbe] This is a vector of <see cref="TiledGameDataPool"/> and bimaps where you can access each pool by typeVersion and name.
    /// Purpose is to have an ordered group of similar pools, e.g. sort pools of materials for a render queue.
    ///
    /// FOR: Something you'd like grouped by e.g. a render queue or a non-formal type, like Shared Components (e.g. materials) or Sparse Components (e.g Lights).
    /// NOT particularly useful for: Regular unique components and attributes e.g.:
    ///     transform, parent, children, bounds, physicsbody, physicscolider, etc.
    ///
    /// <typeparam name="Type"> "where Type : derived from GameDataId" </typeparam>
    template <typename Type> struct TiledGameDataPoolsGroup
    {
        /* This is the readme from the <see cref="TiledGameDataPool"/>:
        < [tdbe] <see cref="GameDataPool"/> Structure for entities/components/objects >

            The Game Object/Entity Memory Management:
            The question is whether to Compact (by Swapping with the end item and Popping (deleting the last item)
        "Swap&Pop" to have tighter interation spans and better fit in cache) or Not to Compact (just mark as free,
        and avoid many derefs and alloc/free of the swaps). (excellent gems overviews here: https://gameprogrammingpatterns.com/object-pool.html
        and here https://gamedev.stackexchange.com/questions/33888/what-is-the-most-efficient-container-to-store-dynamic-game-objects-in)
            My pick: no compacting, let it fragment, everything stays where it was put, for its entire lifetime.
        (and track & reuse slots marked as empty)

            Structures, buffers, and access:
            - Game Entities hold the ID(s) (fixed size) of the components they own.
            - Each Game Component Object holds the ID(s) to the owner(s) (fixed size).
            If something changes, these ids are updated or expired.
            - The pool is Tiled (chunked, but with fixed size (number of elements) so it's "tiled" not "chunked")
                - the purpose is you can send a chunk (tile) to a thread and it fits comfortably in cpu cache.

            - Use one <see cref="TiledGameDataPool"/> pool per type, and a assortment of (also other kinds of) pools is placed in a <see cref="GameWorld"/>.
            
            Ideal strategy for many objects: each frame you go through everything ideally once, load into cache the chunks that you want to work on, 
            and run your jobs (preferably via having pushed to a command buffer).
        </ [tdbe] GameDataPool Structure for entities/components/objects >
        */
        
        std::vector<TiledGameDataPool<Type>*> pools;
        boost::bimap<uint16_t, std::string> typeVersionsToNamesBimap;
        boost::bimap<uint16_t, TiledGameDataPool<Type>*> typeVersionsToPoolsBimap;
        
        int16_t GetWorldIndex() const {
            return worldIndex;
        };
        
        std::string ToStringAllPoolNamesInOrder(){
            std::string finalString = "";
            std::string separator = ", ";
            for (const auto& [typeVersion, str] : typeVersionsToNamesBimap.right) {
                finalString += str + separator;
            }
            return finalString;
        }
        
         /// [tdbe] Marks the pool items as empty without clearing memory, check <see cref="TiledGameDataPool::ClearItems"/>
        void ClearItems(const bool alsoDestroy = false, const bool unsafe = false, const bool clearDataLoadedFromStorage = false)
        {
            for(uint16_t p = 0; p < pools.size(); p++)
            {
                pools[p]->ClearItems(alsoDestroy, unsafe, clearDataLoadedFromStorage);
            }
        }
        
        TiledGameDataPoolsGroup(const boost::bimap<uint16_t, std::string>& orderedByKeyPoolBimap, const uint16_t tileSize, 
                                const uint32_t maxPossiblePoolSize, const int16_t worldIndex = 0, uint64_t const typeUID = 0u)
        {
            util::DebugLog("\n[TiledGameDataPoolsGroup]\t----------------------------------------------------");
            util::DebugLog("[TiledGameDataPoolsGroup]\t Constructing a Group of TiledGameDataPool - an ordered vector of "+ util::ToString(orderedByKeyPoolBimap.size()) +" pools of "+ util::ToString(typeUID) +"  and all its pools and heap items.");
            
            this->typeUID = typeUID;
            typeVersionsToNamesBimap = orderedByKeyPoolBimap;
            this->worldIndex = worldIndex;
            
            pools.resize(typeVersionsToNamesBimap.size());
            uint16_t i = 0;
            for (const auto& [typeVersion, str] : typeVersionsToNamesBimap.left) {
                pools[i] = new TiledGameDataPool<Type>(tileSize, maxPossiblePoolSize, worldIndex, typeUID, typeVersion);
                typeVersionsToPoolsBimap.insert({typeVersion, pools[i]});
                i++;
            }
            
            util::DebugLog("[TiledGameDataPoolsGroup]\t Constructed Group of TiledGameDataPool "+ util::ToString(typeVersionsToNamesBimap.size()) +" pools of "+ util::ToString(typeUID) +" and all its pools and heap items.");
            util::DebugLog("\n[TiledGameDataPoolsGroup]\t----------------------------------------------------\n");
        };

        ~TiledGameDataPoolsGroup()
        {
            #ifdef DEBUG_VERBOSE
            util::DebugLog("[~TiledGameDataPoolsGroup]\t Destructing Group of TiledGameDataPool " + util::ToString(pools.size()) +" pools of "+ util::ToString(typeUID) + " and all its pools and heap items.");
            #endif
            for(uint16_t p = 0; p < pools.size(); p++)
            {
                delete pools[p];
            }
            #ifdef DEBUG_VERBOSE
            util::DebugLog("[~TiledGameDataPoolsGroup]\t Destructing Group of TiledGameDataPool " + util::ToString(typeVersionsToNamesBimap.size()) +" pools of "+ util::ToString(typeUID) + " and all its pools and heap items.\n");
            #endif
        };

        TiledGameDataPoolsGroup(TiledGameDataPoolsGroup const& copy)
        {
            util::DebugError("\n[TiledGameDataPoolsGroup] NotImplementedException. Don't copy this / pass by value.");
        };
        TiledGameDataPoolsGroup& operator=(TiledGameDataPoolsGroup const& copy) 
        {
            util::DebugError("\n[TiledGameDataPoolsGroup] NotImplementedException. Don't copy this / pass by value.");
            return *this;
        };

        TiledGameDataPoolsGroup(TiledGameDataPoolsGroup&& rcOther)
        {
            util::DebugError("\n[TiledGameDataPoolsGroup] NotImplementedException. Don't move this.");
        };
        
    private:
        uint64_t typeUID;
        int16_t worldIndex;
    };
}