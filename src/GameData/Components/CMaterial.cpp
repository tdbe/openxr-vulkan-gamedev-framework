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

const std::string CMaterial::GetVertShaderName() const
{
    return vertShaderName;
}

const std::string CMaterial::GetFragShaderName() const
{
    return fragShaderName;
}

void CMaterial::SetVertShaderName(std::string newVertShader)
{
    if(pipeline != nullptr){
        util::DebugError("[CMaterial]["+ id.PrintGlobalUidToString() +"][" + GetName() +
                                            ">][SetVertShaderName]["+newVertShader+"]\t You're not allowed to change a material's shader (and pipeline) during play time / after the Render process has started.");
    }
    else{
        vertShaderName = newVertShader;
    }
}

void CMaterial::SetFragShaderName(std::string newFragShader)
{
    if(pipeline != nullptr){
        util::DebugError("[CMaterial]["+ id.PrintGlobalUidToString() +"][" + GetName() +
                                            ">][SetFragShaderName]["+newFragShader+"]\t You're not allowed to change a material's shader (and pipeline) during play time / after the Render process has started.");
    }
    else{
        fragShaderName = newFragShader;
    }
}

Pipeline* CMaterial::GetPipeline()
{
    return pipeline;
}


void CMaterial::SetPipeline(Pipeline* pipeline)
{
    this->pipeline = pipeline;
}