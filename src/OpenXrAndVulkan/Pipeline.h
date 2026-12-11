#pragma once
#include <vulkan/vulkan.h>

#include <array>
#include <sstream>
#include <string>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>

#include "../Utils/Util.h"

#include "Context.h"

#include "../GameData/Components/GameComponent.h"
#include "../GameData/GameDataId.h"

class Context;

/// [tdbe] vertex and fragment shader dynamic uniform properties to bind to per model or per-material.
/// properties need to be copied to <see cerf="DynamicMaterialVertexData"/> or <see cerf="dynamicMaterialFragmentData"/>
struct DynamicMaterialUniformData
{
    /// [tdbe] per material color
    glm::vec4 colorMultiplier = glm::vec4(1.0f);
    /// [tdbe] allocation for various flags for hacks and triggers sent to the shaders
    glm::vec4 perMaterialVertexFlags = glm::vec4(1.0f);
    /// [tdbe] x: metallic, y: roughness, z: todo: clearcoat, w: procedural color flag & intensity
    glm::vec4 brdfData = glm::vec4(0.5f);
    glm::vec4 ior = glm::vec4(9.16095e-12f, 1.81225e-12f, 0.0024589f, 1.0f); // [tdbe] gold paint index of refraction
                                                                             /// [tdbe] hax
    glm::vec4 perMaterialFragmentFlags = glm::vec4(1.0f);
};

// [tdbe] pipeline configurations for this material. This pipeline "material data" can be shared by more than one
// non-unique materials
struct PipelineMaterialPayload
{
    VkBool32 blendEnable = VK_FALSE;
    VkBlendFactor srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    VkBlendFactor dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    VkBlendOp colorBlendOp = VK_BLEND_OP_ADD;
    VkBlendFactor srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    VkBlendFactor dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    VkBlendOp alphaBlendOp = VK_BLEND_OP_ADD;
    VkCullModeFlagBits cullMode = VkCullModeFlagBits::VK_CULL_MODE_BACK_BIT;
    VkBool32 depthTestEnable = VK_TRUE;
    VkBool32 depthWriteEnable = VK_TRUE;
    VkCompareOp depthCompareOp = VK_COMPARE_OP_LESS;
    bool operator==(const PipelineMaterialPayload& other) const
    {
        return (blendEnable == other.blendEnable) && (srcColorBlendFactor == other.srcColorBlendFactor) &&
               (dstColorBlendFactor == other.dstColorBlendFactor) && (colorBlendOp == other.colorBlendOp) &&
               (srcAlphaBlendFactor == other.srcAlphaBlendFactor) &&
               (dstAlphaBlendFactor == other.dstAlphaBlendFactor) && (alphaBlendOp == other.alphaBlendOp) &&
               (cullMode == other.cullMode) && (depthTestEnable == other.depthTestEnable) &&
               (depthWriteEnable == other.depthWriteEnable) && (depthCompareOp == other.depthCompareOp);
    }
};

namespace Game
{
/*
 * The pipeline class wraps a Vulkan vkPipeline for convenience. It describes the rendering technique to use, including
 * shaders, culling, scissoring (renderable area, similar to viewport (but changing the scissor VkRect2D won't affect
 * coordinates), and other aspects.
 */
class CRenderPipeline final : public GameComponent
{
  public:
    // [tdbe] default-constructed it doesn't do anything except be a component,
    // it also requires data form user-facing material setup stage,
    // and also from the renderer context setup
    CRenderPipeline();
    ~CRenderPipeline();
    void SetPipelineData(const std::string&& vertexShaderFilename,
                        const std::string&& fragmentShaderFilename,
                        const PipelineMaterialPayload&& pipelineData);
    void RendererSetup(const Context* context,
                        VkPipelineLayout pipelineLayout,
                        VkRenderPass renderPass,
                        const std::vector<VkVertexInputBindingDescription>& vertexInputBindingDescriptions,
                        const std::vector<VkVertexInputAttributeDescription>& vertexInputAttributeDescriptions);

    const std::string& GetVertShaderName() const;
    const std::string& GetFragShaderName() const;
    const size_t GetVertShaderHashedName() const;
    const size_t GetFragShaderHashedName() const;
    /// [tdbe] this pipeline no longer has this material under it. If after removing it the 
    /// <see cref="materialIdsUsingThisPipeline"/> becomes empty, we also mark this pipeline as Clear / empty / free / unused.
    void RemoveMaterialFromPipeline(Game::GameDataId::ID matId);
    /// [tdbe] Note: removing a pipeline is only realle done and needed from <see cref="CMaterial::SetPipelineData"/> 
    void RemoveMaterialIdsFromPipeline();
    /// [tdbe] mark that (meshes using) this material needs to be rendered when the <see cref="Renderer"/> drawcalls reach this pipeline.
    void AddMaterialToPipeline(Game::GameDataId::ID matId);
    const std::vector<GameDataId::ID>& GetMaterialIdsUsingThisPipeline(){
        return materialIdsUsingThisPipeline;
    }
    
    void bindPipeline(VkCommandBuffer commandBuffer) const;
    /// [tdbe] this refers to the Vulkan backend, not whether this component is valid e.g. version cleared or not
    bool IsValid() const;

    const PipelineMaterialPayload& GetPipelineMaterialData() const;

  private:
    std::vector<GameDataId::ID> materialIdsUsingThisPipeline;
    PipelineMaterialPayload pipelineData;
    size_t vertShaderHashedName;
    size_t fragShaderHashedName;
    VkPipeline vkPipeline = nullptr;
    const Context* context = nullptr;
    bool valid = false;

    /// [tdbe] <see cref="GameData::shaderHashedPathNames"/>
    void SetVertShaderName(std::string newVertShader);
    /// [tdbe] <see cref="GameData::shaderHashedPathNames"/>
    void SetFragShaderName(std::string newFragShader);
};
}