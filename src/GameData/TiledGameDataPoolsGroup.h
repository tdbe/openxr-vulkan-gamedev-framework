#pragma once
#include <new>// [tdbe] C++17 extended 64-byte aligned version of `new`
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
    /// NOT particularly useful for: Regular non-shared (single owner) components and attributes e.g.:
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
            // [tdbe] order by the values, which are the strings, which all start with a number by convention.
            for (const auto& [typeVersion, str] : typeVersionsToNamesBimap.right) {
                finalString += str + separator;
            }
            return finalString;
        }
        
         /// [tdbe] Marks the pool items as empty without clearing memory, check <see cref="TiledGameDataPool::ClearItems"/>
        void ClearItems(const bool unsafe = false, const bool clearDataLoadedFromStorage = false)
        {
            #ifdef DEBUG_VERBOSE
            util::DebugLog("[TiledGameDataPoolsGroup][ClearItems]\t Clearing Group of TiledGameDataPool (" + util::ToString(pools.size()) +" pools of typeUID: "+ util::ToString(typeUID) + ") - all their items.");
            #endif
            for(uint16_t p = 0; p < pools.size(); p++)
            {
                #ifdef DEBUG_VERBOSE
                util::DebugLog("[TiledGameDataPoolsGroup][ClearItems]\t calling ClearItems on pool at index: "+util::ToString(p));
                #endif
                pools[p]->ClearItems(unsafe, clearDataLoadedFromStorage);
            }
        }
        
        TiledGameDataPoolsGroup(const boost::bimap<uint16_t, std::string>& orderedByKeyPoolBimap, const uint16_t tileSize, 
                                const uint32_t maxPossiblePoolSize, const int16_t worldIndex = 0, uint64_t const typeUID = 0u)
        {
            util::DebugLog("\n[TiledGameDataPoolsGroup]\t----------------------------------------------------");
            util::DebugLog("[TiledGameDataPoolsGroup]\t Constructing a Group of TiledGameDataPool - an ordered vector of "+ util::ToString(orderedByKeyPoolBimap.size()) +" pools of "+ util::ToString(typeUID) +"  and all items.");
            
            this->typeUID = typeUID;
            typeVersionsToNamesBimap = orderedByKeyPoolBimap;
            this->worldIndex = worldIndex;
            
            pools.resize(typeVersionsToNamesBimap.size());

            const size_t lign64 = std::hardware_destructive_interference_size;// [tdbe] it's 64 bytes on x86-64 (MSVC default `new` is 16 bytes)
            const size_t poolSizeInBytes = sizeof(TiledGameDataPool<Type>);
            const size_t strideMod = poolSizeInBytes % lign64;
            poolStridedSizeInBytes = poolSizeInBytes + (strideMod > 0 ? lign64 - strideMod : 0);// [tdbe] I round up to the nearest multiple of lign64
            // [tdbe] I allocate (but not construct) all the pool containers in the group in one block to avoid cache-incoherent allocator fragmentation and extra allocation headers, 
            // plus make the start of the allocation be a e.g. 64 byte divisible address (64-byte-align it) (L1 cache lines usually are 64 bytes long, SIMD prefetch, spatial locality etc)
            // Note: We're calling the global ::operator new[] so the compiler doesn't prioritize and freak out over what destructor variants we may or may not have for our types and constructor.
            // NOTE: I am (currently) NOT aligning the big heap allocation that each pool creates inside itself for its items[] -- might do it in the future but it's not super important for Groups as they're currently intended.
            //       What's more important is I'm guaranteeing that the atomics inside these adjacent pool objects are not going to be on the same cache line so 2 different threads won't be 
            //       invalidating each other's caches. 
            poolsBlock = ::operator new[](pools.size() * poolStridedSizeInBytes, std::align_val_t{lign64});
            uint16_t i = 0;
            for (const auto& [typeVersion, str] : typeVersionsToNamesBimap.left) {
                // [tdbe] To be clear, we reserve the memory block above, and then in the loop here we tell the `::new` to run the constructor at the address of the block + offset.
                // [tdbe] Newb-friendly note: char* is the smallest pointer size, used as a generic ptr convention, we need something pointing to the beginning of the arena + offset.
                const size_t offset = (size_t)i * poolStridedSizeInBytes;
                pools[i] = ::new (static_cast<void*>(reinterpret_cast<char*>(poolsBlock) + offset)) TiledGameDataPool<Type>(tileSize, maxPossiblePoolSize, worldIndex, typeUID, typeVersion);
                typeVersionsToPoolsBimap.insert({typeVersion, pools[i]});
                i++;
            }
            
            util::DebugLog("[TiledGameDataPoolsGroup]\t Constructed Group of TiledGameDataPool ("+ util::ToString(typeVersionsToNamesBimap.size()) +" pools of "+ util::ToString(typeUID) +") and all their items.");
            #ifdef DEBUG_VERBOSE
            // [tdbe] verify if the pool objects are next to each other and start at 64-byte aligned addresses
            size_t alignedPoolObjs = 0;
            for (uint16_t p = 0; p < pools.size(); p++)
                if (reinterpret_cast<size_t>(pools[p]) % std::hardware_destructive_interference_size == 0) 
                    alignedPoolObjs++;
            util::DebugLog("[TiledGameDataPoolsGroup][Layout]  Group's pool container objects allocated: " + util::ToString(pools.size() * poolStridedSizeInBytes) + " bytes" +
                            ";\n\t\t\t  sizeof(TiledGameDataPool<Type>: " + util::ToString(sizeof(TiledGameDataPool<Type>)) + " vs poolStridedSizeInBytes: " + util::ToString(poolStridedSizeInBytes) + 
                            ";\n\t\t\t  aligned pool objects: " + util::ToString(alignedPoolObjs) + " vs total pool objects: " + util::ToString(pools.size()));
            #endif
            util::DebugLog("\n[TiledGameDataPoolsGroup]\t----------------------------------------------------\n");
        };

        ~TiledGameDataPoolsGroup()
        {
            #ifdef DEBUG_VERBOSE
            util::DebugLog("[~TiledGameDataPoolsGroup]\t Destructing Group of TiledGameDataPool (" + util::ToString(pools.size()) +" pools of typeUID: "+ util::ToString(typeUID) + ") and all their items.");
            #endif
            for(uint16_t p = 0; p < pools.size(); p++)
            {
                #ifdef DEBUG_VERBOSE
                util::DebugLog("\n[~TiledGameDataPoolsGroup]\t calling destructor on pool at index: "+util::ToString(p));
                #endif
                // [tdbe] each pool in a Group is independent and responsible with clearing its allocated memory / items
                pools[p]->~TiledGameDataPool<Type>();
            }
            // [tdbe] calling delete via the operator directly doesn't call the destructor, so I called the destructors above
            if (poolsBlock != nullptr)
                ::operator delete[](poolsBlock, std::align_val_t{std::hardware_destructive_interference_size});
            pools.clear();
            #ifdef DEBUG_VERBOSE
            util::DebugLog("[~TiledGameDataPoolsGroup]\t Destructing Group of TiledGameDataPool (" + util::ToString(typeVersionsToNamesBimap.size()) +" pools of typeUID: "+ util::ToString(typeUID) + ") and all their items.\n");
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
        /// [tdbe] a single large piece of preallocated memory for all pool objects of this pool group.
        void* poolsBlock = nullptr;
        /// [tdbe] sizeof(TiledGameDataPool<Type> and also rounded up to a multiple of the cache line size, so every tile start is e.g. 64-byte aligned.
        size_t poolStridedSizeInBytes = 0u;
    };
}