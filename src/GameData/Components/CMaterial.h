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
    /// If you add a new material at runtime, you must use an already existing pipeline.
    /// (to batch materials with out of order pipelines we'd need to create a buffer per pipeline or run a query to sort per pipeline)
    struct CMaterial : public GameComponent
    {
      public:
        static inline const std::string DEFAULT_VERT_SHADER_NAME = "shaders/Diffuse.vert.spv";
        static inline const std::string DEFAULT_FRAG_SHADER_NAME = "shaders/Diffuse.frag.spv";
        
        const std::string& GetVertShaderName() const;
        const std::string& GetFragShaderName() const;
        /// [tdbe] <see cref="GameData::shaderHashedPathNames"/>
        void SetVertShaderName(std::string newVertShader);
        /// [tdbe] <see cref="GameData::shaderHashedPathNames"/>
        void SetFragShaderName(std::string newFragShader);
        const size_t GetVertShaderHashedName();
        const size_t GetFragShaderHashedName();
        
        Pipeline* GetPipeline();
        void SetPipeline(Pipeline* pipeline);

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
            vertShaderHashedName = GameData::Instance().shaderHashedPathNames.right.at(DEFAULT_VERT_SHADER_NAME);
            fragShaderHashedName = GameData::Instance().shaderHashedPathNames.right.at(DEFAULT_FRAG_SHADER_NAME);
            pipelineData = {};
            pipeline = nullptr;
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
        
        /// [tdbe] Cannot be changed after the <see cref="Renderer"/> process is started. 
        /// So define how your material is blended, culled etc, before the game starts, before we create the <see cref="Renderer"/>.
        PipelineMaterialPayload pipelineData = {};
        
        /// [tdbe] gl_InstanceIndex in the shader.
        /// [tdbe] memory layout: deliberately here; pipelineData is 44 bytes so there's a free 4-byte padding hole right after it,
        /// filling it shrinks CMaterial from 256 to 248 bytes (the <see cref="owners"/> vector needs 8-byte alignment).
        uint32_t instanceCount = 1u;
        
    private:
        /// [tdbe] Shared Component owners. (the base class only stores one inline owner)
        /// At some stage of the frame, owners can expire, and this must be updated, <see cref="ClearOwnerId"/>, <see cref="NotifyItemCleared"/>.
        std::vector<GameDataId::ID> owners;
    
        /// [tdbe] Cannot be changed after the <see cref="Renderer"/> process gets started. 
        /// Wraps a <see cref="vkPipeline"/>; 
        /// A pipeline can be and is shared between materials which use the same shader / blend modes etc.
        Pipeline* pipeline = nullptr;
        
        // [tdbe] if you change any of the shaders, the renderer creates a new pipeline with the shaders when the <see cref="Renderer"/> process starts
        // [tdbe] <see cref="GameData::shaderHashedPathNames"/>
        size_t vertShaderHashedName;
        size_t fragShaderHashedName;
        
    public:
        /// [tdbe] starting value of gl_InstanceIndex in the shader
        uint32_t firstInstance = 0u;
        
    private:    
        /// [tdbe] whether or not it will be rendered.
        bool isVisible = true;
    };
}