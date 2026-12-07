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

const std::string& CMaterial::GetVertShaderName() const
{
    return GameData::Instance().shaderHashedPathNames.left.at(vertShaderHashedName);
}

const std::string& CMaterial::GetFragShaderName() const
{
    return GameData::Instance().shaderHashedPathNames.left.at(fragShaderHashedName);
}

void CMaterial::SetVertShaderName(std::string newVertShader)
{
    if(pipeline != nullptr){
        util::DebugError("[CMaterial]["+ id.PrintGlobalUidToString() +"][" + GetName() +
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

void CMaterial::SetFragShaderName(std::string newFragShader)
{
    if(pipeline != nullptr){
        util::DebugError("[CMaterial]["+ id.PrintGlobalUidToString() +"][" + GetName() +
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

const size_t CMaterial::GetVertShaderHashedName()
{
    return vertShaderHashedName;
}

const size_t CMaterial::GetFragShaderHashedName()
{
    return fragShaderHashedName;
}

Pipeline* CMaterial::GetPipeline()
{
    return pipeline;
}

void CMaterial::SetPipeline(Pipeline* pipeline)
{
    this->pipeline = pipeline;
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