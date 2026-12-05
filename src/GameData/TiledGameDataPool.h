#pragma once
#include <new>// [tdbe] C++17 extended 64-byte aligned version of `new`
#include <vector>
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

    /// <summary>
    /// [tdbe] This is a ECS "chunked" (split into tiles of equal <see cref="tileSize"/> count), 
    /// contiguous (but fragmentable (mark items as reusable)) heap array (vector) pool,
    /// of entity or component style objects.
    /// The pool itself is thread-safe but a <see cref="EntityCommandBuffer"/> is recommended (especially for editing the elements themselves).
    /// It's memory-allocated once, with the <see cref="maxPossiblePoolSize"/>, and never resized (elements reused).
    /// It has best™ average-case performance, cache-coherency, no deletions, no garbage, and great UX via detailed ID handles.
    /// Ted talk inside.
    /// </summary>
    /// <typeparam name="T"> "where T : derived from GameDataId" </typeparam>
    template <typename T> struct TiledGameDataPool
    {
        /*
        < [tdbe] <see cref="GameDataPool"/> Structure for entities/components/objects >

            The Game Object/Entity Memory Management:
            The question is whether to Compact (by Swapping with the end item and Popping (deleting the last item)
        "Swap&Pop" to have tighter iteration spans and better fit in cache) or Not to Compact (just mark as free,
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

        struct NonCopyableVector : public std::vector<T*>
        {
            using std::vector<T*>::vector;
            NonCopyableVector(NonCopyableVector const& copy) = delete;
            NonCopyableVector& operator=(NonCopyableVector const& copy) = delete;
            NonCopyableVector& operator=(NonCopyableVector&& copy) = default;
            NonCopyableVector(NonCopyableVector&& rcOther) = default;
        };
        
        /// [tdbe] std::vector<T*> contains both active and "deleted" (marked free) items, split into [tile][item] to fit in cache and be thread friendy.
        /// [tdbe] newb-friendly-note: the constructor of the pool needs to make sure the actual data the vectors are pointing to, is constructed sequentially or otherwise tries to guarantee a contiguous distribution per tile in the heap memory.
        std::vector<NonCopyableVector> items;
        
        /// [tdbe] Global number of items which are valid (in use) (are not free/cleared) (including all tiles).
        /// NOTE: the pool can be fragmented, so use <see cref="Size()"/> to get the iteratable "count".
        uint32_t ValidSize() const
        {
            return validSize;
        };
        /// [tdbe] Number of items which are free/cleared (are not in use).
        uint32_t FreeSize() const
        {
            return maxPossiblePoolSize - validSize;
        };
        /// [tdbe] Flattened size for iteration. It's actually 1 + the <see cref="maxUsedIndex"/> which guarantees there are no used items after it (but there may be unused items before it).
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
        /// [tdbe] All tiles are the same size. It's items[0].size().
        uint32_t TileSize() const
        {
            return tileSize;
        };
        /// [tdbe] All tiles are the same size. It's items[0].size().
        uint32_t NumTiles() const
        {
            return items.size();
        };
        
        /// [tdbe] note: this checks for exact match only, not is_base_of_v etc.
        template <typename U> static constexpr bool ContainsType()
        {
            return std::is_same_v<U, T>;
        };

        /// [tdbe] Returns an item if it exists and it's valid, else a nullptr.
        /// Note: this pointer is to a reusable slot in the pool. So use use and track handles (IDs), see version and <see cref="GameDataId::IsCleared"/> etc.
        // [tdbe] newb-friendly-note: you'll get linker errors if you declare but don't define template
        // functimons in the header file. (the compiler won't read the definition and won't know if/how to handle the various types, 
        // (and of course won't explain this to you in hoo-man terms or any terms))
        T* GetItem(const GameDataId::ID id) const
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
        T* GetFreeItem(const int32_t manualTargetTile = -1)
        {
            GameDataId::ID* id = nullptr;
            SpotInPool status = GetFirstFree(id, manualTargetTile);
            #ifdef DEBUG_VERBOSE
            if(id != nullptr)
                util::DebugLog("[GameDataPool][GetFreeItem<" + topTypeStr + ">]\t "+id->PrintGlobalUidToString());
            #endif
            if (status == SpotInPool::FAIL)
            {
                util::DebugError("[GameDataPool][GetFreeItem<" + topTypeStr +
                                ">]\t No free slot (SpotInPool::FAIL). Pool full, or the forced tile is full?");
                return nullptr;
            }
            else if (id == nullptr)
            {
                util::DebugError("[GameDataPool][GetFreeItem<" + topTypeStr +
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
        void ClearItem(T* item, const bool unsafe = false, const bool clearDataLoadedFromStorage = false)
        {
            GameDataId* gid = static_cast<GameDataId*>(item);
            #ifdef DEBUG_VERBOSE
            util::DebugLog("[GameDataPool][ClearItem<" + topTypeStr + ">]\t "+item->id.PrintGlobalUidToString());
            #endif
            if (!IsIdValidItem(gid->id))
            {
                util::DebugError("[GameDataPool][ClearItem<" + topTypeStr +">]\t There's a mistake: you're trying to clear a wrong id \"" +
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
        void ClearItems(const bool alsoDestroy = false, const bool unsafe = false, const bool clearDataLoadedFromStorage = false)
        {
            if (items.empty()) return;
            if (alsoDestroy)
                util::DebugLog("[GameDataPool][ClearItems<" + topTypeStr + ">]\t Clearing the used pool items, and alsoDestroy (deleting memory) of whole pool: " + util::ToString(alsoDestroy) + "; (destroy both used and cleared items).");
            else
                util::DebugLog("\n[GameDataPool][ClearItems<" + topTypeStr + ">]\t Cearing the used pool items.");
            if (unsafe)
                util::DebugLog("[GameDataPool][ClearItems<" + topTypeStr + ">]\t Also unsafe: "+util::ToString(unsafe)+"; items you clear now won't automatically clear their owner(s) and/or children's owner(s) (from other pools) (or \"dangling\" children). So you can clear them yourself after this in a more efficient / cache coherent pass.");
            if (clearDataLoadedFromStorage)
                util::DebugLog("[GameDataPool][ClearItems<" + topTypeStr + ">]\t Also clearDataLoadedFromStorage: "+util::ToString(clearDataLoadedFromStorage)+"; for example a model will delete the serialized mesh data, or a texture its image. You don't want this unless you're not using it again in the currently loaded game world.");
            const uint32_t maxUsed = maxUsedIndex.load();
            uint32_t max = maxUsed + 1;

            if (items.size() * tileSize <= maxUsed)
            {
                util::DebugLog("[GameDataPool][ClearItems<" + topTypeStr + ">]\t Clearing anyway, but items.size() * tileSize: \"" +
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
                    if (alsoDestroy)
                        util::DebugLog("[GameDataPool][ClearItems<" + topTypeStr +
                                        ">]\t Delete item only: already marked as cleared/unused in pool: " + gid->id.PrintGlobalUidToString() + ".");
                    else
                        util::DebugLog("[GameDataPool][ClearItems<" + topTypeStr +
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
            nextFreshTile = 0;
            maxUsedIndex = 0;
            validSize = 0;

            if (alsoDestroy)
                delete this;//[tdbe] the destructor deletes individual items but we should refactor because we're iterating twice
        };

        TiledGameDataPool(const uint16_t tileSize, const uint32_t maxPossiblePoolSize, const int16_t worldIndex = 0, uint64_t const typeUID = 0u, uint16_t const typeVersion = 0u)
        : tileSize(tileSize), maxPossiblePoolSize(maxPossiblePoolSize), worldIndex(worldIndex), typeUID(typeUID), typeVersion(typeVersion)
        {
            this->maxUsedIndex = 0;
            this->nextFreshTile = 0;
            this->currentVersion = GameDataId::FREE;
            this->topTypeStr = typeid(T).name();
            
            tileCount = (uint32_t)((double)maxPossiblePoolSize / (double)tileSize);
            if(tileCount == 0u)
                tileCount = 1u;
            // [tdbe] Construct the whole span. That's what we want for best-average-case gamedev/memory.
            items.resize(tileCount);
            // [tdbe] Allocation & contiguity: Sequential new T[]/() heap allocations weren't good enough (at least 3x larger than ideal) in both the case when I allocate 
            // a whole tile at a time (tiles come out gigabites apart) and when I allocate one item at a time in a loop (tiles are closer together but the 
            // items are apart (and also add header space)). 
            // After defining and finalizing the pool layouts I've measured the memory and optimized allocations of the whole pool into one large block for all its tiles and items.
            
            const size_t lign64 = std::hardware_destructive_interference_size;// [tdbe] it's 64 bytes on x86-64 (MSVC default `new` is 16 bytes)
            const size_t tileSizeInBytes = (size_t)tileSize * sizeof(T);
            const size_t strideMod = tileSizeInBytes % lign64;
            tileStridedSizeInBytes = tileSizeInBytes + (strideMod > 0 ? lign64 - strideMod : 0);// [tdbe] I round up to the nearest multiple of lign64
            // [tdbe] I allocate (but not construct) the whole pool in one block to avoid cache-incoherent allocator fragmentation and extra allocation headers, 
            // plus make the start of the allocation be a e.g. 64 byte divisible address (64-byte-align it) (L1 cache lines usually are 64 bytes long, SIMD prefetch, spatial locality etc)
            // Note: We're calling the global ::operator new[] so the compiler doesn't prioritize and freak out over what destructor variants we may or may not have for our types and constructor.
            memoryArena = static_cast<T*>(::operator new[]((size_t)tileCount * tileStridedSizeInBytes, std::align_val_t{lign64}));
            for (uint32_t tileIdx = 0; tileIdx < tileCount; tileIdx++)
            {
                items[tileIdx].resize(tileSize, nullptr);
                // [tdbe] TL;DR: we replace the T* block = new T[tileSize]; with a fancy direct control contiguous version.
                // [tdbe] To be clear, we reserved the memory arena above, and then in the loop here we define a block portion matching our tile, as an address.
                // [tdbe] Newb-friendly note: char* is the smallest pointer size, used as a generic ptr convention, we need something pointing to the beginning of the arena + offset.
                const size_t offset = (size_t)tileIdx * tileStridedSizeInBytes;
                T* block = reinterpret_cast<T*>(reinterpret_cast<char*>(memoryArena) + offset);
                for (uint32_t i = 0; i < tileSize; i++)
                {
                    // [tdbe] To be clear, we reserve the memory arena above, and then in the loop here we tell the `::new` to construct at the `&block[i]` which otherwise is allocated gibberish.
                    items[tileIdx][i] = ::new (static_cast<void*>(&block[i])) T();
                    GameDataId* gid = static_cast<GameDataId*>(items[tileIdx][i]);
                    gid->id.worldIndex = worldIndex;
                    gid->id.typeUID = typeUID;
                    gid->id.typeVersion = typeVersion;
                    gid->id.chunkIndex = tileIdx;
                    gid->id.indexInChunk = i;
                    gid->id.version = GameDataId::FREE;
                }
            }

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

            util::DebugLog("\n[GameDataPool][Constructed<" + topTypeStr + ">] maxPossiblePoolSize: \"" + 
                            util::ToString(maxPossiblePoolSize) + "\", world: " + util::ToString(worldIndex) + ", typeUID: \"" + util::ToString(typeUID) + "_" + topTypeStr +
                            "\", typeVersion: " + util::ToString(typeVersion) + ", nextFreshTile: " + util::ToString(nextFreshTile.load()) +", T: " +
                            typeid(T).name() + ", tiles: " + util::ToString(tileCount) + ", tileSize: " + util::ToString(tileSize) + ", items.size(): "+util::ToString(items.size()));
            #ifdef DEBUG_VERBOSE
            MeasureAndPrintAllocationLayout();
            #endif
        };
        #ifdef DEBUG_VERBOSE
        void MeasureAndPrintAllocationLayout() const
        {
            size_t minStride = std::numeric_limits<size_t>::max(), maxStride = 0, exactPackedPairs = 0, totalPairs = 0;
            size_t spanSum = 0, worstSpan = 0; 
            uint32_t worstTile = 0;
            size_t minLow = std::numeric_limits<size_t>::max(), maxHigh = 0;
            size_t alignedStarts = 0, tilesMeasured = 0;
            for (uint32_t tileIdx = 0; tileIdx < items.size(); tileIdx++)
            {
                if (items[tileIdx].empty()) 
                    continue;
                size_t prev = reinterpret_cast<size_t>(items[tileIdx][0]);
                size_t low = prev, high = prev + sizeof(T);
                tilesMeasured++;
                if (prev % std::hardware_destructive_interference_size == 0) 
                    alignedStarts++;
                for (uint32_t i = 1; i < items[tileIdx].size(); i++)
                {
                    size_t current = reinterpret_cast<size_t>(items[tileIdx][i]);
                    size_t stride = current > prev ? current - prev : prev - current;
                    if (stride < minStride) 
                        minStride = stride;
                    if (stride > maxStride) 
                        maxStride = stride;
                    if (stride == sizeof(T)) 
                        exactPackedPairs++;
                    totalPairs++;
                    if (current < low) 
                        low = current;
                    if (current + sizeof(T) > high) 
                        high = current + sizeof(T);
                    prev = current;
                }
                size_t span = high - low;
                spanSum += span;
                if (span > worstSpan) 
                { 
                    worstSpan = span; 
                    worstTile = tileIdx; 
                }
                if (low < minLow) 
                    minLow = low;
                if (high > maxHigh) 
                    maxHigh = high;
            }
            size_t idealTile = (size_t)tileSize * sizeof(T);
            // [tdbe] with the memoryArena, the whole pool span == tileCount * tileStridedSizeInBytes which is also at least 3x more compact than the previoous allocation strategies.
            util::DebugLog("[GameDataPool][Layout<" + topTypeStr + ">]  sizeof(T)(bytes): " + util::ToString(sizeof(T)) +
                            ";\n\t\t  measured memory stride between items: min: " + util::ToString(minStride) + " vs max: " + util::ToString(maxStride) + " (min should be == max)"
                            ";\n\t\t  exactPackedPairs (sequential item pairs) (no header waste, stride == sizeof(T)): " + util::ToString(exactPackedPairs) + " vs totalPairs: " + util::ToString(totalPairs) +
                            ";\n\t\t  measured tile span avg: " + util::ToString(spanSum / items.size()) + " vs theoretical ideal: " + util::ToString(idealTile) +
                            ";\n\t\t  worstTile: " + util::ToString(worstTile) + " ( worstSpan: " + util::ToString(worstSpan) + ")" +
                            ";\n\t\t  measured whole pool span: " + util::ToString(maxHigh > minLow ? maxHigh - minLow : 0) + 
                            ";\n\t\t  memoryArena size (tileCount * tileStridedSizeInBytes): " + util::ToString((size_t)tileCount * tileStridedSizeInBytes) + " (tileStridedSizeInBytes: " + util::ToString(tileStridedSizeInBytes) + ")" +
                            ";\n\t\t  tile start addresses that are aligned: " + util::ToString(alignedStarts) + " vs all tiles in pool: " + util::ToString(tilesMeasured));
        };
        #endif
        ~TiledGameDataPool()
        {
            #ifdef DEBUG_VERBOSE
            util::DebugLog("[~GameDataPool][Destructing<" + topTypeStr + ">] and all its heap items.");
            #endif
            for (uint32_t tileIdx = 0; tileIdx < items.size(); tileIdx++)
            {
                if (items[tileIdx].empty()) 
                    continue;
                    
                T* block = items[tileIdx][0];// [tdbe] points to the memoryArena
                for (uint32_t i = 0; i < items[tileIdx].size(); i++)
                    block[i].~T();
            }
            // [tdbe] calling delete via the operator directly doesn't call the destructor, so I called the destructors above
            if (memoryArena != nullptr)
                ::operator delete[](memoryArena, std::align_val_t{std::hardware_destructive_interference_size});
            items.clear();
            #ifdef DEBUG_VERBOSE
            util::DebugLog("[~GameDataPool][Destructed<" + topTypeStr + ">] and all its heap items.\n");
            #endif
        };
        
        /// [tdbe] Don't copy this / pass by value.
        TiledGameDataPool(TiledGameDataPool const& copy) = delete;
        /// [tdbe] Don't copy this / pass by value.
        TiledGameDataPool& operator=(TiledGameDataPool const& copy) = delete;
        /// [tdbe] Don't copy this / pass by value.
        TiledGameDataPool& operator=(TiledGameDataPool&& copy) = delete;
        /// [tdbe] Don't move this.
        TiledGameDataPool(TiledGameDataPool&& rcOther) = delete;

      // ----------------------------------------------------
      private:
        /// [tdbe] this marks the end of the used items so we don't have to iterate past it.
        /// Guarantees there are no used items after it (but there may be unused items before it)
        /// It's never cleared unless you clear the whole pool.
        std::atomic<uint32_t> maxUsedIndex{ 0 };
        /// [tdbe] 1 means no split. Splits the pool into "chunks" of fixed element count size.
        uint32_t tileSize = 1u;
        uint32_t tileCount = 0u;
        /// [tdbe] a single large piece of preallocated memory for all tiles and items of this pool.
        T* memoryArena = nullptr;
        /// [tdbe] tileSize * sizeof(T) and also rounded up to a multiple of the cache line size, so every tile start is e.g. 64-byte aligned.
        size_t tileStridedSizeInBytes = 0u;
        
        enum SpotInPool
        {
            FAIL = 0,// depends on context; couldn't get a spot; could be full.
            USED,
            FREE,
            FREE_TO_USED,
            USED_TO_FREE
        };
        /// [tdbe] a Version is a number of how many items were ever created in total in this <see cref="GameDataPool"/>
        /// it is the latest (largest) <see cref="GameDataId.version"/> and ensures the <see cref="GameDataId"/>'s are unique.
        /// [tdbe] note: a newly allocated pool will still have incremental versions across positions e.g. items[0].v == 1, items[1].v == 2 etc. (instead of 0 and 0)
        std::atomic<uint32_t> currentVersion{ 0u };
        /// [tdbe] max size of the array, unless you declare it with a smaller size.
        uint32_t maxPossiblePoolSize = std::numeric_limits<uint32_t>::max();
        /// [tdbe] The frontier tile in the automatic left-to-right scan. The pool (can be fragmented and) can be assigned to manually at any tile 
        /// so it's not a source of truth.
        /// Wraps back to 0 if it hits the end, so the left-to-right sweep can continue seeking for free spots. 
        std::atomic<uint32_t> nextFreshTile{ 0u };
        /// [tdbe] Per-tile stacks of indexes of items that are FREE (the thread-safe source of truth).
        std::vector<std::stack<uint32_t>> freeIndices;
        /// [tdbe] Per tile write-locks.
        std::vector<std::unique_ptr<std::mutex>> tileLocks;
        uint64_t typeUID = 0u;
        /// [tdbe] in case we have multiple pools of the exact same type(s), or if we swap pools of the same type(s)
        uint16_t typeVersion = 0;
        /// [tdbe] index of which "game world" this pool and its items belong to
        int16_t worldIndex = 0;
        std::string topTypeStr = "T";
        /// [tdbe] how many valid (in use) items are there in total.
        std::atomic<uint32_t> validSize{ 0u };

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
            util::DebugLog("[GameDataPool][TryClaimInTile<" + topTypeStr + ">]\t Claimed tile: " + util::ToString(tile) + ", indexInTile: " + util::ToString(myIndexInTile) +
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
                util::DebugLog("[GameDataPool][GetFirstFree<" + topTypeStr + ">]\t This pool is full! tileCount: "+util::ToString(tileCount));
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
                util::DebugError("[GameDataPool][IsIdValidItem<" + topTypeStr + ">]\t ID out of bounds! "+id.PrintGlobalUidToString());
                return false;
            }

            if (id.version == GameDataId::FREE)
            {
                util::DebugLog("[GameDataPool][IsIdValidItem<" + topTypeStr + ">]\t the version of id \"" + id.PrintGlobalUidToString() +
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
}