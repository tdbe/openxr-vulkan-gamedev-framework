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

        DynamicMaterialUniformData dynamicUniformData = {};
        
        /// [tdbe] gl_InstanceIndex in the shader
        uint32_t instanceCount = 1u;
        /// [tdbe] starting value of gl_InstanceIndex in the shader
        uint32_t firstInstance = 0u;
        
        /// [tdbe] Cannot be changed after the <see cref="Renderer"/> process is started.
        /// So define how your material is blended, culled etc, before the game starts, before we create the <see cref="Renderer"/>.
        PipelineMaterialPayload pipelineData = {};
        
        const std::string GetVertShaderName() const;
        const std::string GetFragShaderName() const;
        void SetVertShaderName(std::string newVertShader);
        void SetFragShaderName(std::string newFragShader);
        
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

        std::vector<GameEntity*> GetOwners() const
        {
            const std::vector<GameDataId::ID>& ownerIDs = GetOwnerIDs();
            std::vector<GameEntity*> foundVec;
            foundVec.reserve(ownerIDs.size());
            for (GameDataId::ID entId : ownerIDs)
            {
                auto comp = GameData::Instance().GetEntity(entId);
                foundVec.emplace_back(comp);
            }
            return foundVec;
        };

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
            vertShaderName = "shaders/Diffuse.vert.spv";
            fragShaderName = "shaders/Diffuse.frag.spv";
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

      private:
        bool isVisible = true; // [tdbe] whether or not it will be rendered.
        
        // [tdbe] if you change any of the shaders, the renderer creates a new pipeline with the shaders when the <see cref="Renderer"/> process starts
        std::string vertShaderName = "shaders/Diffuse.vert.spv";
        std::string fragShaderName = "shaders/Diffuse.frag.spv";

        /// [tdbe] Cannot be changed after the <see cref="Renderer"/> process gets started. 
        /// Wraps a <see cref="vkPipeline"/>; 
        /// A pipeline can be and is shared between materials which use the same shader / blend modes etc.
        Pipeline* pipeline = nullptr;
    };
}