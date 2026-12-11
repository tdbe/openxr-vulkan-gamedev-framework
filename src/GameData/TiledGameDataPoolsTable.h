#pragma once
#include <new>// [tdbe] C++17 extended 64-byte aligned version of `new`
#include <vector>
#include <tuple>
#include <array>
#include <stack>
#include <atomic>
#include <mutex>
#include <memory>

#include "../Utils/Util.h"
#include "GameDataId.h"

namespace Game
{
    struct GameEntity;
    struct GameComponent;
    struct GameAttribute;
    struct UIDTypeCheckHelper
    {
        static bool IsTypeUIDEntity(uint64_t uid);
    };


    /// <summary>
    /// [tdbe] This "table" is a nuple (aka tuple) of contiguous heap pools used for holding all possible component "archetypes" (slot wise) for game world entities.
    /// The pool itself is thread-safe but a <see cref="EntityCommandBuffer"/> is recommended (especially for editing the elements themselves).
    /// E.g. std::tuple<
    ///         Type_1(chunks(items)), 
    ///         Type_2(chunks(items)),
    ///         Type_3(chunks(items))
    ///      >  But we allocate Type_1 chunk_1 next to Type_2 chunk_1 etc. then allocate Type_1 chunk_2 next to Type_2 chunk_2 etc.
    /// TiledGameDataPoolsTable is tiled but the archetype is not enforced per tile (see Notes below for strategy).
    /// It's the same as <see cref="TiledGameDataPool"/> but with more than 1 type templates (hence the nuple), with additional cross-pool functionality.
    ///
    /// NOTE: 1: the ECS meta here would be to generate different structures with different amount of component templates based on needed archetypes.
    /// But we don't do any accounting work or generation. We simply allocate a pool of Free elements across all possible component and attribute types and use or not use these slots for whichever combo / archetype we want throughout the pool's lifetime.
    /// NOTE: 2: Each entity maintains its own archetype mask and connects to its components and attributes which are in "the same tile/chunk" as the entity.
    /// NOTE: 3: The <see cref="TiledGameDataPoolsTable"/> itself doesn't enforce a specific archetype for entities inside it, or the archetype of entities inside any of its tiles/chunks (too much accounting work for not much gain).
    /// It is performant and cache coherent enough even when partially/randomly allocated with components (we're making games not benchmarks).
    /// There is a small max number of components possible (e.g. 64), and, when tiled/chunked, these data structures are small enough to all fit in cpu cache.
    /// Plus we have multiple <see cref="GameWorld"/>'s (each with a whole <see cref="TiledGameDataPoolsTable"/>) to group special things like e.g. bullets.
    ///
    /// [tdbe] Each pool is a ECS "chunked" (split into tiles of equal <see cref="tileSize"/> count), 
    /// contiguous (but fragmentable (mark items as reusable)) heap array (vector),
    /// of entity or component style objects,
    /// memory-allocated once, with the <see cref="maxPossiblePoolSize"/>, and never resized (elements reused).
    /// It has best™ average-case performance, cache-coherency, no deletions, no garbage, and great UX via detailed ID handles.
    /// 
    /// [tdbe] NOTE: the template Types must define all possible future Components (and Attributes) used in it (we don't do code generation / just in time / any time redistribution of pools based on you adding or removing components later). 
    /// "Entity doesn't have component x" means that component slot is a free version, or the whole component subvector is somehow null.
    /// </summary>
    ///
    /// NOT FOR: Shared Components (e.g. materials and meshes), or Sparse Components (e.g Lights).
    /// FOR: Regular non-shared (single owner) components and attributes e.g.:
    ///     transform, parent, children, bounds, physicsbody, physicscolider, etc.
    /// <typeparam name="TypeX"> "where TypeX : derived from GameDataId" </typeparam>
    ///
    ///Fetching:
    ///        - iterate entities array (sequentially or via a thread per chunk (the chunk the entity is in also holds the components for that entity)):
    ///            - a "component query": each entity has a component archetype mask.
    ///            - get the component id by type via the entity's components.
    ///        - iterate component array (in parallel) (via chunks) checking the owner(s).
    ///Processing:
    ///        - since threading (jobs) are highly encouraged, you should from your system jobs and queries, use the ECB (entity command buffer) 
    ///        to push to a set of sync points, which run in thread safe ways after the simulation stage.
    ///
    // [tdbe] newb-friendly-note: remember variadic arguments myFunc(Args... args)? It works for variadic types as well.
    template <typename... Types> struct TiledGameDataPoolsTable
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
        
        enum SpotInPool
        {
            FAIL = 0,// depends on context; couldn't get a spot; could be full.
            UNINITIALIZED,// could be we reserved the space but didn't emplace/construct. E.g. in case we allowed that to happen in the constructor.
            USED,
            FREE,
            FREE_TO_USED,
            USED_TO_FREE
        };
        
        template <typename SVT> struct TiledGameDataSubpool
        {
            struct NonCopyableVector : public std::vector<SVT*>
            {
                using std::vector<SVT*>::vector;
                NonCopyableVector(NonCopyableVector const& copy) = delete;
                NonCopyableVector& operator=(NonCopyableVector const& copy) = delete;
                NonCopyableVector& operator=(NonCopyableVector&& copy) = default;
                NonCopyableVector(NonCopyableVector&& rcOther) = default;
            };
            /// [tdbe] [tiles][items]
            std::vector<NonCopyableVector> items;

            std::string GetTopTypeStr() const { return topTypeStr; };
            uint32_t GetMaxPossiblePoolSize() const { return maxPossiblePoolSize; };
            /// [tdbe] index of which "game world" this pool and its items belong to
            int16_t GetWorldIndex() const { return worldIndex; };
            uint64_t GetTypeUID() const { return typeUID; };
            uint16_t GetTypeVersion() const { return typeVersion; };
            uint32_t GetNextFreshTile() const { return nextFreshTile; };
            uint32_t GetTileCount() const { return 0; };
            uint32_t GetMaxUsedIndex() const { return maxUsedIndex; };
            uint32_t GetCurrentVersion() const { return currentVersion; };
            uint32_t GetValidSize() const { return validSize; };
            uint32_t GetTileSize() const { return tileSize; };
            
            /// [tdbe] Global number of items which are valid (in use) (are not free/cleared) (including all tiles).
            /// NOTE: the pool can be fragmented, so use <see cref="Size()"/> to get the iteratable "count".
            uint32_t ValidSize() const { return validSize; };
            
            /// [tdbe] Number of items which are free/cleared (are not in use).
            uint32_t FreeSize() const
            {
                return maxPossiblePoolSize - validSize;
            };
            /// [tdbe] Flattened size for iteration. It's actually the <see cref="maxUsedIndex"/> + 1.
            uint32_t Size() const
            {
                return maxUsedIndex + 1;
            };
            /// [tdbe] based on the <see cref="maxUsedIndex"/> and <See cref="tileSize"/>
            /// guarantees there are no used tiles after it (but there may be unused tiles before it)
            uint32_t MaxUsedTile() const
            {
                return (uint32_t)std::ceil(maxUsedIndex / tileSize);
            };
            uint32_t MaxSize() const
            {
                return maxPossiblePoolSize;
            };
            
            /// [tdbe] Returns an item if it exists and it's valid, else a nullptr.
            /// Note: this pointer is to a reusable slot in the pool. So use use and track handles (IDs), see version and <see cref="GameDataId::IsCleared"/> etc.
            // [tdbe] newb-friendly-note: you'll get linker errors if you declare but don't define template
            // functimons in the header file. (the compiler won't read the definition and won't know if/how to handle the various types, 
            // (and of course won't explain this to you in hoo-man terms or any terms))
            SVT* GetItem(const GameDataId::ID id) const
            {
                if (IsIdValidItem(id))
                {
                    return items[id.chunkIndex][id.indexInChunk];
                }
                else
                {
                    return nullptr;
                }
            };
            /// [tdbe] Reserve the first valid item marked as free, if no free items available, returns nullptr.
            /// Note: the pointer might in the future point to a reused or other free item. 
            /// So use handles (IDs) instead of pool pointers, <see cref="GameDataId::IsCleared"/>. 
            /// <param name="manualTargetTile"> When >= 0, allocate from exactly this tile/chunk. Returns nullptr if that tile is full.</param>
            SVT* GetFreeItem(const int32_t manualTargetTile = -1)
            {
                GameDataId::ID* id = nullptr;
                SpotInPool status = GetFirstFree(id, manualTargetTile);
                #ifdef DEBUG_VERBOSE
                if(id != nullptr)
                    util::DebugLog("[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"][TiledGameDataSubpool][GetFreeItem<" + topTypeStr + ">][owner chunk id: " + util::ToString(manualTargetTile) + "]\t " + id->PrintGlobalUidToString());
                #endif
                if (status == SpotInPool::FAIL)
                {
                    util::DebugError("[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"][TiledGameDataSubpool][GetFreeItem<" + topTypeStr +
                                    ">]\t No free slot (SpotInPool::FAIL). Pool full, or the forced tile is full?");
                    return nullptr;
                }
                else if (id == nullptr)
                {
                    util::DebugError("[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"][TiledGameDataSubpool][GetFreeItem<" + topTypeStr +
                                    ">]\t No free slot (id == nullptr). Pool full, or the forced tile is full?");
                    return nullptr;
                }
                
                return items[id->chunkIndex][id->indexInChunk];
            };

            /// [tdbe] Marks the pool item as empty without clearing memory, and returns its slot to that tile's free stack.
            /// ECS Note: only call this via an ECB unless you're sure no threads are still accessing anything this is writing. 
            /// Depending on dependencies and the implementation of <see cref="NotifyItemCleared"/> it can be dangerous. The plan is that 
            /// every target of <see cref="NotifyItemCleared"/> queues its own ECB operation if it can't be done immediately.
            /// <param name="unsafe"/> can be used to steer the flow (e.g. signal to not touch dependencies) but I should TODO: deprecate it.
            void ClearItem(SVT* item, const bool unsafe = false, const bool clearDataLoadedFromStorage = false)
            {
                GameDataId* gid = static_cast<GameDataId*>(item);
                #ifdef DEBUG_VERBOSE
                util::DebugLog("[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"][TiledGameDataSubpool][ClearItem<" + topTypeStr + ">]\t "+item->id.PrintGlobalUidToString());
                #endif
                if (!IsIdValidItem(gid->id))
                {
                    util::DebugError("[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"][ClearItem<" + topTypeStr +">]\t There's a mistake: you're trying to clear a wrong id \"" +
                                    gid->id.PrintGlobalUidToString()
                                    + "\"! This should never happen!");
                }
                
                gid->NotifyItemCleared(unsafe, clearDataLoadedFromStorage);
                validSize--;
                
                // [tdbe] Pushing back to the tile's free stack only after the NotifyItemCleared and counter updates.
                // Worst case another thread skips a slot that is just about to free up (can happen when not using the ECB),
                {
                    std::lock_guard<std::mutex> lock(*tileLocks[gid->id.chunkIndex]);
                    freeIndices[gid->id.chunkIndex].push(gid->id.indexInChunk);
                }
            };

            /// [tdbe] Marks the pool items as empty without clearing memory, rebuilds every tile's free stack, and resets <see cref="nextFreshTile"/> and <see cref="maxUsedIndex"/>.
            /// ECS Note: only call this via an ECB unless you're sure no threads are still accessing anything this is writing. 
            /// Depending on dependencies and the implementation of <see cref="NotifyItemCleared"/> it can be dangerous. The plan is that 
            /// every target of <see cref="NotifyItemCleared"/> queues its own ECB operation if it can't be done immediately.
            /// <param name="unsafe"/> can be used to steer the flow (e.g. signal to not touch dependencies) but I should TODO: deprecate it.
            void ClearItems(const bool unsafe = false, const bool clearDataLoadedFromStorage = false)
            {
                if (items.empty()) return;
                    util::DebugLog("\n[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"][TiledGameDataSubpool][ClearItems<" + topTypeStr + ">]\t Cearing the used pool items.");
                if (unsafe)
                    util::DebugLog("[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"][TiledGameDataSubpool][ClearItems<" + topTypeStr + ">]\t Also unsafe: "+util::ToString(unsafe)+"; items you clear now won't automatically clear their owner(s) and/or children's owner(s) (from other pools) (or \"dangling\" children). So you can clear them yourself after this in a more efficient / cache coherent pass.");
                if (clearDataLoadedFromStorage)
                    util::DebugLog("[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"][TiledGameDataSubpool][ClearItems<" + topTypeStr + ">]\t Also clearDataLoadedFromStorage: "+util::ToString(clearDataLoadedFromStorage)+"; for example a model will delete the serialized mesh data, or a texture its image. You don't want this unless you're not using it again in the currently loaded game world.");
                const uint32_t maxUsed = maxUsedIndex.load();
                uint32_t max = maxUsed + 1;
                if (items.size() * tileSize <= maxUsed)
                {
                    util::DebugLog("[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"][TiledGameDataSubpool][ClearItems<" + topTypeStr + ">]\t Clearing anyway, but items.size() * tileSize: \"" +
                                    util::ToString(items.size() * tileSize) + "\" <= maxUsedIndex: \"" + util::ToString(maxUsed) +"\"!? Did you resize the pool?");
                    max = (uint32_t)items.size() * tileSize;
                }
                for (uint32_t i = 0; i < max; i++)
                {
                    uint32_t tileIndex = (uint32_t)((double)i / (double)tileSize);
                    uint32_t indexInTile = i % tileSize;
                    auto item = items[tileIndex][indexInTile];
                    if(item == nullptr)
                        continue;
                    GameDataId* gid = static_cast<GameDataId*>(item);
                    if (!gid->id.IsCleared())
                    {
                        gid->NotifyItemCleared(unsafe, clearDataLoadedFromStorage);
                    }
                    else
                    {
                        #ifdef DEBUG_VERBOSE
                            util::DebugLog("[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"][TiledGameDataSubpool][ClearItems<" + topTypeStr +
                                        ">]\t Skipping already marked as cleared/unused in pool: " + gid->id.PrintGlobalUidToString() + ".");
                        #endif
                    }
                }

                // [tdbe] Rebuild every tile's free index stack, future pops would come out left-to-right (if not for random fragmentation)
                for (uint32_t t = 0; t < tileCount; t++)
                {
                    std::lock_guard<std::mutex> lock(*tileLocks[t]);
                    while(!freeIndices[t].empty())
                        freeIndices[t].pop();
                    for (int32_t i = (int32_t)tileSize - 1; i >= 0; i--)
                        freeIndices[t].push((uint32_t)i);
                }
                maxUsedIndex = 0;
                validSize = 0;
            };
            
            void Init(const uint32_t maxPossiblePoolSize, const uint32_t tileSize, const uint32_t tileCount, 
                      const uint64_t typeUID, const int16_t typeVersion, const int16_t worldIndex)
            {
                this->maxPossiblePoolSize = maxPossiblePoolSize;
                this->tileSize = tileSize;
                this->tileCount = tileCount;
                this->typeVersion = typeVersion;
                this->typeUID = typeUID;
                topTypeStr = typeid(SVT).name();
                this->worldIndex = worldIndex;
                nextFreshTile = 0;
                
                // [tdbe] Per-tile free index stacks, per-tile write locks
                freeIndices.resize(tileCount);
                tileLocks.resize(tileCount);
                for (uint32_t t = 0; t < tileCount; t++)
                    tileLocks[t] = std::make_unique<std::mutex>();
                // future pops would come out left-to-right (if not for random fragmentation)
                for (uint32_t t = 0; t < tileCount; t++)
                {
                    for (int32_t i = (int32_t)tileSize - 1; i >= 0; i--)
                        freeIndices[t].push((uint32_t)i);
                }
            
                util::DebugLog("[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"][TiledGameDataSubpool] Initialized. maxPossiblePoolSize: "+
                                util::ToString(maxPossiblePoolSize)+", tileSize: "+util::ToString(tileSize)+", typeUID: "+util::ToString(typeUID)+", topTypeStr: "+topTypeStr + ", typeVersion: "+ util::ToString(typeVersion) +", worldIndex: "+util::ToString(worldIndex));
            };
            
            TiledGameDataSubpool()
            {
                util::DebugLog("[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"][TiledGameDataSubpool] Default Constructed.");
            };

            ~TiledGameDataSubpool()
            {
                util::DebugLog("[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"][~TiledGameDataSubpool][Destructed<" + topTypeStr + ">] and all its heap items.\n");
            };
            
            
            /// [tdbe] Don't copy this / pass by value.
            TiledGameDataSubpool(TiledGameDataSubpool const& copy) = delete;
            /// [tdbe] Don't copy this / pass by value.
            TiledGameDataSubpool& operator=(TiledGameDataSubpool const& copy) = delete;
            /// [tdbe] Don't copy this / pass by value.
            TiledGameDataSubpool& operator=(TiledGameDataSubpool&& copy) = delete;
            /// [tdbe] Don't move this.
            TiledGameDataSubpool(TiledGameDataSubpool&& rcOther) = delete;
            
          // ----------------------------------------------------
          private:
            /// [tdbe] max size of the array, unless you declare it with a smaller size.
            uint32_t maxPossiblePoolSize = std::numeric_limits<uint32_t>::max();
            /// [tdbe] this marks the end of the used items so we don't have to iterate past it.
            /// Guarantees there are no used items after it (but there may be unused items before it)
            /// It's never cleared unless you clear the whole pool.
            std::atomic<uint32_t> maxUsedIndex{ 0 };
            
            /// [tdbe] a Version is a number of how many items were ever created in total in this <see cref="TiledGameDataPool"/>
            /// it is the latest (largest) <see cref="GameDataId.version"/> and ensures the <see cref="GameDataId"/>'s are unique.
            /// [tdbe] note: a newly allocated pool will still have incremental versions across positions e.g. items[0].v == 1, items[1].v == 2 etc. (instead of 0 and 0)
            std::atomic<uint32_t> currentVersion{ 0u };
            
            /// [tdbe] The frontier tile in the automatic left-to-right scan. The pool (can be fragmented and) can be assigned to manually at any tile 
            /// so it's not a source of truth.
            /// Wraps back to 0 if it hits the end, so the left-to-right sweep can continue seeking for free spots. 
            std::atomic<uint32_t> nextFreshTile{ 0u };
            /// [tdbe] Per-tile stacks of indexes of items that are FREE (the thread-safe source of truth).
            std::vector<std::stack<uint32_t>> freeIndices;
            /// [tdbe] Per tile write-locks.
            std::vector<std::unique_ptr<std::mutex>> tileLocks;
            uint64_t typeUID = 0u;
            
            std::string topTypeStr = "T";
            /// [tdbe] how many valid (in use) items are there in total.
            std::atomic<uint32_t> validSize{ 0u };
            uint32_t tileSize = 1u;
            /// [tdbe] how many tiles in this subpool (should be the same as all subpools)
            uint32_t tileCount = 1u;
            /// [tdbe] in case we have multiple pools of the exact same type(s), or if we swap pools of the same type(s)
            uint16_t typeVersion = 0;
            /// [tdbe] index of which "game world" this pool and its items belong to
            int16_t worldIndex = 0;
            
            static void AtomicMax(std::atomic<uint32_t>& target, const uint32_t value)
            {
                uint32_t prev = target.load();
                while (value > prev && !target.compare_exchange_weak(prev, value)) { }
            };
            
            /// [tdbe] Pop one index from a tile's free stack, locked to the tile's mutex.
            /// Returns fail if tile is full.
            SpotInPool TryClaimInTile(GameDataId::ID* &itemId, const uint32_t tile)
            {
                uint32_t myIndexInTile = 0;
                {
                    std::lock_guard<std::mutex> lock(*tileLocks[tile]);
                    if (freeIndices[tile].empty())
                        return SpotInPool::FAIL;
                    myIndexInTile = freeIndices[tile].top();
                    freeIndices[tile].pop();
                }
                
                itemId = &(static_cast<GameDataId*>(items[tile][myIndexInTile])->id);
                // [tdbe] these are per pool atomics)
                itemId->version = ++currentVersion;// accumulation only
                AtomicMax(maxUsedIndex, tile * tileSize + myIndexInTile);// accumulation only
                validSize++;// reduced when clearing an item

                #ifdef DEBUG_VERBOSE
                util::DebugLog("[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"][TryClaimInTile<" + topTypeStr + ">]\t Claimed tile: " + util::ToString(tile) + ", indexInTile: " + util::ToString(myIndexInTile) +
                            ", with id: " + itemId->PrintGlobalUidToString() + ", validSize: " + util::ToString(validSize) + ", currentVersion: " + util::ToString(currentVersion));
                #endif
                return SpotInPool::FREE_TO_USED;
            };
            
            /// [tdbe] Claim the next free slot from a tile's free index stack.
            /// We want to prefer fetching roughly left-to-right via <see cref="nextFreshTile"/> (plus wrap-around) unless you 
            /// specify the tiles e.g. via ECB / thread distribution.
            /// You can't control the order inside each tile by design. It's thread safe but meant to be used with ECB.
            /// <param name="manualTargetTile"> Attempt to fetch from this tile. Fails if tile is full.</param>
            SpotInPool GetFirstFree(GameDataId::ID* &itemId, const int32_t manualTargetTile = -1)
            {
                if (tileCount == 0u || freeIndices.empty())
                {
                    util::DebugLog("[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"][GetFirstFree<" + topTypeStr + ">]\t This pool is full! tileCount: "+util::ToString(tileCount));
                    return SpotInPool::FAIL;
                }

                if (manualTargetTile > -1)
                {
                    return TryClaimInTile(itemId, manualTargetTile);
                }
                
                // [tdbe] search for a spot in a slot left-to-right (wrapping once).
                uint32_t startTile = nextFreshTile.load();
                uint32_t tile = startTile;
                bool wrappedAround = false;
                while (tile <= tileCount+1)
                {
                    if(tile == tileCount && !wrappedAround)
                    {
                        tile = 0;
                        wrappedAround = true;
                    }
                        
                    if(tile == startTile && wrappedAround)
                        return SpotInPool::FAIL;
                        
                    if (!freeIndices[tile].empty())
                    {
                    
                        SpotInPool result = TryClaimInTile(itemId, tile);
                        if(result != SpotInPool::FAIL)
                        {
                            AtomicMax(nextFreshTile, tile);
                            return result;
                        }
                    }
                    tile++;
                }
                    
                return SpotInPool::FAIL;
            };

            bool IsIdValidItem(const GameDataId::ID id) const
            {
                if (items.size() <= id.chunkIndex || id.chunkIndex < 0 ||
                items[id.chunkIndex].size() <= id.indexInChunk || id.indexInChunk < 0)
                {
                    util::DebugError("[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"][TiledGameDataSubpool][IsIdValidItem<" + topTypeStr + ">]\t ID out of bounds! "+id.PrintGlobalUidToString());
                    return false;
                }

                if (id.version == GameDataId::FREE)
                {
                    util::DebugLog("[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"][TiledGameDataSubpool][IsIdValidItem<" + topTypeStr + ">]\t the version of id \"" + id.PrintGlobalUidToString() +
                                "\", is " + util::ToString(GameDataId::FREE) + " (expired or never used).");
                    return false;
                }
                else
                {
                    return true;
                }
            };
            // size_t CountValidItems() const;
            // using Type = typename T::GameDataId;
        };
        
        /// [tdbe] use with lambda forEachSubpool([](auto& subpool) { ... });
        template <typename Func> void forEachSubpool(Func&& f) {
            std::apply([&f](auto&... subpools) {
                (f(subpools), ...);
            }, subpools);
        };
        
        /// [tdbe] See <see cref="subpools"/>. A subpool is the chunks of entities or of components.
        template <typename T> TiledGameDataSubpool<T>& GetSubpoolByType()
        {
            return std::get<TiledGameDataSubpool<T>>(subpools);
        };
        
        /// [tdbe] note: this checks for exact match only, not is_base_of_v etc.
        template <typename T> static constexpr bool ContainsType()
        {
            return (std::is_same_v<T, Types> || ...);
        };
        
        static constexpr std::size_t NumTypesInArchetypePool() {
            return sizeof...(Types);
        };
        
        /// [tdbe] All tiles are the same size. It's items[0].size().
        uint32_t TileSize() const
        {
            return tileSize;
        };
        
        int16_t GetWorldIndex() const
        {
            return worldIndex;  
        };
        
        /// [tdbe] All tiles are the same size. It's items[0].size().
        uint32_t NumTiles() const
        {
            return std::get<0>(subpools).items.size();
        };
        
        void ClearItems(bool unsafe = false, bool clearDataLoadedFromStorage = false)
        {
            forEachSubpool([unsafe, clearDataLoadedFromStorage](auto& subpoolVec)
            {
                subpoolVec.ClearItems(unsafe, clearDataLoadedFromStorage);
            });
        };
        
        TiledGameDataPoolsTable(std::vector<uint64_t> typeUIDs, const uint16_t tileSize, const uint32_t maxPossiblePoolSize, 
                                const int16_t worldIndex = 0, const uint16_t typeVersion = 0u)
        : tileSize(tileSize), worldIndex(worldIndex), typeVersion(typeVersion)
        {
            std::size_t numTypes = sizeof...(Types);
            util::DebugLog("\n[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"]\t----------------------------------------------------");
            util::DebugLog("[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"]\t Constructing an Archetyped Pool - it's a variadic archetype of "+ util::ToString(numTypes) +" subpools.");
            
            tileCount = (uint32_t)((double)maxPossiblePoolSize / (double)tileSize);
            if(tileCount == 0u)
                tileCount = 1u;
            uint32_t tCount = tileCount;
            size_t index = 0;
            forEachSubpool([maxPossiblePoolSize, tCount, tileSize, &typeUIDs, typeVersion, worldIndex, &index](auto& subpool) 
            {
                subpool.items.resize(tCount);// [tdbe] newb-friendly-note: no nullptr means it gets default-constructed
                subpool.Init(maxPossiblePoolSize, tileSize, tCount, typeUIDs[index++], typeVersion, worldIndex);// the tuple default constructed the subpools
            });
            
            // [tdbe] Allocation & contiguity: 
            // [tdbe] Construct the whole span. That's what we want for best-average-case gamedev/memory.
            // We also want each chunk for each Type to be allocated next to each other, so the whole archetype fits in cache.
            
            // [tdbe] Sequential new T[]/() heap allocations weren't good enough (at least 3x larger than ideal) in both the case when I allocate 
            // a whole tile at a time (tiles come out gigabites apart) and when I allocate one item at a time in a loop (tiles are closer together but the 
            // items are apart (and also add header space)). 
            // After defining and finalizing the pool layouts I've measured the memory and optimized allocations of the whole pool into one large block 
            // for all its subpools, tiles and items.
            
            // [tdbe] memoryArena archetype is imagined as "column major" (subpools go left to right, and the tiles along a column represent all components of the entities of that tile)
            // item(subpool I, tile k, i) = memoryArena + k * columnStridedSizeInBytes + subpoolColumnOffsets[I] + i * sizeof(T_I)
            size_t offsetSum = 0;
            SumColumnOffsets(std::index_sequence_for<Types...>{}, offsetSum);// [tdbe] each tile of the same column (across subpools)
            columnStridedSizeInBytes = offsetSum;
            // [tdbe] I allocate (but not construct) the whole pool table in one block to avoid cache-incoherent allocator fragmentation and extra allocation headers, 
            // plus we made the start of each tile's allocation be cache-line-aligned (L1 cache lines usually are 64 bytes long, SIMD prefetch, spatial locality etc)
            // Note: We're calling the global ::operator new[] so the compiler doesn't prioritize and freak out over what destructor variants we may or may not have for our types and constructor.
            memoryArena = ::operator new[]((size_t)tileCount * columnStridedSizeInBytes, 
                                           std::align_val_t{std::hardware_destructive_interference_size});// [tdbe] it's 64 bytes on x86-64 (MSVC default `new` is 16 bytes)
            util::DebugLog("[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"][Layout]\t Contiguous & aligned memoryArena allocated: {" + util::ToString((size_t)tileCount * columnStridedSizeInBytes) + " bytes} = {" + 
                            util::ToString(((double)tileCount * (double)columnStridedSizeInBytes) / (1024.0 * 1024.0)) + " MB}; columnStridedSizeInBytes: " + util::ToString(columnStridedSizeInBytes) + " (the per archetype-column of tiles).");
            for (uint32_t tileIdx = 0; tileIdx < tileCount; tileIdx++)
            {
                // [tdbe] TL;DR: we replace the T* block = new T[tileSize]; with a fancy direct control contiguous version.
                // [tdbe] To be clear, we reserved the memory arena above, and then in the loops from here we define a block portions matching our tiles, as addresses, to reinterpret and construct into.
                // [tdbe] Newb-friendly note: char* is the smallest pointer size, used as a generic ptr convention, we need something pointing to the beginning of the arena + offset.
                const size_t offset = (size_t)tileIdx * columnStridedSizeInBytes;
                char* currentColumnBasePointerInMemoryArena = static_cast<char*>(memoryArena) + offset;
                VariadicIndexedLoopForSubpoolConstructor(std::index_sequence_for<Types...>{}, tileIdx, currentColumnBasePointerInMemoryArena);
            }
            util::DebugLog("[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"]\t Constructed Archetyped Pool " + util::BitMaskToString_64u(archetypeMask) + " and all its subpools and heap items.");
            #ifdef DEBUG_VERBOSE
            MeasureAndPrintAllocationLayout();
            #endif
            util::DebugLog("\n[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"]\t----------------------------------------------------\n");
        };

        ~TiledGameDataPoolsTable()
        {
            #ifdef DEBUG_VERBOSE
            util::DebugLog("[~TiledGameDataPoolsTable][Destructing Archetyped Pool " + util::BitMaskToString_64u(archetypeMask) + "] and all its subpools and heap items.");
            #endif
            forEachSubpool([](auto& subpool) 
            {
                for (uint32_t tileIdx = 0; tileIdx < subpool.items.size(); tileIdx++)
                {
                    if (subpool.items[tileIdx].empty()) 
                        continue;
                    auto* block = subpool.items[tileIdx][0];// [tdbe] points to the memoryArena
                    // [tdbe] I use std::destroy_n instead of a for loop because I don't have a T to do block[i].~T()
                    std::destroy_n(block, subpool.items[tileIdx].size());
                }
                subpool.items.clear();
            });
            // [tdbe] calling delete via the operator directly doesn't call the destructor, so I called the destructors above
            if (memoryArena != nullptr)
                ::operator delete[](memoryArena, std::align_val_t{std::hardware_destructive_interference_size});
            archetypeMask = 0ULL;
            #ifdef DEBUG_VERBOSE
            util::DebugLog("[~TiledGameDataPoolsTable][Destructed Archetyped Pool " + util::BitMaskToString_64u(archetypeMask) + "] and all its subpools and heap items.\n");
            #endif
        };

        TiledGameDataPoolsTable(TiledGameDataPoolsTable const& copy)
        {
            util::DebugError("\n[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"] NotImplementedException. Don't copy this / pass by value.");
        };
        TiledGameDataPoolsTable& operator=(TiledGameDataPoolsTable const& copy) 
        {
            util::DebugError("\n[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"] NotImplementedException. Don't copy this / pass by value.");
            return *this;
        };

        TiledGameDataPoolsTable(TiledGameDataPoolsTable&& rcOther)
        {
            util::DebugError("\n[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"] NotImplementedException. Don't move this.");
        };
        
        private:
            /// [tdbe] 1. std::vector<T*> contains both active and "deleted" (marked free) items
            /// [tdbe] 2. std::vector<std::vector<T*>> tiles / "chunks" (we split into [tile][item] to fit in cache and be thread friendy).
            /// [tdbe] 3. std::tuple<std::vector<std::vector<T*>>> subpools of tiles of items, e.g. <Type1(chunks(items)), Type2(chunks(items))>. But: allocate Type1 chunk1 next to Type2 chunk1 etc. then Type1 chunk2 and Type2 chunk2 etc.
            // [tdbe] newb-friendly-note: the constructor of the pool needs to make sure the actual data the vectors are pointing to, is constructed sequentially or otherwise tries to guarantee a contiguous distribution per tile in the heap memory (and also sequentially cross sub-pool chunk wise (Type1 chunk1 next to Type2 chunk1 etc. then Type1 chunk2 and Type2 chunk2 etc.)).
            std::tuple<TiledGameDataSubpool<Types>...> subpools;// std::tuple<std::vector<std::vector<Types*>>...> subpools;
    
            /// [tdbe] 1 means no split. Splits the subpools into "chunks" of fixed element count size.
            uint32_t tileSize = 1u;
            /// [tdbe] how many tiles in each subpool
            uint32_t tileCount = 0u;
            /// [tdbe] a single large piece of preallocated memory for all tiles and items of this pool.
            void* memoryArena = nullptr;
            /// [tdbe] sum of all subpools' tile sizes (the bytes of one "archetype column" (all components of one tile))
            /// plus also rounded up to a multiple of the cache line size, so every tile start is e.g. 64-byte aligned. 
            size_t columnStridedSizeInBytes = 0u;
            /// [tdbe] byte offset of each subpool's tile of a column (prefix sums, filled with <see cref="SumColumnOffsets"/>).
            std::array<size_t, sizeof...(Types)> subpoolColumnOffsets{};
            
            /// [tdbe] which types are in this pool
            uint64_t archetypeMask = 0ULL;
            /// [tdbe] in case we have multiple pools of the exact same type(s), or if we swap pools of the same type(s)
            uint16_t typeVersion = 0u;
            /// [tdbe] which game world this pool belongs to
            int16_t worldIndex = 0;

            /// [tdbe] num bytes of a tile of the I-th subpool. And also padded (rounded up) to a multiple of the cache line
            /// so every subpool's tile starts on a e.g. 64 byte divisible address (64-byte-align it) (L1 cache lines usually are 64 bytes long, SIMD prefetch, spatial locality etc.)
            template <std::size_t I> size_t GetSubpoolTileBytes() const
            {
                using T = typename std::tuple_element<I, std::tuple<Types...>>::type;
                constexpr size_t lign64 = std::hardware_destructive_interference_size;// [tdbe] it's 64 bytes on x86-64 (MSVC default `new` is 16 bytes)                
                const size_t tileSizeInBytes = (size_t)tileSize * sizeof(T);
                const size_t strideMod = tileSizeInBytes % lign64;
                return tileSizeInBytes + (strideMod > 0 ? lign64 - strideMod : 0);// [tdbe] I round up to the nearest multiple of lign64
            };

            /// [tdbe] subpoolColumnOffsets[I] = summing up the byte positions of subpool tiles across I's (across a column) to get the <see cref="columnStridedSizeInBytes"/>.
            template <std::size_t... Is> void SumColumnOffsets(std::index_sequence<Is...>, size_t& offsetSum)
            {
                ((subpoolColumnOffsets[Is] = offsetSum, offsetSum += GetSubpoolTileBytes<Is>()), ...);  // C++17 fold expression
            };

            /// [tdbe] this ... business is an intermediary step to unpack over variadic type indices and loop,
            /// that helps us have a variadic tuple and also heap allocate in the specific chunk coherent order we need.
            template <std::size_t... Is> void VariadicIndexedLoopForSubpoolConstructor(std::index_sequence<Is...>, 
                                                                                        const uint32_t tileIdx, 
                                                                                        char* const currentColumnBasePointerInMemoryArena)
            {
                // For each index I in {0,1,2,...}, do:
                (VariadicSubpoolConstructor<Is>(tileIdx, currentColumnBasePointerInMemoryArena), ...);  // C++17 fold expression
            };

            /// [tdbe] here we continue our constructor while having the I-th variadic type (we specifically know we're on vector<Types[I]*>)
            template <std::size_t I> void VariadicSubpoolConstructor(const uint32_t tileIdx, char* const currentColumnBasePointerInMemoryArena)
            {
                using T = typename std::tuple_element<I, std::tuple<Types...>>::type;
                auto& subpool = std::get<I>(subpools);// [tdbe] get the I-th subpool<T*>. I needs to be a compile time constant.
                
                subpool.items[tileIdx].resize(tileSize, nullptr);                
                // [tdbe] TL;DR: we replace the T* block = new T[tileSize]; with a fancy direct control contiguous version.
                // [tdbe] To be clear, we reserved the memory arena already, and then in the loop here we define a block portion matching our tile, as an address.
                // [tdbe] Newb-friendly note: the char* ptr is the smallest pointer size, used as a generic ptr convention, we need something pointing to the beginning of the arena + offset.
                T* block = reinterpret_cast<T*>(currentColumnBasePointerInMemoryArena + subpoolColumnOffsets[I]);
                for (uint32_t i = 0; i < tileSize; i++)
                {
                    // [tdbe] To be clear, we reserved the memory arena already, and then in the loop here we tell the `::new` to construct at the `&block[i]` which otherwise is allocated gibberish.
                    subpool.items[tileIdx][i] = ::new (static_cast<void*>(&block[i])) T();
                    GameDataId* gid = static_cast<GameDataId*>(subpool.items[tileIdx][i]);
                    gid->id.worldIndex = worldIndex;
                    gid->id.typeUID = subpool.GetTypeUID();
                    gid->id.typeVersion = typeVersion;
                    gid->id.chunkIndex = tileIdx;
                    gid->id.indexInChunk = i;
                    gid->id.version = GameDataId::FREE;
                }
                
                archetypeMask |= subpool.GetTypeUID();
                util::DebugLog("\n[TiledGameDataPoolsTable][world: "+util::ToString(worldIndex)+"][Constructed a TiledGameDataSubpool<" + subpool.GetTopTypeStr() + ">] T: "+ typeid(T).name() + 
                                ", maxPossiblePoolSize: " + util::ToString(subpool.GetMaxPossiblePoolSize()) + 
                                ", world: " + util::ToString(subpool.GetWorldIndex()) + 
                                ", typeUID: " + util::ToString(subpool.GetTypeUID()) + "_" + subpool.GetTopTypeStr() +
                                ", typeVersion: " + util::ToString(typeVersion) + 
                                ", nextFreshTile: " + util::ToString(subpool.GetNextFreshTile()) +
                                ", tiles: " + util::ToString(tileCount) + 
                                ", tileSize: " + util::ToString(tileSize) + 
                                ", subpool.items.size(): "+util::ToString(subpool.items.size()));
            };
            #ifdef DEBUG_VERBOSE
            /// [tdbe] For the given tile, compute each subpool's address range [low, high] and its ideal size.
            template <std::size_t I> void MeasureSubpoolBounds(const uint32_t tileIdx, size_t* lows, size_t* highs, size_t* ideals) const
            {
                using T = typename std::tuple_element<I, std::tuple<Types...>>::type;
                auto& subpool = std::get<I>(subpools);
                lows[I] = std::numeric_limits<size_t>::max(); 
                highs[I] = 0; 
                ideals[I] = (size_t)tileSize * sizeof(T);
                for (uint32_t i = 0; i < subpool.items[tileIdx].size(); i++)
                {
                    size_t a = reinterpret_cast<size_t>(subpool.items[tileIdx][i]);
                    if (a < lows[I]) 
                        lows[I] = a;
                    if (a + sizeof(T) > highs[I]) 
                        highs[I] = a + sizeof(T);
                }
            };

            /// [tdbe] It's <see cref="VariadicIndexedLoopForSubpoolConstructor"/> but for measurement
            template <std::size_t... Is> void Measurecolumn(std::index_sequence<Is...>, const uint32_t tileIdx, size_t* lows, size_t* highs, size_t* ideals) const
            {
                ((MeasureSubpoolBounds<Is>(tileIdx, lows, highs, ideals)), ...);
            };

            template <std::size_t I> void MeasureLogSubpoolBytes() const
            {
                using T = typename std::tuple_element<I, std::tuple<Types...>>::type;
                auto& subpool = std::get<I>(subpools);
                size_t tileBytes = (size_t)tileSize * sizeof(T);
                util::DebugLog("[PoolsTable][Layout]  Subpool " + util::ToString((size_t)I) + " <" + subpool.GetTopTypeStr() + "> sizeof(T)(bytes): " + util::ToString(sizeof(T)) + 
                                "; 1 tile: {" + util::ToString(tileBytes) + " bytes} = {" + util::ToString((double)tileBytes / 1024.0) + " KB}" +
                                "; whole subpool: {" + util::ToString(tileBytes * (size_t)tileCount) + " bytes} = {" + util::ToString((double)(tileBytes * (size_t)tileCount) / (1024.0 * 1024.0)) + "} MB");
            };

            template <std::size_t... Is> void MeasureBytesOverSubpools(std::index_sequence<Is...>) const
            {
                ((MeasureLogSubpoolBytes<Is>()), ...);
            };
            
            // [tdbe] Verifying whether the pool tiles, subpools, and while table is properly allocated contiguously in memory and cache line aligned. 
            // Also calculating the sizes of a "column": a tile at same tileIndex from every subpool, put together (aka what the cache would load to process a chunk of entities with all their components).
            void MeasureAndPrintAllocationLayout() const
            {
                constexpr std::size_t numSubpools = sizeof...(Types);
                size_t lows[numSubpools], highs[numSubpools], ideals[numSubpools];
                size_t gapSum = 0, gapMax = 0, gaps = 0, spanSum = 0, idealSum = 0;
                size_t alignedStarts = 0, subpoolTilesMeasured = 0;
                size_t minLow = std::numeric_limits<size_t>::max(), maxHigh = 0;

                for (uint32_t tileIdx = 0; tileIdx < tileCount; tileIdx++)
                {
                    Measurecolumn(std::index_sequence_for<Types...>{}, tileIdx, lows, highs, ideals);
                    for (std::size_t s = 0; s < numSubpools; s++)
                    {
                        if (highs[s] == 0) 
                            continue;
                        spanSum += highs[s] - lows[s]; 
                        idealSum += ideals[s];
                        subpoolTilesMeasured++;
                        if (lows[s] % std::hardware_destructive_interference_size == 0) 
                            alignedStarts++;
                        if (lows[s] < minLow) 
                            minLow = lows[s];
                        if (highs[s] > maxHigh) 
                            maxHigh = highs[s];
                        if (s > 0 && highs[s-1] != 0)
                        {
                            // [tdbe] with the memoryArena this gap is now only the padding between tiles of the same column (0-63 bytes) (among kilobytes of data)
                            size_t gap = lows[s] > highs[s-1] ? lows[s] - highs[s-1] : highs[s-1] - lows[s];
                            if (gap > gapMax) 
                                gapMax = gap;
                            gapSum += gap; 
                            gaps++;
                        }
                    }
                }
                MeasureBytesOverSubpools(std::index_sequence_for<Types...>{});
                size_t columnSizeInBytes = ((sizeof(Types) * (size_t)tileSize) + ...);// neat C++17 fold to sum over all Types
                util::DebugLog("\n[PoolsTable][Layout]  One \"archetype chunk\" aka \"table column\" (aka e.g. subpool_0 tile_0 + s_1 t_0 + s_2 t_0 together): {" + util::ToString(columnSizeInBytes) + " bytes} = {" + util::ToString((double)columnSizeInBytes / 1024.0) + 
                                " KB}; all columns: {" + util::ToString(((size_t)columnSizeInBytes * tileCount) / (1024.0 * 1024.0)) + " MB}");
                util::DebugLog("\n[PoolsTable][Layout]  Elements per tile: " + util::ToString(tileSize) + "; tiles per column (number of subpools): " + util::ToString(sizeof...(Types)) + "; tiles per row: " + util::ToString(tileCount) +
                                ";\n\t\t\t  measured sum of intra-subpool memory spans column: "+util::ToString(spanSum)+" (bytes) vs theoretical ideal sum: "+util::ToString(idealSum)+"(bytes) (got extra headers or gaps?): " + util::ToString(spanSum - idealSum) +
                                ";\n\t\t\t  measured cross-subpool columnGap average: " + util::ToString(gaps ? gapSum / gaps : 0) + " vs max: " + util::ToString(gapMax) + " (alignment or padding gaps)" +
                                ";\n\t\t\t  measured whole table span: " + util::ToString(maxHigh > minLow ? maxHigh - minLow : 0) + " vs tileCount * columnStridedSizeInBytes: " + util::ToString((size_t)tileCount * columnStridedSizeInBytes) + 
                                ";\n\t\t\t  (columnStridedSizeInBytes: " + util::ToString(columnStridedSizeInBytes) + ", vs unaligned columnSizeInBytes: " + util::ToString(columnSizeInBytes) + " (if we start aligned and allocated monolithically, they should be identical))" +
                                ";\n\t\t\t  tile start addresses that are aligned: " + util::ToString(alignedStarts) + " vs all tiles in a subpool: " + util::ToString(subpoolTilesMeasured) + " (all subpools have same num tiles (row), we already measured the column)");
            };
            #endif
    };
}