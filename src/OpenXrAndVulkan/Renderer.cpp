
#include <array>
#include <stdio.h>

#include "../Utils/Util.h"
#include "Renderer.h"
#include "../OpenXrInput/InputData.h"
#include "Context.h"
#include "Headset.h"
#include "../GameData/MeshData.h"
#include "Pipeline.h"
#include "RenderProcess.h"
#include "RenderTarget.h"

#include "../GameData/GameData.h"
#include "../GameData/Components/CTransform.h"
#include "../GameData/Components/CMaterial.h"
#include "../GameData/Components/CLight.h"
#include "../GameData/Entities/GameEntityObject.h"
#include "../OpenXrAndVulkan/DataBuffer.h"

using namespace Game;

Renderer::Renderer(const Context* context,
                   const Headset* headset)
: context(context), headset(headset)
{
    const VkDevice device = context->getVkDevice();

    // Create a command pool
    VkCommandPoolCreateInfo commandPoolCreateInfo{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
    commandPoolCreateInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    commandPoolCreateInfo.queueFamilyIndex = context->getVkDrawQueueFamilyIndex();
    if (vkCreateCommandPool(device, &commandPoolCreateInfo, nullptr, &commandPool) != VK_SUCCESS)
    {
        util::DebugError("[Renderer] can't vkCreateCommandPool!");
        util::LogError(Error::GenericVulkan);
        valid = false;
        return;
    }

    // Create a descriptor pool
    // [tdbe] we need something like a circular buffer of descriptorset data, to cover more than 1 frame in flight,
    // so the gpu can read one while the cpu is writing another
    std::array<VkDescriptorPoolSize, 2u> descriptorPoolSizes;

    descriptorPoolSizes.at(0u).type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    // [tdbe] 3u descriptor sets per render process (e.g. per-frame / material / transform)
    descriptorPoolSizes.at(0u).descriptorCount = static_cast<uint32_t>(framesInFlight * 3u); // [tdbe] set 1 has 2 (mat vertex + mat fragment), set 2 transform

    descriptorPoolSizes.at(1u).type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    descriptorPoolSizes.at(1u).descriptorCount = static_cast<uint32_t>(framesInFlight * 3u); // [tdbe] set 0 has 3 (per-frame vertex + per-frame fragment + lights)

    VkDescriptorPoolCreateInfo descriptorPoolCreateInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    descriptorPoolCreateInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    descriptorPoolCreateInfo.poolSizeCount = static_cast<uint32_t>(descriptorPoolSizes.size());
    descriptorPoolCreateInfo.pPoolSizes = descriptorPoolSizes.data();
    descriptorPoolCreateInfo.maxSets = static_cast<uint32_t>(framesInFlight * 3u);
    if (vkCreateDescriptorPool(device, &descriptorPoolCreateInfo, nullptr, &descriptorPool) != VK_SUCCESS)
    {
        util::DebugError("[Renderer] can't vkCreateDescriptorPool!");
        valid = false;
        return;
    }

    // [tdbe] Pipelines in Vulkan:
    // [tdbe] Uness you are using some kind of large "Standard Shader" / "Uber Shader", you want to make one
    //        pipeline for each type of shader E.g. BRDF Opaque, Simple Transparent, etc. and describe:
    //        - the kind of data that goes into it. (descriptor set data)
    //        - the kind of vertex, index, vertex color etc input data
    //        - the way this shader is rendered (e.g. depth test, culling, blending, etc.)
    //        Make a pipeline for a shader (for one kind of vertex-fragment or render stage / subpass).
    //        A "Material" would belong to a pipeline (subscribe to a format of uniform buffers) and source 
    //        different data for the descriptor sets (ie properties (DynamicMaterialFragmentData, 
    //        DynamicMaterialUniformData)).
    //        I actually also created groups called <see cref="GameData::TypeUIDs::pipelineRenderQueues"/> that come before pipelines.
    //        
    //        If your material doesn't change the vertex or pipeline payload (e.g. blending), you can reuse an existing pipeline.
    //        My Material components can & do share pipelines, and I (will) batch the drawcalls by render queue > pipeline > material > model > transform. 

    // Create one descriptor set layout per pipeline-layout set:
    // [tdbe] Update:
    // set 0: per-frame globals (once per frame)
    // set 1: per-material dynamic,
    // set 2: per-transform dynamic (per drawcall but it's just a command buffer offset).
    // [tdbe] TODO: add textures (combinedImageSamplers) to the per-material set.

    // [tdbe] set 0: per-frame globals
    std::array<VkDescriptorSetLayoutBinding, 3u> perFrameSetBindings;

    // [tdbe] cross-shader global per-frame vertex
    perFrameSetBindings.at(0u).binding = 0u;
    perFrameSetBindings.at(0u).descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    perFrameSetBindings.at(0u).descriptorCount = 1u;
    perFrameSetBindings.at(0u).stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    perFrameSetBindings.at(0u).pImmutableSamplers = nullptr;

    // [tdbe] cross-shader global per-frame fragment
    perFrameSetBindings.at(1u).binding = 1u;
    perFrameSetBindings.at(1u).descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    perFrameSetBindings.at(1u).descriptorCount = 1u;
    perFrameSetBindings.at(1u).stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    perFrameSetBindings.at(1u).pImmutableSamplers = nullptr;

    // [tdbe] cross-shader global per-light
    perFrameSetBindings.at(2u).binding = 2u;
    perFrameSetBindings.at(2u).descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    perFrameSetBindings.at(2u).descriptorCount = 1u;
    perFrameSetBindings.at(2u).stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    perFrameSetBindings.at(2u).pImmutableSamplers = nullptr;

    // [tdbe] set 1: per-material dynamic data
    std::array<VkDescriptorSetLayoutBinding, 2u> materialSetBindings;

    // [tdbe] per material vertex dynamic data
    materialSetBindings.at(0u).binding = 0u;
    materialSetBindings.at(0u).descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    materialSetBindings.at(0u).descriptorCount = 1u;
    materialSetBindings.at(0u).stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    materialSetBindings.at(0u).pImmutableSamplers = nullptr;

    // [tdbe] per material fragment dynamic data
    materialSetBindings.at(1u).binding = 1u;
    materialSetBindings.at(1u).descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    materialSetBindings.at(1u).descriptorCount = 1u;
    materialSetBindings.at(1u).stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    materialSetBindings.at(1u).pImmutableSamplers = nullptr;

    // [tdbe] set 2: per-transform dynamic data
    std::array<VkDescriptorSetLayoutBinding, 1u> transformSetBindings;

    // [tdbe] per model/mesh vertex dynamic data
    transformSetBindings.at(0u).binding = 0u;
    transformSetBindings.at(0u).descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    transformSetBindings.at(0u).descriptorCount = 1u;
    transformSetBindings.at(0u).stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    transformSetBindings.at(0u).pImmutableSamplers = nullptr;

    const std::array<const VkDescriptorSetLayoutBinding*, 3u> setBindings{perFrameSetBindings.data(),
                                                                          materialSetBindings.data(),
                                                                          transformSetBindings.data()};
    const std::array<uint32_t, 3u> setBindingCounts{static_cast<uint32_t>(perFrameSetBindings.size()),
                                                    static_cast<uint32_t>(materialSetBindings.size()),
                                                    static_cast<uint32_t>(transformSetBindings.size())};
    for (size_t s = 0u; s < descriptorSetLayouts.size(); s++)
    {
        VkDescriptorSetLayoutCreateInfo descriptorSetLayoutCreateInfo{
            VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO
        };
        descriptorSetLayoutCreateInfo.bindingCount = setBindingCounts.at(s);
        descriptorSetLayoutCreateInfo.pBindings = setBindings.at(s);
        if (vkCreateDescriptorSetLayout(device, &descriptorSetLayoutCreateInfo, nullptr, &descriptorSetLayouts.at(s)) !=
            VK_SUCCESS)
        {
            util::DebugError("[Renderer] can't vkCreateDescriptorSetLayout!");
            valid = false;
            return;
        }
    }

    // Create a pipeline layout
    // [tdbe] the 3 descriptor sets above, flat and in order
    VkPipelineLayoutCreateInfo pipelineLayoutCreateInfo{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    pipelineLayoutCreateInfo.pSetLayouts = descriptorSetLayouts.data();
    pipelineLayoutCreateInfo.setLayoutCount = static_cast<uint32_t>(descriptorSetLayouts.size());
    if (vkCreatePipelineLayout(device, &pipelineLayoutCreateInfo, nullptr, &pipelineLayout) != VK_SUCCESS)
    {
        util::DebugError("[Renderer] can't vkCreatePipelineLayout!");
        valid = false;
        return;
    }

    /// Create a render process for each frame in flight.
    renderProcessesCircularBuffer.resize(framesInFlight);
    for (RenderProcess*& renderProcess : renderProcessesCircularBuffer)
    {
        // [tdbe] constructor does nothing, validity checks start with AllocateDescriptorSetsUniformBuffers.
        renderProcess = new RenderProcess(context, commandPool, descriptorPool, descriptorSetLayouts);
    }
}

/// [tdbe] We need a circular buffer of descriptorset data, to cover more than 1 frame in flight,
/// so the gpu can read one while the cpu is writing another.
/// [tdbe] Note: a descriptor set is just a binding instruction for which buffers to use and their location (it's not -the- uniform data).
/// [tdbe] The aim should always be to set up gpu uniform buffers once, with the max number of items you'll use in this game
/// world, the same idea as with the <see cref="TiledGameDataPool"/>. (It doesn't cost gpu power to just have it there.)
void Renderer::SetUpRenderProcesses(const Game::MeshData* meshData,
                                    const Game::GameData& gameData)
{
    util::DebugLog("\n[Game][Renderer][SetUpRenderProcesses]\t\t~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~");
    util::DebugLog("[Game][Renderer][SetUpRenderProcesses]\t\t Setting up circular buffer of descriptor set pipeline data.");
    std::vector<GameData::GameWorld*> gameWorlds = gameData.gameWorlds;
    int maxPossibleRenderableEntities = 0;
    int maxPossibleNumMaterials = 0;
    for(size_t w = 0; w < gameWorlds.size(); w++)
    {
        maxPossibleRenderableEntities += gameWorlds[w]->entityArchetypePool->GetSubpoolByType<GameEntityObject>().MaxSize();
        maxPossibleNumMaterials += gameWorlds[w]->materialComponents->MaxSize();
    }
    util::DebugLog("\n[Game][Renderer][SetUpRenderProcesses] maxPossibleRenderableEntities: "+util::ToString(maxPossibleRenderableEntities)+"; maxPossibleNumMaterials: "+util::ToString(maxPossibleNumMaterials));
    
    for (RenderProcess* renderProcess : renderProcessesCircularBuffer)
    {
        renderProcess->AllocateDescriptorSetsUniformBuffers(maxPossibleRenderableEntities, maxPossibleNumMaterials);
        if (!renderProcess->IsValid())
        {
            util::DebugError("[Renderer] can't AllocateDescriptorSetsUniformBuffers! entities: " +
                             util::ToString(maxPossibleRenderableEntities) +
                             "; materials: " + util::ToString(maxPossibleNumMaterials));
            valid = false;
            return;
        }
    }

    // Create the pipeline
    VkVertexInputBindingDescription vertexInputBindingDescription;
    vertexInputBindingDescription.binding = 0u;
    vertexInputBindingDescription.stride = sizeof(Vertex);
    vertexInputBindingDescription.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

    // [tdbe] This is where you bind mesh vertex uniform data for shader input
    // (e.g. vertex pos, vertex normal, vertex color, vertex texcoord/uv), and assign per-pipeline.
    // (for mesh vertices, not related to the properties uniform descriptor set layout above)
    VkVertexInputAttributeDescription vertexInputAttributePosition;
    vertexInputAttributePosition.binding = 0u;
    vertexInputAttributePosition.location = 0u;
    vertexInputAttributePosition.format = VK_FORMAT_R32G32B32_SFLOAT;
    vertexInputAttributePosition.offset = offsetof(Vertex, position);

    VkVertexInputAttributeDescription vertexInputAttributeNormal;
    vertexInputAttributeNormal.binding = 0u;
    vertexInputAttributeNormal.location = 1u;
    vertexInputAttributeNormal.format = VK_FORMAT_R32G32B32_SFLOAT;
    vertexInputAttributeNormal.offset = offsetof(Vertex, normal);

    VkVertexInputAttributeDescription vertexInputAttributeColor;
    vertexInputAttributeColor.binding = 0u;
    vertexInputAttributeColor.location = 2u;
    vertexInputAttributeColor.format = VK_FORMAT_R32G32B32_SFLOAT;
    vertexInputAttributeColor.offset = offsetof(Vertex, color);

    VkVertexInputAttributeDescription vertexInputAttributeUv;
    vertexInputAttributeUv.binding = 0u;
    vertexInputAttributeUv.location = 3u;
    vertexInputAttributeUv.format = VK_FORMAT_R32G32_SFLOAT;
    vertexInputAttributeUv.offset = offsetof(Vertex, uv);

    // [tdbe] TODO: multithread this if vulkan allows?
    // [tdbe] go through the pipeline pools and bind the vulkan render parameters to finish the pipelines setups started when we defined the materials
    for(size_t w = 0; w < gameWorlds.size(); w++)
    {
        for(size_t p = 0; p < gameWorlds[w]->renderPipelinesAndRenderQueue->pools.size(); p++)
        {
            for (size_t chunk = 0; chunk <= gameWorlds[w]->renderPipelinesAndRenderQueue->pools[p]->MaxUsedTile(); chunk++)
            {
                for (size_t i = 0; i < gameWorlds[w]->renderPipelinesAndRenderQueue->pools[p]->items[chunk].size(); i++)
                {
                    auto pipe = gameWorlds[w]->renderPipelinesAndRenderQueue->pools[p]->items[chunk][i];
                    if(pipe->id.IsCleared())
                        continue;
                    pipe->RendererSetup(context, pipelineLayout, 
                                        headset->getVkRenderPass(), 
                                        { vertexInputBindingDescription }, 
                                        { vertexInputAttributePosition, 
                                            vertexInputAttributeNormal, 
                                            vertexInputAttributeColor, 
                                            vertexInputAttributeUv });
                        
                    if (!pipe->IsValid())
                    {
                        util::DebugError("[Renderer] can't create vk pipeline! pipe->id: " + pipe->id.PrintGlobalUidToString());
                        valid = false;
                        return;
                    }
                }
            }
        }
    }

    // Create a vertex index buffer
    {
        // Create a staging buffer
        size_t meshDataTotalSize = meshData->GetSize();
        util::DebugLog("[Renderer] meshDataTotalSize: " + util::ToString(meshDataTotalSize));
        const VkDeviceSize bufferSize = static_cast<VkDeviceSize>(meshDataTotalSize);
        DataBuffer* stagingBuffer =
            new DataBuffer(context, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, bufferSize);
        if (!stagingBuffer->IsValid())
        {
            util::DebugError("[Renderer] can't create staging buffer! bufferSize" + util::ToString(bufferSize));
            valid = false;
            return;
        }

        // Fill the staging buffer with vertex and index data
        char* bufferData = static_cast<char*>(stagingBuffer->map());
        if (!bufferData)
        {
            util::DebugError("[Renderer] can't map staging vertex & index data!");
            valid = false;
            return;
        }

        meshData->WriteTo(bufferData);
        stagingBuffer->unmap();
        // Create an empty target buffer
        delete vertexIndexBuffer;// [tdbe] it would be very weird to call this function more than once.
        vertexIndexBuffer = new DataBuffer(context,
                                           VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                                               VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                                           VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, bufferSize);
        if (!vertexIndexBuffer->IsValid())
        {
            util::DebugError("[Renderer] could not create vertexIndexBuffer; bufferSize: " + util::ToString(bufferSize));
            valid = false;
            return;
        }
        // Copy from the staging to the target buffer
        if (!stagingBuffer->copyTo(*vertexIndexBuffer, renderProcessesCircularBuffer.at(0u)->GetCommandBuffer(),
                                   context->getVkDrawQueue()))
        {
            valid = false;
            return;
        }

        // Clean up the staging buffer
        delete stagingBuffer;
    }

    indexOffset = meshData->GetIndexOffset();
    util::DebugLog("[Game][Renderer][SetUpRenderProcesses]\t\t done.");
    util::DebugLog("[Game][Renderer][SetUpRenderProcesses]\t\t~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~");
}

/// [tdbe] needs to match a gpu-friendly global entity index of all renderable entity buffers concatenated.
// [tdbe] Note: wanted to count CModels but they can be added or removed and would cause massive inefficiencies.
// Instead, if you want to designate a type of object that will never be sent to the GPU, thus not counted here,
// make that be the Entity (the base class of GameEntityObject)
const size_t RenderablesGetFlatIndexForGlobalDynamicUniformData(const GameDataId::ID& id, 
                                                    const std::vector<GameData::GameWorld*>& gameWorlds,
                                                    const size_t w)
{
    size_t maxElementsSoFar = 0;
    for(size_t k=0; k < id.worldIndex; k++)
    {
        if(!gameWorlds[k]->entityArchetypePool->ContainsType<GameEntityObject>()) 
            continue;
        auto& subpool = gameWorlds[k]->entityArchetypePool->GetSubpoolByType<GameEntityObject>();
        maxElementsSoFar += subpool.MaxSize();
    }
    return id.indexInChunk + 
            id.chunkIndex * gameWorlds[w]->entityArchetypePool->TileSize() +
            maxElementsSoFar;
}

const size_t LightsGetFlatIndexForGlobalDynamicUniformData(const GameDataId::ID& id, 
                                                    const std::vector<GameData::GameWorld*>& gameWorlds,
                                                    const size_t w)
{
    size_t maxElementsSoFar = 0;
    for(size_t k=0; k < id.worldIndex; k++)
        maxElementsSoFar += gameWorlds[k]->lightComponents->MaxSize();
    return id.indexInChunk + 
            id.chunkIndex * gameWorlds[w]->lightComponents->TileSize() +
            maxElementsSoFar;
}

/// [tdbe] needs to match the gpu-friendly global material index of all material pools across all worlds concatenated.
/// see <see cref="RenderProcess::AllocateDescriptorSetsUniformBuffers"/>
const size_t MaterialsGetFlatIndexForGlobalDynamicUniformData(const GameDataId::ID& id, 
                                                    const std::vector<GameData::GameWorld*>& gameWorlds,
                                                    const size_t w)
{
    size_t maxElementsSoFar = 0;
    for(size_t k=0; k < id.worldIndex; k++)
        maxElementsSoFar += gameWorlds[k]->materialComponents->MaxSize();
    return id.indexInChunk + 
            id.chunkIndex * gameWorlds[w]->materialComponents->TileSize() +
            maxElementsSoFar;
}

/// [tdbe] Render. (The ideal is indirect rendering, and)
/// Prefer less drawcalls, less cpu-gpu communication:
/// - one draw call per material "instanced geometry" style,
/// - or one draw call per mesh but grouped by material.
void Renderer::Render(const glm::mat4& cameraMatrix,
                      size_t swapchainImageIndex,
                      float time,
                      const Inputspace::InputData& inputData,
                      const bool playerIsInChaperone,
                      const Game::GameData& gameData)
{
    const std::vector<GameData::GameWorld*>& gameWorlds = gameData.gameWorlds;
    currentRenderProcessIndex = (currentRenderProcessIndex + 1u) % renderProcessesCircularBuffer.size();

    RenderProcess* renderProcess = renderProcessesCircularBuffer.at(currentRenderProcessIndex);

    const VkDevice device = context->getVkDevice();
    const VkFence busyFence = renderProcess->GetBusyFence();

    // Wait until the render process is free to use again
    // [tdbe] VKFences are like the vulkan semaphores but for GPU -> CPU synchronization instead of GPU-GPU
    // Similarly, use a fence to wait for the current frame to pass before e.g. updating its (uniform) buffer.
    if (vkWaitForFences(device, 1u, &busyFence, VK_TRUE, UINT64_MAX) != VK_SUCCESS)
    {
        return;
    }

    if (vkResetFences(device, 1u, &busyFence) != VK_SUCCESS)
    {
        return;
    }

    const VkCommandBuffer commandBuffer = renderProcess->GetCommandBuffer();
    if (vkResetCommandBuffer(commandBuffer, 0u) != VK_SUCCESS)
    {
        return;
    }

    VkCommandBufferBeginInfo commandBufferBeginInfo{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    if (vkBeginCommandBuffer(commandBuffer, &commandBufferBeginInfo) != VK_SUCCESS)
    {
        return;
    }
    
    // Update the uniform buffer data
    {
        for(size_t w = 0; w < gameWorlds.size(); w++)
        {
            // [tdbe] per transform dynamic data (descriptor set 2)
            for (size_t chunk = 0; chunk <= gameWorlds[w]->entityArchetypePool->GetSubpoolByType<GameEntityObject>().MaxUsedTile(); chunk++)
            {
                for (size_t i = 0; i < gameWorlds[w]->entityArchetypePool->GetSubpoolByType<GameEntityObject>().items[chunk].size(); i++)
                {
                    const GameEntity* gameEntity = (GameEntity*)gameWorlds[w]->entityArchetypePool->GetSubpoolByType<GameEntityObject>().items[chunk][i];

                    if (gameEntity->id.IsCleared() || !gameEntity->IsEnabled())
                        continue;

                    if (gameEntity->GetComponentIDsByTypeUID(GameData::Instance().TypeUIDs.MATERIAL_COMPONENTS).size() == 0)
                        continue;
                    if (gameEntity->GetComponentByTypeIndex<Game::CModel>() == nullptr)
                        continue;

                    // [tdbe] protip: broadly speaking it's okay to skip pool elements, it's also part of best average case performance.
                    // [tdbe] TODO: ECS parallelization: instead of looping the entities, go through the Transform pool (although the transform is in the same chunk column as the entity);
                    // one thread per chunk for the transforms, derive the globalIndex and send the relevant info to the dynamic uniform data.

                    const size_t globalIndex = RenderablesGetFlatIndexForGlobalDynamicUniformData(gameEntity->id, gameWorlds, w);
                    CTransform* trans = gameEntity->GetComponentByTypeIndex<CTransform>();
                    renderProcess->dynamicTransformData[globalIndex].worldMatrix = trans->GetWorldMatrix();
                }
            }

            // [tdbe] per material dynamic data (descriptor set 1) shared by all entities that use this material. 
            // Note: / future todo: although we don't want to have multiple materials on the same entity, 
            // there's currently an exception on the transparent materials (we render all the backfaces of all transparents first, and then all the frontfaces).
            for (size_t chunk = 0; chunk <= gameWorlds[w]->materialComponents->MaxUsedTile(); chunk++)
            {
                for (size_t i = 0; i < gameWorlds[w]->materialComponents->items[chunk].size(); i++)
                {
                    CMaterial* mat = gameWorlds[w]->materialComponents->items[chunk][i];
                    if (mat->id.IsCleared() || !mat->IsVisible())
                        continue;
                    //[tdbe] TODO: ECS parallelization e.g. run a thread per Material pool chunk, derive the flat index and write the dynamic uniform data.

                    const size_t materialFlatIndex = MaterialsGetFlatIndexForGlobalDynamicUniformData(mat->id, gameWorlds, w);
                    mat->dynamicUniformData.brdfData.y =
                        glm::clamp(mat->dynamicUniformData.brdfData.y, FROSTBITE_MIN_ROUGHNESS, 1.0f);
                    renderProcess->dynamicMaterialVertexData[materialFlatIndex].colorMultiplier =
                        mat->dynamicUniformData.colorMultiplier;
                    renderProcess->dynamicMaterialVertexData[materialFlatIndex].perMaterialFlags =
                        mat->dynamicUniformData.perMaterialVertexFlags;
                    renderProcess->dynamicMaterialVertexData[materialFlatIndex].instanceCount = (int)mat->instanceCount;
                    renderProcess->dynamicMaterialFragmentData[materialFlatIndex].brdfData = mat->dynamicUniformData.brdfData;
                    renderProcess->dynamicMaterialFragmentData[materialFlatIndex].ior = mat->dynamicUniformData.ior;
                    renderProcess->dynamicMaterialFragmentData[materialFlatIndex].perMaterialFlags =
                        mat->dynamicUniformData.perMaterialFragmentFlags;
                }
            }
            
            // Game::GameData::AllocationMagicNumbers::LIGHTS_COUNT
            if(gameWorlds[w]->lightComponents != nullptr)
            {
                for (size_t chunk = 0; chunk <= gameWorlds[w]->lightComponents->MaxUsedTile(); chunk++)
                {
                    for (size_t i = 0; i < gameWorlds[w]->lightComponents->items[chunk].size(); i++)
                    {
                        CLight* light = gameWorlds[w]->lightComponents->items[chunk][i];
                        if (light->id.IsCleared()) 
                            continue;
                        glm::mat4 matr = light->GetShaderMatrix();
                        if (!light->IsVisible() || !light->GetOwner()->IsEnabled())
                            matr[0].w = 0.0f;
                        //renderProcess->lightsUniformData.allLights[i] = matr;
                        const size_t globalIndex = LightsGetFlatIndexForGlobalDynamicUniformData(light->id, gameWorlds, w);
                        renderProcess->lightsUniformData.allLights[globalIndex] = matr;
                    }
                }
            }
        }
        
        float ipd = glm::distance(glm::vec3(renderProcess->perFrameVertexData.viewMatrixes.at(0)[3]),
                    glm::vec3(renderProcess->perFrameVertexData.viewMatrixes.at(
                        1)[3])); // [tdbe] TODO: is this the right way to get ipd? khronos forum trolls be out there
                                // gaslighting that there's no ipd in the api because "ipd isn't a thing any more";
                                // but hoo-mans still have 2 eyes, and in shaders I still want to know
                                // how far away the other eye is.

        renderProcess->perFrameVertexData.ipd = ipd;
        renderProcess->perFrameVertexData.time = time;
        renderProcess->perFrameVertexData.inLocomotion = (int)playerIsInChaperone;
        renderProcess->perFrameVertexData.handsWorldMatrixes.at((int)Inputspace::ControllerEnum::LEFT) =
            cameraMatrix * inputData.controllerAimPoseMatrixes[(int)Inputspace::ControllerEnum::LEFT];
        renderProcess->perFrameVertexData.handsWorldMatrixes.at((int)Inputspace::ControllerEnum::RIGHT) =
            cameraMatrix * inputData.controllerAimPoseMatrixes[(int)Inputspace::ControllerEnum::RIGHT];
        auto eyePoses = headset->getEyePoses();
        glm::mat4 invCameraMatrix = glm::inverse(cameraMatrix);
        for (size_t eyeIndex = 0u; eyeIndex < headset->getEyeCount(); ++eyeIndex)
        {
            renderProcess->perFrameVertexData.viewMatrixes.at(eyeIndex) =
                headset->getEyeViewMatrix(eyeIndex) * invCameraMatrix;
            glm::mat4 cam = cameraMatrix * inputData.eyePoseMatrixes[eyeIndex];
            renderProcess->perFrameVertexData.cameraWorldMatrixes.at(eyeIndex) = cam;
            renderProcess->perFrameVertexData.viewProjectionMatrixes.at(eyeIndex) =
                headset->getEyeProjectionMatrix(eyeIndex) * headset->getEyeViewMatrix(eyeIndex) * invCameraMatrix;
        }
        
        renderProcess->perFrameFragmentData.screenSizePixels =
            glm::vec2(headset->getEyeResolution(0).width, headset->getEyeResolution(0).height);
        renderProcess->perFrameFragmentData.ipd = ipd;
        renderProcess->perFrameFragmentData.time = time;

        renderProcess->UpdateUniformBufferData(); 
    }
    
    const std::array clearValues = { VkClearValue({ 0.01f, 0.01f, 0.01f, 1.0f }), VkClearValue({ 1.0f, 0u }) };

    VkRenderPassBeginInfo renderPassBeginInfo{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
    renderPassBeginInfo.renderPass = headset->getVkRenderPass();
    renderPassBeginInfo.framebuffer = headset->getRenderTarget(swapchainImageIndex)->getFramebuffer();
    renderPassBeginInfo.renderArea.offset = { 0, 0 };
    renderPassBeginInfo.renderArea.extent = headset->getEyeResolution(0u);
    renderPassBeginInfo.clearValueCount = static_cast<uint32_t>(clearValues.size());
    renderPassBeginInfo.pClearValues = clearValues.data();

    vkCmdBeginRenderPass(commandBuffer, &renderPassBeginInfo, VK_SUBPASS_CONTENTS_INLINE);

    // Set the viewport
    VkViewport viewport;
    viewport.x = static_cast<float>(renderPassBeginInfo.renderArea.offset.x);
    viewport.y = static_cast<float>(renderPassBeginInfo.renderArea.offset.y);
    viewport.width = static_cast<float>(renderPassBeginInfo.renderArea.extent.width);
    viewport.height = static_cast<float>(renderPassBeginInfo.renderArea.extent.height);
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;
    vkCmdSetViewport(commandBuffer, 0u, 1u, &viewport);

    // [tdbe] A refresher from 
    // https://stackoverflow.com/questions/42501912/can-someone-help-me-understand-viewport-scissor-renderarea-framebuffer-size
    /*
        Viewport: specifies how the normalized device coordinates are transformed into the 
        pixel coordinates of the framebuffer. The render commands will render within the 
        viewport. The other way around (render area smaller than the viewport) will result 
        in undefined values in the framebuffer.

        VkRect2D Scissor: is the area where you can render, this is similar to viewport in that regard 
        but changing the scissor rectangle doesn't affect the coordinates.

        RenderArea: is the area of the framebuffer that will be changed by the renderpass. 
        This lets the implementation know that not the entire frame buffer will be changed 
        and gives it opportunity to optimize by for example not including some tiles in 
        a tile based architecture. It is the application's responsibility that no rendering 
        happens outside that area, for example by making sure the scissor rects are always 
        fully contained within the renderArea.

        You can use multiple draw calls with different render areas and have things like 
        split screen or picture in picture.
    */

    // Set the scissor
    VkRect2D scissor;
    scissor.offset = renderPassBeginInfo.renderArea.offset;
    scissor.extent = renderPassBeginInfo.renderArea.extent;
    vkCmdSetScissor(commandBuffer, 0u, 1u, &scissor);

    // Bind the vertex section of the geometry buffer
    VkDeviceSize vertexOffset = 0u;
    const VkBuffer buffer = vertexIndexBuffer->getBuffer();
    vkCmdBindVertexBuffers(commandBuffer, 0u, 1u, &buffer, &vertexOffset);

    // Bind the index section of the geometry buffer
    vkCmdBindIndexBuffer(commandBuffer, buffer, indexOffset, VK_INDEX_TYPE_UINT32);

    // [tdbe] Drawcalls grouped per same render queue across worlds -> same pipeline data & material data -> draw model
    // Indirect Rendering, anyone? 🙃 https://vkguide.dev/docs/gpudriven/gpu_driven_engines/

    const VkDeviceSize uniformBufferOffsetAlignment = context->getUniformBufferOffsetAlignment();
    // [tdbe] the strides of the dynamic arrays in the uniform buffer (the same layout the AllocateDescriptorSetsUniformBuffers uses).
    const VkDeviceSize materialVertexStride =
        util::align(static_cast<VkDeviceSize>(sizeof(RenderProcess::DynamicMaterialVertexData)), uniformBufferOffsetAlignment);
    const VkDeviceSize materialFragmentStride =
        util::align(static_cast<VkDeviceSize>(sizeof(RenderProcess::DynamicMaterialFragmentData)), uniformBufferOffsetAlignment);
    const VkDeviceSize transformStride =
        util::align(static_cast<VkDeviceSize>(sizeof(RenderProcess::DynamicTransformData)), uniformBufferOffsetAlignment);

    // [tdbe] set 0: per-frame globals which are bound once per frame so no dynamic offsets
    // [khronos]: "Once bound, a descriptor set affects rendering of subsequent commands that interact
    // with the given pipeline type in the command buffer until either a different set is bound to the same set
    // number, or the set is disturbed" - and binding a pipeline does NOT disturb the sets (all our pipelines share this layout).
    {
        const VkDescriptorSet perFrameSet = renderProcess->GetDescriptorSet(RenderProcess::DESC_SET_PER_FRAME);
        // [tdbe] yes we re-recorded the entire command buffer and bind every frame, even if nothing changed,
        // but it's just the command handle and offset value, it's not "the data" being uploaded to the GPU.
        vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout,
                                RenderProcess::DESC_SET_PER_FRAME, 1u, &perFrameSet, 0u, nullptr);
    }

    // [tdbe] we expect that the renderQueues number is the same count in all worlds (gameWorlds[w]->materialComponents->pools.size())
    size_t renderQueues = gameData.TypeUIDs.pipelineRenderQueues.left.size();
    for(size_t p = 0; p < renderQueues; p++)
    {
        for(size_t w = 0; w < gameWorlds.size(); w++)
        {
            // [tdbe] TODO: run a job per chunk here?
            for (size_t chunk = 0; chunk <= gameWorlds[w]->renderPipelinesAndRenderQueue->pools[p]->MaxUsedTile(); chunk++)
            {
                for (size_t i = 0; i < gameWorlds[w]->renderPipelinesAndRenderQueue->pools[p]->items[chunk].size(); i++)
                {
                    auto pipeline = gameWorlds[w]->renderPipelinesAndRenderQueue->pools[p]->items[chunk][i];
                    if(pipeline->id.IsCleared())
                        continue;
                    if(!pipeline->IsValid())
                        util::DebugError("\n[Game][Renderer][Render]\t\t ERROR: pipeline's vulkan state not set. Pipeline: "+pipeline->id.PrintGlobalUidToString()+". Did you somehow build an unfinished pipeline component into the pool?");
                        
                    // [khronos]: "Once bound, a pipeline binding affects subsequent commands that interact with the given
                    // pipeline type in the command buffer until a different pipeline of the same type is bound to the bind
                    // point, or until the pipeline bind point is disturbed by binding a shader object"
                    pipeline->bindPipeline(commandBuffer);
                        
                    for(auto matId : pipeline->GetMaterialIdsUsingThisPipeline())
                    {
                        CMaterial* mat = gameWorlds[w]->materialComponents->GetItem(matId);
                        if (mat->id.IsCleared() || !mat->IsVisible())
                            continue;
                        
                        // [tdbe] set 1: per material data, bound once per material with dynamic offsets pointing at the current material's slot
                        const size_t materialFlatIndex = MaterialsGetFlatIndexForGlobalDynamicUniformData(matId, gameWorlds, w);
                        {
                            const VkDescriptorSet materialSet = renderProcess->GetDescriptorSet(RenderProcess::DESC_SET_MATERIAL);
                            const uint32_t materialOffsets[2] =
                                {static_cast<uint32_t>(materialVertexStride * static_cast<VkDeviceSize>(materialFlatIndex)),
                                 static_cast<uint32_t>(materialFragmentStride * static_cast<VkDeviceSize>(materialFlatIndex))};
                            // [tdbe] yes we re-recorded the entire command buffer and bind every frame, even if nothing changed,
                            // but it's just the command handle and offset value, it's not "the data" being uploaded to the GPU.
                            vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout,
                                                    RenderProcess::DESC_SET_MATERIAL, 1u, &materialSet, 2u, materialOffsets);
                        }

                        // [tdbe] now per entity object & model:
                        auto entityOwnerIDsOfMat = mat->GetOwnerIDs();
                        // [tdbe] TODO: this is annoying, we are 100% cache-missing pool-hopping through a pyramid to sort drawcalls to get to the entities that have this material.
                        // - we could run a job that sorts the owner IDs (they have comparison op overloads) and then spawn jobs per chunk? How much can be saved before Vulkan drawcall threading limits?
                        for (int j = 0; j < entityOwnerIDsOfMat.size(); j++)
                        {
                            GameEntity* gameEntity = GameData::Instance().GetEntity(entityOwnerIDsOfMat[j]);
                            if (gameEntity->id.IsCleared() || !gameEntity->IsEnabled())
                                continue;

                            // [tdbe] set 2: per transform data
                            // [tdbe] this is what points the current drawcall to the index of the dynamic uniform data we set into e.g. `renderProcess->dynamicTransformData[globalIndex]`
                            const size_t globalIndex = RenderablesGetFlatIndexForGlobalDynamicUniformData(gameEntity->id, gameWorlds, w);
                            {
                                const VkDescriptorSet transformSet = renderProcess->GetDescriptorSet(RenderProcess::DESC_SET_TRANSFORM);
                                const uint32_t transformOffset =
                                    static_cast<uint32_t>(transformStride * static_cast<VkDeviceSize>(globalIndex));
                                // [tdbe] yes we re-recorded the entire command buffer and bind every frame, even if nothing changed,
                                // but it's just the command handle and offset value, it's not "the data" being uploaded to the GPU.
                                vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout,
                                                        RenderProcess::DESC_SET_TRANSFORM, 1u, &transformSet, 1u, &transformOffset);
                            }
                            
                            // TODO: we should sort by model here after sorting by queue>pipeline>material, not by entity and then get the models out of order
                            CModel* model = gameEntity->GetComponentByTypeIndex<Game::CModel>();
                            // [tdbe] the instance ID of the first instance to draw. (fed into gl_InstanceIndex in the vertex shader)
                            uint32_t firstInstance;
                            if (mat->instanceCount > 1)
                                firstInstance = mat->firstInstance;
                            else
                                firstInstance = (uint32_t)j;// [tdbe] a nice hack to know in the shader the #'th mesh rendered with this material.

                            // [tdbe] drawcall
                            vkCmdDrawIndexed(commandBuffer, static_cast<uint32_t>(model->indexCount), mat->instanceCount,
                                            static_cast<uint32_t>(model->firstIndex), 0u, firstInstance);
                        }
                    }
                }
            }
        }
    }

    vkCmdEndRenderPass(commandBuffer);
}

// [tdbe] in Vulkan, semaphores synchronize pending work queues on the GPU side only, GPU-GPU.
// Used to wait and sync the access to the gpu memory (uniform) buffer
void Renderer::submit(bool useSemaphores) const
{
    const RenderProcess* renderProcess = renderProcessesCircularBuffer.at(currentRenderProcessIndex);
    const VkCommandBuffer commandBuffer = renderProcess->GetCommandBuffer();

    if (vkEndCommandBuffer(commandBuffer) != VK_SUCCESS)
    {
        return;
    }

    constexpr VkPipelineStageFlags waitStages = { VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT };
    const VkSemaphore drawableSemaphore = renderProcess->GetDrawableSemaphore();
    const VkSemaphore presentableSemaphore = renderProcess->GetPresentableSemaphore();

    VkSubmitInfo submitInfo{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
    submitInfo.pWaitDstStageMask = &waitStages;
    submitInfo.commandBufferCount = 1u;
    submitInfo.pCommandBuffers = &commandBuffer;

    if (useSemaphores)
    {
        submitInfo.waitSemaphoreCount = 1u;
        submitInfo.pWaitSemaphores = &drawableSemaphore;
        submitInfo.signalSemaphoreCount = 1u;
        submitInfo.pSignalSemaphores = &presentableSemaphore;
    }

    const VkFence busyFence = renderProcess->GetBusyFence();
    if (vkQueueSubmit(context->getVkDrawQueue(), 1u, &submitInfo, busyFence) != VK_SUCCESS)
    {
        return;
    }
}

bool Renderer::IsValid() const
{
    return valid;
}

VkCommandBuffer Renderer::getCurrentCommandBuffer() const
{
    return renderProcessesCircularBuffer.at(currentRenderProcessIndex)->GetCommandBuffer();
}

VkSemaphore Renderer::getCurrentDrawableSemaphore() const
{
    return renderProcessesCircularBuffer.at(currentRenderProcessIndex)->GetDrawableSemaphore();
}

VkSemaphore Renderer::getCurrentPresentableSemaphore() const
{
    return renderProcessesCircularBuffer.at(currentRenderProcessIndex)->GetPresentableSemaphore();
}

Renderer::~Renderer()
{
    delete vertexIndexBuffer;

    const VkDevice device = context->getVkDevice();
    if (device)
    {

        if (pipelineLayout)
        {
            vkDestroyPipelineLayout(device, pipelineLayout, nullptr);
        }

        for (VkDescriptorSetLayout& layout : descriptorSetLayouts)
        {
            if (layout)
            {
                vkDestroyDescriptorSetLayout(device, layout, nullptr);
            }
        }

        if (descriptorPool)
        {
            vkDestroyDescriptorPool(device, descriptorPool, nullptr);
        }
    }

    for (const RenderProcess* renderProcess : renderProcessesCircularBuffer)
    {
        delete renderProcess;
    }

    if (device && commandPool)
    {
        vkDestroyCommandPool(device, commandPool, nullptr);
    }
}