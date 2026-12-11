#include "../Utils/Util.h"

#include "GameData.h"
#include "MeshData.h"
#include "Components/CTransform.h"
#include "Components/CParent.h"
#include "Components/CChildren.h"
#include "Components/CModel.h"
#include "Components/CBounds.h"
#include "Components/CMaterial.h"
#include "Components/CLight.h"
#include "Attributes/ASquidNPC.h"
#include "Attributes/AMysterySphere.h"
#include "Entities/GameEntityObject.h"
#include "Entities/GameEntity.h"
#include "PlayerObject.h"

using namespace Game;
using namespace boost;

uint32_t GameData::instanceIdSeed = 0;

GameData::GameData()
{    
    const_cast<std::string&>(instanceId) = "GameData_" + util::ToString(instanceIdSeed++);  
    util::DebugLog("[Game][GameData][Singleton]\t This is the source of all data pools. Singleton instanceId: \"" + instanceId + "\".");
}

GameData& Game::GameData::operator=(GameData const& copy)
{
    util::DebugError("[Game][GameData][=]\t Can't copy GameData, it's a singleton.");
    return *this;
}

#ifdef DEBUG_VERBOSE
/// [tdbe] Memory layout / cache audit: how many bytes each data structure item takes up inside the game data pools 
/// (sizeof, so it includes alignment padding and the virtual function table pointer).
void GameData::LogDataStructureSizes()
{
    util::DebugLog("\n[Game][GameData][Layout][DataStructureSizes]\t sizeof() of the items in the game data pools:");
    util::DebugLog("____________________________________________________________");
    util::DebugLog("Data Structure\t\t\t\tBytes used");
    util::DebugLog("____________________________________________________________");
    util::DebugLog("GameDataId::ID (base of everything)\t" + util::ToString(sizeof(GameDataId::ID)));
    util::DebugLog("----Entities--------------------------------------------");
    util::DebugLog("GameEntity\t\t\t\t" + util::ToString(sizeof(GameEntity)));
    util::DebugLog("GameEntityObject\t\t\t" + util::ToString(sizeof(GameEntityObject)));
    util::DebugLog("----Components------------------------------------------");
    util::DebugLog("GameComponent (base)\t\t\t" + util::ToString(sizeof(GameComponent)));
    util::DebugLog("Attributes (e.g. ASquidNPC)\t\t" + util::ToString(sizeof(ASquidNPC)));
    util::DebugLog("----Non-Shared (single owner) Components------------");
    util::DebugLog("CParent\t\t\t\t\t" + util::ToString(sizeof(CParent)));
    util::DebugLog("CChildren\t\t\t\t" + util::ToString(sizeof(CChildren)));
    util::DebugLog("CBounds\t\t\t\t\t" + util::ToString(sizeof(CBounds)));
    util::DebugLog("CTransform\t\t\t\t" + util::ToString(sizeof(CTransform)));
    util::DebugLog("----Shared Components:------------------------------");
    util::DebugLog("CModel\t\t\t\t\t" + util::ToString(sizeof(CModel)));
    util::DebugLog("CMaterial\t\t\t\t" + util::ToString(sizeof(CMaterial)));
    util::DebugLog("----Sparse Components:------------------------------");
    util::DebugLog("CLight\t\t\t\t\t" + util::ToString(sizeof(CLight)));
    util::DebugLog("Note: Debug builds might display slightly higher numbers than what Release will have "
                   "(e.g. msvc iterator debug adds a hidden pointer to every vector).");
}
#endif

/// [tdbe] (deserialize, allocate, and basic init of the current scene/world)
bool GameData::LoadGameWorlds()
{
    util::DebugLog("\n[Game][GameData][LoadGameWorlds]\t.....................................................................................................................................");
    util::DebugLog("[Game][GameData][LoadGameWorlds]\t\t\t\t Loading Game World(s):");
    util::DebugLog("[Game][GameData][LoadGameWorlds]\t Loading, deserializing, creating pools for entities and components, hooking some events, creating some quick access maps:");

    #ifdef DEBUG_VERBOSE
    LogDataStructureSizes();
    #endif

    mainEntityWorld = new GameWorld();
    npcEntitiesWorld = new GameWorld();
    vfxEntityWorld = new GameWorld();
    gameWorlds.resize(2);
    gameWorlds.at(0) = mainEntityWorld;
    //gameWorlds.at(1) = npcEntitiesWorld;
    gameWorlds.at(1) = vfxEntityWorld;

    bool success = true;
    success = success && LoadModels();
    success = success && LoadShaders();
    success = success && LoadMaterials();
    success = success && LoadGameLights();

    HookOnGameObjectEvents();
    success = success && LoadGameEntityObjects();
    success = success && LoadVFXEntityObjects();
    success = success && LoadPlayers();

    util::DebugLog("[Game][GameData][LoadGameWorlds]\t\t\t\t Loaded Game World(s).");
    util::DebugLog("[Game][GameData][LoadGameWorlds]\t.....................................................................................................................................\n");
    
    return success;
}

GameComponent* GameData::GetComponent(GameDataId::ID id)
{
    if (id.typeUID == TypeUIDs.TRANSFORM_COMPONENTS)
    {
        return gameWorlds[id.worldIndex]->entityArchetypePool->GetSubpoolByType<CTransform>().GetItem(id);
    }
    else if (id.typeUID == TypeUIDs.PARENT_COMPONENTS)
    {
        return gameWorlds[id.worldIndex]->entityArchetypePool->GetSubpoolByType<CParent>().GetItem(id);
    }
    else if (id.typeUID == TypeUIDs.CHILDREN_COMPONENTS)
    {
        return gameWorlds[id.worldIndex]->entityArchetypePool->GetSubpoolByType<CChildren>().GetItem(id);
    }
    else if (id.typeUID == TypeUIDs.MODEL_COMPONENTS)
    {
        return gameWorlds[id.worldIndex]->modelComponents->GetItem(id);
    }
    else if (id.typeUID == TypeUIDs.BOUNDS_COMPONENTS)
    {
        return gameWorlds[id.worldIndex]->entityArchetypePool->GetSubpoolByType<CBounds>().GetItem(id);
    }
    else if (id.typeUID == TypeUIDs.MATERIAL_COMPONENTS)
    {
        return gameWorlds[id.worldIndex]->materialComponents->GetItem(id);
    }
    else if (id.typeUID == TypeUIDs.RENDERPIPELINE_COMPONENTS)
    {
        return gameWorlds[id.worldIndex]->renderPipelinesAndRenderQueue->typeVersionsToPoolsBimap.left.at(id.typeVersion)->GetItem(id);
    }
    else if (id.typeUID == TypeUIDs.LIGHT_COMPONENTS)
    {
        return gameWorlds[id.worldIndex]->lightComponents->GetItem(id);
    }
    else
    {
        return nullptr;
    }
}

template <typename EntityT, typename PoolT>
GameEntity* CompileTimeEntityTypeChecker(PoolT* pool, GameDataId::ID id)
{
    if constexpr (std::is_base_of_v<GameEntity, EntityT> &&
                  PoolT::template ContainsType<EntityT>())
    {
        return pool->GetSubpoolByType<EntityT>().GetItem(id);
    }
    else
    {
        return nullptr;
    }
}

GameEntity* GameData::GetEntity(GameDataId::ID id)
{
    if (id.typeUID == TypeUIDs.GAME_ENTITY_OBJECTS)
    {
        return CompileTimeEntityTypeChecker<GameEntityObject>(gameWorlds[id.worldIndex]->entityArchetypePool, id);
    }
    else if (id.typeUID == TypeUIDs.GAME_ENTITIES)
    {
        return CompileTimeEntityTypeChecker<GameEntity>(gameWorlds[id.worldIndex]->entityArchetypePool, id);
    }
    return nullptr;
}

void GameData::ClearComponent(GameDataId::ID id, bool unsafe)
{
    if (id.typeUID == TypeUIDs.TRANSFORM_COMPONENTS)
    {
        gameWorlds[id.worldIndex]->entityArchetypePool->GetSubpoolByType<CTransform>().ClearItem(gameWorlds[id.worldIndex]->entityArchetypePool->GetSubpoolByType<CTransform>().GetItem(id), unsafe);
    }
    else if (id.typeUID == TypeUIDs.MODEL_COMPONENTS)
    {
        gameWorlds[id.worldIndex]->modelComponents->ClearItem(gameWorlds[id.worldIndex]->modelComponents->GetItem(id), unsafe);
    }
    else if (id.typeUID == TypeUIDs.BOUNDS_COMPONENTS)
    {
        gameWorlds[id.worldIndex]->entityArchetypePool->GetSubpoolByType<CBounds>().ClearItem(gameWorlds[id.worldIndex]->entityArchetypePool->GetSubpoolByType<CBounds>().GetItem(id), unsafe);
    }
    else if (id.typeUID == TypeUIDs.MATERIAL_COMPONENTS)
    {
        gameWorlds[id.worldIndex]->materialComponents->ClearItem(gameWorlds[id.worldIndex]->materialComponents->GetItem(id), unsafe);
    }
    else if (id.typeUID == TypeUIDs.RENDERPIPELINE_COMPONENTS)
    {
        auto pool = gameWorlds[id.worldIndex]->renderPipelinesAndRenderQueue->typeVersionsToPoolsBimap.left.at(id.typeVersion);
        pool->ClearItem(pool->GetItem(id), unsafe);
    }
    else if (id.typeUID == TypeUIDs.LIGHT_COMPONENTS)
    {
        gameWorlds[id.worldIndex]->lightComponents->ClearItem(gameWorlds[id.worldIndex]->lightComponents->GetItem(id), unsafe);
    }
}

void GameData::ClearEntity(GameDataId::ID id, bool unsafe)
{
    if (id.typeUID == TypeUIDs.GAME_ENTITY_OBJECTS)
    {
        gameWorlds[id.worldIndex]->entityArchetypePool->GetSubpoolByType<GameEntityObject>().ClearItem(gameWorlds[id.worldIndex]->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetItem(id), unsafe);
    }
    else if (id.typeUID == TypeUIDs.GAME_ENTITIES)
    {
        //gameWorlds[id.worldIndex]->gameEntities->ClearItem(gameWorlds[id.worldIndex]->gameEntities->GetItem(id), unsafe);
        // TODO:
        util::DebugError("[GameData][ClearEntity] 'NotImplementedException': see GameWorld::gameEntityObjects");
    }
}

bool GameData::LoadModels()
{
    util::DebugLog("\n[Game][GameData][LoadModels]\t\t~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~");
    util::DebugLog("[Game][GameData][LoadModels]\t\t Loading Models");
    bool success = true;
    int16_t entityObjectsWorldIndex = GameWorldsIndexOf(mainEntityWorld);
    if(mainEntityWorld->modelComponents != nullptr) { util::DebugError("[GameData][LoadModels]\t Somebody forgot to clear their pool (mainEntityWorld)!"); mainEntityWorld->modelComponents->~TiledGameDataPool(); }
    mainEntityWorld->modelComponents = new TiledGameDataPool<CModel>(AllocationMagicNumbers::POOL_TILE_DEFAULT_SIZE, 
                                                                    AllocationMagicNumbers::MAX_MODELS, entityObjectsWorldIndex,
                                                                    TypeUIDs.MODEL_COMPONENTS, 0u);
    
    DeleteAllMeshData(); // [tdbe] (meshes are kept on the gpu)
    meshData = new MeshData();

    CModel* gco = mainEntityWorld->modelComponents->GetFreeItem();
    if (!meshData->LoadModel("models/quad.obj", MeshData::Color::White, gco))
        return false;
    namedModelComponentIDs[gco->id.worldIndex].insert({"quadModelComp", gco->id});
    ConfiguredGameModel(gco);

    gco = mainEntityWorld->modelComponents->GetFreeItem();
    if (!meshData->LoadModel("models/ground_displaced_4096.obj", MeshData::Color::White, gco))
        return false;
    namedModelComponentIDs[gco->id.worldIndex].insert({"groundModelComp", gco->id});
    ConfiguredGameModel(gco);
    
    gco = mainEntityWorld->modelComponents->GetFreeItem();
    if (!meshData->LoadModel("models/Ruins.obj", MeshData::Color::White, gco))
        return false;
    namedModelComponentIDs[gco->id.worldIndex].insert({"ruinsModelComp", gco->id});
    ConfiguredGameModel(gco);
    
    gco = mainEntityWorld->modelComponents->GetFreeItem();
    if (!meshData->LoadModel("models/Car.obj", MeshData::Color::White, gco))
        return false;
    namedModelComponentIDs[gco->id.worldIndex].insert({"carModelComp", gco->id});
    ConfiguredGameModel(gco);
    
    gco = mainEntityWorld->modelComponents->GetFreeItem();
    if (!meshData->LoadModel("models/Beetle_glassless.obj", MeshData::Color::White, gco))
        return false;
    namedModelComponentIDs[gco->id.worldIndex].insert({"beetleModelComp", gco->id});
    ConfiguredGameModel(gco);

    gco = mainEntityWorld->modelComponents->GetFreeItem();
    if (!meshData->LoadModel("models/Beetle_glass_only.obj", MeshData::Color::White, gco))
        return false;
    namedModelComponentIDs[gco->id.worldIndex].insert({"beetleGlassModelComp", gco->id});
    ConfiguredGameModel(gco);

    gco = mainEntityWorld->modelComponents->GetFreeItem();
    if (!meshData->LoadModel("models/Bike.obj", MeshData::Color::White, gco))
        return false;
    namedModelComponentIDs[gco->id.worldIndex].insert({"bikeModelComp", gco->id});
    ConfiguredGameModel(gco);

    gco = mainEntityWorld->modelComponents->GetFreeItem();
    if (!meshData->LoadModel("models/Hand.obj", MeshData::Color::White, gco))
        return false;
    namedModelComponentIDs[gco->id.worldIndex].insert({"handModelComp", gco->id});
    ConfiguredGameModel(gco);

    gco = mainEntityWorld->modelComponents->GetFreeItem();
    if (!meshData->LoadModel("models/cube.obj", MeshData::Color::White, gco))
        return false;
    namedModelComponentIDs[gco->id.worldIndex].insert({"cubeModelComp", gco->id});
    ConfiguredGameModel(gco);

    gco = mainEntityWorld->modelComponents->GetFreeItem();
    if (!meshData->LoadModel("models/Logo_OpenXR_Vulkan.obj", MeshData::Color::White, gco))
        return false;
    namedModelComponentIDs[gco->id.worldIndex].insert({"logoModel1Comp", gco->id});
    ConfiguredGameModel(gco);

    gco = mainEntityWorld->modelComponents->GetFreeItem();
    if (!meshData->LoadModel("models/Logo_Framework.obj", MeshData::Color::White, gco))
        return false;
    namedModelComponentIDs[gco->id.worldIndex].insert({"logoModel2Comp", gco->id});
    ConfiguredGameModel(gco);

    gco = mainEntityWorld->modelComponents->GetFreeItem();
    if (!meshData->LoadModel("models/Text_Locomotion_Flat.obj", MeshData::Color::White, gco))
        return false;
    namedModelComponentIDs[gco->id.worldIndex].insert({"textLocomotionModelComp", gco->id});
    ConfiguredGameModel(gco);

    gco = mainEntityWorld->modelComponents->GetFreeItem();
    if (!meshData->LoadModel("models/Text_Suda_Beam_Flat.obj", MeshData::Color::White, gco))
        return false;
    namedModelComponentIDs[gco->id.worldIndex].insert({"textSudaBeamModelComp", gco->id});
    ConfiguredGameModel(gco);

    gco = mainEntityWorld->modelComponents->GetFreeItem();
    if (!meshData->LoadModel("models/Text_See_Controls_md.obj", MeshData::Color::White, gco))
        return false;
    namedModelComponentIDs[gco->id.worldIndex].insert({"textSeeControlsMdModelComp", gco->id});
    ConfiguredGameModel(gco);

    gco = mainEntityWorld->modelComponents->GetFreeItem();
    if (!meshData->LoadModel("models/icosphere_subdiv4_half_smooth.obj", MeshData::Color::White, gco))
        return false;
    namedModelComponentIDs[gco->id.worldIndex].insert({"icosphereModelComp", gco->id});
    ConfiguredGameModel(gco);
    
    gco = mainEntityWorld->modelComponents->GetFreeItem();
    if (!meshData->LoadModel("models/icosphere_subdiv4_smooth.obj", MeshData::Color::White, gco))
        return false;
    namedModelComponentIDs[gco->id.worldIndex].insert({"icosphereSmoothModelComp", gco->id});
    ConfiguredGameModel(gco);

    gco = mainEntityWorld->modelComponents->GetFreeItem();
    if (!meshData->LoadModel("models/icosphere_subdiv3_0.75_smooth.obj", MeshData::Color::White, gco))
        return false;
    namedModelComponentIDs[gco->id.worldIndex].insert({"icosphereRoughModelComp", gco->id});
    ConfiguredGameModel(gco);

    gco = mainEntityWorld->modelComponents->GetFreeItem();
    if (!meshData->LoadModel("models/tube_light_1_03.obj", MeshData::Color::White, gco))
        return false;
    namedModelComponentIDs[gco->id.worldIndex].insert({"tube_light_1_03", gco->id});
    ConfiguredGameModel(gco);

    gco = mainEntityWorld->modelComponents->GetFreeItem();
    if (!meshData->LoadModel("models/SudaBeam.obj", MeshData::Color::White, gco))
        return false;
    namedModelComponentIDs[gco->id.worldIndex].insert({"sudaBeamModelComp", gco->id});
    ConfiguredGameModel(gco);

    gco = mainEntityWorld->modelComponents->GetFreeItem();
    if (!meshData->LoadModel("models/Squid_Happy_Grumpy.obj", MeshData::Color::White, gco))
        return false;
    namedModelComponentIDs[gco->id.worldIndex].insert({"squidModelComp", gco->id});
    ConfiguredGameModel(gco);

    gco = mainEntityWorld->modelComponents->GetFreeItem();
    if (!meshData->LoadModel("models/SuzanneHighQuality20k.obj", MeshData::Color::White, gco))
        return false;
    namedModelComponentIDs[gco->id.worldIndex].insert({"suzanneMonkeModelComp", gco->id});
    ConfiguredGameModel(gco);

    // [tdbe] NOTE: when you add a thing here, remember to check if it fits in AllocationMagicNumbers::MAX_XXXX 
    
    return success;
}

bool GameData::LoadShaders()
{
    bool success = false;
    // [tdbe] TODO: right now the loading is done by the Renderer's init, and the required shaders are named 
    // during the <see cref=CMaterial"/> buildup in the scripted "Scene Setup" in Scripting.hpp.
        
    int16_t entityObjectsWorldIndex = GameWorldsIndexOf(mainEntityWorld);
    //int16_t npcEntityObjectsWorldIndex = GameWorldsIndexOf(npcEntitiesWorld);
    int16_t vfxEntityWorldIndex = GameWorldsIndexOf(vfxEntityWorld);
    
    //uint16_t opaqueQ = TypeUIDs::pipelineRenderQueues.right.at("opaque");
    //uint16_t lightFixtureQ = TypeUIDs::pipelineRenderQueues.right.at("light_fixtures_opaque");
    //uint16_t vfxOpaqueQ = TypeUIDs::pipelineRenderQueues.right.at("vfx_after_opaque");
    //uint16_t glassHaxQ = GameData::TypeUIDs::pipelineRenderQueues.right.at("glassHax");
    //uint16_t transparentQ = TypeUIDs::pipelineRenderQueues.right.at("transparent");
    //uint16_t vfxOverlayQ = TypeUIDs::pipelineRenderQueues.right.at("vfx_overlay");
    
    if(mainEntityWorld->renderPipelinesAndRenderQueue != nullptr) { util::DebugError("[GameData][LoadShaders]\t Somebody forgot to clear their pool (mainEntityWorld->renderPipelinesAndRenderQueue)!"); mainEntityWorld->renderPipelinesAndRenderQueue->~TiledGameDataPoolsGroup(); }
    mainEntityWorld->renderPipelinesAndRenderQueue = new TiledGameDataPoolsGroup<CRenderPipeline>(TypeUIDs::pipelineRenderQueues, AllocationMagicNumbers::POOL_TILE_DEFAULT_SIZE, AllocationMagicNumbers::MAX_MATERIALS, 
                                                                           entityObjectsWorldIndex, TypeUIDs.RENDERPIPELINE_COMPONENTS);
    
    if(vfxEntityWorld->renderPipelinesAndRenderQueue != nullptr) { util::DebugError("[GameData][LoadShaders]\t Somebody forgot to clear their pool (vfxEntityWorld->renderPipelinesAndRenderQueue)!"); vfxEntityWorld->renderPipelinesAndRenderQueue->~TiledGameDataPoolsGroup(); }
    vfxEntityWorld->renderPipelinesAndRenderQueue = new TiledGameDataPoolsGroup<CRenderPipeline>(TypeUIDs::pipelineRenderQueues, AllocationMagicNumbers::POOL_TILE_DEFAULT_SIZE, AllocationMagicNumbers::MAX_VFX_MATERIALS, 
                                                                           vfxEntityWorldIndex, TypeUIDs.RENDERPIPELINE_COMPONENTS);
    
    //CRenderPipeline* gco = mainEntityWorld->renderPipelinesAndRenderQueue->typeVersionsToPoolsBimap.left.at(opaqueQ)->GetFreeItem();
    
    
    success = true;
    return success;
}

// [tdbe] Note: the order in which you set up your materials is the order in which objects get rendered
bool GameData::LoadMaterials()
{
    util::DebugLog("\n[Game][GameData][LoadMaterials]\t\t~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~");
    util::DebugLog("[Game][GameData][LoadMaterials]\t\t Loading Materials");
    bool success = true;
    
    int16_t entityObjectsWorldIndex = GameWorldsIndexOf(mainEntityWorld);
    //int16_t npcEntityObjectsWorldIndex = GameWorldsIndexOf(npcEntitiesWorld);
    int16_t vfxEntityWorldIndex = GameWorldsIndexOf(vfxEntityWorld);
    
    if(mainEntityWorld->materialComponents != nullptr) { util::DebugError("[GameData][LoadMaterials]\t Somebody forgot to clear their pool!"); mainEntityWorld->materialComponents->~TiledGameDataPool(); }
    mainEntityWorld->materialComponents = new TiledGameDataPool<CMaterial>(AllocationMagicNumbers::POOL_TILE_DEFAULT_SIZE, AllocationMagicNumbers::MAX_MATERIALS, 
                                                                        entityObjectsWorldIndex, TypeUIDs.MATERIAL_COMPONENTS);
    
    if(vfxEntityWorld->materialComponents != nullptr) { util::DebugError("[GameData][LoadMaterials]\t Somebody forgot to clear their pool (vfx entities)!"); vfxEntityWorld->materialComponents->~TiledGameDataPool(); }
    vfxEntityWorld->materialComponents = new TiledGameDataPool<CMaterial>(AllocationMagicNumbers::POOL_TILE_DEFAULT_SIZE, AllocationMagicNumbers::MAX_VFX_MATERIALS, 
                                                                           vfxEntityWorldIndex, TypeUIDs.MATERIAL_COMPONENTS);
    
    CMaterial* gco = mainEntityWorld->materialComponents->GetFreeItem();
    namedMaterialComponentIDs[gco->id.worldIndex].insert({"skyMaterialComp", gco->id});
    ConfiguredGameMaterial(gco);

    gco = mainEntityWorld->materialComponents->GetFreeItem();
    namedMaterialComponentIDs[gco->id.worldIndex].insert({"diffuseMetalishMaterialComp", gco->id});
    ConfiguredGameMaterial(gco);

    gco = mainEntityWorld->materialComponents->GetFreeItem();
    namedMaterialComponentIDs[gco->id.worldIndex].insert({"diffuseStoneMaterialComp", gco->id});
    ConfiguredGameMaterial(gco);

    gco = mainEntityWorld->materialComponents->GetFreeItem();
    namedMaterialComponentIDs[gco->id.worldIndex].insert({"diffuseTripIcosphereMaterialComp", gco->id});
    ConfiguredGameMaterial(gco);

    gco = mainEntityWorld->materialComponents->GetFreeItem();
    namedMaterialComponentIDs[gco->id.worldIndex].insert({"diffuseEyesMaterialComp", gco->id});
    ConfiguredGameMaterial(gco);
    
    gco = mainEntityWorld->materialComponents->GetFreeItem();
    namedMaterialComponentIDs[gco->id.worldIndex].insert({"textMaterialComp", gco->id});
    ConfiguredGameMaterial(gco);

    gco = mainEntityWorld->materialComponents->GetFreeItem();
    namedMaterialComponentIDs[gco->id.worldIndex].insert({"logoMaterialComp", gco->id});
    ConfiguredGameMaterial(gco);

    // [tdbe] ^ all the (entities with the) materials above are meant to have the same diffuse style opaque blend pipeline

    gco = mainEntityWorld->materialComponents->GetFreeItem();
    namedMaterialComponentIDs[gco->id.worldIndex].insert({"squidMaterialComp", gco->id});
    ConfiguredGameMaterial(gco);

    gco = mainEntityWorld->materialComponents->GetFreeItem();
    namedMaterialComponentIDs[gco->id.worldIndex].insert({"lightMaterialComp", gco->id});
    ConfiguredGameMaterial(gco);

    gco = mainEntityWorld->materialComponents->GetFreeItem();
    namedMaterialComponentIDs[gco->id.worldIndex].insert({"tentacleLightMaterialComp", gco->id});
    ConfiguredGameMaterial(gco);
    
    
    gco = mainEntityWorld->materialComponents->GetFreeItem();
    namedMaterialComponentIDs[gco->id.worldIndex].insert({"groundMaterialComp", gco->id});
    ConfiguredGameMaterial(gco);

    // [tdbe] Transparent materials (todo: add a job for sorting objects.
    // Per pixel sorting with a Order-independent transparency spv? 
    // But rather than packing sorting pixels I'd rather raytrance into ..something indirect, volumes, nanites..)

    // [tdbe] Note: here I set up 2 materials per transparent material, so I can have 2 pipelines for the same mesh:
    // 1. render the backfaces only, as transparent (and zwrite)
    // 2. render the frontfaces only, as transparent
    // (otherwise the lack of triangle/any sorting will result in the same object's backfaces sometimes being rendered on top of its frontfaces)
    // (an entity (and its model component) can have multiple materials, the engine doesn't care / enforce it but only copies the unioform data from the first entry.)

    gco = mainEntityWorld->materialComponents->GetFreeItem();
    namedMaterialComponentIDs[gco->id.worldIndex].insert({"diffuseTransparentBackfaceInstancedMaterialComp", gco->id});
    ConfiguredGameMaterial(gco);

    gco = mainEntityWorld->materialComponents->GetFreeItem();
    namedMaterialComponentIDs[gco->id.worldIndex].insert({"bikeTransparentBackfaceMaterialComp", gco->id});
    ConfiguredGameMaterial(gco);

    gco = mainEntityWorld->materialComponents->GetFreeItem();
    namedMaterialComponentIDs[gco->id.worldIndex].insert({"diffuseTransparentFrontfaceInstancedMaterialComp", gco->id});
    ConfiguredGameMaterial(gco); 

    gco = mainEntityWorld->materialComponents->GetFreeItem();
    namedMaterialComponentIDs[gco->id.worldIndex].insert({"bikeTransparentFrontfaceMaterialComp", gco->id});
    ConfiguredGameMaterial(gco);

    gco = mainEntityWorld->materialComponents->GetFreeItem();
    namedMaterialComponentIDs[gco->id.worldIndex].insert({"glassTransparentBackfaceMaterialComp", gco->id});
    ConfiguredGameMaterial(gco);
    gco = mainEntityWorld->materialComponents->GetFreeItem();
    namedMaterialComponentIDs[gco->id.worldIndex].insert({"glassTransparentFrontfaceMaterialComp", gco->id});
    ConfiguredGameMaterial(gco);

    // [tdbe] VFX materials

    gco = vfxEntityWorld->materialComponents->GetFreeItem();
    namedMaterialComponentIDs[gco->id.worldIndex].insert({"skyOfChaperoneMaterialComp", gco->id});
    ConfiguredGameMaterial(gco);
    
    gco = vfxEntityWorld->materialComponents->GetFreeItem();
    namedMaterialComponentIDs[gco->id.worldIndex].insert({"floorGridMaterialComp", gco->id});
    ConfiguredGameMaterial(gco);

    gco = vfxEntityWorld->materialComponents->GetFreeItem();
    namedMaterialComponentIDs[gco->id.worldIndex].insert({"ceilingGridMaterialComp", gco->id});
    ConfiguredGameMaterial(gco);

    gco = vfxEntityWorld->materialComponents->GetFreeItem();
    namedMaterialComponentIDs[gco->id.worldIndex].insert({"handsMaterialComp", gco->id});
    ConfiguredGameMaterial(gco);

    // [tdbe] NOTE: when you add a thing here, remember to check if it fits in AllocationMagicNumbers::MAX_XXXX

    return success;
}

bool GameData::LoadGameLights()
{
    util::DebugLog("\n[Game][GameData][LoadLights]\t\t~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~");
    util::DebugLog("[Game][GameData][LoadLights]\t\t Loading Lights");
    bool success = true;
    
    int16_t entityObjectsWorldIndex = GameWorldsIndexOf(mainEntityWorld);
    
    if(mainEntityWorld->lightComponents != nullptr) { util::DebugError("[GameData][LoadGameLights]\t Somebody forgot to clear their pool!"); mainEntityWorld->lightComponents->~TiledGameDataPool(); }
    mainEntityWorld->lightComponents = new TiledGameDataPool<CLight>(AllocationMagicNumbers::POOL_TILE_DEFAULT_SIZE, 
                                                                    AllocationMagicNumbers::LIGHTS_COUNT, 
                                                                    entityObjectsWorldIndex,
                                                                    TypeUIDs.LIGHT_COMPONENTS, 0u);

    CLight* gco = mainEntityWorld->lightComponents->GetFreeItem();
    namedLightComponentIDs[gco->id.worldIndex].insert({"mainDirectionalLightComp", gco->id});
    ConfiguredGameLight(gco);

    for (int i = 1; i < 7; i++)
    {
        gco = mainEntityWorld->lightComponents->GetFreeItem();
        namedLightComponentIDs[gco->id.worldIndex].insert({"tentacleLightComp0" + util::ToString(i, true), gco->id});
        ConfiguredGameLight(gco);
    }

    gco = mainEntityWorld->lightComponents->GetFreeItem();
    namedLightComponentIDs[gco->id.worldIndex].insert({"handLight01Comp", gco->id});
    ConfiguredGameLight(gco);

    gco = mainEntityWorld->lightComponents->GetFreeItem();
    namedLightComponentIDs[gco->id.worldIndex].insert({"handLight02Comp", gco->id});
    ConfiguredGameLight(gco);

    gco = mainEntityWorld->lightComponents->GetFreeItem();
    namedLightComponentIDs[gco->id.worldIndex].insert({"bikeLightComp", gco->id});
    ConfiguredGameLight(gco);

    // [tdbe] NOTE: when you add a thing here, remember to check if it fits in AllocationMagicNumbers::MAX_XXXX

    return success;
}

bool GameData::LoadGameEntityObjects()
{
    util::DebugLog("\n[Game][GameData][LoadGameEntityObjects]\t\t~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~");
    util::DebugLog("[Game][GameData][LoadGameEntityObjects]\t\t Loading Game Entity Objects (main mainEntityWorld)");
    bool success = true;
    int16_t entityObjectsWorldIndex = GameWorldsIndexOf(mainEntityWorld);

    if (mainEntityWorld->entityArchetypePool != nullptr) { util::DebugError("[GameData][LoadGameEntityObjects]\t Somebody forgot to clear their pool (entityArchetypePool)!"); mainEntityWorld->entityArchetypePool->~TiledGameDataPoolsTable(); }
    mainEntityWorld->entityArchetypePool = new TiledGameDataPoolsTable<GameEntityObject, CTransform, CParent, CChildren, CBounds, ASquidNPC, AMysterySphere>(
                                                        TypeUIDs.typeUIDsForPools,
                                                        AllocationMagicNumbers::POOL_TILE_DEFAULT_SIZE, 
                                                        AllocationMagicNumbers::MAX_GAME_ENTITY_OBJECTS,
                                                        entityObjectsWorldIndex, 0u);
    
    GameEntityObject* gento = nullptr;
    GameComponent* comp = nullptr;
    CTransform* trans = nullptr;
    CParent* parent = nullptr;
    CChildren* children = nullptr;
    CBounds* bounds = nullptr;

    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("worldRoot", gento->id.worldIndex);// [tdbe] don't worry the name is not stored on the entity, there's a separate bidirectional hash map for scriptable objects.
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);// [tdbe] we are specifying we want a spot in the same chunk as the entity we just requested.
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    namedGameObjectIDs[gento->id.worldIndex].insert({"worldRoot", gento->id});
    ConfiguredGameObject(gento);

    // [tdbe] (the following order does not affect render/batching order; that order's in the material pool)

    // [tdbe] entities with Lights
    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("mainDirectionalLight", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedLightComponentIDs[gento->id.worldIndex].left.at("mainDirectionalLightComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    static_cast<CLight*>(comp)->SetVisible(false);
    ConfiguredGameObject(gento);

    for (int i = 1; i < 7; i++)
    {
        gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
        gento->SetName("tentacle0" + util::ToString(i, true), gento->id.worldIndex);
        trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
        trans->AddOwnerId(gento->id);
        gento->AddComponentId(trans->id);
        parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
        parent->AddOwnerId(gento->id);
        gento->AddComponentId(parent->id);
        children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
        children->AddOwnerId(gento->id);
        gento->AddComponentId(children->id);
        comp = GetComponent(namedLightComponentIDs[gento->id.worldIndex].left.at("tentacleLightComp0" + util::ToString(i, true)));
        comp->AddOwnerId(gento->id);
        gento->AddComponentId(comp->id);
        static_cast<CLight*>(comp)->SetVisible(false);
        comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("tube_light_1_03"));
        comp->AddOwnerId(gento->id);
        gento->AddComponentId(comp->id);
        bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
        bounds->SetBoundsAABB(static_cast<CModel*>(comp));
        bounds->AddOwnerId(gento->id);
        gento->AddComponentId(bounds->id);
        comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("tentacleLightMaterialComp"));
        comp->AddOwnerId(gento->id);
        gento->AddComponentId(comp->id);
        ConfiguredGameObject(gento);
    }    

    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("handLight01", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedLightComponentIDs[gento->id.worldIndex].left.at("handLight01Comp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    static_cast<CLight*>(comp)->SetVisible(false);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("tube_light_1_03"));// [tdbe] Todo: need a procedural capsule that can be squished while preserving hemispherical ends
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("lightMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);

    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("handLight02", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedLightComponentIDs[gento->id.worldIndex].left.at("handLight02Comp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    static_cast<CLight*>(comp)->SetVisible(false);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("tube_light_1_03"));// [tdbe] Todo: need a procedural capsule that can be squished while preserving hemispherical ends
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("lightMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);

    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("bikeLight", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedLightComponentIDs[gento->id.worldIndex].left.at("bikeLightComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    static_cast<CLight*>(comp)->SetVisible(false);
    // comp = GetComponent(namedModelComponentIDs["tube_light_1_03"]);// [tdbe] Todo: need a procedural capsule that can
    // be squished while preserving hemispherical ends comp->AddOwnerId(gento->id); gento->AddComponentId(comp->id);
    // bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    // bounds->SetBoundsAABB(static_cast<Model*>(comp));
    // bounds->AddOwnerId(gento->id);
    // gento->AddComponentId(bounds->id);
    // comp = GetComponent(namedMaterialComponentIDs["lightMaterialComp"]);
    // comp->AddOwnerId(gento->id);
    // gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);
    
    // [tdbe] world sky

    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("icosphereSkybox_world", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("icosphereSmoothModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("skyMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);

    // [tdbe] regular game entities
    
    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("ground", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("groundModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("groundMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);
    
    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("ruins", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("ruinsModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("diffuseStoneMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);
    
    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("carLeft", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("carModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("diffuseMetalishMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);
    
    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("carRight", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("carModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("diffuseMetalishMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);
    
    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("beetle", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("beetleModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("diffuseMetalishMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);

    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("beetleGlass", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("beetleGlassModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("glassTransparentFrontfaceMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("glassTransparentBackfaceMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);
    
    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("bike", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("bikeModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("bikeTransparentFrontfaceMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("bikeTransparentBackfaceMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);

    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("logo1", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("logoModel1Comp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("logoMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);

    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("logo2", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("logoModel2Comp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("logoMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);

    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("textLocomotion", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("textLocomotionModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("textMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);

    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("textSudaBeam", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("textSudaBeamModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("textMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);
    
    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("textSeeControlsMd", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("textSeeControlsMdModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("textMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);

    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("cube", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("cubeModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("diffuseStoneMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);
    
    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("icosphereSmoothTripInstancing", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("icosphereSmoothModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("diffuseTripIcosphereMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);

    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("icosphereSmoothForInstancing", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("icosphereSmoothModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("diffuseTransparentFrontfaceInstancedMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("diffuseTransparentBackfaceInstancedMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);

    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("sudaBeam01", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("sudaBeamModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("diffuseMetalishMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);

    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("sudaBeam02", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("sudaBeamModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("diffuseMetalishMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);
    
    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("squid", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("squidModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("squidMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);
    
    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("testSquid", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("squidModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("squidMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);

    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("monke", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("suzanneMonkeModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("diffuseStoneMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);

    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("monkeEye1", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("icosphereRoughModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("diffuseEyesMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);

    gento = mainEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("monkeEye2", gento->id.worldIndex);
    trans = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("icosphereRoughModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = mainEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("diffuseEyesMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);
    
    // [tdbe] NOTE: when you add a thing here, remember to check if it fits in AllocationMagicNumbers::MAX_XXXX (max game objects in this case) (but also check each components' max)

    return success;
}

/// [tdbe] vfx objects are rendered at the end of the queue for the sake of the chaperone / depth etc.
bool GameData::LoadVFXEntityObjects()
{
    util::DebugLog("\n[Game][GameData][LoadVFXEntityObjects]\t\t~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~");
    util::DebugLog("[Game][GameData][LoadVFXEntityObjects]\t\t Loading Game VFX Objects (vfxEntityWorld)");
    bool success = true;
    int16_t vfxEntityWorldIndex = GameWorldsIndexOf(vfxEntityWorld);
    
    if (vfxEntityWorld->entityArchetypePool != nullptr) { util::DebugError("[GameData][LoadGameVFXEntityObjects]\t Somebody forgot to clear their pool (vfxEntityWorld->entityArchetypePool)!"); vfxEntityWorld->entityArchetypePool->~TiledGameDataPoolsTable(); }
     vfxEntityWorld->entityArchetypePool = new TiledGameDataPoolsTable<GameEntityObject, CTransform, CParent, CChildren, CBounds, ASquidNPC, AMysterySphere>(
                                                        TypeUIDs.typeUIDsForPools,
                                                        AllocationMagicNumbers::POOL_TILE_DEFAULT_SIZE, 
                                                        AllocationMagicNumbers::MAX_VFX_GAME_ENTITY_OBJECTS,
                                                        vfxEntityWorldIndex, 0u);

    GameEntityObject* gento = nullptr;
    GameComponent* comp = nullptr;
    CTransform* trans = nullptr;
    CParent* parent = nullptr;
    CChildren* children = nullptr;
    CBounds* bounds = nullptr;

    gento = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("worldRoot", gento->id.worldIndex);
    trans = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    ConfiguredGameObject(gento);
    

    gento = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("icosphereSkybox_chaperone", gento->id.worldIndex);
    trans = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = mainEntityWorld->modelComponents->GetItem(namedModelComponentIDs[GameWorldsIndexOf(mainEntityWorld)].left.at("icosphereModelComp"));// stole model from main world
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    comp = GetComponent(namedMaterialComponentIDs[GameWorldsIndexOf(vfxEntityWorld)].left.at("skyOfChaperoneMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);

    gento = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("floorGrid", gento->id.worldIndex);
    trans = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = mainEntityWorld->modelComponents->GetItem(namedModelComponentIDs[GameWorldsIndexOf(mainEntityWorld)].left.at("quadModelComp"));// stole model from main world 
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("floorGridMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);

    gento = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("ceilingGrid", gento->id.worldIndex);
    trans = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = mainEntityWorld->modelComponents->GetItem(namedModelComponentIDs[GameWorldsIndexOf(mainEntityWorld)].left.at("quadModelComp"));// stole model from main world
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("ceilingGridMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);

    gento = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("handLeft", gento->id.worldIndex);
    trans = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = mainEntityWorld->modelComponents->GetItem(namedModelComponentIDs[GameWorldsIndexOf(mainEntityWorld)].left.at("handModelComp"));// stole model from main world
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("handsMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);

    gento = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<GameEntityObject>().GetFreeItem();
    gento->SetName("handRight", gento->id.worldIndex);
    trans = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<CTransform>().GetFreeItem(gento->id.chunkIndex);
    trans->AddOwnerId(gento->id);
    gento->AddComponentId(trans->id);
    parent = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<CParent>().GetFreeItem(gento->id.chunkIndex);
    parent->AddOwnerId(gento->id);
    gento->AddComponentId(parent->id);
    children = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<CChildren>().GetFreeItem(gento->id.chunkIndex);
    children->AddOwnerId(gento->id);
    gento->AddComponentId(children->id);
    comp = mainEntityWorld->modelComponents->GetItem(namedModelComponentIDs[GameWorldsIndexOf(mainEntityWorld)].left.at("handModelComp"));// stole model from main world
    // comp = GetComponent(namedModelComponentIDs[gento->id.worldIndex].left.at("icosphereSmoothModelComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    bounds = vfxEntityWorld->entityArchetypePool->GetSubpoolByType<CBounds>().GetFreeItem(gento->id.chunkIndex);
    bounds->SetBoundsAABB(static_cast<CModel*>(comp));
    bounds->AddOwnerId(gento->id);
    gento->AddComponentId(bounds->id);
    comp = GetComponent(namedMaterialComponentIDs[gento->id.worldIndex].left.at("handsMaterialComp"));
    comp->AddOwnerId(gento->id);
    gento->AddComponentId(comp->id);
    ConfiguredGameObject(gento);
    
    // [tdbe] NOTE: when you add a thing here, remember to check if it fits in AllocationMagicNumbers::MAX_XXXX (max game objects in this case) (but also check each components' max)

    return success;
}

bool GameData::LoadPlayers()
{
    util::DebugLog("\n[Game][GameData][LoadPlayers]\t\t~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~");
    util::DebugLog("[Game][GameData][LoadPlayers]\t\t Loading Players:");
    bool success = true;
    playerObjects.resize(AllocationMagicNumbers.MAX_PLAYER_OBJECTS);
    playerObjects.at(0) = new PlayerObject(namedGameObjectIDs[mainEntityWorld->entityArchetypePool->GetWorldIndex()].left.at("worldRoot"), 
                                           namedGameObjectIDs[vfxEntityWorld->entityArchetypePool->GetWorldIndex()].left.at("handLeft"),
                                           namedGameObjectIDs[vfxEntityWorld->entityArchetypePool->GetWorldIndex()].left.at("handRight"), 
                                           "XR Player 1");

    // [tdbe] NOTE: when you add a thing here, remember to check if it fits in AllocationMagicNumbers::MAX_XXXX
    
    util::DebugLog("[Game][GameData][LoadPlayers]\t\t Loaded Players.");
    util::DebugLog("[Game][GameData][LoadPlayers]\t\t~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~\n");
    
    return success;
}

#pragma region LoaderLogging
void Game::GameData::ConfiguredGameObject(GameEntityObject* newObject)
{
    util::DebugLog("[Game][GameData][LoadGameWorlds][GameEntityObject]\t Configured {name: \"" + newObject->GetName() + "\", id: \"" + 
                    newObject->id.PrintGlobalUidToString() + "\", is std::type_index(typeid(GameEntityObject)): " +
                    TypeUIDs.ToString(newObject->id.typeUID) + ".");
}

void Game::GameData::ConfiguredGameModel(CModel* newObject)
{
    util::DebugLog("[Game][GameData][LoadGameWorlds][Component][Model]\t Configured component with id: \"" + newObject->id.PrintGlobalUidToString() +
                   "\", is std::type_index(typeid(Model)): " + TypeUIDs.ToString(newObject->id.typeUID) + ".");
}

void Game::GameData::ConfiguredGameMaterial(CMaterial* newObject)
{
    util::DebugLog("[Game][GameData][LoadGameWorlds][Component][CMaterial]\t Configured component with id: \"" + newObject->id.PrintGlobalUidToString() + 
                    "\", is std::type_index(typeid(CMaterial)): " + TypeUIDs.ToString(newObject->id.typeUID) + ".");
}

void GameData::ConfiguredGameLight(CLight* newObject)
{
    util::DebugLog("[Game][GameData][LoadGameWorlds][Component][CLight]\t Configured component with id: \"" + newObject->id.PrintGlobalUidToString() +
                   "\", is std::type_index(typeid(CLight)): " + TypeUIDs.ToString(newObject->id.typeUID) + ".");
}
#pragma endregion LoaderLogging

#pragma region Events
void GameData::OnGameEntityObjectAddedHandler(GameEntityObject* newObject)
{
    util::DebugLog("[Game][GameData][GameEntityObject]\t Using: {name: \"" + newObject->GetName() + "\", id: \"" +
                   newObject->id.PrintGlobalUidToString() + "\", is std::type_index(typeid(GameEntityObject)): " +
                   TypeUIDs.ToString(newObject->id.typeUID) + ".");
}

void GameData::OnGameEntityObjectRemovedHandler(GameEntityObject* oldObject)
{
    util::DebugLog("[Game][GameData][GameEntityObject]\t Disusing: {name: \"" + oldObject->GetName() + "\", id: \"" +
                   oldObject->id.PrintGlobalUidToString() + "\" .\n");
}

void GameData::HookOnGameObjectEvents()
{
    GameEntityObject::SubscribeGameEntityObjectEvents(
                    // [tdbe] we need to specify an object wrapper and closure, it's not just sending a function pointer
        instanceId, [this](GameEntityObject* newObject) { this->OnGameEntityObjectAddedHandler(newObject); },
        instanceId, [this](GameEntityObject* oldObject) { this->OnGameEntityObjectRemovedHandler(oldObject); }); 
}

void GameData::UnhookOnGameObjectEvents()
{
    GameEntityObject::UnsubscribeGameEntityObjectEvents(instanceId, instanceId);
}
#pragma endregion Events

void GameData::UnLoadModelMesh(CModel* model)
{
    meshData->UnLoadModelMesh(model);
}

void GameData::DeleteAllMeshData()
{
    delete meshData;
}

bool Game::GameData::UnLoadGameWorlds(bool fast)
{
    util::DebugLog("\n[Game][GameData][UnLoadGameWorlds]\t.....................................................................................................................................");
    util::DebugLog("[Game][GameData][UnLoadGameWorlds]\t\t\t\t Unloading Game World(s):");
    util::DebugLog("[Game][GameData][UnLoadGameWorlds]\t Unloading entities and components, unhooking events, clearing any maps:");
    
    namedModelComponentIDs.clear();
    namedMaterialComponentIDs.clear();
    namedLightComponentIDs.clear();

    namedGameObjectIDs.clear();
    
    
    UnhookOnGameObjectEvents();
    if(mainEntityWorld->entityArchetypePool != nullptr)
    {
        mainEntityWorld->entityArchetypePool->ClearItems(fast);
        mainEntityWorld->entityArchetypePool = nullptr;
    }
    if(vfxEntityWorld->entityArchetypePool != nullptr)
    {
        vfxEntityWorld->entityArchetypePool->ClearItems(fast);
        vfxEntityWorld->entityArchetypePool = nullptr;
    }

    if(mainEntityWorld->modelComponents != nullptr)
    {
        mainEntityWorld->modelComponents->ClearItems(fast);
        mainEntityWorld->modelComponents = nullptr;
    }
    if(mainEntityWorld->materialComponents != nullptr)
    {
        mainEntityWorld->materialComponents->ClearItems(fast);
        mainEntityWorld->materialComponents = nullptr;
    }
    if(mainEntityWorld->renderPipelinesAndRenderQueue != nullptr)
    {
        mainEntityWorld->renderPipelinesAndRenderQueue->ClearItems(fast);
        mainEntityWorld->renderPipelinesAndRenderQueue = nullptr;
    }
    if(mainEntityWorld->lightComponents != nullptr)
    {
        mainEntityWorld->lightComponents->ClearItems(fast);
        mainEntityWorld->lightComponents = nullptr;
    }
    
    if(vfxEntityWorld->modelComponents != nullptr)
    {
        vfxEntityWorld->modelComponents->ClearItems(fast);
        vfxEntityWorld->modelComponents = nullptr;
    }
    if(vfxEntityWorld->materialComponents != nullptr)
    {
        vfxEntityWorld->materialComponents->ClearItems(fast);
        vfxEntityWorld->materialComponents = nullptr;
    }
    if(vfxEntityWorld->renderPipelinesAndRenderQueue != nullptr)
    {
        vfxEntityWorld->renderPipelinesAndRenderQueue->ClearItems(fast);
        vfxEntityWorld->renderPipelinesAndRenderQueue = nullptr;
    }
    if(vfxEntityWorld->lightComponents != nullptr)
    {
        vfxEntityWorld->lightComponents->ClearItems(fast);
        vfxEntityWorld->lightComponents = nullptr;
    }
    
    mainEntityWorld = nullptr;
    vfxEntityWorld = nullptr;
    
    util::DebugLog("[Game][GameData][UnLoadGameWorlds]\t\t\t\t Unloaded Game World(s).");
    util::DebugLog("[Game][GameData][UnLoadGameWorlds]\t.....................................................................................................................................\n");
    
    //std::exception("NotImplementedException");
    return true;
}

void Game::GameData::DeletePlayers()
{
    for (PlayerObject* player : playerObjects)
        delete player;
    playerObjects.clear();
    util::DebugLog("[Game][GameData][GameData]\t Deleted Players.");
}

void Game::GameData::DeleteEntityPools()
{
    bool fast = true;
    if(mainEntityWorld != nullptr && mainEntityWorld->entityArchetypePool != nullptr)
    {
        mainEntityWorld->entityArchetypePool->ClearItems(fast);
        mainEntityWorld->entityArchetypePool->~TiledGameDataPoolsTable();
        mainEntityWorld->entityArchetypePool = nullptr;
    }
    if(vfxEntityWorld != nullptr && vfxEntityWorld->entityArchetypePool != nullptr)
    {
        vfxEntityWorld->entityArchetypePool->ClearItems(fast);
        vfxEntityWorld->entityArchetypePool->~TiledGameDataPoolsTable();
        vfxEntityWorld->entityArchetypePool = nullptr;
    }
    util::DebugLog("[Game][GameData][GameData]\t Deleted Entity Pools.");
}

void Game::GameData::DeleteComponentPools()
{
    bool fast = true;
    if(mainEntityWorld != nullptr)
    {
        if(mainEntityWorld->entityArchetypePool != nullptr)
        {
            mainEntityWorld->entityArchetypePool->ClearItems(fast);
            mainEntityWorld->entityArchetypePool->~TiledGameDataPoolsTable();
            mainEntityWorld->entityArchetypePool = nullptr;
        }
        if(mainEntityWorld->modelComponents != nullptr)
        {
            mainEntityWorld->modelComponents->ClearItems(fast);
            mainEntityWorld->modelComponents->~TiledGameDataPool();
            mainEntityWorld->modelComponents = nullptr;
        }
        if(mainEntityWorld->materialComponents != nullptr)
        {
            mainEntityWorld->materialComponents->ClearItems(fast);
            mainEntityWorld->materialComponents->~TiledGameDataPool();
            mainEntityWorld->materialComponents = nullptr;
        }
        if(mainEntityWorld->materialComponents != nullptr)
        {
            mainEntityWorld->renderPipelinesAndRenderQueue->ClearItems(fast);
            mainEntityWorld->renderPipelinesAndRenderQueue->~TiledGameDataPoolsGroup();
            mainEntityWorld->renderPipelinesAndRenderQueue = nullptr;
        }
        if(mainEntityWorld->lightComponents != nullptr)
        {
            mainEntityWorld->lightComponents->ClearItems(fast);
            mainEntityWorld->lightComponents->~TiledGameDataPool();
            mainEntityWorld->lightComponents = nullptr;
        }
    }

    if(vfxEntityWorld != nullptr)
    {
        if(vfxEntityWorld->entityArchetypePool != nullptr)
        {
            vfxEntityWorld->entityArchetypePool->ClearItems(fast);
            vfxEntityWorld->entityArchetypePool->~TiledGameDataPoolsTable();
            vfxEntityWorld->entityArchetypePool = nullptr;
        }
        if(vfxEntityWorld->modelComponents != nullptr)
        {
            vfxEntityWorld->modelComponents->ClearItems(fast);
            vfxEntityWorld->modelComponents->~TiledGameDataPool();
            vfxEntityWorld->modelComponents = nullptr;
        }
        if(vfxEntityWorld->materialComponents != nullptr)
        {
            vfxEntityWorld->materialComponents->ClearItems(fast);
            vfxEntityWorld->materialComponents->~TiledGameDataPool();
            vfxEntityWorld->materialComponents = nullptr;
        }
        if(vfxEntityWorld->materialComponents != nullptr)
        {
            vfxEntityWorld->renderPipelinesAndRenderQueue->ClearItems(fast);
            vfxEntityWorld->renderPipelinesAndRenderQueue->~TiledGameDataPoolsGroup();
            vfxEntityWorld->renderPipelinesAndRenderQueue = nullptr;
        }
        if(vfxEntityWorld->lightComponents != nullptr)
        {
            vfxEntityWorld->lightComponents->ClearItems(fast);
            vfxEntityWorld->lightComponents->~TiledGameDataPool();
            vfxEntityWorld->lightComponents = nullptr;
        }
    }
    util::DebugLog("[Game][GameData][GameData]\t Deleted Component Pools.");
}

void Game::GameData::DeleteWorlds()
{
     for (GameWorld* world : gameWorlds)
     {
        if(world != nullptr)
            delete world;
     }
    gameWorlds.clear();
    util::DebugLog("[Game][GameData][GameData]\t Deleted Worlds.");
}

/// [tdbe] TODO: At this point these have already been unloaded with the game world(s) <see cref="UnLoadGameWorlds"/>. When we have a clearer picture of loading/unloading/streaming worlds, we can refactor or remove these calls.
GameData::~GameData()
{
    util::DebugLog("\n[Game][GameData][~GameData]\t\t\t ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~");
    util::DebugLog("[Game][GameData][~GameData]\t Deleting Game Data: players, entity pools, component pools, worlds. These all should have been unloaded already with the world(s).");
    
    DeletePlayers();
    DeleteEntityPools();
    DeleteComponentPools();
    DeleteWorlds();
    util::DebugLog("[Game][GameData][~GameData]\t Deleted Game Data.");
    util::DebugLog("[Game][GameData][~GameData]\t\t\t ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~\n");
}

std::uint64_t GameData::TypeUIDs::FromTypeIndex(std::type_index typeIndex)
{
    if(typeIndex == std::type_index(typeid(GameEntity)))
    {
        return GAME_ENTITIES;
    }
    else if(typeIndex == std::type_index(typeid(GameEntityObject)))
    {
        return GAME_ENTITY_OBJECTS;
    }
    else if(typeIndex == std::type_index(typeid(CTransform)))
    {
        return TRANSFORM_COMPONENTS;
    }
    else if(typeIndex == std::type_index(typeid(CParent)))
    {
        return PARENT_COMPONENTS;
    }
    else if(typeIndex == std::type_index(typeid(CChildren)))
    {
        return CHILDREN_COMPONENTS;
    }
    else if(typeIndex == std::type_index(typeid(CModel)))
    {
        return MODEL_COMPONENTS;
    }
    else if(typeIndex == std::type_index(typeid(CBounds)))
    {
        return BOUNDS_COMPONENTS;
    }
    else if(typeIndex == std::type_index(typeid(CMaterial)))
    {
        return MATERIAL_COMPONENTS;
    }
    else if(typeIndex == std::type_index(typeid(CLight)))
    {
        return LIGHT_COMPONENTS;
    }
    else
    {
        return 0;    
    }
}

std::type_index GameData::TypeUIDs::ToTypeIndex(uint64_t typeUID)
{
    if(typeUID == GAME_ENTITIES)
    {
        return std::type_index(typeid(GameEntity));
    }
    else if(typeUID == GAME_ENTITY_OBJECTS)
    {
        return std::type_index(typeid(GameEntityObject));
    }
    else if(typeUID == TRANSFORM_COMPONENTS)
    {
        return std::type_index(typeid(CTransform));
    }
    else if(typeUID == PARENT_COMPONENTS)
    {
        return std::type_index(typeid(CParent));
    }
    else if(typeUID == CHILDREN_COMPONENTS)
    {
        return std::type_index(typeid(CChildren));
    }
    else if(typeUID == MODEL_COMPONENTS)
    {
        return std::type_index(typeid(CModel));
    }
    else if(typeUID == BOUNDS_COMPONENTS)
    {
        return std::type_index(typeid(CBounds));
    }
    else if(typeUID == MATERIAL_COMPONENTS)
    {
        return std::type_index(typeid(CMaterial));
    }
    else if(typeUID == LIGHT_COMPONENTS)
    {
        return std::type_index(typeid(CLight));
    }
    else
    {
        return std::type_index(typeid(void));
    }
}

std::string GameData::TypeUIDs::ToString(const uint64_t typeUID)
{
    if (typeUID == FREE)
        return "FREE";
    else if (typeUID == GAME_ENTITY_OBJECTS)
        return "struct Game::GameEntityObject";
    else if (typeUID == GAME_ENTITIES)
        return "struct Game::GameEntity";
    else if (typeUID == TRANSFORM_COMPONENTS)
        return "struct Game::CTransform";
    else if (typeUID == PARENT_COMPONENTS)
        return "struct Game::Parent";
    else if (typeUID == CHILDREN_COMPONENTS)
        return "struct Game::Children";
    else if (typeUID == MODEL_COMPONENTS)
        return "struct Game::CBounds";
    else if (typeUID == BOUNDS_COMPONENTS)
        return "struct Game::CBounds";
    else if (typeUID == MATERIAL_COMPONENTS)
        return "struct Game::CMaterial";
    else if (typeUID == LIGHT_COMPONENTS)
        return "struct Game::CLight";
    else
        return "~~~PLEASE_DEFINE~~~";
};