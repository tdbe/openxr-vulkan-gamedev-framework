
#include "../../Utils/Util.h"
#include "CLight.h"
#include "CTransform.h"
#include "../Entities/GameEntityObject.h"

using namespace Game;

CLight::CLight(GameDataId::ID id, GameDataId::ID owner) : GameComponent(id, owner)
{
}

size_t CLight::CountValidOwners() const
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

void CLight::AddOwnerId(GameDataId::ID owner)
{
    if (owner.IsCleared())
        std::throw_with_nested(std::exception(
            ("[CLight][AddOwnerId]\t You're trying to add an owner which is invalid (cleared): " +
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

void CLight::ClearOwnerId(GameDataId::ID owner)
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

void CLight::ClearOwnerIds()
{
    owners.clear();
    this->owner = GameDataId::ID{};
}

/// [tdbe] ECS Note: this can and will be called from within a thread. (the thread running on this item's chunk)
/// so for every unsafe operation (modifying dependencies external to this compinent), queue a ECB command!
void CLight::NotifyItemCleared(bool unsafe, bool clearDataLoadedFromStorage)
{
    #ifdef DEBUG_VERBOSE
    if(!unsafe)
        util::DebugLog("[Component][CLight]\t clearing this item: " + this->id.PrintGlobalUidToString());
    #endif
    GameComponent::NotifyItemCleared(unsafe, clearDataLoadedFromStorage);
    shaderMatrix = glm::mat4(1.0f);
    colorAndIntensity = glm::vec4(1.0f);
    isVisible = true;// [tdbe] don't worry, items with empty versions don't get rendered
}

glm::mat4 CLight::GetOwnerTransformWorldMatrix()
{
    //GameDataId::ID ownerId = GetOwnerID();
    //auto owningEntity = static_cast<GameEntityObject*>(GameData::Instance().GetEntity(ownerId));
    //auto transformId = owningEntity->GetComponentIDsByTypeIndex<CTransform>().front();
    //auto transform = static_cast<CTransform*>(GameData::Instance().GetComponent(transformId));
    // [tdbe] aggressive but you should always have an owner and a transform, and there are exceptions thrown upstream 
    return GetOwner()->GetComponentByTypeIndex<CTransform>()->GetWorldMatrix();
}

void CLight::SetRenderProperties(int lightType)
{
    this->lightType = (float)lightType;
    SetShaderProperties();
}

void CLight::SetRenderProperties(glm::vec4 colorAndIntensity)
{
    this->colorAndIntensity = colorAndIntensity;
    SetShaderProperties();
}

void CLight::SetRenderProperties(glm::vec3 color)
{
    this->colorAndIntensity = glm::vec4(color, colorAndIntensity.w);
    SetShaderProperties();
}

void CLight::SetRenderProperties(glm::vec4 colorAndIntensity, float radiusMultiplier)
{
    this->radiusMultiplier = radiusMultiplier;
    this->colorAndIntensity = colorAndIntensity;
    SetShaderProperties();
}

void CLight::SetRenderProperties(glm::vec4 colorAndIntensity, int lightType)
{
    this->lightType = (float)lightType;
    this->colorAndIntensity = colorAndIntensity;
    SetShaderProperties();
}

void CLight::SetRenderProperties(glm::vec4 colorAndIntensity, float radiusMultiplier, int lightType)
{
    this->radiusMultiplier = radiusMultiplier;
    this->lightType = (float)lightType;
    this->colorAndIntensity = colorAndIntensity;
    SetShaderProperties();
}

void CLight::SetRenderProperties(float radiusMultiplier, int lightType)
{
    this->radiusMultiplier = radiusMultiplier;
    this->lightType = (float)lightType;
    SetShaderProperties();
}

void CLight::SetRenderProperties(float radiusMultiplier)
{
    this->radiusMultiplier = radiusMultiplier;
    SetShaderProperties();
}

glm::mat4 CLight::GetShaderMatrix()
{
    SetShaderProperties();// [tdbe] doing this just to update with an eventual latest CTransform Matrix
    return shaderMatrix;
}

void CLight::SetVisible(bool visible)
{
    isVisible = visible;
    SetShaderProperties();
}

bool CLight::IsVisible()
{
    return id.version != GameComponent::FREE && isVisible;
}

void CLight::SetShaderProperties()
{
    glm::mat4 worldMatrix = GetOwnerTransformWorldMatrix();
    glm::vec4 mainVec = glm::vec4(1.0f);
    glm::vec4 shapeVec0 = glm::vec4(1.0f);
    glm::vec4 shapeVec1 = glm::vec4(1.0f);
    glm::vec3 scale = glm::vec3(glm::length(glm::vec3(worldMatrix[0])), glm::length(glm::vec3(worldMatrix[1])), glm::length(glm::vec3(worldMatrix[2])));

    /// [tdbe] Types of lights based on the Scale. 
    /// You can get most of it done with just the tube and directional lights. But TODO: add missing light types.
    
    /// directional light.
    if (lightType == LightTypes::LIGHT_TYPE_DIRECTIONAL)
    {
        mainVec = worldMatrix[3];
        shapeVec0.w = lightType;
        shapeVec1.w = 1.0f;
    }
    /// point light.
    if (lightType == LightTypes::LIGHT_TYPE_POINT)
    {
        mainVec = worldMatrix[3];
        shapeVec0.w = lightType;
        shapeVec1.w = 1.0f;
    }
    /// sphere light. (scale X is radius)
    else if (lightType == LightTypes::LIGHT_TYPE_SPHERE)
    {
        mainVec = glm::vec4(worldMatrix[3].x, worldMatrix[3].y, worldMatrix[3].z, scale.x);
        shapeVec0.w = lightType;
        shapeVec1.w = 1.0f;
    }
    /// tube light. (scale Z is length, scale X and Y are the thickness (the same))
    else if (lightType == LightTypes::LIGHT_TYPE_TUBE || lightType == LightTypes::LIGHT_TYPE_TENTACLE)
    {
        float radiusScaleY = scale.y * radiusMultiplier;
        float lengthScaleZ = 1 / 2.0f;// [tdbe] the actual scale.z is baked in the worldMatrix
        shapeVec0 = worldMatrix * glm::vec4(0.0f, 0.0f, lengthScaleZ, 1.0f);
        shapeVec1 = worldMatrix * glm::vec4(0.0f, 0.0f, -lengthScaleZ, 1.0f);

        mainVec = glm::vec4(worldMatrix[3].x, worldMatrix[3].y, worldMatrix[3].z, radiusScaleY);
        shapeVec0.w = lightType;
        shapeVec1.w = scale.z;           
    }
    /// cube light.
    else if (lightType == LightTypes::LIGHT_TYPE_CUBE)
    {
        // std::exception("[CLight] Cube CLight NotImplementedException");
        mainVec.w = 1.0f;
        shapeVec0.w = lightType;
        shapeVec1.w = 1.0f;
    }
    /// 2D quad area light (scale Y is flat (ignored))
    else if (lightType == LightTypes::LIGHT_TYPE_QUAD)
    {
        // std::exception("[CLight] Quad CLight NotImplementedException");
        mainVec.w = 1.0f;
        shapeVec0.w = lightType;
        shapeVec1.w = 1.0f;
    }
    /// disc light. (scale Y is flat (ignored))
    else if (lightType == LightTypes::LIGHT_TYPE_DISC)
    {
        // std::exception("[CLight] Disc CLight NotImplementedException");
        mainVec.w = 1.0f;
        shapeVec0.w = lightType;
        shapeVec1.w = 1.0f;
    }

    bool validDimensions = mainVec.w > 0.0f || shapeVec0.w > 0.0f || shapeVec1.w > 0.0f;
    shaderMatrix[0] = glm::vec4(colorAndIntensity.x, colorAndIntensity.y, colorAndIntensity.z, 
                                isVisible && validDimensions ? colorAndIntensity.w : 0.0f);
    shaderMatrix[1] = mainVec;
    shaderMatrix[2] = shapeVec0;
    shaderMatrix[3] = shapeVec1;
    /*
    util::DebugLog("##CLight [IsVisible: " + util::ToString(IsVisible()) + "][MyId: " + id.PrintGlobalUidToString() + "][Owners: " +
                   util::ToString(GetOwnerIDs().size()) +
                   "][Owner0: " + GetOwnerID().PrintGlobalUidToString() +
                   "; name: " + static_cast<GameEntityObject*>(GameData::Instance().GetEntity(GetOwnerID()))->GetName() +
                   "] scale: " + util::ToString(scale) +
                   " -- matrix: " + util::ToString(worldMatrix) + "; shaderMatrix: "+util::ToString(shaderMatrix));
    */
}

/// [tdbe] this is just a wrapper for scriptable <see cref="GameData"/> it shouldn't be here but people are used to it here.
void CLight::SetName(std::string name)
{
    auto it = GameData::Instance().namedLightComponentIDs[id.worldIndex].right.find(id);
    if(it == GameData::Instance().namedLightComponentIDs[id.worldIndex].right.end())
    {
        GameData::Instance().namedLightComponentIDs[id.worldIndex].insert({name, id});
    }
    else
    {
        auto it = GameData::Instance().namedLightComponentIDs[id.worldIndex].left.find(GetName());
        GameData::Instance().namedLightComponentIDs[id.worldIndex].left.replace_key(it, name);
    }
}


/// [tdbe] this is just a wrapper for scriptable <see cref="GameData"/> it shouldn't be here but people are used to it here.
std::string CLight::GetName() const
{
    auto it = GameData::Instance().namedLightComponentIDs[id.worldIndex].right.find(id);
    if(it != GameData::Instance().namedLightComponentIDs[id.worldIndex].right.end())
        return GameData::Instance().namedLightComponentIDs[id.worldIndex].right.at(id);
    else
        return "NO_NAME_LIGHT";
}

CLight::~CLight()
{
}