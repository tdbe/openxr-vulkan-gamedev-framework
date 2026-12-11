
#include "Pipeline.h"
#include "../GameData/GameData.h"

using namespace Game;

CRenderPipeline::CRenderPipeline()
{
  valid = false;
}

void CRenderPipeline::SetPipelineData(const std::string&& vertexShaderFilename,
                                      const std::string&& fragmentShaderFilename,
                                      const PipelineMaterialPayload&& pipelineData)
{
  CRenderPipeline::SetVertShaderName(vertexShaderFilename);
  CRenderPipeline::SetFragShaderName(fragmentShaderFilename);
  this->pipelineData = pipelineData;
  valid = false;
}

void CRenderPipeline::RendererSetup(const Context* context,
                   VkPipelineLayout pipelineLayout,
                   VkRenderPass renderPass,
                   const std::vector<VkVertexInputBindingDescription>& vertexInputBindingDescriptions,
                   const std::vector<VkVertexInputAttributeDescription>& vertexInputAttributeDescriptions)
{
  this->context = context;
  const VkDevice device = context->getVkDevice();
  
  // Load the vertex shader
  VkShaderModule vertexShaderModule;
  if (!util::loadShaderFromFile(device, GetVertShaderName(), vertexShaderModule))
  {
    std::stringstream s;
    s << "Vertex shader \"" << GetVertShaderName() << "\"";
    util::LogError(Error::FileMissing, s.str());
    valid = false;
    return;
  }
  
  // Load the fragment shader
  VkShaderModule fragmentShaderModule;
  if (!util::loadShaderFromFile(device, GetFragShaderName(), fragmentShaderModule))
  {
    std::stringstream s;
    s << "Fragment shader \"" << GetFragShaderName() << "\"";
    util::LogError(Error::FileMissing, s.str());
    valid = false;
    return;
  }
  
  
  VkPipelineShaderStageCreateInfo pipelineShaderStageCreateInfoVertex{
    VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO
  };
  pipelineShaderStageCreateInfoVertex.module = vertexShaderModule;
  pipelineShaderStageCreateInfoVertex.stage = VK_SHADER_STAGE_VERTEX_BIT;
  pipelineShaderStageCreateInfoVertex.pName = "main";

  VkPipelineShaderStageCreateInfo pipelineShaderStageCreateInfoFragment{
    VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO
  };
  pipelineShaderStageCreateInfoFragment.module = fragmentShaderModule;
  pipelineShaderStageCreateInfoFragment.stage = VK_SHADER_STAGE_FRAGMENT_BIT;
  pipelineShaderStageCreateInfoFragment.pName = "main";

  const std::array shaderStages = { pipelineShaderStageCreateInfoVertex, pipelineShaderStageCreateInfoFragment };

  VkPipelineVertexInputStateCreateInfo pipelineVertexInputStateCreateInfo{
    VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO
  };

  pipelineVertexInputStateCreateInfo.vertexBindingDescriptionCount =
    static_cast<uint32_t>(vertexInputBindingDescriptions.size());
  pipelineVertexInputStateCreateInfo.pVertexBindingDescriptions = vertexInputBindingDescriptions.data();
  pipelineVertexInputStateCreateInfo.vertexAttributeDescriptionCount =
    static_cast<uint32_t>(vertexInputAttributeDescriptions.size());
  pipelineVertexInputStateCreateInfo.pVertexAttributeDescriptions = vertexInputAttributeDescriptions.data();

  VkPipelineInputAssemblyStateCreateInfo pipelineInputAssemblyStateCreateInfo{
    VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO
  };
  pipelineInputAssemblyStateCreateInfo.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

  VkPipelineViewportStateCreateInfo pipelineViewportStateCreateInfo{
    VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO
  };
  pipelineViewportStateCreateInfo.viewportCount = 1u;
  pipelineViewportStateCreateInfo.scissorCount = 1u;

  VkPipelineRasterizationStateCreateInfo pipelineRasterizationStateCreateInfo{
    VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO
  };
  pipelineRasterizationStateCreateInfo.polygonMode = VK_POLYGON_MODE_FILL;
  pipelineRasterizationStateCreateInfo.lineWidth = 1.0f;
  pipelineRasterizationStateCreateInfo.cullMode = pipelineData.cullMode;

  VkPipelineMultisampleStateCreateInfo pipelineMultisampleStateCreateInfo{
    VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO
  };
  pipelineMultisampleStateCreateInfo.rasterizationSamples = context->getMultisampleCount();

  VkPipelineColorBlendStateCreateInfo pipelineColorBlendStateCreateInfo{
    VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO
  };
  VkPipelineColorBlendAttachmentState pipelineColorBlendAttachmentState{};
  pipelineColorBlendAttachmentState.colorWriteMask =
    VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
  pipelineColorBlendAttachmentState.blendEnable = pipelineData.blendEnable;
  pipelineColorBlendAttachmentState.srcColorBlendFactor = pipelineData.srcColorBlendFactor;
  pipelineColorBlendAttachmentState.dstColorBlendFactor = pipelineData.dstColorBlendFactor;
  pipelineColorBlendAttachmentState.colorBlendOp = pipelineData.colorBlendOp;
  pipelineColorBlendAttachmentState.srcAlphaBlendFactor = pipelineData.srcAlphaBlendFactor;
  pipelineColorBlendAttachmentState.dstAlphaBlendFactor = pipelineData.dstAlphaBlendFactor;
  pipelineColorBlendAttachmentState.alphaBlendOp = pipelineData.alphaBlendOp;

  pipelineColorBlendStateCreateInfo.attachmentCount = 1;
  pipelineColorBlendStateCreateInfo.pAttachments = &pipelineColorBlendAttachmentState;

  VkPipelineDynamicStateCreateInfo pipelineDynamicStateCreateInfo{
    VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO
  };
  constexpr std::array dynamicStates = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
  pipelineDynamicStateCreateInfo.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size());
  pipelineDynamicStateCreateInfo.pDynamicStates = dynamicStates.data();

  VkPipelineDepthStencilStateCreateInfo pipelineDepthStencilStateCreateInfo{
    VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO
  };
  pipelineDepthStencilStateCreateInfo.depthTestEnable = pipelineData.depthTestEnable;
  pipelineDepthStencilStateCreateInfo.depthWriteEnable = pipelineData.depthWriteEnable;
  pipelineDepthStencilStateCreateInfo.depthCompareOp = pipelineData.depthCompareOp;


  VkGraphicsPipelineCreateInfo graphicsPipelineCreateInfo{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
  graphicsPipelineCreateInfo.layout = pipelineLayout;
  graphicsPipelineCreateInfo.stageCount = static_cast<uint32_t>(shaderStages.size());
  graphicsPipelineCreateInfo.pStages = shaderStages.data();
  graphicsPipelineCreateInfo.pVertexInputState = &pipelineVertexInputStateCreateInfo;
  graphicsPipelineCreateInfo.pInputAssemblyState = &pipelineInputAssemblyStateCreateInfo;
  graphicsPipelineCreateInfo.pViewportState = &pipelineViewportStateCreateInfo;
  graphicsPipelineCreateInfo.pRasterizationState = &pipelineRasterizationStateCreateInfo;
  graphicsPipelineCreateInfo.pMultisampleState = &pipelineMultisampleStateCreateInfo;
  graphicsPipelineCreateInfo.pColorBlendState = &pipelineColorBlendStateCreateInfo;
  graphicsPipelineCreateInfo.pDynamicState = &pipelineDynamicStateCreateInfo;
  graphicsPipelineCreateInfo.pDepthStencilState = &pipelineDepthStencilStateCreateInfo;
  graphicsPipelineCreateInfo.renderPass = renderPass;
  if (vkCreateGraphicsPipelines(device, nullptr, 1u, &graphicsPipelineCreateInfo, nullptr, &vkPipeline) != VK_SUCCESS)
  {
    util::LogError(Error::GenericVulkan);
    valid = false;
    return;
  }

  // These shader modules can now be destroyed
  vkDestroyShaderModule(device, vertexShaderModule, nullptr);
  vkDestroyShaderModule(device, fragmentShaderModule, nullptr);
  valid = true;
}

CRenderPipeline::~CRenderPipeline()
{
  const VkDevice device = context->getVkDevice();
  if (device && vkPipeline)
  {
    vkDestroyPipeline(device, vkPipeline, nullptr);
  }
}

/// [tdbe] khronos: Once bound, a pipeline binding affects subsequent commands that interact with the given pipeline type in the command buffer until a different pipeline of the same type is bound to the bind point, or until the pipeline bind point is disturbed by binding a shader object
void CRenderPipeline::bindPipeline(VkCommandBuffer commandBuffer) const
{
  vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, vkPipeline);
}

bool CRenderPipeline::IsValid() const
{
  return valid;
}

const size_t CRenderPipeline::GetVertShaderHashedName() const{
  return vertShaderHashedName;
}

const size_t CRenderPipeline::GetFragShaderHashedName() const{
  return fragShaderHashedName;
}

const PipelineMaterialPayload& CRenderPipeline::GetPipelineMaterialData() const{
  return pipelineData;
}

const std::string& CRenderPipeline::GetVertShaderName() const
{
    return GameData::Instance().shaderHashedPathNames.left.at(vertShaderHashedName);
}

const std::string& CRenderPipeline::GetFragShaderName() const
{
    return GameData::Instance().shaderHashedPathNames.left.at(fragShaderHashedName);
}

void CRenderPipeline::SetVertShaderName(std::string newVertShader)
{
    if(valid){
        util::DebugError("[CRenderPipeline]["+ id.PrintGlobalUidToString() +"][" +
                                            ">][SetVertShaderName]["+newVertShader+"]\t You're not allowed to change a material's shader (and pipeline) during play time / after the Render process has started.");
    }
    else{
        size_t hash = std::hash<std::string>()(newVertShader);
        vertShaderHashedName = hash;
        auto itr = GameData::Instance().shaderHashedPathNames.left.find(hash);
        if (itr != GameData::Instance().shaderHashedPathNames.left.end()) 
        {
            GameData::Instance().shaderHashedPathNames.left.replace_data(itr, newVertShader);
        } 
        else 
        {
            auto [itr, inserted] = GameData::Instance().shaderHashedPathNames.insert({hash, newVertShader});
        }
    }
}

void CRenderPipeline::SetFragShaderName(std::string newFragShader)
{
    if(valid){
        util::DebugError("[CMaterial]["+ id.PrintGlobalUidToString() +"][" +
                                            ">][SetFragShaderName]["+newFragShader+"]\t You're not allowed to change a material's shader (and pipeline) during play time / after the Render process has started.");
    }
    else{
        size_t hash = std::hash<std::string>()(newFragShader);
        fragShaderHashedName = hash;
        auto itr = GameData::Instance().shaderHashedPathNames.left.find(hash);
        if (itr != GameData::Instance().shaderHashedPathNames.left.end()) 
        {
            GameData::Instance().shaderHashedPathNames.left.replace_data(itr, newFragShader);
        } 
        else 
        {
            auto [itr, inserted] = GameData::Instance().shaderHashedPathNames.insert({hash, newFragShader});
        }
    }
}

void CRenderPipeline::RemoveMaterialFromPipeline(Game::GameDataId::ID matId)
{
  for (size_t i = 0u; i < materialIdsUsingThisPipeline.size(); i++)
  {
    if (materialIdsUsingThisPipeline[i].Equals(matId))
    {
      materialIdsUsingThisPipeline.erase(materialIdsUsingThisPipeline.begin() + i);
      break;
    }
  }
  if(materialIdsUsingThisPipeline.size() == 0)
    id.Clear();
}

void CRenderPipeline::RemoveMaterialIdsFromPipeline()
{
  materialIdsUsingThisPipeline.clear();
}

void CRenderPipeline::AddMaterialToPipeline(Game::GameDataId::ID matId)
{
  if (matId.IsCleared())
        std::throw_with_nested(std::exception(
            ("[CRenderPipeline][AddMaterialToPipeline]\t You're trying to add a matId which is invalid (cleared): " +
            matId.PrintGlobalUidToString() + " to Game Component: " + id.PrintGlobalUidToString() + ".")
                .c_str()));

    for (size_t i = 0u; i < materialIdsUsingThisPipeline.size(); i++)
    {
        if (materialIdsUsingThisPipeline[i].Equals(matId))
        {
            materialIdsUsingThisPipeline[i] = matId;
            return;
        }
    }
    materialIdsUsingThisPipeline.emplace_back(matId);
}

