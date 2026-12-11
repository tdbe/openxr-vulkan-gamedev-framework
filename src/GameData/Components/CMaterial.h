#pragma once
#include "GameComponent.h"
#include "../GameDataId.h"
#include "../../OpenXrAndVulkan/Pipeline.h"

namespace Game
{
    /// [tdbe] Shared Component. Default CMaterial struct. Can either treat as "uber material" data, or can make multiple versions of this.
    /// When you create different "copies" of the same material (e.g. same shader & blending but different uniform properties (color etc)), 
    /// please create them together (next to each other in the <see cref="TiledGameDataPool<CMaterial>"/>) so that the renderer can batch them (update them on the gpu without switching pipelines).
    /// You can take advantage of tiles/chunks in the pool to group them.
    /// If you add a new material at runtime, you must bind it to an already existing pipeline. But the pipelins is also set up via here <see cref="SetPipelineData"/>.
    struct CMaterial : public GameComponent
    {
      public:        
        /// [tdbe] Find or create the <see cref="CRenderPipeline"/> with the data you provide here.
        /// Note: Drawcalls are batched in this order: by RenderQueue, by Pipeline, by Material, by Mesh.
        /// The renderer uses the Pipelines to load the shader from file and load the blends, writes, cull modes, VkRect2D scissor etc to the GPU.
        /// You normally only set this once per material.
        void SetPipelineData(uint16_t renderQueueID, const std::string&& newVertShader, const std::string&& newFragShader,
                            const PipelineMaterialPayload&& pipelineMaterialPayload);
        
        void SetVisible(bool isVisible)
        {
            this->isVisible = isVisible;
        };

        bool IsVisible() const
        {
            return id.version != GameComponent::FREE && isVisible;
        };

        virtual const std::span<GameDataId::ID> GetOwnerIDs() override
        {
            return std::span<GameDataId::ID>(owners);
        };
        virtual size_t CountValidOwners() const override;
        virtual void AddOwnerId(GameDataId::ID owner) override;
        virtual void ClearOwnerId(GameDataId::ID owner) override;
        virtual void ClearOwnerIds() override;

        /// [tdbe] ECS Note: this can and will be called from within a thread. (the thread running on this item's chunk)
        /// so for every unsafe operation (modifying dependencies external to this compinent), queue a ECB command!
        virtual void NotifyItemCleared(bool unsafe = false, bool clearDataLoadedFromStorage = false) override
        {
            #ifdef DEBUG_VERBOSE
            if(!unsafe)
                util::DebugLog("[Component][CMaterial]\t clearing this item: " + this->id.PrintGlobalUidToString());
            #endif
            GameComponent::NotifyItemCleared(unsafe, clearDataLoadedFromStorage);
            dynamicUniformData = {};
            isVisible = true; // [tdbe] don't worry, items with empty versions don't get rendered
        };

        /// [tdbe] this is just a wrapper for scriptable <see cref="GameData"/> it shouldn't be here but people are used to it here.
        void SetName(std::string name);

        /// [tdbe] this is just a wrapper for scriptable <see cref="GameData"/> it shouldn't be here but people are used to it here.
        std::string GetName() const;

        /// [tdbe] You shouldn't call this constructor directly, instead use <see cref="TiledGameDataPool::GetFreeItem"/> or <see cref="TiledGameDataPoolsGroup::GetFreeItem"/> or <see cref="TiledGameDataPoolsTable::GetFreeItem"/>
        /// See <see cref="GameData::LoadGameWorlds"/>. And remember to add it to some <see cref="GameEntity"/> or <see cref="GameEntityObject"/>.
        CMaterial(GameDataId::ID id = {}, GameDataId::ID owner = {}) : GameComponent(id, owner)
        {
        };
        ~CMaterial() {};

    public:
        DynamicMaterialUniformData dynamicUniformData = {};
        
        /// [tdbe] gl_InstanceIndex in the shader.
        /// [tdbe] memory layout: deliberately here; pipelineData is 44 bytes so there's a free 4-byte padding hole right after it,
        /// filling it shrinks CMaterial from 256 to 248 bytes (the <see cref="owners"/> vector needs 8-byte alignment).
        uint32_t instanceCount = 1u;
        
    private:
        /// [tdbe] Shared Component owners. (the base class only stores one inline owner)
        /// At some stage of the frame, owners can expire, and this must be updated, <see cref="ClearOwnerId"/>, <see cref="NotifyItemCleared"/>.
        std::vector<GameDataId::ID> owners;
    
        GameDataId::ID pipelineID;
    
    public:
        /// [tdbe] starting value of gl_InstanceIndex in the shader
        uint32_t firstInstance = 0u;
        
    private:    
        /// [tdbe] whether or not it will be rendered.
        bool isVisible = true;
    };
}