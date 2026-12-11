#include "CMaterial.h"
#include "../GameData.h"

using namespace Game;

void CMaterial::SetName(std::string name)
{
    auto it = GameData::Instance().namedMaterialComponentIDs[id.worldIndex].right.find(id);
    if(it == GameData::Instance().namedMaterialComponentIDs[id.worldIndex].right.end())
    {
        GameData::Instance().namedMaterialComponentIDs[id.worldIndex].insert({name, id});
    }
    else
    {
        auto it = GameData::Instance().namedMaterialComponentIDs[id.worldIndex].left.find(GetName());
        GameData::Instance().namedMaterialComponentIDs[id.worldIndex].left.replace_key(it, name);
    }
}

std::string CMaterial::GetName() const
{
    auto it = GameData::Instance().namedMaterialComponentIDs[id.worldIndex].right.find(id);
    if(it != GameData::Instance().namedMaterialComponentIDs[id.worldIndex].right.end())
        return GameData::Instance().namedMaterialComponentIDs[id.worldIndex].right.at(id);
    else
        return "NO_NAME_MATERIAL";
}

void CMaterial::SetPipelineData(uint16_t renderQueueID, const std::string&& newVertShader, const std::string&& newFragShader,
                    const PipelineMaterialPayload&& pipelineMaterialPayload)
{
    auto gameWorld = GameData::Instance().gameWorlds[id.worldIndex];
    if(pipelineID.IsCleared())
    {
        // [tdbe] we assume pipelines are (only) set via Materials (because this is the user-facing, "game engine gui"-facing, asset-pipeline-facing way to do it),
        // so me must check if this exact same pipeline has already been created via another material.
        // Although this is done at setup stages only, TODO: make this more efficient e.g. at least search with one thread per chunk or smth.
        Game::GameDataId::ID foundId = {};
        Game::CRenderPipeline* pip = nullptr;
        {
            size_t vertHash = std::hash<std::string>()(newVertShader);
            size_t fragHash = std::hash<std::string>()(newFragShader);
            auto pipsAtQueue = gameWorld->renderPipelinesAndRenderQueue->typeVersionsToPoolsBimap.left.at(renderQueueID);
            
            for(size_t c = 0; c <= pipsAtQueue->MaxUsedTile(); c++)
            {
                for(size_t i = 0; i < pipsAtQueue->items[c].size(); i++)
                {
                    if(pipsAtQueue->items[c][i]->id.IsCleared())
                        continue;
                    if(vertHash != pipsAtQueue->items[c][i]->GetVertShaderHashedName())
                        continue;
                    if(fragHash != pipsAtQueue->items[c][i]->GetFragShaderHashedName())
                        continue;
                    if(pipelineMaterialPayload != pipsAtQueue->items[c][i]->GetPipelineMaterialData())
                        continue;
                    pip = pipsAtQueue->items[c][i];
                    foundId = pipsAtQueue->items[c][i]->id;
                    break;
                }
            }
        }
        
        if(!foundId.IsCleared())
        {
            pipelineID = foundId;
            pip->AddMaterialToPipeline(id);
        }
        else
        {
            CRenderPipeline* pip = gameWorld->renderPipelinesAndRenderQueue->typeVersionsToPoolsBimap.left.at(renderQueueID)->GetFreeItem();
            pip->SetPipelineData(std::move(newVertShader), std::move(newFragShader), std::move(pipelineMaterialPayload));
            pip->AddMaterialToPipeline(id);
            pipelineID = pip->id;
        }
    }
    else
    {
        // [tdbe] we need to check the existing pipeline, remove ourselves from its references, and if it becomes a dangling pipeline, mark it as Clear.
        size_t vertHash = std::hash<std::string>()(newVertShader);
        size_t fragHash = std::hash<std::string>()(newFragShader);
        auto pipsAtQueue = gameWorld->renderPipelinesAndRenderQueue->typeVersionsToPoolsBimap.left.at(renderQueueID);
        auto pipeline = pipsAtQueue->GetItem(pipelineID);
        
        if(vertHash == pipeline->GetVertShaderHashedName() &&
            fragHash == pipeline->GetFragShaderHashedName() &&
            pipelineMaterialPayload == pipeline->GetPipelineMaterialData())
        {
            pipeline->AddMaterialToPipeline(id);
            return;
        }
        else
        {
            pipeline->RemoveMaterialFromPipeline(id);
            CRenderPipeline* newPip = gameWorld->renderPipelinesAndRenderQueue->typeVersionsToPoolsBimap.left.at(renderQueueID)->GetFreeItem();
            newPip->SetPipelineData(std::move(newVertShader), std::move(newFragShader), std::move(pipelineMaterialPayload));
            pipeline->AddMaterialToPipeline(id);
            pipelineID = newPip->id;
        }
    }
}

size_t CMaterial::CountValidOwners() const
{
    size_t count = 0;
    for (size_t i = 0u; i < owners.size(); i++)
    {
        if (owners[i].version == GameDataId::FREE)
            continue;
        count++;
    }
    return count;
}

void CMaterial::AddOwnerId(GameDataId::ID owner)
{
    if (owner.IsCleared())
        std::throw_with_nested(std::exception(
            ("[CMaterial][AddOwnerId]\t You're trying to add an owner which is invalid (cleared): " +
            owner.PrintGlobalUidToString() + " to Game Component: " + id.PrintGlobalUidToString() + ".")
                .c_str()));

    for (size_t i = 0u; i < owners.size(); i++)
    {
        if (owners[i].Equals(owner))
        {
            owners[i] = owner;
            return;
        }
    }
    owners.emplace_back(owner);
    this->owner = owner;
}

void CMaterial::ClearOwnerId(GameDataId::ID owner)
{
    for (size_t i = 0u; i < owners.size(); i++)
    {
        if (owners[i].Equals(owner))
        {
            owners.erase(owners.begin() + i);
            break;
        }
    }
    this->owner = owners.empty() ? GameDataId::ID{} : owners.back();
}

void CMaterial::ClearOwnerIds()
{
    owners.clear();
    this->owner = GameDataId::ID{};
}