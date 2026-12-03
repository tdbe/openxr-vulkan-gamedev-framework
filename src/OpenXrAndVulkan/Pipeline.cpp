
#include "Pipeline.h"

Pipeline::Pipeline(const Context* context,
                   VkPipelineLayout pipelineLayout,
                   VkRenderPass renderPass,
                   const std::string& vertexFilename,
                   const std::string& fragmentFilename,
                   const std::vector<VkVertexInputBindingDescription>& vertexInputBindingDescriptions,
                   const std::vector<VkVertexInputAttributeDescription>& vertexInputAttributeDescriptions,
                   const PipelineMaterialPayload& pipelineData
                   ) : context(context), pipelineData(pipelineData)
{
  const VkDevice device = context->getVkDevice();

  this->pipelineData = pipelineData;
  vertShaderName = vertexFilename;
  fragShaderName = fragmentFilename;
  vertShaderHashedName = std::hash<std::string>()(vertShaderName);
  fragShaderHashedName = std::hash<std::string>()(fragShaderName);

  // Load the vertex shader
  VkShaderModule vertexShaderModule;
  if (!util::loadShaderFromFile(device, vertexFilename, vertexShaderModule))
  {
    std::stringstream s;
    s << "Vertex shader \"" << vertexFilename << "\"";
    util::LogError(Error::FileMissing, s.str());
    valid = false;
    return;
  }

  // Load the fragment shader
  VkShaderModule fragmentShaderModule;
  if (!util::loadShaderFromFile(device, fragmentFilename, fragmentShaderModule))
  {
    std::stringstream s;
    s << "Fragment shader \"" << fragmentFilename << "\"";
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

Pipeline::~Pipeline()
{
  const VkDevice device = context->getVkDevice();
  if (device && vkPipeline)
  {
    vkDestroyPipeline(device, vkPipeline, nullptr);
  }
}

/// [tdbe] khronos: Once bound, a pipeline binding affects subsequent commands that interact with the given pipeline type in the command buffer until a different pipeline of the same type is bound to the bind point, or until the pipeline bind point is disturbed by binding a shader object
void Pipeline::bindPipeline(VkCommandBuffer commandBuffer) const
{
  vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, vkPipeline);
}

bool Pipeline::IsValid() const
{
  return valid;
}

const std::string Pipeline::GetVertShaderName() const{
  return vertShaderName;
}

const std::string Pipeline::GetFragShaderName() const{
  return fragShaderName;
}

const size_t Pipeline::GetVertShaderHashedName() const{
  return vertShaderHashedName;
}

const size_t Pipeline::GetFragShaderHashedName() const{
  return fragShaderHashedName;
}

const PipelineMaterialPayload& Pipeline::GetPipelineMaterialData() const{
  return pipelineData;
}