
#include "RenderProcess.h"
#include "Renderer.h"

RenderProcess::RenderProcess(const Context* context,
                             VkCommandPool commandPool,
                             VkDescriptorPool descriptorPool,
                             const std::array<VkDescriptorSetLayout, 3u>& descriptorSetLayouts)
: context(context), commandPool(commandPool), descriptorPool(descriptorPool), descriptorSetLayouts(descriptorSetLayouts)
{
    //UpdateRenderProcess();
}

/// [tdbe] this is for mapping memory buffers to the gpu, so the strategy is similar to our e.g. <see cref="TiledGameDataPool"/>
/// in the sense that we allocate for e.g. max possible renderable object count in our game, and we'll do actual
/// draw calls in the renderer, only for the game objects we actually have available.
/// It would be very weird to try to allocate these more than once, unless you run a game where you don't know from the start 
/// all the assets you'll need, or it's so big that you run out of gpu memory for uniform data and want to swap worlds etc.
/// Note: after the game starts rendering you need to wait out the busy fences of both frames in flight or vkDeviceWaitIdle if you want to re-set these buffers.
void RenderProcess::AllocateDescriptorSetsUniformBuffers(size_t maxGameObjectCount, size_t maxMaterialCount)
{
    dynamicTransformData.resize(maxGameObjectCount);
    dynamicMaterialVertexData.resize(maxMaterialCount);
    dynamicMaterialFragmentData.resize(maxMaterialCount);

    // [tdbe] Note: the uniform data is in the header file

    const VkDevice device = context->getVkDevice();
    // [tdbe] Note: do not mark as invalid in the destructor. "not valid" means something undexpected or an interruption happened and the state is not vulkan state compatible.
    if (valid)
    {
        vkFreeDescriptorSets(device, descriptorPool, static_cast<uint32_t>(descriptorSets.size()), descriptorSets.data());
        // [tdbe] noticed the `const` in the const VkDescriptorSet *pDescriptorSets parameter ^?
        // vkFreeDescriptorSets invalidates the descriptor sets in the pool but we need to set VkDescriptorSet array to VK_NULL_HANDLE 
        descriptorSets.fill(VK_NULL_HANDLE);
        ClearUniformBuffer();
        vkDestroyFence(device, busyFence, nullptr);
        vkDestroySemaphore(device, presentableSemaphore, nullptr);
        vkDestroySemaphore(device, drawableSemaphore, nullptr);
        vkFreeCommandBuffers(device, commandPool, 1u, &commandBuffer);
    }
    valid = false;

    // Allocate a command buffer
    VkCommandBufferAllocateInfo commandBufferAllocateInfo{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
    commandBufferAllocateInfo.commandPool = commandPool;
    commandBufferAllocateInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    commandBufferAllocateInfo.commandBufferCount = 1u;
    if (vkAllocateCommandBuffers(device, &commandBufferAllocateInfo, &commandBuffer) != VK_SUCCESS)
    {
        util::DebugError("[RenderProcess] can't vkAllocateCommandBuffers!");
        valid = false;
        return;
    }

#ifdef DEBUG
    if (context->setDebugObjectName(reinterpret_cast<uint64_t>(commandBuffer), VK_OBJECT_TYPE_COMMAND_BUFFER,
                                    "OXR_VK_X Command Buffer") != VK_SUCCESS)
    {
        util::DebugError("[RenderProcess] can't setDebugObjectName!");
        valid = false;
        return;
    }
#endif

    // Create semaphores
    // [tdbe] in Vulkan, semaphores synchronize pending work queues on the GPU side only, GPU-GPU.
    // Used to wait and sync the access to the gpu memory (uniform) buffer
    VkSemaphoreCreateInfo semaphoreCreateInfo{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
    if (vkCreateSemaphore(device, &semaphoreCreateInfo, nullptr, &drawableSemaphore) != VK_SUCCESS)
    {
        util::DebugError("[RenderProcess] can't vkCreateSemaphore drawable!");
        valid = false;
        return;
    }

    if (vkCreateSemaphore(device, &semaphoreCreateInfo, nullptr, &presentableSemaphore) != VK_SUCCESS)
    {
        util::DebugError("[RenderProcess] can't vkCreateSemaphore presentable!");
        valid = false;
        return;
    }

    // Create a fence
    // [tdbe] VKFences are like the vulkan semaphores but for GPU -> CPU synchronization instead of GPU-GPU
    // Similarly, use a fence to wait for the current frame to pass before e.g. updating its (uniform) buffer.
    VkFenceCreateInfo fenceCreateInfo{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    fenceCreateInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT; // Make sure the fence starts off signaled
    if (vkCreateFence(device, &fenceCreateInfo, nullptr, &busyFence) != VK_SUCCESS)
    {
        util::DebugError("[RenderProcess] can't vkCreateFencevkCreateFence!");
        valid = false;
        return;
    }

    const VkDeviceSize uniformBufferOffsetAlignment = context->getUniformBufferOffsetAlignment();

    // Partition the uniform buffer data.
    // [tdbe] address each block by offset+ align(sizeof(current buffer), <see cref="Context::uniformBufferOffsetAlignment"/>)
    std::array<VkDescriptorBufferInfo, 6u> descriptorBufferInfos;
    
    descriptorBufferInfos.at(0u).offset = 0u;
    descriptorBufferInfos.at(0u).range = sizeof(PerFrameVertexData);

    descriptorBufferInfos.at(1u).offset = descriptorBufferInfos.at(0u).offset +
                                          util::align(descriptorBufferInfos.at(0u).range, uniformBufferOffsetAlignment);
    descriptorBufferInfos.at(1u).range = sizeof(PerFrameFragmentData);

    descriptorBufferInfos.at(2u).offset = descriptorBufferInfos.at(1u).offset +
                                          util::align(descriptorBufferInfos.at(1u).range, uniformBufferOffsetAlignment);
    descriptorBufferInfos.at(2u).range = sizeof(LightsUniformData);

    descriptorBufferInfos.at(3u).offset = descriptorBufferInfos.at(2u).offset +
                                          util::align(descriptorBufferInfos.at(2u).range, uniformBufferOffsetAlignment);
    descriptorBufferInfos.at(3u).range = sizeof(DynamicMaterialVertexData);

    descriptorBufferInfos.at(4u).offset =
        descriptorBufferInfos.at(3u).offset +
        util::align(descriptorBufferInfos.at(3u).range, uniformBufferOffsetAlignment) *
            static_cast<VkDeviceSize>(maxMaterialCount); // [tdbe] notice the dynamic material count here. We add the size of the previous range above
    descriptorBufferInfos.at(4u).range = sizeof(DynamicMaterialFragmentData);

    descriptorBufferInfos.at(5u).offset =
        descriptorBufferInfos.at(4u).offset +
        util::align(descriptorBufferInfos.at(4u).range, uniformBufferOffsetAlignment) *
            static_cast<VkDeviceSize>(maxMaterialCount); // [tdbe] again, this is also the size of the previous range above
    descriptorBufferInfos.at(5u).range = sizeof(DynamicTransformData);

    // Create an empty uniform buffer
    const VkDeviceSize uniformBufferSize =
        descriptorBufferInfos.at(5u).offset +
        util::align(descriptorBufferInfos.at(5u).range, uniformBufferOffsetAlignment) *
            static_cast<VkDeviceSize>(maxGameObjectCount);
    util::DebugLog("[RenderProcess][framesInFlight: " + util::ToString(Renderer::framesInFlight) +
                   "] " +
                   "Binded (bound) Descriptor Sets: total size for vertex & fragment data "
                   "(the per-frame, lights, per-material and per-transform data)\n\taka uniformBufferSize: " +
                   util::ToString(uniformBufferSize) + ";\n" +
                   "\tsizeof(PerFrameVertexData): " + util::ToString(sizeof(PerFrameVertexData)) + ";\n" +
                   "\tsizeof(PerFrameFragmentData): " + util::ToString(sizeof(PerFrameFragmentData)) + ";\n" +
                   "\tsizeof(LightsUniformData): " + util::ToString(sizeof(LightsUniformData)) + ";\n" +
                   "\tsizeof(DynamicMaterialVertexData): " + util::ToString(sizeof(DynamicMaterialVertexData)) + ";\n" +
                   "\tsizeof(DynamicMaterialFragmentData): " + util::ToString(sizeof(DynamicMaterialFragmentData)) + ";\n" +
                   "\tsizeof(DynamicTransformData): " + util::ToString(sizeof(DynamicTransformData)) +
                   ";\n" + "\tgameObjectCount: " + util::ToString(maxGameObjectCount) +
                   ";\n" + "\tmaterialCount: " + util::ToString(maxMaterialCount) + ";");
    
    uniformBuffer =
        new DataBuffer(context, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                       VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, uniformBufferSize);
    if (!uniformBuffer->IsValid())
    {
        util::DebugError("[RenderProcess] can't vkCreateFencevkCreateFence!");
        valid = false;
        return;
    }

    // Map the uniform buffer memory
    uniformBufferMemory = uniformBuffer->map();
    if (!uniformBufferMemory)
    {
        util::DebugError("[RenderProcess] can't map the uniform buffer memory!");
        valid = false;
        return;
    }

    // [tdbe] Allocate one descriptor set per pipeline-layout set (per-frame, per-material, per-transform)
    VkDescriptorSetAllocateInfo descriptorSetAllocateInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    descriptorSetAllocateInfo.descriptorPool = descriptorPool;
    descriptorSetAllocateInfo.descriptorSetCount = static_cast<uint32_t>(descriptorSets.size());
    descriptorSetAllocateInfo.pSetLayouts = descriptorSetLayouts.data();
    const VkResult result = vkAllocateDescriptorSets(device, &descriptorSetAllocateInfo, descriptorSets.data());
    if (result != VK_SUCCESS)
    {
        util::DebugError("[RenderProcess] can't vkAllocateDescriptorSets! result: "+ util::ToString((int)result));
        valid = false;
        return;
    }

    // Associate the uniform buffer with each descriptor buffer info
    for (VkDescriptorBufferInfo& descriptorBufferInfo : descriptorBufferInfos)
    {
        descriptorBufferInfo.buffer = uniformBuffer->getBuffer();
    }

    // [tdbe] TODO: for texture support we need to add combinedImageSampler descriptors to the per-material set (textures can't use dynamic offsets).

    // Update the descriptor sets:
    // set 0: bindings 0,1,2: PerFrameVertex, PerFrameFragment, LightsUniformData. Static uniform buffer objects.
    // set 1: bindings 0,1  : DynamicMaterialVertexData, DynamicMaterialFragmentData. Dynamic uniform buffer objects offset by a game-global flat <see cref="CMaterial"/> index.
    // set 2: binding 0     : DynamicTransformData. Offset by a cross-world game-global flat <see cref="CTransform"/> index.
    struct WriteSpec { uint32_t setIndex; uint32_t binding; VkDescriptorType type; uint32_t bufferInfoIndex; };
    constexpr std::array<WriteSpec, 6u> writeSpecs{{
        {DESC_SET_PER_FRAME, 0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0u},
        {DESC_SET_PER_FRAME, 1u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1u},
        {DESC_SET_PER_FRAME, 2u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2u},
        {DESC_SET_MATERIAL, 0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 3u},
        {DESC_SET_MATERIAL, 1u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 4u},
        {DESC_SET_TRANSFORM, 0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 5u}}};

    std::array<VkWriteDescriptorSet, writeSpecs.size()> writeDescriptorSets;
    for (size_t i = 0u; i < writeSpecs.size(); i++)
    {
        const WriteSpec& spec = writeSpecs.at(i);
        VkWriteDescriptorSet& writeDescriptorSet = writeDescriptorSets.at(i);
        writeDescriptorSet.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writeDescriptorSet.pNext = nullptr;
        writeDescriptorSet.dstSet = descriptorSets.at(spec.setIndex);
        writeDescriptorSet.dstBinding = spec.binding;
        writeDescriptorSet.dstArrayElement = 0u;
        writeDescriptorSet.descriptorCount = 1u;
        writeDescriptorSet.descriptorType = spec.type;
        writeDescriptorSet.pBufferInfo = &descriptorBufferInfos.at(spec.bufferInfoIndex);
        writeDescriptorSet.pImageInfo = nullptr;
        writeDescriptorSet.pTexelBufferView = nullptr;
    }

    vkUpdateDescriptorSets(device, static_cast<uint32_t>(writeDescriptorSets.size()), writeDescriptorSets.data(), 
                            0u, nullptr);

    util::DebugLog("[RenderProcess] Finished Update Render process / descriptor sets.");
    valid = true;
}

bool RenderProcess::IsValid() const
{
  return valid;
}

VkCommandBuffer RenderProcess::GetCommandBuffer() const
{
  return commandBuffer;
}

VkSemaphore RenderProcess::GetDrawableSemaphore() const
{
  return drawableSemaphore;
}

VkSemaphore RenderProcess::GetPresentableSemaphore() const
{
  return presentableSemaphore;
}

VkFence RenderProcess::GetBusyFence() const
{
  return busyFence;
}

VkDescriptorSet RenderProcess::GetDescriptorSet(size_t setIndex) const
{
  return descriptorSets.at(setIndex);
}

void RenderProcess::UpdateUniformBufferData() const
{
  if (!uniformBufferMemory)
  {
    return;
  }

  const VkDeviceSize uniformBufferOffsetAlignment = context->getUniformBufferOffsetAlignment();

  char* offset = static_cast<char*>(uniformBufferMemory);

  VkDeviceSize length = sizeof(PerFrameVertexData);
  memcpy(offset, &perFrameVertexData, length);
  offset += util::align(length, uniformBufferOffsetAlignment);

  length = sizeof(PerFrameFragmentData);
  memcpy(offset, &perFrameFragmentData, length);
  offset += util::align(length, uniformBufferOffsetAlignment);

  length = sizeof(LightsUniformData);
  memcpy(offset, &lightsUniformData, length);
  offset += util::align(length, uniformBufferOffsetAlignment);

  length = sizeof(DynamicMaterialVertexData);
  for (const DynamicMaterialVertexData& dynamicData : dynamicMaterialVertexData)
  {
    memcpy(offset, &dynamicData, length);
    offset += util::align(length, uniformBufferOffsetAlignment);
  }

  length = sizeof(DynamicMaterialFragmentData);
  for (const DynamicMaterialFragmentData& dynamicData : dynamicMaterialFragmentData)
  {
    memcpy(offset, &dynamicData, length);
    offset += util::align(length, uniformBufferOffsetAlignment);
  }

  length = sizeof(DynamicTransformData);
  for (const DynamicTransformData& dynamicData : dynamicTransformData)
  {
    memcpy(offset, &dynamicData, length);
    offset += util::align(length, uniformBufferOffsetAlignment);
  }
}

void RenderProcess::ClearUniformBuffer()
{
    if (uniformBuffer)
    {
        uniformBuffer->unmap();
    }
    delete uniformBuffer;
    uniformBuffer = nullptr;
    uniformBufferMemory = nullptr;
}

RenderProcess::~RenderProcess()
{
    ClearUniformBuffer();

    const VkDevice device = context->getVkDevice();
    if (device)
    {
        if (busyFence)
        {
            vkDestroyFence(device, busyFence, nullptr);
        }

        if (presentableSemaphore)
        {
            vkDestroySemaphore(device, presentableSemaphore, nullptr);
        }

        if (drawableSemaphore)
        {
            vkDestroySemaphore(device, drawableSemaphore, nullptr);
        }
    }
}